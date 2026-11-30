# android — Kotlin + Jetpack Compose (Material 3) + JNI

The Android front end. UI is 100% Jetpack Compose with Material 3; all document
logic comes from `core/` through a thin JNI bridge. No WebView, no hybrid shell.

## Status

Scaffolding. The package layout and a Compose entry point are in place; the JNI
bridge and Gradle build are next.

## Planned structure

```
app/
  build.gradle.kts
  src/main/AndroidManifest.xml
  src/main/kotlin/dev/mps/office/
    MainActivity.kt        Compose host, Material 3 theme
    jni/CoreBridge.kt      external fun declarations
    jni/core_jni.cpp       JNI glue onto mps::core
  src/main/cpp/            CMake build for core + JNI
```

## Bridge contract

`CoreBridge` mirrors the core API one-to-one: `version()`, `kindForPath(path)`,
`probe(path)`. Keeping the surface small keeps the JNI boundary auditable.
