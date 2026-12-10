package hr.scyde.ttgauge

import android.app.Application
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.net.Network
import android.net.Uri
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import hr.scyde.ttgauge.ble.ConnState
import hr.scyde.ttgauge.ble.GaugeBle
import hr.scyde.ttgauge.net.FirmwareRepo
import hr.scyde.ttgauge.net.GaugeNet
import hr.scyde.ttgauge.net.AiDesigner
import hr.scyde.ttgauge.net.AppUpdate
import org.json.JSONObject
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.SharingStarted
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.map
import kotlinx.coroutines.flow.stateIn
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.ByteArrayOutputStream

/** Stanje dugotrajnog posla (slanje slike, nadogradnja). */
data class WorkState(val title: String, val detail: String = "", val progress: Float? = null, val error: Boolean = false, val done: Boolean = false)

const val MAP_URL = "https://github.com/mmzlopasa/ttgauge/releases/download/map-hr/ttmap-hr.bin"

class MainViewModel(app: Application) : AndroidViewModel(app) {

    val ble = GaugeBle(app)
    private val net = GaugeNet(app)

    val conn: StateFlow<ConnState> = ble.state
    val live: StateFlow<LiveData?> = ble.live
        .map { it?.let { b -> LiveData.parse(b) } }
        .stateIn(viewModelScope, SharingStarted.Eagerly, null)

    val info = MutableStateFlow<GaugeInfo?>(null)
    val config = MutableStateFlow<GaugeConfig?>(null)
    val stats = MutableStateFlow<GaugeStats?>(null)
    val job = MutableStateFlow<WorkState?>(null)
    val latestFw = MutableStateFlow<FirmwareRepo.Release?>(null)
    val bootPreview = MutableStateFlow<Bitmap?>(null)

    /** Vlastiti ekrani na zaslonu: utor -> naslov */
    val customs = MutableStateFlow<Map<Int, String>>(emptyMap())
    /** Ucitane definicije vlastitih ekrana (za pregled u aplikaciji). */
    val customDefs = MutableStateFlow<Map<Int, ScreenDef>>(emptyMap())
    val latestApp = MutableStateFlow<Int?>(null)

    private val prefs = app.getSharedPreferences("ttgauge", 0)

    /* ---------- Lap timer (GPS sa zaslona) ---------- */
    data class LapState(
        val armed: Boolean = false,
        val startLat: Double = 0.0,
        val startLon: Double = 0.0,
        val running: Boolean = false,
        val lapStart: Long = 0,
        val laps: List<Long> = emptyList(),
        val best: Long = 0,
    )

    val lap = MutableStateFlow(LapState(best = prefs.getLong("lap_best", 0)))
    private var lapInside = false

    private fun distM(a1: Double, o1: Double, a2: Double, o2: Double): Double {
        val r = 6371000.0
        val dLat = Math.toRadians(a2 - a1)
        val dLon = Math.toRadians(o2 - o1)
        val h = Math.sin(dLat / 2).let { it * it } +
            Math.cos(Math.toRadians(a1)) * Math.cos(Math.toRadians(a2)) * Math.sin(dLon / 2).let { it * it }
        return 2 * r * Math.asin(Math.sqrt(h))
    }

    private fun lapStep(d: LiveData) {
        val s = lap.value
        if (!s.armed || !d.gpsFix) return
        val inside = distM(s.startLat, s.startLon, d.lat, d.lon) < 25.0
        val now = System.currentTimeMillis()
        if (inside && !lapInside && (!s.running || now - s.lapStart > 15_000)) {
            if (s.running) {
                val t = now - s.lapStart
                val best = if (s.best == 0L || t < s.best) t else s.best
                prefs.edit().putLong("lap_best", best).apply()
                lap.value = s.copy(lapStart = now, laps = listOf(t) + s.laps.take(19), best = best)
            } else {
                lap.value = s.copy(running = true, lapStart = now)
            }
        }
        lapInside = inside
    }

    /** Start/cilj na trenutnom GPS polozaju zaslona. */
    fun setLapStartHere(): Boolean {
        val d = live.value ?: return false
        if (!d.gpsFix) return false
        lap.value = lap.value.copy(armed = true, startLat = d.lat, startLon = d.lon, running = false, laps = emptyList())
        lapInside = true
        return true
    }

