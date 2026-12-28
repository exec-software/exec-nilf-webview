// Copyright (C) 2026 Execute Software. SPDX-License-Identifier: MIT
#include "download_linux.hpp"
#include <atomic>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <limits.h>
#include <linux/fs.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <utility>

namespace nilwebview {
namespace {
// Never reuse a transfer ID on another view or after remounting a slot.
std::int64_t next_transfer() noexcept {
    static std::atomic<std::int64_t> last{0};
    auto value = last.load(std::memory_order_relaxed);
    do {
        if (value == INT64_MAX) return 0;
    } while (!last.compare_exchange_weak(value, value + 1, std::memory_order_relaxed));
    return value + 1;
}

bool http_url(const char *raw, std::string &url) {
    if (!raw || strnlen(raw, 4097) > 4096) return false;
    url = raw;
    if (url == "about:blank" || !navigation_uri(url) || !utf8(url)) return false;
    const auto authority = url.find("://") + 3;
    const auto end = url.find_first_of("/?#", authority);
    return url.find('@', authority) >= end;
}

// A suggested name is display data. Drop directory components, controls,
// direction overrides and hidden-file prefixes. Never derive a path from it.
std::string suggested_name(const char *raw) {
    if (!raw || strnlen(raw, 4097) > 4096 || !g_utf8_validate(raw, -1, nullptr)) return "download";
    std::string name;
    const char *leaf = raw;
    for (auto *p = raw; *p; ++p) if (*p == '/' || *p == '\\') leaf = p + 1;
    for (auto *p = leaf; *p; p = g_utf8_next_char(p)) {
        const auto c = g_utf8_get_char(p);
        if (name.empty() && (c == '.' || c == '-' || g_unichar_isspace(c))) continue;
        const auto n = static_cast<std::size_t>(g_utf8_next_char(p) - p);
        if (name.size() + n > 180) break;
        if (!g_unichar_isprint(c) || g_unichar_type(c) == G_UNICODE_FORMAT ||
            (c < 128 && std::strchr(":*?\"<>|", static_cast<int>(c)))) name += '_';
        else name.append(p, n);
    }
    while (!name.empty() && (name.back() == ' ' || name.back() == '.')) name.pop_back();
    return name.empty() ? "download" : name;
}

// Refuse symlinks at every component, including ancestors of the selected
// folder. A descriptor walk also works on Linux versions without openat2.
int open_directory(const std::string &absolute) noexcept {
    constexpr int flags = O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW | O_PATH;
    int current = open("/", flags);
    for (std::size_t at = 1; current >= 0 && at < absolute.size();) {
        auto end = absolute.find('/', at);
        if (end == std::string::npos) end = absolute.size();
        const auto size = end - at;
        if (!size || size > NAME_MAX) { close(current); return -1; }
        char component[NAME_MAX + 1];
        std::memcpy(component, absolute.data() + at, size);
        component[size] = 0;
        const int next = openat(current, component, flags);
        close(current);
        current = next;
        at = end + 1;
    }
    return current;
}

bool same_directory(int fd, int parent, const char *path) noexcept {
    struct stat held{}, named{};
    return fstat(fd, &held) == 0 && fstatat(parent, path, &named, AT_SYMLINK_NOFOLLOW) == 0 &&
           held.st_dev == named.st_dev && held.st_ino == named.st_ino;
}
} // namespace

// WebKit accepts a path, not a descriptor. Give it only a fixed filename in
// a fresh private directory. Keep both directory descriptors for cleanup and
// atomic no-replace publication, independent of later name resolution.
struct BrowserDownloads::Destination {
    int parent = -1, stage = -1;
    std::string directory, leaf, temporary, payload;

    ~Destination() {
        if (stage >= 0) {
            // Limit cleanup to WebKit's destination and its in-progress file.
            unlinkat(stage, "data.wkdownload", 0);
            unlinkat(stage, "data", 0);
            if (same_directory(stage, parent, temporary.c_str())) unlinkat(parent, temporary.c_str(), AT_REMOVEDIR);
            close(stage);
        }
        if (parent >= 0) close(parent);
    }

    bool current_directory() const noexcept {
        const int current = open_directory(directory);
        if (current < 0) return false;
        const bool same = same_directory(parent, current, ".");
        close(current);
        return same;
    }

