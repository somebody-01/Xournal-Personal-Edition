// SPDX-License-Identifier: GPL-2.0-or-later
#include <ios>
#include <memory>
#include <system_error>
#include <utility>

#include <config-test.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <glib.h>
#include <gtest/gtest.h>

#include "control/xojfile/LoadHandler.h"
#include "control/xojfile/SaveHandler.h"
#include "model/BackgroundImage.h"
#include "model/Document.h"
#include "model/DocumentHandler.h"
#include "model/PageType.h"
#include "model/Stroke.h"
#include "model/Text.h"
#include "model/XojPage.h"
#include "util/OutputStream.h"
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

    static void checkBackground(const Document& doc) {
        ASSERT_TRUE(doc.hasEmbeddedPdf());
        ASSERT_EQ(doc.getPdfPageCount(), 2U);
        ASSERT_EQ(doc.getPageCount(), 2U);
        for (size_t i = 0; i < 2; ++i) {
            ASSERT_EQ(doc.getPage(i)->getPdfPageNr(), i);
            auto background = doc.getPdfPage(i);
            ASSERT_TRUE(background);
            EXPECT_FALSE(background->findText(i == 0 ? "Xournal" : "Page 2").empty());
        }
    }

    void checkRecovery(std::unique_ptr<Document> doc) {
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
        ASSERT_NO_FATAL_FAILURE(checkBackground(*copy));
        const auto elements = copy->getPage(1)->getSelectedLayer()->getElementsView();
        ASSERT_EQ(elements.size(), 1U);
        const auto* text = dynamic_cast<const Text*>(elements.front());
        ASSERT_NE(text, nullptr);
        EXPECT_EQ(text->getText(), "Unsaved annotation");
    }

    void checkManualSave(std::unique_ptr<Document> doc, const fs::path& source) {
        const auto original = Util::readString(source, false, std::ios::binary);
        ASSERT_TRUE(original);
        auto note = std::make_unique<Text>();
        note->setText("Page one");
        doc->getPage(0)->getSelectedLayer()->addElement(std::move(note));
        auto stroke = std::make_unique<Stroke>();
        stroke->setWidth(1);
        stroke->setPointVector({{10, 20}, {30, 40}});
        doc->getPage(1)->getSelectedLayer()->addElement(std::move(stroke));

        doc->setFilepath(journal);
        {
            SaveHandler handler;
            handler.prepareSave(doc.get(), journal);
            handler.saveTo(journal);
            ASSERT_TRUE(handler.getErrorMessage().empty()) << handler.getErrorMessage();
            handler.updateDocumentInfo(doc.get());
        }
        doc.reset();
        ASSERT_EQ(Util::readString(source, false, std::ios::binary), original);
        fs::rename(source, folder / "moved.pdf");

        // Transfer only the journal, then save another copy without the original PDF.
        const auto moved = folder / "elsewhere" / "moved.xopp";
        fs::create_directory(moved.parent_path());
        fs::rename(journal, moved);
        const auto second = folder / "second.xopp";
        {
            LoadHandler reader;
            auto copy = reader.loadDocument(moved);
            ASSERT_TRUE(copy) << reader.getLastError();
            ASSERT_NO_FATAL_FAILURE(checkBackground(*copy));
            SaveHandler saver;
            saver.prepareSave(copy.get(), second);
            saver.saveTo(second);
            ASSERT_TRUE(saver.getErrorMessage().empty()) << saver.getErrorMessage();
        }
        fs::remove(moved);
        LoadHandler reader;
        auto saved = reader.loadDocument(second);
        ASSERT_TRUE(saved) << reader.getLastError();
        ASSERT_NO_FATAL_FAILURE(checkBackground(*saved));
        const auto notes = saved->getPage(0)->getSelectedLayer()->getElementsView();
        ASSERT_EQ(notes.size(), 1U);
        auto* text = dynamic_cast<const Text*>(notes.front());
        ASSERT_NE(text, nullptr);
        EXPECT_EQ(text->getText(), "Page one");
        const auto marks = saved->getPage(1)->getSelectedLayer()->getElementsView();
        ASSERT_EQ(marks.size(), 1U);
        auto* ink = dynamic_cast<const Stroke*>(marks.front());
        ASSERT_NE(ink, nullptr);
        ASSERT_EQ(ink->getPointCount(), 2U);
        EXPECT_EQ(ink->getPoint(1).x, 30);
        EXPECT_EQ(ink->getPoint(1).y, 40);
        EXPECT_FALSE(fs::exists(folder / "second.xopp.bg.pdf"));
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
    checkRecovery(std::move(doc));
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
    checkRecovery(std::move(doc));
    EXPECT_EQ(Util::readString(sidecar, false, std::ios::binary), original);
}

