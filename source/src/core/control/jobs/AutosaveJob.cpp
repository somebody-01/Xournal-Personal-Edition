#include "AutosaveJob.h"

#include <exception>
#include <memory>
#include <shared_mutex>
#include <stdexcept>
#include <system_error>
#include <utility>

#include <glib.h>  // for g_message, g_warning

#include "control/Control.h"              // for Control
#include "control/jobs/Job.h"             // for JOB_TYPE_AUTOSAVE, JobType
#include "control/xojfile/SaveHandler.h"  // for SaveHandler
#include "model/Document.h"               // for Document
#include "undo/UndoRedoHandler.h"         // for UndoRedoHandler
#include "util/PathUtil.h"                // for clearExtensions, getAutosav...
#include "util/XojMsgBox.h"               // for XojMsgBox
#include "util/i18n.h"                    // for FS, _F

#include "filesystem.h"  // for path

#ifdef _WIN32
// Include after the application headers: Windows defines DELETE as a macro.
#include <windows.h>
#endif

namespace {
// Stage next to the recovery file for a single rename on the same volume.
// A write/rename failure must not remove the previous complete recovery file.
struct StagedAutosave {
    explicit StagedAutosave(const fs::path& target) {
        std::unique_ptr<char, decltype(&g_free)> id(g_uuid_string_random(), &g_free);
        path = target.parent_path() / (std::string(".xopp-autosave-") + id.get());
    }

    ~StagedAutosave() {
        std::error_code ignored;
        fs::remove(path, ignored);
    }

    void publish(const fs::path& target) const {
#ifdef _WIN32
        if (!MoveFileExW(path.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            throw fs::filesystem_error("MoveFileExW", path, target,
                                       std::error_code(static_cast<int>(GetLastError()), std::system_category()));
        }
#else
        fs::rename(path, target);
#endif
    }

    fs::path path;
};
}  // namespace

AutosaveJob::AutosaveJob(Control* control):
        control(control), generation(control->getUndoRedoHandler()->getDocumentGeneration()) {}

AutosaveJob::~AutosaveJob() = default;

void AutosaveJob::afterRun() {
    if (generation != control->getUndoRedoHandler()->getDocumentGeneration()) {
        return;
    }
    std::string msg = FS(_F("Error while autosaving: {1}") % this->error);
    XojMsgBox::showErrorToUser(control->getGtkWindow(), msg);
}

void AutosaveJob::run() {
    try {
        auto filepath = writeSnapshot(*control->getDocument(), *control->getUndoRedoHandler(), generation);
        if (!filepath.empty()) {
            control->setLastAutosaveFile(std::move(filepath));
        }
    } catch (const std::exception& e) {
        this->error = e.what();
        callAfterRun();
    }
}

auto AutosaveJob::writeSnapshot(Document& doc, UndoRedoHandler& undo, std::uint64_t generation) -> fs::path {
    SaveHandler handler;
    std::shared_lock lock(doc);
    const auto revision = undo.getAutosaveRevision();
    // The user can start a selection or change notebooks after enqueue.
    if (generation != undo.getDocumentGeneration() || !undo.isChangedAutosave() || doc.hasPendingLayerEdit()) {
        return {};
    }
    const auto original = doc.getFilepath();
    auto filepath = original;
    if (filepath.empty()) {
        filepath = Util::getAutosaveFilepath();
    } else {
        filepath.replace_filename(fs::path(".") += filepath.filename());
    }
    Util::clearExtensions(filepath);
    filepath += ".autosave.xopp";
    handler.prepareAutosave(&doc, filepath);
    lock.unlock();

    StagedAutosave staged(filepath);
    handler.saveTo(staged.path);
    if (!handler.getErrorMessage().empty()) {
        throw std::runtime_error(handler.getErrorMessage());
    }
    lock.lock();
    if (generation != undo.getDocumentGeneration() || doc.getFilepath() != original) {
        return {};
    }
    staged.publish(filepath);
    undo.documentAutosaved(revision);
    return filepath;
}

auto AutosaveJob::getType() -> JobType { return JOB_TYPE_AUTOSAVE; }
