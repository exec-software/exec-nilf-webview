# 0003. Package NIL WebView sources with Djinn

## Context

Reviewers need a repeatable selection of the Matrix browser interface, native
provider sources and dependency notices. Copying an entire worktree can include
files that do not belong in a distributable archive.

## Decision

Use the Execute project driver and an explicit selection in
`djinn.nilf-webview.nildata`. Keep the existing project structure and native
tooling. Verify the external kit revision before invoking it.
Keep the [framework source pin](../../framework-revision.txt) and the
application's locked Matrix dependency independent of the Djinn kit.
Package the current browser, focus and capacity fixtures with the provider.
The Linux job verifies every archive member against the Git index and
checks for byte-identical archives on a second run.

## Tradeoffs

The kit can be shared across checkouts. Offline development requires a
preloaded copy. Adding a new source directory may require a manifest update.
A reproducible source archive alone gives no runtime compatibility guarantee.

## Verification

Follow the [Djinn guide](../djinn.md) in a fresh checkout. Run the package
command twice and compare the archive hashes. Check the member list and
confirm that changing a selected file without staging it fails packaging.

Run `python3 -B tests/test_djinn_package.py` after setup. For the
Git consumer, run `python3 -B tests/test_package.py --builder "$NIL_SDK/nilbuild"`.
The latter compiles both VM and native applications against the current
commit and verifies that the lock stays unchanged. Run the full desktop jobs
to qualify browser behavior.
