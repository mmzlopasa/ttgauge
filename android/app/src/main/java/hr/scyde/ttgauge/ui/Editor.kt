package hr.scyde.ttgauge.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.ArrowBack
import androidx.compose.material.icons.filled.AutoAwesome
import androidx.compose.material.icons.filled.BatteryFull
import androidx.compose.material.icons.filled.Bolt
import androidx.compose.material.icons.filled.Compress
import androidx.compose.material.icons.filled.DirectionsCar
import androidx.compose.material.icons.filled.EmojiEvents
import androidx.compose.material.icons.filled.Equalizer
import androidx.compose.material.icons.filled.Flag
import androidx.compose.material.icons.filled.LocalFireDepartment
import androidx.compose.material.icons.filled.LocalGasStation
import androidx.compose.material.icons.filled.MyLocation
import androidx.compose.material.icons.filled.OilBarrel
import androidx.compose.material.icons.filled.ShowChart
import androidx.compose.material.icons.filled.Speed
import androidx.compose.material.icons.filled.Thermostat
import androidx.compose.material.icons.filled.Timer
import androidx.compose.material.icons.filled.Tune
import androidx.compose.material.icons.filled.WaterDrop
import androidx.compose.material.icons.filled.Waves
import androidx.compose.material.icons.filled.Air
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.OutlinedTextFieldDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import hr.scyde.ttgauge.LiveData
import hr.scyde.ttgauge.MainViewModel
import hr.scyde.ttgauge.SOURCES
import hr.scyde.ttgauge.ScreenDef
import hr.scyde.ttgauge.TEMPLATES
import hr.scyde.ttgauge.Widget
import hr.scyde.ttgauge.sourceOf
import hr.scyde.ttgauge.valueOf
import kotlinx.coroutines.launch
import java.util.Locale

/** Ikone redom kao na zaslonu (ICON_NAMES). */
val ICON_VECTORS: List<ImageVector> = listOf(
    Icons.Filled.DirectionsCar, Icons.Filled.Thermostat, Icons.Filled.OilBarrel, Icons.Filled.WaterDrop,
    Icons.Filled.Bolt, Icons.Filled.Speed, Icons.Filled.Flag, Icons.Filled.EmojiEvents, Icons.Filled.Air,
    Icons.Filled.BatteryFull, Icons.Filled.LocalFireDepartment, Icons.Filled.ShowChart, Icons.Filled.Timer,
    Icons.Filled.MyLocation, Icons.Filled.LocalGasStation, Icons.Filled.Equalizer, Icons.Filled.Compress,
    Icons.Filled.Tune, Icons.Filled.Waves,
)

private fun fmt(v: Float?, dec: Int): String =
    if (v == null) "--" else String.format(Locale.US, "%.${dec.coerceIn(0, 3)}f", v)

private fun fmtWidget(d: LiveData, w: Widget): String {
    val v = d.valueOf(w.src)
    if (w.src == "gear") return if (v == null || v <= 0f) "N" else v.toInt().toString()
    return fmt(v, w.dec)
}

