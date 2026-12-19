#include "PersonalUpdate.h"

#ifdef _WIN32

#include <array>
#include <charconv>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <json/json.h>

#include "config.h"
#include "util/PathUtil.h"
#include "util/XojMsgBox.h"

#include <windows.h>
#include <winhttp.h>

namespace xoj::personal {
namespace {

constexpr wchar_t API_HOST[] = L"api.github.com";
constexpr wchar_t API_PATH[] = L"/repos/somebody-01/Xournal-Personal-Edition/releases/latest";
constexpr char DOWNLOAD_ROOT[] = "https://github.com/somebody-01/Xournal-Personal-Edition/releases/download/";
constexpr size_t MAX_RESPONSE_BYTES = 1024 * 1024;
constexpr ULONGLONG REQUEST_LIMIT_MS = 15000;

using Version = std::array<unsigned, 3>;
using WebHandle = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;
using FileHandle = std::unique_ptr<void, decltype(&CloseHandle)>;

struct Update {
    std::string tag;
    std::string download;
};

// The handle is exclusive across processes. Never contact GitHub when the
// marker cannot be persisted, even if an earlier request was unsuccessful.
bool claimLocalDay() {
    const auto dir = Util::getConfigFolder();
    if (!dir.is_absolute()) {
        return false;
    }
    std::filesystem::create_directories(dir);
    const auto path = dir / "update-check.date";
    HANDLE raw = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
                             FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_WRITE_THROUGH, nullptr);
    if (raw == INVALID_HANDLE_VALUE) {
        return false;
    }
    FileHandle marker(raw, CloseHandle);
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(marker.get(), &info) || info.nNumberOfLinks != 1 ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) ||
        info.nFileSizeHigh != 0 || info.nFileSizeLow > 8) {
        return false;
    }

    SYSTEMTIME date{};
    GetLocalTime(&date);
    char today[9]{};
    if (std::snprintf(today, sizeof(today), "%04u%02u%02u", unsigned(date.wYear), unsigned(date.wMonth),
                      unsigned(date.wDay)) != 8) {
        return false;
    }
    char previous[9]{};
    DWORD count = 0;
    if (!ReadFile(marker.get(), previous, 8, &count, nullptr) || count != info.nFileSizeLow ||
        (count == 8 && std::string_view(previous, 8) >= today)) {
        return false;
    }
    LARGE_INTEGER zero{};
    return SetFilePointerEx(marker.get(), zero, nullptr, FILE_BEGIN) &&
           WriteFile(marker.get(), today, 8, &count, nullptr) && count == 8 && FlushFileBuffers(marker.get());
}

// Accept exactly three canonical unsigned decimal components. Reject signs,
// whitespace, suffixes, overflow, embedded NULs and extra components.
std::optional<Version> parseVersion(std::string_view text) {
    Version result{};
    for (size_t i = 0; i < result.size(); ++i) {
        const size_t dot = text.find('.');
        if ((dot == text.npos) != (i == result.size() - 1)) {
            return std::nullopt;
        }
        const auto part = text.substr(0, dot);
        if (part.empty() || (part.size() > 1 && part.front() == '0')) {
            return std::nullopt;
        }
        const auto end = part.data() + part.size();
        const auto parsed = std::from_chars(part.data(), end, result[i]);
        if (parsed.ec != std::errc{} || parsed.ptr != end) {
            return std::nullopt;
        }
        if (dot != text.npos) {
            text.remove_prefix(dot + 1);
        }
    }
    return result;
}

std::unique_ptr<Update> findUpdate(const std::string& body) {
    Json::CharReaderBuilder options;
    Json::CharReaderBuilder::strictMode(&options.settings_);
    options["stackLimit"] = 48;
    options["collectComments"] = false;
    options["rejectDupKeys"] = true;
    options["failIfExtra"] = true;
    std::unique_ptr<Json::CharReader> reader(options.newCharReader());
    Json::Value root;
    if (!reader || !reader->parse(body.data(), body.data() + body.size(), &root, nullptr) || !root.isObject()) {
        return {};
    }
    const auto& release = std::as_const(root);
    if (!release["draft"].isBool() || release["draft"].asBool() || !release["prerelease"].isBool() ||
        release["prerelease"].asBool() || !release["tag_name"].isString() || !release["assets"].isArray()) {
        return {};
    }
    const auto tag = release["tag_name"].asString();
    if (tag.empty() || tag.front() != 'v') {
        return {};
    }
    const auto latest = parseVersion(std::string_view(tag).substr(1));
    const auto current = parseVersion(PROJECT_VERSION);
    if (!latest || !current || *latest <= *current) {
        return {};
    }
    // JSON can confirm a published asset, but cannot supply a different
    // host, path, query string, executable or browser command.
    const auto name = "Xournal-Personal-Edition-" + tag + "-Setup-x64.exe";
    const auto url = DOWNLOAD_ROOT + tag + "/" + name;
    for (const auto& asset: release["assets"]) {
        if (asset.isObject() && asset["state"].isString() && asset["state"].asString() == "uploaded" &&
            asset["name"].isString() && asset["name"].asString() == name &&
            asset["browser_download_url"].isString() && asset["browser_download_url"].asString() == url) {
            return std::make_unique<Update>(Update{tag, url});
        }
    }
    return {};
}

