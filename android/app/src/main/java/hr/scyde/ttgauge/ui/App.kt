package hr.scyde.ttgauge.ui

import android.graphics.Bitmap
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.PickVisualMediaRequest
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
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
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.ArrowDownward
import androidx.compose.material.icons.filled.ArrowUpward
import androidx.compose.material.icons.filled.Bluetooth
import androidx.compose.material.icons.filled.Image
import androidx.compose.material.icons.filled.Settings
import androidx.compose.material.icons.filled.Palette
import androidx.compose.material.icons.filled.DirectionsCar
import androidx.compose.material.icons.filled.History
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material.icons.filled.Speed
import androidx.compose.material.icons.filled.ViewCarousel
import androidx.compose.material.icons.filled.Visibility
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.NavigationBar
import androidx.compose.material3.NavigationBarItem
import androidx.compose.material3.NavigationBarItemDefaults
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Slider
import androidx.compose.material3.SliderDefaults
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import hr.scyde.ttgauge.GaugeConfig
import hr.scyde.ttgauge.LiveData
import hr.scyde.ttgauge.MainViewModel
import hr.scyde.ttgauge.PAGE_LABELS_HR
import hr.scyde.ttgauge.WorkState
import hr.scyde.ttgauge.ScreenDef
import androidx.compose.material.icons.filled.Add
import androidx.compose.material.icons.filled.Delete
import androidx.compose.material.icons.filled.Edit
import androidx.compose.material3.OutlinedTextField
import androidx.compose.runtime.rememberCoroutineScope
import kotlinx.coroutines.launch
import hr.scyde.ttgauge.ble.ConnState
import java.util.Locale
import kotlin.math.roundToInt

val Blue = Color(0xFF2E7BFF)
val BlueLight = Color(0xFF7FB2FF)
val Red = Color(0xFFFF2D2D)
val Bg = Color(0xFF000000)
val Panel = Color(0xFF0B1020)
val Edge = Color(0xFF1B2438)
val Sub = Color(0xFF8A93A6)
val TextC = Color(0xFFF4F6FA)

private val Scheme = darkColorScheme(
    primary = Blue,
    secondary = BlueLight,
    error = Red,
    background = Bg,
    surface = Panel,
    onPrimary = Color.White,
    onBackground = TextC,
    onSurface = TextC,
)

private fun f1(v: Float) = String.format(Locale.US, "%.1f", v)
private fun f2(v: Float) = String.format(Locale.US, "%.2f", v)

@Composable
fun GaugeApp(vm: MainViewModel) {
    MaterialTheme(colorScheme = Scheme) {
        val conn by vm.conn.collectAsState()
        val job by vm.job.collectAsState()
        var tab by remember { mutableIntStateOf(0) }
        var editing by remember { mutableStateOf<Triple<Int, ScreenDef, Int?>?>(null) }
        var settings by remember { mutableStateOf(false) }

        val ed = editing
        if (ed != null) {
            EditorScreen(vm, ed.first, ed.second, ed.third) { editing = null }
        } else if (settings) {
            androidx.activity.compose.BackHandler { settings = false }
            Scaffold(containerColor = Bg, topBar = { Header(conn, back = { settings = false }) }) { pad ->
                Box(Modifier.padding(pad).fillMaxSize()) { SystemTab(vm) }
            }
        } else {

        Scaffold(
            containerColor = Bg,
            topBar = { Header(conn, onSettings = { settings = true }) },
            bottomBar = {
                NavigationBar(containerColor = Panel) {
                    val items = listOf(
                        "Live" to Icons.Filled.Speed,
                        "Screens" to Icons.Filled.ViewCarousel,
                        "Look" to Icons.Filled.Palette,
                        "Car" to Icons.Filled.DirectionsCar,
                        "History" to Icons.Filled.History,
                    )
                    items.forEachIndexed { i, (label, icon) ->
                        NavigationBarItem(
                            selected = tab == i,
                            onClick = { tab = i },
                            icon = { Icon(icon, contentDescription = label) },
                            label = { Text(label) },
                            colors = NavigationBarItemDefaults.colors(
                                selectedIconColor = Color.White,
                                selectedTextColor = TextC,
                                indicatorColor = Color(0xFF1A3A80),
                                unselectedIconColor = Sub,
                                unselectedTextColor = Sub,
                            ),
                        )
                    }
                }
            },
        ) { pad ->
            Box(Modifier.padding(pad).fillMaxSize()) {
                if (conn != ConnState.READY && job == null) {
                    ConnectCard(conn) { vm.start() }
                } else {
                    when (tab) {
                        0 -> LiveDashboard(vm)
                        1 -> PagesTab(vm) { slot, def, rep -> editing = Triple(slot, def, rep) }
                        2 -> LookTab(vm)
                        3 -> CarTab(vm)
                        else -> HistoryTab(vm)
                    }
                }
            }
        }
        }
        job?.let { JobDialog(it) { vm.dismissJob() } }
    }
}

