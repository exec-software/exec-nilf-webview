#!/usr/bin/env python3
# Copyright (C) 2026 Execute Software. SPDX-License-Identifier: MIT
"""Check mounted link decisions with real WebKit pointer input on private X11."""

import argparse
from contextlib import contextmanager
import ctypes as c
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import time

from native.clipboard_contract import Context, Out, Provider, out, text, Text, until
from test_mounted_browser import run_isolated
from test_provider_downloads import bind


MARKER = "webview-gtk-links-ok"
ENABLE, RELOAD, POLL, URI, ENABLE_LINKS, POLL_LINK = 1, 4, 8, 9, 10, 11
PAGE = b"""<!doctype html><link rel="icon" href="data:,">
<style>body{margin:0} a,button{display:block;width:100%;height:50px}</style>
<a href="/new?q=1#spot" target="_blank">new</a>
<a href="/same">same</a>
<a href="/other" target="other">other</a>
<button onclick="window.open('/popup')">popup</button>
<form action="/submit" target="_blank" method="post"><button>send</button></form>
<a href="data:text/plain,test" target="_blank">unsupported</a>
<script>
window.hits = 0;
window.pointerReady = false;
addEventListener('mousemove', () => pointerReady = true);
addEventListener('mousedown', () => ++hits);
</script>"""


@contextmanager
def fixture():
    requests = []

    class Handler(BaseHTTPRequestHandler):
        def log_message(self, *_):
            pass

        def do_GET(self):
            requests.append((self.command, self.path))
            body = PAGE
            if self.path == "/timer":
                body += b"""<script>
                    setTimeout(() => {
                        document.links[0].click();
                        fetch('/timer-fired');
                    }, 150);
                </script>"""
            self.send_response(200)
            self.send_header("Content-Type", "text/html")
            self.send_header("Cache-Control", "no-store")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        do_POST = do_GET

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            yield f"http://127.0.0.1:{server.server_port}", requests
        finally:
            server.shutdown()
            thread.join(timeout=3)


