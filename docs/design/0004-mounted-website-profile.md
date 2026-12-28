# 0004. Select persistent website storage at mount time

## Context

A Linux browser needs to revisit a site with that site's own persistent
state. A workspace file is portable and can be shared. It cannot safely carry
cookies or website databases. A provider-wide change would give trusted
controls and embedded documents the browser's storage. WebKit fixes the
network session when it constructs a view.

## Decision

Expose a separate `nilwebview.profile` Matrix module and an optional
[provider symbol](../../native/include/nilwebview/profile_v1.h) for an explicit
profile mount. Keep the default GTK mount and standalone views ephemeral.
The Linux host selects an existing private profile directory and keeps
exclusive control of that tree. The provider locks the directory and uses one
persistent WebKit network session per context for that directory only.

Set private data and cache roots and configure WebKit's persistent cookie
store before the first profile view. WebKit decides which cookies persist.
Disable persistent HTTP credential storage. Keep the TLS, permission,
download and navigation policies of ordinary mounts. Enabling browser
navigation is a separate action on a ready view.

## Tradeoffs

The storage can include sensitive data and is not encrypted by this provider.
A private directory separates app profiles within one user's account. It
does not protect against other code running as the same user. The caller
must trust the parent tree, prevent concurrent edits and keep control until
the context closes. WebKit opens its own files by pathname. Its storage
operations are asynchronous and a mount cannot guarantee later disk writes.

Retaining a single profile bounds resources and preserves the same session
after closing and reopening a tab. Changing profile requires a new context.
Existing apps can continue to use the ordinary mount on an older SDK.

## Verification

Build the GTK tests with `NILWEBVIEW_TEST_GTK_MOUNT=ON`. Run
`webview.gtk-profile` on a private display with a disposable directory.
Verify profile sharing and restart, temporary view isolation, session-only
cookie expiry and refusal of malformed paths, changed directories and
competing contexts. Re-run the ordinary mount, browser and capacity tests.
