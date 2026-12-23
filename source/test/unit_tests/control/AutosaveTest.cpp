// SPDX-License-Identifier: GPL-2.0-or-later
#include <ios>
#include <memory>
#include <system_error>
#include <utility>

#include <config-test.h>
#include <glib.h>
#include <gtest/gtest.h>

#include "control/xojfile/LoadHandler.h"
#include "control/xojfile/SaveHandler.h"
#include "model/Document.h"
#include "model/DocumentHandler.h"
#include "model/Stroke.h"
#include "model/Text.h"
#include "model/XojPage.h"
#include "util/PathUtil.h"

namespace {
class AutosaveTest: public ::testing::Test {
protected:
    void SetUp() override {
        std::unique_ptr<gchar, decltype(&g_free)> dir(g_dir_make_tmp("xournal-autosave-XXXXXX", nullptr), g_free);
        ASSERT_NE(dir, nullptr);
        folder = Util::fromGFilename(dir.get());
        journal = folder / "note.xopp";
        sidecar = folder / "note.xopp.bg.pdf";
    }

    void TearDown() override {
        if (!folder.empty()) {
            std::error_code error;
            fs::remove_all(folder, error);
            EXPECT_FALSE(error) << error.message();
        }
    }

    void checkAttachedRecovery(std::unique_ptr<Document> doc) {
        ASSERT_TRUE(doc->isAttachPdf());
        ASSERT_EQ(doc->getPageCount(), 2U);
        auto annotation = std::make_unique<Text>();
        annotation->setText("Unsaved annotation");
        doc->getPage(1)->getSelectedLayer()->addElement(std::move(annotation));

        const auto autosave = folder / ".note.autosave.xopp";
        const auto temporary = folder / ".note.autosave.xopp~";
        {
            SaveHandler handler;
            handler.prepareAutosave(doc.get(), autosave);
            // The document may close while the background job is still writing its snapshot.
            doc.reset();
            handler.saveTo(temporary);
            ASSERT_TRUE(handler.getErrorMessage().empty()) << handler.getErrorMessage();
        }
        fs::rename(temporary, autosave);
        EXPECT_FALSE(fs::exists(folder / ".note.autosave.xopp~.bg.pdf"));
        EXPECT_FALSE(fs::exists(folder / ".note.autosave.xopp.bg.pdf"));

        // Recover the autosave alone, without any other files from the original folder.
        const auto recovered = folder / "recovered" / "copy.xopp";
        fs::create_directory(recovered.parent_path());
        fs::rename(autosave, recovered);
        LoadHandler reader;
        auto copy = reader.loadDocument(recovered);
        ASSERT_TRUE(copy) << reader.getLastError();
        ASSERT_TRUE(copy->hasEmbeddedPdf());
        ASSERT_EQ(copy->getPdfPageCount(), 2U);
        ASSERT_EQ(copy->getPageCount(), 2U);
        EXPECT_EQ(copy->getPage(1)->getPdfPageNr(), 1U);
        const auto elements = copy->getPage(1)->getSelectedLayer()->getElementsView();
        ASSERT_EQ(elements.size(), 1U);
        const auto* text = dynamic_cast<const Text*>(elements.front());
        ASSERT_NE(text, nullptr);
        EXPECT_EQ(text->getText(), "Unsaved annotation");
    }

