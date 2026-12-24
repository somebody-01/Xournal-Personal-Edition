// SPDX-License-Identifier: GPL-2.0-or-later
#include <memory>
#include <stdexcept>

#include <config-test.h>
#include <glib.h>
#include <gtest/gtest.h>

#include "control/ClipboardAudio.h"
#include "control/xojfile/LoadHandler.h"
#include "model/DocumentHandler.h"
#include "model/Stroke.h"
#include "model/Text.h"
#include "util/PathUtil.h"

namespace {
class ClipboardAudioTest: public ::testing::Test {
protected:
    const fs::path fixture = GET_TESTFILE(u8"packaged_xopp/audioAttachment/new.xopp");
    GString* data = g_string_new_len("a\0b", 3);
    void TearDown() override { g_string_free(data, true); }
    auto packet() const { return std::string_view(data->str, data->len); }
};

TEST_F(ClipboardAudioTest, SourceCanCloseBeforeDestinationImportsOneSharedRecording) {
    fs::path oldPath;
    std::string expected;
    {
        LoadHandler loader;
        auto source = loader.loadDocument(fixture);
        ASSERT_TRUE(source);
        const auto& files = source->getAudioAttachments();
        ASSERT_EQ(files.size(), 1U);
        oldPath = *files.front().source;
        expected = Util::readString(oldPath, false, std::ios::binary).value();
        ClipboardAudio::append(data, {oldPath}, files);
        ClipboardAudio same;
        EXPECT_EQ(same.parse(packet()), std::string_view("a\0b", 3));
        Stroke cut;
        cut.setAudioFilename(oldPath);
        same.restore(cut, files);
        same.commit(*source);
        EXPECT_EQ(files.size(), 1U);
        EXPECT_FALSE(cut.hasExternalAudioLink());
        EXPECT_EQ(cut.getAudioFilename(), oldPath);
    }
    EXPECT_FALSE(fs::exists(oldPath));
    DocumentHandler events;
    Document destination(&events);
    Stroke mark;
    Text note;
    mark.setTimestamp(1234);
    mark.setAudioFilename(oldPath);
    note.setAudioFilename(oldPath);
    {
        ClipboardAudio copied;
        copied.parse(packet());
        copied.restore(mark, {});
        copied.restore(note, {});
        copied.commit(destination);
    }
    ASSERT_EQ(destination.getAudioAttachments().size(), 1U);
    EXPECT_EQ(mark.getAudioFilename(), note.getAudioFilename());
    EXPECT_EQ(mark.getTimestamp(), 1234U);
    EXPECT_FALSE(mark.hasExternalAudioLink());
    EXPECT_FALSE(note.hasExternalAudioLink());
    EXPECT_EQ(Util::readString(mark.getAudioFilename(), false, std::ios::binary).value(), expected);
}

TEST_F(ClipboardAudioTest, RejectsTruncationCorruptionAndUnownedSources) {
    LoadHandler loader;
    auto source = loader.loadDocument(fixture);
    ASSERT_TRUE(source);
    const auto& files = source->getAudioAttachments();
    ASSERT_EQ(files.size(), 1U);
    EXPECT_THROW(ClipboardAudio::append(data, {fixture}, files), std::runtime_error);
    EXPECT_EQ(data->len, 3U);
    ClipboardAudio::append(data, {*files.front().source}, files);
    EXPECT_THROW(ClipboardAudio().parse(packet().substr(0, 3)), std::runtime_error);
    EXPECT_THROW(ClipboardAudio().parse(packet().substr(0, data->len - 1)), std::runtime_error);
    data->str[data->len - 5] ^= 1;
    EXPECT_THROW(ClipboardAudio().parse(packet()), std::runtime_error);
}

TEST_F(ClipboardAudioTest, UnreferencedDataIsIgnoredAndOfflineLinkStaysExternal) {
    LoadHandler loader;
    auto source = loader.loadDocument(fixture);
    ASSERT_TRUE(source);
    const auto& files = source->getAudioAttachments();
    ASSERT_EQ(files.size(), 1U);
    ClipboardAudio::append(data, {}, files);
    EXPECT_EQ(data->len, 3U);
    ClipboardAudio::append(data, {*files.front().source}, files);
    ClipboardAudio copied;
    copied.parse(packet());
    DocumentHandler events;
    Document destination(&events);
    Text link;
    link.setAudioFilename("offline.ogg");
    copied.restore(link, {});
    copied.commit(destination);
    EXPECT_TRUE(destination.getAudioAttachments().empty());
    EXPECT_TRUE(link.hasExternalAudioLink());
    EXPECT_EQ(link.getAudioFilename(), fs::path("offline.ogg"));
}

TEST_F(ClipboardAudioTest, PacketProtectsBothSelectionAndRecordingKeysAndAcceptsWin32Padding) {
    LoadHandler loader;
    auto source = loader.loadDocument(fixture);
    ASSERT_TRUE(source);
    const auto& files = source->getAudioAttachments();
    ASSERT_EQ(files.size(), 1U);
    ClipboardAudio::append(data, {*files.front().source}, files);
    const auto native = std::string_view("a\0b", 3);
    EXPECT_EQ(packet().substr(ClipboardAudio::headerSize, native.size()), native);
    const auto key = ClipboardAudio::headerSize + native.size() + sizeof(std::uint32_t);
    ASSERT_LT(key, data->len);
    for (auto offset: {ClipboardAudio::headerSize, key}) {
        data->str[offset] ^= 1;
        EXPECT_THROW(ClipboardAudio().parse(packet()), std::runtime_error);
        data->str[offset] ^= 1;
    }
    g_string_append_len(data, "\0\0\0", 3);
    EXPECT_EQ(ClipboardAudio().parse(packet()), native);
    g_string_append_c(data, 'X');
    EXPECT_THROW(ClipboardAudio().parse(packet()), std::runtime_error);
}
}  // namespace
