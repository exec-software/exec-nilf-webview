module tests.mounted_capacity
import nil.std.core.option
import nil.std.core.result
import nil.std.system.std_sys
import nil.std.ui
import nilwebview
import nilwebview.mount

fn main() -> i32
    if nilwebview::configure(nil::std::system::arg(0)).is_error() then return 1 end if
    let host = nil::std::ui::create_window("NIL capacity", 720, 480).unwrap()
    let root = nil::std::ui::window_root(host)
    let slot = nil::std::ui::create_column(root).unwrap()
    let first = mount_view(slot).unwrap()
    let mut i: i32 = 1
    while i < 32
        let child = nil::std::ui::create_column(root).unwrap()
        if mount_view(child).is_error() then return 2 end if
        i = i + 1
    end while
    let extra = nil::std::ui::create_column(root).unwrap()
    if mount_view(extra).is_ok() then return 3 end if
    if nilwebview::close_window(first).is_error() then return 4 end if
    if mount_view(extra).is_error() then return 5 end if
    if nil::std::ui::close_window(host).is_error() then return 6 end if
    println("capacity-32-ok")
    return 0
end fn
