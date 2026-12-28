#!/usr/bin/env python3
# Copyright (C) 2026 Execute Software. SPDX-License-Identifier: MIT
"""Drive the Linux provider ABI directly with a private X11 display and HTTP site."""

import argparse
from contextlib import contextmanager
import ctypes as c
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import sys
import tempfile
import threading

from native.clipboard_contract import Context, Out, Provider, out, text, Text, until
from test_mounted_browser import run_isolated


ENABLE, POLL, ACCEPT, CANCEL = range(1, 5)
MARKER = "webview-gtk-downloads-ok"
PAGE = b"""<!doctype html><title>Download fixture</title>
<a id="link" href="/anchor" download="panel.txt">Download</a>
<form method="post" action="/submit"><input name="color" value="blue"></form>
<script>window.counter = 0</script>"""
BINARY = b"Photon\0\xff" * 16384
TAIL = b"last bytes"


@contextmanager
def fixture():
    requests = []
    gates = {path: threading.Event() for path in ("/cancel", "/race", "/interrupted", "/close")}

    class Handler(BaseHTTPRequestHandler):
        def log_message(self, *_):
            pass

        def do_GET(self):
            size = int(self.headers.get("Content-Length", 0))
            requests.append((self.command, self.path, self.rfile.read(size)))
            if self.path == "/jump":
                self.send_response(302)
                self.send_header("Location", "/file")
                self.end_headers()
                return
            self.send_response(200)
            self.send_header("Cache-Control", "no-store")
            if self.path == "/start":
                mime, data = "text/html", PAGE
            elif self.path == "/anchor":
                mime, data = "text/plain", b"anchor contents"
            else:
                # /fresh exercises an attachment even when the MIME type is renderable.
                mime = "text/plain" if self.path == "/fresh" else "application/octet-stream"
                data = b"" if self.path == "/empty" else BINARY
                self.send_header("Content-Disposition", 'attachment; filename="report.bin"')
            self.send_header("Content-Type", mime)
            if self.path != "/anchor":
                self.send_header("Content-Length", str(len(data) + (len(TAIL) if self.path in gates else 0)))
            self.end_headers()
            try:
                self.wfile.write(data)
                if self.path in gates and gates[self.path].wait(15) and self.path != "/interrupted":
                    self.wfile.write(TAIL)
            except (BrokenPipeError, ConnectionResetError):
                pass  # Expected on explicit refusal or cancellation.

        do_POST = do_GET

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        worker = threading.Thread(target=server.serve_forever, daemon=True)
        worker.start()
        try:
            yield f"http://127.0.0.1:{server.server_port}", requests, gates
        finally:
            for gate in gates.values():
                gate.set()
            server.shutdown()
            worker.join(timeout=3)


def bind(library, name, returns, *arguments):
    fn = getattr(library, name)
    fn.restype, fn.argtypes = returns, arguments
    return fn


