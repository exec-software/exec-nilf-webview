// Copyright (C) 2026 Execute Software. SPDX-License-Identifier: MIT
#include "nilwebview/provider_v1.h"
#include "nilwebview/browser_v1.h"
#include "nilwebview/gtk4_v1.h"
#include <dlfcn.h>
#include <gtk/gtk.h>
#include <libsoup/soup.h>
#include <webkit/webkit.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {
void check(bool ok, const char *step) {
    if (ok) return;
    std::fprintf(stderr, "GTK browser failed at %s\n", step);
    std::exit(EXIT_FAILURE);
}

struct Site {
    unsigned jumps = 0, frames = 0, articles = 0, posts = 0, popups = 0;
    SoupServerMessage *slow = nullptr;
};

// The synthetic site lives on a random loopback port in this test's own
// main context. Native events drive the test without a page bridge.
void serve(SoupServer *server, SoupServerMessage *msg, const char *path, GHashTable *, gpointer data) {
    auto &site = *static_cast<Site *>(data);
    const char *html = "<!doctype html><title>fixture</title>";
    if (!std::strcmp(path, "/start")) {
        html = "<a id='jump' href='/jump'>next</a>";
    } else if (!std::strcmp(path, "/jump")) {
        ++site.jumps;
        soup_server_message_set_redirect(msg, SOUP_STATUS_FOUND, "/landing");
        return;
    } else if (!std::strcmp(path, "/landing")) {
        html = "<iframe src='/frame'></iframe><a id='link' href='/article'>article</a>"
               "<a id='popup' href='/popup' target='_blank'>popup</a>";
    } else if (!std::strcmp(path, "/frame")) {
        ++site.frames;
    } else if (!std::strcmp(path, "/article")) {
        ++site.articles;
        html = "<form method='post' action='/submit'><input name='answer' value='42'></form>";
    } else if (!std::strcmp(path, "/submit")) {
        const auto *body = soup_server_message_get_request_body(msg);
        check(!std::strcmp(soup_server_message_get_method(msg), "POST") && body->length == 9 &&
              !std::memcmp(body->data, "answer=42", 9), "POST body preserved");
        ++site.posts;
    } else if (!std::strcmp(path, "/popup")) {
        ++site.popups;
    } else if (!std::strcmp(path, "/waiting")) {
        site.slow = SOUP_SERVER_MESSAGE(g_object_ref(msg));
#if SOUP_CHECK_VERSION(3, 2, 0)
        (void)server;
        soup_server_message_pause(msg);
#else
        soup_server_pause_message(server, msg);
#endif
        return;
    }
    soup_server_message_set_status(msg, SOUP_STATUS_OK, nullptr);
    soup_server_message_set_response(msg, "text/html", SOUP_MEMORY_COPY, html, std::strlen(html));
}

std::string text(const nilwv_result_v1 &result) {
    return std::string(result.text.data ? result.text.data : "", result.text.size);
}
} // namespace

