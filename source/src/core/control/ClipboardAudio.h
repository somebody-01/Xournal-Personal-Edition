// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include <glib.h>

#include "model/Document.h"

class AudioElement;

// The private clipboard format carries a header, the standard Xournal selection
// and the bytes of each recording actually used by that selection. The old
// filenames are opaque keys: they must never be opened on the receiving side.
class ClipboardAudio {
public:
    static constexpr size_t headerSize = 3 * sizeof(std::uint32_t);

    static void append(GString* data, std::set<fs::path> wanted,
                       const std::vector<Document::AudioAttachment>& attachments);

    // The returned selection and recording views borrow the GTK buffer until
    // the synchronous paste callback returns.
    std::string_view parse(std::string_view packet);
    void restore(AudioElement& element, const std::vector<Document::AudioAttachment>& existing);
    void commit(Document& target);

private:
    struct Recording {
        std::string_view bytes;
        std::uint32_t crc;
        std::shared_ptr<const fs::path> imported;
    };
    std::map<std::string, Recording, std::less<>> recordings;
};
