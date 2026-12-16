package org.gvaconnect.companion

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.input.pointer.positionChange
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.input.KeyboardCapitalization
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.ui.unit.dp
import org.gvaconnect.glp.Remote
import kotlin.math.abs
import kotlin.math.roundToInt

@Composable
private fun Pad(model: ConnectModel) {
    val shape = RoundedCornerShape(20.dp)
    Box(Modifier.fillMaxWidth().height(230.dp)
        .background(MaterialTheme.colorScheme.surfaceContainer, shape)
        .border(1.dp, MaterialTheme.colorScheme.outlineVariant, shape)
        .semantics { contentDescription = "Laptop touchpad. Tap to click or use two fingers to scroll." }
        .pointerInput(model) {
            awaitEachGesture {
                val first = awaitFirstDown()
                var moving = false
                var scrolling = false
                var distance = Offset.Zero
                var last = first.uptimeMillis
                do {
                    val event = awaitPointerEvent()
                    val down = event.changes.filter { it.pressed }
                    if (down.size > 1 && !scrolling) {
                        scrolling = true
                        distance = Offset.Zero
                    }
                    val now = event.changes.first().uptimeMillis
                    val delta = down.fold(Offset.Zero) { total, change -> total + change.positionChange() }
                    distance += delta / (down.size.coerceAtLeast(1).toFloat() * density)
                    moving = moving || distance.getDistance() > 2f
                    if (scrolling && abs(distance.y) >= 12f && now - last >= 36) {
                        model.control(if (distance.y > 0) "scroll_up" else "scroll_down")
                        distance = Offset.Zero
                        last = now
                    } else if (!scrolling && moving && (down.isEmpty() || now - last >= 20)) {
                        val x = (distance.x * 2.4f).roundToInt().coerceIn(-512, 512)
                        val y = (distance.y * 2.4f).roundToInt().coerceIn(-512, 512)
                        if ((x != 0 || y != 0) && model.control("move", x, y)) distance = Offset.Zero
                        last = now
                    }
                    event.changes.forEach { it.consume() }
                    if (down.isEmpty() && !moving && !scrolling) {
                        model.control(if (now - first.uptimeMillis > 500) "right" else "left")
                    }
                } while (down.isNotEmpty())
            }
        }, contentAlignment = Alignment.Center) {
        Text("Move with one finger\nScroll with two fingers", color = MaterialTheme.colorScheme.onSurfaceVariant)
    }
    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        for ((op, label) in listOf("left" to "Left", "double" to "Double", "right" to "Right")) {
            OutlinedButton({ model.control(op) }, Modifier.weight(1f), contentPadding = PaddingValues(6.dp)) { Text(label) }
        }
    }
}

@Composable
private fun Actions(model: ConnectModel, granted: Set<String>, items: List<Pair<String, String>>) {
    for (row in items.filter { it.first in granted }.chunked(2)) {
        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            for ((op, label) in row) {
                OutlinedButton({ model.control(op) }, Modifier.weight(1f)) { Text(label) }
            }
        }
    }
}

@Composable
fun ColumnScope.RemotePanel(state: Screen, model: ConnectModel) = key(state.remote.id) {
    val allowed = state.remote.actions
    var keyboard by remember { mutableStateOf(false) }
    Column(Modifier.weight(1f).fillMaxWidth().verticalScroll(rememberScrollState()).padding(bottom = 18.dp),
        verticalArrangement = Arrangement.spacedBy(10.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text(state.peer?.title.orEmpty(), Modifier.weight(1f), style = MaterialTheme.typography.titleMedium)
            if (allowed.isNotEmpty()) TextButton({ model.control("stop") }) { Text("Stop control") }
        }
        if (allowed.isEmpty()) {
            Text("On Linux, open Remote Control → Control this computer. Select the controls you want and choose Allow for this session.")
            Text("The desktop owner can stop control at any time.", color = MaterialTheme.colorScheme.onSurfaceVariant)
        }
        if ("move" in allowed) Pad(model)
        if ("text" in allowed) {
            Button({ keyboard = true }, Modifier.fillMaxWidth()) { Text("Keyboard") }
            Actions(model, allowed, listOf("backspace" to "Backspace", "space" to "Space",
                "arrow_left" to "← Left", "arrow_right" to "Right →"))
        }
        if ("play_pause" in allowed || "mute" in allowed) Text("Media", style = MaterialTheme.typography.titleMedium)
        Actions(model, allowed, listOf("play_pause" to "Play / pause", "mute" to "Mute",
            "previous" to "Previous", "next" to "Next", "quieter" to "Volume −", "louder" to "Volume +",
            "dimmer" to "Dimmer", "brighter" to "Brighter"))
        if ("lock" in allowed || "suspend" in allowed || "files" in allowed || "calculator" in allowed) {
            Text("Requires confirmation on Linux", style = MaterialTheme.typography.labelLarge)
            Actions(model, allowed, listOf("files" to "File manager", "calculator" to "Calculator",
                "lock" to "Lock", "suspend" to "Suspend", "restart" to "Restart", "shutdown" to "Shut down"))
        }
    }
    if (keyboard) {
        var text by remember { mutableStateOf("") }
        AlertDialog(onDismissRequest = { keyboard = false }, title = { Text("Type on Linux") },
            text = {
                Column {
                    Text("Focus the target window on the computer. Avoid passwords and private text.")
                    OutlinedTextField(text, { if (it.length <= 256) text = it },
                        singleLine = true, label = { Text("Text to type") },
                        keyboardOptions = KeyboardOptions(capitalization = KeyboardCapitalization.None),
                        isError = text.isNotEmpty() && !Remote.validText(text),
                        supportingText = { Text("One line, up to 256 UTF-8 bytes") })
                }
            },
            confirmButton = { TextButton({ if (model.control("text", text = text)) keyboard = false },
                enabled = Remote.validText(text)) { Text("Type text") } },
            dismissButton = { TextButton({ keyboard = false }) { Text("Cancel") } })
    }
}
