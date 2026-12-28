# Copyright (C) 2026 Execute Software. SPDX-License-Identifier: MIT
# The caller supplies an isolated directory and disposable loopback site.
module tests.mounted_profile
import nil.std.core.option
import nil.std.core.result
import nil.std.system.std_sys
import nil.std.threading
import nil.std.ui
import nilwebview
import nilwebview.mount
import nilwebview.profile
import nilwebview.browser

fn expect(view: nilwebview::Window, ready: bool) -> bool
    let mut tick: i32 = 0
    while tick < 1600
        let answer = nilwebview::poll_event(view)
        if answer.is_error() then return false end if
        let pending = answer.unwrap()
        if pending.is_some() then
            match pending.unwrap().kind
                nilwebview::EventKind.Ready -> return ready
                nilwebview::EventKind.NavigationCompleted -> return not ready
                _ -> return false
            end match
        end if
        nil::std::threading::sleep_ms(5)
        tick = tick + 1
    end while
    return false
end fn

fn main() -> i32
    if nil::std::system::arg_count() != 3 then return 1 end if
    if nilwebview::configure(nil::std::system::arg(0)).is_error() then return 2 end if
    let host = nil::std::ui::create_window("Ny website profile", 720, 480)
    if host.is_error() then return 3 end if
    let slot = nil::std::ui::create_column(nil::std::ui::window_root(host.unwrap()))
    if slot.is_error() then return 4 end if
    if nil::std::ui::show_window(host.unwrap()).is_error() then return 5 end if
    let storage = nil::std::system::arg(2)
    if mount_profile_view(slot.unwrap(), "relative").is_ok() then return 6 end if
    if mount_profile_view(slot.unwrap(), storage + "/absent").is_ok() then return 7 end if
    let selected = mount_profile_view(slot.unwrap(), storage)
    if selected.is_error() then return 8 end if
    if mount_view(slot.unwrap()).is_ok() then return 9 end if
    let view = selected.unwrap()
    if not expect(view, true) then return 10 end if
    if nilwebview::show_window(view).is_error() then return 11 end if
    if browser_uri(view).is_ok() then return 12 end if
    if not enable_browser(view).unwrap_or(false) then return 13 end if
    if navigate(view, nil::std::system::arg(1) + "/jump").is_error() then return 14 end if
    if not expect(view, false) then return 15 end if
    if nilwebview::close_window(view).is_error() then return 16 end if
    let ordinary = mount_view(slot.unwrap())
    if ordinary.is_error() then return 17 end if
    if not expect(ordinary.unwrap(), true) then return 18 end if
    if nilwebview::close_window(ordinary.unwrap()).is_error() then return 19 end if
    if nil::std::ui::close_window(host.unwrap()).is_error() then return 20 end if
    println("webview-profile-ny-ok")
    return 0
end fn
