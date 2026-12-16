package org.gvaconnect.companion

import android.app.Application
import android.content.Context
import android.net.Uri
import android.os.SystemClock
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import kotlinx.coroutines.*
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import org.gvaconnect.glp.Endpoint
import org.gvaconnect.glp.RemoteFiles
import org.gvaconnect.glp.Remote
import kotlinx.coroutines.channels.Channel
import org.gvaconnect.glp.Session
import java.io.InterruptedIOException
import java.util.concurrent.atomic.AtomicBoolean
import javax.net.ssl.SSLException

data class Desktop(val title: String, val pin: String, val address: String, val port: String)
data class Nearby(val address: String, val port: String)
data class Screen(
    val fingerprint: String = "",
    val trusted: List<Desktop> = emptyList(),
    val peer: Desktop? = null,
    val status: String = "Preparing the phone identity…",
    val connecting: Boolean = false,
    val fileAccess: Boolean = false,
    val remoteSupported: Boolean = false,
    val remote: Remote = Remote.NONE,
    val foregroundOnly: Boolean = false,
    val scanning: Boolean = false,
    val nearby: List<Nearby> = emptyList(),
    val sharing: Boolean = false,
    val page: RemoteFiles.Page? = null,
    val entries: List<RemoteFiles.Entry> = emptyList(),
    val busy: Boolean = false,
    val bytes: Long = 0,
    val total: Long = 0,
    val transfer: String? = null,
    val recent: String = "",
    val playback: Playback? = null
)

class ConnectModel(app: Application) : AndroidViewModel(app) {
    private val prefs = app.getSharedPreferences("desktops", Context.MODE_PRIVATE)
    private val resolver = app.contentResolver
    private var identity: Identity? = null
    private var link: Session? = null
    private var grant: FolderShare? = null
    private var cancellation: AtomicBoolean? = null
    private val state = MutableStateFlow(Screen())
    val screen = state.asStateFlow()
    private var scan: Discovery? = null
    private var deadline: Job? = null
    private data class Command(val grant: Remote, val op: String, val x: Int, val y: Int, val text: String)
    private var commands: Channel<Command>? = null

    init {
        viewModelScope.launch {
            val key = withContext(Dispatchers.IO) { runCatching { Identity.load() }.getOrNull() }
            identity = key
            state.update { it.copy(
                fingerprint = key?.fingerprint.orEmpty(), trusted = remembered(),
                status = if (key != null) "Create an invitation on your Linux desktop."
                         else "Cannot open Android Keystore. Check the device clock and security settings."
            ) }
        }
    }

    private fun remembered(): List<Desktop> = prefs.all.mapNotNull { (pin, value) ->
        val parts = (value as? String)?.split('\n') ?: return@mapNotNull null
        if (parts.size == 3) Desktop(parts[0], pin, parts[1], parts[2]) else null
    }.sortedBy { it.title }

    fun forget(item: Desktop) {
        if (link != null) return
        prefs.edit().remove(item.pin).apply()
        state.update { it.copy(trusted = remembered(), status = "Desktop forgotten") }
    }

    fun discover() {
        if (scan != null || link != null) return
        state.update { it.copy(scanning = true, nearby = emptyList(), status = "Looking for desktops…") }
        scan = Discovery(getApplication(), { address, port ->
            val item = Nearby(address.hostAddress.orEmpty(), port.toString())
            state.update { if (it.scanning) it.copy(nearby = (it.nearby + item).distinct().take(32)) else it }
        }, {
            viewModelScope.launch { stopScan("Discovery unavailable. Use an invitation or a saved desktop.") }
        })
        deadline = viewModelScope.launch { delay(10000); stopScan("Search finished. Verify every address before connecting.") }
        scan?.start()
    }

    private fun stopScan(message: String) {
        deadline?.cancel()
        scan?.stop()
        scan = null
        state.update { it.copy(scanning = false, status = message) }
    }

    fun pair(invite: String) = connect { Endpoint.pair(invite.trim()) }

    fun reconnect(item: Desktop, address: String, port: String) {
        if (item in state.value.trusted) connect { Endpoint.trusted(address.trim(), port.trim(), item.pin) }
    }

