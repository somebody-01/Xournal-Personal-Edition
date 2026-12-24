// SPDX-License-Identifier: GPL-2.0-or-later
#include <fstream>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include <config-test.h>
#include <glib.h>
#include <gtest/gtest.h>
#include <zip.h>

#include "control/xojfile/JournalPackage.h"
#include "control/xojfile/LoadHandler.h"
#include "control/xojfile/SaveHandler.h"
#include "model/Document.h"
#include "model/DocumentHandler.h"
#include "model/Stroke.h"
#include "model/Text.h"
#include "model/XojPage.h"
#include "util/PathUtil.h"
#include "util/StringUtils.h"

namespace {
class EmbeddedAudioTest: public ::testing::Test {
protected:
    const fs::path fixtures = GET_TESTFILE(u8"packaged_xopp");
    const fs::path recording = fixtures / "audioAttachment/test.ogg";
    const fs::path pdf = fixtures / "pdfBackground/old.xopp.bg.pdf";
    fs::path folder, journal;

    void SetUp() override {
        std::unique_ptr<gchar, decltype(&g_free)> dir(g_dir_make_tmp("xournal-audio-test-XXXXXX", nullptr), g_free);
        ASSERT_NE(dir, nullptr);
        folder = Util::fromGFilename(dir.get());
        journal = folder / u8"录音笔记.xopp";
    }

    void TearDown() override {
        if (!folder.empty()) {
            std::error_code error;
            fs::remove_all(folder, error);
            EXPECT_FALSE(error) << error.message();
        }
    }

    static auto bytes(const fs::path& path) { return Util::readString(path, false, std::ios::binary); }

    void makeJournal(bool withPdf, bool withReferences) {
        const auto xml = folder / "fixture.xml";
        std::ofstream out(xml);
        out << R"(<xournal fileversion="4"><audio fn="attachments/clip.ogg"/><page width="600" height="800">)";
        out << (withPdf ? R"(<background type="pdf" domain="attach" filename="attachments/bg.pdf" pageno="2"/>)" :
                          R"(<background type="solid" color="#ffffffff" style="lined"/>)");
        out << "<layer>";
        if (withReferences) {
            // The writer needs to know the journal's format before seeing its first embedded recording.
            out << R"(<stroke tool="pen" width="1" color="#000000ff" audioLink="offline.ogg" ts="7">1 2 3 4</stroke>
                      <stroke tool="highlighter" width="3" color="#ffff007f"
                              fn="attachments/clip.ogg" ts="1234">5 6 7 8</stroke>
                      <text font="Sans" size="12" x="30" y="42" color="#000000ff"
                            fn="attachments/clip.ogg" ts="5678">Note</text>)";
        }
        out << "</layer></page></xournal>";
        out.close();
        ASSERT_TRUE(out);
        JournalPackage package(journal);
        package.addFile("content.xml", xml);
        package.addFile("attachments/clip.ogg", recording);
        if (withPdf) {
            package.addFile("attachments/bg.pdf", pdf);
        }
        package.commit();
    }

    void resave(const fs::path& source, const fs::path& target, bool recovery) {
        SaveHandler writer;
        {
            LoadHandler reader;
            auto doc = reader.loadDocument(source);
            ASSERT_TRUE(doc) << reader.getLastError();
            if (recovery) {
                writer.prepareAutosave(doc.get(), target);
            } else {
                writer.prepareSave(doc.get(), target);
            }
        }  // Neither the reader nor the document is alive when the job writes the snapshot.
        ASSERT_TRUE(writer.writesPackage());
        writer.saveTo(target);
        ASSERT_TRUE(writer.getErrorMessage().empty()) << writer.getErrorMessage();
    }

