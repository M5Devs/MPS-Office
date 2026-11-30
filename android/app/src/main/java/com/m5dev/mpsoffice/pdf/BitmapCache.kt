// SPDX-License-Identifier: GPL-3.0-or-later
package com.m5dev.mpsoffice.pdf

import android.graphics.Bitmap
import android.util.LruCache

/**
 * Process-wide LRU cache of rendered pages, so paging back and forth stays
 * instant without holding more than a share of the heap.
 */
object BitmapCache {

    private val budgetBytes: Int = run {
        val eighthOfHeap = Runtime.getRuntime().maxMemory() / 8
        eighthOfHeap.coerceIn(16L * 1024 * 1024, 128L * 1024 * 1024).toInt()
    }

    private val cache = object : LruCache<String, Bitmap>(budgetBytes) {
        override fun sizeOf(key: String, value: Bitmap): Int = value.byteCount
    }

    fun get(key: String): Bitmap? = cache.get(key)

    fun put(key: String, bitmap: Bitmap) {
        cache.put(key, bitmap)
    }

    fun clear() {
        cache.evictAll()
    }
}
