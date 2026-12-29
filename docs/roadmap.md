# NIL WebView package qualification

The first source candidate is `v1-rc.1`.

- Reproduce the [Djinn package](djinn.md) in two clean checkouts at the same revision and compare SHA-256 digests.
- Verify that the archive contains the Matrix browser interface, native provider sources and dependency notices.
- Configure CMake and install the provider dependencies for the target desktop before building.

The [Linux profile extension](design/0004-mounted-website-profile.md) adds
opt-in persistence for mounted websites. Qualify the matching framework
intrinsic and both language routes before updating the pinned SDK.
The ordinary mount remains available on the existing pin.

Advance the package version only after recording the results in the release review.

[New-panel link requests](design/0006-mounted-browser-links.md) need a
matching optional browser command pair. Check real WebKit gestures and
verify no visit occurs before the host's decision.
