# Copyright (C) 2026 Execute Software. SPDX-License-Identifier: MIT
"""Run separate WebKit processes against a disposable loopback palette preference."""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import threading


class Site(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        if self.path not in ("/initial", "/restart", "/separate", "/shared", "/temporary", "/reused", "/reopened"):
            self.send_error(404)
            return
        self.server.observations.append((self.path, set(self.headers.get("Cookie", "").split("; ")) - {""}))
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.send_header("Cache-Control", "no-store")
        page = b"<!doctype html><title>Palette</title>"
        if self.path == "/initial":
            self.send_header("Set-Cookie", "palette=blue; Path=/; Max-Age=3600")
            self.send_header("Set-Cookie", "accent=green; Path=/")
            page += b"<script>localStorage.setItem('palette','blue')</script>"
        self.end_headers()
        self.wfile.write(page)


def exercise(root, server):
    env = dict(os.environ, HOME=str(root), XDG_DATA_HOME=str(root / "xdg-data"),
               XDG_CACHE_HOME=str(root / "xdg-cache"), XDG_CONFIG_HOME=str(root / "xdg-config"),
               XDG_STATE_HOME=str(root / "xdg-state"), XDG_RUNTIME_DIR=str(root / "runtime"))
    for name in ("daily", "other", "spare", "runtime", "bad-data", "bad-cache", "bad-db", "alias-db", "public"):
        (root / name).mkdir(mode=0o700)
    (root / "public").chmod(0o755)
    (root / "link").symlink_to(root / "daily")
    (root / "bad-data/data").symlink_to(root / "other")
    (root / "bad-cache/cache").symlink_to(root / "other")
    for name in ("bad-db", "alias-db"):
        (root / name / "data").mkdir(mode=0o700)
    untouched = root / "untouched"
    untouched.touch(mode=0o600)
    (root / "bad-db/data/cookies.sqlite").symlink_to(untouched)
    os.link(untouched, root / "alias-db/data/cookies.sqlite")
    both = {"palette=blue", "accent=green"}
    persistent = {"palette=blue"}
    for step, expected in (
        ("initial", [("/initial", set()), ("/shared", both), ("/temporary", set()), ("/reused", both),
                     ("/reopened", persistent)]),
        ("restart", [("/restart", persistent), ("/shared", persistent), ("/temporary", set())]),
        ("separate", [("/separate", set()), ("/shared", set()), ("/temporary", set())]),
    ):
        server.observations = []
        subprocess.run([sys.argv[1], root, f"http://127.0.0.1:{server.server_port}", step],
                       cwd=root, env=env, check=True, timeout=30)
        if server.observations != expected:
            raise AssertionError(f"Unexpected palette state at {step}: {server.observations}")
    if untouched.stat().st_size or (root / "missing").exists():
        raise AssertionError("A refused mount modified the target")
    for name, mode in (("data", 0o700), ("cache", 0o700), ("data/cookies.sqlite", 0o600)):
        if (root / "daily" / name).stat().st_mode & 0o777 != mode:
            raise AssertionError(f"Unexpected mode for {name}")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="webview-profile-") as directory:
        with ThreadingHTTPServer(("127.0.0.1", 0), Site) as fixture:
            worker = threading.Thread(target=fixture.serve_forever, daemon=True)
            worker.start()
            try:
                exercise(Path(directory), fixture)
            finally:
                fixture.shutdown()
                worker.join()
    print("GTK website profile isolation, restart, private storage and cleanup passed")
