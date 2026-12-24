#include "AudioRecorder.h"

#include "audio/AudioQueue.h"         // for AudioQueue
#include "audio/DeviceInfo.h"         // for DeviceInfo
#include "audio/PortAudioProducer.h"  // for PortAudioProducer
#include "audio/VorbisConsumer.h"     // for VorbisConsumer

AudioRecorder::AudioRecorder(Settings& settings):
        audioQueue(std::make_unique<AudioQueue<float>>()),
        portAudioProducer(std::make_unique<PortAudioProducer>(settings, *audioQueue)),
        vorbisConsumer(std::make_unique<VorbisConsumer>(settings, *audioQueue)) {}

AudioRecorder::~AudioRecorder() { this->stop(); }

auto AudioRecorder::start(fs::path& file) -> bool {
    if (!this->portAudioProducer->startRecording()) {
        return false;
    }
    if (!this->vorbisConsumer->start(file)) {
        // Do not keep capturing into an unconsumed queue if the file cannot be opened.
        stop();
        return false;
    }
    return true;
}

bool AudioRecorder::stop() {
    this->portAudioProducer->stopRecording();
    this->vorbisConsumer->join();
    this->audioQueue->reset();
    return !hasWriteError();
}

bool AudioRecorder::hasWriteError() const { return this->vorbisConsumer->hasWriteError(); }

auto AudioRecorder::isRecording() const -> bool { return this->portAudioProducer->isRecording(); }

auto AudioRecorder::getInputDevices() const -> std::vector<DeviceInfo> {
    return this->portAudioProducer->getInputDevices();
}
