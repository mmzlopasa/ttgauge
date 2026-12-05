package hr.scyde.ttgauge.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.aspectRatio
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
import androidx.compose.material.icons.filled.ChevronRight
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Icon
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Slider
import androidx.compose.material3.SliderDefaults
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.nativeCanvas
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import hr.scyde.ttgauge.GaugeTheme
import hr.scyde.ttgauge.MainViewModel
import hr.scyde.ttgauge.THEME_PRESETS
import kotlin.math.atan2
import kotlin.math.cos
import kotlin.math.hypot
import kotlin.math.roundToInt
import kotlin.math.sin

fun rgb(c: Int) = Color(0xFF000000.toInt() or (c and 0xFFFFFF))

private fun mix(a: Color, b: Color, t: Float) = Color(
    a.red + (b.red - a.red) * t, a.green + (b.green - a.green) * t, a.blue + (b.blue - a.blue) * t, 1f,
)

/** Dio zaslona koji se moze dodirnuti i urediti. */
private enum class Part(val label: String) {
    RING("Ring (scale)"), WARN("Red zone"), VALUE("Number and text"), TITLE("Title and icons"), DEEP("Scale end"), START("Scale start")
}

/** Isti izgled kao na zaslonu: segmentirani luk s prijelazom boja, crvena zona, broj, naslov, stupanj. */
@Composable
private fun ThemePreview(
    t: GaugeTheme, frac: Float, selected: Part?, onTap: ((Part) -> Unit)?, modifier: Modifier = Modifier, screen: Int = 0,
) {
    val tapMod = if (onTap == null) Modifier else Modifier.pointerInput(t, screen) {
                detectTapGestures { p ->
                    val cx = size.width / 2f
                    val cy = size.height / 2f
                    val r = size.width / 2f
                    val d = hypot(p.x - cx, p.y - cy) / r
                    val ang = Math.toDegrees(atan2((p.x - cx).toDouble(), -(p.y - cy).toDouble())).toFloat()
                    val part = when {
                        d > 0.74f && ang in 90f..140f -> Part.WARN
                        d > 0.74f && ang in -140f..-80f -> Part.START
                        d > 0.74f && ang in 40f..90f -> Part.DEEP
                        d > 0.74f -> Part.RING
                        p.y < cy - r * 0.42f -> Part.TITLE
                        else -> Part.VALUE
                    }
                    onTap?.invoke(part)
                }
            }
    Canvas(modifier.aspectRatio(1f).then(tapMod)) {
        val r = size.minDimension / 2f
        val c = Offset(size.width / 2f, size.height / 2f)
        drawCircle(Color.Black, r, c)
        drawCircle(Color(0xFF141A27), r - 2f, c, style = Stroke(4f))
        val accent = rgb(t.accent)
        val ice = rgb(t.ice)
        val deep = rgb(t.deep)
        val warn = rgb(t.warn)
        val redFrom = 6500f / 7000f
        val n = if (t.ring == 1) 72 else t.segN
        val rIn = r * (188f / 233f)
        val rOut = r * (226f / 233f)
        val w = if (t.ring == 1) r * 15f / 233f else r * t.segW / 233f
        val lit = (frac * n).roundToInt()
        // sjaj ispod upaljenog dijela
        if (t.glow > 0 && lit > 0) {
            drawArc(
                accent.copy(alpha = t.glow / 255f), startAngle = -225f, sweepAngle = 270f * lit / n, useCenter = false,
                topLeft = Offset(c.x - (rIn + rOut) / 2, c.y - (rIn + rOut) / 2),
                size = androidx.compose.ui.geometry.Size(rIn + rOut, rIn + rOut),
                style = Stroke(width = (rOut - rIn) + r * 14f / 233f),
            )
        }
        for (i in 0 until n) {
            val pos = (i + 0.5f) / n
            val deg = -135f + 270f * pos
            val rad = Math.toRadians(deg.toDouble())
            val s = sin(rad).toFloat()
            val co = -cos(rad).toFloat()
            val red = pos >= redFrom
            val k = if (redFrom < 1f) pos / redFrom else pos
            val on = i < lit
            val col = when {
                on && i == lit - 1 -> mix(if (red) Color(0xFFFF5A3C) else ice, Color.White, 0.65f)
                on && red -> mix(Color(0xFFFF5A2A), warn, ((pos - redFrom) / (1f - redFrom)).coerceIn(0f, 1f))
                on -> if (k < 0.5f) mix(ice, accent, k * 2f) else mix(accent, deep, (k - 0.5f) * 2f)
                red -> mix(Color.Black, warn, 0.16f)
                else -> mix(Color.Black, accent, 0.13f)
            }
            drawLine(col, Offset(c.x + s * rIn, c.y + co * rIn), Offset(c.x + s * rOut, c.y + co * rOut), strokeWidth = w)
        }
        // oznaka odabranog dijela
        if (selected != null) {
            drawCircle(Color.White.copy(alpha = 0.10f), r * 0.98f, c, style = Stroke(r * 0.02f))
        }
        val nc = drawContext.canvas.nativeCanvas
        fun txt(s: String, x: Float, y: Float, sizePx: Float, col: Color, bold: Boolean) {
            val p = android.graphics.Paint().apply {
                isAntiAlias = true
                color = android.graphics.Color.argb(255, (col.red * 255).toInt(), (col.green * 255).toInt(), (col.blue * 255).toInt())
                textSize = sizePx
                textAlign = android.graphics.Paint.Align.CENTER
                typeface = android.graphics.Typeface.create("sans-serif-condensed", if (bold) android.graphics.Typeface.BOLD else android.graphics.Typeface.NORMAL)
                letterSpacing = if (bold) 0f else 0.15f
            }
            nc.drawText(s, x, y, p)
        }
        val textCol = rgb(t.text)
        val dim = Color(0xFF8A93A6)
        val light = rgb(t.light)
        when (screen) {
            0 -> {
                txt("ENGINE", c.x, c.y - r * 0.50f, r * 0.10f, accent, true)
                txt("${(frac * 7000 / 10).roundToInt() * 10}", c.x, c.y - r * 0.02f, r * 0.42f, if (frac >= 6200f / 7000f) warn else textCol, true)
                txt("RPM", c.x, c.y + r * 0.13f, r * 0.07f, dim, false)
                val gw = r * 0.40f
                val gh = r * 0.43f
                drawRoundRect(
                    accent, topLeft = Offset(c.x - gw / 2, c.y + r * 0.22f), size = androidx.compose.ui.geometry.Size(gw, gh),
                    cornerRadius = androidx.compose.ui.geometry.CornerRadius(r * 0.09f), style = Stroke(r * 0.017f),
                )
                txt("3", c.x, c.y + r * 0.22f + gh * 0.78f, r * 0.30f, textCol, true)
            }
            1 -> {
                txt("CLOCK", c.x, c.y - r * 0.50f, r * 0.10f, accent, true)
                txt("14:32", c.x, c.y + r * 0.08f, r * 0.36f, textCol, true)
                txt("FRI  4 DEC", c.x, c.y + r * 0.28f, r * 0.08f, light, false)
                txt("OIL 92\u00B0", c.x, c.y + r * 0.50f, r * 0.08f, dim, false)
            }
            2 -> {
                txt("TEMPS", c.x, c.y - r * 0.50f, r * 0.10f, accent, true)
                listOf(Triple("OIL", "104", 0.72f), Triple("WATER", "90", 0.55f)).forEachIndexed { i, (n, v, f) ->
                    val y = c.y - r * 0.18f + i * r * 0.40f
                    txt(n, c.x - r * 0.30f, y, r * 0.07f, dim, false)
                    txt("$v\u00B0", c.x + r * 0.28f, y, r * 0.15f, if (i == 0 && f > 0.7f) warn else textCol, true)
                    val bw = r * 1.0f
                    drawRoundRect(Color(0xFF161D2E), Offset(c.x - bw / 2, y + r * 0.06f), androidx.compose.ui.geometry.Size(bw, r * 0.05f),
                        androidx.compose.ui.geometry.CornerRadius(r * 0.03f))
                    drawRoundRect(if (i == 0 && f > 0.7f) warn else accent, Offset(c.x - bw / 2, y + r * 0.06f),
                        androidx.compose.ui.geometry.Size(bw * f, r * 0.05f), androidx.compose.ui.geometry.CornerRadius(r * 0.03f))
                }
            }
            else -> {
                txt("LIVE DATA", c.x, c.y - r * 0.50f, r * 0.10f, accent, true)
                listOf("13.9" to "VOLT", "21" to "IAT \u00B0C", "0.98" to "LAMBDA", "6.4" to "IGN \u00B0").forEachIndexed { i, (v, n) ->
                    val x = c.x + (if (i % 2 == 0) -1 else 1) * r * 0.30f
                    val y = c.y - r * 0.05f + (i / 2) * r * 0.42f
                    txt(v, x, y, r * 0.20f, textCol, true)
                    txt(n, x, y + r * 0.10f, r * 0.06f, light, false)
                }
            }
        }
    }
}

