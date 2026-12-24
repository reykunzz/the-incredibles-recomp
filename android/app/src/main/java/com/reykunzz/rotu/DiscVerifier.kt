package com.reykunzz.rotu

import android.content.Context
import android.net.Uri
import java.security.MessageDigest

object DiscVerifier {
    val KNOWN_MAIN_DOL_SHA1 = mapOf(
        "ef1087df2c1f04bf820b975483adf0d0d3f4d8bf" to "USA (GIQE78)",
        "a1d7029b04a15ebf664d63f0867e33bc2f69c1dd" to "Europe (EU)",
        "41dbc7d9a374eee68b78f9c9fb7880ca9e6cdb3a" to "Japan (JP)"
    )

    fun computeSha1(context: Context, uri: Uri): String? {
        return try {
            val digest = MessageDigest.getInstance("SHA-1")
            context.contentResolver.openInputStream(uri)?.use { stream ->
                val buffer = ByteArray(1024 * 64)
                var read: Int
                while (stream.read(buffer).also { read = it } != -1) {
                    digest.update(buffer, 0, read)
                }
            } ?: return null
            digest.digest().joinToString("") { "%02x".format(it) }
        } catch (e: Exception) {
            null
        }
    }

    fun identifyMainDol(sha1: String?): String? = sha1?.let { KNOWN_MAIN_DOL_SHA1[it.lowercase()] }
}
