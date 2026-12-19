#include "GoodnotesImportOperation.h"

#include <memory>
#include <stdexcept>
#include <string>

#include <glib.h>
#ifdef _WIN32
#include <windows.h>
#endif

#include "control/xojfile/GoodnotesPdfImport.h"
#include "control/xojfile/SaveHandler.h"
#include "model/Document.h"
#include "model/DocumentHandler.h"
#include "model/Layer.h"
#include "model/XojPage.h"
#include "util/i18n.h"

namespace {
struct StagingArea {
    explicit StagingArea(const fs::path& parent) {
        std::unique_ptr<char, decltype(&g_free)> id(g_uuid_string_random(), &g_free);
        path = parent / (std::string(".xopp-import-") + id.get());
        journal = path / "note.xopp";
        background = path / "note.xopp.bg.pdf";
        if (!fs::create_directory(path)) {
            throw std::runtime_error(_("Could not create the temporary import directory."));
        }
    }

    ~StagingArea() {
        std::error_code ignored;
        fs::remove(journal, ignored);
        fs::remove(background, ignored);
        fs::remove(path, ignored);
    }
    fs::path path, journal, background;
};

// Staging on the destination volume allows publication without exposing a partial file.
// Never replace a journal created by a concurrent import.
void publishNewFile(const fs::path& staged, const fs::path& dest) {
#ifdef _WIN32
    if (!MoveFileExW(staged.c_str(), dest.c_str(), MOVEFILE_WRITE_THROUGH)) {
        throw fs::filesystem_error(_("Could not publish the imported file"), dest,
                                   std::error_code(static_cast<int>(GetLastError()), std::system_category()));
    }
#else
    fs::create_hard_link(staged, dest);
#endif
}
}  // namespace

GoodnotesImportStats importGoodnotesPdfToXopp(const fs::path& sourcePdf, const fs::path& destinationXopp) {
    if (destinationXopp.extension() != ".xopp") {
        throw std::runtime_error(_("Choose a new file with the .xopp extension."));
    }
    const auto journal = fs::absolute(destinationXopp);
    if (fs::exists(journal)) {
        throw std::runtime_error(_("A journal already uses this name. Choose another name."));
    }
    StagingArea staged(journal.parent_path());
    auto result = importGoodnotesPdf(sourcePdf, staged.background);
    {
        DocumentHandler events;
        Document doc(&events);
        if (!doc.readEmbeddedPdf(std::make_shared<const fs::path>(result.background), true)) {
            throw std::runtime_error(doc.getLastErrorMsg());
        }
        if (doc.getPageCount() != result.pages.size()) {
            throw std::runtime_error(_("The imported objects do not match the PDF page count."));
        }
        for (size_t page = 0; page < result.pages.size(); ++page) {
            auto* layer = doc.getPage(page)->getSelectedLayer();
            for (auto& element: result.pages[page]) {
                layer->addElement(std::move(element));
            }
        }
        doc.setFilepath(staged.journal);
        SaveHandler save;
        save.prepareSave(&doc, staged.journal);
        save.saveTo(staged.journal);
        if (!save.getErrorMessage().empty()) {
            throw std::runtime_error(save.getErrorMessage());
        }
    }
    publishNewFile(staged.journal, journal);
    return {result.pens, result.highlighters, result.images, result.textBoxes, result.retained};
}
