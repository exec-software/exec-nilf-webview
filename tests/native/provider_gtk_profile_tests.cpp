// Copyright (C) 2026 Execute Software. SPDX-License-Identifier: MIT
#include "nilwebview/provider_v1.h"
#include "nilwebview/gtk4_v1.h"
#include <dlfcn.h>
#include <fcntl.h>
#include <gtk/gtk.h>
#include <webkit/webkit.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {
void check(bool ok, const char *step) {
    if (ok) return;
    std::fprintf(stderr, "GTK website profile failed at %s\n", step);
    std::exit(EXIT_FAILURE);
}
nilwv_text_v1 text(const std::string &s) { return {s.data(), s.size()}; }
} // namespace

int main(int argc, char **argv) {
    check(argc == 4, "expected disposable profile root, fixture origin and step");
    const std::string root = argv[1], origin = argv[2], step = argv[3];
    const auto profile = root + (step == "separate" ? "/other" : "/daily");
    const auto *api = nilwebview_provider_v1_get_api(NILWV_ABI_V1, sizeof(nilwv_api_v1));
    const auto mount = reinterpret_cast<nilwv_mount_profile_gtk4_v1_fn>(
        dlsym(RTLD_DEFAULT, NILWV_MOUNT_PROFILE_GTK4_V1_SYMBOL));
    check(api && api->size == sizeof(*api) && !api->capabilities && mount, "optional export and base ABI");
    nilwv_result_v1 result{sizeof(nilwv_result_v1), 0, 0, {}};
    nilwv_context_v1 *context = nullptr;
    api->context_create(&context, &result);
    check(!result.code && context, "context");
    auto *host = GTK_WINDOW(gtk_window_new());
    auto *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_window_set_child(host, box);
    auto *first = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    auto *second = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    auto *temporary = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    for (auto *slot : {first, second, temporary}) gtk_box_append(GTK_BOX(box), slot);
    gtk_window_present(host);

    const auto refuse = [&](const std::string &dir) {
        mount(context, first, text(dir), &result);
        check(result.code < 0 && !result.number && !gtk_widget_get_first_child(first), "invalid mount left slot free");
    };
    if (step == "initial") {
        refuse("");
        refuse("relative");
        refuse(profile + "/.");
        refuse(profile + "/../daily");
        refuse(profile + std::string(1, '\0'));
        refuse(profile + std::string(1, static_cast<char>(0xff)));
        for (const auto *bad : {"missing", "public", "link", "bad-data", "bad-cache", "bad-db", "alias-db"})
            refuse(root + "/" + bad);
        mount(context, host, text(profile), &result);
        check(result.code == NILWV_E_ARGUMENT, "wrong widget type");
    }

    const auto expect = [&](int64_t id, int64_t kind) {
        const auto deadline = g_get_monotonic_time() + 12 * G_TIME_SPAN_SECOND;
        do {
            api->poll(context, id, &result);
            check(!result.code, "poll");
            if (const auto event = result.number) {
                api->event_number(context, event, {"kind", 4}, &result);
                check(!result.code && result.number == kind, "unexpected event kind");
                api->event_text(context, event, {"payload_json", 12}, &result);
                check(!result.code, "event contents");
                std::string payload(result.text.data ? result.text.data : "", result.text.size);
                api->release_event(context, event, &result);
                check(!result.code, "release event");
                return payload;
            }
            g_usleep(1000);
        } while (g_get_monotonic_time() < deadline);
        check(false, "event timed out");
        return std::string{};
    };
    const auto attach = [&](GtkWidget *slot) {
        if (slot == temporary) nilwebview_provider_v1_mount_gtk4(context, slot, &result);
        else mount(context, slot, text(profile), &result);
        const auto id = result.number;
        check(!result.code && id > 0, "mount");
        expect(id, NILWV_EVENT_READY);
        api->show(context, id, &result);
        check(!result.code, "show");
        return id;
    };
    const auto session = [](GtkWidget *slot) {
        return webkit_web_view_get_network_session(WEBKIT_WEB_VIEW(gtk_widget_get_first_child(slot)));
    };
    const auto visit = [&](int64_t id, const char *page, bool stored) {
        api->navigate(context, id, text(origin + "/" + page), &result);
        check(!result.code && result.number, "start navigation");
        expect(id, NILWV_EVENT_NAVIGATION_COMPLETED);
        api->evaluate_function(context, id, text("return localStorage.getItem('palette');"), &result);
        check(!result.code && result.number, "query local storage");
        check(expect(id, NILWV_EVENT_SCRIPT_COMPLETED) == (stored ? "\"blue\"" : "null"), "site storage");
    };
    const auto a = attach(first);
    auto *network = session(first);
    check(!webkit_network_session_is_ephemeral(network) &&
          !webkit_network_session_get_persistent_credential_storage_enabled(network) &&
          webkit_network_session_get_tls_errors_policy(network) == WEBKIT_TLS_ERRORS_POLICY_FAIL, "session policy");
    auto *manager = webkit_network_session_get_website_data_manager(network);
    check(profile + "/data" == webkit_website_data_manager_get_base_data_directory(manager) &&
          profile + "/cache" == webkit_website_data_manager_get_base_cache_directory(manager), "private paths");
    mount(context, first, text(profile), &result);
    check(result.code == NILWV_E_BUSY && session(first) == network, "occupied slot");
    visit(a, step.c_str(), step != "separate");
    const auto b = attach(second);
    check(session(second) == network, "one profile for both mounts");
    visit(b, "shared", step != "separate");
    const auto c = attach(temporary);
    check(webkit_network_session_is_ephemeral(session(temporary)), "ordinary mount stays temporary");
    visit(c, "temporary", false);
    for (const auto id : {a, b, c}) {
        api->close(context, id, &result);
        check(!result.code, "close");
    }
    if (step == "initial") {
        refuse(root + "/other");
        nilwv_context_v1 *other = nullptr;
        api->context_create(&other, &result);
        check(!result.code && other, "competing context");
        mount(other, first, text(profile), &result);
        check(result.code == NILWV_E_BUSY && !gtk_widget_get_first_child(first), "profile stays locked");
        api->context_destroy(other);
        // Replace the leaf atomically with a different private directory.
        // A matching path alone must never reactivate the previous session.
        const auto spare = root + "/spare";
        const auto swap = [&] {
            check(!renameat2(AT_FDCWD, profile.c_str(), AT_FDCWD, spare.c_str(), RENAME_EXCHANGE),
                  "exchange temporary roots");
        };
        swap();
        refuse(profile);
        swap();
        const auto again = attach(first);
        check(session(first) == network, "retain profile after closing every view");
        visit(again, "reused", true);
    }
    api->context_destroy(context);
    check(!gtk_widget_get_first_child(first), "release slot on destroy");
    if (step == "initial") {
        context = nullptr;
        api->context_create(&context, &result);
        check(!result.code && context, "new context in the same process");
        // No process exit to conceal a leaked profile descriptor.
        const auto reopened = attach(first);
        visit(reopened, "reopened", true);
        api->context_destroy(context);
        check(!gtk_widget_get_first_child(first), "release remounted child");
    }
    gtk_window_destroy(host);
    return EXIT_SUCCESS;
}