@Composable
private fun Swatch(c: Int, size: Int = 28, onClick: (() -> Unit)? = null) {
    Box(
        Modifier.size(size.dp).clip(CircleShape).background(rgb(c)).border(1.dp, Color(0x55FFFFFF), CircleShape)
            .let { if (onClick != null) it.clickable { onClick() } else it },
    )
}

private val PALETTE = listOf(
    0x2E7BFF, 0x7FB2FF, 0xA9D6FF, 0x123C9C, 0x00B7FF, 0x00E5D0, 0x2FD66B, 0xA6FF3D,
    0xFFE14D, 0xFFC83D, 0xFF7A1A, 0xFF3B30, 0xFF2D2D, 0xFF2D6A, 0xFF4FD8, 0x8A5CFF,
    0xFFFFFF, 0xF4F6FA, 0xC9D2E0, 0x8A93A6, 0x3A4357, 0x6A7386, 0x8A1010, 0x0E6B30,
)

/** Odabir boje: gotove boje + nijansa/zasicenje/svjetlina. */
@Composable
fun ColorPickerDialog(title: String, start: Int, onDone: (Int) -> Unit, onCancel: () -> Unit) {
    val hsv = remember { FloatArray(3).also { android.graphics.Color.colorToHSV(0xFF000000.toInt() or start, it) } }
    var h by remember { mutableFloatStateOf(hsv[0]) }
    var s by remember { mutableFloatStateOf(hsv[1]) }
    var v by remember { mutableFloatStateOf(hsv[2]) }
    val cur = android.graphics.Color.HSVToColor(floatArrayOf(h, s, v)) and 0xFFFFFF
    AlertDialog(
        onDismissRequest = onCancel,
        containerColor = Panel,
        title = { Text(title, color = TextC) },
        text = {
            Column {
                Box(Modifier.fillMaxWidth().height(44.dp).clip(RoundedCornerShape(12.dp)).background(rgb(cur)))
                Spacer(Modifier.height(12.dp))
                PALETTE.chunked(8).forEach { row ->
                    Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
                        row.forEach { p ->
                            Swatch(p, 26) {
                                val a = FloatArray(3)
                                android.graphics.Color.colorToHSV(0xFF000000.toInt() or p, a)
                                h = a[0]; s = a[1]; v = a[2]
                            }
                        }
                    }
                    Spacer(Modifier.height(8.dp))
                }
                Text("Hue", color = Sub, fontSize = 12.sp)
                Slider(h, { h = it }, valueRange = 0f..360f, colors = SliderDefaults.colors(thumbColor = rgb(cur), activeTrackColor = rgb(cur)))
                Text("Saturation", color = Sub, fontSize = 12.sp)
                Slider(s, { s = it }, valueRange = 0f..1f, colors = SliderDefaults.colors(thumbColor = rgb(cur), activeTrackColor = rgb(cur)))
                Text("Brightness", color = Sub, fontSize = 12.sp)
                Slider(v, { v = it }, valueRange = 0f..1f, colors = SliderDefaults.colors(thumbColor = rgb(cur), activeTrackColor = rgb(cur)))
            }
        },
        confirmButton = { TextButton(onClick = { onDone(cur) }) { Text("OK", color = Blue) } },
        dismissButton = { TextButton(onClick = onCancel) { Text("Cancel", color = Sub) } },
    )
}