std::unique_ptr<Update> checkLatest() {
    if (!claimLocalDay()) {
        return {};
    }
    const ULONGLONG start = GetTickCount64();
    WebHandle session(WinHttpOpen(L"Xournal-Personal-Edition", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                  WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0), WinHttpCloseHandle);
    DWORD attempts = 1;
    if (!session || !WinHttpSetTimeouts(session.get(), 3000, 4000, 4000, 5000) ||
        !WinHttpSetOption(session.get(), WINHTTP_OPTION_CONNECT_RETRIES, &attempts, sizeof(attempts))) {
        return {};
    }
    WebHandle connection(WinHttpConnect(session.get(), API_HOST, INTERNET_DEFAULT_HTTPS_PORT, 0), WinHttpCloseHandle);
    if (!connection) {
        return {};
    }
    WebHandle request(WinHttpOpenRequest(connection.get(), L"GET", API_PATH, nullptr, WINHTTP_NO_REFERER,
                                          WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE | WINHTTP_FLAG_REFRESH),
                      WinHttpCloseHandle);
    DWORD redirects = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    DWORD disable = WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_AUTHENTICATION;
    constexpr wchar_t headers[] = L"Accept: application/vnd.github+json\r\nX-GitHub-Api-Version: 2022-11-28\r\n";
    if (!request || !WinHttpSetOption(request.get(), WINHTTP_OPTION_REDIRECT_POLICY, &redirects, sizeof(redirects)) ||
        !WinHttpSetOption(request.get(), WINHTTP_OPTION_DISABLE_FEATURE, &disable, sizeof(disable)) ||
        !WinHttpSendRequest(request.get(), headers, static_cast<DWORD>(std::size(headers) - 1),
                            WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.get(), nullptr)) {
        return {};
    }
    DWORD status = 0;
    DWORD size = sizeof(status);
    if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX) || status != 200) {
        return {};
    }
    std::string body;
    std::array<char, 8192> buffer{};
    while (GetTickCount64() - start < REQUEST_LIMIT_MS) {
        DWORD received = 0;
        if (!WinHttpReadData(request.get(), buffer.data(), static_cast<DWORD>(buffer.size()), &received) ||
            body.size() + received > MAX_RESPONSE_BYTES || GetTickCount64() - start >= REQUEST_LIMIT_MS) {
            return {};
        }
        if (!received) {
            return findUpdate(body);
        }
        body.append(buffer.data(), received);
    }
    return {};
}

void worker(GTask* task, gpointer, gpointer, GCancellable*) noexcept {
    std::unique_ptr<Update> update;
    try {
        update = checkLatest();
    } catch (...) {
        // The offline application remains fully usable on any update error.
    }
    g_task_return_pointer(task, update.release(), [](gpointer data) { delete static_cast<Update*>(data); });
}

void onResponse(GtkDialog* dialog, int response, gpointer download) noexcept {
    if (response == GTK_RESPONSE_ACCEPT) {
        XojMsgBox::openURL(gtk_window_get_transient_for(GTK_WINDOW(dialog)), static_cast<const char*>(download));
    }
    gtk_widget_destroy(GTK_WIDGET(dialog));
}

// GTask dispatches completion to the GTK context which created it. A weak
// window reference makes closing the app during a slow request harmless.
void completed(GObject*, GAsyncResult* result, gpointer) noexcept {
    auto* task = G_TASK(result);
    std::unique_ptr<Update> update(static_cast<Update*>(g_task_propagate_pointer(task, nullptr)));
    if (!update) {
        return;
    }
    auto* ref = static_cast<GWeakRef*>(g_task_get_task_data(task));
    auto* parent = static_cast<GtkWindow*>(g_weak_ref_get(ref));
    if (!parent) {
        return;
    }
    if (gtk_widget_get_mapped(GTK_WIDGET(parent)) && !gtk_widget_in_destruction(GTK_WIDGET(parent))) {
        auto* dialog = gtk_message_dialog_new(parent, GtkDialogFlags(GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT),
                                              GTK_MESSAGE_QUESTION, GTK_BUTTONS_NONE, "%s", "Xournal++ Personal 有新版本");
        gtk_message_dialog_format_secondary_text(
                GTK_MESSAGE_DIALOG(dialog), "当前版本  v%s\n最新版本  %s\n\n是否用默认浏览器下载新版本的安装程序？",
                PROJECT_VERSION, update->tag.c_str());
        gtk_dialog_add_button(GTK_DIALOG(dialog), "取消", GTK_RESPONSE_CANCEL);
        gtk_dialog_add_button(GTK_DIALOG(dialog), "下载更新", GTK_RESPONSE_ACCEPT);
        gtk_dialog_set_default_response(GTK_DIALOG(dialog), GTK_RESPONSE_CANCEL);
        g_signal_connect_data(dialog, "response", G_CALLBACK(onResponse), g_strdup(update->download.c_str()),
                              [](gpointer data, GClosure*) { g_free(data); }, G_CONNECT_DEFAULT);
        gtk_widget_show(dialog);
    }
    g_object_unref(parent);
}

}  // namespace

void scheduleUpdateCheck(GtkWindow* window) noexcept {
    if (!window || !gtk_widget_get_visible(GTK_WIDGET(window))) {
        return;
    }
    auto* ref = new (std::nothrow) GWeakRef{};
    if (!ref) {
        return;
    }
    g_weak_ref_init(ref, G_OBJECT(window));
    auto* task = g_task_new(nullptr, nullptr, completed, nullptr);
    g_task_set_task_data(task, ref, [](gpointer data) {
        auto* weak = static_cast<GWeakRef*>(data);
        g_weak_ref_clear(weak);
        delete weak;
    });
    g_task_run_in_thread(task, worker);
    g_object_unref(task);
}

}  // namespace xoj::personal

#endif
