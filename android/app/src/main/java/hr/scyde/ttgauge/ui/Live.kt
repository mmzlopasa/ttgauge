package hr.scyde.ttgauge.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import hr.scyde.ttgauge.LiveData
import hr.scyde.ttgauge.MainViewModel
import hr.scyde.ttgauge.PAGE_LABELS_HR
import java.util.Locale
import kotlin.math.abs
import kotlin.math.roundToInt

private fun f(v: Float, d: Int) = String.format(Locale.US, "%.${d}f", v)

private val CARD = listOf("N", "NE", "E", "SE", "S", "SW", "W", "NW")

@Composable
private fun Tile(label: String, value: String, unit: String = "", modifier: Modifier = Modifier, col: Color = TextC) {
    Column(
        modifier.clip(RoundedCornerShape(14.dp)).background(Color(0xFF070B14)).border(1.dp, Edge, RoundedCornerShape(14.dp))
            .padding(horizontal = 10.dp, vertical = 9.dp),
    ) {
        Text(label.uppercase(), color = Sub, fontSize = 10.sp, letterSpacing = 1.sp, maxLines = 1)
        Row(verticalAlignment = Alignment.Bottom) {
            Text(value, color = col, fontSize = 21.sp, fontWeight = FontWeight.Bold, maxLines = 1)
            if (unit.isNotEmpty()) {
                Spacer(Modifier.width(3.dp))
                Text(unit, color = Sub, fontSize = 11.sp, modifier = Modifier.padding(bottom = 3.dp))
            }
        }
    }
}

@Composable
private fun TileRow(vararg t: Triple<String, String, String>, colors: List<Color> = emptyList()) {
    Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        t.forEachIndexed { i, (l, v, u) -> Tile(l, v, u, Modifier.weight(1f), colors.getOrElse(i) { TextC }) }
        repeat(3 - t.size) { Spacer(Modifier.weight(1f)) }
    }
    Spacer(Modifier.height(8.dp))
}

@Composable
private fun Section(title: String, content: @Composable () -> Unit) {
    Spacer(Modifier.height(14.dp))
    Text(title.uppercase(), color = Blue, fontSize = 13.sp, fontWeight = FontWeight.SemiBold, letterSpacing = 2.sp)
    Spacer(Modifier.height(8.dp))
    content()
}

private fun tempCol(c: Float, warn: Float) = when {
    c >= warn -> Red
    c < 60f -> Color(0xFF8FB8FF)
    else -> TextC
}

