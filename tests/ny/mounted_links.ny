# Copyright (C) 2026 Execute Software. SPDX-License-Identifier: MIT
module tests.mounted_links
import nil.std.core.option
import nil.std.core.result
import nil.std.system.std_sys
import nil.std.threading
import nil.std.ui
import nilwebview
import nilwebview.mount
import nilwebview.browser
import nilwebview.links

fn completed(view: nilwebview::Window, operation: i64) -> bool
    let mut tick: i32 = 0
    while tick < 1600
        let answer = nilwebview::poll_event(view)
        if answer.is_error() then return false end if
        let pending = answer.unwrap()
        if pending.is_some() then
            let event = pending.unwrap()
            match event.kind
                nilwebview::EventKind.Ready -> return operation == 0
                nilwebview::EventKind.NavigationCompleted -> return event.operation.is_some() and event.operation.unwrap().id == operation
                _ -> return false
            end match
        end if
        nil::std::threading::sleep_ms(5)
        tick = tick + 1
    end while
    return false
end fn

fn exercise(root: nil::std::ui::Widget, view: nilwebview::Window, destination: text) -> i32
    if not completed(view, 0) then return 10 end if
    if nilwebview::show_window(view).is_error() then return 11 end if
    if enable_links(view).is_ok() then return 12 end if
    if not enable_browser(view).unwrap_or(false) then return 13 end if
    if poll_link(view).is_ok() then return 14 end if
    let enabled = enable_links(view)
    if destination == "" then
        if enabled.is_ok() then return 15 end if
    else
        if not enabled.unwrap_or(false) then return 16 end if
        if poll_link(view).unwrap_or("error") != "" then return 17 end if
    end if
    let html = "<!doctype html><a style='position:fixed;inset:0' target='_blank' href='" + destination + "'>Article</a>"
    let load = load_html(view, html)
    if load.is_error() or not completed(view, load.unwrap().id) then return 18 end if
    # An older runtime or provider must still allow ordinary browsing.
    if destination == "" then return 0 end if
    if nil::std::ui::set_widget_text(root, "NIL panel link").is_error() then return 19 end if
    let mut tick: i32 = 0
    while tick < 1600
        let event = nilwebview::poll_event(view)
        if event.is_error() or event.unwrap().is_some() then return 20 end if
        if poll_browser_event(view).is_error() then return 21 end if
        let proposal = poll_link(view)
        if proposal.is_error() then return 22 end if
        if proposal.unwrap() != "" then
            if proposal.unwrap() != destination then return 23 end if
            if poll_link(view).unwrap_or("error") != "" then return 24 end if
            return 0
        end if
        nil::std::threading::sleep_ms(5)
        tick = tick + 1
    end while
    return 25
end fn

fn main() -> i32
    if nil::std::system::arg_count() != 2 then return 1 end if
    if nilwebview::configure(nil::std::system::arg(0)).is_error() then return 2 end if
    let host = nil::std::ui::create_window("NIL link loading", 720, 480).unwrap()
    let root = nil::std::ui::window_root(host)
    let slot = nil::std::ui::create_column(root).unwrap()
    if nil::std::ui::set_expansion(slot, true, true).is_error() then return 3 end if
    if nil::std::ui::show_window(host).is_error() then return 4 end if
    let view = mount_view(slot).unwrap()
    let status = exercise(root, view, nil::std::system::arg(1))
    if nilwebview::close_window(view).is_error() then return 5 end if
    if poll_link(view).is_ok() then return 6 end if
    if nil::std::ui::close_window(host).is_error() then return 7 end if
    if status != 0 then return status end if
    println("webview-mounted-links-ok")
    return 0
end fn
