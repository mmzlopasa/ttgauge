package hr.scyde.ttgauge.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import hr.scyde.ttgauge.LiveData
import hr.scyde.ttgauge.ScreenDef
import hr.scyde.ttgauge.builtinAsCustom
import java.time.LocalDateTime
import java.time.format.DateTimeFormatter
import java.util.Locale
import kotlin.math.cos
import kotlin.math.hypot
import kotlin.math.roundToInt
import kotlin.math.sin

/** Ugradeni ekrani koji nisu obican raspored podataka (sat, G-sila, GPS...). */
val SPECIAL_PAGES = setOf(0, 7, 8, 9, 10, 11, 12, 13)

private fun f(v: Float, d: Int) = String.format(Locale.US, "%.${d}f", v)

@Composable
private fun Title(t: String) {
    Text(t, color = Blue, fontSize = 12.sp, letterSpacing = 2.sp, fontWeight = FontWeight.SemiBold)
}

@Composable
private fun Big(v: String, col: Color = TextC, size: Int = 46) {
    Text(v, color = col, fontSize = size.sp, fontWeight = FontWeight.Bold)
}

@Composable
private fun Small(t: String, col: Color = Sub) {
    Text(t, color = col, fontSize = 10.sp, letterSpacing = 1.5.sp)
}

/**
 * Pribliznа slika ekrana koji je trenutno na zaslonu.
 * id < 16: ugradeni ekran, id >= 16: vlastiti ekran (custom mora biti ucitan).
 */
