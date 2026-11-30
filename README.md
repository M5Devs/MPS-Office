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
| `android/` | Kotlin + Jetpack Compose (Material 3) + JNI | Builds a debug APK (PDF reader: render, page nav, search, night mode) |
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

Requirements: a C++20 compiler (GCC 11+, Clang 14+, MSVC 19.29+), CMake 3.20+,
and the MuPDF development headers:

```sh
sudo apt install libmupdf-dev      # Debian / Ubuntu
sudo dnf install mupdf-devel       # Fedora
brew install mupdf                 # macOS
```

```sh
cmake -S core -B core/build -DCMAKE_BUILD_TYPE=Release
cmake --build core/build
ctest --test-dir core/build --output-on-failure
```

Add `-DMPS_WERROR=ON` to treat compiler warnings as errors. CMake finds MuPDF
through pkg-config when a `.pc` file is available and falls back to
`find_path`/`find_library` otherwise; `-DMUPDF_INCLUDE_DIR=… -DMUPDF_LIBRARY=…`
override both.

The core produces the static library `mps_core` (alias `mps::core`) and two
self-contained test runners — `mps_core_tests` and `mps_pdf_tests` — which
verify format classification, header sniffing, metadata probing, PDF rendering,
text extraction, and search without external test frameworks.


## Building the Android app

The Android front end links MuPDF directly as a native library, so the static
libraries are cross-compiled once per ABI before the first Gradle build:

```sh
export ANDROID_HOME="$HOME/android-sdk"
android/scripts/build-mupdf-android.sh     # MuPDF 1.25.1 → third_party/mupdf-android/
cd android && ./gradlew assembleDebug
```

`./gradlew assembleDebug` produces `app/build/outputs/apk/debug/app-debug.apk`
(`com.m5dev.mpsoffice`, minSdk 24, targetSdk 35). See
[`android/README.md`](android/README.md) for the JNI contract, layout, and size
notes.

## What the core does today

- Classifies documents by extension **and** by leading bytes (`%PDF-`, ZIP
  containers for OOXML/ODF, OLE2 compound files, SVG), so a mislabelled file is
  still routed correctly.
- Resolves OOXML and ODF archives to their payload family (text, spreadsheet,
  presentation, drawing).
- Exposes lightweight metadata — title, size, kind, MIME — through `probe()` and
  the `Document` handle.
- Reports which document families the build supports via `capabilities()`.
- Renders PDF pages to straight RGBA8888 pixmaps and extracts text or searches
  a document through the MuPDF backend (`mps::pdf`), with RAII ownership of
  every MuPDF handle.

Format parsing, rendering, and editing layers build on top of this core and are
tracked in `docs/`.

## License

MPS-Office is released under the **GNU General Public License v3.0**. See
[`LICENSE`](LICENSE).
