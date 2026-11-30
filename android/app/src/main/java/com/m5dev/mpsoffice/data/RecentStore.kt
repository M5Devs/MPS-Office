// SPDX-License-Identifier: GPL-3.0-or-later
package com.m5dev.mpsoffice.data

import android.content.Context
import org.json.JSONArray
import org.json.JSONObject

data class RecentDocument(
    val uri: String,
    val displayName: String,
    val sizeBytes: Long,
    val lastOpenedMillis: Long,
)

/** Persists the small list of recently opened documents. */
class RecentStore(context: Context) {

    private val preferences =
        context.applicationContext.getSharedPreferences(PREFERENCES, Context.MODE_PRIVATE)

    fun load(): List<RecentDocument> {
        val raw = preferences.getString(KEY_DOCUMENTS, null) ?: return emptyList()
        return runCatching {
            val array = JSONArray(raw)
            (0 until array.length()).mapNotNull { index ->
                val item = array.optJSONObject(index) ?: return@mapNotNull null
                val uri = item.optString("uri")
                if (uri.isEmpty()) {
                    null
                } else {
                    RecentDocument(
                        uri = uri,
                        displayName = item.optString("name"),
                        sizeBytes = item.optLong("size"),
                        lastOpenedMillis = item.optLong("opened"),
                    )
                }
            }
        }.getOrDefault(emptyList())
    }

    fun record(document: RecentDocument) {
        val updated = (listOf(document) + load().filterNot { it.uri == document.uri })
            .take(MAX_ENTRIES)
        persist(updated)
    }

    fun remove(uri: String) {
        persist(load().filterNot { it.uri == uri })
    }

    fun clear() {
        persist(emptyList())
    }

    private fun persist(documents: List<RecentDocument>) {
        val array = JSONArray()
        documents.forEach { document ->
            array.put(
                JSONObject().apply {
                    put("uri", document.uri)
                    put("name", document.displayName)
                    put("size", document.sizeBytes)
                    put("opened", document.lastOpenedMillis)
                }
            )
        }
        preferences.edit().putString(KEY_DOCUMENTS, array.toString()).apply()
    }

    private companion object {
        const val PREFERENCES = "mps_office_recents"
        const val KEY_DOCUMENTS = "documents"
        const val MAX_ENTRIES = 12
    }
}
