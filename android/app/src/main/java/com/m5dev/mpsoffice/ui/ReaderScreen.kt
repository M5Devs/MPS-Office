// SPDX-License-Identifier: GPL-3.0-or-later
package com.m5dev.mpsoffice.ui

import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.slideInVertically
import androidx.compose.animation.slideOutVertically
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.gestures.detectTransformGestures
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material.icons.automirrored.filled.KeyboardArrowLeft
import androidx.compose.material.icons.automirrored.filled.KeyboardArrowRight
import androidx.compose.material.icons.filled.Close
import androidx.compose.material.icons.filled.KeyboardArrowDown
import androidx.compose.material.icons.filled.KeyboardArrowUp
import androidx.compose.material.icons.filled.Search
import androidx.compose.material3.Button
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.FilledTonalIconButton
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Slider
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextField
import androidx.compose.material3.TextFieldDefaults
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ColorFilter
import androidx.compose.ui.graphics.ColorMatrix
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.m5dev.mpsoffice.R
import com.m5dev.mpsoffice.pdf.SearchHit
import com.m5dev.mpsoffice.ui.theme.MpsIcons
import kotlinx.coroutines.delay

/** Every user gesture the reader understands, grouped for a tidy call site. */
class ReaderActions(
    val onBack: () -> Unit,
    val onRetry: () -> Unit,
    val onPageSelected: (Int) -> Unit,
    val onPreviousPage: () -> Unit,
    val onNextPage: () -> Unit,
    val onToggleNightMode: () -> Unit,
    val onChromeVisibleChange: (Boolean) -> Unit,
    val onOpenSearch: () -> Unit,
    val onCloseSearch: () -> Unit,
    val onSearchQueryChange: (String) -> Unit,
    val onSubmitSearch: () -> Unit,
    val onNextHit: () -> Unit,
    val onPreviousHit: () -> Unit,
)

@Composable
fun ReaderScreen(state: ReaderUiState, actions: ReaderActions) {
    val pageBackground =
        if (state.nightMode) Color.Black else MaterialTheme.colorScheme.surfaceContainerLowest
    val chromeAvailable = !state.loading && state.error == null

    Box(
        modifier = Modifier
            .fillMaxSize()
            .background(pageBackground),
    ) {
        when {
            state.loading -> LoadingState()
            state.error != null -> ErrorState(
                message = state.error,
                onBack = actions.onBack,
                onRetry = actions.onRetry,
            )

            else -> PageCanvas(state = state, actions = actions)
        }

        AnimatedVisibility(
            visible = state.chromeVisible && chromeAvailable && !state.searchOpen,
            enter = fadeIn() + slideInVertically { -it },
            exit = fadeOut() + slideOutVertically { -it },
            modifier = Modifier.align(Alignment.TopCenter),
        ) {
            ReaderTopBar(state = state, actions = actions)
        }

        AnimatedVisibility(
            visible = state.chromeVisible && chromeAvailable && !state.searchOpen,
            enter = fadeIn(),
            exit = fadeOut(),
            modifier = Modifier
                .align(Alignment.BottomCenter)
                .padding(bottom = 28.dp),
        ) {
            PagePill(state = state, actions = actions)
        }

        AnimatedVisibility(
            visible = state.searchOpen,
            enter = fadeIn() + slideInVertically { -it },
            exit = fadeOut() + slideOutVertically { -it },
            modifier = Modifier.align(Alignment.TopCenter),
        ) {
            SearchPanel(state = state, actions = actions)
        }
    }

    LaunchedEffect(state.chromeVisible, state.searchOpen, state.pageIndex, state.bitmap) {
        if (state.chromeVisible && !state.searchOpen && chromeAvailable) {
            delay(AUTO_HIDE_MILLIS)
            actions.onChromeVisibleChange(false)
        }
    }
}

private const val AUTO_HIDE_MILLIS = 3_500L

