package org.gvaconnect.companion

import android.content.ContentResolver
import android.database.Cursor
import android.net.Uri
import android.os.ParcelFileDescriptor
import android.provider.DocumentsContract
import android.provider.DocumentsContract.Document
import org.gvaconnect.glp.Session
import org.gvaconnect.glp.Wire
import org.gvaconnect.glp.Wire.Packet
import org.json.JSONArray
import org.json.JSONObject
import java.io.Closeable
import java.nio.ByteBuffer
import java.security.MessageDigest
import java.util.concurrent.atomic.AtomicReference

/** Session-only, read-only SAF grant. The provider, not the remote peer, supplies document IDs. */
class FolderShare(private val resolver: ContentResolver) : Session.Handler {
    private val active = AtomicReference<Grant?>()

    fun share(tree: Uri, allowStreaming: Boolean) {
        require(tree.scheme == ContentResolver.SCHEME_CONTENT && DocumentsContract.isTreeUri(tree))
        val grant = Grant(tree, allowStreaming)
        grant.children(grant.base).close()
        active.getAndSet(grant)?.close()
    }

    fun revoke() { active.getAndSet(null)?.close() }

    override fun serve(request: Packet): Packet {
        val grant = active.get() ?: throw Session.Rejected("NOT_SHARED")
        val response = synchronized(grant) {
            if (active.get() !== grant) throw Session.Rejected("DENIED")
            try { grant.answer(request) }
            catch (e: Exception) {
                // Reject unrelated operations without dropping the active stream.
                if (request.type == "FILE_GET" || request.type == "FILE_FINISH") grant.closeFile()
                if (e is Session.Rejected) throw e
                throw Session.Rejected("IO")
            }
        }
        if (active.get() !== grant) throw Session.Rejected("DENIED")
        return response
    }