int main() {
    const auto *api = nilwebview_provider_v1_get_api(NILWV_ABI_V1, sizeof(nilwv_api_v1));
    const auto browser = reinterpret_cast<nilwv_browser_v1_fn>(dlsym(RTLD_DEFAULT, NILWV_BROWSER_V1_SYMBOL));
    check(api && api->size == sizeof(*api) && !api->capabilities && browser, "optional export and unchanged v1");
    nilwv_context_v1 *context = nullptr;
    nilwv_result_v1 result{sizeof(nilwv_result_v1), 0, 0, {}};
    api->context_create(&context, &result);
    check(!result.code && context, "context");
    auto *host = GTK_WINDOW(gtk_window_new());
    auto *slot = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_window_set_child(host, slot);
    gtk_window_present(host);
    nilwebview_provider_v1_mount_gtk4(context, slot, &result);
    auto id = result.number;
    check(!result.code && id > 0, "mount");
    auto *child = gtk_widget_get_first_child(slot);
    check(WEBKIT_IS_WEB_VIEW(child), "mounted WebKit child");

    Site site;
    auto *server = soup_server_new(nullptr, nullptr);
    soup_server_add_handler(server, nullptr, serve, &site, nullptr);
    check(soup_server_listen_local(server, 0, SOUP_SERVER_LISTEN_IPV4_ONLY, nullptr), "start loopback fixture");
    auto *uris = soup_server_get_uris(server);
    check(uris && uris->data, "fixture address");
    const auto base = "http://127.0.0.1:" + std::to_string(g_uri_get_port(static_cast<GUri *>(uris->data)));
    g_slist_free_full(uris, reinterpret_cast<GDestroyNotify>(g_uri_unref));

    auto command = [&](int64_t action, int32_t expected = 0) {
        browser(context, id, action, &result);
        if (result.code != expected)
            std::fprintf(stderr, "command %lld: code %d, %s\n", static_cast<long long>(action), result.code, text(result).c_str());
        check(result.code == expected, "browser command status");
        return result.number;
    };
    auto navigate = [&](const char *path) {
        const auto uri = base + path;
        api->navigate(context, id, {uri.data(), uri.size()}, &result);
        check(!result.code && result.number > 0, "explicit navigate");
        return result.number;
    };
    int64_t pending_script = 0;
    auto evaluate = [&](const std::string &script) {
        api->evaluate_function(context, id, {script.data(), script.size()}, &result);
        check(!result.code && result.number > 0, "start page action");
        pending_script = result.number;
    };

    bool enabled = false;
    int64_t completed = 0, failed = 0;
    int requests = 0, ready = 0, redirects = 0, starts = 0, commits = 0, finishes = 0, failures = 0;
    std::string last_finished, changed;
    auto pump = [&] {
        api->poll(context, id, &result);
        check(!result.code, "base poll");
        if (const auto snapshot = result.number) {
            api->event_number(context, snapshot, {"kind", 4}, &result);
            check(!result.code, "event kind");
            const auto kind = result.number;
            api->event_number(context, snapshot, {"operation", 9}, &result);
            check(!result.code, "event operation");
            if (kind == NILWV_EVENT_READY) ++ready;
            else if (kind == NILWV_EVENT_NAVIGATION_COMPLETED) completed = result.number;
            else if (kind == NILWV_EVENT_NAVIGATION_FAILED) failed = result.number;
            else if (kind == NILWV_EVENT_NAVIGATION_REQUESTED) ++requests;
            else {
                check(kind == NILWV_EVENT_SCRIPT_COMPLETED && result.number == pending_script, "unexpected base event");
                pending_script = 0;
            }
            api->release_event(context, snapshot, &result);
            check(!result.code, "release event");
        }
        if (enabled) {
            while (const auto kind = command(NILWV_BROWSER_POLL)) {
                const auto uri = text(result);
                check(!uri.empty() && uri != base + "/frame" && uri != base + "/popup", "only main-view URLs");
                if (kind == NILWV_BROWSER_STARTED) ++starts;
                else if (kind == NILWV_BROWSER_REDIRECTED) ++redirects;
                else if (kind == NILWV_BROWSER_COMMITTED) ++commits;
                else if (kind == NILWV_BROWSER_FINISHED) { ++finishes; last_finished = uri; }
                else if (kind == NILWV_BROWSER_FAILED) ++failures;
                else if (kind == NILWV_BROWSER_URI_CHANGED) changed = uri;
                else check(false, "known browser event");
            }
            check(!result.text.size, "empty browser queue");
        }
    };
    auto wait = [&](auto predicate, const char *step) {
        const auto deadline = g_get_monotonic_time() + 10 * G_TIME_SPAN_SECOND;
        while (pending_script || !predicate()) {
            check(g_get_monotonic_time() < deadline, step);
            pump();
            g_usleep(1000);
        }
    };

    command(NILWV_BROWSER_ENABLE, NILWV_E_NOT_READY);
    wait([&] { return ready == 1; }, "ready");
    api->show(context, id, &result);
    check(!result.code, "show");
    command(NILWV_BROWSER_POLL, NILWV_E_NOT_READY);
    const auto initial = navigate("/start");
    command(NILWV_BROWSER_ENABLE, NILWV_E_BUSY);
    wait([&] { return completed == initial; }, "initial navigation");
    evaluate("document.getElementById('jump').click();");
    wait([&] { return requests == 1; }, "default policy refuses uninitiated link");
    check(!site.jumps, "default link not dispatched");

    check(command(NILWV_BROWSER_ENABLE) == 1, "enable");
    enabled = true;
    command(77, NILWV_E_ARGUMENT);
    check(command(NILWV_BROWSER_URI) == 0 && text(result) == base + "/start", "initial address");
    check(!command(NILWV_BROWSER_CAN_FORWARD), "no forward history");
    command(NILWV_BROWSER_FORWARD, NILWV_E_UNAVAILABLE);
    const auto redirect = navigate("/jump");
    command(NILWV_BROWSER_RELOAD, NILWV_E_BUSY);
    wait([&] { return completed == redirect && last_finished == base + "/landing"; }, "host redirect completion");
    check(site.jumps == 1 && site.frames == 1 && starts && redirects && commits, "engine redirect and child frame");
    evaluate("document.getElementById('popup').click(); document.getElementById('link').click();");
    wait([&] { return last_finished == base + "/article"; }, "ordinary link");
    check(!site.popups && site.articles && command(NILWV_BROWSER_CAN_BACK) == 1, "same-view history");
    check(command(NILWV_BROWSER_BACK) == 1, "go back");
    wait([&] { return last_finished == base + "/landing"; }, "back load");
    check(command(NILWV_BROWSER_CAN_FORWARD) == 1, "forward available");
    check(command(NILWV_BROWSER_FORWARD) == 1, "go forward");
    wait([&] { return last_finished == base + "/article"; }, "forward load");
    const auto previous = finishes;
    check(command(NILWV_BROWSER_RELOAD) == 1, "reload");
    wait([&] { return finishes > previous; }, "reload completion");
    evaluate("document.forms[0].submit();");
    wait([&] { return last_finished == base + "/submit"; }, "form submission");
    check(site.posts == 1 && !site.popups && requests == 1 && !failed, "no cancelled or replayed page actions");
    evaluate("history.pushState(null, '', '#result');");
    wait([&] { return changed == base + "/submit#result"; }, "same-document URI notification");
    check(command(NILWV_BROWSER_URI) == 0 && text(result) == changed, "current URI");
    const auto fragment = navigate("/submit#more");
    wait([&] { return completed == fragment && changed == base + "/submit#more"; }, "host fragment completion");
    check(site.posts == 1, "fragment retained the original document");

    const auto slow = navigate("/waiting");
    wait([&] { return site.slow != nullptr; }, "pending load");
    check(command(NILWV_BROWSER_STOP) == 1, "stop active load");
    wait([&] { return failed == slow && failures == 1; }, "one host failure and one browser failure");
#if SOUP_CHECK_VERSION(3, 2, 0)
    soup_server_message_unpause(site.slow);
#else
    soup_server_unpause_message(server, site.slow);
#endif
    g_object_unref(site.slow);

    // A stalled consumer must be told that the observation stream lost data.
    for (unsigned i = 0; i <= NILWV_MAX_EVENTS; ++i) g_object_notify(G_OBJECT(child), "uri");
    command(NILWV_BROWSER_POLL, NILWV_E_QUEUE_OVERFLOW);
    command(NILWV_BROWSER_ENABLE, NILWV_E_QUEUE_OVERFLOW);
    api->close(context, id, &result);
    check(!result.code && !gtk_widget_get_first_child(slot), "close releases child");
    command(NILWV_BROWSER_POLL, NILWV_E_HANDLE);

    api->window(context, {"ordinary", 8}, 320, 200, &result);
    id = result.number;
    enabled = false;
    check(!result.code && id > 0, "ordinary window");
    wait([&] { return ready == 2; }, "ordinary ready");
    command(NILWV_BROWSER_ENABLE, NILWV_E_UNAVAILABLE);
    api->context_destroy(context);
    gtk_window_destroy(host);
    soup_server_disconnect(server);
    g_object_unref(server);
    return EXIT_SUCCESS;
}
