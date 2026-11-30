// SPDX-License-Identifier: GPL-3.0-or-later
package com.m5dev.mpsoffice.data

import android.content.Context
import android.net.Uri
import android.provider.OpenableColumns
import java.io.File

data class ImportedDocument(
    val file: File,
    val displayName: String,
    val sizeBytes: Long,
)

/**
 * Copies a SAF document into the app cache so the native reader can open it by
 * path. Streaming the copy keeps memory flat for large files, unlike reading
 * the whole document into a byte array.
 */
object PdfImporter {

    private const val MAX_BYTES = 512L * 1024 * 1024
    private const val BUFFER_BYTES = 64 * 1024

    fun import(context: Context, uri: Uri): ImportedDocument {
        val resolver = context.contentResolver
        var displayName = "document.pdf"
        var sizeBytes = -1L

        resolver.query(
            uri,
            arrayOf(OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE),
            null,
            null,
            null,
        )?.use { cursor ->
            if (cursor.moveToFirst()) {
                val nameColumn = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME)
                if (nameColumn >= 0) {
                    cursor.getString(nameColumn)
                        ?.takeIf { it.isNotBlank() }
                        ?.let { displayName = it }
                }
                val sizeColumn = cursor.getColumnIndex(OpenableColumns.SIZE)
                if (sizeColumn >= 0 && !cursor.isNull(sizeColumn)) {
                    sizeBytes = cursor.getLong(sizeColumn)
                }
            }
        }

        val importsDir = File(context.cacheDir, "imports").apply { mkdirs() }
        // Prefix with a URI-derived tag: two documents can share a display name.
        val tag = uri.toString().hashCode().toUInt().toString(16)
        val target = File(importsDir, "$tag-${sanitize(displayName)}")

        val stream = resolver.openInputStream(uri)
            ?: error("The selected file could not be read")
        stream.use { input ->
            target.outputStream().use { output ->
                val buffer = ByteArray(BUFFER_BYTES)
                var copied = 0L
                while (true) {
                    val read = input.read(buffer)
                    if (read <= 0) break
                    copied += read
                    require(copied <= MAX_BYTES) { "The selected file is too large to open" }
                    output.write(buffer, 0, read)
                }
                if (sizeBytes <= 0L) sizeBytes = copied
            }
        }

        return ImportedDocument(target, displayName, sizeBytes)
    }

    private fun sanitize(name: String): String {
        val cleaned = name.replace(Regex("[^A-Za-z0-9._-]"), "_").trim('_')
        val candidate = cleaned.ifEmpty { "document.pdf" }
        return if (candidate.lowercase().endsWith(".pdf")) candidate else "$candidate.pdf"
    }
}
