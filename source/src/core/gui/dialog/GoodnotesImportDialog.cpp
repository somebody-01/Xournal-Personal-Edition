#include "GoodnotesImportDialog.h"

#include <stdexcept>
#include <utility>

#include "control/Control.h"
#include "control/jobs/BlockingJob.h"
#include "control/jobs/XournalScheduler.h"
#include "control/xojfile/GoodnotesImportOperation.h"
#include "gui/dialog/FileChooserFiltersHelper.h"
#include "gui/dialog/XojOpenDlg.h"
#include "gui/dialog/XojSaveDlg.h"
#include "util/PathUtil.h"
#include "util/PopupWindowWrapper.h"
#include "util/XojMsgBox.h"
#include "util/i18n.h"

namespace {
class ImportJob final: public BlockingJob {
public:
    ImportJob(Control* control, fs::path source, fs::path target):
            BlockingJob(control, _("Importing Goodnotes PDF…")), source(std::move(source)), target(std::move(target)) {}

private:
    void run() override {
        try {
            stats = importGoodnotesPdfToXopp(source, target);
        } catch (const std::exception& e) {
            error = e.what();
        }
        callAfterRun();
    }

    void afterRun() override {
        if (!error.empty()) {
            XojMsgBox::showErrorToUser(control->getGtkWindow(), error);
            return;
        }
        std::string summary = FS(_F("Pen strokes: {1}\nHighlighter strokes: {2}\nMovable images: {3}\nEditable text boxes: {4}")
                                 % stats.pens % stats.highlighters % stats.images % stats.textBoxes);
        if (stats.retained != 0) {
            summary += "\n" + FS(_F("Other PDF annotations kept in the background: {1}") % stats.retained);
        }
        if (stats.pens == 0 && stats.highlighters == 0 && stats.images == 0 && stats.textBoxes == 0) {
            summary += "\n" + std::string(_("The pages were imported as backgrounds. No editable handwriting, highlighting, images or text boxes were found."));
        }
        summary += "\n\n" + FS(_F("Journal saved to {1}") % target.u8string());
        // Resolve unsaved edits at replacement time, including edits made during conversion.
        // Cancelling keeps the current journal open; the converted file is still available.
        control->close([ctrl = control, path = target, summary = std::move(summary)](bool safeToReplace) {
            auto showResult = [window = ctrl->getGtkWindow(), summary](bool) {
                XojMsgBox::showMessageToUser(window, _("Goodnotes PDF imported"), summary, GTK_MESSAGE_INFO);
            };
            if (safeToReplace) {
                ctrl->openFileWithoutSavingTheCurrentDocument(path, false, -1, std::move(showResult));
            } else {
                showResult(false);
            }
        });
    }

    fs::path source, target;
    GoodnotesImportStats stats;
    std::string error;
};

bool destinationExists(const fs::path& journal) {
    return fs::exists(journal);
}

void chooseDestination(Control* control, fs::path source) {
    auto* parent = control->getGtkWindow();
    auto suggested = source;
    suggested.replace_extension(".xopp");
    try {
        for (size_t n = 2; destinationExists(suggested); ++n) {
            suggested = source.parent_path() / source.stem();
            suggested += " (" + std::to_string(n) + ").xopp";
        }
    } catch (const fs::filesystem_error& e) {
        XojMsgBox::showErrorToUser(parent, e.what());
        return;
    }

    auto validate = [parent](fs::path& candidate, const char*) {
        Util::clearExtensions(candidate);
        candidate += ".xopp";
        try {
            if (!destinationExists(candidate)) {
                return true;
            }
            XojMsgBox::showErrorToUser(parent, _("A journal already uses this name. Choose another name."));
        } catch (const fs::filesystem_error& e) {
            XojMsgBox::showErrorToUser(parent, e.what());
        }
        return false;
    };
    auto saveAt = [control, source = std::move(source)](std::optional<fs::path> path) {
        if (!path) {
            return;
        }
        auto* job = new ImportJob(control, source, std::move(*path));
        control->getScheduler()->addJob(job, JOB_PRIORITY_URGENT);
        job->unref();
    };
    auto popup = xoj::popup::PopupWindowWrapper<xoj::SaveExportDialog>(control->getSettings(), std::move(suggested),
                    _("Save Imported Journal"), _("Save"), std::move(validate), std::move(saveAt));
    xoj::addFilterXopp(GTK_FILE_CHOOSER(popup.getPopup()->getWindow()));
    popup.show(parent);
}
}  // namespace

void askToImportGoodnotesPdf(Control* control) {
    xoj::OpenDlg::showGoodnotesPdfDialog(control->getGtkWindow(), control->getSettings(),
            [control](fs::path chosen) { chooseDestination(control, std::move(chosen)); });
}
