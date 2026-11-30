# apple — Swift + SwiftUI

The Apple front end (macOS, iPadOS, iOS). SwiftUI throughout; document logic is
provided by `core/` through a small C interop layer. No Catalyst web views, no
JavaScript bridge.

## Status

Scaffolding. App entry point and package layout are in place; the core module
binding and Xcode project are next.

## Planned structure

```
Package.swift
Sources/
  MPSOfficeApp.swift      @main App, SwiftUI scene
  Views/                  Document, sheet, slide, and PDF views
  Core/
    MPSOfficeCore.h       C header re-exporting mps_core.hpp
    CoreBridge.swift      Swift wrapper over the C API
```

## Build

A Swift Package will depend on a prebuilt `mps_core` static library (built via
CMake) plus the generated module map.
