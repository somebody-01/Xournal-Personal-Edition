/*
 * Xournal++
 *
 * Autosave job
 *
 * @author Xournal++ Team
 * https://github.com/xournalpp/xournalpp
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <cstdint>
#include <string>  // for string

#include "Job.h"  // for Job, JobType
#include "filesystem.h"

class Control;
class Document;
class UndoRedoHandler;

class AutosaveJob: public Job {
public:
    AutosaveJob(Control* control);

protected:
    ~AutosaveJob() override;

public:
    void run() override;
    void afterRun() override;

    JobType getType() override;

    /// Returns the committed recovery path, or an empty path when deferred.
    /// File errors are reported to the caller without retiring the dirty revision.
    static fs::path writeSnapshot(Document& doc, UndoRedoHandler& undo, std::uint64_t generation);

private:
    Control* control = nullptr;
    const std::uint64_t generation;
    std::string error;
};
