package org.gvaconnect.companion

import android.content.ContentResolver
import android.content.ContentValues
import android.net.Uri
import android.os.Environment
import android.provider.MediaStore
import android.provider.OpenableColumns
import android.webkit.MimeTypeMap
import org.gvaconnect.glp.Wire
import java.io.InputStream
import java.io.OutputStream

fun ContentResolver.selectedFile(uri: Uri, send: (String, Long, InputStream) -> Unit) {
    require(uri.scheme == ContentResolver.SCHEME_CONTENT)
    val columns = arrayOf(OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE)
    val (name, size) = requireNotNull(query(uri, columns, null, null, null)).use {
        require(it.moveToFirst() && !it.isNull(0) && !it.isNull(1))
        it.getString(0) to it.getLong(1)
    }
    require(Wire.validPart(name) && size >= 0)
    requireNotNull(openInputStream(uri)).use { send(name, size, it) }
}

// A new, pending MediaStore row keeps unverified bytes out of Downloads.
// Never open an existing user-selected document for truncation.
fun ContentResolver.receiveFile(name: String, receive: (OutputStream) -> Unit) {
    require(Wire.validPart(name))
    val mime = MimeTypeMap.getSingleton().getMimeTypeFromExtension(name.substringAfterLast('.').lowercase())
    val values = ContentValues().apply {
        put(MediaStore.Downloads.DISPLAY_NAME, name)
        put(MediaStore.Downloads.MIME_TYPE, mime ?: "application/octet-stream")
        put(MediaStore.Downloads.RELATIVE_PATH, Environment.DIRECTORY_DOWNLOADS + "/GVA Connect")
        put(MediaStore.Downloads.IS_PENDING, 1)
    }
    val item = requireNotNull(insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, values))
    try {
        requireNotNull(openOutputStream(item, "w")).use(receive)
        values.clear()
        values.put(MediaStore.Downloads.IS_PENDING, 0)
        check(update(item, values, null, null) == 1)
    } catch (e: Exception) {
        runCatching { delete(item, null, null) }
        throw e
    }
}