/** Pregled ekrana onako kako ce izgledati na zaslonu (pribliznо). */
@Composable
fun ScreenPreview(def: ScreenDef, live: LiveData, modifier: Modifier = Modifier) {
    val label = { w: Widget -> w.label.ifBlank { sourceOf(w.src).short } }
    val warn = { w: Widget -> w.warn > w.min && (live.valueOf(w.src) ?: 0f) >= w.warn }
    Box(
        modifier.clip(CircleShape).background(Color.Black).border(3.dp, Color(0xFF141A27), CircleShape),
        contentAlignment = Alignment.Center,
    ) {
        if (def.template == "gauge") {
            val w = def.widgets[0]
            val frac = ((live.valueOf(w.src) ?: w.min) - w.min) / (w.max - w.min)
            GaugeRing(frac, Modifier.fillMaxSize().padding(4.dp), redFrom = if (w.warn > w.min) (w.warn - w.min) / (w.max - w.min) else 2f)
        }
        Column(horizontalAlignment = Alignment.CenterHorizontally) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Icon(ICON_VECTORS.getOrElse(def.icon) { ICON_VECTORS[0] }, null, tint = Blue, modifier = Modifier.size(14.dp))
                Spacer(Modifier.width(4.dp))
                Text(def.title, color = Blue, fontSize = 12.sp, letterSpacing = 1.sp, fontWeight = FontWeight.SemiBold)
            }
            Spacer(Modifier.height(6.dp))
            when (def.template) {
                "gauge", "number" -> {
                    val w = def.widgets[0]
                    Text(fmtWidget(live, w), color = if (warn(w)) Red else TextC, fontSize = 44.sp, fontWeight = FontWeight.SemiBold)
                    Text(label(w), color = Sub, fontSize = 10.sp, letterSpacing = 2.sp)
                    Spacer(Modifier.height(8.dp))
                    Row(horizontalArrangement = Arrangement.spacedBy(28.dp)) {
                        def.widgets.drop(1).take(2).forEach { s ->
                            Column(horizontalAlignment = Alignment.CenterHorizontally) {
                                Text(fmtWidget(live, s), color = if (warn(s)) Red else TextC, fontSize = 18.sp, fontWeight = FontWeight.SemiBold)
                                Text(label(s), color = Sub, fontSize = 9.sp)
                            }
                        }
                    }
                }
                "quad" -> {
                    def.widgets.take(4).chunked(2).forEach { row ->
                        Row(horizontalArrangement = Arrangement.spacedBy(30.dp)) {
                            row.forEach { s ->
                                Column(horizontalAlignment = Alignment.CenterHorizontally, modifier = Modifier.padding(vertical = 6.dp)) {
                                    Text(fmtWidget(live, s), color = if (warn(s)) Red else TextC, fontSize = 20.sp, fontWeight = FontWeight.SemiBold)
                                    Text(label(s), color = Sub, fontSize = 9.sp)
                                }
                            }
                        }
                    }
                }
                else -> {
                    def.widgets.take(3).forEach { s ->
                        val v = live.valueOf(s.src) ?: s.min
                        val f = ((v - s.min) / (s.max - s.min)).coerceIn(0f, 1f)
                        Column(Modifier.width(150.dp).padding(vertical = 4.dp)) {
                            Row {
                                Text(label(s), color = Sub, fontSize = 10.sp, modifier = Modifier.weight(1f))
                                Text(fmtWidget(live, s), color = if (warn(s)) Red else TextC, fontSize = 12.sp, fontWeight = FontWeight.SemiBold)
                            }
                            Canvas(Modifier.fillMaxWidth().height(5.dp)) {
                                drawRect(Color(0xFF161D2E))
                                drawRect(if (warn(s)) Red else Blue, size = this.size.copy(width = this.size.width * f))
                            }
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun NumField(label: String, value: Float, onChange: (Float) -> Unit, modifier: Modifier = Modifier) {
    var txt by remember(value) { mutableStateOf(if (value == value.toInt().toFloat()) value.toInt().toString() else value.toString()) }
    OutlinedTextField(
        value = txt,
        onValueChange = {
            txt = it
            it.replace(',', '.').toFloatOrNull()?.let(onChange)
        },
        label = { Text(label, fontSize = 11.sp) },
        singleLine = true,
        keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Decimal),
        modifier = modifier,
        colors = fieldColors(),
    )
}

@Composable
private fun fieldColors() = OutlinedTextFieldDefaults.colors(
    focusedBorderColor = Blue, unfocusedBorderColor = Edge, focusedLabelColor = Blue, cursorColor = Blue,
    focusedTextColor = TextC, unfocusedTextColor = TextC, unfocusedLabelColor = Sub,
)

@Composable
private fun SourcePicker(current: String, onPick: (String) -> Unit) {
    var open by remember { mutableStateOf(false) }
    Box {
        OutlinedButton(onClick = { open = true }, modifier = Modifier.fillMaxWidth()) {
            Text(sourceOf(current).label, color = TextC, modifier = Modifier.weight(1f), textAlign = TextAlign.Start)
            Text(sourceOf(current).unit, color = Sub, fontSize = 12.sp)
        }
        DropdownMenu(expanded = open, onDismissRequest = { open = false }) {
            SOURCES.forEach { s ->
                DropdownMenuItem(
                    text = { Text("${s.label}  ${s.unit}") },
                    onClick = {
                        open = false
                        onPick(s.key)
                    },
                )
            }
        }
    }
}

@Composable
fun EditorScreen(vm: MainViewModel, slot: Int, initial: ScreenDef, replaces: Int? = null, onClose: () -> Unit) {
    var def by remember { mutableStateOf(initial.normalized()) }
    val live by vm.live.collectAsState()
    var aiText by remember { mutableStateOf("") }
    var aiBusy by remember { mutableStateOf(false) }
    val scope = rememberCoroutineScope()

    Column(Modifier.fillMaxSize().background(Bg)) {
        Row(Modifier.fillMaxWidth().padding(8.dp), verticalAlignment = Alignment.CenterVertically) {
            IconButton(onClick = onClose) { Icon(Icons.Filled.ArrowBack, "Back", tint = TextC) }
            Text(if (replaces != null) "Edit ${hr.scyde.ttgauge.PAGE_LABELS_HR.getOrElse(replaces) { "screen" }}" else "Edit screen", color = TextC, fontSize = 18.sp, fontWeight = FontWeight.SemiBold, maxLines = 1,
                overflow = androidx.compose.ui.text.style.TextOverflow.Ellipsis, modifier = Modifier.weight(1f))
            Button(
                onClick = {
                    vm.saveScreen(slot, def, replaces)
                    onClose()
                },
                enabled = def.title.isNotBlank(),
                colors = ButtonDefaults.buttonColors(containerColor = Blue),
            ) { Text("Send to gauge") }
        }
        Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(horizontal = 16.dp)) {
            // ugradeni ekran: dok se nista ne promijeni, pregled je pravi ugradeni ekran
            val untouched = replaces != null && def == initial.normalized()
            if (untouched) {
                GaugeMirror(replaces!!, live ?: LiveData(), null, Modifier.align(Alignment.CenterHorizontally).size(260.dp))
            } else {
                ScreenPreview(def, live ?: LiveData(), Modifier.align(Alignment.CenterHorizontally).size(260.dp))
            }
            if (replaces != null) {
                Spacer(Modifier.height(10.dp))
                val note = specialPageNote(replaces).ifEmpty {
                    "Change the values, layout or colours below. Saving replaces this built-in screen with your version (it stays in the same place)."
                }
                Text(note, color = Sub, fontSize = 12.sp)
            }
            Spacer(Modifier.height(16.dp))

            // AI pomocnik
            Column(
                Modifier.fillMaxWidth().clip(RoundedCornerShape(20.dp)).background(Color(0xFF0A1430))
                    .border(1.dp, Blue, RoundedCornerShape(20.dp)).padding(14.dp),
            ) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Icon(Icons.Filled.AutoAwesome, null, tint = BlueLight)
                    Spacer(Modifier.width(8.dp))
                    Text("AI assistant", color = TextC, fontWeight = FontWeight.SemiBold)
                }
                Text("Describe the screen in your own words and AI builds it. E.g. \"oil temperature on the arc, warning at 120, water and battery below\".", color = Sub, fontSize = 12.sp)
                Spacer(Modifier.height(8.dp))
                OutlinedTextField(
                    value = aiText, onValueChange = { aiText = it },
                    placeholder = { Text("What do you want on the screen?", color = Sub) },
                    modifier = Modifier.fillMaxWidth(), colors = fieldColors(), minLines = 2,
                )
                Spacer(Modifier.height(8.dp))
                Button(
                    onClick = {
                        aiBusy = true
                        scope.launch {
                            vm.aiDesign(aiText, def)?.let { def = it }
                            aiBusy = false
                        }
                    },
                    enabled = aiText.isNotBlank() && !aiBusy,
                    colors = ButtonDefaults.buttonColors(containerColor = Blue),
                    modifier = Modifier.fillMaxWidth(),
                ) {
                    if (aiBusy) CircularProgressIndicator(Modifier.size(18.dp), color = Color.White, strokeWidth = 2.dp)
                    else Text("Build with AI")
                }
            }
            Spacer(Modifier.height(16.dp))

            OutlinedTextField(
                value = def.title, onValueChange = { def = def.copy(title = it.uppercase().take(14)) },
                label = { Text("Title") }, singleLine = true, modifier = Modifier.fillMaxWidth(), colors = fieldColors(),
            )
            Spacer(Modifier.height(12.dp))
            Text("ICON", color = Sub, fontSize = 11.sp, letterSpacing = 1.sp)
            Row(Modifier.fillMaxWidth().padding(vertical = 6.dp), horizontalArrangement = Arrangement.spacedBy(2.dp)) {
                ICON_VECTORS.take(10).forEachIndexed { i, v -> IconChip(v, def.icon == i) { def = def.copy(icon = i) } }
            }
            Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(2.dp)) {
                ICON_VECTORS.drop(10).forEachIndexed { j, v -> IconChip(v, def.icon == j + 10) { def = def.copy(icon = j + 10) } }
            }
            Spacer(Modifier.height(12.dp))
            Text("LAYOUT", color = Sub, fontSize = 11.sp, letterSpacing = 1.sp)
            Row(Modifier.fillMaxWidth().padding(vertical = 6.dp), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                TEMPLATES.forEach { t ->
                    val sel = def.template == t.key
                    Text(
                        t.label, color = if (sel) Color.White else Sub, fontSize = 12.sp, textAlign = TextAlign.Center,
                        modifier = Modifier.weight(1f).clip(RoundedCornerShape(12.dp))
                            .background(if (sel) Blue else Panel).border(1.dp, if (sel) Blue else Edge, RoundedCornerShape(12.dp))
                            .clickable { def = def.copy(template = t.key).normalized() }.padding(vertical = 10.dp),
                    )
                }
            }
            Spacer(Modifier.height(8.dp))
            def.widgets.forEachIndexed { i, w ->
                val main = i == 0 && def.template == "gauge"
                Column(
                    Modifier.fillMaxWidth().padding(vertical = 6.dp).clip(RoundedCornerShape(16.dp)).background(Panel)
                        .border(1.dp, Edge, RoundedCornerShape(16.dp)).padding(12.dp),
                ) {
                    Text(if (main) "MAIN VALUE (ARC)" else "VALUE ${i + 1}", color = Blue, fontSize = 11.sp, letterSpacing = 1.sp)
                    Spacer(Modifier.height(6.dp))
                    SourcePicker(w.src) { key ->
                        def = def.copy(widgets = def.widgets.toMutableList().also { it[i] = Widget.fromSource(sourceOf(key)) })
                    }
                    Spacer(Modifier.height(6.dp))
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        OutlinedTextField(
                            value = w.label,
                            onValueChange = { v -> def = def.copy(widgets = def.widgets.toMutableList().also { it[i] = w.copy(label = v.uppercase().take(12)) }) },
                            label = { Text("Label", fontSize = 11.sp) }, singleLine = true,
                            placeholder = { Text(sourceOf(w.src).short, color = Sub, fontSize = 12.sp) },
                            modifier = Modifier.weight(1f), colors = fieldColors(),
                        )
                        NumField("Decimals", w.dec.toFloat(), { v ->
                            def = def.copy(widgets = def.widgets.toMutableList().also { it[i] = w.copy(dec = v.toInt().coerceIn(0, 3)) })
                        }, Modifier.width(100.dp))
                    }
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        NumField("Min", w.min, { v -> def = def.copy(widgets = def.widgets.toMutableList().also { it[i] = w.copy(min = v) }) }, Modifier.weight(1f))
                        NumField("Max", w.max, { v -> def = def.copy(widgets = def.widgets.toMutableList().also { it[i] = w.copy(max = v) }) }, Modifier.weight(1f))
                        NumField("Red from", w.warn, { v -> def = def.copy(widgets = def.widgets.toMutableList().also { it[i] = w.copy(warn = v) }) }, Modifier.weight(1f))
                    }
                }
            }
            Text("\"Red from\" 0 means no warning.", color = Sub, fontSize = 12.sp)
            Spacer(Modifier.height(24.dp))
        }
    }
}

@Composable
private fun IconChip(v: ImageVector, selected: Boolean, onClick: () -> Unit) {
    Box(
        Modifier.size(32.dp).clip(RoundedCornerShape(8.dp)).background(if (selected) Blue else Panel).clickable(onClick = onClick),
        contentAlignment = Alignment.Center,
    ) { Icon(v, null, tint = if (selected) Color.White else Sub, modifier = Modifier.size(18.dp)) }
}
