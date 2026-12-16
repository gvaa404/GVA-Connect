package org.gvaconnect.companion

import android.net.Uri
import android.os.Bundle
import android.text.format.Formatter
import android.view.WindowManager
import androidx.activity.ComponentActivity
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.activity.viewModels
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.text.input.PasswordVisualTransformation
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.viewinterop.AndroidView
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import androidx.media3.common.MediaItem
import androidx.media3.common.PlaybackException
import androidx.media3.common.Player
import androidx.media3.common.util.UnstableApi
import androidx.media3.datasource.DataSource
import androidx.media3.exoplayer.ExoPlayer
import androidx.media3.exoplayer.source.ProgressiveMediaSource
import androidx.media3.ui.PlayerView
import com.journeyapps.barcodescanner.ScanContract
import com.journeyapps.barcodescanner.ScanOptions

private val colors = darkColorScheme(
    background = Color(0xFF12151B), surface = Color(0xFF191E26),
    surfaceContainer = Color(0xFF1A1F28), primary = Color(0xFF8BBAFF),
    onPrimary = Color(0xFF062961), primaryContainer = Color(0xFF223B62),
    secondaryContainer = Color(0xFF223B62), onSecondaryContainer = Color(0xFFE4EFFF)
)

class MainActivity : ComponentActivity() {
    private val model by viewModels<ConnectModel>()
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        window.addFlags(WindowManager.LayoutParams.FLAG_SECURE)
        setContent {
            MaterialTheme(colorScheme = colors) { CompanionApp(model) }
        }
    }
    override fun onStop() {
        if (!isChangingConfigurations && model.screen.value.playback != null) model.stopPlayback()
        super.onStop()
    }
}

@Composable
private fun CompanionApp(model: ConnectModel) {
    val state by model.screen.collectAsStateWithLifecycle()
    var tab by rememberSaveable { mutableIntStateOf(0) }
    LaunchedEffect(state.peer) { if (state.peer == null) tab = 0 }
    Scaffold(
        bottomBar = {
            if (state.fileAccess && state.playback == null) NavigationBar {
                listOf("Home", "Files", "Transfers").forEachIndexed { index, title ->
                    NavigationBarItem(tab == index, { tab = index },
                        icon = { Text(listOf("⌂", "▤", "⇅")[index], style = MaterialTheme.typography.titleLarge) },
                        label = { Text(title) })
                }
            }
        }
    ) { padding ->
        Column(Modifier.fillMaxSize().padding(padding).imePadding().padding(horizontal = 20.dp),
            verticalArrangement = Arrangement.spacedBy(12.dp)) {
            Row(Modifier.fillMaxWidth().heightIn(min = 56.dp), verticalAlignment = Alignment.CenterVertically) {
                Text("GVA CONNECT", style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.Bold,
                    modifier = Modifier.weight(1f))
                if (state.peer != null || state.connecting)
                    TextButton(onClick = { model.disconnect() }) { Text(if (state.connecting) "Cancel" else "Disconnect") }
            }
            Text(state.status, color = MaterialTheme.colorScheme.primary, style = MaterialTheme.typography.bodyMedium,
                maxLines = 3, overflow = TextOverflow.Ellipsis)
            if (state.sharing) {
                OutlinedButton(onClick = model::unshare, modifier = Modifier.fillMaxWidth()) {
                    Text("Stop sharing phone folder")
                }
            }
            val playback = state.playback
            when {
                playback != null -> Media(playback, model)
                state.peer == null -> Pairing(state, model)
                tab == 1 -> Browser(state, model) { tab = 2 }
                tab == 2 -> Transfers(state, model)
                else -> Home(state, model) { tab = 1; model.browse() }
            }
        }
    }
}

@Composable
private fun ColumnScope.Scroll(content: @Composable ColumnScope.() -> Unit) {
    Column(Modifier.weight(1f).fillMaxWidth().verticalScroll(rememberScrollState()).padding(bottom = 24.dp),
        verticalArrangement = Arrangement.spacedBy(14.dp), content = content)
}

