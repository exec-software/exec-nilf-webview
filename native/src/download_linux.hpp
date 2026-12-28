// Copyright (C) 2026 Execute Software. SPDX-License-Identifier: MIT
#pragma once
#include "provider_shared.hpp"
#include "nilwebview/download_v1.h"
#include <webkit/webkit.h>

namespace nilwebview {
// One retained WebKit request per opted-in mounted view. All calls and
// callbacks are on the GTK owner thread. Closing disconnects before cancel.
class BrowserDownloads final {
public:
    BrowserDownloads();
    BrowserDownloads(const BrowserDownloads &) = delete;
    BrowserDownloads &operator=(const BrowserDownloads &) = delete;
    ~BrowserDownloads();

    bool start(WebKitDownload *);
    void command(Context &, std::int64_t, std::int64_t, nilwv_text_v1, nilwv_result_v1 *);
    static bool attachment(WebKitResponsePolicyDecision *);

private:
    struct Destination;
    enum class Phase { idle, waiting, requested, running, completed, cancelled, failed };
    WebKitDownload *download_ = nullptr;
    std::unique_ptr<Destination> destination_;
    Phase phase_ = Phase::idle;
    bool request_unread_ = false, unread_ = false;
    std::int64_t id_ = 0, received_ = 0, total_ = -1;
    std::string url_, name_;
    const char *detail_ = "";

    static gboolean decide(WebKitDownload *, const char *, gpointer) noexcept;
    static void received(WebKitDownload *, guint64, gpointer) noexcept;
    static void failed(WebKitDownload *, GError *, gpointer) noexcept;
    static void finished(WebKitDownload *, gpointer) noexcept;
    void release(Phase, const char *detail = "", bool cancel = false) noexcept;
    void poll(Context &, nilwv_result_v1 *);
};
} // namespace nilwebview
