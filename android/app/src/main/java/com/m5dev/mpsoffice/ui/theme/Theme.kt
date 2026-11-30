// SPDX-License-Identifier: GPL-3.0-or-later
package com.m5dev.mpsoffice.ui.theme

import android.os.Build
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.dynamicDarkColorScheme
import androidx.compose.material3.dynamicLightColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext

private val LightColors = lightColorScheme(
    primary = InkBlue,
    onPrimary = Color.White,
    primaryContainer = InkBlueContainer,
    onPrimaryContainer = InkBlueContainerDark,
    secondary = Slate,
    onSecondary = Color.White,
    secondaryContainer = SlateContainer,
    onSecondaryContainer = InkMuted,
    tertiary = Teal,
    onTertiary = Color.White,
    background = Paper,
    onBackground = Ink,
    surface = Paper,
    onSurface = Ink,
    surfaceVariant = PaperDim,
    onSurfaceVariant = InkMuted,
    surfaceContainerLowest = Color.White,
    surfaceContainerLow = Paper,
    surfaceContainer = PaperDim,
    surfaceContainerHigh = SlateContainer,
    surfaceContainerHighest = InkBlueContainer,
    outline = LightOutline,
    outlineVariant = SlateContainer,
)

private val DarkColors = darkColorScheme(
    primary = InkBlueDark,
    onPrimary = InkBlueContainerDark,
    primaryContainer = InkBlueContainerDark,
    onPrimaryContainer = InkBlueContainer,
    secondary = SlateDark,
    onSecondary = NightSurface,
    secondaryContainer = SlateContainerDark,
    onSecondaryContainer = SlateDark,
    tertiary = TealDark,
    onTertiary = NightSurface,
    background = NightSurface,
    onBackground = Paper,
    surface = NightSurface,
    onSurface = Paper,
    surfaceVariant = NightSurfaceHigh,
    onSurfaceVariant = SlateDark,
    surfaceContainerLowest = NightSurface,
    surfaceContainerLow = NightSurfaceHigh,
    surfaceContainer = NightSurfaceHigh,
    surfaceContainerHigh = NightSurfaceHighest,
    surfaceContainerHighest = NightSurfaceHighest,
    outline = NightOutline,
    outlineVariant = NightSurfaceHighest,
)

@Composable
fun MpsOfficeTheme(
    darkTheme: Boolean = isSystemInDarkTheme(),
    dynamicColor: Boolean = true,
    content: @Composable () -> Unit,
) {
    val context = LocalContext.current
    val colorScheme = when {
        dynamicColor && Build.VERSION.SDK_INT >= Build.VERSION_CODES.S ->
            if (darkTheme) dynamicDarkColorScheme(context) else dynamicLightColorScheme(context)

        darkTheme -> DarkColors
        else -> LightColors
    }

    MaterialTheme(
        colorScheme = colorScheme,
        typography = MpsTypography,
        content = content,
    )
}