def exercise(filename):
    library = c.CDLL(filename)
    gtk = c.CDLL("libgtk-4.so.1")
    ptr, integer = c.c_void_p, c.c_int64
    api = bind(library, "nilwebview_provider_v1_get_api", c.POINTER(Provider),
               c.c_uint32, c.c_uint32)(1, c.sizeof(Provider)).contents
    assert api.size == c.sizeof(Provider)
    string_op = c.CFUNCTYPE(None, Context, integer, Text, Out)
    navigate, evaluate, event_text = map(string_op, (api.navigate, api.evaluate, api.event_text))
    mount = bind(library, "nilwebview_provider_v1_mount_gtk4", None, Context, ptr, Out)
    browser = bind(library, "nilwebview_provider_v1_browser", None, Context, integer, integer, Out)
    context = Context()
    result = out()
    api.create(c.byref(context), c.byref(result))
    assert result.code == 0 and context
    host = bind(gtk, "gtk_window_new", ptr)()
    slot = bind(gtk, "gtk_box_new", ptr, c.c_int, c.c_int)(1, 0)
    bind(gtk, "gtk_window_set_default_size", None, ptr, c.c_int, c.c_int)(host, 580, 460)
    bind(gtk, "gtk_window_set_decorated", None, ptr, c.c_int)(host, 0)
    bind(gtk, "gtk_window_set_title", None, ptr, c.c_char_p)(host, b"Link fixture")
    bind(gtk, "gtk_window_set_child", None, ptr, ptr)(host, slot)
    bind(gtk, "gtk_window_present", None, ptr)(host)

    def call(fn, *args, reject=False):
        result = out()
        fn(context, *args, c.byref(result))
        assert (result.code < 0 if reject else result.code == 0), (fn, result.code, result.text.data)
        return result

    def pump():
        event = call(api.poll, view).number
        if event:
            kind = call(api.event_number, event, text(b"kind")).number
            payload = call(event_text, event, text(b"payload_json")).text.data
            call(api.release_event, event)
            assert kind in (1, 3, 5), (kind, payload)
            return kind, payload
        return 0, None

    def wait(kind):
        def probe():
            actual, payload = pump()
            if actual:
                assert actual == kind, (actual, payload)
                return actual, payload
        return until(probe, f"event {kind}")[1]

    def script(code):
        call(evaluate, view, text(code))
        return wait(5)

    def settle():
        deadline = time.monotonic() + 0.25
        while time.monotonic() < deadline:
            assert not pump()[0]
            time.sleep(0.005)

    def poll():
        result = call(browser, view, POLL_LINK)
        assert result.number == 0
        return (result.text.data or b"").decode()

    def click(index, button="1", ctrl=False, *, navigates=False):
        hits = int(script(b"return hits;"))
        command = ["xdotool", "mousemove", "--window", window, "100", str(25 + 50 * index)]
        if ctrl:
            command += ["keydown", "Control_L"]
        command += ["click", button]
        if ctrl:
            command += ["keyup", "Control_L"]
        subprocess.run(command, check=True, timeout=3)
        if not navigates:
            until(lambda: int(script(b"return hits;")) == hits + 1, f"pointer event {index}")
        settle()

    def start():
        wait(1)
        call(api.show, view)
        call(browser, view, ENABLE_LINKS, reject=True)
        assert call(browser, view, ENABLE).number == 1
        call(browser, view, POLL_LINK, reject=True)
        call(navigate, view, text((origin + "/start").encode()))
        wait(3)
        settle()
        while call(browser, view, POLL).number:
            pass

    try:
        with fixture() as (origin, requests):
            view = call(mount, slot).number
            start()
            window = subprocess.check_output(["xdotool", "search", "--onlyvisible", "--name", "^Link fixture$"],
                                             text=True, timeout=3).strip()
            subprocess.run(["xdotool", "windowfocus", window], check=True, timeout=3)
            def interactive():
                subprocess.run(["xdotool", "mousemove", "--window", window, "90", "25",
                                "mousemove", "--window", window, "100", "25"], check=True, timeout=3)
                return script(b"return pointerReady;") == b"true"

            until(interactive, "WebKit pointer input")
            click(0)
            assert script(b"return hits;") == b"1"
            assert call(browser, view, ENABLE_LINKS).number == 1
            assert not poll()
            script(b"document.links[0].click(); return true;")
            settle()
            assert not (link := poll()), ("synthetic", link)
            click(0)
            click(2)
            assert call(browser, view, ENABLE_LINKS).number == 1
            assert (link := poll()) == origin + "/new?q=1#spot", (link, requests)
            assert not poll()
            click(2)
            assert poll() == origin + "/other"
            click(1, ctrl=True)
            assert (link := poll()) == origin + "/same", ("Ctrl", link, requests)
            click(1, button="2")
            assert (link := poll()) == origin + "/same", ("middle", link, requests)
            for i in (3, 4, 5):
                click(i)
                assert not poll(), i
            assert script(b"return hits;") == b"9"
            assert requests == [("GET", "/start")], requests
            assert call(browser, view, URI).text.data == (origin + "/start").encode()
            assert call(browser, view, POLL).number == 0
            click(0)
            script(b"history.pushState({}, '', '#changed'); return true;")
            settle()
            assert not poll()
            click(2)
            click(1, navigates=True)
            until(lambda: (pump(), call(browser, view, URI).text.data == (origin + "/same").encode())[1], "same tab")
            assert not poll()
            assert requests == [("GET", "/start"), ("GET", "/same")], requests
            call(navigate, view, text((origin + "/timer").encode()))
            wait(3)
            until(lambda: (pump(), ("GET", "/timer-fired") in requests)[1], "document timer")
            settle()
            assert not (link := poll()), ("timer", link)
            # Set DOM focus only. A real hardware-style key event must
            # activate the anchor to obtain a destination.
            assert script(b"document.links[0].focus(); return document.activeElement === document.links[0];") == b"true"
            subprocess.run(["xdotool", "key", "Return"], check=True, timeout=3)
            settle()
            assert (link := poll()) == origin + "/new?q=1#spot", ("Enter", link)
            assert requests[-2:] == [("GET", "/timer"), ("GET", "/timer-fired")], requests
            click(0)
            call(browser, view, RELOAD)
            # Poll before the next event pump. The host has already
            # requested a replacement document at the same URI.
            assert not (link := poll()), ("reload", link)
            until(lambda: (pump(), requests.count(("GET", "/timer-fired")) == 2)[1], "reload")
            settle()
            click(0)
            call(api.close, view)
            call(browser, view, POLL_LINK, reject=True)
            view = call(mount, slot).number
            start()
            call(browser, view, ENABLE_LINKS)
            assert not poll()
            call(api.close, view)
    finally:
        api.destroy(context)
        bind(gtk, "gtk_window_destroy", None, ptr)(host)
    print(MARKER)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--provider", required=True, type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="webview-links-", dir="/tmp") as work:
        child = ("import sys; sys.path.insert(0, sys.argv[1]); "
                 "from test_provider_links import exercise; exercise(sys.argv[2])")
        run_isolated("gtk-links", [sys.executable, "-B", "-c", child, Path(__file__).resolve().parent,
                                   args.provider.resolve(strict=True)], Path(work), MARKER)
    print(MARKER)
