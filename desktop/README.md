# desktop — native C++ desktop application

A native desktop front end for MPS-Office, written in C++20 and linked against
`core/`. No Electron, no WebView, no scripting runtime.

## Status

Scaffolding. `src/main.cpp` is a minimal native entry point that exercises the
core API (version, format registry, file probing) so integration can be verified
before the UI toolkit is chosen.

## Planned structure

```
src/main.cpp        Application entry point
src/ui/             Native widget layer (platform toolkit)
src/panels/         Editor, spreadsheet, slide, and PDF views
src/io/             File dialogs, recent documents, printing
```

## Build

The desktop target will be added to the root build once the UI toolkit is
settled. Until then it compiles standalone against the core:

```sh
g++ -std=c++20 -I ../core/include src/main.cpp ../core/src/mps_core.cpp -o mps-desktop
```