@Composable
private fun Header(conn: ConnState, onSettings: (() -> Unit)? = null, back: (() -> Unit)? = null) {
    Row(
        Modifier.fillMaxWidth().background(Color(0xFF0A1A3D)).padding(horizontal = 16.dp, vertical = 14.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        if (back != null) {
            IconButton(onClick = back) { Icon(Icons.AutoMirrored.Filled.ArrowBack, "Back", tint = TextC) }
            Text("Settings", color = TextC, fontSize = 22.sp, fontWeight = FontWeight.Bold)
        } else {
            Text("TT Gauge", color = TextC, fontSize = 24.sp, fontWeight = FontWeight.Bold)
        }
        Spacer(Modifier.weight(1f))
        val (txt, col) = when (conn) {
            ConnState.READY -> "Connected" to Blue
            ConnState.SCANNING -> "Searching..." to Sub
            ConnState.CONNECTING -> "Connecting..." to Sub
            ConnState.ERROR -> "Not found" to Red
            ConnState.IDLE -> "Not connected" to Sub
        }
        Row(
            Modifier.clip(RoundedCornerShape(50)).border(1.dp, col, RoundedCornerShape(50))
                .padding(horizontal = 12.dp, vertical = 6.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Icon(Icons.Filled.Bluetooth, null, tint = col, modifier = Modifier.size(16.dp))
            Spacer(Modifier.width(6.dp))
            Text(txt, color = col, fontSize = 13.sp)
        }
        if (onSettings != null) {
            IconButton(onClick = onSettings) { Icon(Icons.Filled.Settings, "Settings", tint = TextC) }
        }
    }
}

@Composable
fun Card(modifier: Modifier = Modifier, content: @Composable () -> Unit) {
    Column(
        modifier.fillMaxWidth().clip(RoundedCornerShape(20.dp)).background(Panel)
            .border(1.dp, Edge, RoundedCornerShape(20.dp)).padding(18.dp),
    ) { content() }
}

@Composable
fun SectionTitle(t: String) {
    Text(t.uppercase(), color = Blue, fontSize = 13.sp, fontWeight = FontWeight.SemiBold, letterSpacing = 2.sp)
    Spacer(Modifier.height(10.dp))
}

@Composable
private fun ConnectCard(conn: ConnState, onRetry: () -> Unit) {
    Column(
        Modifier.fillMaxSize().padding(24.dp),
        verticalArrangement = Arrangement.Center,
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        GaugeRing(if (conn == ConnState.SCANNING || conn == ConnState.CONNECTING) 0.6f else 0.15f, Modifier.size(180.dp))
        Spacer(Modifier.height(28.dp))
        Text(
            when (conn) {
                ConnState.SCANNING -> "Looking for the gauge nearby..."
                ConnState.CONNECTING -> "Connecting to the gauge..."
                ConnState.ERROR -> "Gauge not found"
                else -> "Not connected"
            },
            color = TextC, fontSize = 20.sp, fontWeight = FontWeight.SemiBold,
        )
        Spacer(Modifier.height(8.dp))
        Text(
            "Turn on Bluetooth and keep the phone close to the gauge. It connects automatically.",
            color = Sub, textAlign = TextAlign.Center,
        )
        Spacer(Modifier.height(20.dp))
        Button(onClick = onRetry, colors = ButtonDefaults.buttonColors(containerColor = Blue)) { Text("Try again") }
    }
}

/** Segmentirani luk u stilu zaslona. */
@Composable
fun GaugeRing(frac: Float, modifier: Modifier = Modifier, redFrom: Float = 0.93f) {
    Canvas(modifier) {
        val n = 40
        val stroke = size.minDimension * 0.06f
        val r = size.minDimension / 2 - stroke
        val c = Offset(size.width / 2, size.height / 2)
        for (i in 0 until n) {
            val pos = (i + 0.5f) / n
            val deg = -135f + 270f * pos
            val rad = Math.toRadians(deg.toDouble())
            val s = kotlin.math.sin(rad).toFloat()
            val co = -kotlin.math.cos(rad).toFloat()
            val lit = pos <= frac
            val red = pos >= redFrom
            val col = when {
                lit && red -> Red
                lit -> lerpColor(Color(0xFF123C9C), BlueLight, pos)
                red -> Color(0xFF260A0E)
                else -> Color(0xFF0A1328)
            }
            drawLine(
                col,
                Offset(c.x + s * (r - stroke * 1.6f), c.y + co * (r - stroke * 1.6f)),
                Offset(c.x + s * r, c.y + co * r),
                strokeWidth = stroke * 0.55f,
            )
        }
    }
}

private fun lerpColor(a: Color, b: Color, t: Float) = Color(
    a.red + (b.red - a.red) * t, a.green + (b.green - a.green) * t, a.blue + (b.blue - a.blue) * t, 1f,
)

/* ---------------- Uzivo ---------------- */

@Composable
private fun LiveTab(vm: MainViewModel) {
    val live by vm.live.collectAsState()
    val d = live ?: LiveData()
    Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(16.dp)) {
        Box(Modifier.fillMaxWidth().height(260.dp), contentAlignment = Alignment.Center) {
            GaugeRing(d.rpm / 7000f, Modifier.size(260.dp), redFrom = 6500f / 7000f)
            Column(horizontalAlignment = Alignment.CenterHorizontally) {
                Text("${(d.rpm / 10) * 10}", color = if (d.rpm >= 6200) Red else TextC, fontSize = 54.sp, fontWeight = FontWeight.Bold)
                Text("RPM", color = Sub, letterSpacing = 3.sp, fontSize = 12.sp)
                Spacer(Modifier.height(8.dp))
                Text(
                    if (d.gear <= 0) "N" else "${d.gear}",
                    color = TextC, fontSize = 30.sp, fontWeight = FontWeight.Bold,
                    modifier = Modifier.border(2.dp, Blue, CircleShape).padding(horizontal = 18.dp, vertical = 4.dp),
                )
            }
        }
        if (d.demo) {
            Text("Demo drive (no data from the car yet)", color = Sub, fontSize = 12.sp, modifier = Modifier.align(Alignment.CenterHorizontally))
        }
        Spacer(Modifier.height(10.dp))
        val cfgP by vm.config.collectAsState()
        val customsP by vm.customs.collectAsState()
        Text("Screen on the gauge", color = Sub, fontSize = 12.sp, letterSpacing = 1.sp)
        Spacer(Modifier.height(6.dp))
        Row(Modifier.horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            (cfgP?.order ?: emptyList()).forEach { id ->
                val name = if (id < 16) PAGE_LABELS_HR.getOrElse(id) { "Screen $id" } else (customsP[id - 16] ?: "Custom")
                val sel = d.page == id
                Text(
                    name, color = if (sel) Color.White else Sub, fontSize = 14.sp,
                    modifier = Modifier.clip(RoundedCornerShape(50)).background(if (sel) Blue else Panel)
                        .border(1.dp, if (sel) Blue else Edge, RoundedCornerShape(50))
                        .clickable { vm.showPage(id) }.padding(horizontal = 14.dp, vertical = 8.dp),
                )
            }
        }
        Spacer(Modifier.height(12.dp))
        val stats = listOf(
            "Speed" to "${d.speedKmh.roundToInt()} km/h",
            "Water" to "${d.coolantC.roundToInt()} °C",
            "Oil" to "${d.oilC.roundToInt()} °C",
            "Intake" to "${d.intakeC.roundToInt()} °C",
            "Vacuum" to "${f2((d.mapKpa - 100f) / 100f)} bar",
            "Load" to "${d.loadPct} %",
            "Throttle" to "${d.throttlePct} %",
            "Lambda" to f2(d.lambda),
            "Ignition" to "${f1(d.ignDeg)}°",
            "Torque" to "${d.torqueNm} Nm",
            "Battery" to "${f1(d.batteryV)} V",
            "Brightness" to "${d.brightness} %",
        )
        stats.chunked(2).forEach { row ->
            Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                row.forEach { (k, v) ->
                    Column(
                        Modifier.weight(1f).clip(RoundedCornerShape(16.dp)).background(Panel)
                            .border(1.dp, Edge, RoundedCornerShape(16.dp)).padding(14.dp),
                    ) {
                        Text(k.uppercase(), color = Sub, fontSize = 11.sp, letterSpacing = 1.sp)
                        Text(v, color = TextC, fontSize = 22.sp, fontWeight = FontWeight.SemiBold)
                    }
                }
            }
            Spacer(Modifier.height(10.dp))
        }
    }
}