@Composable
fun GaugeMirror(id: Int, d: LiveData, custom: ScreenDef?, modifier: Modifier = Modifier, shiftRpm: Int = 6200) {
    if (id >= 16) {
        if (custom != null) ScreenPreview(custom, d, modifier)
        else Box(modifier.clip(CircleShape).background(Color.Black).border(3.dp, Color(0xFF141A27), CircleShape), contentAlignment = Alignment.Center) {
            Small("LOADING SCREEN...")
        }
        return
    }
    if (id !in SPECIAL_PAGES && id != 1) {
        ScreenPreview(builtinAsCustom(id), d, modifier)
        return
    }
    Box(
        modifier.clip(CircleShape).background(Color.Black).border(3.dp, Color(0xFF141A27), CircleShape),
        contentAlignment = Alignment.Center,
    ) {
        when (id) {
            1 -> {
                GaugeRing(d.rpm / 7000f, Modifier.fillMaxSize().padding(4.dp), redFrom = 6500f / 7000f)
                Column(horizontalAlignment = Alignment.CenterHorizontally) {
                    Title("ENGINE")
                    Big("${(d.rpm / 10) * 10}", if (d.rpm >= shiftRpm) Red else TextC, 50)
                    Small("RPM")
                    Spacer(Modifier.height(6.dp))
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        Text("${d.speedKmh.roundToInt()}", color = TextC, fontSize = 20.sp, fontWeight = FontWeight.SemiBold)
                        Text(" km/h  ", color = Sub, fontSize = 11.sp)
                        Text(
                            if (d.gear <= 0) "N" else "${d.gear}", color = TextC, fontSize = 20.sp, fontWeight = FontWeight.Bold,
                            modifier = Modifier.border(2.dp, if (d.rpm >= shiftRpm) Red else Blue, RoundedCornerShape(8.dp)).padding(horizontal = 9.dp),
                        )
                    }
                }
            }
            0 -> {
                val now = LocalDateTime.now()
                Canvas(Modifier.fillMaxSize().padding(10.dp)) {
                    val r = size.minDimension / 2
                    val c = Offset(size.width / 2, size.height / 2)
                    for (i in 0 until 60) {
                        val a = Math.toRadians(i * 6.0)
                        val major = i % 5 == 0
                        val r0 = r * if (major) 0.86f else 0.92f
                        drawLine(
                            if (major) BlueLight else Color(0xFF2A3550),
                            Offset(c.x + r0 * sin(a).toFloat(), c.y - r0 * cos(a).toFloat()),
                            Offset(c.x + r * sin(a).toFloat(), c.y - r * cos(a).toFloat()),
                            strokeWidth = if (major) 4f else 2f,
                        )
                    }
                    val sec = Math.toRadians(now.second * 6.0)
                    drawLine(Red, c, Offset(c.x + r * 0.82f * sin(sec).toFloat(), c.y - r * 0.82f * cos(sec).toFloat()), 3f, StrokeCap.Round)
                }
                Column(horizontalAlignment = Alignment.CenterHorizontally) {
                    Title("CLOCK")
                    Big(now.format(DateTimeFormatter.ofPattern("HH:mm")), size = 50)
                    Small(now.format(DateTimeFormatter.ofPattern("EEE d MMM", Locale.ENGLISH)).uppercase(), BlueLight)
                    Spacer(Modifier.height(6.dp))
                    Small("OIL ${d.oilC.roundToInt()}°   WATER ${d.coolantC.roundToInt()}°")
                }
            }
            7 -> Column(horizontalAlignment = Alignment.CenterHorizontally) {
                Title("0-100 KM/H")
                Big("${d.speedKmh.roundToInt()}", size = 54)
                Small("KM/H")
                Spacer(Modifier.height(8.dp))
                Small(if (d.speedKmh < 1f) "READY - LAUNCH WHEN YOU WANT" else "MEASURING", if (d.speedKmh < 1f) BlueLight else Red)
            }
            8 -> {
                Canvas(Modifier.fillMaxSize().padding(26.dp)) {
                    val r = size.minDimension / 2
                    val c = Offset(size.width / 2, size.height / 2)
                    drawCircle(Color(0xFF1B2438), r, c, style = Stroke(3f))
                    drawCircle(Color(0xFF1B2438), r / 2, c, style = Stroke(2f))
                    drawLine(Color(0xFF1B2438), Offset(c.x - r, c.y), Offset(c.x + r, c.y), 2f)
                    drawLine(Color(0xFF1B2438), Offset(c.x, c.y - r), Offset(c.x, c.y + r), 2f)
                    val bx = d.gLat.coerceIn(-1.2f, 1.2f) / 1.2f * r
                    val by = -d.gLon.coerceIn(-1.2f, 1.2f) / 1.2f * r
                    drawCircle(Red.copy(alpha = 0.25f), 22f, Offset(c.x + bx, c.y + by))
                    drawCircle(Red, 12f, Offset(c.x + bx, c.y + by))
                }
                Column(horizontalAlignment = Alignment.CenterHorizontally, modifier = Modifier.padding(top = 120.dp)) {
                    Big(f(hypot(d.gLat, d.gLon), 2), size = 26)
                    Small("G")
                }
                Box(Modifier.fillMaxSize().padding(top = 14.dp), contentAlignment = Alignment.TopCenter) { Title("G-FORCE") }
            }
            9 -> Column(horizontalAlignment = Alignment.CenterHorizontally) {
                Title("GHOST")
                Canvas(Modifier.size(90.dp)) {
                    val w = size.width
                    val h = size.height
                    val p = Path().apply {
                        moveTo(w * 0.15f, h * 0.95f)
                        lineTo(w * 0.15f, h * 0.45f)
                        cubicTo(w * 0.15f, h * 0.05f, w * 0.85f, h * 0.05f, w * 0.85f, h * 0.45f)
                        lineTo(w * 0.85f, h * 0.95f)
                        lineTo(w * 0.72f, h * 0.84f); lineTo(w * 0.6f, h * 0.95f); lineTo(w * 0.5f, h * 0.84f)
                        lineTo(w * 0.4f, h * 0.95f); lineTo(w * 0.28f, h * 0.84f); close()
                    }
                    drawPath(p, Color(0xFF05070C))
                    drawPath(p, Blue, style = Stroke(5f))
                    drawCircle(BlueLight, w * 0.06f, Offset(w * 0.38f, h * 0.45f))
                    drawCircle(BlueLight, w * 0.06f, Offset(w * 0.62f, h * 0.45f))
                }
                Big("${d.ghostPts}", size = 30)
                Small("POINTS  -  LEVEL ${1 + d.ghostPts / 1000}", BlueLight)
                Spacer(Modifier.height(4.dp))
                Small(if (d.oilC < 70f) "COLD OIL" else "WARM OIL", if (d.oilC < 70f) Color(0xFF8FB8FF) else Sub)
            }
            10 -> {
                Canvas(Modifier.fillMaxSize().padding(6.dp)) {
                    val r = size.minDimension / 2
                    val c = Offset(size.width / 2, size.height / 2)
                    for (i in 0 until 36) {
                        val a = Math.toRadians(i * 10.0 - d.course)
                        val major = i % 9 == 0
                        val r0 = r * if (major) 0.86f else 0.92f
                        drawLine(
                            if (major) Blue else Color(0xFF1A2C52),
                            Offset(c.x + r0 * sin(a).toFloat(), c.y - r0 * cos(a).toFloat()),
                            Offset(c.x + r * sin(a).toFloat(), c.y - r * cos(a).toFloat()),
                            strokeWidth = if (major) 5f else 3f,
                        )
                    }
                }
                Column(horizontalAlignment = Alignment.CenterHorizontally) {
                    Title("GPS")
                    Big("${if (d.gpsFix) d.gpsSpeed.roundToInt() else 0}", if (d.gpsFix) TextC else Sub, 48)
                    Small("KM/H")
                    Spacer(Modifier.height(6.dp))
                    val st = when {
                        !d.gpsPresent -> "NO GPS"
                        !d.gpsFix -> "SEARCHING  ${d.sats} SAT"
                        else -> "${d.sats} SAT   ${d.altM} M"
                    }
                    Small(st, if (!d.gpsPresent) Red else if (!d.gpsFix) Color(0xFFFFB020) else BlueLight)
                }
            }
            11 -> Column(horizontalAlignment = Alignment.CenterHorizontally) {
                Title("MAP")
                Spacer(Modifier.height(6.dp))
                Canvas(Modifier.size(110.dp)) {
                    drawRect(Color(0xFF15171C))
                    drawLine(Color(0xFFB8BCC6), Offset(0f, size.height * 0.6f), Offset(size.width, size.height * 0.35f), 7f)
                    drawLine(Color(0xFF8A8F99), Offset(size.width * 0.3f, 0f), Offset(size.width * 0.45f, size.height), 4f)
                    val p = Path().apply {
                        moveTo(size.width / 2, size.height / 2 - 14f); lineTo(size.width / 2 + 10f, size.height / 2 + 10f)
                        lineTo(size.width / 2, size.height / 2 + 4f); lineTo(size.width / 2 - 10f, size.height / 2 + 10f); close()
                    }
                    drawPath(p, Red)
                }
                Spacer(Modifier.height(6.dp))
                Small(if (d.gpsFix) "${d.gpsSpeed.roundToInt()} KM/H" else "WAITING FOR GPS", if (d.gpsFix) TextC else Color(0xFFFFB020))
            }
            12 -> Column(horizontalAlignment = Alignment.CenterHorizontally) {
                Title("DYNO")
                Canvas(Modifier.size(150.dp, 80.dp)) {
                    val pts = (0..20).map { i ->
                        val x = i / 20f
                        Offset(x * size.width, size.height * (1f - (sin(x * 2.6f) * 0.85f).coerceAtLeast(0.05f)))
                    }
                    for (i in 1 until pts.size) drawLine(Red, pts[i - 1], pts[i], 4f, StrokeCap.Round)
                }
                Big("${if (d.powerKs > 0) d.powerKs else (d.torqueNm * d.rpm / 7023.5f).roundToInt()}", size = 34)
                Small("KS  -  ${d.torqueNm} NM")
                Spacer(Modifier.height(4.dp))
                Small(if (d.pullActive) "PULL RECORDING" else "FULL THROTTLE IN 3RD TO MEASURE", if (d.pullActive) Red else Sub)
            }
            13 -> Column(horizontalAlignment = Alignment.CenterHorizontally) {
                Title("TOP PULLS")
                Spacer(Modifier.height(8.dp))
                listOf("1.", "2.", "3.").forEach { n ->
                    Row(Modifier.width(150.dp).padding(vertical = 3.dp), horizontalArrangement = Arrangement.SpaceBetween) {
                        Text(n, color = Sub, fontSize = 13.sp)
                        Text("-- KS", color = TextC, fontSize = 13.sp, fontWeight = FontWeight.SemiBold)
                    }
                }
                Spacer(Modifier.height(4.dp))
                Small("SEE HISTORY TAB", BlueLight)
            }
        }
    }
}

/** Kratko objasnjenje sto se moze uredivati na posebnim ugradenim ekranima. */
fun specialPageNote(id: Int): String = when (id) {
    0 -> "The clock is a special screen. You can hide it, move it, or replace it below with your own layout."
    7 -> "0-100 is measured automatically. You can replace it below with your own layout."
    8 -> "G-force uses the motion sensor. You can replace it below with your own layout."
    9 -> "Ghost is the mascot screen. You can replace it below with your own layout."
    10 -> "The GPS screen shows the compass and GPS speed. You can replace it below with your own layout."
    11 -> "The map comes from the SD card. You can replace it below with your own layout."
    12, 13 -> "Dyno and pulls are measured automatically. You can replace this screen below with your own layout."
    else -> ""
}
