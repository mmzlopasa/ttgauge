package hr.scyde.ttgauge.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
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
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Slider
import androidx.compose.material3.SliderDefaults
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import hr.scyde.ttgauge.MainViewModel
import kotlin.math.roundToInt

/* ---------------- Auto ---------------- */

@Composable
fun CarTab(vm: MainViewModel) {
    val cfg by vm.config.collectAsState()
    val live by vm.live.collectAsState()
    var warm by remember(cfg) { mutableFloatStateOf((cfg?.shift ?: 6200).toFloat()) }
    var cold by remember(cfg) { mutableFloatStateOf((cfg?.shiftCold ?: 4500).toFloat()) }
    var coldOil by remember(cfg) { mutableFloatStateOf((cfg?.coldOil ?: 70).toFloat()) }
    fun send() = vm.setShift(warm.roundToInt(), cold.roundToInt(), coldOil.roundToInt())

    Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(16.dp)) {
        Card {
            SectionTitle("Audi TT 8J  3.2 V6 (BUB)")
            Text("Redline 6500 rpm, scale ends at 7000 rpm.", color = Sub, fontSize = 13.sp)
        }
        Spacer(Modifier.height(14.dp))
        Card {
            SectionTitle("Shift light")
            Text("Warm oil: ${(warm / 100).roundToInt() * 100} rpm", color = TextC)
            Slider(
                warm, { warm = it }, valueRange = 3000f..7000f, steps = 39, onValueChangeFinished = { send() },
                colors = SliderDefaults.colors(thumbColor = Blue, activeTrackColor = Blue),
            )
            Text("Cold oil: ${(cold / 100).roundToInt() * 100} rpm", color = TextC)
            Slider(
                cold, { cold = it }, valueRange = 2500f..6000f, steps = 34, onValueChangeFinished = { send() },
                colors = SliderDefaults.colors(thumbColor = Color(0xFF8FB8FF), activeTrackColor = Color(0xFF8FB8FF)),
            )
            Text("Oil is cold below: ${coldOil.roundToInt()} °C", color = TextC)
            Slider(
                coldOil, { coldOil = it }, valueRange = 40f..100f, steps = 59, onValueChangeFinished = { send() },
                colors = SliderDefaults.colors(thumbColor = Blue, activeTrackColor = Blue),
            )
            Text(
                "On a cold engine SHIFT comes earlier, and the screen flashes 500 rpm above it. " +
                    "The mascot gets angry if you rev high on cold oil.",
                color = Sub, fontSize = 12.sp,
            )
            val oil = live?.oilC
            if (oil != null) {
                Spacer(Modifier.height(6.dp))
                Text("Oil now: ${oil.roundToInt()} °C", color = if (oil < coldOil) Color(0xFF8FB8FF) else BlueLight, fontSize = 13.sp)
            }
        }
        Spacer(Modifier.height(14.dp))
        Card {
            SectionTitle("Car data")
            Row(verticalAlignment = Alignment.CenterVertically) {
                Column(Modifier.weight(1f)) {
                    Text("Demo drive", color = TextC)
                    Text("Simulated data until the gauge is wired to CAN", color = Sub, fontSize = 12.sp)
                }
                Switch(
                    checked = cfg?.demo ?: true, onCheckedChange = { vm.setDemo(it) },
                    colors = SwitchDefaults.colors(checkedTrackColor = Blue),
                )
            }
        }
        Spacer(Modifier.height(14.dp))
        Card {
            SectionTitle("Fault codes (DTC)")
            Text(
                "Read and clear engine fault codes over CAN, here and on the Android Auto screen. " +
                    "Turns on once the CAN module is wired.",
                color = Sub, fontSize = 13.sp,
            )
        }
    }
}

/* ---------------- Povijest ---------------- */

private fun fmtMs(ms: Int) = if (ms <= 0) "--" else "${ms / 1000}.${((ms % 1000) / 10).toString().padStart(2, '0')}"

@Composable
private fun BigStat(label: String, value: String, unit: String, modifier: Modifier = Modifier, col: Color = TextC) {
    Column(
        modifier.clip(RoundedCornerShape(18.dp)).background(Panel).border(1.dp, Edge, RoundedCornerShape(18.dp)).padding(14.dp),
    ) {
        Text(label.uppercase(), color = Sub, fontSize = 11.sp, letterSpacing = 1.sp)
        Row(verticalAlignment = Alignment.Bottom) {
            Text(value, color = col, fontSize = 28.sp, fontWeight = FontWeight.Bold)
            Spacer(Modifier.width(4.dp))
            Text(unit, color = Sub, fontSize = 13.sp, modifier = Modifier.padding(bottom = 5.dp))
        }
    }
}