TEST_F(AutosaveTest, NewAttachmentDoesNotCreateSidecar) {
    const auto source = folder / "source.pdf";
    fs::copy_file(fixtures / "old.xopp.bg.pdf", source);
    DocumentHandler events;
    auto doc = std::make_unique<Document>(&events);
    ASSERT_TRUE(doc->readPdf(source, /*initPages=*/true, /*attachToDocument=*/true));
    doc->setFilepath(journal);
    checkRecovery(std::move(doc));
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

TEST_F(AutosaveTest, LinkedPdfIsEmbeddedInRecovery) {
    const auto source = folder / "source.pdf";
    fs::copy_file(fixtures / "old.xopp.bg.pdf", source);
    DocumentHandler events;
    auto doc = std::make_unique<Document>(&events);
    ASSERT_TRUE(doc->readPdf(source, /*initPages=*/true, /*attachToDocument=*/false));
    doc->setFilepath(journal);
    checkRecovery(std::move(doc));
    EXPECT_FALSE(fs::exists(sidecar));
}

TEST_F(AutosaveTest, OpenedPdfSurvivesMovingAndResavingOnlyTheJournal) {
    const auto source = folder / u8"原始课件.pdf";
    fs::copy_file(fixtures / "old.xopp.bg.pdf", source);
    DocumentHandler events;
    auto doc = std::make_unique<Document>(&events);
    ASSERT_TRUE(doc->readPdf(source, /*initPages=*/true, /*attachToDocument=*/false));
    checkManualSave(std::move(doc), source);
    EXPECT_FALSE(fs::exists(sidecar));
}

TEST_F(AutosaveTest, AttachedPdfDoesNotReuseAnUnrelatedSidecar) {
    const auto source = folder / "lecture.pdf";
    fs::copy_file(fixtures / "old.xopp.bg.pdf", source);
    fs::copy_file(fixtures / "old.xopp", sidecar);
    const auto unrelated = Util::readString(sidecar, false, std::ios::binary);
    ASSERT_TRUE(unrelated);
    DocumentHandler events;
    auto doc = std::make_unique<Document>(&events);
    ASSERT_TRUE(doc->readPdf(source, /*initPages=*/true, /*attachToDocument=*/true));
    checkManualSave(std::move(doc), source);
    EXPECT_EQ(Util::readString(sidecar, false, std::ios::binary), unrelated);
}

TEST_F(AutosaveTest, SavingLegacyAttachmentEmbedsItWithoutChangingTheSidecar) {
    fs::copy_file(fixtures / "old.xopp", journal);
    fs::copy_file(fixtures / "old.xopp.bg.pdf", sidecar);
    LoadHandler reader;
    auto doc = reader.loadDocument(journal);
    ASSERT_TRUE(doc) << reader.getLastError();
    ASSERT_FALSE(doc->hasEmbeddedPdf());
    checkManualSave(std::move(doc), sidecar);
}

TEST_F(AutosaveTest, SavingOlderLinkedJournalEmbedsItsRelativePdf) {
    // This sample uses ../cjk/测试.pdf, like a journal saved next to a directory of handouts.
    const auto linked = folder / "notes" / "linked.xopp";
    const auto source = folder / "cjk" / u8"测试.pdf";
    fs::create_directory(linked.parent_path());
    fs::create_directory(source.parent_path());
    fs::copy_file(GET_TESTFILE(u8"load/relativePaths.xopp"), linked);
    fs::copy_file(GET_TESTFILE(u8"cjk/测试.pdf"), source);
    {
        LoadHandler reader;
        auto doc = reader.loadDocument(linked);
        ASSERT_TRUE(doc) << reader.getLastError();
        ASSERT_FALSE(doc->isAttachPdf());
        ASSERT_EQ(doc->getPdfPageCount(), 2U);
        SaveHandler writer;
        writer.prepareSave(doc.get(), linked);
        writer.saveTo(linked);
        ASSERT_TRUE(writer.getErrorMessage().empty()) << writer.getErrorMessage();
    }
    ASSERT_TRUE(fs::remove(source));
    LoadHandler reader;
    auto saved = reader.loadDocument(linked);
    ASSERT_TRUE(saved) << reader.getLastError();
    ASSERT_NO_FATAL_FAILURE(checkBackground(*saved));
    const auto notes = saved->getPage(0)->getSelectedLayer()->getElementsView();
    ASSERT_EQ(notes.size(), 4U);
    auto* text = dynamic_cast<const Text*>(notes.front());
    ASSERT_NE(text, nullptr);
    EXPECT_EQ(text->getText(), "Test");
}

TEST_F(AutosaveTest, AddingPdfKeepsExistingAudioInsidePackage) {
    LoadHandler reader;
    auto doc = reader.loadDocument(GET_TESTFILE(u8"packaged_xopp/audioAttachment/new.xopp"));
    ASSERT_TRUE(doc) << reader.getLastError();
    ASSERT_TRUE(doc->readPdf(fixtures / "old.xopp.bg.pdf", false, false));
    doc->getPage(0)->setBackgroundPdfPageNr(0);
    const auto audioFile = [](const Document& journal) {
        const auto elements = journal.getPage(0)->getSelectedLayer()->getElementsView();
        if (elements.size() == 0) {
            return fs::path{};
        }
        const auto* stroke = dynamic_cast<const Stroke*>(elements.front());
        return stroke && !stroke->hasExternalAudioLink() ? stroke->getAudioFilename() : fs::path{};
    };
    const auto original = audioFile(*doc);
    ASSERT_FALSE(original.empty());
    SaveHandler writer;
    writer.prepareSave(doc.get(), journal);
    writer.saveTo(journal);
    ASSERT_TRUE(writer.getErrorMessage().empty()) << writer.getErrorMessage();
    LoadHandler other;
    auto saved = other.loadDocument(journal);
    ASSERT_TRUE(saved) << other.getLastError();
    ASSERT_TRUE(saved->hasEmbeddedPdf());
    const auto recovered = audioFile(*saved);
    ASSERT_FALSE(recovered.empty());
    EXPECT_NE(original, recovered);
    EXPECT_EQ(Util::readString(original, false, std::ios::binary), Util::readString(recovered, false, std::ios::binary));
}

TEST_F(AutosaveTest, RelativeImageDoesNotChangeLegacyPdfAttachmentPath) {
    const auto image = folder / "picture.png";
    fs::copy_file(GET_TESTFILE(u8"packaged_xopp/imgBackground/old.xopp.bg_1.png"), image);
    fs::copy_file(fixtures / "old.xopp.bg.pdf", sidecar);
    {
        const char xml[] = R"(<xournal creator="Xournal++" fileversion="4">
            <page width="100" height="200">
              <background type="pixmap" domain="absolute" filename="picture.png"/><layer/>
            </page>
            <page width="600" height="800">
              <background type="pdf" domain="attach" filename="bg.pdf" pageno="2"/><layer/>
            </page></xournal>)";
        GzOutputStream out(journal);
        out.write(xml, sizeof(xml) - 1);
        out.close();
        ASSERT_TRUE(out.getLastError().empty());
    }
    {
        LoadHandler reader;
        auto doc = reader.loadDocument(journal);
        ASSERT_TRUE(doc) << reader.getLastError();
        ASSERT_FALSE(reader.isAttachedPdfMissing());
        SaveHandler writer;
        writer.prepareSave(doc.get(), journal);
        writer.saveTo(journal);
        ASSERT_TRUE(writer.getErrorMessage().empty()) << writer.getErrorMessage();
    }
    fs::remove(image);
    fs::remove(sidecar);
    LoadHandler reader;
    auto saved = reader.loadDocument(journal);
    ASSERT_TRUE(saved) << reader.getLastError();
    ASSERT_TRUE(saved->hasEmbeddedPdf());
    EXPECT_EQ(saved->getPage(1)->getPdfPageNr(), 1U);
    EXPECT_NE(saved->getPage(0)->getBackgroundImage().getPixbuf(), nullptr);
}

