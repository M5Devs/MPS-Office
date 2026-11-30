# MPS-Office

**An all-in-one, GPLv3 open-source Office & PDF suite — built native, on every platform.**

MPS-Office gives you documents, spreadsheets, presentations, and PDFs in a single
application family that feels like a professional desktop suite rather than a
browser tab. There is no Electron shell, no Rust toolchain, no WebView, and no
hidden runtime: every UI is written against the platform's own toolkit, and every
format is handled by the shared C++20 engine underneath.

- **Zero bloat.** No bundled browser, no JavaScript runtime, no daemon. The
  install size and memory footprint are dominated by the features you actually use.
- **Native UI, properly.** Platform-native widgets on desktop, Jetpack Compose
  Material 3 on Android, SwiftUI on Apple platforms — each idiomatically built,
  not shimmed through a web view.
- **One engine, every surface.** A single C++20 core owns the document model,
  format detection, and I/O so behaviour stays identical across platforms.
- **Free as in freedom.** GPLv3. Fork it, audit it, ship it.

## Platform targets

| Target  | Stack | Status |
| ------- | ----- | ------ |
| `core/` | C++20 shared engine | Builds & tested on Linux |
| `desktop/` | Native C++ desktop app | Scaffolding |
| `android/` | Kotlin + Jetpack Compose (Material 3) + JNI | Scaffolding |
| `apple/` | Swift + SwiftUI | Scaffolding |

## Repository layout

```
core/      Shared C++20 engine: document model, format registry, sniffing, I/O
desktop/   Native C++ desktop application
android/   Kotlin + Jetpack Compose app, bridging to core over JNI
apple/     Swift + SwiftUI application
assets/    Icons, themes, sample documents
docs/      Architecture, format notes, build and contribution guides
```

## Building the core

Requirements: a C++20 compiler (GCC 11+, Clang 14+, MSVC 19.29+) and CMake 3.20+.

```sh
cmake -S core -B core/build -DCMAKE_BUILD_TYPE=Release
cmake --build core/build
ctest --test-dir core/build --output-on-failure
```

The core produces the static library `mps_core` (alias `mps::core`) and a
self-contained test runner, `mps_core_tests`, which verifies format
classification, header sniffing, and metadata probing without external
dependencies.

## What the core does today

- Classifies documents by extension **and** by leading bytes (`%PDF-`, ZIP
  containers for OOXML/ODF, OLE2 compound files, SVG), so a mislabelled file is
  still routed correctly.
- Resolves OOXML and ODF archives to their payload family (text, spreadsheet,
  presentation, drawing).
- Exposes lightweight metadata — title, size, kind, MIME — through `probe()` and
  the `Document` handle.
- Reports which document families the build supports via `capabilities()`.

Format parsing, rendering, and editing layers build on top of this core and are
tracked in `docs/`.

## License

MPS-Office is released under the **GNU General Public License v3.0**. See
[`LICENSE`](LICENSE).
