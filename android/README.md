# MPS-Office for Android

Kotlin + Jetpack Compose Material 3, on top of the shared C++20 core and MuPDF.
No WebView, no Electron, no Rust — the PDF engine is linked straight into the
app as a native library.

```
Compose (Material 3)
      │  ReaderViewModel (StateFlow, Dispatchers.IO)
      ▼
MpsPdfNative.kt          ← thin, close-once handle wrapper
      │  JNI
      ▼
mps_jni.cpp              ← bitmap blit, UTF-8 ⇄ UTF-16, exception mapping
      │
      ▼
mps::pdf (core/)         ← Pimpl over MuPDF, no fz_* in public headers
      │
      ▼
libmupdf.a + libmupdf-third.a (cross-compiled per ABI)
```

## What the app does

- **Home** — Material 3 surface with an empty state and a recent-documents list
  (persisted in `SharedPreferences`; documents are opened through the Storage
  Access Framework and copied into the app cache).
- **Reader** — zoom/pan page canvas (1×–6×, clamped pan), auto-hiding top bar
  and a floating bottom pill with page counter and scrubber, tap to toggle
  chrome, night mode as a colour filter over the cached bitmap.
- **Search** — full-document text search through MuPDF, match highlighting on
  the page (PDF points mapped onto the fitted bitmap), next/previous match, and
  match counters.
- **Rendering** — pages render off the main thread into an ARGB_8888 `Bitmap`
  via `AndroidBitmap_lockPixels`, and are cached in a process-wide `LruCache`
  bounded to 1/8 of the heap.

## Requirements

| Tool | Version used |
| ---- | ------------ |
| JDK | 21 (17 is the bytecode target) |
| Android SDK | platform 35, build-tools 35.0.0, platform-tools |
| NDK | 27.2.12479018 (`ndkVersion` in `app/build.gradle.kts`) |
| CMake | 3.22.1 (installed by the SDK) |
| MuPDF | 1.25.1 source, cross-compiled per ABI |

`minSdk 24`, `targetSdk 35`, `compileSdk 35`, `applicationId com.m5dev.mpsoffice`.

## Building

MuPDF is not vendored; build the static libraries once per ABI (they land in
`third_party/mupdf-android/<abi>/`, which is gitignored):

```sh
export ANDROID_HOME="$HOME/android-sdk"
android/scripts/build-mupdf-android.sh          # ~5 min, both ABIs
```

Then build the app:

```sh
cd android
export ANDROID_HOME="$HOME/android-sdk"
./gradlew assembleDebug
# → app/build/outputs/apk/debug/app-debug.apk
```

`./gradlew assembleDebug` fails fast with an actionable message if the MuPDF
prebuilts are missing (`checkMupdfPrebuilts`).

## JNI contract

`MpsPdfNative` declares nine `external` functions in its companion object; each
is `@JvmStatic`, so the C++ side exports plain
`Java_com_m5dev_mpsoffice_pdf_MpsPdfNative_<name>(JNIEnv*, jclass, …)` symbols.

| Kotlin | Native | Notes |
| ------ | ------ | ----- |
| `nativeOpen(path): Long` | `mps::pdf::PdfDocument::open` | 0 on failure, message via `lastError()` |
| `nativeClose(handle)` | `delete` | idempotent on the Kotlin side (`AtomicLong`) |
| `nativePageCount(handle): Int` | `page_count()` | |
| `nativePageSize(handle, i): FloatArray` | `page_size()` | `[widthPt, heightPt]` |
| `nativeRenderPage(handle, i, scale): Bitmap` | `render_page()` | allocates the bitmap, blits RGBA rows |
| `nativeExtractText(handle, i): String` | `extract_text()` | UTF-8 → UTF-16 conversion |
| `nativeSearch(handle, q): FloatArray` | `search()` | packed `[page, x0, y0, x1, y1]` |
| `nativeLastError(): String` | `last_error()` | per-thread message |
| `nativeBackendVersion(): String` | `backend_version()` | MuPDF version |

Two details worth knowing:

- MuPDF's RGBA8888 output has the same in-memory layout as `ARGB_8888`, so the
  copy is a row-wise `memcpy` that honours the bitmap's stride. That helper lives
  in the core (`mps::pdf::copy_rgba_rows`) so the host test suite covers it,
  including the padded-stride case.
- Every JNI entry point catches C++ exceptions and rethrows them as Java
  `RuntimeException`s instead of letting them unwind through the VM.

## Verified

- `./gradlew assembleDebug` — BUILD SUCCESSFUL; native code compiled with
  `-Wall -Wextra -Wpedantic -Wconversion -Werror` for both ABIs.
- APK: `com.m5dev.mpsoffice`, versionCode 3, versionName 0.3.0, minSdk 24,
  targetSdk 35, signed with the debug key, `unzip -t` clean.
- Both `lib/arm64-v8a/libmpspdf.so` and `lib/armeabi-v7a/libmpspdf.so` export all
  nine JNI symbols; the only undefined symbols are Android platform APIs
  (`AndroidBitmap_*`, `__android_log_print`, libc, libm).
- `javap` confirms the compiled Kotlin native methods match those symbols
  one-to-one (names and descriptors).

## APK size

~90 MB for a universal debug APK: ~80 MB is the two MuPDF libraries (~35 MB of
embedded font/CMap data each, stored uncompressed) and ~9 MB is dex. Release
builds should ship an **App Bundle** so each device downloads a single ABI
(~50 MB). `material-icons-extended` is deliberately not a dependency: the three
icons needed beyond `material-icons-core` are declared in `ui/theme/MpsIcons.kt`,
which alone removes ~30 MB of dex.

## Layout

```
android/
├── app/src/main/cpp/            CMakeLists.txt + mps_jni.cpp
├── app/src/main/java/com/m5dev/mpsoffice/
│   ├── MainActivity.kt
│   ├── data/                    PdfImporter (SAF → cache), RecentStore
│   ├── pdf/                     MpsPdfNative (JNI), BitmapCache
│   └── ui/                      MpsOfficeApp, HomeScreen, ReaderScreen,
│                                ReaderViewModel, theme/
├── app/src/main/res/            Material 3 theme, strings, launcher icon
└── scripts/build-mupdf-android.sh
```

## Known limits

- One document open at a time; no tabs yet.
- Text selection and annotation are not implemented.
- Pages render at a fixed scale (screen width, capped at 3×); zoom is a view
  transform, so extreme zoom can look soft.
- No on-device UI test yet — no instrumentation test harness is wired up.