    fun resetLaps() {
        prefs.edit().putLong("lap_best", 0).apply()
        lap.value = LapState()
        lapInside = false
    }

    init {
        viewModelScope.launch { live.collect { d -> if (d != null) lapStep(d) } }
    }
    val aiKey = MutableStateFlow(prefs.getString("ai_key", "") ?: "")

    private var bootPng: ByteArray? = null
    private var keepConnected = false
    private var watcher: kotlinx.coroutines.Job? = null

    /** Pokreni spajanje i drzi vezu (ponovno spajanje ako se prekine). */
    fun start() {
        keepConnected = true
        if (watcher?.isActive == true) return
        watcher = viewModelScope.launch {
            while (keepConnected) {
                if (conn.value != ConnState.READY && job.value?.let { !it.done && !it.error } != true) {
                    if (ble.isBluetoothOn && ble.connect()) {
                        syncTime()
                        refresh()
                    }
                }
                delay(4_000)
            }
        }
        viewModelScope.launch { latestFw.value = FirmwareRepo.latest() }
        viewModelScope.launch { latestApp.value = AppUpdate.latestBuild() }
    }

    /* ---------- Vlastiti ekrani ---------- */

    fun freeSlot(): Int? = (0 until 8).firstOrNull { it !in customs.value.keys }

    suspend fun loadScreen(slot: Int): ScreenDef? {
        repeat(3) {
            ble.writeString(GaugeBle.SCREEN, JSONObject().put("op", "sel").put("slot", slot).toString())
            val def = ble.readString(GaugeBle.SCREEN)?.let { ScreenDef.parse(it) }
            if (def != null) {
                customDefs.value = customDefs.value + (slot to def)
                return def
            }
            delay(250)
        }
        return null
    }

    fun ensureCustomDef(slot: Int) = viewModelScope.launch {
        if (!customDefs.value.containsKey(slot)) loadScreen(slot)
    }

    /** Otvori vlastiti ekran za uredivanje; javi gresku ako ga zaslon ne posalje. */
    fun openCustom(slot: Int, onLoaded: (ScreenDef) -> Unit) = viewModelScope.launch {
        job.value = WorkState("Screen", "Loading screen from the gauge...", null)
        val def = loadScreen(slot)
        if (def != null) {
            job.value = null
            onLoaded(def)
        } else {
            job.value = WorkState("Screen", "The gauge did not send the screen. Try again.", error = true)
        }
    }

    fun saveScreen(slot: Int, def: ScreenDef, replaces: Int? = null) = viewModelScope.launch {
        val msg = JSONObject().put("op", "set").put("slot", slot).put("def", def.normalized().toJson()).toString()
        if (msg.toByteArray().size > 500) {
            job.value = WorkState("Screen", "Screen description is too long, shorten the labels", error = true)
            return@launch
        }
        job.value = WorkState("Screen", "Sending to gauge...", null)
        var ok = false
        for (attempt in 0 until 3) {
            if (ble.writeString(GaugeBle.SCREEN, msg)) { ok = true; break }
            delay(400)
        }
        if (!ok) {
            job.value = WorkState("Screen", "The gauge did not receive the screen", error = true)
            return@launch
        }
        delay(600)
        if (replaces != null) {
            // ugradeni ekran zamijeni urednim (na istom mjestu u redoslijedu)
            val order = config.value?.order ?: emptyList()
            val newOrder = (if (replaces in order) order.map { if (it == replaces) 16 + slot else it } else order + (16 + slot)).distinct()
            ble.writeString(GaugeBle.CONFIG, "{\"order\":[${newOrder.joinToString(",")}]}")
            delay(400)
        }
        refresh()
        if (customs.value.containsKey(slot)) {
            customDefs.value = customDefs.value + (slot to def.normalized())
            ble.command("page:${16 + slot}")
            job.value = WorkState("Screen", "Saved. The gauge now shows the screen.", done = true)
        } else {
            job.value = WorkState("Screen", "The gauge did not confirm the screen. Update the gauge firmware and try again.", error = true)
        }
    }