    private fun connect(endpoint: () -> Endpoint) {
        val key = identity ?: return
        if (link != null) return
        stopScan("Compare the full phone fingerprint on the desktop before approving.")
        val share = FolderShare(resolver)
        grant = share
        lateinit var connection: Session
        connection = Session(share, {
            viewModelScope.launch {
                if (link === connection && !state.value.connecting) disconnect(connection.disconnectReason())
            }
        }, { grant ->
            viewModelScope.launch {
                if (link === connection) state.update { it.copy(remote = grant,
                    status = if (grant.actions.isEmpty()) "Remote control stopped" else "Remote control enabled on Linux") }
            }
        })
        link = connection
        state.update { it.copy(connecting = true, nearby = emptyList()) }
        viewModelScope.launch {
            try {
                val desktop = withContext(Dispatchers.IO) {
                    val target = endpoint()
                    val title = connection.connect(target, arrayOf(key), "GVA Android")
                    Desktop(title, target.pin, requireNotNull(target.address.hostAddress), target.port.toString())
                }
                if (link !== connection) return@launch
                if (!connection.connected()) return@launch disconnect("Desktop disconnected")
                prefs.edit().putString(desktop.pin, "${desktop.title}\n${desktop.address}\n${desktop.port}").apply()
                state.update { it.copy(peer = desktop, connecting = false, trusted = remembered(),
                    remoteSupported = connection.supportsRemote(),
                    fileAccess = connection.supportsFiles(), status = if (connection.supportsFiles())
                        "Connected over TLS 1.3. Phone folders are private." else "Connected for heartbeats only.") }
                if (connection.supportsRemote()) startCommands(connection)
                ConnectionService.start(getApplication(), this@ConnectModel)
            } catch (e: Exception) {
                if (link === connection) disconnect(if (e is SSLException)
                    "Certificate check failed. Verify both identities and device clocks."
                    else "Could not connect. Check the local network, invitation and approval.")
            }
        }
    }

    private fun startCommands(connection: Session) {
        val queue = Channel<Command>(12)
        commands = queue
        viewModelScope.launch(Dispatchers.IO) {
            for (command in queue) {
                try {
                    connection.action(command.grant, command.op, command.x, command.y, command.text)
                } catch (_: java.io.IOException) {
                    if (!connection.connected()) break
                }
                delay(16)
            }
        }
    }

    fun control(op: String, x: Int = 0, y: Int = 0, text: String = ""): Boolean {
        val current = state.value.remote
        if (op != "stop" && op !in current.actions) return false
        val sent = commands?.trySend(Command(current, op, x, y, text))?.isSuccess == true
        if (!sent && op != "move") state.update { it.copy(status = "Remote busy. Try again.") }
        return sent
    }

    fun serviceUnavailable() {
        state.update { it.copy(foregroundOnly = true) }
    }

    fun disconnect(message: String = "Disconnected") {
        val previous = link
        val shared = grant
        link = null
        commands?.cancel()
        commands = null
        grant = null
        cancellation?.set(true)
        cancellation = null
        ConnectionService.stop(getApplication(), this)
        state.value.playback?.release()
        state.update { Screen(fingerprint = it.fingerprint, trusted = it.trusted, status = message) }
        if (previous != null) Thread({ previous.close(); shared?.revoke() }, "GLP disconnect").start()
    }

    override fun onCleared() {
        commands?.cancel()
        deadline?.cancel()
        scan?.stop()
        cancellation?.set(true)
        ConnectionService.stop(getApplication(), this)
        state.value.playback?.release()
        val previous = link
        val shared = grant
        link = null
        Thread({ previous?.close(); shared?.revoke() }, "GLP cleanup").start()
    }

    fun share(tree: Uri, stream: Boolean, peerPin: String) {
        if (state.value.peer?.pin != peerPin || state.value.sharing) return
        val shared = grant ?: return
        viewModelScope.launch {
            val ok = withContext(Dispatchers.IO) { runCatching { shared.share(tree, stream) }.isSuccess }
            if (grant !== shared) {
                withContext(Dispatchers.IO) { shared.revoke() }
            } else state.update { it.copy(sharing = ok, status = if (ok)
                "Sharing a read-only phone folder" else "This provider cannot share that folder.") }
        }
    }

    fun unshare() {
        val shared = grant ?: return
        viewModelScope.launch {
            withContext(Dispatchers.IO) { shared.revoke() }
            if (grant === shared) state.update { it.copy(sharing = false, status = "Phone sharing stopped") }
        }
    }

