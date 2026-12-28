# Package NIL WebView with Djinn

The source archive includes the Matrix API, native provider sources,
examples, tests and third-party notices. The [application dependency](../readme.md#use-the-matrix-source-package)
uses a separate Git lock. Neither operation changes the framework pin.

Use Git, Python 3.9 or later and an x86-64 Linux host. From the project root,
fetch the [pinned Execute kit](https://github.com/exec-software/exec/tree/9b098a2906b07c1103a6d83a22af14e8c53c7604)
once into the user cache. For offline use, set `DJINN_KIT` to the absolute path
of a clean checkout at that revision and skip setup.

```sh
sh scripts/djinn.sh setup
sh scripts/djinn.sh inspect
sh scripts/djinn.sh check
sh scripts/djinn.sh package
```

The launcher verifies the kit before each action. Inspection and validation
scan the checkout. Packaging compares selected files with the Git index,
so stage intentional changes to those files first. Review the selection in
[`djinn.nilf-webview.nildata`](../djinn.nilf-webview.nildata). No application code runs during these steps.

Find the local archive at
`.execute/djinn-void/packages/nilf-webview-v1-rc.1.tar.gz`.
Its top directory is `nilf-webview-v1-rc.1/`. The command does not publish a release.

## Verify the archive and Git dependency

Run the following from a Git checkout. The archive check packages twice,
compares the compressed bytes and checks every member against the index,
including file modes. The locked consumer uses an installed SDK to compile
the message console for the VM and native routes. It needs no display.

```sh
python3 -B tests/test_djinn_package.py
python3 -B tests/test_package.py --builder "$NIL_SDK/nilbuild"
```

## Build and test

Install the [Linux provider dependencies](platform-support.md) and Node.js.
Configure the build directory once. Djinn then runs the project's CMake
build and CTest commands in Release mode.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
sh scripts/djinn.sh build
sh scripts/djinn.sh test
```

For shared C++ and JavaScript checks without GTK or WebKit, add
`-DNILWEBVIEW_BUILD_PROVIDER=OFF` when configuring. This excludes platform
providers. Keep the [desktop qualification](platform-support.md) for
distribution. See the [packaging decision](design/0003-djinn-source-package.md).
