# Ny consumes the same Matrix records and choices as a Matrix application.
# Run with the synthetic NIL browser fixture, or with its legacy peer and "legacy".
module nilwebview.tests.ny_browser_navigation
import nil.std.core.option
import nil.std.core.result
import nil.std.system.std_sys
import nilwebview
import nilwebview.browser

fn base_event(surface: Window, identity: i64) -> bool
    let answer = poll_event(surface)
    if answer.is_error() then return false end if
    let pending = answer.unwrap()
    if pending.is_none() then return false end if
    let event = pending.unwrap()
    match event.kind
        EventKind.Ready -> return identity == 0
        EventKind.NavigationCompleted -> {
            if event.operation.is_none() then return false end if
            return event.operation.unwrap().id == identity
        }
        _ -> return false
    end match
end fn

fn exercise(surface: Window, legacy: bool) -> i32
    if not base_event(surface, 0) then return 10 end if
    let enabled = enable_browser(surface)
    if legacy then
        if enabled.is_ok() then return 11 end if
        if browser_uri(surface).is_ok() then return 12 end if
        if show_window(surface).is_error() then return 13 end if
        return 0
    end if
    if not enabled.unwrap_or(false) then return 14 end if
    if browser_can_back(surface).unwrap_or(true) then return 15 end if
    if browser_can_forward(surface).unwrap_or(true) then return 16 end if
    let address = "https://example.invalid/one?message=π#2"
    let operation = navigate(surface, address)
    if operation.is_error() then return 17 end if
    if not base_event(surface, operation.unwrap().id) then return 18 end if
    if browser_uri(surface).unwrap_or("") != address then return 19 end if

    # The synthetic provider queues three notices and then becomes idle.
    let mut step: i32 = 0
    while step < 3
        let response = poll_browser_event(surface)
        if response.is_error() then return 20 end if
        let pending: PendingBrowserEvent = response.unwrap()
        if pending.is_none() then return 21 end if
        let event: BrowserEvent = pending.unwrap()
        if event.uri != address then return 22 end if
        match event.kind
            BrowserEventKind.Started -> if step != 0 then return 23 end if
            BrowserEventKind.Committed -> if step != 1 then return 24 end if
            BrowserEventKind.Finished -> if step != 2 then return 25 end if
            _ -> return 26
        end match
        step = step + 1
    end while
    let drained = poll_browser_event(surface)
    if drained.is_error() then return 27 end if
    if not drained.unwrap().is_none() then return 28 end if
    if browser_back(surface).is_ok() then return 29 end if
    if browser_forward(surface).is_ok() then return 30 end if
    if not browser_reload(surface).unwrap_or(false) then return 31 end if
    if not browser_stop(surface).unwrap_or(false) then return 32 end if
    return 0
end fn

fn main() -> i32
    let count = nil::std::system::arg_count()
    if count < 1 or count > 2 then return 1 end if
    let legacy = count == 2
    if legacy and nil::std::system::arg(1) != "legacy" then return 2 end if
    if configure(nil::std::system::arg(0)).is_error() then return 3 end if
    let created = create_window("Synthetic browser", 640, 480)
    if created.is_error() then return 4 end if
    let surface = created.unwrap()
    let status = exercise(surface, legacy)
    if close_window(surface).is_error() then return 5 end if
    if status != 0 then return status end if
    if enable_browser(surface).is_ok() then return 6 end if
    if poll_browser_event(surface).is_ok() then return 7 end if
    println("webview-browser-ny-ok")
    return 0
end fn
