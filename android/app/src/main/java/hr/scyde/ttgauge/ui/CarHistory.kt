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
            Text("Crveno polje od 6500 o/min, kraj skale 7000 o/min.", color = Sub, fontSize = 13.sp)
        }
        Spacer(Modifier.height(14.dp))
        Card {
            SectionTitle("Shift svjetlo")
            Text("Toplo ulje: ${(warm / 100).roundToInt() * 100} o/min", color = TextC)
            Slider(
                warm, { warm = it }, valueRange = 3000f..7000f, steps = 39, onValueChangeFinished = { send() },
                colors = SliderDefaults.colors(thumbColor = Blue, activeTrackColor = Blue),
            )
            Text("Hladno ulje: ${(cold / 100).roundToInt() * 100} o/min", color = TextC)
            Slider(
                cold, { cold = it }, valueRange = 2500f..6000f, steps = 34, onValueChangeFinished = { send() },
                colors = SliderDefaults.colors(thumbColor = Color(0xFF8FB8FF), activeTrackColor = Color(0xFF8FB8FF)),
            )
            Text("Ulje je hladno ispod: ${coldOil.roundToInt()} °C", color = TextC)
            Slider(
                coldOil, { coldOil = it }, valueRange = 40f..100f, steps = 59, onValueChangeFinished = { send() },
                colors = SliderDefaults.colors(thumbColor = Blue, activeTrackColor = Blue),
            )
            Text(
                "Na hladnom motoru SHIFT dolazi ranije, a zaslon jako treperi 500 o/min iznad toga. " +
                    "Maskota se ljuti ako vrtis visoko na hladnom ulju.",
                color = Sub, fontSize = 12.sp,
            )
            val oil = live?.oilC
            if (oil != null) {
                Spacer(Modifier.height(6.dp))
                Text("Ulje sada: ${oil.roundToInt()} °C", color = if (oil < coldOil) Color(0xFF8FB8FF) else BlueLight, fontSize = 13.sp)
            }
        }
        Spacer(Modifier.height(14.dp))
        Card {
            SectionTitle("Podaci iz auta")
            Row(verticalAlignment = Alignment.CenterVertically) {
                Column(Modifier.weight(1f)) {
                    Text("Demo voznja", color = TextC)
                    Text("Izmisljeni podaci dok zaslon nije spojen na CAN", color = Sub, fontSize = 12.sp)
                }
                Switch(
                    checked = cfg?.demo ?: true, onCheckedChange = { vm.setDemo(it) },
                    colors = SwitchDefaults.colors(checkedTrackColor = Blue),
                )
            }
        }
        Spacer(Modifier.height(14.dp))
        Card {
            SectionTitle("Greske (DTC)")
            Text(
                "Citanje i brisanje gresaka motora preko CAN-a, ovdje i na Android Auto zaslonu. " +
                    "Ukljucuje se kad spojimo CAN modul.",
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
            Text("Povijest", color = TextC, fontSize = 22.sp, fontWeight = FontWeight.SemiBold, modifier = Modifier.weight(1f))
            IconButton(onClick = { vm.loadStats() }) { Icon(Icons.Filled.Refresh, "Osvjezi", tint = BlueLight) }
        }
        Spacer(Modifier.height(8.dp))
        Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
            BigStat("0-100 km/h", fmtMs(s?.t0100 ?: 0), "s", Modifier.weight(1f), Color(0xFF3CFF6E))
            BigStat("100-200 km/h", fmtMs(s?.t100200 ?: 0), "s", Modifier.weight(1f), Color(0xFF3CFF6E))
        }
        Spacer(Modifier.height(10.dp))
        Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
            BigStat("Ghost bodovi", "${s?.ghostPts ?: 0}", "", Modifier.weight(1.3f), BlueLight)
            BigStat("Razina", "${1 + (s?.ghostPts ?: 0) / 1000}", "", Modifier.weight(0.8f))
            BigStat("Medalje", "${s?.ghostMedals ?: 0}", "", Modifier.weight(0.9f))
        }
        Spacer(Modifier.height(16.dp))
        Card {
            SectionTitle("Top pulls")
            val pulls = s?.pulls.orEmpty()
            if (pulls.isEmpty()) {
                Text("Jos nema poteza. Puni gas u jednoj brzini od niskih okretaja do crvenog.", color = Sub, fontSize = 13.sp)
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
        OutlinedButton(onClick = { vm.resetPulls() }, modifier = Modifier.fillMaxWidth()) { Text("Obrisi top pulls i dyno") }
        Spacer(Modifier.height(8.dp))
        OutlinedButton(onClick = { vm.resetBest(); vm.loadStats() }, modifier = Modifier.fillMaxWidth()) { Text("Obrisi rekorde 0-100 / 100-200") }
    }
}
