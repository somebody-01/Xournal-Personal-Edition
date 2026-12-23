#include "AudioElement.h"

#include <utility>  // for move

#include "model/Element.h"                        // for Element, ElementType
#include "util/StringUtils.h"                     // for char_cast
#include "util/serializing/ObjectInputStream.h"   // for ObjectInputStream
#include "util/serializing/ObjectOutputStream.h"  // for ObjectOutputStream
#include "util/utf8_view.h"

AudioElement::AudioElement(ElementType type): Element(type) {}

AudioElement::~AudioElement() { this->timestamp = 0; }

void AudioElement::setAudioFilename(fs::path fn, bool externalLink) {
    this->audioFilename = std::move(fn);
    // The recorder stores a filename relative to the configured audio directory.
    // Only extracted attachments have an absolute temporary backing file.
    this->externalAudio = externalLink || (!this->audioFilename.empty() && this->audioFilename.is_relative());
}

auto AudioElement::getAudioFilename() const -> fs::path const& { return this->audioFilename; }

void AudioElement::setTimestamp(size_t timestamp) { this->timestamp = timestamp; }

auto AudioElement::getTimestamp() const -> size_t { return this->timestamp; }

void AudioElement::serialize(ObjectOutputStream& out) const {
    out.writeObject("AudioElement");

    this->Element::serialize(out);

    out.writeString(char_cast(this->audioFilename.u8string()));
    out.writeSizeT(this->timestamp);

    out.endObject();
}

void AudioElement::readSerialized(ObjectInputStream& in) {
    in.readObject("AudioElement");

    this->Element::readSerialized(in);

    // The clipboard carries only a path, never the audio bytes. Preserve links
    // without probing arbitrary clipboard paths while preparing a recovery file.
    setAudioFilename(fs::path(xoj::util::utf8(in.readString())), true);
    this->timestamp = in.readSizeT();

    in.endObject();
}

void AudioElement::cloneAudioData(const AudioElement* other) {
    setAudioFilename(other->getAudioFilename(), other->hasExternalAudioLink());
    setTimestamp(other->getTimestamp());
}
