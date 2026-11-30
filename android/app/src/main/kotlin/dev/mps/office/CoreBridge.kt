// SPDX-License-Identifier: GPL-3.0-or-later
package dev.mps.office

/** Thin JNI surface over `mps::core`; keep it small so the boundary stays auditable. */
object CoreBridge {
    private val loaded: Boolean = runCatching { System.loadLibrary("mpscore") }.isSuccess

    fun version(): String = if (loaded) nativeVersion() else "unavailable"

    fun kindForPath(path: String): String =
        if (loaded) nativeKindForPath(path) else "unknown"

    private external fun nativeVersion(): String
    private external fun nativeKindForPath(path: String): String
}
