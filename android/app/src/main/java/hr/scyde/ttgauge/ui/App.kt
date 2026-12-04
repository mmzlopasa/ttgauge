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
        var editing by remember { mutableStateOf<Pair<Int, ScreenDef>?>(null) }
        var settings by remember { mutableStateOf(false) }

        val ed = editing
        if (ed != null) {
            EditorScreen(vm, ed.first, ed.second) { editing = null }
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
                        "Uzivo" to Icons.Filled.Speed,
                        "Ekrani" to Icons.Filled.ViewCarousel,
                        "Izgled" to Icons.Filled.Palette,
                        "Auto" to Icons.Filled.DirectionsCar,
                        "Povijest" to Icons.Filled.History,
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
                        0 -> LiveTab(vm)
                        1 -> PagesTab(vm) { slot, def -> editing = slot to def }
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
            IconButton(onClick = back) { Icon(Icons.AutoMirrored.Filled.ArrowBack, "Natrag", tint = TextC) }
            Text("Postavke", color = TextC, fontSize = 22.sp, fontWeight = FontWeight.Bold)
        } else {
            Text("TT Gauge", color = TextC, fontSize = 24.sp, fontWeight = FontWeight.Bold)
        }
        Spacer(Modifier.weight(1f))
        val (txt, col) = when (conn) {
            ConnState.READY -> "Spojeno" to Blue
            ConnState.SCANNING -> "Trazim..." to Sub
            ConnState.CONNECTING -> "Spajam..." to Sub
            ConnState.ERROR -> "Nije pronaden" to Red
            ConnState.IDLE -> "Nije spojeno" to Sub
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
            IconButton(onClick = onSettings) { Icon(Icons.Filled.Settings, "Postavke", tint = TextC) }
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
                ConnState.SCANNING -> "Trazim zaslon u blizini..."
                ConnState.CONNECTING -> "Spajam se na zaslon..."
                ConnState.ERROR -> "Zaslon nije pronaden"
                else -> "Nije spojeno"
            },
            color = TextC, fontSize = 20.sp, fontWeight = FontWeight.SemiBold,
        )
        Spacer(Modifier.height(8.dp))
        Text(
            "Ukljuci Bluetooth na mobitelu i drzi ga blizu zaslona. Spajanje je automatsko.",
            color = Sub, textAlign = TextAlign.Center,
        )
        Spacer(Modifier.height(20.dp))
        Button(onClick = onRetry, colors = ButtonDefaults.buttonColors(containerColor = Blue)) { Text("Pokusaj ponovno") }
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
            Text("Demo voznja (jos nema podataka iz auta)", color = Sub, fontSize = 12.sp, modifier = Modifier.align(Alignment.CenterHorizontally))
        }
        Spacer(Modifier.height(10.dp))
        val cfgP by vm.config.collectAsState()
        val customsP by vm.customs.collectAsState()
        Text("Ekran na zaslonu", color = Sub, fontSize = 12.sp, letterSpacing = 1.sp)
        Spacer(Modifier.height(6.dp))
        Row(Modifier.horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            (cfgP?.order ?: emptyList()).forEach { id ->
                val name = if (id < 16) PAGE_LABELS_HR.getOrElse(id) { "Ekran $id" } else (customsP[id - 16] ?: "Vlastiti")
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
            "Brzina" to "${d.speedKmh.roundToInt()} km/h",
            "Voda" to "${d.coolantC.roundToInt()} °C",
            "Ulje" to "${d.oilC.roundToInt()} °C",
            "Usis" to "${d.intakeC.roundToInt()} °C",
            "Podtlak" to "${f2((d.mapKpa - 100f) / 100f)} bar",
            "Opterecenje" to "${d.loadPct} %",
            "Zaklopka" to "${d.throttlePct} %",
            "Lambda" to f2(d.lambda),
            "Paljenje" to "${f1(d.ignDeg)}°",
            "Moment" to "${d.torqueNm} Nm",
            "Akumulator" to "${f1(d.batteryV)} V",
            "Svjetlina" to "${d.brightness} %",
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
private fun PagesTab(vm: MainViewModel, onEdit: (Int, ScreenDef) -> Unit) {
    val cfg by vm.config.collectAsState()
    val live by vm.live.collectAsState()
    val customs by vm.customs.collectAsState()
    val scope = rememberCoroutineScope()
    val c = cfg ?: GaugeConfig()
    val allIds = PAGE_LABELS_HR.indices.toList() + customs.keys.sorted().map { 16 + it }
    fun nameOf(id: Int) = if (id < 16) PAGE_LABELS_HR.getOrElse(id) { "Ekran $id" } else (customs[id - 16] ?: "Vlastiti ekran")

    var order by remember(cfg, customs) { mutableStateOf(c.order.filter { it in allIds }) }
    var hidden by remember(cfg, customs) { mutableStateOf(allIds.filter { it !in c.order }) }
    val dirty = order != c.order

    Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(16.dp)) {
        Card {
            SectionTitle("Ekrani")
            Button(
                onClick = {
                    val slot = vm.freeSlot()
                    if (slot != null) onEdit(slot, ScreenDef())
                },
                enabled = vm.freeSlot() != null,
                colors = ButtonDefaults.buttonColors(containerColor = Blue), modifier = Modifier.fillMaxWidth(),
            ) {
                Icon(Icons.Filled.Add, null)
                Spacer(Modifier.width(6.dp))
                Text("Novi ekran")
            }
            Spacer(Modifier.height(10.dp))
            Text("Strelicama mijenjas redoslijed, prekidacem skrivas ekran. Oko prikazuje ekran odmah.", color = Sub, fontSize = 12.sp)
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
                    if (id >= 16) {
                        IconButton(onClick = {
                            scope.launch { vm.loadScreen(id - 16)?.let { onEdit(id - 16, it) } }
                        }) { Icon(Icons.Filled.Edit, "Uredi", tint = BlueLight) }
                        IconButton(onClick = { vm.deleteScreen(id - 16) }) { Icon(Icons.Filled.Delete, "Obrisi", tint = Red) }
                    }
                    IconButton(onClick = { vm.showPage(id) }, enabled = visible) {
                        Icon(Icons.Filled.Visibility, "Prikazi", tint = if (visible) BlueLight else Edge)
                    }
                    IconButton(
                        onClick = { order = order.toMutableList().also { it.add(idx - 1, it.removeAt(idx)) } },
                        enabled = visible && idx > 0,
                    ) { Icon(Icons.Filled.ArrowUpward, "Gore", tint = if (visible && idx > 0) TextC else Edge) }
                    IconButton(
                        onClick = { order = order.toMutableList().also { it.add(idx + 1, it.removeAt(idx)) } },
                        enabled = visible && idx < order.size - 1,
                    ) { Icon(Icons.Filled.ArrowDownward, "Dolje", tint = if (visible && idx < order.size - 1) TextC else Edge) }
                }
            }
            Spacer(Modifier.height(10.dp))
            Button(
                onClick = { vm.saveOrder(order) }, enabled = dirty,
                colors = ButtonDefaults.buttonColors(containerColor = Blue), modifier = Modifier.fillMaxWidth(),
            ) { Text("Spremi redoslijed") }
        }
        Spacer(Modifier.height(14.dp))
        BootCard(vm)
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
            SectionTitle("Slika pri paljenju")
            Text(
                "Odaberi sliku iz galerije. Aplikacija je izreze na krug kakav je zaslon i posalje je preko Bluetootha.",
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
                    Text(if (info?.bootCustom == true) "Vlastita slika\nje postavljena" else "Animacija paljenja\n(TT)", color = Sub, textAlign = TextAlign.Center)
                }
            }
            Spacer(Modifier.height(16.dp))
            OutlinedButton(
                onClick = { picker.launch(PickVisualMediaRequest(ActivityResultContracts.PickVisualMedia.ImageOnly)) },
                modifier = Modifier.fillMaxWidth(),
            ) { Text("Odaberi sliku") }
            Spacer(Modifier.height(8.dp))
            Button(
                onClick = { vm.uploadBootImage() }, enabled = preview != null,
                colors = ButtonDefaults.buttonColors(containerColor = Blue), modifier = Modifier.fillMaxWidth(),
            ) { Text("Posalji na zaslon") }
            if (info?.bootCustom == true) {
                Spacer(Modifier.height(8.dp))
                TextButton(onClick = { vm.restoreBootLogo() }, modifier = Modifier.fillMaxWidth()) {
                    Text("Vrati animaciju paljenja", color = Sub)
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
        Card {
            SectionTitle("Firmware zaslona")
            Row {
                Column(Modifier.weight(1f)) {
                    Text("NA ZASLONU", color = Sub, fontSize = 11.sp)
                    Text(current, color = TextC, fontSize = 20.sp, fontWeight = FontWeight.SemiBold)
                }
                Column(Modifier.weight(1f)) {
                    Text("NAJNOVIJA", color = Sub, fontSize = 11.sp)
                    Text(latest?.version ?: "...", color = if (newer) BlueLight else TextC, fontSize = 20.sp, fontWeight = FontWeight.SemiBold)
                }
            }
            Spacer(Modifier.height(14.dp))
            Button(
                onClick = { vm.updateFirmware() }, enabled = latest != null,
                colors = ButtonDefaults.buttonColors(containerColor = if (newer) Blue else Edge),
                modifier = Modifier.fillMaxWidth(),
            ) { Text(if (newer) "Nadogradi zaslon" else "Ponovno instaliraj") }
            Text("Nadogradnja ide preko Bluetootha (bez WiFija) i traje 1-2 minute. Drzi mobitel blizu zaslona.", color = Sub, fontSize = 12.sp)
        }
        Spacer(Modifier.height(14.dp))
        Card {
            SectionTitle("Postavke")
            OutlinedButton(onClick = { vm.syncTimeNow() }, modifier = Modifier.fillMaxWidth()) { Text("Postavi vrijeme s mobitela") }
            Spacer(Modifier.height(8.dp))
            OutlinedButton(onClick = { vm.reboot() }, modifier = Modifier.fillMaxWidth()) { Text("Ponovno pokreni zaslon") }
        }
        Spacer(Modifier.height(14.dp))
        Card {
            SectionTitle("Karta Hrvatske")
            Text(
                "Jedna datoteka (172 MB, OpenStreetMap). Preuzmi je, pa kopiraj ttmap-hr.bin iz Preuzimanja u korijen SD kartice zaslona (citac kartica ili OTG).",
                color = Sub, fontSize = 12.sp,
            )
            Spacer(Modifier.height(8.dp))
            Button(
                onClick = { vm.downloadMap() },
                colors = ButtonDefaults.buttonColors(containerColor = Blue), modifier = Modifier.fillMaxWidth(),
            ) { Text("Preuzmi kartu") }
            Text("Karta: \u00A9 OpenStreetMap contributors (ODbL)", color = Edge, fontSize = 11.sp)
        }
        Spacer(Modifier.height(14.dp))
        val aiKey by vm.aiKey.collectAsState()
        var keyText by remember(aiKey) { mutableStateOf(aiKey) }
        Card {
            SectionTitle("AI pomocnik")
            Text(
                "AI slaze ekrane prema tvom opisu. Treba mu Anthropic API kljuc (console.anthropic.com -> API Keys). Kljuc ostaje samo na ovom mobitelu.",
                color = Sub, fontSize = 12.sp,
            )
            Spacer(Modifier.height(8.dp))
            OutlinedTextField(
                value = keyText, onValueChange = { keyText = it }, singleLine = true,
                label = { Text("API kljuc (sk-ant-...)") }, modifier = Modifier.fillMaxWidth(),
            )
            Spacer(Modifier.height(8.dp))
            Button(
                onClick = { vm.setAiKey(keyText) }, enabled = keyText != aiKey,
                colors = ButtonDefaults.buttonColors(containerColor = Blue), modifier = Modifier.fillMaxWidth(),
            ) { Text(if (aiKey.isBlank()) "Spremi kljuc" else "Promijeni kljuc") }
        }
        Spacer(Modifier.height(14.dp))
        val latestApp by vm.latestApp.collectAsState()
        val myBuild = hr.scyde.ttgauge.BuildConfig.VERSION_CODE
        Card {
            SectionTitle("Aplikacija")
            Text("Verzija ${hr.scyde.ttgauge.BuildConfig.VERSION_NAME}", color = TextC)
            if ((latestApp ?: 0) > myBuild) {
                Text("Dostupna je nova verzija 1.0.${latestApp}", color = BlueLight, fontSize = 13.sp)
                Spacer(Modifier.height(8.dp))
                Button(
                    onClick = { vm.updateApp() },
                    colors = ButtonDefaults.buttonColors(containerColor = Blue), modifier = Modifier.fillMaxWidth(),
                ) { Text("Nadogradi aplikaciju") }
            } else {
                Text("Imas najnoviju verziju.", color = Sub, fontSize = 13.sp)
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
            if (j.done || j.error) TextButton(onClick = onClose) { Text("U redu", color = Blue) }
        },
    )
}