@Composable
fun HistoryTab(vm: MainViewModel) {
    val st by vm.stats.collectAsState()
    LaunchedEffect(Unit) { vm.loadStats() }
    val s = st

    Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(16.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text("History", color = TextC, fontSize = 22.sp, fontWeight = FontWeight.SemiBold, modifier = Modifier.weight(1f))
            IconButton(onClick = { vm.loadStats() }) { Icon(Icons.Filled.Refresh, "Refresh", tint = BlueLight) }
        }
        Spacer(Modifier.height(8.dp))
        LapCard(vm)
        Spacer(Modifier.height(14.dp))
        Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
            BigStat("0-100 km/h", fmtMs(s?.t0100 ?: 0), "s", Modifier.weight(1f), Color(0xFF3CFF6E))
            BigStat("100-200 km/h", fmtMs(s?.t100200 ?: 0), "s", Modifier.weight(1f), Color(0xFF3CFF6E))
        }
        Spacer(Modifier.height(10.dp))
        Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
            BigStat("Ghost points", "${s?.ghostPts ?: 0}", "", Modifier.weight(1.3f), BlueLight)
            BigStat("Level", "${1 + (s?.ghostPts ?: 0) / 1000}", "", Modifier.weight(0.8f))
            BigStat("Medals", "${s?.ghostMedals ?: 0}", "", Modifier.weight(0.9f))
        }
        Spacer(Modifier.height(16.dp))
        Card {
            SectionTitle("Top pulls")
            val pulls = s?.pulls.orEmpty()
            if (pulls.isEmpty()) {
                Text("No pulls yet. Full throttle in one gear from low rpm to the redline.", color = Sub, fontSize = 13.sp)
            }
            val medal = listOf(Color(0xFFFFC83D), Color(0xFFC9D2E0), Color(0xFFE08A4F))
            pulls.forEachIndexed { i, p ->
                Row(
                    Modifier.fillMaxWidth().padding(vertical = 5.dp).clip(RoundedCornerShape(14.dp))
                        .border(1.5.dp, medal.getOrElse(i) { Edge }, RoundedCornerShape(14.dp)).padding(12.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Box(Modifier.size(34.dp).clip(CircleShape).background(medal.getOrElse(i) { Edge }.copy(alpha = 0.2f)), contentAlignment = Alignment.Center) {
                        Text("${i + 1}", color = medal.getOrElse(i) { Sub }, fontWeight = FontWeight.Bold, fontSize = 18.sp)
                    }
                    Spacer(Modifier.width(12.dp))
                    Column(Modifier.weight(1f)) {
                        Text("${p.ks} KS @ ${p.ksRpm}   ${p.nm} Nm @ ${p.nmRpm}", color = TextC, fontWeight = FontWeight.SemiBold)
                        Text(
                            "${p.r0}-${p.r1} o/min   ${p.s0}-${p.s1} km/h   paljenje ${String.format(java.util.Locale.US, "%.1f", p.knock)}°",
                            color = Sub, fontSize = 12.sp,
                        )
                    }
                    Text("${p.gear}.", color = BlueLight, fontWeight = FontWeight.Bold, fontSize = 18.sp)
                }
            }
        }
        Spacer(Modifier.height(14.dp))
        OutlinedButton(onClick = { vm.resetPulls() }, modifier = Modifier.fillMaxWidth()) { Text("Clear top pulls and dyno") }
        Spacer(Modifier.height(8.dp))
        OutlinedButton(onClick = { vm.resetBest(); vm.loadStats() }, modifier = Modifier.fillMaxWidth()) { Text("Clear 0-100 / 100-200 records") }
    }
}


private fun fmtLap(ms: Long): String {
    if (ms <= 0) return "--:--.--"
    val m = ms / 60000
    val sec = (ms % 60000) / 1000
    val cs = (ms % 1000) / 10
    return "$m:${sec.toString().padStart(2, '0')}.${cs.toString().padStart(2, '0')}"
}

/** Lap timer: start/cilj se postavi na trenutnom GPS polozaju, krug se broji pri prolasku (25 m). */
@Composable
private fun LapCard(vm: MainViewModel) {
    val st by vm.lap.collectAsState()
    val live by vm.live.collectAsState()
    var now by remember { androidx.compose.runtime.mutableLongStateOf(System.currentTimeMillis()) }
    LaunchedEffect(st.running) {
        while (st.running) {
            now = System.currentTimeMillis()
            kotlinx.coroutines.delay(50)
        }
    }
    Card {
        SectionTitle("Lap timer")
        val cur = if (st.running) now - st.lapStart else 0L
        Text(fmtLap(cur), color = TextC, fontSize = 44.sp, fontWeight = FontWeight.Bold)
        Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
            BigStat("Last lap", fmtLap(st.laps.firstOrNull() ?: 0), "", Modifier.weight(1f))
            BigStat("Best lap", fmtLap(st.best), "", Modifier.weight(1f), Color(0xFF3CFF6E))
        }
        Spacer(Modifier.height(8.dp))
        val fix = live?.gpsFix == true
        Text(
            when {
                !fix -> "Waiting for GPS fix on the gauge..."
                !st.armed -> "Stop on the start/finish line and tap the button."
                !st.running -> "Start line set. The timer starts when you cross it."
                else -> "Lap ${st.laps.size + 1}"
            },
            color = Sub, fontSize = 13.sp,
        )
        Spacer(Modifier.height(8.dp))
        Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
            Button(
                onClick = { vm.setLapStartHere() }, enabled = fix,
                colors = ButtonDefaults.buttonColors(containerColor = Blue), modifier = Modifier.weight(1f),
            ) { Text("Set start/finish here") }
            OutlinedButton(onClick = { vm.resetLaps() }, modifier = Modifier.weight(0.6f)) { Text("Reset") }
        }
        if (st.laps.isNotEmpty()) {
            Spacer(Modifier.height(10.dp))
            st.laps.forEachIndexed { i, t ->
                Row(Modifier.fillMaxWidth().padding(vertical = 3.dp)) {
                    Text("Lap ${st.laps.size - i}", color = Sub, modifier = Modifier.weight(1f))
                    Text(fmtLap(t), color = if (t == st.best) Color(0xFF3CFF6E) else TextC, fontWeight = FontWeight.SemiBold)
                }
            }
        }
    }
}
