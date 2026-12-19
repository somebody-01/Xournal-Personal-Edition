// SPDX-License-Identifier: GPL-2.0-or-later
#include "GoodnotesPdfImport.h"

#include "config-features.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <set>
#include <stdexcept>
#include <utility>

#ifdef ENABLE_QPDF
#include <qpdf/DLL.h>
#if QPDF_MAJOR_VERSION == 11
#define POINTERHOLDER_TRANSITION 4
#endif
#include <qpdf/QPDF.hh>
#include <qpdf/QPDFPageDocumentHelper.hh>
#include <qpdf/QPDFPageObjectHelper.hh>
#include <qpdf/QPDFWriter.hh>

#include "GoodnotesImage.h"
#include "GoodnotesText.h"
#include "model/Image.h"
#include "model/Stroke.h"
#include "model/Text.h"
#include "util/Color.h"

namespace {
using Object = QPDFObjectHandle;
using Rectangle = Object::Rectangle;
using Elements = std::vector<ElementPtr>;

Object key(Object obj, const char* name) {
    return obj.isDictionary() ? obj.getKey(name) : Object::newNull();
}

double number(Object value, double fallback) {
    return value.isNumber() && std::isfinite(value.getNumericValue()) ? value.getNumericValue() : fallback;
}

std::optional<Rectangle> rectangle(Object array) {
    if (!array.isRectangle()) {
        return {};
    }
    auto r = array.getArrayAsRectangle();
    if (r.llx > r.urx) {
        std::swap(r.llx, r.urx);
    }
    if (r.lly > r.ury) {
        std::swap(r.lly, r.ury);
    }
    if (!(std::isfinite(r.urx - r.llx) && std::isfinite(r.ury - r.lly) && r.urx > r.llx && r.ury > r.lly)) {
        return {};
    }
    return r;
}

struct PageGeometry {
    Rectangle crop;
    int rotation;

    Point map(double x, double y) const {
        switch (rotation) {
            case 90: return {y - crop.lly, x - crop.llx};
            case 180: return {crop.urx - x, y - crop.lly};
            case 270: return {crop.ury - y, crop.urx - x};
            default: return {x - crop.llx, crop.ury - y};
        }
    }
};

std::optional<PageGeometry> pageGeometry(QPDFPageObjectHelper& page) {
    auto crop = rectangle(page.getCropBox());
    auto media = rectangle(page.getMediaBox());
    if (!crop || !media) {
        return {};
    }
    // Poppler displays the intersection of the CropBox and MediaBox in default user-space units.
    crop->llx = std::max(crop->llx, media->llx);
    crop->lly = std::max(crop->lly, media->lly);
    crop->urx = std::min(crop->urx, media->urx);
    crop->ury = std::min(crop->ury, media->ury);
    const auto rotation = page.getAttribute("/Rotate", false);
    int angle = rotation.isInteger() ? static_cast<int>(rotation.getIntValue() % 360) : 0;
    if (angle % 90 || crop->llx >= crop->urx || crop->lly >= crop->ury) {
        return {};
    }
    return PageGeometry{*crop, (angle + 360) % 360};
}

Color annotationColor(Object annotation, Color fallback) {
    auto c = key(annotation, "/C");
    if (!c.isArray()) {
        return fallback;
    }
    std::array<double, 4> values{};
    const int n = c.getArrayNItems();
    if (n != 1 && n != 3 && n != 4) {
        return fallback;
    }
    for (int i = 0; i != n; ++i) {
        values[i] = std::clamp(number(c.getArrayItem(i), 0), 0., 1.);
    }
    if (n == 1) {
        values[1] = values[2] = values[0];
    } else if (n == 4) {
        for (int i = 0; i != 3; ++i) {
            values[i] = (1. - values[i]) * (1. - values[3]);
        }
    }
    auto channel = [](double c) { return static_cast<uint8_t>(std::lround(c * 255)); };
    return {channel(values[0]), channel(values[1]), channel(values[2])};
}

bool multiplyOrTransparent(Object state) {
    auto blend = key(state, "/BM");
    if (blend.isArray() && blend.getArrayNItems()) {
        blend = blend.getArrayItem(0);
    }
    return blend.isNameAndEquals("/Multiply") || number(key(state, "/CA"), 1) < 0.99 ||
           number(key(state, "/ca"), 1) < 0.99;
}

class AppliedTransparency final: public Object::ParserCallbacks {
public:
    explicit AppliedTransparency(Object resources): states(std::move(resources)) {}
    void handleObject(Object token) override {
        if (token.isOperator()) {
            if (token.getOperatorValue() == "gs" && !lastName.empty() && multiplyOrTransparent(states.getKey(lastName))) {
                found = true;
                terminateParsing();
            }
        }
        lastName = token.isName() ? token.getName() : "";
    }
    void handleEOF() override {}
    bool found = false;

private:
    Object states;
    std::string lastName;
};

bool highlighterInk(Object annotation) {
    if (multiplyOrTransparent(annotation)) {
        return true;
    }
    // Goodnotes' freehand highlighter is /Ink. Its transparency and Multiply blend mode
    // normally live exclusively in the normal appearance's ExtGState resources.
    auto appearance = key(key(annotation, "/AP"), "/N");
    if (appearance.isStream()) {
        auto states = key(key(appearance.getDict(), "/Resources"), "/ExtGState");
        if (states.isDictionary()) {
            AppliedTransparency transparency(states);
            appearance.parseAsContents(&transparency);
            return transparency.found;
        }
    }
    return false;
}

// Goodnotes sometimes stores only the anchors of a curve (e.g. four quadrants of an ellipse)
// in /InkList. Use the appearance's stroked path in that case. Filled pen silhouettes and
// appearances with multiple painted paths always fall back to the real centreline in /InkList.
class InkCurve final: public Object::ParserCallbacks {
public:
    explicit InkCurve(cairo_t* cr): cr(cr) {}

