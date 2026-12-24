#include "VorbisConsumer.h"

#include <algorithm>  // for for_each, min, max
#include <cstddef>    // for size_t
#include <deque>      // for _Deque_iterator
#include <iterator>   // for back_insert_iterator, back_in...
#include <memory>     // for unique_ptr
#include <string>     // for string
#include <utility>    // for move
#include <vector>     // for vector

#include <glib.h>     // for g_warning
#include <sndfile.h>  // for SF_INFO, sf_strerror, sf_writ...

#include "audio/AudioQueue.h"           // for AudioQueue
#include "audio/RecordingFile.h"
#include "control/settings/Settings.h"  // for Settings
#include "util/StringUtils.h"

#include "SNDFileCpp.h"  // for make_snd_file, xoj

using namespace xoj;

auto VorbisConsumer::start(fs::path& file) -> bool {
    writeError = false;
    auto [sampleRate, channels] = this->audioQueue.getAudioAttributes();

    if (sampleRate == -1) {
        g_warning("VorbisConsumer: Timing issue - Sample rate requested before known");
        return false;
    }

    SF_INFO sfInfo{};
    sfInfo.channels = channels;
    sfInfo.format = SF_FORMAT_OGG | SF_FORMAT_VORBIS;
    sfInfo.samplerate = static_cast<int>(this->settings.getAudioSampleRate());

    auto output = std::make_unique<audio::RecordingFile>(file);
    if (output->descriptor() < 0) {
        return false;
    }
    // Keep ownership of the descriptor so errors from both closes are visible.
    audio::SNDFileGuard sfFile(sf_open_fd(output->descriptor(), SFM_WRITE, &sfInfo, SF_FALSE));
    if (!sfFile) {
        g_warning("VorbisConsumer: output file \"%s\" could not be opened\ncaused by:%s",
                  char_cast(output->filename().u8string().c_str()), sf_strerror(nullptr));
        output->close();
        std::error_code ignored;
        fs::remove(output->filename(), ignored);
        return false;
    }

    file = output->filename();
    const auto audioGain = static_cast<float>(this->settings.getAudioGain());
    this->consumerThread = std::thread([this, output = std::move(output), sfFile = std::move(sfFile),
                                       channels = channels, audioGain]() mutable {
        auto buffer_size{size_t(64 * channels)};
        std::vector<float> buffer;
        buffer.reserve(buffer_size);  // efficiency

        while (audioQueue.waitForProducer(buffer_size)) {
            buffer.clear();
            this->audioQueue.pop(std::back_inserter(buffer), buffer_size);
            if (audioGain != 1.0f) {
                std::for_each(begin(buffer), end(buffer), [audioGain](auto& val) { val *= audioGain; });
            }
            const auto frames = sf_count_t(buffer.size()) / channels;
            if (sf_writef_float(sfFile.get(), buffer.data(), frames) != frames ||
                sf_error(sfFile.get()) != SF_ERR_NO_ERROR) {
                writeError = true;
                audioQueue.signalEndOfStream();
                break;
            }
        }
        // Ogg writers may not flush the final page until sf_close.
        const auto status = sf_close(sfFile.release());
        if (!output->close() || status != SF_ERR_NO_ERROR) {
            writeError = true;
        }
    });
    return true;
}

void VorbisConsumer::join() {
    // Join the consumer thread to wait for completion
    if (this->consumerThread.joinable()) {
        this->consumerThread.join();
    }
}

void VorbisConsumer::stop() {
    // Stop consumer
    this->audioQueue.signalEndOfStream();

    // Wait for consumer to finish
    join();
}
