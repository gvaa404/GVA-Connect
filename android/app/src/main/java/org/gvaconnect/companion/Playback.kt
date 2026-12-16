package org.gvaconnect.companion

import android.content.Context
import android.net.Uri
import androidx.media3.common.C
import androidx.media3.common.MediaItem
import androidx.media3.common.PlaybackException
import androidx.media3.common.Player
import androidx.media3.common.util.UnstableApi
import androidx.media3.datasource.BaseDataSource
import androidx.media3.datasource.DataSource
import androidx.media3.datasource.DataSpec
import androidx.media3.exoplayer.ExoPlayer
import androidx.media3.exoplayer.source.ProgressiveMediaSource
import org.gvaconnect.glp.RemoteFiles
import org.gvaconnect.glp.Session
import java.io.IOException
import java.util.concurrent.atomic.AtomicBoolean

/** The model owns the player. Rotating the activity only replaces its video surface. */
@androidx.annotation.OptIn(UnstableApi::class)
class Playback(context: Context, private val files: RemoteFiles, private val root: String, val path: String) {
    private val active = AtomicBoolean(true)
    val player = ExoPlayer.Builder(context.applicationContext).build()

    fun start(failed: (String) -> Unit) {
        val factory = DataSource.Factory { GlpSource(files, root, path, active) }
        val uri = Uri.Builder().scheme("glp").authority("peer").appendPath(path.substringAfterLast('/')).build()
        player.addListener(object : Player.Listener {
            override fun onPlayerError(error: PlaybackException) {
                if (!active.get()) return
                val refusal = generateSequence<Throwable>(error) { it.cause }.filterIsInstance<Session.Rejected>().firstOrNull()
                failed(when (refusal?.code) {
                    "DENIED" -> "On Linux, share the folder with Read files and Stream media."
                    "NOT_SHARED" -> "The desktop stopped sharing. Refresh after sharing again."
                    "BUSY" -> "The previous stream is closing. Try again in a moment."
                    "MISSING", "CHANGED" -> "The file changed. Refresh the folder."
                    else -> "Playback failed. Check the media format or save a copy."
                })
            }
        })
        player.setMediaSource(ProgressiveMediaSource.Factory(factory).createMediaSource(MediaItem.fromUri(uri)))
        player.prepare()
        player.playWhenReady = true
    }

    fun release() {
        if (active.getAndSet(false)) player.release()
    }
}

/** Progressive media seeks use FILE_GET offsets. No network URL is passed to the player. */
@UnstableApi
class GlpSource(private val files: RemoteFiles, private val root: String, private val path: String,
                private val enabled: AtomicBoolean) : BaseDataSource(true) {
    private var position = 0L
    private var remaining = 0L
    private var uri: Uri? = null
    private var block = ByteArray(0)
    private var index = 0

    override fun open(dataSpec: DataSpec): Long {
        if (!enabled.get()) throw IOException("Playback stopped")
        transferInitializing(dataSpec)
        val size = files.stream(root, path)
        if (dataSpec.position > size) {
            files.cancel()
            throw IOException("Invalid media offset")
        }
        position = dataSpec.position
        remaining = size - position
        if (dataSpec.length != C.LENGTH_UNSET.toLong()) remaining = minOf(remaining, dataSpec.length)
        uri = dataSpec.uri
        transferStarted(dataSpec)
        return remaining
    }
    override fun read(buffer: ByteArray, offset: Int, length: Int): Int {
        if (length == 0) return 0
        if (!enabled.get() || remaining <= 0) return C.RESULT_END_OF_INPUT
        if (index == block.size) {
            block = files.block(position)
            index = 0
        }
        val count = minOf(length, block.size - index, minOf(Int.MAX_VALUE.toLong(), remaining).toInt())
        block.copyInto(buffer, offset, index, index + count)
        index += count
        position += count
        remaining -= count
        bytesTransferred(count)
        return count
    }

    override fun getUri(): Uri? = uri
    override fun close() {
        if (uri == null) return
        uri = null
        block = ByteArray(0)
        index = 0
        files.cancel()
        transferEnded()
    }
}