@Composable
private fun PageCanvas(state: ReaderUiState, actions: ReaderActions) {
    var scale by remember { mutableFloatStateOf(1f) }
    var offset by remember { mutableStateOf(Offset.Zero) }

    BoxWithConstraints(Modifier.fillMaxSize()) {
        val availableWidth = maxWidth
        val availableHeight = maxHeight
        val bitmap = state.bitmap

        Box(
            modifier = Modifier
                .fillMaxSize()
                .pointerInput(Unit) {
                    detectTransformGestures { _, pan, zoom, _ ->
                        val nextScale = (scale * zoom).coerceIn(1f, 6f)
                        val maxX = (nextScale - 1f) * size.width / 2f
                        val maxY = (nextScale - 1f) * size.height / 2f
                        scale = nextScale
                        offset = Offset(
                            x = (offset.x + pan.x).coerceIn(-maxX, maxX),
                            y = (offset.y + pan.y).coerceIn(-maxY, maxY),
                        )
                    }
                }
                .pointerInput(Unit) {
                    detectTapGestures {
                        actions.onChromeVisibleChange(!state.chromeVisible)
                    }
                },
            contentAlignment = Alignment.Center,
        ) {
            if (bitmap != null) {
                val image = remember(bitmap) { bitmap.asImageBitmap() }
                val ratio = bitmap.width.toFloat() / bitmap.height.toFloat()
                val fitWidth =
                    if (availableWidth / availableHeight > ratio) availableHeight * ratio
                    else availableWidth
                val fitHeight = fitWidth / ratio
                val nightFilter = remember(state.nightMode) {
                    if (state.nightMode) NightColorFilter else null
                }

                Box(
                    modifier = Modifier.graphicsLayer {
                        scaleX = scale
                        scaleY = scale
                        translationX = offset.x
                        translationY = offset.y
                    },
                ) {
                    Image(
                        bitmap = image,
                        contentDescription = null,
                        contentScale = ContentScale.FillBounds,
                        colorFilter = nightFilter,
                        modifier = Modifier.size(fitWidth, fitHeight),
                    )

                    if (state.visibleHits.isNotEmpty() && state.pageWidthPt > 0f) {
                        Canvas(Modifier.size(fitWidth, fitHeight)) {
                            drawHighlights(
                                hits = state.visibleHits,
                                pageWidthPt = state.pageWidthPt,
                                pageHeightPt = state.pageHeightPt,
                                active = state.activeHit,
                            )
                        }
                    }
                }
            }

            if (state.rendering) {
                LinearProgressIndicator(
                    modifier = Modifier
                        .align(Alignment.TopCenter)
                        .padding(top = 96.dp)
                        .width(88.dp)
                        .clip(CircleShape),
                )
            }
        }
    }
}

/// Inverts the page and pulls the brightness down for night reading. Applied
/// as a colour filter so toggling never re-renders or re-caches anything.
private val NightColorFilter: ColorFilter = ColorFilter.colorMatrix(
    ColorMatrix(
        floatArrayOf(
            -0.82f, 0f, 0f, 0f, 209f,
            0f, -0.82f, 0f, 0f, 209f,
            0f, 0f, -0.82f, 0f, 209f,
            0f, 0f, 0f, 1f, 0f,
        )
    )
)

private fun DrawScope.drawHighlights(
    hits: List<SearchHit>,
    pageWidthPt: Float,
    pageHeightPt: Float,
    active: SearchHit?,
) {
    val scaleX = size.width / pageWidthPt
    val scaleY = size.height / pageHeightPt
    hits.forEach { hit ->
        val topLeft = Offset(hit.left * scaleX, hit.top * scaleY)
        val bottomRight = Offset(hit.right * scaleX, hit.bottom * scaleY)
        val isActive = hit == active
        drawRect(
            color = if (isActive) Color(0xFFFFB300).copy(alpha = 0.55f)
            else Color(0xFFFFD54F).copy(alpha = 0.28f),
            topLeft = topLeft,
            size = Size(bottomRight.x - topLeft.x, bottomRight.y - topLeft.y),
        )
    }
}