@Composable
private fun EditRow(title: String, sub: String, trailing: @Composable () -> Unit, onClick: () -> Unit) {
    Row(
        Modifier.fillMaxWidth().clip(RoundedCornerShape(14.dp)).clickable { onClick() }.padding(vertical = 12.dp, horizontal = 4.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Column(Modifier.weight(1f)) {
            Text(title, color = TextC, fontSize = 17.sp)
            Text(sub, color = Sub, fontSize = 13.sp)
        }
        trailing()
        Icon(Icons.Filled.ChevronRight, null, tint = Sub)
    }
}

@Composable
fun LookTab(vm: MainViewModel) {
    val cfg by vm.config.collectAsState()
    val saved = cfg?.theme ?: GaugeTheme()
    var t by remember(saved) { mutableStateOf(saved) }
    var part by remember { mutableStateOf<Part?>(null) }
    var screen by remember { mutableStateOf(0) }
    var picking by remember { mutableStateOf<Pair<String, (Int) -> Unit>?>(null) }
    var startColor by remember { mutableStateOf(0) }
    val live by vm.live.collectAsState()
    var day by remember(cfg) { mutableFloatStateOf((cfg?.day ?: 60).toFloat()) }
    var night by remember(cfg) { mutableFloatStateOf((cfg?.night ?: 15).toFloat()) }

    fun pick(title: String, cur: Int, set: (Int) -> Unit) {
        startColor = cur
        picking = title to set
    }

    fun openPart(p: Part) {
        part = p
        when (p) {
            Part.RING -> pick("Main scale colour", t.accent) { t = t.copy(accent = it) }
            Part.START -> pick("Scale start", t.ice) { t = t.copy(ice = it) }
            Part.DEEP -> pick("Scale end", t.deep) { t = t.copy(deep = it) }
            Part.WARN -> pick("Red zone and warnings", t.warn) { t = t.copy(warn = it) }
            Part.VALUE -> pick("Number and text", t.text) { t = t.copy(text = it) }
            Part.TITLE -> pick("Title and icons", t.accent) { t = t.copy(accent = it) }
        }
    }

    Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(16.dp)) {
        val frac = ((live?.rpm ?: 5530) / 7000f).coerceIn(0.05f, 1f)
        Box(Modifier.fillMaxWidth().padding(horizontal = 30.dp), contentAlignment = Alignment.Center) {
            ThemePreview(t, frac, part, { openPart(it) }, Modifier.fillMaxWidth(), screen = screen)
        }
        Spacer(Modifier.height(10.dp))
        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            listOf("Engine", "Clock", "Temps", "Data").forEachIndexed { i, n ->
                val sel = screen == i
                Box(
                    Modifier.weight(1f).clip(RoundedCornerShape(12.dp))
                        .background(if (sel) Blue.copy(alpha = 0.25f) else Color.Transparent)
                        .border(1.dp, if (sel) Blue else Edge, RoundedCornerShape(12.dp))
                        .clickable { screen = i }.padding(vertical = 9.dp),
                    contentAlignment = Alignment.Center,
                ) { Text(n, color = if (sel) TextC else Sub, fontSize = 13.sp) }
            }
        }
        Spacer(Modifier.height(10.dp))
        Text("The look applies to every screen on the gauge. Tap a part of the dial to change its colour.", color = TextC, fontSize = 15.sp)
        Spacer(Modifier.height(14.dp))
        RotationCard(vm)
        Spacer(Modifier.height(14.dp))

        Text("Themes", color = TextC, fontSize = 20.sp, fontWeight = FontWeight.SemiBold)
        Spacer(Modifier.height(8.dp))
        Row(Modifier.horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.spacedBy(10.dp)) {
            THEME_PRESETS.forEach { (name, p) ->
                val sel = p.accent == t.accent && p.warn == t.warn && p.ice == t.ice
                Column(
                    Modifier.clip(RoundedCornerShape(16.dp)).border(2.dp, if (sel) Blue else Edge, RoundedCornerShape(16.dp))
                        .clickable { t = p.copy(ring = t.ring, segN = t.segN, segW = t.segW, glow = t.glow) }.padding(10.dp),
                    horizontalAlignment = Alignment.CenterHorizontally,
                ) {
                    ThemePreview(p, 0.8f, null, null, Modifier.size(86.dp), screen = screen)
                    Spacer(Modifier.height(6.dp))
                    Text(name, color = if (sel) TextC else Sub, fontSize = 13.sp)
                }
            }
        }
        Spacer(Modifier.height(16.dp))

        Card {
            SectionTitle("Colours")
            EditRow("Main colour", "Scale, titles, icons", { Swatch(t.accent) }) { openPart(Part.RING) }
            EditRow("Scale start", "First segments", { Swatch(t.ice) }) { openPart(Part.START) }
            EditRow("Scale end", "Last blue segments", { Swatch(t.deep) }) { openPart(Part.DEEP) }
            EditRow("Light accent", "Marks, details", { Swatch(t.light) }) { pick("Light accent", t.light) { t = t.copy(light = it) } }
            EditRow("Warnings", "Red zone, SHIFT", { Swatch(t.warn) }) { openPart(Part.WARN) }
            EditRow("Text", "Big numbers", { Swatch(t.text) }) { openPart(Part.VALUE) }
        }
        Spacer(Modifier.height(14.dp))
        Card {
            SectionTitle("Scale")
            Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                listOf("Segments" to 0, "Solid arc" to 1).forEach { (n, v) ->
                    Box(
                        Modifier.weight(1f).clip(RoundedCornerShape(12.dp))
                            .background(if (t.ring == v) Blue.copy(alpha = 0.25f) else Color.Transparent)
                            .border(1.dp, if (t.ring == v) Blue else Edge, RoundedCornerShape(12.dp))
                            .clickable { t = t.copy(ring = v) }.padding(vertical = 12.dp),
                        contentAlignment = Alignment.Center,
                    ) { Text(n, color = if (t.ring == v) TextC else Sub) }
                }
            }
            if (t.ring == 0) {
                Spacer(Modifier.height(10.dp))
                Text("Segments: ${t.segN}", color = TextC)
                Slider(t.segN.toFloat(), { t = t.copy(segN = it.roundToInt()) }, valueRange = 24f..72f, steps = 47,
                    colors = SliderDefaults.colors(thumbColor = Blue, activeTrackColor = Blue))
                Text("Segment width: ${t.segW}", color = TextC)
                Slider(t.segW.toFloat(), { t = t.copy(segW = it.roundToInt()) }, valueRange = 3f..16f, steps = 12,
                    colors = SliderDefaults.colors(thumbColor = Blue, activeTrackColor = Blue))
            }
            Text("Glow: ${(t.glow * 100 / 255)} %", color = TextC)
            Slider(t.glow.toFloat(), { t = t.copy(glow = it.roundToInt()) }, valueRange = 0f..200f,
                colors = SliderDefaults.colors(thumbColor = Blue, activeTrackColor = Blue))
        }
        Spacer(Modifier.height(14.dp))
        val dirty = t != saved
        Button(
            onClick = { vm.applyTheme(t) }, enabled = dirty,
            colors = ButtonDefaults.buttonColors(containerColor = Blue), modifier = Modifier.fillMaxWidth().height(52.dp),
        ) { Text(if (dirty) "Apply to gauge" else "Look is applied", fontSize = 16.sp) }
        if (dirty) {
            TextButton(onClick = { t = saved }, modifier = Modifier.fillMaxWidth()) { Text("Revert", color = Sub) }
        }
        Text("The gauge restarts after applying (about 5 s).", color = Sub, fontSize = 12.sp)
        Spacer(Modifier.height(14.dp))

        Card {
            SectionTitle("Brightness")
            Text("Day: ${day.roundToInt()} %", color = TextC)
            Slider(
                value = day, onValueChange = { day = it }, valueRange = 5f..100f,
                onValueChangeFinished = { vm.setBrightness(day.roundToInt(), night.roundToInt()) },
                colors = SliderDefaults.colors(thumbColor = Blue, activeTrackColor = Blue),
            )
            Text("Night: ${night.roundToInt()} %", color = TextC)
            Slider(
                value = night, onValueChange = { night = it }, valueRange = 5f..100f,
                onValueChangeFinished = { vm.setBrightness(day.roundToInt(), night.roundToInt()) },
                colors = SliderDefaults.colors(thumbColor = Blue, activeTrackColor = Blue),
            )
            Text("The gauge switches between day and night brightness at sunrise and sunset.", color = Sub, fontSize = 12.sp)
        }
    }

    picking?.let { (title, set) ->
        ColorPickerDialog(title, startColor, { set(it); picking = null; part = null }, { picking = null; part = null })
    }
}


