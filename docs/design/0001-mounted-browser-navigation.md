# 0001. Opt in to WebKit navigation per mounted view

## Context

Embedded applications need to decide whether to follow a destination.
The default provider cancels unsolicited document loads and reports a URL
in `NavigationRequested`. That URL cannot tell a browser host how to replay a
POST, preserve redirect semantics or distinguish a subframe from a top-level
link. Reissuing each URL as a host navigation can change both the request
and the document that receives it.

## Decision

Keep application approval as the default. A host can call `enable-browser`
on a ready, idle GTK4 child to let WebKit handle the original HTTP(S) actions
for that view until close. The engine keeps form bodies, frame targets and
session history. The provider still blocks new-window actions and admits no
additional schemes or permissions.

Expose an [optional symbol](../../native/include/nilwebview/browser_v1.h)
outside the v1 table. The framework resolves it through `webview.v1.browser`.
The [Matrix module](../../src/nilwebview/browser.matrix) supplies typed
operations and records for Matrix and Ny. A caller can query the current
address, check history, move back or forward, reload, stop or drain notices.
Existing applications and providers can continue to use the base table.

Use WebKit's main-view URI and load signals for display updates. Preserve
the normal `poll-event` pump and operation completions. A separate
`poll-browser-event` queue lets the host observe engine loads and
same-document URL changes without inventing operation IDs or interpreting
page messages. Never infer message provenance from the active document.

## Tradeoffs

The host gives up per-destination approval for HTTP(S) document loads,
including subframes. Use a separate view for destinations that need host
approval. Closing and remounting resets the policy and discards that view's
history. The host must drain two queues. If the browser queue exceeds 256
events or 8 MiB, the provider reports overflow until the view closes so the
host cannot mistake lost updates for an idle browser.

## Verification

Run the [mounted GTK checks](../platform-support.md#testing-mounted-navigation).
The loopback fixture must see no request for a link under the default policy.
After opt-in, it must receive the original form body exactly once, follow a
redirect and serve an iframe without putting its address in the main-view
stream. Check back, forward, reload, stop, same-document changes, overflow
and host operation completion. The test also rejects standalone and closed
handles.

Run the [Matrix](../../tests/matrix/browser_navigation.matrix) and
[Ny](../../tests/ny/browser_navigation.ny) fixtures with a matching framework
and its synthetic browser provider. Repeat with the legacy provider and the
`legacy` argument to check that unavailable browser commands leave the base
window API usable. The [API contract](../api.md#mounted-browser-navigation)
describes the two polling paths.

With an installed LLVM-enabled SDK, Xvfb and D-Bus, run the paired application
check from the repository root. It starts a temporary loopback site and drives
the same Ny consumer through the strict interpreter and a native executable.

```sh
python3 -B tests/test_mounted_browser.py --sdk "$NIL_SDK" --provider "$NILWEBVIEW_PROVIDER"
```

## Keyboard focus and address editing

Selecting an address in the DOM can leave native keyboard focus in the page.
Keep that responsibility with the host UI. The framework knows the dedicated
slot and checks whether the native toolkit transferred focus. The host calls
`focus-widget(slot)` before selecting the trusted input, with no browser
permission or mode change for the toolbar. This requires an updated Linux UI
runtime but keeps the v1 ABI intact. Use the [installed keyboard test](../platform-support.md#testing-mounted-navigation)
to verify both input values through the strict interpreter and native executable.

## Capacity for tabs and host documents

The original 16-window budget included each tab, toolbar and hidden document.
Raise `NILWV_MAX_WINDOWS` to 32 in the shared provider and framework headers.
The shared context enforces one budget for mounted and standalone views
before allocating native children. GTK tracks that many views, and Windows
counts active and retiring profiles together until cleanup finishes.

This changes no v1 field or function signature. A host or provider built
with the earlier limit can still refuse view 17. Rebuild both to use all 32.
Additional documents can increase browser memory use. Event, snapshot and
text limits stay unchanged.

Run `webview.shared` to verify refusal without context failure, release,
reuse and stale handles. The [private display tests](../platform-support.md#testing-mounted-navigation)
include `webview.gtk-capacity` for the real WebKit child inventory and
teardown while the views are still initializing.

Run the same sequence through a packaged SDK and the real GTK provider with
`python3 tests/test_mounted_capacity.py --sdk "$NIL_SDK" --provider "$PROVIDER"`.
The Ny consumer repeats the limit, refusal and reuse checks in the strict
interpreter and a native executable under private displays.
