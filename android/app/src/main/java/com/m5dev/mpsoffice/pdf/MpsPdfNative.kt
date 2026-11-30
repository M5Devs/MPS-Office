// SPDX-License-Identifier: GPL-3.0-or-later
package com.m5dev.mpsoffice.pdf

import android.graphics.Bitmap
import java.util.concurrent.atomic.AtomicLong

/** One text match reported by [MpsPdfNative.search], in PDF points. */
data class SearchHit(
    val pageIndex: Int,
    val left: Float,
    val top: Float,
    val right: Float,
    val bottom: Float,
) {
    companion object {
        internal fun unpack(values: FloatArray): List<SearchHit> {
            val hits = ArrayList<SearchHit>(values.size / 5)
            var index = 0
            while (index + 4 < values.size) {
                hits += SearchHit(
                    pageIndex = values[index].toInt(),
                    left = values[index + 1],
                    top = values[index + 2],
                    right = values[index + 3],
                    bottom = values[index + 4],
                )
                index += 5
            }
            return hits
        }
    }
}

/**
 * Owning handle to a native PDF document.
 *
 * The native document is released by hand: [close] drops it exactly once and
 * is safe to call from any thread. Callers must close the document when the
 * screen goes away; the reader ViewModel does so in `onCleared`.
 */
class MpsPdfNative private constructor(initialHandle: Long) : AutoCloseable {

    private val handle = AtomicLong(initialHandle)

    val isOpen: Boolean
        get() = handle.get() != 0L

    val pageCount: Int
        get() {
            val current = handle.get()
            return if (current == 0L) 0 else nativePageCount(current)
        }

    /** Width and height of a page in points, or null when unavailable. */
    fun pageSize(index: Int): FloatArray? = withHandle { nativePageSize(it, index) }

    /** Renders a page at [scale] (1.0 = 72 dpi) into a fresh bitmap. */
    fun renderPage(index: Int, scale: Float): Bitmap? =
        withHandle { nativeRenderPage(it, index, scale) }

    /** Extracts a page's text, or null when it cannot be read. */
    fun extractText(index: Int): String? = withHandle { nativeExtractText(it, index) }

    /** Finds every occurrence of [query] across the document. */
    fun search(query: String): List<SearchHit> {
        val packed = withHandle { nativeSearch(it, query) } ?: return emptyList()
        return SearchHit.unpack(packed)
    }

    override fun close() {
        val current = handle.getAndSet(0L)
        if (current != 0L) {
            nativeClose(current)
        }
    }

    private inline fun <T> withHandle(block: (Long) -> T): T? {
        val current = handle.get()
        return if (current == 0L) null else block(current)
    }

    companion object {
        init {
            System.loadLibrary("mpspdf")
        }

        fun open(path: String): MpsPdfNative? {
            val handle = nativeOpen(path)
            return if (handle != 0L) MpsPdfNative(handle) else null
        }

        /** Message describing the last native failure on this thread. */
        fun lastError(): String = nativeLastError()

        /** Version of the MuPDF library linked into the app. */
        fun backendVersion(): String = nativeBackendVersion()

        // Bound by name from mps_jni.cpp.
        @JvmStatic
        external fun nativeOpen(path: String): Long

        @JvmStatic
        external fun nativeClose(handle: Long)

        @JvmStatic
        external fun nativePageCount(handle: Long): Int

        @JvmStatic
        external fun nativePageSize(handle: Long, index: Int): FloatArray?

        @JvmStatic
        external fun nativeRenderPage(handle: Long, index: Int, scale: Float): Bitmap?

        @JvmStatic
        external fun nativeExtractText(handle: Long, index: Int): String?

        @JvmStatic
        external fun nativeSearch(handle: Long, query: String): FloatArray?

        @JvmStatic
        external fun nativeLastError(): String

        @JvmStatic
        external fun nativeBackendVersion(): String
    }
}
