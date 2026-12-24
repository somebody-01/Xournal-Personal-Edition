#include "AudioPlayer.h"

#include <glib.h>

#include "audio/AudioQueue.h"                // for AudioQueue
#include "audio/DeviceInfo.h"                // for DeviceInfo
#include "audio/PortAudioConsumer.h"         // for PortAudioConsumer
#include "audio/VorbisProducer.h"            // for VorbisProducer
#include "control/Control.h"                 // for Control
#include "control/actions/ActionDatabase.h"  // for ActionDatabase
#include "gui/MainWindow.h"                  // for MainWindow
#include "util/XojMsgBox.h"
#include "util/i18n.h"

class Settings;

AudioPlayer::AudioPlayer(Control& control, Settings& settings):
        control(control),
        settings(settings),
        audioQueue(std::make_unique<AudioQueue<float>>()),
        portAudioConsumer(std::make_unique<PortAudioConsumer>(*this, *audioQueue)),
        vorbisProducer(std::make_unique<VorbisProducer>(*audioQueue)) {}

AudioPlayer::~AudioPlayer() { this->stop(); }

auto AudioPlayer::start(fs::path const& file, unsigned int timestamp) -> bool {
    // Start the producer for reading the data
    if (!this->vorbisProducer->start(file, timestamp)) {
        return false;
    }
    if (!this->play()) {
        stop();  // Release the producer and input file if opening the output failed.
        return false;
    }
    return true;
}

auto AudioPlayer::isPlaying() -> bool { return this->portAudioConsumer->isPlaying(); }

void AudioPlayer::pause() {
    if (!this->portAudioConsumer->isPlaying()) {
        return;
    }

    cancelPlaybackWatch();
    this->portAudioConsumer->stopPlaying();
}

auto AudioPlayer::play() -> bool {
    if (this->portAudioConsumer->isPlaying()) {
        return false;
    }

    cancelPlaybackWatch();
    if (!this->portAudioConsumer->startPlaying()) {
        return false;
    }
    // PortAudio only signals completion. GTK actions are owned by the main
    // loop, and each playback owns one removable watch, including on resume.
    playbackWatch = g_timeout_add(100, [](gpointer data) -> gboolean {
        auto& player = *static_cast<AudioPlayer*>(data);
        const bool failed = player.vorbisProducer->hasReadError();
        if (!player.portAudioConsumer->hasFinished() && !failed) {
            return G_SOURCE_CONTINUE;
        }
        player.playbackWatch = 0;
        player.stop();
        if (failed && player.control.getWindow()) {
            XojMsgBox::showErrorToUser(player.control.getGtkWindow(), _("Could not read the recording. Playback stopped."));
        }
        return G_SOURCE_REMOVE;
    }, this);
    return true;
}

void AudioPlayer::cancelPlaybackWatch() {
    if (playbackWatch) {
        g_source_remove(playbackWatch);
        playbackWatch = 0;
    }
}

void AudioPlayer::disableAudioPlaybackButtons() {
    if (auto* actionDB = this->control.getActionDatabase(); actionDB && this->audioQueue->hasStreamEnded()) {
        actionDB->enableAction(Action::AUDIO_PAUSE_PLAYBACK, false);
        actionDB->enableAction(Action::AUDIO_STOP_PLAYBACK, false);
        actionDB->enableAction(Action::AUDIO_SEEK_FORWARDS, false);
        actionDB->enableAction(Action::AUDIO_SEEK_BACKWARDS, false);
        actionDB->setActionState(Action::AUDIO_PAUSE_PLAYBACK, false);
    }
}

void AudioPlayer::stop() {
    cancelPlaybackWatch();
    this->portAudioConsumer->stopPlaying();
    this->vorbisProducer->abort();
    // abort() signals end-of-stream even when a long file was paused.
    disableAudioPlaybackButtons();

    // Reset the queue for the next playback
    this->audioQueue->reset();
}

void AudioPlayer::seek(int seconds) {
    // set seek flag here in vorbisProducer
    this->vorbisProducer->seek(seconds);
}

auto AudioPlayer::getOutputDevices() -> std::vector<DeviceInfo> { return this->portAudioConsumer->getOutputDevices(); }

auto AudioPlayer::getSettings() -> Settings& { return this->settings; }
