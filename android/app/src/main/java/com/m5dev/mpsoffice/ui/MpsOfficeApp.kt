// SPDX-License-Identifier: GPL-3.0-or-later
package com.m5dev.mpsoffice.ui

import android.app.Application
import android.net.Uri
import androidx.activity.compose.BackHandler
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.platform.LocalContext
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import androidx.lifecycle.viewmodel.compose.viewModel
import com.m5dev.mpsoffice.data.RecentDocument
import com.m5dev.mpsoffice.data.RecentStore

@Composable
fun MpsOfficeApp() {
    val context = LocalContext.current
    val recentStore = remember { RecentStore(context) }
    var recents by remember { mutableStateOf(recentStore.load()) }
    var activeUri by rememberSaveable { mutableStateOf<String?>(null) }

    val currentUri = activeUri
    if (currentUri == null) {
        HomeScreen(
            recents = recents,
            onOpenDocument = { uri: Uri -> activeUri = uri.toString() },
            onOpenRecent = { document: RecentDocument -> activeUri = document.uri },
            onRemoveRecent = { document: RecentDocument ->
                recentStore.remove(document.uri)
                recents = recentStore.load()
            },
            onClearRecents = {
                recentStore.clear()
                recents = recentStore.load()
            },
        )
    } else {
        ReaderRoute(
            uri = currentUri,
            onBack = {
                activeUri = null
                recents = recentStore.load()
            },
            onDocumentOpened = { title, sizeBytes ->
                recentStore.record(
                    RecentDocument(
                        uri = currentUri,
                        displayName = title,
                        sizeBytes = sizeBytes,
                        lastOpenedMillis = System.currentTimeMillis(),
                    )
                )
                recents = recentStore.load()
            },
        )
    }
}

@Composable
private fun ReaderRoute(
    uri: String,
    onBack: () -> Unit,
    onDocumentOpened: (String, Long) -> Unit,
) {
    val application = LocalContext.current.applicationContext as Application
    val viewModel: ReaderViewModel = viewModel(
        key = uri,
        factory = ReaderViewModel.factory(application, uri),
    )
    val state by viewModel.state.collectAsStateWithLifecycle()

    LaunchedEffect(state.title, state.pageCount) {
        if (state.title.isNotEmpty() && state.pageCount > 0) {
            onDocumentOpened(state.title, 0L)
        }
    }

    BackHandler(enabled = true) {
        if (state.searchOpen) viewModel.closeSearch() else onBack()
    }

    val actions = remember(viewModel) {
        ReaderActions(
            onBack = onBack,
            onRetry = viewModel::retry,
            onPageSelected = viewModel::showPage,
            onPreviousPage = viewModel::previousPage,
            onNextPage = viewModel::nextPage,
            onToggleNightMode = viewModel::toggleNightMode,
            onChromeVisibleChange = viewModel::setChromeVisible,
            onOpenSearch = viewModel::openSearch,
            onCloseSearch = viewModel::closeSearch,
            onSearchQueryChange = viewModel::updateSearchQuery,
            onSubmitSearch = viewModel::submitSearch,
            onNextHit = viewModel::nextHit,
            onPreviousHit = viewModel::previousHit,
        )
    }

    ReaderScreen(state = state, actions = actions)
}
