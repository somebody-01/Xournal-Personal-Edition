// SPDX-License-Identifier: GPL-2.0-or-later
#include "JournalPackage.h"

#include <fstream>
#include <stdexcept>
#include <string_view>

#include <glib.h>

#include "config.h"
#include "control/xml/XmlNode.h"
#include "pdf/base/XojPdfDocument.h"
#include "util/OutputStream.h"
#include "util/PathUtil.h"
#include "util/i18n.h"

namespace {
// XML may contain hundreds of MB of base64 image data. Spool it rather than keeping
// a second, uncompressed copy of the entire journal in memory while libzip writes.
class XmlFileStream final: public OutputStream {
public:
    explicit XmlFileStream(const fs::path& path): file(path, std::ios::binary) {
        if (!file) {
            throw std::runtime_error("Could not create temporary journal XML");
        }
    }
    void write(const char* data, size_t size) override { file.write(data, static_cast<std::streamsize>(size)); }
    void close() override {
        file.close();
        if (!file) {
            throw std::runtime_error("Could not write temporary journal XML");
        }
    }
private:
    std::ofstream file;
};
}  // namespace

JournalPackage::JournalPackage(const fs::path& path) {
    int error;
    archive.reset(zip_open(char_cast(path.u8string().c_str()), ZIP_CREATE | ZIP_TRUNCATE, &error));
    if (!archive) {
        zip_error_t detail;
        zip_error_init_with_code(&detail, error);
        std::string message = zip_error_strerror(&detail);
        zip_error_fini(&detail);
        throw std::runtime_error(message);
    }
    static constexpr std::string_view mime = "application/xournal++\n";
    static const std::string version = "current=" + std::to_string(FILE_FORMAT_VERSION) + "\nmin=4\n";
    add("mimetype", zip_source_buffer(archive.get(), mime.data(), mime.size(), 0), ZIP_CM_STORE);
    add("META-INF/version", zip_source_buffer(archive.get(), version.data(), version.size(), 0), ZIP_CM_STORE);
    std::unique_ptr<gchar, decltype(&g_free)> dir(g_dir_make_tmp("xournal-package-XXXXXX", nullptr), g_free);
    if (!dir) {
        throw std::runtime_error("Could not create temporary journal directory");
    }
    scratch = Util::fromGFilename(dir.get());
}

JournalPackage::~JournalPackage() {
    archive.reset();  // Release libzip file sources before deleting the temporary directory (Windows).
    std::error_code ignored;
    fs::remove_all(scratch, ignored);
}

void JournalPackage::add(const std::string& name, zip_source_t* source, zip_int32_t compression) {
    if (!source) {
        throw std::runtime_error(zip_strerror(archive.get()));
    }
    auto index = zip_file_add(archive.get(), name.c_str(), source, ZIP_FL_ENC_UTF_8);
    if (index < 0) {
        zip_source_free(source);
        throw std::runtime_error(zip_strerror(archive.get()));
    }
    if (zip_set_file_compression(archive.get(), static_cast<zip_uint64_t>(index), compression, 0) != 0) {
        throw std::runtime_error(zip_strerror(archive.get()));
    }
}

void JournalPackage::addFile(const std::string& name, const fs::path& path, zip_int32_t compression) {
    add(name, zip_source_file(archive.get(), char_cast(path.u8string().c_str()), 0, ZIP_LENGTH_TO_END), compression);
}

void JournalPackage::addXml(XmlNode& root, ProgressListener* listener) {
    auto path = scratch / "content.xml";
    XmlFileStream xml(path);
    static constexpr std::string_view declaration = "<?xml version=\"1.0\" standalone=\"no\"?>\n";
    xml.write(declaration.data(), declaration.size());
    root.writeOut(&xml, listener);
    xml.close();
    addFile("content.xml", path, ZIP_CM_DEFLATE);
}

void JournalPackage::addPdf(const XojPdfDocument& pdf) {
    if (!pdf.isLoaded()) {
        throw std::runtime_error(_("PDF background missing"));
    }
    const auto path = scratch / "bg.pdf";
    GError* error = nullptr;
    if (!pdf.save(path, &error) || error) {
        std::string message = error ? error->message : "Could not embed the PDF background";
        g_clear_error(&error);
        throw std::runtime_error(message);
    }
    addFile("attachments/bg.pdf", path);
}

void JournalPackage::addImage(const std::string& name, const GdkPixbuf* image) {
    auto path = scratch / fs::path(name).filename();
    if (!gdk_pixbuf_save(const_cast<GdkPixbuf*>(image), Util::toGFilename(path).c_str(), "png", nullptr, nullptr)) {
        throw std::runtime_error("Could not write background image to journal");
    }
    addFile(name, path);
}

void JournalPackage::addPreview(cairo_surface_t* preview) {
    auto path = scratch / "thumbnail.png";
    if (cairo_surface_write_to_png(preview, char_cast(path.u8string().c_str())) != CAIRO_STATUS_SUCCESS) {
        throw std::runtime_error("Could not write journal preview");
    }
    addFile("thumbnails/thumbnail.png", path);
}

void JournalPackage::commit() {
    // libzip writes a temporary file and replaces the original only on successful close.
    if (zip_close(archive.get()) != 0) {
        throw std::runtime_error(zip_strerror(archive.get()));
    }
    archive.release();
}
