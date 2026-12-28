# Copyright (C) 2026 Execute Software. SPDX-License-Identifier: MIT
"""Check a profile mount through the installed SDK with ordinary mounts alongside it."""
from test_mounted_browser import fixture, run_consumer, run_isolated


def check(route, command, provider, work):
    storage = work / (route + " private site")
    storage.mkdir(mode=0o700)
    with fixture() as (origin, hits):
        run_isolated(route, [*command, provider, origin, storage], work, "webview-profile-ny-ok")
        if hits["/jump"] != 1 or hits["/landing"] != 1:
            raise AssertionError(f"{route} expected one redirect: {hits}")
    if (storage / "absent").exists() or not (storage / "data/cookies.sqlite").is_file() or not (storage / "cache").is_dir():
        raise AssertionError(f"{route} unexpected storage layout")
    print(f"{route} passed profile refusal, redirect, close and ordinary slot reuse")


if __name__ == "__main__":
    run_consumer("mounted_profile", check, __doc__)