    void handleObject(Object token) override {
        if (!token.isOperator()) {
            if (token.isNumber() && count < operands.size()) {
                operands[count++] = token.getNumericValue();
            }
            return;
        }
        const auto op = token.getOperatorValue();
        if (op == "q") {
            cairo_save(cr);
        } else if (op == "Q") {
            cairo_restore(cr);
        } else if (op == "cm" && count == 6) {
            cairo_matrix_t matrix{operands[0], operands[1], operands[2], operands[3], operands[4], operands[5]};
            cairo_transform(cr, &matrix);
        } else if (op == "m" && count == 2) {
            cairo_move_to(cr, operands[0], operands[1]);
        } else if (op == "l" && count == 2) {
            cairo_line_to(cr, operands[0], operands[1]);
        } else if (op == "c" && count == 6) {
            cairo_curve_to(cr, operands[0], operands[1], operands[2], operands[3], operands[4], operands[5]);
            curved = true;
        } else if (op == "h" || op == "s") {
            cairo_close_path(cr);
        } else if (op == "re" && count == 4) {
            cairo_rectangle(cr, operands[0], operands[1], operands[2], operands[3]);
        } else if (op == "n") {
            cairo_new_path(cr);
        } else if (op == "f" || op == "f*" || op == "B" || op == "B*" || op == "Do" || op == "v" || op == "y") {
            // A different painting method or curve type: use the annotation's centreline.
            rejected = true;
            terminateParsing();
        }
        if (op == "s" || op == "S") {
            if (painted) {
                rejected = true;
                terminateParsing();
            }
            painted = true;
            cairo_save(cr);
            cairo_identity_matrix(cr);  // extract points in PDF page space
            path.reset(cairo_copy_path_flat(cr));
            cairo_restore(cr);
            cairo_new_path(cr);
        }
        count = 0;
    }
    void handleEOF() override {}

