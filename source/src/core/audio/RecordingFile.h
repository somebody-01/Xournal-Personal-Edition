// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cerrno>
#include <fcntl.h>
#include <string>
#include <utility>

#include <glib/gstdio.h>

#include "util/PathUtil.h"

#include "filesystem.h"

namespace xoj::audio {
// The descriptor stays open until libsndfile has finished the file. Reserving
// the name with O_EXCL protects earlier recordings, including in other windows.
class RecordingFile {
public:
    explicit RecordingFile(const fs::path& desired): path(desired) {
        int flags = O_RDWR | O_CREAT | O_EXCL;
#ifdef _WIN32
        flags |= _O_BINARY | _O_NOINHERIT;
#endif
        for (unsigned suffix = 1;; ++suffix) {
            const auto name = Util::toGFilename(path);
            fd = g_open(name.c_str(), flags, 0600);
            if (fd >= 0 || errno != EEXIST) {
                break;
            }
            auto alternate = desired.stem();
            alternate += "-" + std::to_string(suffix);
            alternate += desired.extension();
            path = desired.parent_path() / alternate;
        }
    }
    RecordingFile(const RecordingFile&) = delete;
    RecordingFile& operator=(const RecordingFile&) = delete;
    ~RecordingFile() { close(); }

    int descriptor() const { return fd; }
    const fs::path& filename() const { return path; }
    bool close() { return fd < 0 || g_close(std::exchange(fd, -1), nullptr); }

private:
    fs::path path;
    int fd = -1;
};
}  // namespace xoj::audio
