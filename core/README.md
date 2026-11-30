# core — shared C++20 engine

The single source of truth for the document model. Every front end (desktop,
Android, Apple) links this library, so format handling and behaviour cannot drift
between platforms.

## Contents

```
include/mps_core.hpp   Document model API (namespace mps::core)
include/mps_pdf.hpp    PDF rendering / text API (namespace mps::pdf)
src/mps_core.cpp       Format registry, header sniffing, metadata probing
src/mps_pdf.cpp        MuPDF integration: render, extract, search
tests/test_core.cpp    Core test runner (no external framework)
tests/test_pdf.cpp     PDF test runner, generates its own PDF fixture
tests/test_support.hpp Shared CHECK/TempDir helpers
```

## API at a glance

| Symbol | Purpose |
| ------ | ------- |
| `version_string()` | Semantic version of the engine |
| `formats()` / `format_for_extension()` | Extension → family + MIME registry |
| `kind_for_extension()` | Fast extension classification |
| `sniff(path)` | Family detection from leading bytes only |
| `probe(path)` | Title, size, kind, MIME for a file |
| `Document::open(path)` | Opened handle with metadata |
| `capabilities()` | Families this build supports |

## PDF API (`mps::pdf`)

| Symbol | Purpose |
| ------ | ------- |
| `PdfDocument::open(path)` | Open a PDF from disk |
| `PdfDocument::open_memory(span)` | Open a PDF from memory (bytes are copied) |
| `page_count()` | Number of pages |
| `page_size(index)` | Page width/height in points |
| `render_page(index, scale)` | `RenderedPage{width, height, stride, rgba}` |
| `extract_text(index)` | Page text as UTF-8 |
| `search(query)` | Bounding boxes of every match, across all pages |
| `last_error()` | Thread-local description of the last failure |
| `backend_version()` | Linked MuPDF version |

`RenderedPage::rgba` is tightly packed RGBA8888 (`stride == width * 4`) with
straight, non-premultiplied alpha: MuPDF renders premultiplied, so the copy is
un-premultiplied on the way out.

Every MuPDF handle (`fz_context`, `fz_document`, `fz_stream`, `fz_page`,
`fz_pixmap`, `fz_buffer`) is owned by an RAII wrapper; `PdfDocument` is
move-only and destroys them in dependency order. MuPDF raises errors with
`setjmp`/`longjmp`, so each `fz_try` scope holds only raw pointers, marks
modified handles with `fz_var()`, and writes results through out-parameters —
no C++ object is ever live across a `longjmp`.

## Design rules

- **Minimal dependencies.** The document model and format registry are plain
  C++20 and the standard library. MuPDF is the only third-party dependency and
  is confined to `mps::pdf`, so the public headers stay free of foreign types.
- **Sniffing beats naming.** A PDF named `.bin` is still a PDF; the extension is
  only a fallback when the header is inconclusive (e.g. legacy OLE2 `.doc`).
- **Parsers live above this layer.** Format-specific readers register against
  `formats()` and reuse `probe()` for routing.

## Build

Requires MuPDF development files (`libmupdf-dev` on Debian/Ubuntu,
`mupdf-devel` on Fedora, `brew install mupdf` on macOS).

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

Options: `-DMPS_CORE_BUILD_TESTS=OFF` to skip the test executables,
`-DMPS_WERROR=ON` to treat warnings as errors.
