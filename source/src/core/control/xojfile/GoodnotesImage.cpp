// SPDX-License-Identifier: GPL-2.0-or-later
#include "GoodnotesImage.h"

#include "config-features.h"

#ifdef ENABLE_QPDF
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

#include <cairo.h>
#include <poppler.h>
#include <qpdf/DLL.h>
#if QPDF_MAJOR_VERSION == 11
#define POINTERHOLDER_TRANSITION 4
#endif
#include <qpdf/QPDF.hh>
#include <qpdf/QPDFAnnotationObjectHelper.hh>
#include <qpdf/QPDFPageDocumentHelper.hh>
#include <qpdf/QPDFWriter.hh>

#include "model/Image.h"
#include "util/raii/GObjectSPtr.h"

namespace {
// Only follow XObjects that the appearance actually draws. Goodnotes also uses Stamp for purely
// vector shapes and text, and a resource dictionary can contain resources shared with other stamps.
class DrawnImages final: public QPDFObjectHandle::ParserCallbacks {
public:
    explicit DrawnImages(QPDFObjectHandle form, int depth = 0): depth(depth) {
        auto resources = form.getDict().getKey("/Resources");
        if (resources.isDictionary()) {
            objects = resources.getKey("/XObject");
        }
        if (objects.isDictionary()) {
            form.parseAsContents(this);
        }
    }

    void handleObject(QPDFObjectHandle token) override {
        if (!token.isOperator()) {
            lastName = token.isName() ? token.getName() : "";
            return;
        }
        if (token.getOperatorValue() == "Do" && !lastName.empty()) {
            auto object = objects.getKey(lastName);
            if (object.isStream()) {
                auto dict = object.getDict();
                if (dict.getKey("/Subtype").isNameAndEquals("/Image")) {
                    auto w = dict.getKey("/Width");
                    auto h = dict.getKey("/Height");
                    if (w.isInteger() && h.isInteger()) {
                        longestEdge = std::max({longestEdge, w.getIntValue(), h.getIntValue()});
                    }
                } else if (dict.getKey("/Subtype").isNameAndEquals("/Form") && depth < 8) {
                    longestEdge = std::max(longestEdge, DrawnImages(object, depth + 1).longestEdge);
                }
            }
        }
        lastName.clear();
    }
    void handleEOF() override {}

