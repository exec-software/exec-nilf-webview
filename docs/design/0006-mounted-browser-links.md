# 0006. Offer new-panel links without creating browser windows

## Context

The mounted Linux browser opens ordinary links in the current document.
It drops requests for another window, including links to documentation
that open in a new tab. Following every window request could turn a
script or form submission into a visit that the user never requested.

## Decision

Extend the optional browser command interface. After enabling browser
navigation on a mounted view, the host can separately enable link
requests. WebKit keeps denying native windows. For an eligible HTTP or
HTTPS GET link activated by the user, the host can poll the destination
and decide whether to open it in a separate panel.

Use WebKit’s user gesture, link action, button and modifiers. Accept primary
activations targeting a new window, Ctrl+primary and middle-click. Enter
on a focused new-window link supplies a primary activation on the tested
engine. Reject button zero even if a host-evaluated click carries a gesture.

Keep only the first pending destination per view, up to 4096 UTF-8 bytes,
without user information. Drain it once. Clear it at host navigation
dispatch as well as on WebKit load and URI changes or close. This prevents
a poll immediately after reload from consuming the old document’s link.
The host must validate the destination,
keep decisions bound to the originating document and clear stale prompts.
The request conveys no opener, permission, POST body or operation ID.
The ordinary browser event stream and v1 table stay unchanged.

## Tradeoffs

The host owns review and navigation. A fresh visit can differ from a
native popup. Links cannot communicate with their opener. WebKit must
identify a user gesture and a link action. Scripted windows and form
targets remain outside this feature. Hosts using an older provider can
continue browsing if the extra commands are unavailable.

## Verification

Exercise the provider with a private X11 display, real pointer input and
a loopback HTTP server. Check denied windows before opt-in, the supported
link gestures, ordinary navigation, scripts, forms, unsupported schemes,
one-shot polling and cleanup. Verify that a proposed destination receives
no request before the host acts. Compile and run the Matrix interface
through the matching NIL VM and native Linux runtime. Run the
[link consumer](../platform-support.md#testing-mounted-navigation) against
an earlier browser SDK or provider as well to check graceful refusal.