TEST_F(AutosaveTest, IncompleteReplacementPdfCannotOverwriteExistingJournal) {
    fs::copy_file(fixtures / "new.xopp", journal);
    const auto original = Util::readString(journal, false, std::ios::binary);
    ASSERT_TRUE(original);
    DocumentHandler events;
    Document doc(&events);
    ASSERT_TRUE(doc.readPdf(fixtures / "old.xopp.bg.pdf", true, false));
    doc.getPage(1)->setBackgroundPdfPageNr(doc.getPdfPageCount());
    SaveHandler writer;
    writer.prepareSave(&doc, journal);
    writer.saveTo(journal);
    EXPECT_FALSE(writer.getErrorMessage().empty());
    EXPECT_EQ(Util::readString(journal, false, std::ios::binary), original);
}

TEST_F(AutosaveTest, MissingLinkedPdfDoesNotOverwriteExistingJournal) {
    journal = folder / "notes" / "linked.xopp";
    fs::create_directory(journal.parent_path());
    fs::copy_file(GET_TESTFILE(u8"load/relativePaths.xopp"), journal);
    const auto original = Util::readString(journal, false, std::ios::binary);
    ASSERT_TRUE(original);
    LoadHandler reader;
    auto doc = reader.loadDocument(journal);
    ASSERT_TRUE(doc) << reader.getLastError();
    ASSERT_FALSE(reader.getMissingPdfFilename().empty());
    SaveHandler handler;
    handler.prepareSave(doc.get(), journal);
    handler.saveTo(journal);
    EXPECT_FALSE(handler.getErrorMessage().empty());
    EXPECT_EQ(Util::readString(journal, false, std::ios::binary), original);
    EXPECT_FALSE(fs::exists(fs::path(journal) += ".bg.pdf"));
}

