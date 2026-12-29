#!/usr/bin/env python3
"""Run the Ny browser consumer against GTK/WebKit with a private loopback site."""

import argparse
from collections import Counter
from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import os
from pathlib import Path
import signal
import subprocess
import tempfile
import threading


ROOT = Path(__file__).resolve().parents[1]


@contextmanager
def fixture():
    hits = Counter()

    class Handler(BaseHTTPRequestHandler):
        def log_message(self, *_):
            pass

        def do_GET(self):
            hits[self.path] += 1
            if self.path == "/jump":
                self.send_response(302)
                self.send_header("Location", "/landing")
                body = b""
            elif self.path == "/landing":
                self.send_response(200)
                body = b'<!doctype html><title>Landing</title><a id="next" href="/article">Read</a>'
            elif self.path == "/article":
                self.send_response(200)
                body = b"<!doctype html><title>Article</title>History fixture"
            else:
                self.send_error(404)
                return
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(body)

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            yield f"http://127.0.0.1:{server.server_port}", hits
        finally:
            server.shutdown()
            thread.join(timeout=3)


def run_isolated(route, command, work, marker):
    """Start an authenticated Xvfb and private bus without inheriting desktop settings."""
    home = work / route
    home.mkdir(mode=0o700)
    env = {k: os.environ[k] for k in ("PATH", "LD_LIBRARY_PATH") if k in os.environ}
    env.update(HOME=str(home), TMPDIR=str(home), XDG_RUNTIME_DIR=str(home),
               XDG_CACHE_HOME=str(home / "cache"), XDG_CONFIG_HOME=str(home / "config"),
               XDG_DATA_HOME=str(home / "data"), GTK_A11Y="none", GIO_USE_VFS="local",
               GDK_BACKEND="x11", GSK_RENDERER="cairo", LIBGL_ALWAYS_SOFTWARE="1")
    with tempfile.TemporaryFile(dir=home) as log:
        process = subprocess.Popen(
            ["xvfb-run", "-a", "-s", "-screen 0 1024x768x24 -nolisten tcp",
             "dbus-run-session", "--", *command],
            cwd=home, env=env, stdin=subprocess.DEVNULL, stdout=log, stderr=log,
            start_new_session=True)
        try:
            process.wait(timeout=45)
        except BaseException:
            os.killpg(process.pid, signal.SIGKILL)
            process.wait()
            raise
        log.seek(0)
        output = log.read().decode(errors="replace")
        if process.returncode or marker not in output.splitlines():
            raise RuntimeError(f"{route} exited {process.returncode}\n{output[-3500:]}")


def check(route, command, provider, work):
    with fixture() as (origin, hits):
        run_isolated(route, [*command, provider, origin], work, "webview-mounted-ny-ok")
        if not hits["/jump"] or not hits["/landing"] or hits["/article"] < 2:
            raise AssertionError(f"{route} missing redirect, link or reload request: {hits}")
        print(f"{route} passed mounted redirect, link, history, reload and close ({dict(hits)})")


def run_consumer(name, check_route, description, *, check_legacy=None):
    parser = argparse.ArgumentParser(description=description)
    parser.add_argument("--sdk", required=True, type=Path, help="SDK root or matching CMake bin directory")
    parser.add_argument("--stdlib", type=Path, help="Alternate NIL standard-library search root")
    parser.add_argument("--provider", required=True, type=Path, help="Built WebKitGTK provider")
    if check_legacy:
        parser.add_argument("--legacy", action="store_true", help="Expect an older SDK or provider")
    args = parser.parse_args()
    if check_legacy and args.legacy:
        check_route = check_legacy
    sdk = args.sdk.resolve(strict=True)
    stdlib = (args.stdlib or sdk).resolve(strict=True)
    provider = args.provider.resolve(strict=True)
    with tempfile.TemporaryDirectory(prefix="mounted-ny-") as tmp:
        work = Path(tmp)
        for route, flag in (("vm", "--no-bundle"), ("native", "--native")):
            program = work / (name + ".nil" if route == "vm" else name)
            subprocess.run([sdk / "nilcompiler", "--quiet", flag, "--sdk-path", stdlib,
                            "-I", ROOT / "src", "-o", program, ROOT / "tests/ny" / (name + ".ny")],
                           cwd=work, check=True, timeout=90)
            command = ([sdk / "nilinterpreter", "--no-ai", "--strict-bounds", program, "--"]
                       if route == "vm" else [program])
            check_route(route, command, provider, work)


if __name__ == "__main__":
    run_consumer("mounted_browser", check, __doc__)