    std::unique_ptr<cairo_path_t, decltype(&cairo_path_destroy)> path{nullptr, cairo_path_destroy};
    bool curved = false;
    bool rejected = false;

private:
    cairo_t* cr;
    std::array<double, 6> operands{};
    size_t count = 0;
    bool painted = false;
};

void useDrawnCurve(Object annotation, const PageGeometry& geometry, std::vector<Point>& anchors) {
    auto appearance = key(key(annotation, "/AP"), "/N");
    auto rect = rectangle(key(annotation, "/Rect"));
    if (!appearance.isStream() || !rect) {
        return;
    }
    auto dict = appearance.getDict();
    auto bbox = rectangle(key(dict, "/BBox"));
    // Goodnotes curves have an identity Form matrix. Other producers may position their
    // appearance differently; their /InkList is already in page coordinates.
    if (!bbox || !key(dict, "/Matrix").isNull()) {
        return;
    }
    std::unique_ptr<cairo_surface_t, decltype(&cairo_surface_destroy)> surface(
            cairo_recording_surface_create(CAIRO_CONTENT_COLOR_ALPHA, nullptr), cairo_surface_destroy);
    std::unique_ptr<cairo_t, decltype(&cairo_destroy)> context(cairo_create(surface.get()), cairo_destroy);
    auto* cr = context.get();
    cairo_translate(cr, rect->llx, rect->lly);
    cairo_scale(cr, (rect->urx - rect->llx) / (bbox->urx - bbox->llx), (rect->ury - rect->lly) / (bbox->ury - bbox->lly));
    cairo_translate(cr, -bbox->llx, -bbox->lly);
    cairo_set_tolerance(cr, 0.12);
    InkCurve curve(cr);
    appearance.parseAsContents(&curve);
    if (curve.rejected || !curve.curved || !curve.path || curve.path->status != CAIRO_STATUS_SUCCESS) {
        return;
    }
    std::vector<Point> line;
    for (int i = 0; i < curve.path->num_data;) {
        const auto* node = &curve.path->data[i];
        if (node->header.type == CAIRO_PATH_CLOSE_PATH && !line.empty()) {
            line.push_back(line.front());
        } else if (node->header.type == CAIRO_PATH_MOVE_TO || node->header.type == CAIRO_PATH_LINE_TO) {
            auto pt = geometry.map(node[1].point.x, node[1].point.y);
            if (node->header.type == CAIRO_PATH_MOVE_TO && !line.empty()) {
                if (!pt.equalsPos(line.back())) {
                    return;  // more than one subpath
                }
            } else {
                line.push_back(pt);
            }
        }
        i += node->header.length;
    }
    if (line.size() > anchors.size()) {
        anchors = std::move(line);
    }
}

std::optional<std::vector<Point>> points(Object array, const PageGeometry& geometry) {
    if (!array.isArray()) {
        return {};
    }
    const int n = array.getArrayNItems();
    if (n < 2 || n % 2) {
        return {};
    }
    std::vector<Point> result;
    result.reserve(n / 2);
    for (int i = 0; i < n; i += 2) {
        auto x = array.getArrayItem(i);
        auto y = array.getArrayItem(i + 1);
        if (!x.isNumber() || !y.isNumber() || !std::isfinite(x.getNumericValue()) || !std::isfinite(y.getNumericValue())) {
            return {};
        }
        result.push_back(geometry.map(x.getNumericValue(), y.getNumericValue()));
    }
    return result;
}

ElementPtr makeStroke(std::vector<Point> path, double width, Color color, bool highlight, StrokeCapStyle caps) {
    auto stroke = std::make_unique<Stroke>();
    stroke->setToolType(highlight ? StrokeTool::HIGHLIGHTER : StrokeTool::PEN);
    stroke->setColor(color);
    stroke->setWidth(width);
    stroke->setStrokeCapStyle(caps);
    if (path.size() == 1) {
        path.push_back(path.front());
    }
    stroke->setPointVector(std::move(path));
    return stroke;
}

Elements ink(Object annotation, const PageGeometry& geometry, bool highlight) {
    auto lists = key(annotation, "/InkList");
    if (!lists.isArray()) {
        return {};
    }
    auto border = key(annotation, "/Border");
    const double borderWidth = border.isArray() && border.getArrayNItems() >= 3 ? number(border.getArrayItem(2), 1) : 1;
    const double width = number(key(key(annotation, "/BS"), "/W"), borderWidth);
    if (width <= 0) {
        return {};
    }
    Color color = annotationColor(annotation, highlight ? Color(255, 255, 0) : Color(0, 0, 0));
    Elements elements;
    for (auto list: lists.getArrayAsVector()) {
        auto path = points(list, geometry);
        if (!path) {
            return {};  // Consume the annotation only if all of its paths can be represented.
        }
        if (lists.getArrayNItems() == 1 && path->size() <= 12) {
            useDrawnCurve(annotation, geometry, *path);
        }
        elements.push_back(makeStroke(std::move(*path), width, color, highlight, StrokeCapStyle::ROUND));
    }
    return elements;
}

Elements textHighlight(Object annotation, const PageGeometry& geometry) {
    auto quads = points(key(annotation, "/QuadPoints"), geometry);
    if (!quads || quads->size() % 4 != 0) {
        return {};
    }
    Elements elements;
    const Color color = annotationColor(annotation, Color(255, 255, 0));
    for (size_t i = 0; i < quads->size(); i += 4) {
        Point a = (*quads)[i], b = (*quads)[i + 1], c = (*quads)[i + 2], d = (*quads)[i + 3];
        // Adobe's Z order and the PDF spec's perimeter order both occur in the wild.
        if (a.lineLengthTo(c) + b.lineLengthTo(d) > a.lineLengthTo(d) + b.lineLengthTo(c)) {
            std::swap(c, d);
        }
        const Point start = a.relativeLineTo(c, .5), end = b.relativeLineTo(d, .5);
        const auto length = start.lineLengthTo(end);
        if (length <= 0) {
            return {};
        }
        const double width = std::abs((end.x - start.x) * (c.y - a.y) - (end.y - start.y) * (c.x - a.x)) / length;
        if (!std::isfinite(width) || width <= 0) {
            return {};
        }
        elements.push_back(makeStroke({start, end}, width, color, true, StrokeCapStyle::BUTT));
    }
    return elements;
}

template <class Import>
ElementPtr importBox(Object annotation, const PageGeometry& geometry, Import import) {
    auto rect = rectangle(key(annotation, "/Rect"));
    if (!rect) {
        return {};
    }
    Point a = geometry.map(rect->llx, rect->lly);
    Point b = geometry.map(rect->urx, rect->ury);
    return import(annotation, geometry.rotation, std::min(a.x, b.x), std::min(a.y, b.y), std::abs(a.x - b.x),
                  std::abs(a.y - b.y));
}

void convertPage(QPDFPageObjectHelper& page, GoodnotesPdfImportResult& result) {
    auto& output = result.pages.emplace_back();
    Object pageObject = page.getObjectHandle();
    auto annots = key(pageObject, "/Annots");
    if (!annots.isArray()) {
        return;
    }
    auto geometry = pageGeometry(page);
    std::vector<Object> keep;
    std::set<QPDFObjGen> converted;
    for (auto annotation: annots.getArrayAsVector()) {
        const auto flags = key(annotation, "/F");
        const auto f = flags.isInteger() ? flags.getIntValue() : 0;
        auto subtype = key(annotation, "/Subtype");
        Elements elements;
        if (geometry && !(f & (1 | 2 | 8 | 32)) && (!(f & 16) || !geometry->rotation) &&
            key(annotation, "/OC").isNull()) {
            if (subtype.isNameAndEquals("/Ink")) {
                bool highlight = highlighterInk(annotation);
                elements = ink(annotation, *geometry, highlight);
                (highlight ? result.highlighters : result.pens) += elements.size();
            } else if (subtype.isNameAndEquals("/Highlight")) {
                elements = textHighlight(annotation, *geometry);
                result.highlighters += elements.size();
            } else if (subtype.isNameAndEquals("/Stamp")) {
                if (auto image = importBox(annotation, *geometry, goodnotes::importImageStamp)) {
                    elements.push_back(std::move(image));
                    ++result.images;
                }
            } else if (subtype.isNameAndEquals("/FreeText")) {
                if (auto text = importBox(annotation, *geometry, goodnotes::importTextBox)) {
                    elements.push_back(std::move(text));
                    ++result.textBoxes;
                }
            }
        }
        if (elements.empty()) {
            keep.push_back(annotation);
        } else {
            output.insert(output.end(), std::make_move_iterator(elements.begin()), std::make_move_iterator(elements.end()));
            if (annotation.isIndirect()) {
                converted.insert(annotation.getObjGen());
            }
        }
    }
    if (keep.size() != static_cast<size_t>(annots.getArrayNItems())) {
        std::erase_if(keep, [&](Object a) {
            auto parent = key(a, "/Parent");
            return key(a, "/Subtype").isNameAndEquals("/Popup") && parent.isIndirect() && converted.count(parent.getObjGen());
        });
        pageObject.replaceKey("/Annots", Object::newArray(keep));
    }
    result.retained += keep.size();
}
}  // namespace
#endif

GoodnotesPdfImportResult importGoodnotesPdf(const fs::path& source, const fs::path& stagedBackground) {
#ifdef ENABLE_QPDF
    QPDF pdf;
    pdf.processFile(reinterpret_cast<const char*>(source.u8string().c_str()));
    GoodnotesPdfImportResult result;
    for (auto& page: QPDFPageDocumentHelper(pdf).getAllPages()) {
        convertPage(page, result);
    }
    if (result.pages.empty()) {
        throw std::runtime_error("The PDF has no pages.");
    }
    result.background = source;
    if (std::any_of(result.pages.begin(), result.pages.end(), [](const auto& page) { return !page.empty(); })) {
        QPDFWriter writer(pdf, reinterpret_cast<const char*>(stagedBackground.u8string().c_str()));
        writer.write();
        result.background = stagedBackground;
    }
    return result;
#else
    throw std::runtime_error("This build does not include QPDF support.");
#endif
}
