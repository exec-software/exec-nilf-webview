#!/usr/bin/env python3
"""Exercise the paired SDK and WebKitGTK provider at their shared live-view limit."""

from test_mounted_browser import run_consumer, run_isolated


def check(route, command, provider, work):
    run_isolated(route, [*command, provider], work, "capacity-32-ok")
    print(f"{route} mounted 32 views, refused the 33rd and reused a released slot")


if __name__ == "__main__":
    run_consumer("mounted_capacity", check, __doc__)
