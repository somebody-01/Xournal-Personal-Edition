/*
 * Xournal++
 *
 * Element that is audio enabled
 *
 * @author Xournal++ Team
 * https://github.com/xournalpp/xournalpp
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <cstddef>  // for size_t

#include "Element.h"     // for Element, ElementType
#include "filesystem.h"  // for path

class ObjectInputStream;
class ObjectOutputStream;


class AudioElement: public Element {
protected:
    AudioElement(ElementType type);

public:
    ~AudioElement() override;

    void setTimestamp(size_t timestamp);
    size_t getTimestamp() const;

    // Only a recording extracted from a journal has a temporary backing file.
    // Recorder and legacy filenames are links, even if absolute.
    void setAudioFilename(fs::path fn, bool externalLink = true);
    auto getAudioFilename() const -> fs::path const&;
    bool hasExternalAudioLink() const { return externalAudio; }

protected:
    void serialize(ObjectOutputStream& out) const override;
    void readSerialized(ObjectInputStream& in) override;

    void cloneAudioData(const AudioElement* other);

private:
    // Stroke timestamp, to match it to the audio stream
    size_t timestamp = 0;
    fs::path audioFilename{};
    bool externalAudio = false;
};