    fun deleteScreen(slot: Int) = viewModelScope.launch {
        customDefs.value = customDefs.value - slot
        ble.writeString(GaugeBle.SCREEN, JSONObject().put("op", "del").put("slot", slot).toString())
        delay(300)
        refresh()
    }

    fun setAiKey(k: String) {
        aiKey.value = k.trim()
        prefs.edit().putString("ai_key", k.trim()).apply()
    }

    /** AI slozi ekran po opisu; vraca null i prijavi gresku ako ne uspije. */
    suspend fun aiDesign(request: String, current: ScreenDef?): ScreenDef? {
        val key = aiKey.value
        if (key.isBlank()) {
            job.value = WorkState("AI", "Enter the AI key in Settings -> AI assistant", error = true)
            return null
        }
        return try {
            AiDesigner.design(key, request, current)
        } catch (e: Exception) {
            job.value = WorkState("AI", e.message ?: "Error", error = true)
            null
        }
    }

    fun updateApp() = viewModelScope.launch {
        try {
            job.value = WorkState("App", "Downloading the new version...", 0f)
            AppUpdate.downloadAndInstall(getApplication()) { p -> job.value = WorkState("App", "Downloading the new version...", p) }
            job.value = null
        } catch (e: Exception) {
            job.value = WorkState("App", e.message ?: "Error", error = true)
        }
    }

    fun stop() {
        keepConnected = false
        watcher?.cancel()
        ble.disconnect()
    }

    /** Zaslon preuzima tocno vrijeme s mobitela (UTC); zona Europe/Zagreb je na zaslonu. */
    private suspend fun syncTime() {
        ble.command("time:${System.currentTimeMillis() / 1000}")
    }

    fun syncTimeNow() = viewModelScope.launch { syncTime() }

    suspend fun refresh() {
        val infoTxt = ble.readString(GaugeBle.INFO)
        infoTxt?.let { GaugeInfo.parse(it) }?.let { info.value = it }
        infoTxt?.let { txt ->
            runCatching {
                val arr = JSONObject(txt).optJSONArray("custom")
                val m = mutableMapOf<Int, String>()
                if (arr != null) for (i in 0 until arr.length()) {
                    val o = arr.getJSONObject(i)
                    m[o.getInt("s")] = o.optString("t")
                }
                customs.value = m
            }
        }
        ble.readString(GaugeBle.CONFIG)?.let { GaugeConfig.parse(it) }?.let { config.value = it }
    }

    private fun writeConfigPart(json: String) = viewModelScope.launch {
        ble.writeString(GaugeBle.CONFIG, json)
        ble.readString(GaugeBle.CONFIG)?.let { GaugeConfig.parse(it) }?.let { config.value = it }
    }

    fun setBrightness(day: Int, night: Int) = writeConfigPart("{\"day\":$day,\"night\":$night}")
    fun setDemo(on: Boolean) = writeConfigPart("{\"demo\":$on}")
    fun saveOrder(order: List<Int>) = writeConfigPart("{\"order\":[${order.joinToString(",")}]}")
    /** Rotacija slike na zaslonu (desetinke stupnja) - odmah vidljivo. */
    fun setRotation(x10: Int) = writeConfigPart("{\"rot\":$x10}")

    fun setAutoOff(on: Boolean, delayS: Int) = writeConfigPart("{\"auto_off\":$on,\"off_delay\":$delayS}")

    fun setShift(warm: Int, cold: Int, coldOil: Int) =
        writeConfigPart("{\"shift\":$warm,\"shift_cold\":$cold,\"cold_oil\":$coldOil}")

    /** Novi izgled: zaslon ga spremi i ponovno se pokrene (~4 s), aplikacija se sama ponovno spoji. */
    fun applyTheme(t: GaugeTheme) = viewModelScope.launch {
        job.value = WorkState("Look", "Sending to gauge...", null)
        val ok = ble.writeString(GaugeBle.CONFIG, JSONObject().put("theme", t.toJson()).toString())
        if (!ok) {
            job.value = WorkState("Look", "The gauge did not receive the look", error = true)
            return@launch
        }
        config.value = config.value?.copy(theme = t)
        job.value = WorkState("Look", "Done! The gauge restarts with the new look.", done = true)
    }