def exercise(filename):
    home = Path.home()
    downloads, saved, profile = home / "Downloads", home / "approved", home / "profile"
    config = Path(os.environ["XDG_CONFIG_HOME"])
    for directory in (config, downloads, saved, profile):
        directory.mkdir(mode=0o700, exist_ok=True)
    (config / "user-dirs.dirs").write_text('XDG_DOWNLOAD_DIR="$HOME/Downloads"\n')
    library = c.CDLL(filename)
    gtk = c.CDLL("libgtk-4.so.1")
    ptr, integer = c.c_void_p, c.c_int64
    api = bind(library, "nilwebview_provider_v1_get_api", c.POINTER(Provider),
               c.c_uint32, c.c_uint32)(1, c.sizeof(Provider)).contents
    assert api.size == c.sizeof(Provider) and api.capabilities == 0
    string_op = c.CFUNCTYPE(None, Context, integer, Text, Out)
    navigate, evaluate, event_text = map(string_op, (api.navigate, api.evaluate, api.event_text))
    mount = bind(library, "nilwebview_provider_v1_mount_gtk4", None, Context, ptr, Out)
    persistent = bind(library, "nilwebview_provider_v1_mount_profile_gtk4", None, Context, ptr, Text, Out)
    browser = bind(library, "nilwebview_provider_v1_browser", None, Context, integer, integer, Out)
    download = bind(library, "nilwebview_provider_v1_download", None,
                    Context, integer, integer, integer, Text, Out)
    context = Context()
    result = out()
    api.create(c.byref(context), c.byref(result))
    assert result.code == 0 and context
    host = bind(gtk, "gtk_window_new", ptr)()
    box = bind(gtk, "gtk_box_new", ptr, c.c_int, c.c_int)
    root, slot, sibling = box(0, 0), box(1, 0), box(1, 0)
    append = bind(gtk, "gtk_box_append", None, ptr, ptr)
    append(root, slot)
    append(root, sibling)
    bind(gtk, "gtk_window_set_child", None, ptr, ptr)(host, root)
    bind(gtk, "gtk_window_present", None, ptr)(host)
    events, updates = [], []

    def call(fn, *args, reject=False):
        result = out()
        fn(context, *args, c.byref(result))
        assert (result.code < 0 if reject else result.code == 0), (fn, result.code, result.text.data)
        return result

    def command(action, transfer=0, target="", reject=False):
        result = call(download, view, action, transfer, text(os.fsencode(target)), reject=reject)
        if reject:
            return
        assert result.number == 0
        if not result.text.size:
            return
        assert action == POLL
        event = json.loads(result.text.data)
        assert set(event) == {"id", "state", "url", "name", "received", "total", "detail"}, event
        assert all(type(event[k]) is int for k in ("id", "received", "total")), event
        assert event["id"] > 0 and event["received"] >= 0 and event["total"] >= -1, event
        assert all(isinstance(event[k], str) for k in ("url", "name", "detail")), event
        assert bool(event["detail"]) == (event["state"] == "failed"), event
        return event

    def pump(enabled=True):
        snapshot = call(api.poll, view).number
        if snapshot:
            kind = call(api.event_number, snapshot, text(b"kind")).number
            operation = call(api.event_number, snapshot, text(b"operation")).number
            payload = call(event_text, snapshot, text(b"payload_json")).text.data
            failure = call(api.event_number, snapshot, text(b"failure_kind")).number
            call(api.release_event, snapshot)
            assert kind in (1, 3, 4, 5), (kind, operation, payload)
            events.append((kind, operation, payload, failure))
        if enabled:
            while (update := call(browser, view, 8)).number:
                updates.append((update.number, update.text.data))

    def wait_base(kinds, operation):
        def probe():
            pump(enabled=1 not in kinds)
            for i, (kind, op, _, _) in enumerate(events):
                if kind in kinds and op == operation:
                    return events.pop(i)
        return until(probe, f"base event {kinds} for operation {operation}")

    def load(path):
        updates.clear()
        return call(navigate, view, text((origin + path).encode())).number

    def script(source):
        operation = call(evaluate, view, text(source)).number
        return wait_base((5,), operation)[2]

    def wait_download(state, transfer=None):
        def probe():
            pump()
            event = command(POLL)
            if event is None:
                return
            assert transfer is None or event["id"] == transfer, event
            if event["state"] == "progress" and (state != "progress" or not event["received"]):
                assert state != "requested", event
                return
            assert event["state"] == state, event
            return event
        return until(probe, f"{state} for transfer {transfer}")

    def check_conversion(operation, original):
        # WebKit cancels the typed operation and leaves the previous document
        # loaded. The browser stream must not treat this as a page error.
        assert wait_base((3, 4), operation)[3] == 7  # NILWV_FAILURE_CANCELLED
        assert (4, original) in updates and all(kind != 5 for kind, _ in updates), updates
        assert call(browser, view, 9).text.data == original

    def request(path, address=None):
        original = call(browser, view, 9).text.data
        operation = load(path)
        event = wait_download("requested")
        check_conversion(operation, original)
        assert event["url"] == origin + (address or path), event
        assert event["name"] == "report.bin" and event["received"] == 0, event
        return event["id"]

    def check_ready():
        wait_base((1,), 0)
        call(api.show, view)
        command(ENABLE, reject=True)
        assert call(browser, view, 1).number == 1
        command(POLL, reject=True)

    try:
        with fixture() as (origin, requests, gates):
            view = call(mount, slot).number
            check_ready()
            wait_base((3,), load("/start"))
            wait_base((3, 4), load("/blocked"))
            command(POLL, reject=True)
            assert script(b"return ++window.counter;") == b"1"
            command(ENABLE)
            temporary = request("/temporary")
            command(CANCEL, temporary)
            wait_download("cancelled", temporary)
            call(api.close, view)
            assert not list(downloads.iterdir())

            view = call(persistent, slot, text(os.fsencode(profile))).number
            check_ready()
            command(ENABLE)
            command(POLL, 1, reject=True)
            command(CANCEL, 0, reject=True)
            assert command(POLL) is None
            assert call(browser, view, 9).text.data == b"about:blank"
            fresh = request("/fresh")
            command(CANCEL, fresh)
            wait_download("cancelled", fresh)
            wait_base((3,), load("/start"))
            transfer = request("/jump", "/file")

            # Two views share a WebKit network session, but not approval or IDs.
            primary = view
            view = call(persistent, sibling, text(os.fsencode(profile))).number
            check_ready()
            command(ENABLE)
            assert command(POLL) is None
            other = request("/other")
            assert other != transfer
            command(ACCEPT, transfer, saved / "wrong-view", reject=True)
            call(api.close, view)
            view = primary
            command(CANCEL, other, reject=True)
            command(CANCEL, fresh, reject=True)
            command(CANCEL, transfer, saved / "ignored", reject=True)
            existing, link = saved / "exists", saved / "symlink"
            existing.write_bytes(b"original")
            link.symlink_to(existing)
            external, ancestor = home / "external", saved / "ancestor"
            (external / "nested").mkdir(parents=True)
            ancestor.symlink_to(external, target_is_directory=True)
            for target in ("", "relative.bin", existing, link, ancestor / "nested" / "escape"):
                command(ACCEPT, transfer, target, reject=True)
            assert existing.read_bytes() == b"original" and link.is_symlink()
            assert not list((external / "nested").iterdir())
            existing.unlink()
            link.unlink()
            ancestor.unlink()
            assert not list(saved.iterdir()) and not list(downloads.iterdir())
            chosen = saved / "chosen name.bin"
            command(ACCEPT, transfer, chosen)
            event = wait_download("completed", transfer)
            assert event["received"] == event["total"] == len(BINARY), event
            assert chosen.read_bytes() == BINARY and chosen.stat().st_mode & 0o777 == 0o600
            command(CANCEL, transfer, reject=True)
            assert script(b"return ++window.counter;") == b"1"

            script(b"document.getElementById('link').click();")
            event = wait_download("requested")
            assert event["url"] == origin + "/anchor" and event["name"] == "panel.txt", event
            assert event["total"] == -1, event
            command(CANCEL, event["id"])
            wait_download("cancelled", event["id"])
            assert script(b"return ++window.counter;") == b"2"

            script(b"document.forms[0].submit();")
            event = wait_download("requested")
            assert event["url"] == origin + "/submit", event
            posted = saved / "posted"
            command(ACCEPT, event["id"], posted)
            wait_download("completed", event["id"])
            assert posted.read_bytes() == BINARY
            assert script(b"return ++window.counter;") == b"3"

            empty = saved / "empty"
            transfer = request("/empty")
            command(ACCEPT, transfer, empty)
            event = wait_download("completed", transfer)
            assert event["received"] == event["total"] == 0 and empty.read_bytes() == b""
            empty.unlink()

            for path, gate in gates.items():
                transfer = request(path)
                target = saved / path[1:]
                command(ACCEPT, transfer, target)
                wait_download("progress", transfer)
                assert not target.exists(), "partial files must stay private"
                if path == "/cancel":
                    # A second attachment cannot steal the current transfer or
                    # replace the page while the first response is streaming.
                    check_conversion(load("/busy"), (origin + "/start").encode())
                    assert script(b"return ++window.counter;") == b"4"
                    command(CANCEL, transfer)
                    wait_download("cancelled", transfer)
                elif path == "/race":
                    target.write_bytes(b"winner")
                    gate.set()
                    wait_download("failed", transfer)
                    assert target.read_bytes() == b"winner"
                    target.unlink()
                elif path == "/interrupted":
                    gate.set()  # End the response before the advertised Content-Length.
                    wait_download("failed", transfer)
                else:
                    call(api.close, view)
                    command(POLL, reject=True)
                gate.set()
                assert set(saved.iterdir()) == {chosen, posted}
            assert [r for r in requests if r[1] == "/submit"] == [("POST", "/submit", b"color=blue")], requests
            for path in ("/blocked", "/temporary", "/fresh", "/jump", "/file", "/other",
                         "/anchor", "/empty", "/busy", *gates):
                assert [r for r in requests if r[1] == path] == [("GET", path, b"")], requests
    finally:
        api.destroy(context)
        bind(gtk, "gtk_window_destroy", None, ptr)(host)
    assert not list(downloads.iterdir())
    assert not any((home / name).exists() for name in ("relative.bin", "panel.txt", "report.bin"))
    print(MARKER)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--provider", required=True, type=Path)
    args = parser.parse_args()
    # WebKit's AF_UNIX address must fit even under a long build-tree TMPDIR.
    with tempfile.TemporaryDirectory(prefix="webview-downloads-", dir="/tmp") as work:
        child = ("import sys; sys.path.insert(0, sys.argv[1]); "
                 "from test_provider_downloads import exercise; exercise(sys.argv[2])")
        run_isolated("gtk-downloads", [sys.executable, "-B", "-c", child, Path(__file__).resolve().parent,
                                      args.provider.resolve(strict=True)], Path(work), MARKER)
    print(MARKER)
