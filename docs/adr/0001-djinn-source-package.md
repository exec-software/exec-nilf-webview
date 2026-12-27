# ADR 0001 — Package NIL WebView sources with Djinn

Status — Proposed

## Context

Reviewers need a repeatable selection of the Matrix browser interface, native
provider sources and dependency notices. Copying an entire worktree can include
files that do not belong in a distributable archive.

## Decision

Use the Execute project driver and an explicit selection in
`djinn.nilf-webview.nildata`. Keep the existing project structure and native
tooling. Verify the external kit revision before invoking it.
Use the shorter GitHub repository addresses for NIL. Retain the existing SDK
revisions and local checkout paths.

## Tradeoffs

The kit can be shared across checkouts. Offline development requires a
preloaded copy. Adding a new source directory may require a manifest update.
A reproducible source archive alone gives no runtime compatibility guarantee.

## Verification

Follow the [Djinn guide](../djinn.md) in a fresh checkout. Run the package
command twice and compare the archive hashes. Check the member list and
confirm that changing a selected file without staging it fails packaging.

Configure CMake and install the provider dependencies for the target desktop
before building.
