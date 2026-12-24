// SPDX-License-Identifier: GPL-2.0-or-later
#include "ClipboardAudio.h"

#include <cstring>
#include <fstream>
#include <stdexcept>
#include <utility>

#include <gio/gio.h>
#include <zlib.h>

#include "control/xojfile/LoadHandler.h"
#include "model/AudioElement.h"
#include "util/StringUtils.h"
#include "util/i18n.h"
#include "util/raii/GObjectSPtr.h"

namespace {
// GTK may make several copies of a selection. Bound both the aggregate
// attachment bytes and the number of files that a single paste may create.
constexpr size_t MAX_AUDIO_BYTES = 256 * 1024 * 1024;
constexpr size_t MAX_RECORDINGS = 1024;
constexpr size_t MAX_KEY_BYTES = 128 * 1024;
constexpr size_t MAX_PADDING = 15;

void require(bool condition) {
    if (!condition) {
        throw std::runtime_error(_("Could not transfer the embedded recording. The selection was not changed."));
    }
}

void appendUint(GString* data, std::uint32_t value) {
    value = GUINT32_TO_LE(value);
    g_string_append_len(data, reinterpret_cast<const char*>(&value), sizeof(value));
}

std::string_view take(std::string_view& data, size_t length) {
    require(length <= data.size());
    auto part = data.substr(0, length);
    data.remove_prefix(length);
    return part;
}

std::uint32_t readUint(std::string_view& data) {
    std::uint32_t value;
    std::memcpy(&value, take(data, sizeof(value)).data(), sizeof(value));
    return GUINT32_FROM_LE(value);
}

std::uint32_t checksum(std::string_view bytes) {
    return static_cast<std::uint32_t>(crc32_z(0, reinterpret_cast<const Bytef*>(bytes.data()), bytes.size()));
}

std::shared_ptr<const fs::path> writeRecording(std::string_view bytes) {
    GFileIOStream* raw = nullptr;
    auto source = LoadHandler::createTemporaryRecording(&raw, nullptr);
    require(source && raw);
    xoj::util::GObjectSPtr<GFileIOStream> stream(raw, xoj::util::adopt);
    auto* output = g_io_stream_get_output_stream(G_IO_STREAM(raw));
    require(g_output_stream_write_all(output, bytes.data(), bytes.size(), nullptr, nullptr, nullptr) &&
            g_io_stream_close(G_IO_STREAM(raw), nullptr, nullptr));
    return source;
}
}  // namespace

void ClipboardAudio::append(GString* data, std::set<fs::path> wanted,
                            const std::vector<Document::AudioAttachment>& attachments) {
    if (wanted.empty()) {
        return;
    }
    const auto nativeSize = data->len;
    require(nativeSize > 0 && nativeSize <= G_MAXINT && wanted.size() <= MAX_RECORDINGS);
    for (const auto& attachment: attachments) {
        if (!wanted.erase(*attachment.source)) {
            continue;
        }
        const auto key = attachment.source->u8string();
        require(!key.empty() && key.size() <= MAX_KEY_BYTES);
        const auto metadata = headerSize + 3 * sizeof(std::uint32_t) + key.size();
        const auto used = data->len - nativeSize + metadata;
        if (used > MAX_AUDIO_BYTES || attachment.originalSize > MAX_AUDIO_BYTES - used ||
            data->len + metadata + attachment.originalSize > G_MAXINT) {
            throw std::runtime_error(_("The selected recordings exceed the clipboard limit of 256 MiB."));
        }

        // Copy once, before cut can remove its source. Only open the document's
        // own temporary files, never a path supplied by a clipboard or link.
        std::ifstream input(*attachment.source, std::ios::binary);
        require(input.good());
        const auto size = static_cast<std::uint32_t>(attachment.originalSize);
        appendUint(data, static_cast<std::uint32_t>(key.size()));
        g_string_append_len(data, char_cast(key.c_str()), static_cast<gssize>(key.size()));
        appendUint(data, size);
        appendUint(data, attachment.originalCrc);
        const auto oldEnd = data->len;
        g_string_set_size(data, oldEnd + size);
        auto* buffer = data->str + oldEnd;
        input.read(buffer, size);
        require(input.good() && input.peek() == std::char_traits<char>::eof() &&
                checksum({buffer, size}) == attachment.originalCrc);
    }
    require(wanted.empty());
    // Header: CRC32 of the two lengths and the complete payload, then the
    // unpadded payload length and the native selection length (little endian).
    const std::uint32_t header[]{0, GUINT32_TO_LE(static_cast<std::uint32_t>(data->len)),
                                 GUINT32_TO_LE(static_cast<std::uint32_t>(nativeSize))};
    g_string_prepend_len(data, reinterpret_cast<const char*>(header), sizeof(header));
    const auto crc = checksum({data->str + sizeof(std::uint32_t), data->len - sizeof(std::uint32_t)});
    const std::uint32_t encoded = GUINT32_TO_LE(crc);
    std::memcpy(data->str, &encoded, sizeof(encoded));
}

std::string_view ClipboardAudio::parse(std::string_view packet) {
    require(packet.size() >= headerSize && packet.size() <= G_MAXINT);
    const auto packetCrc = readUint(packet);
    const auto covered = packet;
    const auto payloadSize = readUint(packet);
    const auto nativeSize = readUint(packet);
    // Some Win32 clipboard owners return a zero-padded allocation.
    require(payloadSize <= packet.size() && packet.size() - payloadSize <= MAX_PADDING);
    require(packet.substr(payloadSize).find_first_not_of('\0') == std::string_view::npos);
    require(checksum(covered.substr(0, 2 * sizeof(std::uint32_t) + payloadSize)) == packetCrc);
    packet = packet.substr(0, payloadSize);
    const auto native = take(packet, nativeSize);
    require(!native.empty() && !packet.empty() && packet.size() <= MAX_AUDIO_BYTES);
    while (!packet.empty()) {
        const size_t keySize = readUint(packet);
        require(keySize > 0 && keySize <= MAX_KEY_BYTES && recordings.size() < MAX_RECORDINGS);
        const auto key = take(packet, keySize);
        require(g_utf8_validate(key.data(), static_cast<gssize>(key.size()), nullptr));
        const auto size = readUint(packet);
        const auto crc = readUint(packet);
        const auto bytes = take(packet, size);
        require(crc == checksum(bytes));
        require(recordings.emplace(std::string(key), Recording{bytes, crc, {}}).second);
    }
    return native;
}

void ClipboardAudio::restore(AudioElement& element, const std::vector<Document::AudioAttachment>& existing) {
    const auto& filename = element.getAudioFilename();
    if (filename.empty()) {
        return;
    }
    const auto key = filename.u8string();
    const auto it = recordings.find(std::string_view(char_cast(key.c_str()), key.size()));
    for (const auto& attachment: existing) {
        if (filename == *attachment.source &&
            (it == recordings.end() || (it->second.crc == attachment.originalCrc &&
                                        it->second.bytes.size() == attachment.originalSize))) {
            element.setAudioFilename(*attachment.source, /*externalLink=*/false);
            return;
        }
    }
    if (it != recordings.end()) {
        auto& item = it->second;
        if (!item.imported) {
            item.imported = writeRecording(item.bytes);
        }
        element.setAudioFilename(*item.imported, /*externalLink=*/false);
    }
}

void ClipboardAudio::commit(Document& target) {
    for (auto& [key, item]: recordings) {
        if (item.imported) {
            target.addAudioAttachment({std::move(item.imported), item.bytes.size(), false, item.crc});
        }
    }
}
