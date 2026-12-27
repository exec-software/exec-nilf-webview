# The upper WebView is trusted address UI. The lower view is browser content.
module tests.mounted_focus
import nil.std.core.option
import nil.std.core.result
import nil.std.system.std_sys
import nil.std.threading
import nil.std.ui
import nilwebview
import nilwebview.mount
import nilwebview.browser

fn completion(view: nilwebview::Window, operation: i64) -> text
    let mut tick: i32 = 0
    while tick < 1600
        let answer = nilwebview::poll_event(view)
        if answer.is_error() then return "" end if
        let pending = answer.unwrap()
        if pending.is_some() then
            let event = pending.unwrap()
            if operation != 0 then
                if event.operation.is_none() or event.operation.unwrap().id != operation then return "" end if
            end if
            match event.kind
                nilwebview::EventKind.Ready -> return "ready"
                nilwebview::EventKind.NavigationCompleted -> return "loaded"
                nilwebview::EventKind.ScriptCompleted -> return event.payload_json
                _ -> return ""
            end match
        end if
        nil::std::threading::sleep_ms(5)
        tick = tick + 1
    end while
    return ""
end fn

fn prepare(view: nilwebview::Window, browser: bool, initial: text) -> bool
    if completion(view, 0) != "ready" then return false end if
    if nilwebview::show_window(view).is_error() then return false end if
    if browser and not enable_browser(view).unwrap_or(false) then return false end if
    let html = "<!doctype html><input style='position:fixed;inset:0;width:100%;height:100%' value='" + initial + "'>"
    let load = load_html(view, html)
    if load.is_error() then return false end if
    return completion(view, load.unwrap().id) == "loaded"
end fn

fn script(view: nilwebview::Window, body: text) -> text
    let call = evaluate_function(view, body)
    if call.is_error() then return "" end if
    return completion(view, call.unwrap().id)
end fn

fn wait_for(view: nilwebview::Window, condition: text) -> bool
    let mut tick: i32 = 0
    while tick < 300
        let seen = script(view, condition)
        if seen != "false" then return seen == "true" end if
        nil::std::threading::sleep_ms(10)
        tick = tick + 1
    end while
    return false
end fn

fn exercise(root: nil::std::ui::Widget, slot: nil::std::ui::Widget, address: nilwebview::Window, page: nilwebview::Window) -> i32
    if not prepare(address, false, "old") then return 20 end if
    if not prepare(page, true, "") then return 21 end if
    if nil::std::ui::set_widget_text(root, "NIL focus page").is_error() then return 22 end if
    if not wait_for(page, "return document.hasFocus() && document.activeElement === document.querySelector('input')") then return 30 end if
    if nil::std::ui::set_widget_text(root, "NIL page key").is_error() then return 31 end if
    if not wait_for(page, "return document.querySelector('input').value === 'p'") then return 23 end if
    if nil::std::ui::focus_widget(slot).is_error() then return 24 end if
    if not nil::std::ui::widget_focused(slot).unwrap_or(false) then return 25 end if
    let select = "const input=document.querySelector('input'); input.focus(); input.select(); return input.selectionEnd===3"
    if script(address, select) != "true" then return 26 end if
    if nil::std::ui::set_widget_text(root, "NIL focus address").is_error() then return 27 end if
    if not wait_for(address, "return document.querySelector('input').value === 'a'") then return 28 end if
    if script(page, "return document.querySelector('input').value === 'p'") != "true" then return 29 end if
    return 0
end fn

fn mount_and_run(host: nil::std::ui::Window) -> i32
    let root = nil::std::ui::window_root(host)
    let address_slot = nil::std::ui::create_column(root).unwrap()
    let page_slot = nil::std::ui::create_row(root).unwrap()
    if nil::std::ui::set_expansion(address_slot, true, true).is_error() then return 10 end if
    if nil::std::ui::set_expansion(page_slot, true, true).is_error() then return 11 end if
    if nil::std::ui::show_window(host).is_error() then return 12 end if
    let address = mount_view(address_slot).unwrap()
    let page = mount_view(page_slot).unwrap()
    let status = exercise(root, address_slot, address, page)
    if nilwebview::close_window(page).is_error() then return 13 end if
    if nilwebview::close_window(address).is_error() then return 14 end if
    return status
end fn

fn main() -> i32
    if nil::std::system::arg_count() != 1 then return 1 end if
    if nilwebview::configure(nil::std::system::arg(0)).is_error() then return 2 end if
    let host = nil::std::ui::create_window("NIL focus loading", 720, 480).unwrap()
    let status = mount_and_run(host)
    if nil::std::ui::close_window(host).is_error() then return 3 end if
    if status != 0 then return status end if
    println("webview-mounted-focus-ok")
    return 0
end fn