@Composable
fun LiveDashboard(vm: MainViewModel) {
    val live by vm.live.collectAsState()
    val cfg by vm.config.collectAsState()
    val customs by vm.customs.collectAsState()
    val d = live ?: LiveData()

    Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(16.dp)) {
        // veliki okretomjer kao na zaslonu
        Box(Modifier.fillMaxWidth().height(250.dp), contentAlignment = Alignment.Center) {
            GaugeRing(d.rpm / 7000f, Modifier.size(250.dp), redFrom = 6500f / 7000f)
            Column(horizontalAlignment = Alignment.CenterHorizontally) {
                val shift = d.rpm >= (if (d.oilC < (cfg?.coldOil ?: 70)) cfg?.shiftCold ?: 4500 else cfg?.shift ?: 6200)
                Text("${(d.rpm / 10) * 10}", color = if (shift) Red else TextC, fontSize = 56.sp, fontWeight = FontWeight.Bold)
                Text("RPM", color = Sub, letterSpacing = 3.sp, fontSize = 12.sp)
                Spacer(Modifier.height(6.dp))
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text("${d.speedKmh.roundToInt()}", color = TextC, fontSize = 22.sp, fontWeight = FontWeight.SemiBold)
                    Text(" km/h   ", color = Sub, fontSize = 12.sp)
                    Text(
                        if (d.gear <= 0) "N" else "${d.gear}",
                        color = TextC, fontSize = 22.sp, fontWeight = FontWeight.Bold,
                        modifier = Modifier.border(2.dp, if (shift) Red else Blue, RoundedCornerShape(8.dp)).padding(horizontal = 10.dp),
                    )
                }
            }
        }
        if (d.demo) {
            Text("Demo drive (no data from the car yet)", color = Sub, fontSize = 12.sp, modifier = Modifier.align(Alignment.CenterHorizontally))
        }

        // izbor ekrana na zaslonu
        Spacer(Modifier.height(10.dp))
        Text("SCREEN ON THE GAUGE", color = Sub, fontSize = 11.sp, letterSpacing = 1.sp)
        Spacer(Modifier.height(6.dp))
        Row(Modifier.horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            (cfg?.order ?: emptyList()).forEach { id ->
                val name = if (id < 16) PAGE_LABELS_HR.getOrElse(id) { "Screen $id" } else (customs[id - 16] ?: "Custom")
                val sel = d.page == id
                Text(
                    name, color = if (sel) Color.White else Sub, fontSize = 14.sp,
                    modifier = Modifier.clip(RoundedCornerShape(50)).background(if (sel) Blue else Panel)
                        .border(1.dp, if (sel) Blue else Edge, RoundedCornerShape(50))
                        .clickable { vm.showPage(id) }.padding(horizontal = 14.dp, vertical = 8.dp),
                )
            }
        }

        Section("Engine") {
            TileRow(
                Triple("Load", "${d.loadPct}", "%"), Triple("Throttle", "${d.throttlePct}", "%"), Triple("Pedal", "${d.pedalPct}", "%"),
            )
            TileRow(
                Triple("Torque", "${d.torqueNm}", "Nm"), Triple("Power", "${d.powerKs}", "KS"),
                Triple("Vacuum", f((d.mapKpa - 100f) / 100f, 2), "bar"),
            )
        }
        Section("Oil & water") {
            TileRow(
                Triple("Oil", "${d.oilC.roundToInt()}", "°C"), Triple("Water", "${d.coolantC.roundToInt()}", "°C"),
                Triple("Intake", "${d.intakeC.roundToInt()}", "°C"),
                colors = listOf(tempCol(d.oilC, 125f), tempCol(d.coolantC, 110f), TextC),
            )
        }
        Section("Exhaust") {
            val cc = when {
                d.catC >= 880 -> Red
                d.catC >= 750 -> Color(0xFFFF8A1E)
                else -> TextC
            }
            TileRow(
                Triple("Catalyst", "${d.catC}", "°C"), Triple("AFR", f(d.lambda * 14.7f, 1), ""), Triple("Lambda", f(d.lambda, 2), ""),
                colors = listOf(cc),
            )
        }
        Section("Fueling") {
            TileRow(
                Triple("Target λ", f(d.lambdaTarget, 2), ""), Triple("STFT", f(d.stft, 1), "%"), Triple("LTFT", f(d.ltft, 1), "%"),
            )
            TileRow(Triple("Air flow", f(d.mafGs, 0), "g/s"), Triple("Battery", f(d.batteryV, 1), "V"))
        }
        Section("Ignition & knock") {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Tile("Timing", f(d.ignDeg, 1), "° BTDC", Modifier.width(120.dp))
                Spacer(Modifier.width(12.dp))
                Row(Modifier.weight(1f).height(70.dp), horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.Bottom) {
                    d.knock.forEachIndexed { i, k ->
                        val sev = when {
                            k > -0.05f -> 0
                            k > -1.55f -> 1
                            else -> 2
                        }
                        val col = listOf(Blue, Color(0xFFFFA020), Red)[sev]
                        Column(Modifier.weight(1f).fillMaxHeight(), horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.Bottom) {
                            Box(
                                Modifier.fillMaxWidth().height((8 + (abs(k) / 6f * 40)).dp).clip(RoundedCornerShape(4.dp)).background(col),
                            )
                            Text("${i + 1}", color = Sub, fontSize = 11.sp)
                        }
                    }
                }
            }
        }
        Section("G-force") {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Canvas(Modifier.size(120.dp)) {
                    val r = size.minDimension / 2
                    val c = Offset(size.width / 2, size.height / 2)
                    drawCircle(Edge, r, c, style = Stroke(2f))
                    drawCircle(Edge, r / 2, c, style = Stroke(1.5f))
                    drawLine(Edge, Offset(c.x - r, c.y), Offset(c.x + r, c.y))
                    drawLine(Edge, Offset(c.x, c.y - r), Offset(c.x, c.y + r))
                    val bx = (d.gLat.coerceIn(-1.15f, 1.15f) / 1.15f) * r
                    val by = (-d.gLon.coerceIn(-1.15f, 1.15f) / 1.15f) * r
                    drawCircle(Red.copy(alpha = 0.25f), 16f, Offset(c.x + bx, c.y + by))
                    drawCircle(Red, 9f, Offset(c.x + bx, c.y + by))
                }
                Spacer(Modifier.width(12.dp))
                Column(Modifier.weight(1f)) {
                    TileRow(Triple("Lateral", f(abs(d.gLat), 2), "g"), Triple("Long.", f(abs(d.gLon), 2), "g"))
                    Tile("Total", f(kotlin.math.hypot(d.gLat, d.gLon), 2), "g", Modifier.fillMaxWidth())
                }
            }
        }
        Section("GPS") {
            val st = when {
                !d.gpsPresent -> "No GPS"
                !d.gpsFix -> "Searching (${d.sats} sats)"
                else -> "Fix, ${d.sats} satellites"
            }
            Text(st, color = if (d.gpsFix) BlueLight else Color(0xFFFFB020), fontSize = 13.sp)
            Spacer(Modifier.height(6.dp))
            val hd = d.course.roundToInt() % 360
            TileRow(
                Triple("GPS speed", "${d.gpsSpeed.roundToInt()}", "km/h"), Triple("Heading", "${CARD[((hd + 22) % 360) / 45]} $hd°", ""),
                Triple("Altitude", if (d.gpsFix) "${d.altM}" else "--", "m"),
            )
            if (d.gpsFix) {
                Text(String.format(Locale.US, "%.5f, %.5f", d.lat, d.lon), color = Sub, fontSize = 12.sp)
            }
        }
        Section("Ghost") {
            TileRow(
                Triple("Points", "${d.ghostPts}", ""), Triple("Level", "${1 + d.ghostPts / 1000}", ""),
                Triple("Pull", if (d.pullActive) "LIVE" else "--", ""),
                colors = listOf(BlueLight, TextC, if (d.pullActive) Red else Sub),
            )
        }
        Spacer(Modifier.height(20.dp))
    }
}
