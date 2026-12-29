#!/usr/bin/env python3
# Copyright (C) 2026 Execute Software. SPDX-License-Identifier: MIT
"""Check one-shot link proposals in the mounted WebKit VM and native clients."""

from test_mounted_browser import fixture, run_consumer, run_isolated


DRIVER = r"""
(
    host=$(xdotool search --sync --onlyvisible --name '^NIL panel link$')
    xdotool windowfocus --sync "$host" mousemove --window "$host" 360 230 sleep 0.25 click 1
) &
driver=$!
trap 'kill "$driver" 2>/dev/null || true' EXIT
"$@"
wait "$driver"
trap - EXIT
"""


def check(route, command, provider, work):
    with fixture() as (origin, hits):
        run_isolated(route, ["sh", "-ec", DRIVER, "links-driver", *command, provider, origin + "/article"],
                     work, "webview-mounted-links-ok")
        if hits:
            raise AssertionError(f"{route} unexpected navigation: {hits}")
    print(f"{route} passed one-shot mounted link delivery without navigation")


def check_legacy(route, command, provider, work):
    run_isolated(route, [*command, provider, ""], work, "webview-mounted-links-ok")
    print(f"{route} refused unsupported link commands and retained ordinary browsing")


if __name__ == "__main__":
    run_consumer("mounted_links", check, __doc__, check_legacy=check_legacy)
