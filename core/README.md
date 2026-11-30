# core — shared C++20 engine

The single source of truth for the document model. Every front end (desktop,
Android, Apple) links this library, so format handling and behaviour cannot drift
between platforms.

## Contents

```
include/mps_core.hpp   Public API (namespace mps::core)
src/mps_core.cpp       Format registry, header sniffing, metadata probing
tests/test_core.cpp    Self-contained test runner (no external framework)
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

## Design rules

- **No third-party runtime.** The core is plain C++20 and the standard library.
- **Sniffing beats naming.** A PDF named `.bin` is still a PDF; the extension is
  only a fallback when the header is inconclusive (e.g. legacy OLE2 `.doc`).
- **Parsers live above this layer.** Format-specific readers register against
  `formats()` and reuse `probe()` for routing.

## Build

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

Options: `-DMPS_CORE_BUILD_TESTS=OFF` to skip the test executable.