/* ---------------- Ekrani ---------------- */

@Composable
private fun PagesTab(vm: MainViewModel, onEdit: (Int, ScreenDef, Int?) -> Unit) {
    val cfg by vm.config.collectAsState()
    val live by vm.live.collectAsState()
    val customs by vm.customs.collectAsState()
    val scope = rememberCoroutineScope()
    val c = cfg ?: GaugeConfig()
    val allIds = PAGE_LABELS_HR.indices.toList() + customs.keys.sorted().map { 16 + it }
    fun nameOf(id: Int) = if (id < 16) PAGE_LABELS_HR.getOrElse(id) { "Screen $id" } else (customs[id - 16] ?: "Custom screen")

    var order by remember(cfg, customs) { mutableStateOf(c.order.filter { it in allIds }) }
    var hidden by remember(cfg, customs) { mutableStateOf(allIds.filter { it !in c.order }) }
    val dirty = order != c.order

    Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(16.dp)) {
        Card {
            SectionTitle("Screens")
            Button(
                onClick = {
                    val slot = vm.freeSlot()
                    if (slot != null) onEdit(slot, ScreenDef(), null)
                },
                enabled = vm.freeSlot() != null,
                colors = ButtonDefaults.buttonColors(containerColor = Blue), modifier = Modifier.fillMaxWidth(),
            ) {
                Icon(Icons.Filled.Add, null)
                Spacer(Modifier.width(6.dp))
                Text("New screen")
            }
            Spacer(Modifier.height(10.dp))
            Text("Arrows change the order, the switch hides a screen, the eye shows it on the gauge right away. The pencil edits a screen: an edited built-in screen takes its place.", color = Sub, fontSize = 12.sp)
            Spacer(Modifier.height(10.dp))
            val all = order + hidden
            all.forEach { id ->
                val visible = id in order
                val idx = order.indexOf(id)
                Row(
                    Modifier.fillMaxWidth().padding(vertical = 4.dp).clip(RoundedCornerShape(14.dp))
                        .background(if (live?.page == id) Color(0xFF0F1A33) else Color.Transparent)
                        .padding(horizontal = 6.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Switch(
                        checked = visible,
                        onCheckedChange = { on ->
                            if (on) {
                                order = order + id
                                hidden = hidden - id
                            } else if (order.size > 1) {
                                order = order - id
                                hidden = hidden + id
                            }
                        },
                        colors = SwitchDefaults.colors(checkedTrackColor = Blue),
                    )
                    Spacer(Modifier.width(10.dp))
                    Text(
                        nameOf(id),
                        color = if (visible) TextC else Sub, modifier = Modifier.weight(1f),
                    )
                    if (id < 16) {
                        val free = vm.freeSlot()
                        IconButton(
                            onClick = { if (free != null) onEdit(free, hr.scyde.ttgauge.builtinAsCustom(id), id) },
                            enabled = free != null,
                        ) { Icon(Icons.Filled.Edit, "Edit", tint = if (free != null) BlueLight else Edge) }
                    }
                    if (id >= 16) {
                        IconButton(onClick = {
                            scope.launch { vm.loadScreen(id - 16)?.let { onEdit(id - 16, it, null) } }
                        }) { Icon(Icons.Filled.Edit, "Edit", tint = BlueLight) }
                        IconButton(onClick = { vm.deleteScreen(id - 16) }) { Icon(Icons.Filled.Delete, "Delete", tint = Red) }
                    }
                    IconButton(onClick = { vm.showPage(id) }, enabled = visible) {
                        Icon(Icons.Filled.Visibility, "Show", tint = if (visible) BlueLight else Edge)
                    }
                    IconButton(
                        onClick = { order = order.toMutableList().also { it.add(idx - 1, it.removeAt(idx)) } },
                        enabled = visible && idx > 0,
                    ) { Icon(Icons.Filled.ArrowUpward, "Up", tint = if (visible && idx > 0) TextC else Edge) }
                    IconButton(
                        onClick = { order = order.toMutableList().also { it.add(idx + 1, it.removeAt(idx)) } },
                        enabled = visible && idx < order.size - 1,
                    ) { Icon(Icons.Filled.ArrowDownward, "Down", tint = if (visible && idx < order.size - 1) TextC else Edge) }
                }
            }
            Spacer(Modifier.height(10.dp))
            Button(
                onClick = { vm.saveOrder(order) }, enabled = dirty,
                colors = ButtonDefaults.buttonColors(containerColor = Blue), modifier = Modifier.fillMaxWidth(),
            ) { Text("Save order") }
        }
    }
}