    const fs::path fixtures = GET_TESTFILE(u8"packaged_xopp/pdfBackground");
    fs::path folder, journal, sidecar;
};

TEST_F(AutosaveTest, EmbeddedPdfStaysInsideJournal) {
    fs::copy_file(fixtures / "new.xopp", journal);
    LoadHandler reader;
    auto doc = reader.loadDocument(journal);
    ASSERT_TRUE(doc) << reader.getLastError();
    ASSERT_TRUE(doc->hasEmbeddedPdf());
    // This fixture predates the fileversion attribute, so the loader clears its path.
    doc->setFilepath(journal);
    checkAttachedRecovery(std::move(doc));
    EXPECT_FALSE(fs::exists(sidecar));
}

TEST_F(AutosaveTest, LegacyAttachmentIsPreserved) {
    fs::copy_file(fixtures / "old.xopp", journal);
    fs::copy_file(fixtures / "old.xopp.bg.pdf", sidecar);
    const auto original = Util::readString(sidecar, false, std::ios::binary);
    ASSERT_TRUE(original);
    LoadHandler reader;
    auto doc = reader.loadDocument(journal);
    ASSERT_TRUE(doc) << reader.getLastError();
    ASSERT_FALSE(doc->hasEmbeddedPdf());
    checkAttachedRecovery(std::move(doc));
    EXPECT_EQ(Util::readString(sidecar, false, std::ios::binary), original);
}

TEST_F(AutosaveTest, NewAttachmentDoesNotCreateSidecar) {
    const auto source = folder / "source.pdf";
    fs::copy_file(fixtures / "old.xopp.bg.pdf", source);
    DocumentHandler events;
    auto doc = std::make_unique<Document>(&events);
    ASSERT_TRUE(doc->readPdf(source, /*initPages=*/true, /*attachToDocument=*/true));
    doc->setFilepath(journal);
    checkAttachedRecovery(std::move(doc));
    EXPECT_FALSE(fs::exists(sidecar));
    EXPECT_FALSE(fs::exists(journal));
}

TEST_F(AutosaveTest, MissingAttachmentDoesNotReplaceRecovery) {
    fs::copy_file(fixtures / "old.xopp", journal);
    LoadHandler reader;
    auto doc = reader.loadDocument(journal);
    ASSERT_TRUE(doc) << reader.getLastError();
    ASSERT_TRUE(reader.isAttachedPdfMissing());

    const auto autosave = folder / ".note.autosave.xopp";
    fs::copy_file(fixtures / "new.xopp", autosave);
    const auto previous = Util::readString(autosave, false, std::ios::binary);
    ASSERT_TRUE(previous);
    SaveHandler handler;
    handler.prepareAutosave(doc.get(), autosave);
    handler.saveTo(autosave);
    EXPECT_FALSE(handler.getErrorMessage().empty());
    EXPECT_EQ(Util::readString(autosave, false, std::ios::binary), previous);
    EXPECT_FALSE(fs::exists(sidecar));
}

TEST_F(AutosaveTest, UnnamedPdfKeepsOfflineAudioLinkedAcrossRecoveryAndResave) {
    DocumentHandler events;
    Document doc(&events);
    ASSERT_TRUE(doc.readPdf(fixtures / "old.xopp.bg.pdf", true, true));
    ASSERT_TRUE(doc.getFilepath().empty());
    const auto audio = folder / "offline.wav";
    auto note = std::make_unique<Text>();
    note->setText("Recorded annotation");
    note->setTimestamp(4321);
    note->setAudioFilename(audio);
    doc.getPage(0)->getSelectedLayer()->addElement(std::move(note));

    const auto recovery = folder / "recovery.xopp";
    SaveHandler handler;
    handler.prepareAutosave(&doc, recovery);
    handler.saveTo(recovery);
    ASSERT_TRUE(handler.getErrorMessage().empty()) << handler.getErrorMessage();
    LoadHandler reader;
    auto copy = reader.loadDocument(recovery);
    ASSERT_TRUE(copy) << reader.getLastError();
    ASSERT_TRUE(copy->hasEmbeddedPdf());
    auto stroke = std::make_unique<Stroke>();
    stroke->setWidth(1);
    stroke->setPointVector({{10, 20}, {30, 40}});
    stroke->setAudioFilename("recording.ogg");
    stroke->setTimestamp(1234);
    copy->getPage(1)->getSelectedLayer()->addElement(std::move(stroke));
    handler.prepareSave(copy.get(), journal);
    handler.saveTo(journal);
    ASSERT_TRUE(handler.getErrorMessage().empty()) << handler.getErrorMessage();
    LoadHandler reopened;
    auto saved = reopened.loadDocument(journal);
    ASSERT_TRUE(saved) << reopened.getLastError();
    auto elements = saved->getPage(0)->getSelectedLayer()->getElementsView();
    ASSERT_EQ(elements.size(), 1U);
    auto* text = dynamic_cast<const Text*>(elements.front());
    ASSERT_NE(text, nullptr);
    EXPECT_EQ(text->getAudioFilename(), audio);
    EXPECT_EQ(text->getTimestamp(), 4321U);
    EXPECT_EQ(text->getText(), "Recorded annotation");
    auto strokes = saved->getPage(1)->getSelectedLayer()->getElementsView();
    ASSERT_EQ(strokes.size(), 1U);
    auto* recorded = dynamic_cast<const Stroke*>(strokes.front());
    ASSERT_NE(recorded, nullptr);
    EXPECT_EQ(recorded->getAudioFilename(), fs::path("recording.ogg"));
    EXPECT_EQ(recorded->getTimestamp(), 1234U);
    EXPECT_FALSE(fs::exists(sidecar));
}

TEST_F(AutosaveTest, LinkedPdfRemainsLinked) {
    const auto source = folder / "source.pdf";
    fs::copy_file(fixtures / "old.xopp.bg.pdf", source);
    DocumentHandler events;
    Document doc(&events);
    ASSERT_TRUE(doc.readPdf(source, /*initPages=*/true, /*attachToDocument=*/false));
    doc.setFilepath(journal);
    const auto autosave = folder / ".note.autosave.xopp";
    SaveHandler handler;
    handler.prepareAutosave(&doc, autosave);
    handler.saveTo(autosave);
    ASSERT_TRUE(handler.getErrorMessage().empty()) << handler.getErrorMessage();

    LoadHandler reader;
    auto copy = reader.loadDocument(autosave);
    ASSERT_TRUE(copy) << reader.getLastError();
    EXPECT_FALSE(copy->isAttachPdf());
    EXPECT_TRUE(fs::equivalent(copy->getPdfFilepath(), source));
    EXPECT_EQ(copy->getPdfPageCount(), 2U);
    EXPECT_FALSE(fs::exists(sidecar));
}
}  // namespace
