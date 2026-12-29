# Platform support and evidence

The current provider profile is implemented for the four hosts below. Each
host has a required real-browser check; implementation alone is not a passing
qualification result or an installed-SDK compatibility guarantee.

| Host | Native provider | Native page-message metadata | Required browser check |
| --- | --- | --- | --- |
| Linux x86-64 | GTK4 + WebKitGTK 6 | None; capabilities are zero, sender fields/frame unknown | `webview-linux-x86_64` |
| Windows x86-64 | Win32 + WebView2 | Native sender URL and main-frame identity from the top-level message event; origin unavailable | `webview-windows-x86_64` |
| macOS Intel | AppKit + WKWebView | Native frame URL, security origin when available, and frame identity | `webview-macos-x86_64` |
| macOS Apple Silicon | AppKit + WKWebView | Same API profile as Intel, tested independently | `webview-macos-arm64` |

See the [current platform runs](https://github.com/exec-software/exec-nilf-webview/actions/workflows/test.yml)
and the [initial qualification PR](https://github.com/exec-software/exec-nilf-webview/pull/1).
A run is qualified only when its required jobs pass. Cancelled builds, missing
desktops, partial route results and retained private profiles are failures or
incomplete evidence, not platform passes.

## Framework checkout

The [platform workflow](../.github/workflows/test.yml) checks out the exact
[NIL revision](../framework-revision.txt) with its submodules. From the root
of a WebView checkout, prepare the same sources in a new sibling directory.

```sh
git clone --no-checkout https://github.com/exec-software/exec-nilf.git ../nil-framework
git -C ../nil-framework checkout --detach "$(cat framework-revision.txt)"
git -C ../nil-framework submodule update --init --recursive
```

The current pin stores the compiler, interpreter and standard library in
one repository. The last command also works on that layout. On newer
revisions it fetches each source unit at the commit recorded by the parent.
Use the parent CMake project in both cases. An installed SDK still exposes
the tools and `nilstd/` directly under `NIL_SDK`.

The [checkout check](design/0002-framework-checkout.md) runs before and
after each build phase. Its unit count is recorded in the job identity.
When changing the pin, update both the workflow and `framework-revision.txt`
and recheck the provider headers, contract counts and desktop routes.

## Source qualification evidence

The workflow pins framework revision
`70c72d92ea6f3c182889e5b6a8d51e4f74bc3168`. Each job records its actual WebView
checkout (including GitHub's PR merge revision), framework revision, host,
toolchain, standard library and browser dependency identities. Download the
job's evidence artifact to inspect those identities, exact contract inventories,
route output, cleanup results and unchanged-source hashes.

Each host must verify seven exact framework/provider contracts. The runtime
suite runs 133 checks on Linux, including browser commands, and 64 on other
hosts, including checked refusal. Each job also runs 41 WebView ABI checks,
46 UI ABI checks, 216 formatted-text checks, 392 markup checks, 262 shared
provider checks and 36 JavaScript transport checks. It then executes four
synthetic and four actual browser consumers
through textual NIL, binary NIL, AOT and JIT. Every real-browser route must pass
all 17 behavior groups, including navigation policy, messages, dialogs, script
failures, copied events and window closure. No contract may be skipped.

The browser fixture includes an initial full-document URL with a fragment,
changed and repeated same-document fragments, preserved DOM and JavaScript
state, a cancelled redirect followed by explicit host navigation, and a real
HTTP error document. Its owned HTTP server must observe exactly one request
each for the initial page, redirect, explicit follow and error document.
Windows enforces initial document requests before network dispatch as well as
cancelling unapproved navigation: [WebView2 documents that navigation cancellation alone can allow an early GET](https://learn.microsoft.com/en-us/microsoft-edge/webview2/reference/win32/icorewebview2navigationstartingeventargs#get_cancel).
Ordinary subresources retain normal browser behavior. This is not a general
network sandbox.

All 14 owned commands and the loopback HTTP fixture must clean up, and source,
toolchain, standard-library and copied-provider hashes must remain unchanged.
Windows also checks for private profile remnants after every browser route,
including a window closed during asynchronous initialization. Linux verifies a
real browser namespace launch and restores the exact pre-test AppArmor profile
inventory. Mac evidence records the actual OS version for its system WKWebView;
Windows records the actual WebView2 environment version separately from the
pinned SDK/loader version.

## Dependencies and builds

All builds require CMake 3.20 or later and a C++17 compiler. Tests also require
Node.js. Matrix consumers require the compatible NIL Framework `webview.v1`
bridge and its standard library; an older SDK is not sufficient.

Linux uses `gtk4 >= 4.0` and `webkitgtk-6.0 >= 2.44` through pkg-config. On
Ubuntu 24.04 the development packages are `libgtk-4-dev`,
`libwebkitgtk-6.0-dev` and `pkg-config`. Use the system packages' update channel
for browser security updates. The new provider does not link GTK3 or
`webkit2gtk-4.0`/`webkit2gtk-4.1` as a fallback. Desktop tests need an owned
display and session bus; absence of a working display is not a successful test.

The pinned framework exercises the portable window and message API.
Optional GTK desktop modules also need an SDK that implements each imported
intrinsic. A passing portable browser check does not qualify those extensions.

Optional named X11 screenshots use the XCB Shape, Resource, Composite, and
Render extensions. Install `libxcb1-dev`, `libxcb-shape0-dev`, `libxcb-res0-dev`,
`libxcb-composite0-dev` and `libxcb-render0-dev` to build that capability on Ubuntu 24.04.
For qualification, run `tests/native/named_screenshot.py` with the rebuilt
NIL compiler and interpreter, the provider, and a private Xvfb runner.

The Linux provider also exports `nilwebview_provider_v1_mount_gtk4` separately
from the unchanged `webview.v1` table. A compatible runtime resolves an empty
`GtkBox` on the UI thread and lends it to the provider. Native addresses stay
inside that boundary. The returned window ID follows the usual readiness,
event and navigation rules. Showing it reveals a single expanding WebKit
child. The host controls the slot's position, size and visibility. Close the
view before destroying the slot. Closing leaves the box empty and reusable.

The optional [browser mode](api.md#mounted-browser-navigation) is currently
implemented only for Linux GTK4 child views. The separate
`nilwebview_provider_v1_browser` export requires a framework with
`webview.v1.browser`. It does not change the base ABI or sender capabilities.
Use matching framework and provider builds for the full 32-view capacity.

Windows uses a 64-bit MSVC build and the checksum-verified Microsoft WebView2
SDK acquired by `scripts/fetch-webview2.py`. Pass the extracted SDK directory
through CMake's `NILWEBVIEW_WEBVIEW2_SDK` option. The SDK/loader version and the
installed WebView2 browser runtime version are separate dependencies. Record
both in qualification evidence. The initial qualification target is x86-64;
CMake architecture selection alone does not qualify Windows ARM64. All calls
must use the creating STA thread; the provider does not infer process-main
identity from thread creation timestamps. Closed profiles retain a slot until
their initialization callbacks and browser resources drain; at most 32 active
or retiring profiles exist per context. Context destruction pumps the STA and
waits for owned completions and browser-resource release for a shared maximum
of 35 seconds before returning. A cleanup failure emits a diagnostic and
retains the private directory as evidence. No detached cleanup worker or
process-name-based termination is used.

macOS uses the system AppKit and WebKit frameworks and Objective-C++ with ARC.
Install Xcode Command Line Tools or use a suitable Xcode runner. The system
WebKit version follows the OS; record the OS, architecture and toolchain when
testing. Build Intel and Apple Silicon independently. A compile-only hosted
job does not demonstrate an available window server or functioning browser.

## Testing mounted navigation

Install the Linux development packages above plus libsoup 3 development
files (`libsoup-3.0-dev` on Ubuntu), Python 3, Xvfb, xdotool and a session bus.
From the repository root, run the six optional GTK tests on a private display
with the WebKit sandbox enabled.

```sh
cmake -S . -B build/gtk -DCMAKE_BUILD_TYPE=Release -DNILWEBVIEW_TEST_GTK_MOUNT=ON
cmake --build build/gtk --parallel 2
GDK_BACKEND=x11 dbus-run-session -- xvfb-run -a -s "-screen 0 1200x900x24 -nolisten tcp" \
  ctest --test-dir build/gtk -R '^webview[.]gtk-(mount|browser|capacity|profile|downloads|links)$' --output-on-failure --no-tests=error
```

`webview.gtk-mount` checks the native child lifecycle.
`webview.gtk-capacity` mounts 32 hidden WebKit children, checks that a 33rd
mount leaves the box empty, closes one child and retries. It runs serially
using only blank documents and checks teardown during initialization.
[`webview.gtk-browser`](../tests/native/provider_gtk_browser_tests.cpp) serves
synthetic documents on a temporary loopback port. It checks default link
refusal before dispatch, opt-in redirects and links, the original POST body,
child frames, popup refusal, history, reload, stop, fragment and same-document
updates, operation completions, queue overflow and invalid handles. These
three tests each have a 45-second timeout.

[`webview.gtk-profile`](../tests/native/gtk_profile.py) starts three processes
against one local origin under a disposable home. It checks persistent and
session-only cookies, local storage, profile isolation, ordinary mounts,
invalid directories, replacement at the same path, writer exclusion and
reopening after context teardown in the same process. It has a 100-second timeout.
[`webview.gtk-downloads`](../tests/test_provider_downloads.py) checks default
refusal, the original redirect and POST, same-profile isolation, explicit
destination decisions, empty and interrupted transfers, no overwrite,
symbolic links, cancellation and cleanup on close. It uses its own Xvfb
display and has a 60-second timeout.
[`webview.gtk-links`](../tests/test_provider_links.py) uses real keyboard
and pointer input on a private X11 display. It checks ordinary clicks,
Ctrl+click, middle-click, new-window targets and Enter, including a loopback
request log to detect unintended visits. It also covers timer and script
refusal, bounded polling, source changes and remount. It has a 60-second
timeout. All six provider tests exercise WebKitGTK directly.

The [Matrix](../tests/matrix/browser_navigation.matrix) and
[Ny](../tests/ny/browser_navigation.ny) consumers separately check the typed
API with the framework's synthetic and legacy providers.

To exercise the installed SDK with the real provider, set `NIL_SDK` to an
LLVM-enabled development SDK and `NILWEBVIEW_PROVIDER` to the absolute path
of its matching WebKitGTK provider. Run from the project root with Xvfb,
D-Bus and xdotool installed.

```sh
python3 -B tests/test_mounted_browser.py --sdk "$NIL_SDK" --provider "$NILWEBVIEW_PROVIDER"
python3 -B tests/test_mounted_focus.py --sdk "$NIL_SDK" --provider "$NILWEBVIEW_PROVIDER"
```

The [link consumer](../tests/ny/mounted_links.ny) needs a
[link-capable SDK and provider](api.md#new-panel-link-requests-on-linux).
It checks one-shot delivery and verifies that the destination receives no
request. Run with `--legacy` against an older browser runtime or provider
to check that ordinary loads still work after the commands are refused.

```sh
python3 -B tests/test_mounted_links.py --sdk "$NIL_SDK" --provider "$NILWEBVIEW_PROVIDER"
```

The [profile consumer](../tests/ny/mounted_profile.ny) requires the optional
[`webview.v1.mount_profile` SDK extension](https://github.com/exec-software/exec-nilf/blob/60fc9109765aeacdde89adbb1088dc6c37d3d745/docs/design/NIL-0228-linux-website-profiles.md).
To check rejected paths, explicit selection, navigation and ordinary slot
reuse through the strict VM and native executable, run the following command.

```sh
python3 -B tests/test_mounted_profile.py --sdk "$NIL_SDK" --provider "$NILWEBVIEW_PROVIDER"
```

The [focus consumer](../tests/ny/mounted_focus.ny) requires the Linux UI
runtime with mounted focus support. The keyboard test runs on a private X
display. It checks that the page receives the first letter, then the trusted
address input receives the next letter while the page retains its old value.

## Qualification expectations

A browser qualification run must use the actual provider and compatible
framework, exercise the real Matrix application boundary, and retain bounded
evidence. Core behavior includes readiness, show/close, inline HTML, host
navigation, cancelled redirects followed by explicit application navigation,
script JSON/undefined/errors, page messages, truthful provenance, stale handles
and owned-resource cleanup. A native-route claim requires that route to execute;
compiling it alone is insufficient.

Keep the tested framework source, provider source, compiler/interpreter,
standard library and browser dependency identities in the report. Distinguish
source builds from installed SDKs. Record failures, missing desktop sessions
and skipped assertions explicitly. Do not activate a candidate SDK or replace a
user installation as part of qualification.

Hosted Linux qualification grants only the installed WebKit bubblewrap
executable a temporary AppArmor user-namespace allowance, verifies a real
namespace launch, and removes the owned profile afterward. The WebKit sandbox
stays enabled; no global user-namespace policy is relaxed. Hosted Windows
qualification disables optional MSVC telemetry and temporarily removes only the
selected compiler's verified optional uploader. Its bytes, owner/group/DACL and
saved telemetry preferences are restored in the job's final cleanup. These
steps target disposable GitHub runners, not developer machines.
CMake's Windows probes and builds use embedded MSVC debug information (`/Z7`)
to avoid leaving a persistent compiler PDB server after the owning command exits.

## Distribution

Original nil-webview source is MIT licensed. GTK/WebKitGTK and their dependencies
have separate notices and redistribution obligations. Microsoft licenses its
WebView2 SDK, loader and browser runtime separately. Apple supplies its system
frameworks under Apple's terms. Source integration does not grant permission
to bundle those engines in an SDK. Preserve notices and use the platform's
supported runtime distribution mechanism when packaging an application.

Provider libraries are selected explicitly and pinned for process lifetime.
Browser profile state is isolated from personal profiles; cleanup may outlive
the last window while native browser processes shut down. Windows context
teardown performs the bounded drain described above before the consumer exits;
qualification must fail if a private profile remains. No provider hot unload, legacy command bridge or generic arbitrary-native-call route is part of
this profile.
