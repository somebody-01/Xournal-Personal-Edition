#include "PersonalDefaults.h"

#include <cerrno>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <system_error>

#include <glib.h>

#ifdef _WIN32
#include <windows.h>
#endif

#include "PersonalDefaultsData.h"

namespace xoj::personal {
namespace {

bool needsDefaults(const fs::path& profile) {
#ifdef _WIN32
    // symlink_status alone does not reliably identify Windows directory junctions.
    const auto attributes = GetFileAttributesW(profile.c_str());
    if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
        throw std::runtime_error("The Personal profile is a link or junction.");
    }
#endif
    const auto status = fs::symlink_status(profile);
    if (!fs::exists(status)) {
        return true;
    }
    if (!fs::is_directory(status)) {
        throw std::runtime_error("The Personal profile must be a regular directory.");
    }
    // This also protects a partial profile, a previous initialization marker or a dangling symlink.
    return fs::is_empty(profile);
}

void publishProfile(const fs::path& staging, const fs::path& profile) {
#ifdef _WIN32
    // Windows cannot rename onto an empty directory. Inspect and remove the same object by
    // handle, without following (or accidentally removing) a junction swapped in while staging.
    if (fs::exists(profile)) {
        HANDLE raw = CreateFileW(profile.c_str(), FILE_READ_ATTRIBUTES | DELETE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                 nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT,
                                 nullptr);
        if (raw == INVALID_HANDLE_VALUE) {
            throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), "Open empty profile");
        }
        std::unique_ptr<void, decltype(&CloseHandle)> handle(raw, CloseHandle);
        BY_HANDLE_FILE_INFORMATION info{};
        if (!GetFileInformationByHandle(handle.get(), &info)) {
            throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), "Inspect empty profile");
        }
        if ((info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) !=
            FILE_ATTRIBUTE_DIRECTORY) {
            throw std::runtime_error("The Personal profile must be a regular directory.");
        }
        // The filesystem refuses to remove a directory if any content has appeared in it.
        FILE_DISPOSITION_INFO disposition{TRUE};
        if (!SetFileInformationByHandle(handle.get(), FileDispositionInfo, &disposition, sizeof(disposition))) {
            throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), "Remove empty profile");
        }
    }
    // Never replace another instance's directory or user files.
    if (!MoveFileW(staging.c_str(), profile.c_str())) {
        throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), "Publish Personal profile");
    }
#else
    fs::rename(staging, profile);  // Can replace an empty directory only.
#endif
}

}  // namespace

void initializeProfile(const fs::path& profile) {
    if (!profile.is_absolute()) {
        throw std::runtime_error("The user configuration directory is unavailable.");
    }
    if (!needsDefaults(profile)) {
        return;
    }

    // Finish every write, including close, before exposing anything to another application instance.
    fs::create_directories(profile.parent_path());
    auto pattern = profile.u8string() + u8".init-XXXXXX";
    if (!g_mkdtemp(reinterpret_cast<char*>(pattern.data()))) {
        throw std::system_error(errno, std::generic_category(), "Create temporary Personal profile");
    }
    const fs::path staging(pattern);
    try {
        for (const auto& item: defaultFiles) {
            const auto path = staging / item.path;
            fs::create_directories(path.parent_path());
            std::ofstream file;
            file.exceptions(std::ios::failbit | std::ios::badbit);
            file.open(path, std::ios::binary);
            file.write(item.contents.data(), static_cast<std::streamsize>(item.contents.size()));
            file.close();
        }
        fs::create_directory(staging / ".personal-initialized");
        publishProfile(staging, profile);
    } catch (...) {
        std::error_code ignored;
        fs::remove_all(staging, ignored);
        // Another window may have finished first. Keep its entire profile untouched.
        if (needsDefaults(profile)) {
            throw;
        }
    }
}

}  // namespace xoj::personal
