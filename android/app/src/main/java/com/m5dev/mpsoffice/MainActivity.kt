// SPDX-License-Identifier: GPL-3.0-or-later
package com.m5dev.mpsoffice

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import com.m5dev.mpsoffice.ui.MpsOfficeApp
import com.m5dev.mpsoffice.ui.theme.MpsOfficeTheme

class MainActivity : ComponentActivity() {

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        setContent {
            MpsOfficeTheme {
                MpsOfficeApp()
            }
        }
    }
}
