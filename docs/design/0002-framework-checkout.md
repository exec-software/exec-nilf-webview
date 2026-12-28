# 0002. Follow the pinned NIL framework checkout

## Context

The WebView workflow builds the framework compiler and interpreter from
source and compares the provider headers with their runtime copies. The
[current framework pin](../../framework-revision.txt) contains these sources
directly. Newer framework revisions use Git submodules for the compiler,
interpreter, standard library and other tools. A parent checkout can report
a clean working tree even when those directories are empty.

## Decision

Ask the [platform workflow](../../.github/workflows/test.yml) to check out
submodules recursively at the exact revisions recorded by the framework.
Keep the existing framework and package pins. Continue to build from the
framework root and use the same installed SDK layout on each platform.

The [build driver](../../scripts/ci-build.py) checks the submodule state
before and after each phase. Missing, conflicted or mismatched checkouts
fail before they can qualify a build. The clean-tree check also includes
submodule edits. Record the number of units alongside the framework commit
in the job identity. A revision without submodules reports zero.

## Tradeoffs

Newer pins require more Git transfers and each source unit must be available.
Using the parent revision preserves a reproducible set of sources and avoids
tracking each unit's branch independently. A successful checkout alone
does not qualify a new pin. Runtime contracts, header identity and browser
tests still apply.

## Verification

Run `python3 -B tests/test_framework_checkout.py` from the WebView root.
The local Git fixtures cover a flat checkout, a pinned submodule, a clean
clone with a missing unit and a unit at the wrong commit. No network or
browser is needed.

Follow the [framework checkout instructions](../platform-support.md#framework-checkout)
to reproduce the CI sources. With a matching SDK, run
`python3 -B tests/test_package.py --builder "$NIL_SDK/nilbuild"`
to compile the example against a locked package for the VM and native
targets. Run the four platform jobs when changing the CI pin.