    private inner class Grant(val tree: Uri, val streaming: Boolean) : Closeable {
        val base: String = DocumentsContract.getTreeDocumentId(tree)
        val id = Session.randomId()
        var listing: Cursor? = null
        var listed = ""
        var source: ParcelFileDescriptor.AutoCloseInputStream? = null
        var length = 0L
        var offset = 0L
        var seeking = false
        val hash = MessageDigest.getInstance("SHA-256")

        fun children(parent: String): Cursor {
            val query = DocumentsContract.buildChildDocumentsUriUsingTree(tree, parent)
            val columns = arrayOf(Document.COLUMN_DOCUMENT_ID, Document.COLUMN_DISPLAY_NAME,
                Document.COLUMN_MIME_TYPE, Document.COLUMN_SIZE, Document.COLUMN_LAST_MODIFIED)
            return resolver.query(query, columns, null, null, null) ?: throw Session.Rejected("IO")
        }

        // Walk the granted tree by immediate children. Never treat a path as a URI or document ID.
        fun resolve(path: String, folder: Boolean): String {
            Wire.path(path, folder)
            if (path.isEmpty()) return base
            var parent = base
            val parts = path.split('/')
            parts.forEachIndexed { index, part ->
                var child: String? = null
                children(parent).use { cursor ->
                    while (cursor.moveToNext()) {
                        if (active.get() !== this) throw Session.Rejected("DENIED")
                        if (cursor.getString(1) != part) continue
                        val directory = cursor.getString(2) == Document.MIME_TYPE_DIR
                        if (child != null || directory != (folder || index != parts.lastIndex))
                            throw Session.Rejected("PATH")
                        child = cursor.getString(0)
                        if (!directory) {
                            if (cursor.isNull(3) || cursor.getLong(3) < 0) throw Session.Rejected("UNSUPPORTED")
                            length = cursor.getLong(3)
                        }
                    }
                }
                parent = child ?: throw Session.Rejected("MISSING")
            }
            return parent
        }

        fun page(p: JSONObject): JSONObject {
            val path = Wire.text(p, "path")
            val root = Wire.text(p, "root")
            Wire.check(p.length() == 3 && p.opt("next") is Boolean)
            val next = p.getBoolean("next")
            if (root != id && (root.isNotEmpty() || path.isNotEmpty() || next)) throw Session.Rejected("NOT_SHARED")
            if (!next) {
                listing?.close()
                listing = null
                listing = children(resolve(path, true))
                listed = path
            }
            val cursor = listing ?: throw Session.Rejected("INVALID")
            Wire.check(path == listed)
            val entries = JSONArray()
            var scanned = 0
            while (entries.length() < 64 && scanned++ < 512) {
                if (!cursor.moveToNext()) {
                    cursor.close()
                    listing = null
                    break
                }
                val name = cursor.getString(1) ?: continue
                if (!Wire.validPart(name)) continue
                val directory = cursor.getString(2) == Document.MIME_TYPE_DIR
                if (!directory && (cursor.isNull(3) || cursor.getLong(3) < 0)) continue
                val size = if (directory) 0L else cursor.getLong(3)
                entries.put(Wire.json("name", name, "directory", directory, "size", size.toString(),
                    "modified", (cursor.getLong(4) / 1000).toString()))
            }
            val access = Wire.json("read", true, "stream", streaming, "write", false, "delete", false)
            return Wire.json("root", id, "entries", entries, "more", listing != null, "access", access)
        }

        fun answer(request: Packet): Packet {
            val p = request.body
            fun reply(value: JSONObject) = Packet("FILE_OK", request.id, value, null)
            when (request.type) {
                "FILE_LIST" -> return reply(page(p))
                "FILE_OPEN" -> {
                    if (source != null) throw Session.Rejected("BUSY")
                    if (Wire.text(p, "root") != id) throw Session.Rejected("NOT_SHARED")
                    val mode = Wire.text(p, "mode")
                    val path = Wire.text(p, "path")
                    if (mode != "read" && !(mode == "stream" && streaming && playable(path)))
                        throw Session.Rejected("DENIED")
                    Wire.check(p.length() == 4 && Wire.number(p,"size") == 0L)
                    val uri = DocumentsContract.buildDocumentUriUsingTree(tree, resolve(path, false))
                    val descriptor = resolver.openFileDescriptor(uri, "r") ?: throw Session.Rejected("IO")
                    source = ParcelFileDescriptor.AutoCloseInputStream(descriptor)
                    seeking = mode == "stream"
                    offset = 0
                    hash.reset()
                    return reply(Wire.json("size", length.toString()))
                }
                "FILE_GET" -> {
                    val input = source ?: throw Session.Rejected("INVALID")
                    val at = Wire.number(p, "offset")
                    Wire.check(p.length() == 1 && at < length && (seeking || at == offset))
                    val buffer = ByteArray(minOf(length - at, Wire.BLOCK.toLong()).toInt())
                    val count = if (seeking) {
                        try { input.channel.read(ByteBuffer.wrap(buffer), at) }
                        catch (e: java.io.IOException) { throw Session.Rejected("UNSUPPORTED") }
                    } else input.read(buffer)
                    if (count <= 0) throw Session.Rejected("CHANGED")
                    if (!seeking) hash.update(buffer, 0, count)
                    offset = at + count
                    return Packet("FILE_BLOCK", request.id, Wire.json("offset", at.toString()), buffer.copyOf(count))
                }
                "FILE_FINISH" -> {
                    Wire.check(source != null && p.length() == 0 && !seeking && offset == length)
                    closeFile()
                    return reply(Wire.json("sha256", Session.hex(hash.digest())))
                }
                "FILE_CANCEL" -> {
                    Wire.check(p.length() == 0)
                    closeFile()
                    return reply(Wire.json())
                }
                else -> throw Session.Rejected("DENIED")
            }
        }

        fun closeFile() {
            runCatching { source?.close() }
            source = null
        }
        @Synchronized override fun close() {
            closeFile()
            runCatching { listing?.close() }
            listing = null
        }
    }
}

fun playable(path: String) = path.substringAfterLast('.').lowercase() in
    setOf("mp4", "mkv", "webm", "mp3", "wav", "flac", "m4a", "ogg", "mov", "avi")
