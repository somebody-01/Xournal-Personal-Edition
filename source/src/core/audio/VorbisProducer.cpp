#include "VorbisProducer.h"

#include <algorithm>  // for fill_n, max
#include <cstdio>     // for size_t, SEEK_CUR, SEEK_SET
#include <iterator>   // for begin, end
#include <memory>     // for unique_ptr
#include <string>     // for string
#include <utility>    // for move
#include <vector>     // for vector

#include <glib.h>     // for g_warning
#include <sndfile.h>  // for SF_INFO, sf_seek, sf_count_t, sf_readf...

#include "audio/AudioQueue.h"  // for AudioQueue
#include "audio/SNDFileCpp.h"  // for make_snd_file, xoj
#include "util/StringUtils.h"

using namespace xoj;

constexpr auto sample_buffer_size = size_t{16384U};

// Keep fractional samples per millisecond until after the multiplication.
// At 44.1 kHz, rounding first would start playback over 8 seconds early per hour.
static constexpr sf_count_t frameAt(int rate, unsigned int milliseconds) {
    return static_cast<sf_count_t>(rate) * milliseconds / 1000;
}

static_assert(frameAt(44100, 3600000) == 44100LL * 3600);
static_assert(frameAt(48000, 125) == 6000);

auto VorbisProducer::start(fs::path const& file, unsigned int timestamp) -> bool {
    readError = false;
    SF_INFO sfInfo{};
    auto sfFile = audio::make_snd_file(file, SFM_READ, &sfInfo);
    if (!sfFile) {
        g_warning("VorbisProducer: input file \"%s\" could not be opened\ncaused by:%s",
                  char_cast(file.u8string().c_str()), sf_strerror(sfFile.get()));
        return false;
    }

    const auto seekPosition = frameAt(sfInfo.samplerate, timestamp);

    if (seekPosition < sfInfo.frames) {
        sf_seek(sfFile.get(), seekPosition, SEEK_SET);
    } else {
        g_warning("VorbisProducer: Seeking outside of audio file extent");
    }

    this->audioQueue.setAudioAttributes(sfInfo.samplerate, static_cast<unsigned int>(sfInfo.channels));

    this->producerThread = std::thread([this, sfInfo, sfFile = std::move(sfFile)] {
        size_t const bufferSize{size_t(1024U) * size_t(sfInfo.channels)};
        std::vector<float> sampleBuffer(bufferSize);
        while (audioQueue.waitForConsumer(sample_buffer_size)) {
            if (auto tmpSeekSeconds = this->seekSeconds.exchange(0); tmpSeekSeconds != 0) {
                sf_seek(sfFile.get(), static_cast<sf_count_t>(tmpSeekSeconds) * sfInfo.samplerate, SEEK_CUR);
            }
            const auto numFrames = sf_readf_float(sfFile.get(), sampleBuffer.data(), 1024);
            if (numFrames < 0 || sf_error(sfFile.get()) != SF_ERR_NO_ERROR) {
                readError = true;
                break;
            }
            if (numFrames == 0) {
                break;
            }
            this->audioQueue.emplace(sampleBuffer.data(), sampleBuffer.data() + numFrames * sfInfo.channels);
        }
        this->audioQueue.signalEndOfStream();
    });
    return true;
}

void VorbisProducer::abort() {
    // A paused output device will never free space for a blocked reader.
    this->audioQueue.signalEndOfStream();
    stop();
    this->seekSeconds = 0;
}

void VorbisProducer::stop() {
    // Wait for producer to finish
    if (this->producerThread.joinable()) {
        this->producerThread.join();
    }
}


void VorbisProducer::seek(int seconds) { this->seekSeconds = seconds; }