    fun loadStats() = viewModelScope.launch {
        ble.readString(GaugeBle.STATS)?.let { GaugeStats.parse(it) }?.let { stats.value = it }
    }

    fun resetPulls() = viewModelScope.launch {
        ble.command("pulls:reset")
        delay(300)
        loadStats()
    }

    /** Karta Hrvatske (jedna datoteka) - skida se u Preuzimanja, odatle na SD karticu. */
    fun downloadMap() {
        val app = getApplication<Application>()
        val dm = app.getSystemService(android.app.DownloadManager::class.java) ?: return
        val req = android.app.DownloadManager.Request(android.net.Uri.parse(MAP_URL))
            .setTitle("TT Gauge map of Croatia")
            .setDescription("ttmap-hr.bin - copy to the root of the SD card")
            .setNotificationVisibility(android.app.DownloadManager.Request.VISIBILITY_VISIBLE_NOTIFY_COMPLETED)
            .setDestinationInExternalPublicDir(android.os.Environment.DIRECTORY_DOWNLOADS, "ttmap-hr.bin")
        dm.enqueue(req)
        job.value = WorkState(
            "Map",
            "Download started (172 MB) - see the notification. When done, copy Downloads/ttmap-hr.bin to the root of the gauge's SD card.",
            done = true,
        )
    }

    fun refreshInfo() = viewModelScope.launch { refresh() }

    val dtc = MutableStateFlow<DtcState?>(null)

    /** Ceka da zaslon procita sve module (VAG skeniranje traje 5-15 s). */
    private suspend fun waitDtc(title: String): DtcState? {
        var last: DtcState? = null
        for (i in 0 until 40) {
            delay(700)
            last = ble.readString(GaugeBle.DTC)?.let { DtcState.parse(it) } ?: last
            if (last != null && !last.busy && i > 1) break
            job.value = WorkState("Fault codes", "$title (${(i + 1) * 7 / 10} s)...", null)
        }
        return last
    }

    fun readDtc() = viewModelScope.launch {
        job.value = WorkState("Fault codes", "Reading all modules...", null)
        ble.command("dtc:read")
        dtc.value = waitDtc("Reading engine, gearbox, ABS, airbag and other modules")
        job.value = if (dtc.value == null) WorkState("Fault codes", "The gauge did not answer", error = true) else null
    }

    fun clearDtc() = viewModelScope.launch {
        job.value = WorkState("Fault codes", "Clearing fault codes...", null)
        ble.command("dtc:clear")
        dtc.value = waitDtc("Clearing and reading again")
        job.value = WorkState("Fault codes", "Done. Codes that come back are still active.", done = true)
    }

    fun showPage(id: Int) = viewModelScope.launch { ble.command("page:$id") }
    fun resetBest() = viewModelScope.launch { ble.command("best:reset") }
    fun reboot() = viewModelScope.launch { ble.command("reboot") }
    fun dismissJob() {
        job.value = null
    }

    /** Ukljuci WiFi na zaslonu, spoji mobitel, izvrsi posao, iskljuci WiFi. */
    private suspend fun <T> viaWifi(title: String, block: suspend (Network, String) -> T): T {
        val app = getApplication<Application>()
        val lm = app.getSystemService(android.location.LocationManager::class.java)
        if (lm != null && !lm.isLocationEnabled) {
            runCatching {
                app.startActivity(
                    android.content.Intent(android.provider.Settings.ACTION_LOCATION_SOURCE_SETTINGS)
                        .addFlags(android.content.Intent.FLAG_ACTIVITY_NEW_TASK),
                )
            }
            throw IllegalStateException("Turn on Location on the phone (Android needs it for the gauge WiFi) and try again")
        }
        job.value = WorkState(title, "Turning on gauge WiFi...")
        ble.command("wifi:on")
        /* cekaj da zaslon stvarno upali WiFi (do 12 s) */
        var inf: GaugeInfo? = null
        for (i in 0 until 12) {
            delay(1_000)
            inf = ble.readString(GaugeBle.INFO)?.let { GaugeInfo.parse(it) } ?: continue
            if (inf.wifiOn || inf.wifiErr.isNotEmpty()) break
        }
        val ok = inf ?: throw IllegalStateException("The gauge does not answer over Bluetooth")
        info.value = ok
        if (!ok.wifiOn) {
            val why = ok.wifiErr.ifEmpty { "did not start" }
            throw IllegalStateException("Gauge WiFi: $why (RAM ${ok.heap / 1024} kB)")
        }
        delay(1_500) // mreza treba trenutak da se pojavi u eteru
        job.value = WorkState(title, "Confirm joining network ${ok.ssid}\n(password ${ok.pass})")
        try {
            return net.withGaugeWifi(ok.ssid, ok.pass) { network ->
                delay(800)
                block(network, ok.ip)
            }
        } finally {
            runCatching { ble.command("wifi:off") }
        }
    }