@Composable
private fun Fingerprint(title: String, pin: String) {
    Text(title, style = MaterialTheme.typography.labelLarge)
    Text(pin.chunked(4).joinToString(" "), fontFamily = FontFamily.Monospace,
        style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
}

@Composable
private fun ColumnScope.Pairing(state: Screen, model: ConnectModel) = Scroll {
    var invitation by remember { mutableStateOf("") }
    val scan = rememberLauncherForActivityResult(ScanContract()) { result ->
        result.contents?.let { model.pair(it) }
    }
    if (state.fingerprint.isNotEmpty()) Fingerprint("Phone fingerprint", state.fingerprint)
    if (state.connecting) {
        LinearProgressIndicator(Modifier.fillMaxWidth())
        Text("Waiting for the desktop…")
        return@Scroll
    }
    if (state.fingerprint.isEmpty()) return@Scroll
    Button(modifier = Modifier.fillMaxWidth(), onClick = {
        invitation = ""
        scan.launch(ScanOptions().setDesiredBarcodeFormats(ScanOptions.QR_CODE)
            .setBeepEnabled(false).setPrompt("Scan the private GVA CONNECT invitation"))
    }) { Text("Scan desktop QR code") }
    OutlinedTextField(invitation, { if (it.length <= 240) invitation = it }, Modifier.fillMaxWidth(),
        label = { Text("Private invitation") }, singleLine = true, visualTransformation = PasswordVisualTransformation(),
        keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Password))
    OutlinedButton(onClick = { model.pair(invitation); invitation = "" },
        enabled = invitation.isNotBlank(), modifier = Modifier.fillMaxWidth()) { Text("Pair with invitation") }
    HorizontalDivider()
    Text("Saved desktops", style = MaterialTheme.typography.titleMedium)
    if (state.trusted.isEmpty()) Text("After pairing, your desktop will appear here.")
    OutlinedButton(onClick = model::discover, enabled = !state.scanning) {
        Text(if (state.scanning) "Searching…" else "Find local desktops")
    }
    state.nearby.forEach { Text("Unverified • ${it.address}   ${it.port}") }
    state.trusted.forEach { desktop ->
        key(desktop.pin) {
            var address by remember { mutableStateOf(desktop.address) }
            var port by remember { mutableStateOf(desktop.port) }
            var forget by remember { mutableStateOf(false) }
            Text(desktop.title, style = MaterialTheme.typography.titleMedium)
            Fingerprint("Desktop fingerprint", desktop.pin)
            Text("Choose Listen for peer on your desktop, then check its address.")
            state.nearby.forEach { item ->
                TextButton(onClick = { address = item.address; port = item.port }) { Text("Use ${item.address}") }
            }
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                OutlinedTextField(address, { address = it.take(39) }, Modifier.weight(2f), singleLine = true,
                    label = { Text("Address") })
                OutlinedTextField(port, { port = it.take(5) }, Modifier.weight(1f), singleLine = true,
                    label = { Text("Port") }, keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Number))
            }
            Row {
                Button(onClick = { model.reconnect(desktop, address, port) }) { Text("Reconnect") }
                TextButton(onClick = { forget = true }) { Text("Forget") }
            }
            if (forget) AlertDialog(onDismissRequest = { forget = false },
                title = { Text("Forget ${desktop.title}?") },
                text = { Text("You will need a new invitation to pair again.") },
                confirmButton = { TextButton(onClick = { model.forget(desktop) }) { Text("Forget") } },
                dismissButton = { TextButton(onClick = { forget = false }) { Text("Cancel") } })
        }
    }
}

@Composable
private fun ColumnScope.Home(state: Screen, model: ConnectModel, browse: () -> Unit) = Scroll {
    val peer = state.peer ?: return@Scroll
    var chosen by remember { mutableStateOf<Uri?>(null) }
    var stream by remember { mutableStateOf(false) }
    val select = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocumentTree()) { chosen = it }
    Text(peer.title, style = MaterialTheme.typography.headlineSmall)
    Text("TLS 1.3   •   ${peer.address}")
    Fingerprint("Desktop fingerprint", peer.pin)
    if (!state.fileAccess) return@Scroll
    Button(onClick = browse, modifier = Modifier.fillMaxWidth(), enabled = !state.busy) { Text("Browse desktop files") }
    HorizontalDivider()
    Text("Phone storage", style = MaterialTheme.typography.titleMedium)
    Text("Only the folder you approve is shared. The desktop can browse and copy its visible files.")
    if (!state.sharing) OutlinedButton(onClick = { select.launch(null) }, modifier = Modifier.fillMaxWidth()) {
        Text("Choose a folder to share")
    }
    val folder = chosen
    if (folder != null) AlertDialog(onDismissRequest = { chosen = null },
        title = { Text("Share with ${peer.title}?") },
        text = {
            Column {
                Text("Allow read-only access to ${folder.lastPathSegment} and its visible subfolders for this connection.")
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Checkbox(stream, { stream = it })
                    Text("Allow media streaming")
                }
            }
        },
        confirmButton = { TextButton(onClick = { model.share(folder, stream, peer.pin); chosen = null }) { Text("Share folder") } },
        dismissButton = { TextButton(onClick = { chosen = null }) { Text("Cancel") } })
}

