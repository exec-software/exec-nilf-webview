# Real GTK host with an engine-managed mounted WebView, driven by the local fixture.
module tests.mounted_browser
import nil.std.core.option
import nil.std.core.result
import nil.std.system.std_sys
import nil.std.threading
import nil.std.ui
import nilwebview
import nilwebview.mount
import nilwebview.browser

fn wait_ready(view: nilwebview::Window) -> bool
    let mut tick: i32 = 0
    while tick < 1600
        let answer = nilwebview::poll_event(view)
        if answer.is_error() then return false end if
        let pending = answer.unwrap()
        if pending.is_some() then
            let event = pending.unwrap()
            match event.kind
                nilwebview::EventKind.Ready -> return true
                _ -> return false
            end match
        end if
        nil::std::threading::sleep_ms(5)
        tick = tick + 1
    end while
    return false
end fn

# The ordinary queue pumps GTK and acknowledges host operations. Page actions
# and history traverse the separate browser queue without another host request.
fn wait_page(view: nilwebview::Window, address: text, operation: i64, redirect: bool, script: bool) -> bool
    let mut done = operation == 0
    let mut started = false
    let mut redirected = false
    let mut committed = false
    let mut finished = false
    let mut tick: i32 = 0
    while tick < 1600
        let answer = nilwebview::poll_event(view)
        if answer.is_error() then return false end if
        let pending = answer.unwrap()
        if pending.is_some() then
            let event = pending.unwrap()
            if done or event.operation.is_none() then return false end if
            if event.operation.unwrap().id != operation then return false end if
            match event.kind
                nilwebview::EventKind.NavigationCompleted -> done = not script
                nilwebview::EventKind.ScriptCompleted -> done = script
                _ -> return false
            end match
            if not done then return false end if
        end if

        let response = poll_browser_event(view)
        if response.is_error() then return false end if
        let change = response.unwrap()
        if change.is_some() then
            let notice = change.unwrap()
            match notice.kind
                BrowserEventKind.Started -> started = true
                BrowserEventKind.Redirected -> redirected = notice.uri == address
                BrowserEventKind.Committed -> committed = notice.uri == address
                BrowserEventKind.Finished -> finished = notice.uri == address
                BrowserEventKind.Failed -> return false
                BrowserEventKind.URIChanged -> if notice.uri == "" then return false end if
            end match
        end if
        if done and finished then
            return started and committed and (not redirect or redirected) and browser_uri(view).unwrap_or("") == address
        end if
        nil::std::threading::sleep_ms(5)
        tick = tick + 1
    end while
    return false
end fn

fn exercise(view: nilwebview::Window, origin: text) -> i32
    if not wait_ready(view) then return 20 end if
    if nilwebview::show_window(view).is_error() then return 21 end if
    if poll_browser_event(view).is_ok() then return 22 end if
    if not enable_browser(view).unwrap_or(false) then return 23 end if
    let landing = origin + "/landing"
    let article = origin + "/article"
    let visit = navigate(view, origin + "/jump")
    if visit.is_error() then return 24 end if
    if not wait_page(view, landing, visit.unwrap().id, true, false) then return 25 end if
    let follow = evaluate_function(view, "document.getElementById('next').click();")
    if follow.is_error() then return 26 end if
    if not wait_page(view, article, follow.unwrap().id, false, true) then return 27 end if
    if not browser_can_back(view).unwrap_or(false) then return 28 end if
    if not browser_back(view).unwrap_or(false) then return 29 end if
    if not wait_page(view, landing, 0, false, false) then return 30 end if
    if not browser_can_forward(view).unwrap_or(false) then return 31 end if
    if not browser_forward(view).unwrap_or(false) then return 32 end if
    if not wait_page(view, article, 0, false, false) then return 33 end if
    if not browser_reload(view).unwrap_or(false) then return 34 end if
    if not wait_page(view, article, 0, false, false) then return 35 end if
    return 0
end fn

fn mount_and_run(host: nil::std::ui::Window, origin: text) -> i32
    let slot = nil::std::ui::create_column(nil::std::ui::window_root(host))
    if slot.is_error() then return 10 end if
    if nil::std::ui::set_expansion(slot.unwrap(), true, true).is_error() then return 11 end if
    if nil::std::ui::show_window(host).is_error() then return 12 end if
    let mounted = mount_view(slot.unwrap())
    if mounted.is_error() then return 13 end if
    let view = mounted.unwrap()
    let status = exercise(view, origin)
    if nilwebview::close_window(view).is_error() then return 14 end if
    if browser_uri(view).is_ok() then return 15 end if
    return status
end fn

fn main() -> i32
    if nil::std::system::arg_count() != 2 then return 1 end if
    if nilwebview::configure(nil::std::system::arg(0)).is_error() then return 2 end if
    let host = nil::std::ui::create_window("Ny mounted navigation", 720, 480)
    if host.is_error() then return 3 end if
    let status = mount_and_run(host.unwrap(), nil::std::system::arg(1))
    if nil::std::ui::close_window(host.unwrap()).is_error() then return 4 end if
    if status != 0 then return status end if
    println("webview-mounted-ny-ok")
    return 0
end fn