@Composable
private fun ReaderTopBar(state: ReaderUiState, actions: ReaderActions) {
    Surface(
        color = MaterialTheme.colorScheme.surface.copy(alpha = 0.97f),
        tonalElevation = 2.dp,
        shadowElevation = 6.dp,
        shape = RoundedCornerShape(bottomStart = 24.dp, bottomEnd = 24.dp),
        modifier = Modifier.fillMaxWidth(),
    ) {
        Row(
            modifier = Modifier
                .statusBarsPadding()
                .padding(horizontal = 6.dp, vertical = 6.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            IconButton(onClick = actions.onBack) {
                Icon(
                    imageVector = Icons.AutoMirrored.Filled.ArrowBack,
                    contentDescription = stringResource(R.string.reader_back),
                )
            }
            Column(
                modifier = Modifier
                    .weight(1f)
                    .padding(horizontal = 6.dp),
            ) {
                Text(
                    text = state.title.ifEmpty { stringResource(R.string.app_name) },
                    style = MaterialTheme.typography.titleMedium,
                    color = MaterialTheme.colorScheme.onSurface,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
                Text(
                    text = stringResource(
                        R.string.reader_page_of,
                        state.pageIndex + 1,
                        state.pageCount,
                    ),
                    style = MaterialTheme.typography.labelSmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
            }
            IconButton(onClick = actions.onOpenSearch) {
                Icon(
                    imageVector = Icons.Filled.Search,
                    contentDescription = stringResource(R.string.reader_search),
                )
            }
            FilledTonalIconButton(onClick = actions.onToggleNightMode) {
                Icon(
                    imageVector = if (state.nightMode) MpsIcons.LightMode
                    else MpsIcons.DarkMode,
                    contentDescription = stringResource(
                        if (state.nightMode) R.string.reader_night_mode_on
                        else R.string.reader_night_mode_off,
                    ),
                )
            }
            Spacer(Modifier.width(6.dp))
        }
    }
}

@Composable
private fun PagePill(state: ReaderUiState, actions: ReaderActions) {
    Surface(
        shape = CircleShape,
        color = MaterialTheme.colorScheme.surfaceContainerHigh,
        tonalElevation = 3.dp,
        shadowElevation = 8.dp,
    ) {
        Row(
            modifier = Modifier
                .widthIn(min = 260.dp, max = 460.dp)
                .padding(start = 4.dp, end = 12.dp, top = 2.dp, bottom = 2.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            IconButton(
                onClick = actions.onPreviousPage,
                enabled = state.pageIndex > 0,
            ) {
                Icon(
                    imageVector = Icons.AutoMirrored.Filled.KeyboardArrowLeft,
                    contentDescription = stringResource(R.string.reader_previous_page),
                )
            }
            Text(
                text = stringResource(R.string.reader_page_of, state.pageIndex + 1, state.pageCount),
                style = MaterialTheme.typography.labelLarge,
                color = MaterialTheme.colorScheme.onSurface,
                textAlign = TextAlign.Center,
                modifier = Modifier.widthIn(min = 62.dp),
            )
            Slider(
                value = state.pageIndex.toFloat(),
                onValueChange = { actions.onPageSelected(it.toInt()) },
                valueRange = 0f..(state.pageCount - 1).coerceAtLeast(1).toFloat(),
                modifier = Modifier
                    .weight(1f)
                    .padding(horizontal = 8.dp),
            )
            IconButton(
                onClick = actions.onNextPage,
                enabled = state.pageIndex < state.pageCount - 1,
            ) {
                Icon(
                    imageVector = Icons.AutoMirrored.Filled.KeyboardArrowRight,
                    contentDescription = stringResource(R.string.reader_next_page),
                )
            }
        }
    }
}

@Composable
private fun SearchPanel(state: ReaderUiState, actions: ReaderActions) {
    val focusRequester = remember { FocusRequester() }
    LaunchedEffect(state.searchOpen) {
        if (state.searchOpen) {
            focusRequester.requestFocus()
        }
    }

    Surface(
        color = MaterialTheme.colorScheme.surface,
        tonalElevation = 3.dp,
        shadowElevation = 8.dp,
        shape = RoundedCornerShape(bottomStart = 24.dp, bottomEnd = 24.dp),
        modifier = Modifier.fillMaxWidth(),
    ) {
        Column(
            modifier = Modifier
                .statusBarsPadding()
                .padding(start = 6.dp, end = 6.dp, top = 4.dp, bottom = 8.dp),
        ) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                IconButton(onClick = actions.onCloseSearch) {
                    Icon(
                        imageVector = Icons.Filled.Close,
                        contentDescription = stringResource(R.string.reader_search_close),
                    )
                }
                TextField(
                    value = state.searchQuery,
                    onValueChange = actions.onSearchQueryChange,
                    modifier = Modifier
                        .weight(1f)
                        .focusRequester(focusRequester),
                    placeholder = { Text(stringResource(R.string.reader_search_hint)) },
                    singleLine = true,
                    keyboardOptions = KeyboardOptions(imeAction = ImeAction.Search),
                    keyboardActions = KeyboardActions(onSearch = { actions.onSubmitSearch() }),
                    colors = TextFieldDefaults.colors(
                        focusedContainerColor = Color.Transparent,
                        unfocusedContainerColor = Color.Transparent,
                        focusedIndicatorColor = Color.Transparent,
                        unfocusedIndicatorColor = Color.Transparent,
                    ),
                )
                IconButton(
                    onClick = actions.onPreviousHit,
                    enabled = state.searchResults.isNotEmpty(),
                ) {
                    Icon(
                        imageVector = Icons.Filled.KeyboardArrowUp,
                        contentDescription = stringResource(R.string.reader_search_prev),
                    )
                }
                IconButton(
                    onClick = actions.onNextHit,
                    enabled = state.searchResults.isNotEmpty(),
                ) {
                    Icon(
                        imageVector = Icons.Filled.KeyboardArrowDown,
                        contentDescription = stringResource(R.string.reader_search_next),
                    )
                }
            }

            val status = when {
                state.searching -> stringResource(R.string.reader_searching)
                state.searchQuery.isBlank() -> ""
                state.searchResults.isEmpty() -> stringResource(R.string.reader_no_matches)
                else -> stringResource(
                    R.string.reader_matches,
                    state.searchIndex + 1,
                    state.searchResults.size,
                )
            }
            if (status.isNotEmpty()) {
                Text(
                    text = status,
                    style = MaterialTheme.typography.labelMedium,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                    modifier = Modifier.padding(start = 56.dp, bottom = 4.dp),
                )
            }
        }
    }
}

@Composable
private fun LoadingState() {
    Column(
        modifier = Modifier.fillMaxSize(),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.Center,
    ) {
        CircularProgressIndicator()
        Spacer(Modifier.height(16.dp))
        Text(
            text = stringResource(R.string.reader_loading),
            style = MaterialTheme.typography.bodyMedium,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
        )
    }
}

@Composable
private fun ErrorState(message: String, onBack: () -> Unit, onRetry: () -> Unit) {
    Column(
        modifier = Modifier
            .fillMaxSize()
            .padding(32.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.Center,
    ) {
        Text(
            text = stringResource(R.string.reader_error_title),
            style = MaterialTheme.typography.headlineMedium,
            color = MaterialTheme.colorScheme.onSurface,
            textAlign = TextAlign.Center,
        )
        Spacer(Modifier.height(8.dp))
        Text(
            text = message,
            style = MaterialTheme.typography.bodyMedium,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
            textAlign = TextAlign.Center,
        )
        Spacer(Modifier.height(24.dp))
        Row(horizontalArrangement = Arrangement.spacedBy(12.dp)) {
            OutlinedButton(onClick = onBack) {
                Text(stringResource(R.string.reader_error_retry))
            }
            Button(onClick = onRetry) {
                Text(stringResource(R.string.reader_error_again))
            }
        }
    }
}
