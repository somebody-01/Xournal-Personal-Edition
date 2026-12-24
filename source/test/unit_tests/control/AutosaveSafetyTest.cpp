// SPDX-License-Identifier: GPL-2.0-or-later
#include <memory>
#include <mutex>
#include <system_error>

#include <config-test.h>
#include <glib.h>
#include <gtest/gtest.h>

#include "control/jobs/AutosaveJob.h"
#include "control/xojfile/LoadHandler.h"
#include "model/Document.h"
#include "model/Layer.h"
#include "model/Stroke.h"
#include "model/XojPage.h"
#include "undo/UndoRedoHandler.h"
#include "util/PathUtil.h"

namespace {
class Edit final: public UndoAction {
public:
    Edit(): UndoAction("test") {}
    bool undo(Control*) override { return true; }
    bool redo(Control*) override { return true; }
    std::string getText() override { return {}; }
};

class AutosaveSafetyTest: public ::testing::Test {
protected:
    void SetUp() override {
        std::unique_ptr<gchar, decltype(&g_free)> path(g_dir_make_tmp("xournal-autosave-test-XXXXXX", nullptr), g_free);
        ASSERT_TRUE(path);
        folder = Util::fromGFilename(path.get());
        doc = reader.loadDocument(GET_TESTFILE(u8"packaged_xopp/audioAttachment/new.xopp"));
        ASSERT_TRUE(doc) << reader.getLastError();
        doc->setFilepath(folder / "recording.xopp");
        undo.addUndoAction(std::make_unique<Edit>());
        generation = undo.getDocumentGeneration();
    }

    void TearDown() override {
        if (!folder.empty()) {
            std::error_code ec;
            fs::remove_all(folder, ec);
            EXPECT_FALSE(ec) << ec.message();
        }
    }

    fs::path save() { return AutosaveJob::writeSnapshot(*doc, undo, generation); }
    LoadHandler reader;
    std::unique_ptr<Document> doc;
    fs::path folder;
    UndoRedoHandler undo{nullptr};
    std::uint64_t generation{};
};

TEST_F(AutosaveSafetyTest, QueuedSnapshotWaitsUntilLayerContentsAreRestored) {
    const auto previous = save();
    ASSERT_TRUE(fs::is_regular_file(previous));
    const auto before = Util::readString(previous, false, std::ios::binary);
    ASSERT_TRUE(before);
    undo.addUndoAction(std::make_unique<Edit>());
    auto* layer = doc->getPage(0)->getSelectedLayer();
    {
        Document::LayerEdit selection(*doc);
        auto removed = layer->clearNoFree();
        ASSERT_FALSE(removed.empty());
        {
            Document::LayerEdit replacement(*doc);
            EXPECT_TRUE(save().empty());
        }
        EXPECT_TRUE(save().empty());
        EXPECT_TRUE(undo.isChangedAutosave());
        EXPECT_EQ(Util::readString(previous, false, std::ios::binary), before);
        for (auto& e: removed) {
            layer->addElement(std::move(e));
        }
    }
    ASSERT_EQ(save(), previous);
    EXPECT_FALSE(undo.isChangedAutosave());
    LoadHandler check;
    auto recovered = check.loadDocument(previous);
    ASSERT_TRUE(recovered) << check.getLastError();
    ASSERT_EQ(recovered->getAudioAttachments().size(), 1U);
    ASSERT_EQ(recovered->getPage(0)->getSelectedLayer()->getElementsView().size(), 1U);
}

TEST_F(AutosaveSafetyTest, FailedWritePreservesLastSnapshotAndRetriesWithoutAnotherEdit) {
    const auto previous = save();
    const auto before = Util::readString(previous, false, std::ios::binary);
    ASSERT_TRUE(before);
    ASSERT_EQ(doc->getAudioAttachments().size(), 1U);
    const auto tmp = *doc->getAudioAttachments().front().source;
    const auto moved = folder / "unavailable.ogg";
    undo.addUndoAction(std::make_unique<Edit>());
    fs::rename(tmp, moved);
    EXPECT_THROW(save(), std::exception);
    EXPECT_TRUE(undo.isChangedAutosave());
    EXPECT_EQ(Util::readString(previous, false, std::ios::binary), before);
    fs::rename(moved, tmp);
    ASSERT_EQ(save(), previous);
    EXPECT_FALSE(undo.isChangedAutosave());
}

TEST_F(AutosaveSafetyTest, PublicationFailureCanRetryAndDoesNotRemoveDestination) {
    const auto target = save();
    ASSERT_TRUE(fs::remove(target));
    ASSERT_TRUE(fs::create_directory(target));
    undo.addUndoAction(std::make_unique<Edit>());
    EXPECT_THROW(save(), fs::filesystem_error);
    EXPECT_TRUE(fs::is_directory(target));
    EXPECT_TRUE(undo.isChangedAutosave());
    ASSERT_TRUE(fs::remove(target));
    EXPECT_EQ(save(), target);
    EXPECT_FALSE(undo.isChangedAutosave());
}

TEST_F(AutosaveSafetyTest, LateCompletionCannotMarkNewChangesOrAnotherDocumentSaved) {
    const auto first = undo.getAutosaveRevision();
    undo.addUndoAction(std::make_unique<Edit>());
    undo.documentAutosaved(first);
    EXPECT_TRUE(undo.isChangedAutosave());
    ASSERT_FALSE(save().empty());
    undo.undo();
    EXPECT_TRUE(undo.isChangedAutosave());
    ASSERT_FALSE(save().empty());
    undo.redo();
    EXPECT_TRUE(undo.isChangedAutosave());
    undo.clearContents();
    EXPECT_TRUE(save().empty());
    undo.documentAutosaved(first);
    EXPECT_FALSE(undo.isChangedAutosave());
    undo.addUndoAction(std::make_unique<Edit>());
    EXPECT_TRUE(save().empty());
    EXPECT_TRUE(undo.isChangedAutosave());
}
}  // namespace
