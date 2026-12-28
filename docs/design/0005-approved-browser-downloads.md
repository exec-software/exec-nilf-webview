# 0005. Approve destinations for browser downloads

## Context

An embedded view must never let WebKit choose a file in the personal
Downloads directory. A mounted browser needs to handle site transfers
without copying cookies or reissuing navigation and form submissions.

## Decision

Add a separate Matrix module and optional Linux symbol for enabling
downloads, polling one transfer update, accepting an exact destination
and cancelling. The v1 provider table and other views keep their existing
behavior. Require explicit opt-in on an engine-managed browser child.
Resolve the originating WebView even when several children share one
network session. Unowned or unapproved transfers have no default path.

Keep destination selection asynchronous. Validate the host's decision
against the live view and transfer. Use the original WebKitDownload.
Publish only at a new user-selected path after successful completion.
Keep page messages and file decisions separate. Cancel on close.

## Tradeoffs

An active transfer retains its originating panel. Host code must pump
events and provide a trusted approval surface. The provider cannot
decide which user directories the host may write. Staging on the
destination filesystem enables atomic publication, with the possibility
of staging files remaining after an abnormal process exit.

## Verification

Exercise a local HTTP server and disposable destinations on a private
display under the ordinary WebKit sandbox. Check the default denial,
opt-in, redirect and POST preservation, no writes before a decision,
no overwrite, progress, cancellation and cleanup at close. Run the
paired NIL consumer in the VM and native Linux. Check ordinary browser
navigation and persistent profile mounts with the new provider.
