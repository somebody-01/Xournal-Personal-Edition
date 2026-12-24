// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include <cairo.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <zip.h>

#include "filesystem.h"

class ProgressListener;
class XmlNode;
class XojPdfDocument;

// Writes the ZIP container already supported by Xournal++'s document reader.
class JournalPackage {
public:
    explicit JournalPackage(const fs::path& path);
    ~JournalPackage();
    void addXml(XmlNode& root, ProgressListener* listener);
    void addPdf(const XojPdfDocument& pdf);
    void addFile(const std::string& name, const fs::path& path, zip_int32_t compression = ZIP_CM_STORE);
    void addRecording(const std::string& name, const fs::path& path, std::uintmax_t size, std::uint32_t crc);
    void addImage(const std::string& name, const GdkPixbuf* image);
    void addPreview(cairo_surface_t* preview);
    void commit();

private:
    void add(const std::string& name, zip_source_t* source, zip_int32_t compression);
    fs::path scratch;
    std::unique_ptr<zip_t, decltype(&zip_discard)> archive{nullptr, zip_discard};
};
