// SPDX-License-Identifier: GPL-3.0-or-later
package dev.mps.office

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContent {
            MaterialTheme {
                Scaffold(topBar = { TopAppBar(title = { Text("MPS-Office") }) }) { insets ->
                    HomeScreen(Modifier.padding(insets))
                }
            }
        }
    }
}

@Composable
private fun HomeScreen(modifier: Modifier = Modifier) {
    Column(modifier.padding(16.dp)) {
        Text("Core ${CoreBridge.version()}", style = MaterialTheme.typography.titleMedium)
        Text(
            "Open a document to begin. Documents, sheets, slides and PDFs share one native engine.",
            style = MaterialTheme.typography.bodyMedium,
        )
    }
}
