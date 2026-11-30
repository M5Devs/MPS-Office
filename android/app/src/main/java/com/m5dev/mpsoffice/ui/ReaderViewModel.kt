// SPDX-License-Identifier: GPL-3.0-or-later
package com.m5dev.mpsoffice.ui

import android.app.Application
import android.graphics.Bitmap
import android.net.Uri
import androidx.lifecycle.ViewModel
import androidx.lifecycle.ViewModelProvider
import androidx.lifecycle.viewModelScope
import androidx.lifecycle.viewmodel.initializer
import androidx.lifecycle.viewmodel.viewModelFactory
import com.m5dev.mpsoffice.data.PdfImporter
import com.m5dev.mpsoffice.pdf.BitmapCache
import com.m5dev.mpsoffice.pdf.MpsPdfNative
import com.m5dev.mpsoffice.pdf.SearchHit
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import kotlin.math.sqrt

data class ReaderUiState(
    val loading: Boolean = true,
    val error: String? = null,
    val title: String = "",
    val pageCount: Int = 0,
    val pageIndex: Int = 0,
    val pageWidthPt: Float = 0f,
    val pageHeightPt: Float = 0f,
    val bitmap: Bitmap? = null,
    val rendering: Boolean = false,
    val nightMode: Boolean = false,
    val searchOpen: Boolean = false,
    val searchQuery: String = "",
    val searchResults: List<SearchHit> = emptyList(),
    val searchIndex: Int = 0,
    val searching: Boolean = false,
    val chromeVisible: Boolean = true,
) {
    /** Matches that fall on the page currently on screen. */
    val visibleHits: List<SearchHit>
        get() = searchResults.filter { it.pageIndex == pageIndex }

    val activeHit: SearchHit?
        get() = searchResults.getOrNull(searchIndex)
}

private data class OpenedDocument(val displayName: String, val native: MpsPdfNative)

private data class RenderedPage(val bitmap: Bitmap, val widthPt: Float, val heightPt: Float)

/**
 * Owns the native document for one screen. Rendering and searching run on
 * [Dispatchers.IO]; the UI only ever sees immutable state snapshots.
 */