@Composable
private fun ColumnScope.Browser(state: Screen, model: ConnectModel, showTransfer: () -> Unit) {
    val page = state.page
    val upload = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri != null) { model.transfer(upload = uri); showTransfer() }
    }
    val current = page?.path.orEmpty()
    Text("Desktop / $current", maxLines = 2, overflow = TextOverflow.Ellipsis,
        style = MaterialTheme.typography.titleMedium)
    Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
        if (current.isNotEmpty()) TextButton(enabled = !state.busy,
            onClick = { model.browse(current.substringBeforeLast('/', "")) }) { Text("Up") }
        OutlinedButton(enabled = !state.busy, onClick = { model.browse(current) }) { Text("Refresh") }
        Button(enabled = !state.busy && page != null, onClick = { upload.launch(arrayOf("*/*")) }) { Text("Upload") }
    }
    if (state.busy) LinearProgressIndicator(Modifier.fillMaxWidth())
    if (page == null && !state.busy) Text("On the desktop, go to Files → Connected device → Share folder, then refresh here.")
    LazyColumn(Modifier.weight(1f)) {
        items(state.entries) { entry ->
            Row(Modifier.fillMaxWidth().padding(vertical = 6.dp), verticalAlignment = Alignment.CenterVertically) {
                Column(Modifier.weight(1f)) {
                    Text(entry.name, maxLines = 2, overflow = TextOverflow.Ellipsis)
                    Text(if (entry.directory) "Folder" else Formatter.formatFileSize(LocalContext.current, entry.size),
                        color = MaterialTheme.colorScheme.onSurfaceVariant, style = MaterialTheme.typography.bodySmall)
                }
                if (entry.directory || playable(entry.name)) TextButton(enabled = !state.busy, onClick = { model.open(entry) }) {
                    Text(if (entry.directory) "Open" else "Play")
                }
                if (!entry.directory) TextButton(enabled = !state.busy,
                    onClick = { model.transfer(download = entry); showTransfer() }) { Text("Save") }
            }
            HorizontalDivider()
        }
        if (page?.more == true && state.entries.size < 4096) item {
            TextButton(enabled = !state.busy, onClick = { model.browse(current, true) }) { Text("Load more") }
        }
    }
}

@Composable
private fun ColumnScope.Transfers(state: Screen, model: ConnectModel) = Scroll {
    Text("Transfers", style = MaterialTheme.typography.headlineSmall)
    if (state.transfer != null) {
        val context = LocalContext.current
        LinearProgressIndicator(progress = { if (state.total == 0L) 0f else state.bytes.toFloat() / state.total },
            modifier = Modifier.fillMaxWidth())
        Text("${Formatter.formatFileSize(context, state.bytes)} of ${Formatter.formatFileSize(context, state.total)}")
        OutlinedButton(onClick = model::cancel) { Text("Cancel transfer") }
    }
    Text(state.recent.ifBlank { if (state.transfer == null) "No transfers in this session." else "Verifying with SHA-256 on completion." })
}

@androidx.annotation.OptIn(UnstableApi::class)
@Composable
private fun ColumnScope.Media(play: Playback, model: ConnectModel) {
    val context = LocalContext.current
    val player = remember(play) { ExoPlayer.Builder(context).build() }
    DisposableEffect(player) {
        val data = DataSource.Factory { GlpSource(play.files, play.root, play.path, play.active) }
        val item = MediaItem.fromUri(Uri.Builder().scheme("glp").authority("peer").appendPath(play.path.substringAfterLast('/')).build())
        player.addListener(object : Player.Listener {
            override fun onPlayerError(error: PlaybackException) {
                model.stopPlayback("Playback failed. Check read and stream permissions and the media format.")
            }
        })
        player.setMediaSource(ProgressiveMediaSource.Factory(data).createMediaSource(item))
        player.prepare()
        player.playWhenReady = true
        onDispose { player.release() }
    }
    Text(play.path.substringAfterLast('/'), maxLines = 2)
    AndroidView(factory = { PlayerView(it).apply { this.player = player } }, modifier = Modifier.fillMaxWidth().weight(1f))
    Button(modifier = Modifier.fillMaxWidth(), onClick = { model.stopPlayback() }) { Text("Stop playback") }
}