/* ---------------- Boot slika ---------------- */

@Composable
private fun BootCard(vm: MainViewModel) {
    val preview by vm.bootPreview.collectAsState()
    val info by vm.info.collectAsState()
    val picker = rememberLauncherForActivityResult(ActivityResultContracts.PickVisualMedia()) { uri ->
        if (uri != null) vm.prepareImage(uri)
    }
    Column(horizontalAlignment = Alignment.CenterHorizontally) {
        Card {
            SectionTitle("Boot image")
            Text(
                "Pick an image from the gallery. The app crops it to the round screen and sends it over Bluetooth.",
                color = Sub, fontSize = 13.sp,
            )
            Spacer(Modifier.height(16.dp))
            Box(
                Modifier.align(Alignment.CenterHorizontally).size(240.dp).clip(CircleShape).background(Color.Black)
                    .border(BorderStroke(3.dp, Edge), CircleShape),
                contentAlignment = Alignment.Center,
            ) {
                val bmp: Bitmap? = preview
                if (bmp != null) {
                    Image(bmp.asImageBitmap(), null, contentScale = ContentScale.Crop, modifier = Modifier.fillMaxSize())
                } else {
                    Text(if (info?.bootCustom == true) "Custom image\nis set" else "Ignition animation\n(TT)", color = Sub, textAlign = TextAlign.Center)
                }
            }
            Spacer(Modifier.height(16.dp))
            OutlinedButton(
                onClick = { picker.launch(PickVisualMediaRequest(ActivityResultContracts.PickVisualMedia.ImageOnly)) },
                modifier = Modifier.fillMaxWidth(),
            ) { Text("Pick image") }
            Spacer(Modifier.height(8.dp))
            Button(
                onClick = { vm.uploadBootImage() }, enabled = preview != null,
                colors = ButtonDefaults.buttonColors(containerColor = Blue), modifier = Modifier.fillMaxWidth(),
            ) { Text("Send to gauge") }
            if (info?.bootCustom == true) {
                Spacer(Modifier.height(8.dp))
                TextButton(onClick = { vm.restoreBootLogo() }, modifier = Modifier.fillMaxWidth()) {
                    Text("Restore ignition animation", color = Sub)
                }
            }
        }
    }
}