class ReaderViewModel(
    private val app: Application,
    private val documentUri: String,
) : ViewModel() {

    private val _state = MutableStateFlow(ReaderUiState())
    val state: StateFlow<ReaderUiState> = _state.asStateFlow()

    private var document: MpsPdfNative? = null
    private val documentLock = Any()
    private var renderJob: Job? = null
    private var searchJob: Job? = null
    private val pageSizes = HashMap<Int, Pair<Float, Float>>()

    init {
        openDocument()
    }

    fun retry() = openDocument()

    private fun openDocument() {
        viewModelScope.launch {
            _state.update { it.copy(loading = true, error = null) }
            val outcome = withContext(Dispatchers.IO) {
                runCatching {
                    val imported = PdfImporter.import(app, Uri.parse(documentUri))
                    val native = MpsPdfNative.open(imported.file.absolutePath)
                        ?: error(
                            MpsPdfNative.lastError().ifBlank { "Unsupported or damaged PDF" }
                        )
                    if (native.pageCount <= 0) {
                        native.close()
                        error("This document has no pages")
                    }
                    OpenedDocument(imported.displayName, native)
                }
            }
            outcome
                .onSuccess { opened ->
                    document?.close()
                    document = opened.native
                    _state.update {
                        it.copy(
                            loading = false,
                            title = opened.displayName,
                            pageCount = opened.native.pageCount,
                        )
                    }
                    showPage(0)
                }
                .onFailure { failure ->
                    _state.update {
                        it.copy(
                            loading = false,
                            error = failure.message ?: "Could not open the document",
                        )
                    }
                }
        }
    }

    fun showPage(index: Int) {
        val snapshot = _state.value
        if (snapshot.pageCount == 0) return
        val target = index.coerceIn(0, snapshot.pageCount - 1)

        _state.update { it.copy(pageIndex = target, rendering = true) }
        renderJob?.cancel()
        renderJob = viewModelScope.launch {
            val rendered = withContext(Dispatchers.IO) { renderPage(target) }
            _state.update { current ->
                when {
                    current.pageIndex != target -> current
                    rendered == null ->
                        if (current.bitmap == null) {
                            current.copy(rendering = false, error = "This page could not be rendered")
                        } else {
                            current.copy(rendering = false)
                        }

                    else -> current.copy(
                        bitmap = rendered.bitmap,
                        pageWidthPt = rendered.widthPt,
                        pageHeightPt = rendered.heightPt,
                        rendering = false,
                        error = null,
                    )
                }
            }
        }
    }

    fun nextPage() = showPage(_state.value.pageIndex + 1)

    fun previousPage() = showPage(_state.value.pageIndex - 1)

    fun setChromeVisible(visible: Boolean) {
        _state.update { it.copy(chromeVisible = visible) }
    }

    fun toggleNightMode() {
        _state.update { it.copy(nightMode = !it.nightMode) }
    }

    fun openSearch() {
        _state.update { it.copy(searchOpen = true, chromeVisible = true) }
    }

    fun closeSearch() {
        searchJob?.cancel()
        _state.update {
            it.copy(
                searchOpen = false,
                searchQuery = "",
                searchResults = emptyList(),
                searchIndex = 0,
                searching = false,
            )
        }
    }

    fun updateSearchQuery(query: String) {
        _state.update { it.copy(searchQuery = query) }
    }

    fun submitSearch() {
        val query = _state.value.searchQuery.trim()
        if (query.isEmpty()) {
            _state.update { it.copy(searchResults = emptyList(), searchIndex = 0) }
            return
        }
        searchJob?.cancel()
        searchJob = viewModelScope.launch {
            _state.update { it.copy(searching = true) }
            val hits = withContext(Dispatchers.IO) {
                synchronized(documentLock) { document?.search(query) ?: emptyList() }
            }
            _state.update { it.copy(searchResults = hits, searchIndex = 0, searching = false) }
            hits.firstOrNull()?.let { showPage(it.pageIndex) }
        }
    }

    fun nextHit() = stepHit(1)

    fun previousHit() = stepHit(-1)

    private fun stepHit(delta: Int) {
        val snapshot = _state.value
        if (snapshot.searchResults.isEmpty()) return
        val next = (snapshot.searchIndex + delta).mod(snapshot.searchResults.size)
        _state.update { it.copy(searchIndex = next) }
        showPage(snapshot.searchResults[next].pageIndex)
    }

    private fun renderPage(index: Int): RenderedPage? = synchronized(documentLock) {
        val native = document ?: return null
        val size = pageSizes[index] ?: run {
            val measured = native.pageSize(index) ?: return null
            if (measured.size < 2) return null
            Pair(measured[0], measured[1]).also { pageSizes[index] = it }
        }
        if (size.first <= 0f || size.second <= 0f) return null

        var scale = app.resources.displayMetrics.widthPixels / size.first
        scale = scale.coerceIn(MIN_SCALE, MAX_SCALE)
        val projectedPixels = size.first * size.second * scale * scale
        if (projectedPixels > MAX_PIXELS) {
            scale = sqrt(MAX_PIXELS / (size.first * size.second))
        }

        val key = "$documentUri#$index#$scale"
        BitmapCache.get(key)?.let { return RenderedPage(it, size.first, size.second) }

        val bitmap = native.renderPage(index, scale) ?: return null
        BitmapCache.put(key, bitmap)
        return RenderedPage(bitmap, size.first, size.second)
    }

    override fun onCleared() {
        renderJob?.cancel()
        searchJob?.cancel()
        // Waits for any in-flight native call to return before freeing handles.
        synchronized(documentLock) {
            document?.close()
            document = null
        }
        super.onCleared()
    }

    companion object {
        private const val MIN_SCALE = 1.5f
        private const val MAX_SCALE = 3f
        private const val MAX_PIXELS = 8_000_000f

        fun factory(app: Application, uri: String): ViewModelProvider.Factory = viewModelFactory {
            initializer { ReaderViewModel(app, uri) }
        }
    }
}
