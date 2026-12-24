// SPDX-License-Identifier: GPL-2.0-or-later
#include <array>
#include <chrono>
#include <fstream>
#include <future>
#include <iterator>
#include <memory>
#include <vector>

#include <glib.h>
#include <gtest/gtest.h>

#include "audio/AudioQueue.h"
#include "audio/RecordingFile.h"

namespace {
using namespace std::chrono_literals;

TEST(RecordingFileTest, ConcurrentSameSecondReservationsPreserveTheExistingFile) {
    std::unique_ptr<gchar, decltype(&g_free)> dir(g_dir_make_tmp("xournal-name-test-XXXXXX", nullptr), g_free);
    ASSERT_TRUE(dir);
    const auto folder = Util::fromGFilename(dir.get());
    const auto name = folder / "2026-12-25_12-34-56.ogg";
    std::ofstream(name, std::ios::binary) << "previous recording";
    {
        xoj::audio::RecordingFile a(name);
        xoj::audio::RecordingFile b(name);
        EXPECT_GE(a.descriptor(), 0);
        EXPECT_GE(b.descriptor(), 0);
        EXPECT_EQ(a.filename(), folder / "2026-12-25_12-34-56-1.ogg");
        EXPECT_EQ(b.filename(), folder / "2026-12-25_12-34-56-2.ogg");
        EXPECT_TRUE(a.close());
        EXPECT_TRUE(b.close());
    }
    EXPECT_EQ(Util::readString(name, false, std::ios::binary), "previous recording");
    std::error_code ec;
    fs::remove_all(folder, ec);
    EXPECT_FALSE(ec) << ec.message();
}

// Exercise queue handshakes with integers. No codec, microphone or output device is used.
TEST(AudioQueueTest, StoppingPausedPlaybackReleasesAFullQueue) {
    AudioQueue<int> queue;
    queue.setAudioAttributes(44100, 2);
    const std::array data{1, 2, 3, 4};
    queue.emplace(data.begin(), data.end());
    auto writer = std::async(std::launch::async, [&] { return queue.waitForConsumer(data.size()); });
    EXPECT_EQ(writer.wait_for(10ms), std::future_status::timeout);
    queue.signalEndOfStream();
    if (writer.wait_for(2s) != std::future_status::ready) {
        queue.signalEndOfStream();
        FAIL() << "Blocked producer missed the stop signal";
    }
    EXPECT_FALSE(writer.get());
    queue.emplace(data.begin(), data.end());
    EXPECT_EQ(queue.size(), data.size());
    queue.reset();
    EXPECT_TRUE(queue.empty());
    EXPECT_FALSE(queue.hasStreamEnded());
    EXPECT_TRUE(queue.waitForConsumer(data.size()));
}

TEST(AudioQueueTest, RecordingFlushesTrailingFramesAndStopsWithoutMoreInput) {
    AudioQueue<int> queue;
    queue.setAudioAttributes(48000, 2);
    const std::array data{1, 2, 3, 4, 5, 6};
    auto reader = std::async(std::launch::async, [&] {
        std::vector<int> out;
        while (queue.waitForProducer(4)) {
            queue.pop(std::back_inserter(out), 4);
        }
        return out;
    });
    queue.emplace(data.begin(), data.end());
    queue.signalEndOfStream();
    if (reader.wait_for(2s) != std::future_status::ready) {
        queue.signalEndOfStream();
        FAIL() << "Consumer missed the final block or stop signal";
    }
    EXPECT_EQ(reader.get(), (std::vector<int>{1, 2, 3, 4, 5, 6}));
    EXPECT_TRUE(queue.empty());
}

TEST(AudioQueueTest, EndOfStreamBeforeOrDuringAnEmptyWaitIsNotLost) {
    AudioQueue<int> queue;
    for (unsigned i = 0; i < 32; ++i) {
        queue.reset();
        queue.setAudioAttributes(48000, 1);
        auto reader = std::async(std::launch::async, [&] { return queue.waitForProducer(4); });
        queue.signalEndOfStream();
        if (reader.wait_for(2s) != std::future_status::ready) {
            queue.signalEndOfStream();
            FAIL() << "Missed end of stream on iteration " << i;
        }
        EXPECT_FALSE(reader.get());
    }
}

TEST(AudioQueueTest, ConsumingACompleteFrameMakesSpaceForTheProducer) {
    AudioQueue<int> queue;
    queue.setAudioAttributes(48000, 2);
    const std::array data{1, 2, 3, 4};
    queue.emplace(data.begin(), data.end());
    auto writer = std::async(std::launch::async, [&] { return queue.waitForConsumer(data.size()); });
    std::vector<int> out;
    queue.pop(std::back_inserter(out), 3);
    EXPECT_EQ(out, (std::vector<int>{1, 2}));
    if (writer.wait_for(2s) != std::future_status::ready) {
        queue.signalEndOfStream();
        FAIL() << "Producer missed the newly available space";
    }
    EXPECT_TRUE(writer.get());
    EXPECT_EQ(queue.size(), 2U);
}
}  // namespace