    bool prepare(const std::string &path) {
        if (path.empty() || path.front() != '/' || path.size() >= PATH_MAX ||
            path.find("//") != std::string::npos || path.find("/./") != std::string::npos ||
            path.find("/../") != std::string::npos) return false;
        const auto slash = path.rfind('/');
        leaf = path.substr(slash + 1);
        if (leaf.empty() || leaf == "." || leaf == ".." || leaf.size() > NAME_MAX) return false;
        directory = slash == 0 ? "/" : path.substr(0, slash);
        parent = open_directory(directory);
        if (parent < 0) return false;
        struct stat existing{};
        if (fstatat(parent, leaf.c_str(), &existing, AT_SYMLINK_NOFOLLOW) == 0 || errno != ENOENT) return false;

        std::unique_ptr<char, decltype(&g_free)> random(g_uuid_string_random(), g_free);
        temporary = std::string(".nilwv-") + random.get();
        payload = path.substr(0, slash + 1) + temporary + "/data";
        if (payload.size() >= PATH_MAX || mkdirat(parent, temporary.c_str(), 0700) != 0) return false;
        stage = openat(parent, temporary.c_str(), O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW | O_RDONLY);
        struct stat folder{};
        if (stage < 0 || fstat(stage, &folder) != 0 || folder.st_uid != geteuid() ||
            (folder.st_mode & 0777) != 0700) {
            if (stage >= 0) close(std::exchange(stage, -1));
            unlinkat(parent, temporary.c_str(), AT_REMOVEDIR);
            return false;
        }
        return current_directory() && same_directory(stage, parent, temporary.c_str());
    }