    /**
     * Salje datoteku na zaslon preko Bluetootha (bez WiFi-ja).
     * Svaki paket nosi svoj pomak, pa zaslon odmah prepozna izgubljeni paket.
     */
    private suspend fun sendOverBle(kind: String, data: ByteArray, title: String, label: String) {
        /* Status se cita s ponavljanjem: Android ponekad odbije citanje dok
         * jos salje pakete, a zaslon za vrijeme brisanja flasha kasni. */
        suspend fun st(): JSONObject {
            repeat(8) { attempt ->
                val txt = ble.readString(GaugeBle.XFER)
                val o = txt?.let { runCatching { JSONObject(it) }.getOrNull() }
                if (o != null) return o
                delay(if (attempt < 3) 150L else 600L)
            }
            throw IllegalStateException("The gauge does not answer (check that it is powered and close to the phone)")
        }
        ble.fastLink(true)
        try {
            delay(400)
            if (!ble.command("xfer:$kind:${data.size}")) throw IllegalStateException("The gauge did not receive the command")
            delay(200)
            st().let { if (it.optString("st") != "rx") throw IllegalStateException(it.optString("err").ifEmpty { "The gauge is not ready" }) }
            val chunk = (ble.mtu - 3 - 4).coerceIn(20, 240)
            /* Prozor: najvise WINDOW bajtova poslanih a jos nezapisanih na zaslonu */
            val window = 32 * 1024
            var off = 0
            var written = 0
            val t0 = System.currentTimeMillis()
            while (off < data.size) {
                if (off - written >= window) {
                    var waited = 0
                    while (true) {
                        val s = st()
                        if (s.optString("st") == "err") throw IllegalStateException(s.optString("err").ifEmpty { "Transfer failed" })
                        written = s.optInt("off", written)
                        if (off - written < window / 2) break
                        delay(40)
                        waited += 40
                        if (waited > 20_000) throw IllegalStateException("The gauge stopped writing")
                    }
                    val secs = (System.currentTimeMillis() - t0) / 1000f
                    val kbs = if (secs > 0) (off / 1024f / secs).toInt() else 0
                    job.value = WorkState(title, "$label  ($kbs kB/s)", off.toFloat() / data.size)
                }
                val n = minOf(chunk, data.size - off)
                val pkt = ByteArray(4 + n)
                pkt[0] = off.toByte(); pkt[1] = (off shr 8).toByte(); pkt[2] = (off shr 16).toByte(); pkt[3] = (off shr 24).toByte()
                System.arraycopy(data, off, pkt, 4, n)
                var sent = false
                for (attempt in 0 until 5) {
                    if (ble.writeNoRsp(GaugeBle.XFER, pkt)) { sent = true; break }
                    delay(80)
                }
                if (!sent) throw IllegalStateException("Bluetooth connection lost")
                off += n
            }
            job.value = WorkState(title, "Writing...", 1f)
            /* pricekaj da zaslon zapise sve primljeno */
            var waited = 0
            while (true) {
                val s = st()
                if (s.optString("st") == "err") throw IllegalStateException(s.optString("err").ifEmpty { "Transfer failed" })
                if (s.optInt("off", 0) >= data.size) break
                delay(100)
                waited += 100
                if (waited > 30_000) throw IllegalStateException("The gauge stopped writing")
            }
            job.value = WorkState(title, "Verifying...", 1f)
            ble.command("xfer:end")
            waited = 0
            while (true) {
                delay(250)
                waited += 250
                val fin = st()
                when (fin.optString("st")) {
                    "ok" -> break
                    "err" -> throw IllegalStateException(fin.optString("err").ifEmpty { "Verification failed" })
                }
                if (waited > 30_000) throw IllegalStateException("Verification timed out")
            }
        } catch (e: Exception) {
            runCatching { ble.command("xfer:abort") }
            throw e
        } finally {
            ble.fastLink(false)
        }
    }