    void checkReferences(const fs::path& file, bool withPdf) {
        LoadHandler reader;
        auto doc = reader.loadDocument(file);
        ASSERT_TRUE(doc) << reader.getLastError();
        ASSERT_EQ(doc->getPageCount(), 1U);
        auto page = doc->getPage(0);
        ASSERT_EQ(doc->hasEmbeddedPdf(), withPdf);
        if (withPdf) {
            ASSERT_EQ(doc->getPdfPageCount(), 2U);
            EXPECT_EQ(page->getPdfPageNr(), 1U);
            EXPECT_EQ(bytes(*doc->getEmbeddedPdfSource()), bytes(pdf));
        }
        const auto items = page->getSelectedLayer()->getElementsView();
        ASSERT_EQ(items.size(), 3U);
        const auto* link = dynamic_cast<const Stroke*>(items[0]);
        const auto* mark = dynamic_cast<const Stroke*>(items[1]);
        const auto* note = dynamic_cast<const Text*>(items[2]);
        ASSERT_NE(link, nullptr);
        ASSERT_NE(mark, nullptr);
        ASSERT_NE(note, nullptr);
        EXPECT_TRUE(link->hasExternalAudioLink());
        EXPECT_EQ(link->getAudioFilename(), fs::path("offline.ogg"));
        EXPECT_EQ(link->getTimestamp(), 7U);
        EXPECT_FALSE(mark->hasExternalAudioLink());
        EXPECT_FALSE(note->hasExternalAudioLink());
        EXPECT_EQ(mark->getTimestamp(), 1234U);
        EXPECT_EQ(note->getTimestamp(), 5678U);
        EXPECT_EQ(note->getText(), "Note");
        ASSERT_EQ(mark->getPointCount(), 2U);
        EXPECT_EQ(mark->getPoint(1).x, 7);
        EXPECT_EQ(mark->getAudioFilename(), note->getAudioFilename());
        EXPECT_EQ(bytes(mark->getAudioFilename()), bytes(recording));
    }
};

TEST_F(EmbeddedAudioTest, OriginalAudioOnlyFixtureRetainsRecordingAtTimeZero) {
    fs::copy_file(fixtures / "audioAttachment/new.xopp", journal);
    ASSERT_NO_FATAL_FAILURE(resave(journal, journal, false));
    LoadHandler reader;
    auto doc = reader.loadDocument(journal);
    ASSERT_TRUE(doc) << reader.getLastError();
    ASSERT_FALSE(doc->hasEmbeddedPdf());
    ASSERT_EQ(doc->getAudioAttachments().size(), 1U);
    const auto items = doc->getPage(0)->getSelectedLayer()->getElementsView();
    ASSERT_EQ(items.size(), 1U);
    const auto* stroke = dynamic_cast<const Stroke*>(items.front());
    ASSERT_NE(stroke, nullptr);
    EXPECT_EQ(stroke->getTimestamp(), 0U);
    EXPECT_FALSE(stroke->hasExternalAudioLink());
    EXPECT_EQ(bytes(stroke->getAudioFilename()), bytes(recording));
}

TEST_F(EmbeddedAudioTest, RecordingSurvivesSaveRecoveryAndSaveAsWithOrWithoutEmbeddedPdf) {
    for (const bool withPdf: {false, true}) {
        SCOPED_TRACE(withPdf);
        ASSERT_NO_FATAL_FAILURE(makeJournal(withPdf, true));
        ASSERT_NO_FATAL_FAILURE(resave(journal, journal, false));
        ASSERT_NO_FATAL_FAILURE(checkReferences(journal, withPdf));
        const auto recovery = folder / "recovered.xopp";
        ASSERT_NO_FATAL_FAILURE(resave(journal, recovery, true));
        ASSERT_TRUE(fs::remove(journal));
        ASSERT_NO_FATAL_FAILURE(checkReferences(recovery, withPdf));
        ASSERT_NO_FATAL_FAILURE(resave(recovery, journal, false));
        ASSERT_TRUE(fs::remove(recovery));
        ASSERT_NO_FATAL_FAILURE(checkReferences(journal, withPdf));
        ASSERT_TRUE(fs::remove(journal));
    }
}

TEST_F(EmbeddedAudioTest, RecordingWithoutAnyStrokeOrTextIsRetained) {
    ASSERT_NO_FATAL_FAILURE(makeJournal(false, false));
    ASSERT_NO_FATAL_FAILURE(resave(journal, journal, false));
    ASSERT_NO_FATAL_FAILURE(resave(journal, journal, true));
    // No element to query here. Inspect the payload directly after the second round trip.
    std::unique_ptr<zip_t, decltype(&zip_discard)> archive(
            zip_open(char_cast(journal.u8string().c_str()), ZIP_RDONLY, nullptr), zip_discard);
    ASSERT_TRUE(archive);
    const auto expected = bytes(recording);
    ASSERT_TRUE(expected);
    int recordings = 0;
    for (zip_int64_t i = 0; i < zip_get_num_entries(archive.get(), 0); ++i) {
        const auto index = static_cast<zip_uint64_t>(i);
        const auto* name = zip_get_name(archive.get(), index, 0);
        ASSERT_NE(name, nullptr);
        if (std::string_view(name).starts_with("attachments/")) {
            ++recordings;
            std::unique_ptr<zip_file_t, decltype(&zip_fclose)> input(zip_fopen_index(archive.get(), index, 0),
                                                                   zip_fclose);
            ASSERT_TRUE(input);
            std::string actual(expected->size() + 1, '\0');
            ASSERT_EQ(zip_fread(input.get(), actual.data(), actual.size()), static_cast<zip_int64_t>(expected->size()));
            actual.resize(expected->size());
            EXPECT_EQ(actual, *expected);
        }
    }
    EXPECT_EQ(recordings, 1);
}

TEST_F(EmbeddedAudioTest, DeletingLastAudioReferencesDoesNotLeavePrivateRecordingInPdfJournal) {
    ASSERT_NO_FATAL_FAILURE(makeJournal(true, true));
    LoadHandler reader;
    auto doc = reader.loadDocument(journal);
    ASSERT_TRUE(doc) << reader.getLastError();
    auto* layer = doc->getPage(0)->getSelectedLayer();
    auto removed = layer->clearNoFree();
    ASSERT_EQ(removed.size(), 3U);
    SaveHandler writer;
    writer.prepareSave(doc.get(), journal);
    writer.saveTo(journal);
    ASSERT_TRUE(writer.getErrorMessage().empty()) << writer.getErrorMessage();
    LoadHandler other;
    auto saved = other.loadDocument(journal);
    ASSERT_TRUE(saved) << other.getLastError();
    ASSERT_TRUE(saved->hasEmbeddedPdf());
    EXPECT_EQ(bytes(*saved->getEmbeddedPdfSource()), bytes(pdf));
    EXPECT_TRUE(saved->getAudioAttachments().empty());
}

TEST_F(EmbeddedAudioTest, RecordingStaysAliveThroughPendingSaveAndIsReleasedAfterwards) {
    ASSERT_NO_FATAL_FAILURE(makeJournal(false, true));
    fs::path temporary;
    {
        SaveHandler writer;
        {
            LoadHandler reader;
            auto doc = reader.loadDocument(journal);
            ASSERT_TRUE(doc) << reader.getLastError();
            ASSERT_EQ(doc->getAudioAttachments().size(), 1U);
            temporary = *doc->getAudioAttachments().front().source;
            writer.prepareAutosave(doc.get(), journal);
        }
        ASSERT_TRUE(fs::exists(temporary));
        writer.saveTo(journal);
        ASSERT_TRUE(writer.getErrorMessage().empty()) << writer.getErrorMessage();
    }
    EXPECT_FALSE(fs::exists(temporary));
    ASSERT_NO_FATAL_FAILURE(checkReferences(journal, false));
}

TEST_F(EmbeddedAudioTest, TruncatedRecordingCannotReplaceExistingJournal) {
    for (const bool withPdf: {false, true}) {
        SCOPED_TRACE(withPdf);
        ASSERT_NO_FATAL_FAILURE(makeJournal(withPdf, true));
        const auto original = bytes(journal);
        ASSERT_TRUE(original);
        LoadHandler reader;
        auto doc = reader.loadDocument(journal);
        ASSERT_TRUE(doc) << reader.getLastError();
        ASSERT_EQ(doc->getAudioAttachments().size(), 1U);
        SaveHandler writer;
        writer.prepareSave(doc.get(), journal);
        fs::resize_file(*doc->getAudioAttachments().front().source, 50);
        writer.saveTo(journal);
        EXPECT_FALSE(writer.getErrorMessage().empty());
        EXPECT_EQ(bytes(journal), original);
    }
}

TEST_F(EmbeddedAudioTest, SameLengthReplacementCannotOverwriteTheOriginalRecording) {
    for (const bool withPdf: {false, true}) {
        SCOPED_TRACE(withPdf);
        ASSERT_NO_FATAL_FAILURE(makeJournal(withPdf, true));
        const auto original = bytes(journal);
        ASSERT_TRUE(original);
        LoadHandler reader;
        auto doc = reader.loadDocument(journal);
        ASSERT_TRUE(doc) << reader.getLastError();
        ASSERT_EQ(doc->getAudioAttachments().size(), 1U);
        SaveHandler writer;
        writer.prepareSave(doc.get(), journal);
        const auto path = *doc->getAudioAttachments().front().source;
        auto changed = bytes(path);
        ASSERT_TRUE(changed && !changed->empty());
        changed->back() ^= 1;
        {
            std::ofstream out(path, std::ios::binary);
            out << *changed;
            out.close();
            ASSERT_TRUE(out);
        }
        ASSERT_EQ(fs::file_size(path), doc->getAudioAttachments().front().originalSize);
        writer.saveTo(journal);
        EXPECT_FALSE(writer.getErrorMessage().empty());
        EXPECT_EQ(bytes(journal), original);
    }
}

TEST_F(EmbeddedAudioTest, UsesExactZipMemberNameForLegacyRecordings) {
    for (const std::string member: {R"(attachments\clip.ogg)", "attachments//clip.ogg"}) {
        SCOPED_TRACE(member);
        const auto xml = folder / "legacy.xml";
        {
            std::ofstream out(xml);
            out << R"(<xournal fileversion="4"><audio fn=")" << member << R"("/>
                   <page width="600" height="800"><background type="solid" color="#ffffffff" style="lined"/>
                   <layer><stroke tool="pen" width="1" color="#000000ff" ts="237" fn=")"
                << member << R"(">1 2 3 4</stroke></layer></page></xournal>)";
            out.close();
            ASSERT_TRUE(out);
        }
        {
            JournalPackage package(journal);
            package.addFile("content.xml", xml);
            package.addFile(member, recording);
            package.commit();
        }
        ASSERT_NO_FATAL_FAILURE(resave(journal, journal, false));
        LoadHandler reader;
        auto doc = reader.loadDocument(journal);
        ASSERT_TRUE(doc) << reader.getLastError();
        ASSERT_EQ(doc->getAudioAttachments().size(), 1U);
        const auto items = doc->getPage(0)->getSelectedLayer()->getElementsView();
        ASSERT_EQ(items.size(), 1U);
        const auto* stroke = dynamic_cast<const Stroke*>(items.front());
        ASSERT_NE(stroke, nullptr);
        EXPECT_EQ(stroke->getTimestamp(), 237U);
        EXPECT_FALSE(stroke->hasExternalAudioLink());
        EXPECT_EQ(bytes(stroke->getAudioFilename()), bytes(recording));
    }
}