@Composable
private fun RotationCard(vm: MainViewModel) {
    val cfg by vm.config.collectAsState()
    var rot by remember(cfg?.rotX10) { mutableFloatStateOf((cfg?.rotX10 ?: 0) / 10f) }
    fun send(v: Float) = vm.setRotation((v * 10).roundToInt())
    Column(
        Modifier.fillMaxWidth().clip(RoundedCornerShape(18.dp)).background(Color(0xFF0E1320))
            .border(1.dp, Edge, RoundedCornerShape(18.dp)).padding(16.dp),
    ) {
        Text("SCREEN ROTATION", color = Sub, fontSize = 12.sp, letterSpacing = 1.5.sp)
        Text(
            "If the gauge sits a little crooked in the vent, turn the picture here. Touch follows the rotation.",
            color = Sub, fontSize = 12.sp,
        )
        Spacer(Modifier.height(6.dp))
        Row(verticalAlignment = Alignment.CenterVertically) {
            OutlinedButton(onClick = { rot = (rot - 0.5f).coerceAtLeast(-20f); send(rot) }) { Text("-", color = TextC) }
            Text(
                String.format(java.util.Locale.US, "%+.1f\u00B0", rot), color = TextC, fontSize = 20.sp,
                fontWeight = FontWeight.SemiBold, textAlign = androidx.compose.ui.text.style.TextAlign.Center,
                modifier = Modifier.weight(1f),
            )
            OutlinedButton(onClick = { rot = (rot + 0.5f).coerceAtMost(20f); send(rot) }) { Text("+", color = TextC) }
        }
        Slider(
            rot, { rot = (it * 2).roundToInt() / 2f }, valueRange = -20f..20f, steps = 79,
            onValueChangeFinished = { send(rot) },
            colors = SliderDefaults.colors(thumbColor = Blue, activeTrackColor = Blue),
        )
        Row(verticalAlignment = Alignment.CenterVertically) {
            TextButton(onClick = { rot = 0f; send(0f) }) { Text("Reset to 0\u00B0", color = BlueLight) }
            Spacer(Modifier.weight(1f))
            TextButton(onClick = { vm.refreshInfo() }) { Text("Check", color = BlueLight) }
        }
        val info by vm.info.collectAsState()
        val i = info
        val st = when (i?.rotState) {
            null -> "gauge not connected"
            -9 -> "gauge firmware ${i.fw} is too old - update the gauge"
            -2 -> "display hook failed"
            -1 -> "not enough memory"
            0 -> "off"
            else -> "active, ${i.rotFrames} frames"
        }
        Text("Gauge ${i?.fw ?: "?"}: rotation $st (draws ${i?.rotCalls ?: 0})", color = Sub, fontSize = 11.sp)
    }
}
