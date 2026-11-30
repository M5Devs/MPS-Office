# Architecture

MPS-Office is one native engine with three native front ends. Nothing in the
stack is a browser, and no platform reaches another through a web view.

```
            ┌───────────────────────────────────────────────┐
            │                   core/                       │
            │  C++20 · document model · format registry     │
            │  header sniffing · metadata · I/O             │
            └───────▲───────────────▲───────────────▲───────┘
                    │               │               │
             static lib       JNI bridge       C interop
                    │               │               │
            ┌───────┴──────┐ ┌──────┴───────┐ ┌─────┴────────┐
            │  desktop/    │ │  android/    │ │   apple/     │
            │  C++ native  │ │ Kotlin +     │ │ Swift +      │
            │  widgets     │ │ Compose M3   │ │ SwiftUI      │
            └──────────────┘ └──────────────┘ └──────────────┘
```

## Layers

1. **Core (`core/`)** — platform-neutral C++20. Owns the document model, the
   format registry, byte-level sniffing, metadata probing, and PDF rendering /
   text extraction through MuPDF. Has no UI and no web runtime; MuPDF is the
   only third-party dependency and is isolated behind `mps::pdf`.
2. **Bridge** — each platform gets the smallest possible adapter: a JNI class on
   Android, a C module map plus a Swift wrapper on Apple, direct linkage on
   desktop.
3. **Front end** — idiomatic, native UI per platform. Desktop uses the platform
   widget toolkit, Android uses Jetpack Compose Material 3, Apple uses SwiftUI.

## Why not a shared web UI

A single web-based UI would be one codebase, but it also means shipping a browser
engine, paying its memory and startup cost on every launch, and giving up native
input, accessibility, and platform conventions. MPS-Office trades a little
duplicated UI code for a small, fast, native application on every platform.

## Format handling

Formats are classified in two passes:

1. **Header sniffing** — leading bytes identify PDF (`%PDF-`), ZIP containers
   (OOXML/ODF), OLE2 compound files, and SVG regardless of file name.
2. **Extension fallback** — used when the header is inconclusive, e.g. legacy
   OLE2 `.doc`/`.xls`/`.ppt`, which share a single container signature.

ZIP containers are resolved to their payload family by inspecting entry names
(`word/`, `xl/`, `ppt/`) and the ODF `mimetype` entry.

## Roadmap

| Phase | Scope |
| ----- | ----- |
| 1 | Core: format registry, sniffing, metadata, tests *(done)* |
| 2 | PDF backend: MuPDF rendering, text extraction, search *(done)* |
| 3 | Android app: PDF reader with rendering, paging, search, night mode *(done)* |
| 4 | Desktop shell: document open, tabbed views, recent files |
| 5 | Text and spreadsheet editors backed by the core model |
| 6 | Apple front end over the same core |

## Android specifics

The Android front end is the first platform to exercise `mps::pdf` end to end.

- **Rendering path.** `ReaderViewModel` renders on `Dispatchers.IO`;
  `mps_jni.cpp` allocates an `ARGB_8888` bitmap and copies MuPDF's RGBA8888 rows
  into the locked pixel buffer. The row copy lives in the core as
  `mps::pdf::copy_rgba_rows` so the host tests cover padded strides, which is
  exactly what `AndroidBitmap` hands out.
- **Threading.** `PdfDocument` is const-accessible from multiple threads; the
  ViewModel keeps a single document per screen and closes it in `onCleared`.
  Rendered pages are memoised in a process-wide `LruCache` keyed by
  `uri#page#scale`.
- **Search.** MuPDF returns quads in page points; the UI maps them onto the
  fitted bitmap rect, so highlights stay aligned at any zoom or aspect ratio.
- **Night mode.** A colour-matrix filter over the cached bitmap — no re-render,
  no second cache entry.
- **MuPDF packaging.** Cross-compiled from the 1.25.1 source tarball with the
  NDK (`OS=Android`, `-fPIC`), staged per ABI by
  `android/scripts/build-mupdf-android.sh`, and linked as a static archive into
  `libmpspdf.so`. The trees are gitignored; the script is the reproducible path.