TEST_F(EmbeddedAudioTest, ValidatesTheLastChunkOfAMultiChunkAttachment) {
    const auto xml = folder / "fixture.xml";
    const auto payload = folder / "payload.bin";
    // Opaque test bytes, larger than a single read and deliberately not block-aligned.
    const std::string data(2 * 1024 * 1024 + 73, 'z');
    {
        std::ofstream(xml) << R"(<xournal fileversion="4"><audio fn="attachments/data"/>
            <page width="600" height="800"><background type="solid" color="#ffffffff" style="lined"/>
            <layer/></page></xournal>)";
        std::ofstream(payload, std::ios::binary) << data;
        JournalPackage package(journal);
        package.addFile("content.xml", xml);
        package.addFile("attachments/data", payload);
        package.commit();
    }
    ASSERT_NO_FATAL_FAILURE(resave(journal, journal, false));
    const auto original = bytes(journal);
    ASSERT_TRUE(original);
    LoadHandler reader;
    auto doc = reader.loadDocument(journal);
    ASSERT_TRUE(doc) << reader.getLastError();
    ASSERT_EQ(doc->getAudioAttachments().size(), 1U);
    const auto path = *doc->getAudioAttachments().front().source;
    ASSERT_EQ(bytes(path), data);

    SaveHandler writer;
    writer.prepareAutosave(doc.get(), journal);
    {
        std::fstream file(path, std::ios::in | std::ios::out | std::ios::binary);
        file.seekp(-1, std::ios::end);
        file.put('x');
        file.close();
        ASSERT_TRUE(file);
    }
    writer.saveTo(journal);
    EXPECT_FALSE(writer.getErrorMessage().empty());
    EXPECT_EQ(bytes(journal), original);
}