    bool publish(std::int64_t &received, std::int64_t total) const noexcept {
        if (!current_directory() || !same_directory(stage, parent, temporary.c_str())) return false;
        const int fd = openat(stage, "data", O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
        if (fd < 0) return false;
        struct stat file{};
        const bool valid = fstat(fd, &file) == 0 && S_ISREG(file.st_mode) &&
                           file.st_uid == geteuid() && file.st_nlink == 1 &&
                           (total < 0 || file.st_size == total) && fchmod(fd, 0600) == 0 &&
                           fstat(fd, &file) == 0 && (file.st_mode & 07777) == 0600;
        close(fd);
        if (!valid || syscall(SYS_renameat2, stage, "data", parent, leaf.c_str(), RENAME_NOREPLACE) != 0)
            return false;
        received = file.st_size;
        return true;
    }
};

BrowserDownloads::BrowserDownloads() = default;
BrowserDownloads::~BrowserDownloads() { release(Phase::idle, "", true); }

bool BrowserDownloads::attachment(WebKitResponsePolicyDecision *decision) {
    if (!webkit_response_policy_decision_is_main_frame_main_resource(decision)) return false;
    auto *response = webkit_response_policy_decision_get_response(decision);
    std::string uri;
    if (!response || !http_url(webkit_uri_response_get_uri(response), uri)) return false;
    const auto status = webkit_uri_response_get_status_code(response);
    if (status < 200 || status >= 300 || status == 204 || status == 205) return false;
    if (!webkit_response_policy_decision_is_mime_type_supported(decision)) return true;
    auto *headers = webkit_uri_response_get_http_headers(response);
    char *disposition = nullptr;
    const bool attachment = headers && soup_message_headers_get_content_disposition(headers, &disposition, nullptr) &&
                            disposition && !g_ascii_strcasecmp(disposition, "attachment");
    g_free(disposition);
    return attachment;
}

bool BrowserDownloads::start(WebKitDownload *download) {
    if (phase_ != Phase::idle) return false;
    auto *request = webkit_download_get_request(download);
    if (!request || !http_url(webkit_uri_request_get_uri(request), url_)) return false;
    phase_ = Phase::waiting;
    download_ = WEBKIT_DOWNLOAD(g_object_ref(download));
    webkit_download_set_allow_overwrite(download, FALSE);
    g_signal_connect(download, "decide-destination", G_CALLBACK(decide), this);
    g_signal_connect(download, "received-data", G_CALLBACK(received), this);
    g_signal_connect(download, "failed", G_CALLBACK(failed), this);
    g_signal_connect(download, "finished", G_CALLBACK(finished), this);
    return true;
}

gboolean BrowserDownloads::decide(WebKitDownload *download, const char *suggested, gpointer data) noexcept {
    auto &self = *static_cast<BrowserDownloads *>(data);
    try {
        auto *response = webkit_download_get_response(download);
        if (response && self.phase_ == Phase::waiting && http_url(webkit_uri_response_get_uri(response), self.url_)) {
            self.name_ = suggested_name(suggested);
            self.received_ = 0;
            self.detail_ = "";
            auto *headers = webkit_uri_response_get_http_headers(response);
            self.total_ = headers && soup_message_headers_get_encoding(headers) == SOUP_ENCODING_CONTENT_LENGTH &&
                          !soup_message_headers_get_one(headers, "Content-Encoding")
                          ? soup_message_headers_get_content_length(headers) : -1;
            self.id_ = next_transfer();
            if (self.id_) {
                self.phase_ = Phase::requested;
                self.request_unread_ = true;
                // TRUE without a destination pauses this original request.
                return TRUE;
            }
        }
    } catch (...) { /* No allocation failure may fall through to WebKit's default destination. */ }
    self.release(Phase::idle, "", true);
    return TRUE;
}

void BrowserDownloads::received(WebKitDownload *download, guint64, gpointer data) noexcept {
    auto &self = *static_cast<BrowserDownloads *>(data);
    if (self.phase_ != Phase::running) return;
    self.received_ = static_cast<std::int64_t>(webkit_download_get_received_data_length(download));
    self.unread_ = true; // Coalesce progress. A terminal event supersedes it.
}

void BrowserDownloads::failed(WebKitDownload *, GError *, gpointer data) noexcept {
    auto &self = *static_cast<BrowserDownloads *>(data);
    if (self.phase_ == Phase::waiting) self.release(Phase::idle);
    else self.release(Phase::failed, "Download interrupted");
}

void BrowserDownloads::finished(WebKitDownload *, gpointer data) noexcept {
    auto &self = *static_cast<BrowserDownloads *>(data);
    if (self.phase_ == Phase::waiting) self.release(Phase::idle);
    else if (self.destination_ && self.destination_->publish(self.received_, self.total_)) self.release(Phase::completed);
    else self.release(Phase::failed, "Could not save the download");
}

void BrowserDownloads::release(Phase phase, const char *detail, bool cancel) noexcept {
    if (auto *download = std::exchange(download_, nullptr)) {
        g_signal_handlers_disconnect_by_data(download, this);
        if (cancel) webkit_download_cancel(download);
        g_object_unref(download);
    }
    destination_.reset();
    phase_ = phase;
    if (phase == Phase::idle) request_unread_ = false;
    unread_ = phase != Phase::idle;
    detail_ = detail;
}

void BrowserDownloads::poll(Context &state, nilwv_result_v1 *out) {
    if (!request_unread_ && !unread_) { success(out, 0); return; }
    // If WebKit fails before the host polls, retain both observations in
    // order. An expired request can no longer be accepted or cancelled.
    const char *label = request_unread_ ? "requested" : phase_ == Phase::running ? "progress" :
                        phase_ == Phase::completed ? "completed" : phase_ == Phase::cancelled ? "cancelled" : "failed";
    state.text(out, "{\"id\":" + std::to_string(id_) + ",\"state\":" + json_string(label) +
               ",\"url\":" + json_string(url_) + ",\"name\":" + json_string(name_) +
               ",\"received\":" + std::to_string(received_) + ",\"total\":" + std::to_string(total_) +
               ",\"detail\":" + json_string(request_unread_ ? "" : detail_) + "}");
    if (request_unread_) { request_unread_ = false; return; }
    unread_ = false;
    if (!download_) phase_ = Phase::idle;
}

void BrowserDownloads::command(Context &state, std::int64_t command, std::int64_t transfer,
                               nilwv_text_v1 path, nilwv_result_v1 *out) {
    if (command == NILWV_DOWNLOAD_POLL) { poll(state, out); return; }
    if (!download_ || transfer != id_ || phase_ == Phase::waiting || request_unread_) {
        state.fail(out, NILWV_E_HANDLE, "Unknown or inactive download"); return;
    }
    if (command == NILWV_DOWNLOAD_CANCEL) {
        release(Phase::cancelled, "", true);
    } else {
        if (phase_ != Phase::requested) { state.fail(out, NILWV_E_BUSY, "Download already accepted"); return; }
        std::string selected;
        if (!state.read_text(path, selected, out, false)) return;
        auto target = std::make_unique<Destination>();
        if (!target->prepare(selected)) {
            state.fail(out, NILWV_E_ARGUMENT, "Choose a new absolute file in a writable directory"); return;
        }
        destination_ = std::move(target);
        phase_ = Phase::running;
        webkit_download_set_destination(download_, destination_->payload.c_str());
    }
    success(out, 0);
}
} // namespace nilwebview