    /** Priprema slike: srednji kvadrat, 466 x 466, PNG. */
    fun prepareImage(uri: Uri) = viewModelScope.launch {
        val bmp = withContext(Dispatchers.Default) {
            runCatching {
                val cr = getApplication<Application>().contentResolver
                val bounds = BitmapFactory.Options().apply { inJustDecodeBounds = true }
                cr.openInputStream(uri)?.use { BitmapFactory.decodeStream(it, null, bounds) }
                var sample = 1
                while (minOf(bounds.outWidth, bounds.outHeight) / (sample * 2) >= 466) sample *= 2
                val opts = BitmapFactory.Options().apply { inSampleSize = sample }
                val src = cr.openInputStream(uri)?.use { BitmapFactory.decodeStream(it, null, opts) } ?: return@runCatching null
                val side = minOf(src.width, src.height)
                val sq = Bitmap.createBitmap(src, (src.width - side) / 2, (src.height - side) / 2, side, side)
                Bitmap.createScaledBitmap(sq, 466, 466, true)
            }.getOrNull()
        }
        if (bmp == null) {
            job.value = WorkState("Image", "Cannot load the image", error = true)
            return@launch
        }
        bootPreview.value = bmp
        bootPng = withContext(Dispatchers.Default) {
            ByteArrayOutputStream().also { bmp.compress(Bitmap.CompressFormat.PNG, 100, it) }.toByteArray()
        }
    }

    fun uploadBootImage() = viewModelScope.launch {
        val png = bootPng ?: return@launch
        try {
            if (info.value?.xfer == true) {
                sendOverBle("boot", png, "Boot image", "Sending image over Bluetooth...")
            } else viaWifi("Boot image") { network, ip ->
                net.post(network, ip, "/boot", png, "image/png") { p ->
                    job.value = WorkState("Boot image", "Sending image...", p)
                }
            }
            job.value = WorkState("Boot image", "Done! The image shows on the next start of the gauge.", done = true)
            refresh()
        } catch (e: Exception) {
            job.value = WorkState("Boot image", e.message ?: "Error", error = true)
        }
    }

    fun restoreBootLogo() = viewModelScope.launch {
        try {
            if (info.value?.xfer == true) {
                ble.command("boot:del")
            } else viaWifi("Ignition animation") { network, ip -> net.delete(network, ip, "/boot") }
            job.value = WorkState("Ignition animation", "The ignition animation is back.", done = true)
            refresh()
        } catch (e: Exception) {
            job.value = WorkState("Ignition animation", e.message ?: "Error", error = true)
        }
    }

    fun checkFirmware() = viewModelScope.launch { latestFw.value = FirmwareRepo.latest() }

    fun updateFirmware() = viewModelScope.launch {
        val rel = latestFw.value ?: FirmwareRepo.latest() ?: run {
            job.value = WorkState("Update", "Cannot get the new version from the internet", error = true)
            return@launch
        }
        try {
            job.value = WorkState("Update", "Downloading ${rel.version}...", 0f)
            val bin = FirmwareRepo.download(rel.binUrl) { p -> job.value = WorkState("Update", "Downloading ${rel.version}...", p) }
            if (info.value?.xfer == true) {
                sendOverBle("fw", bin, "Update", "Sending over Bluetooth...")
            } else viaWifi("Update") { network, ip ->
                net.post(network, ip, "/ota", bin, "application/octet-stream") { p ->
                    job.value = WorkState("Update", "Sending to gauge...", p)
                }
            }
            job.value = WorkState("Update", "Done! The gauge restarts with version ${rel.version}.", done = true)
        } catch (e: Exception) {
            job.value = WorkState("Update", e.message ?: "Error", error = true)
        }
    }

    override fun onCleared() {
        stop()
        super.onCleared()
    }
}
