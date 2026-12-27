#!/usr/bin/env python3
"""Check keyboard routing between two mounted WebKit views on a private Xvfb."""

from test_mounted_browser import run_consumer, run_isolated


# The Ny host publishes each title only when the previous step has succeeded.
# Click the lower, page input once. Never click the address field or refocus
# the host after the request to transfer keyboard focus.
DRIVER = r"""
(
    host=$(xdotool search --sync --onlyvisible --name '^NIL focus page$')
    xdotool windowfocus --sync "$host" mousemove --window "$host" 360 375 click 1
    test "$host" = "$(xdotool search --sync --onlyvisible --name '^NIL page key$')"
    test "$host" = "$(xdotool getwindowfocus -f)"
    xdotool key p
    test "$host" = "$(xdotool search --sync --onlyvisible --name '^NIL focus address$')"
    test "$host" = "$(xdotool getwindowfocus -f)"
    xdotool key a
) &
driver=$!
trap 'kill "$driver" 2>/dev/null || true' EXIT
"$@"
wait "$driver"
trap - EXIT
"""


def check(route, command, provider, work):
    run_isolated(route, ["sh", "-ec", DRIVER, "focus-driver", *command, provider],
                 work, "webview-mounted-focus-ok")
    print(f"{route} passed mounted page to address keyboard focus and selection")


if __name__ == "__main__":
    run_consumer("mounted_focus", check, __doc__)
