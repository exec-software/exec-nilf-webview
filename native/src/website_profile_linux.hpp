// Copyright (C) 2026 Execute Software. SPDX-License-Identifier: MIT
#pragma once
#include "provider_shared.hpp"
#include <webkit/webkit.h>
#include <cerrno>
#include <fcntl.h>
#include <string>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

namespace nilwebview {

// The host chooses and protects the parent tree. WebKit takes paths, not
// descriptors. Keep the root inode locked and verify private entries before
// allowing WebKit to open its own databases. Never fall back to default paths.
class WebsiteProfile {
    struct File {
        explicit File(int fd) : value(fd) {}
        ~File() { if (value >= 0) close(value); }
        File(const File &) = delete;
        File &operator=(const File &) = delete;
        int value;
    };
    static constexpr int flags = O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW;
    static bool private_dir(int fd) {
        struct stat info{};
        return fd >= 0 && !fstat(fd, &info) && S_ISDIR(info.st_mode) &&
               info.st_uid == geteuid() && (info.st_mode & 0777) == 0700;
    }
    static int child_dir(int root, const char *name) {
        if (mkdirat(root, name, 0700) && errno != EEXIST) return -1;
        return openat(root, name, flags);
    }
    static bool prepare_storage(int root) {
        const File data(child_dir(root, "data"));
        if (!private_dir(data.value)) return false;
        const File cache(child_dir(root, "cache"));
        if (!private_dir(cache.value)) return false;
        // SQLite will use the file directly. Refuse aliases and special
        // files and ensure the first creation is private under any umask.
        const File db(openat(data.value, "cookies.sqlite",
                             O_CLOEXEC | O_RDWR | O_NOFOLLOW | O_NONBLOCK | O_CREAT, 0600));
        struct stat info{};
        return db.value >= 0 && !fstat(db.value, &info) && S_ISREG(info.st_mode) &&
               info.st_uid == geteuid() && info.st_nlink == 1 && (info.st_mode & 0777) == 0600;
    }
    static bool same_directory(int fd, const char *path) {
        struct stat locked{}, current{};
        return !fstat(fd, &locked) && !lstat(path, &current) &&
               locked.st_dev == current.st_dev && locked.st_ino == current.st_ino;
    }

    File root_{-1};
    std::string directory_;
    WebKitNetworkSession *session_ = nullptr;

public:
    ~WebsiteProfile() { if (session_) g_object_unref(session_); }

    WebKitNetworkSession *get(Context &context, nilwv_text_v1 requested, nilwv_result_v1 *out,
                              GCallback cancel_download) {
        std::string path;
        if (!context.read_text(requested, path, out, false)) return nullptr;
        if (path.front() != '/' || path.back() == '/' || path.find("//") != std::string::npos ||
            (path + "/").find("/./") != std::string::npos || (path + "/").find("/../") != std::string::npos) {
            context.fail(out, NILWV_E_ARGUMENT, "Expected an absolute, normalized website profile directory");
            return nullptr;
        }
        if (session_) {
            if (directory_ != path || !private_dir(root_.value) || !same_directory(root_.value, path.c_str())) {
                context.fail(out, NILWV_E_BUSY, "Website profile changed or already selected in this context");
                return nullptr;
            }
            return session_;
        }

        File root(open(path.c_str(), flags));
        if (!private_dir(root.value)) {
            context.fail(out, NILWV_E_ARGUMENT, "Expected an existing private website profile directory");
            return nullptr;
        }
        if (flock(root.value, LOCK_EX | LOCK_NB)) {
            context.fail(out, NILWV_E_BUSY, "Could not lock the website profile");
            return nullptr;
        }
        if (!prepare_storage(root.value) || !same_directory(root.value, path.c_str())) {
            context.fail(out, NILWV_E_UNAVAILABLE, "Private website storage is unavailable");
            return nullptr;
        }
        const auto data = path + "/data", cache = path + "/cache", cookies = data + "/cookies.sqlite";
        auto *network = webkit_network_session_new(data.c_str(), cache.c_str());
        if (!network) {
            context.fail(out, NILWV_E_NATIVE, "WebKit website profile creation failed");
            return nullptr;
        }
        g_signal_connect(network, "download-started", cancel_download, nullptr);
        webkit_network_session_set_persistent_credential_storage_enabled(network, FALSE);
        webkit_network_session_set_tls_errors_policy(network, WEBKIT_TLS_ERRORS_POLICY_FAIL);
        webkit_cookie_manager_set_persistent_storage(webkit_network_session_get_cookie_manager(network),
                                                    cookies.c_str(), WEBKIT_COOKIE_PERSISTENT_STORAGE_SQLITE);
        directory_.swap(path);
        std::swap(root_.value, root.value);
        session_ = network;
        return session_;
    }
};
} // namespace nilwebview
