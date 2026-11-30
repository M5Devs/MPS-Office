#!/usr/bin/env bash
# Cross-compile MuPDF for Android and stage the static libraries where the
# app's CMake build expects them:
#
#   third_party/mupdf-android/<abi>/include/mupdf/...
#   third_party/mupdf-android/<abi>/lib/libmupdf.a
#   third_party/mupdf-android/<abi>/lib/libmupdf-third.a
#
# Usage:
#   android/scripts/build-mupdf-android.sh            # both ABIs
#   ABIS="arm64-v8a" android/scripts/build-mupdf-android.sh
#   FORCE=1 android/scripts/build-mupdf-android.sh    # rebuild from scratch
#
# Requires: Android NDK (ANDROID_HOME/ndk/<version>), make, a host C compiler.
set -euo pipefail

MUPDF_VERSION="${MUPDF_VERSION:-1.25.1}"
ANDROID_HOME="${ANDROID_HOME:-$HOME/android-sdk}"
NDK_VERSION="${NDK_VERSION:-27.2.12479018}"
ABIS="${ABIS:-arm64-v8a armeabi-v7a}"
API_LEVEL="${API_LEVEL:-24}"
FORCE="${FORCE:-0}"

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
NDK="$ANDROID_HOME/ndk/$NDK_VERSION"
TOOLCHAIN="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin"
WORK_DIR="${MUPDF_WORK_DIR:-$HOME/.cache/mps-office/mupdf-$MUPDF_VERSION}"
SOURCE_DIR="$WORK_DIR/mupdf-$MUPDF_VERSION-source"
DEST_ROOT="$REPO_ROOT/third_party/mupdf-android"

log() { printf '\033[1;34m==>\033[0m %s\n' "$*"; }
die() { printf '\033[1;31merror:\033[0m %s\n' "$*" >&2; exit 1; }

[ -d "$NDK" ] || die "NDK $NDK_VERSION not found at $NDK (set NDK_VERSION or ANDROID_HOME)"
[ -x "$TOOLCHAIN/llvm-ar" ] || die "NDK toolchain missing at $TOOLCHAIN"

if [ "$FORCE" = "1" ] || [ ! -d "$SOURCE_DIR" ]; then
    mkdir -p "$WORK_DIR"
    log "Downloading MuPDF $MUPDF_VERSION"
    curl -fsSL -o "$WORK_DIR/mupdf.tar.gz" \
        "https://mupdf.com/downloads/archive/mupdf-$MUPDF_VERSION-source.tar.gz"
    rm -rf "$SOURCE_DIR"
    tar xzf "$WORK_DIR/mupdf.tar.gz" -C "$WORK_DIR"
fi

for abi in $ABIS; do
    case "$abi" in
        arm64-v8a)   arch=arm64; cc="aarch64-linux-android${API_LEVEL}-clang" ;;
        armeabi-v7a) arch=arm;   cc="armv7a-linux-androideabi${API_LEVEL}-clang" ;;
        *) die "unsupported ABI: $abi" ;;
    esac

    log "Building MuPDF $MUPDF_VERSION for $abi (API $API_LEVEL)"
    make -C "$SOURCE_DIR" -j"$(nproc)" \
        build=release \
        OUT="build/android/$arch" \
        libs \
        OS=Android \
        CC="$TOOLCHAIN/$cc" \
        CXX="$TOOLCHAIN/${cc}++" \
        AR="$TOOLCHAIN/llvm-ar" \
        RANLIB="$TOOLCHAIN/llvm-ranlib" \
        LD="$TOOLCHAIN/ld" \
        XCFLAGS="-fPIC -DHAVE_PTHREAD" \
        HAVE_X11=no HAVE_GLUT=no HAVE_OBJCOPY=no HAVE_LIBCRYPTO=no

    log "Staging $abi"
    mkdir -p "$DEST_ROOT/$abi/lib" "$DEST_ROOT/$abi/include"
    cp "$SOURCE_DIR/build/android/$arch/libmupdf.a" \
       "$SOURCE_DIR/build/android/$arch/libmupdf-third.a" \
       "$DEST_ROOT/$abi/lib/"
    rm -rf "$DEST_ROOT/$abi/include/mupdf"
    cp -r "$SOURCE_DIR/include/mupdf" "$DEST_ROOT/$abi/include/"
done

log "Done. Prebuilt MuPDF lives in $DEST_ROOT (gitignored)."