TEST_F(EmbeddedAudioTest, MissingEmbeddedFileCannotReplacePreviousSaveOrLeakIntoNextDocument) {
    fs::copy_file(fixtures / "audioAttachment/new.xopp", journal);
    const auto original = bytes(journal);
    ASSERT_TRUE(original);
    DocumentHandler events;
    Document doc(&events);
    auto page = std::make_shared<XojPage>(600, 800);
    auto note = std::make_unique<Text>();
    note->setText("Unavailable recording");
    note->setAudioFilename(folder / "missing.ogg", /*externalLink=*/false);
    page->getSelectedLayer()->addElement(std::move(note));
    doc.addPage(page);
    SaveHandler writer;
    writer.prepareSave(&doc, journal);
    writer.saveTo(journal);
    EXPECT_FALSE(writer.getErrorMessage().empty());
    EXPECT_EQ(bytes(journal), original);

    Document plain(&events);
    plain.addPage(std::make_shared<XojPage>(600, 800));
    const auto other = folder / "plain.xopp";
    writer.prepareSave(&plain, other);
    EXPECT_FALSE(writer.writesPackage());
    writer.saveTo(other);
    EXPECT_TRUE(writer.getErrorMessage().empty()) << writer.getErrorMessage();
    EXPECT_TRUE(LoadHandler().loadDocument(other));
}
}  // namespace