    private fun problem(error: Exception) = when ((error as? Session.Rejected)?.code) {
        "DENIED" -> "Permission denied. Review the desktop share."
        "NOT_SHARED" -> "Share a folder on the desktop and refresh from the root."
        "EXISTS" -> "That name already exists. Choose a different name."
        "NO_SPACE" -> "Insufficient space on the desktop."
        "INTEGRITY", "CHANGED" -> "Verification failed or the source changed."
        "UNSUPPORTED" -> "That destination cannot safely receive files."
        "BUSY" -> "The previous file is closing. Try again in a moment."
        "MISSING" -> "The item moved or was removed. Refresh the folder."
        else -> "Could not finish. Check access, available space and the connection."
    }

    fun browse(folder: String = "", next: Boolean = false) {
        val connection = link ?: return
        val previous = state.value
        if (previous.busy || previous.playback != null || !previous.fileAccess) return
        val root = if (folder.isEmpty() && !next) "" else previous.page?.root ?: return
        state.update { it.copy(busy = true, status = "Loading shared files…") }
        viewModelScope.launch {
            try {
                val page = withContext(Dispatchers.IO) { RemoteFiles(connection).list(root, folder, next) }
                if (link !== connection) return@launch
                val rows = (if (next) previous.entries + page.entries else page.entries).take(4096)
                state.update { it.copy(page = page, entries = rows, busy = false,
                    status = if (page.more && rows.size >= 4096) "Display limit reached" else "${rows.size} loaded") }
            } catch (e: Exception) {
                if (link === connection) state.update { it.copy(busy = false, status = problem(e),
                    page = null, entries = emptyList()) }
            }
        }
    }

    private fun path(page: RemoteFiles.Page, name: String) =
        if (page.path.isEmpty()) name else "${page.path}/$name"

    fun open(entry: RemoteFiles.Entry) {
        val page = state.value.page ?: return
        val connection = link ?: return
        if (entry.directory) browse(path(page, entry.name))
        else if (playable(entry.name) && !state.value.busy && state.value.playback == null) {
            val play = Playback(getApplication(), RemoteFiles(connection), page.root, path(page, entry.name))
            state.update { it.copy(playback = play,
                status = "Playing from the desktop") }
            play.start { reason ->
                if (state.value.playback === play) stopPlayback(reason)
            }
        }
    }

    fun stopPlayback(reason: String = "Playback stopped") {
        state.value.playback?.release()
        state.update { it.copy(playback = null, status = reason) }
    }

    fun cancel() { cancellation?.set(true) }

    fun transfer(upload: Uri? = null, download: RemoteFiles.Entry? = null) {
        val connection = link ?: return
        val page = state.value.page ?: return
        if (state.value.busy || state.value.playback != null) return
        val cancelled = AtomicBoolean()
        cancellation = cancelled
        val label = if (upload == null) "Downloading" else "Uploading"
        state.update { it.copy(busy = true, transfer = label, status = label, bytes = 0, total = 0) }
        viewModelScope.launch {
            var last = 0L
            val progress = RemoteFiles.Progress { done, total ->
                if (cancelled.get()) throw InterruptedIOException()
                val now = SystemClock.elapsedRealtime()
                if (now - last >= 100 || done == total) {
                    last = now
                    state.update { if (cancelled.get()) it else it.copy(bytes = done, total = total) }
                }
            }
            var name = download?.name.orEmpty()
            var successful = false
            val result = try {
                withContext(Dispatchers.IO) {
                    val files = RemoteFiles(connection)
                    if (upload != null) resolver.selectedFile(upload) { file, length, source ->
                        name = file
                        files.transfer(page.root, path(page, file), length, source, null, progress)
                    } else resolver.receiveFile(name) { output ->
                        files.transfer(page.root, path(page, name), requireNotNull(download).size, null, output, progress)
                    }
                }
                successful = true
                if (upload == null) "Verified • Downloads/GVA Connect/$name" else "Verified upload • $name"
            } catch (e: Exception) { if (cancelled.get()) "Transfer cancelled" else problem(e) }
            if (link !== connection) return@launch
            cancellation = null
            state.update { it.copy(busy = false, transfer = null, status = result, recent = result) }
            if (successful && upload != null) browse(page.path)
        }
    }
}