TEST_F(AutosaveTest, ImageBackgroundIsPortableWithOrWithoutFollowingPdfPages) {
    for (bool withPdf: {false, true}) {
        SCOPED_TRACE(withPdf);
        const auto source = folder / "background.png";
        fs::copy_file(GET_TESTFILE(u8"packaged_xopp/imgBackground/old.xopp.bg_1.png"), source);
        const auto target = withPdf ? journal : folder / "image.xopp";
        {
            DocumentHandler events;
            Document doc(&events);
            if (withPdf) {
                ASSERT_TRUE(doc.readPdf(fixtures / "old.xopp.bg.pdf", true, false));
            }
            BackgroundImage image;
            image.loadFile(source, nullptr);
            ASSERT_NE(image.getPixbuf(), nullptr);
            ASSERT_FALSE(image.isAttached());
            auto page = std::make_shared<XojPage>(800, 800);
            page->setBackgroundType(PageType(PageTypeFormat::Image));
            page->setBackgroundImage(std::move(image));
            doc.insertPage(page, 0);
            SaveHandler handler;
            handler.prepareSave(&doc, target);
            handler.saveTo(target);
            ASSERT_TRUE(handler.getErrorMessage().empty()) << handler.getErrorMessage();
        }
        ASSERT_TRUE(fs::remove(source));
        EXPECT_FALSE(fs::exists(fs::path(target) += ".bg_1.png"));
        LoadHandler reader;
        auto saved = reader.loadDocument(target);
        ASSERT_TRUE(saved) << reader.getLastError();
        ASSERT_EQ(saved->getPageCount(), withPdf ? 3U : 1U);
        EXPECT_EQ(saved->hasEmbeddedPdf(), withPdf);
        const auto& background = saved->getPage(0)->getBackgroundImage();
        EXPECT_TRUE(background.isAttached());
        ASSERT_NE(background.getPixbuf(), nullptr);
        EXPECT_EQ(gdk_pixbuf_get_width(background.getPixbuf()), 800);
        EXPECT_EQ(gdk_pixbuf_get_height(background.getPixbuf()), 800);
        if (withPdf) {
            EXPECT_EQ(saved->getPage(1)->getPdfPageNr(), 0U);
            EXPECT_EQ(saved->getPage(2)->getPdfPageNr(), 1U);
        }
    }
}
}  // namespace