    long long longestEdge = 0;

private:
    int depth;
    QPDFObjectHandle objects = QPDFObjectHandle::newNull();
    std::string lastName;
};

// Render only the appearance on transparent pixels. Its clipping path, soft masks, form matrix,
// image orientation, and color space all belong to the stamp; a crop of the original page would
// copy handwriting and paper behind the image as well.
auto stampPixels(QPDFAnnotationObjectHelper& stamp, QPDFObjectHandle appearance, int rotation, long long sourceEdge)
        -> std::string {
    auto commands = stamp.getPageContentForAppearance("/Photo", rotation);
    if (commands.empty()) {
        return {};
    }
    QPDF isolated;
    isolated.emptyPDF();
    auto page = QPDFObjectHandle::parse("<< /Type /Page /Resources << /XObject << >> >> >>");
    page.replaceKey("/MediaBox", QPDFObjectHandle::newArray(stamp.getRect()));
    page.replaceKey("/Rotate", QPDFObjectHandle::newInteger(rotation));
    page.getKey("/Resources").getKey("/XObject").replaceKey("/Photo", isolated.copyForeignObject(appearance));
    page.replaceKey("/Contents", isolated.newStream(commands));
    QPDFPageDocumentHelper(isolated).addPage(QPDFPageObjectHelper(isolated.makeIndirectObject(page)), false);
    QPDFWriter writer(isolated);
    writer.setOutputMemory();
    writer.write();
    auto pdf = writer.getBufferSharedPointer();
    auto* bytes = g_bytes_new_static(pdf->getBuffer(), pdf->getSize());
    auto* doc = poppler_document_new_from_bytes(bytes, nullptr, nullptr);
    g_bytes_unref(bytes);
    if (!doc) {
        return {};
    }
    xoj::util::GObjectSPtr<PopplerDocument> document(doc, xoj::util::adopt);
    auto* first = poppler_document_get_page(doc, 0);
    if (!first) {
        return {};
    }
    xoj::util::GObjectSPtr<PopplerPage> firstPage(first, xoj::util::adopt);
    double width, height;
    poppler_page_get_size(first, &width, &height);
    if (!std::isfinite(width) || !std::isfinite(height) || width <= 0 || height <= 0) {
        return {};
    }
    const auto edge = std::max(width, height);
    const auto scale = std::min({std::max(1.0, static_cast<double>(sourceEdge) / edge), 8192.0 / edge,
                                 std::sqrt(16000000.0 / width / height)});
    const auto pixelWidth = std::max(1, static_cast<int>(std::ceil(width * scale)));
    const auto pixelHeight = std::max(1, static_cast<int>(std::ceil(height * scale)));
    std::unique_ptr<cairo_surface_t, decltype(&cairo_surface_destroy)> surface(
            cairo_image_surface_create(CAIRO_FORMAT_ARGB32, pixelWidth, pixelHeight), cairo_surface_destroy);
    std::unique_ptr<cairo_t, decltype(&cairo_destroy)> cr(cairo_create(surface.get()), cairo_destroy);
    cairo_scale(cr.get(), pixelWidth / width, pixelHeight / height);
    poppler_page_render(first, cr.get());
    if (cairo_status(cr.get()) != CAIRO_STATUS_SUCCESS || cairo_surface_status(surface.get()) != CAIRO_STATUS_SUCCESS) {
        return {};
    }
    cairo_surface_flush(surface.get());
    const auto* data = cairo_image_surface_get_data(surface.get());
    const auto stride = cairo_image_surface_get_stride(surface.get());
    bool painted = false;
    for (int y = 0; y < pixelHeight && !painted; ++y) {
        const auto* row = reinterpret_cast<const uint32_t*>(data + y * stride);
        painted = std::any_of(row, row + pixelWidth, [](uint32_t p) { return (p >> 24) != 0; });
    }
    if (!painted) {
        return {};
    }
    std::string png;
    auto append = [](void* target, const unsigned char* chunk, unsigned int size) noexcept {
        try {
            static_cast<std::string*>(target)->append(reinterpret_cast<const char*>(chunk), size);
            return CAIRO_STATUS_SUCCESS;
        } catch (...) {
            return CAIRO_STATUS_WRITE_ERROR;
        }
    };
    if (cairo_surface_write_to_png_stream(surface.get(), append, &png) != CAIRO_STATUS_SUCCESS) {
        return {};
    }
    return png;
}
}  // namespace

auto goodnotes::importImageStamp(QPDFObjectHandle annotation, int clockwisePageRotation, double x, double y,
                                double width, double height) -> std::unique_ptr<Image> {
    QPDFAnnotationObjectHelper stamp(annotation);
    if (stamp.getSubtype() != "/Stamp" || !annotation.getKey("/OC").isNull() ||
        (stamp.getFlags() & (an_no_zoom | an_no_rotate | an_no_view | an_hidden | an_invisible)) ||
        !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(width) || !std::isfinite(height) ||
        width <= 0 || height <= 0 || !annotation.getKey("/Rect").isRectangle()) {
        return {};
    }
    auto appearance = stamp.getAppearanceStream("/N");
    if (!appearance.isStream()) {
        return {};
    }
    auto edge = DrawnImages(appearance).longestEdge;
    if (edge <= 0) {
        return {};
    }
    auto png = stampPixels(stamp, appearance, clockwisePageRotation, edge);
    if (png.empty()) {
        return {};
    }
    auto image = std::make_unique<Image>();
    image->setImage(std::move(png));
    image->setX(x);
    image->setY(y);
    image->setWidth(width);
    image->setHeight(height);
    return image;
}
#endif