/* ---------------- Sustav ---------------- */

@Composable
private fun SystemTab(vm: MainViewModel) {
    val info by vm.info.collectAsState()
    val cfg by vm.config.collectAsState()
    val latest by vm.latestFw.collectAsState()
    LaunchedEffect(Unit) { vm.checkFirmware() }
    val current = info?.fw ?: "?"
    val newer = latest?.version?.let { it != current && it != "?" } == true

    Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(16.dp)) {
        BootCard(vm)
        Spacer(Modifier.height(14.dp))
        Card {
            SectionTitle("Gauge firmware")
            Row {
                Column(Modifier.weight(1f)) {
                    Text("ON GAUGE", color = Sub, fontSize = 11.sp)
                    Text(current, color = TextC, fontSize = 20.sp, fontWeight = FontWeight.SemiBold)
                }
                Column(Modifier.weight(1f)) {
                    Text("LATEST", color = Sub, fontSize = 11.sp)
                    Text(latest?.version ?: "...", color = if (newer) BlueLight else TextC, fontSize = 20.sp, fontWeight = FontWeight.SemiBold)
                }
            }
            Spacer(Modifier.height(14.dp))
            Button(
                onClick = { vm.updateFirmware() }, enabled = latest != null,
                colors = ButtonDefaults.buttonColors(containerColor = if (newer) Blue else Edge),
                modifier = Modifier.fillMaxWidth(),
            ) { Text(if (newer) "Update gauge" else "Reinstall") }
            Text("Updates go over Bluetooth (no WiFi) and take 1-2 minutes. Keep the phone close to the gauge.", color = Sub, fontSize = 12.sp)
        }
        Spacer(Modifier.height(14.dp))
        Card {
            SectionTitle("GPS")
            val gi = info
            val (stTxt, stCol) = when {
                gi == null -> "Unknown" to Sub
                gi.gpsFix -> "Position fix" to Color(0xFF2FD66B)
                gi.gpsPresent -> "Module OK, searching for satellites" to Color(0xFFFFB020)
                else -> "Module not answering" to Red
            }
            Text(stTxt, color = stCol, fontSize = 17.sp, fontWeight = FontWeight.SemiBold)
            if (!gi?.gpsDiag.isNullOrBlank()) Text("Diagnostics: ${gi?.gpsDiag}", color = Sub, fontSize = 12.sp)
            Text("First fix outdoors can take 1-3 minutes. The antenna needs a view of the sky (not under metal).", color = Sub, fontSize = 12.sp)
            Spacer(Modifier.height(6.dp))
            OutlinedButton(onClick = { vm.refreshInfo() }, modifier = Modifier.fillMaxWidth()) { Text("Refresh", color = TextC) }
        }
        Spacer(Modifier.height(14.dp))
        Card {
            SectionTitle("Settings")
            OutlinedButton(onClick = { vm.syncTimeNow() }, modifier = Modifier.fillMaxWidth()) { Text("Set time from phone") }
            Spacer(Modifier.height(8.dp))
            OutlinedButton(onClick = { vm.reboot() }, modifier = Modifier.fillMaxWidth()) { Text("Restart gauge") }
        }
        Spacer(Modifier.height(14.dp))
        Card {
            SectionTitle("Map of Croatia")
            Text(
                "One file (172 MB, OpenStreetMap). Download it, then copy ttmap-hr.bin from Downloads to the root of the gauge's SD card (card reader or OTG).",
                color = Sub, fontSize = 12.sp,
            )
            Spacer(Modifier.height(8.dp))
            Button(
                onClick = { vm.downloadMap() },
                colors = ButtonDefaults.buttonColors(containerColor = Blue), modifier = Modifier.fillMaxWidth(),
            ) { Text("Download map") }
            Text("Karta: \u00A9 OpenStreetMap contributors (ODbL)", color = Edge, fontSize = 11.sp)
        }
        Spacer(Modifier.height(14.dp))
        val aiKey by vm.aiKey.collectAsState()
        var keyText by remember(aiKey) { mutableStateOf(aiKey) }
        Card {
            SectionTitle("AI assistant")
            Text(
                "AI builds screens from your description. It needs an Anthropic API key (console.anthropic.com -> API Keys). The key stays on this phone only.",
                color = Sub, fontSize = 12.sp,
            )
            Spacer(Modifier.height(8.dp))
            OutlinedTextField(
                value = keyText, onValueChange = { keyText = it }, singleLine = true,
                label = { Text("API key (sk-ant-...)") }, modifier = Modifier.fillMaxWidth(),
            )
            Spacer(Modifier.height(8.dp))
            Button(
                onClick = { vm.setAiKey(keyText) }, enabled = keyText != aiKey,
                colors = ButtonDefaults.buttonColors(containerColor = Blue), modifier = Modifier.fillMaxWidth(),
            ) { Text(if (aiKey.isBlank()) "Save key" else "Change key") }
        }
        Spacer(Modifier.height(14.dp))
        val latestApp by vm.latestApp.collectAsState()
        val myBuild = hr.scyde.ttgauge.BuildConfig.VERSION_CODE
        Card {
            SectionTitle("App")
            Text("Version ${hr.scyde.ttgauge.BuildConfig.VERSION_NAME}", color = TextC)
            if ((latestApp ?: 0) > myBuild) {
                Text("New version 1.0.${latestApp} is available", color = BlueLight, fontSize = 13.sp)
                Spacer(Modifier.height(8.dp))
                Button(
                    onClick = { vm.updateApp() },
                    colors = ButtonDefaults.buttonColors(containerColor = Blue), modifier = Modifier.fillMaxWidth(),
                ) { Text("Update app") }
            } else {
                Text("You have the latest version.", color = Sub, fontSize = 13.sp)
            }
        }
        Spacer(Modifier.height(14.dp))
        Text(
            "TT Gauge ${hr.scyde.ttgauge.BuildConfig.VERSION_NAME}",
            color = Edge, fontSize = 12.sp, modifier = Modifier.align(Alignment.CenterHorizontally),
        )
    }
}

@Composable
private fun JobDialog(j: WorkState, onClose: () -> Unit) {
    AlertDialog(
        onDismissRequest = { if (j.done || j.error) onClose() },
        containerColor = Panel,
        title = { Text(j.title, color = TextC) },
        text = {
            Column {
                Text(j.detail, color = if (j.error) Red else Sub)
                if (j.progress != null && !j.done && !j.error) {
                    Spacer(Modifier.height(14.dp))
                    LinearProgressIndicator(
                        progress = { j.progress ?: 0f },
                        modifier = Modifier.fillMaxWidth(),
                        color = Blue,
                        trackColor = Edge,
                    )
                }
            }
        },
        confirmButton = {
            if (j.done || j.error) TextButton(onClick = onClose) { Text("OK", color = Blue) }
        },
    )
}
