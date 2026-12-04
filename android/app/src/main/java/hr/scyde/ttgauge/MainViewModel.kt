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
    val latestApp = MutableStateFlow<Int?>(null)

    private val prefs = app.getSharedPreferences("ttgauge", 0)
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
        ble.writeString(GaugeBle.SCREEN, JSONObject().put("op", "sel").put("slot", slot).toString())
        return ble.readString(GaugeBle.SCREEN)?.let { ScreenDef.parse(it) }
    }

    fun saveScreen(slot: Int, def: ScreenDef) = viewModelScope.launch {
        val msg = JSONObject().put("op", "set").put("slot", slot).put("def", def.normalized().toJson()).toString()
        if (msg.toByteArray().size > 510) {
            job.value = WorkState("Ekran", "Opis ekrana je predug, skrati natpise", error = true)
            return@launch
        }
        if (ble.writeString(GaugeBle.SCREEN, msg)) {
            delay(400)
            refresh()
        } else {
            job.value = WorkState("Ekran", "Zaslon nije primio ekran", error = true)
        }
    }

    fun deleteScreen(slot: Int) = viewModelScope.launch {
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
            job.value = WorkState("AI", "Upisi AI kljuc u Sustav -> AI pomocnik", error = true)
            return null
        }
        return try {
            AiDesigner.design(key, request, current)
        } catch (e: Exception) {
            job.value = WorkState("AI", e.message ?: "Greska", error = true)
            null
        }
    }

    fun updateApp() = viewModelScope.launch {
        try {
            job.value = WorkState("Aplikacija", "Preuzimam novu verziju...", 0f)
            AppUpdate.downloadAndInstall(getApplication()) { p -> job.value = WorkState("Aplikacija", "Preuzimam novu verziju...", p) }
            job.value = null
        } catch (e: Exception) {
            job.value = WorkState("Aplikacija", e.message ?: "Greska", error = true)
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
    fun setShift(warm: Int, cold: Int, coldOil: Int) =
        writeConfigPart("{\"shift\":$warm,\"shift_cold\":$cold,\"cold_oil\":$coldOil}")

    /** Novi izgled: zaslon ga spremi i ponovno se pokrene (~4 s), aplikacija se sama ponovno spoji. */
    fun applyTheme(t: GaugeTheme) = viewModelScope.launch {
        job.value = WorkState("Izgled", "Saljem na zaslon...", null)
        val ok = ble.writeString(GaugeBle.CONFIG, JSONObject().put("theme", t.toJson()).toString())
        if (!ok) {
            job.value = WorkState("Izgled", "Zaslon nije primio izgled", error = true)
            return@launch
        }
        config.value = config.value?.copy(theme = t)
        job.value = WorkState("Izgled", "Gotovo! Zaslon se ponovno pokrece s novim izgledom.", done = true)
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
            .setTitle("TT Gauge karta Hrvatske")
            .setDescription("ttmap-hr.bin - kopiraj u korijen SD kartice")
            .setNotificationVisibility(android.app.DownloadManager.Request.VISIBILITY_VISIBLE_NOTIFY_COMPLETED)
            .setDestinationInExternalPublicDir(android.os.Environment.DIRECTORY_DOWNLOADS, "ttmap-hr.bin")
        dm.enqueue(req)
        job.value = WorkState(
            "Karta",
            "Preuzimanje je krenulo (172 MB) - vidi obavijest. Kad zavrsi, kopiraj Preuzimanja/ttmap-hr.bin u korijen SD kartice zaslona.",
            done = true,
        )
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
            throw IllegalStateException("Ukljuci Lokaciju na mobitelu (Android je trazi za WiFi zaslona) i pokusaj ponovno")
        }
        job.value = WorkState(title, "Pali WiFi na zaslonu...")
        ble.command("wifi:on")
        /* cekaj da zaslon stvarno upali WiFi (do 12 s) */
        var inf: GaugeInfo? = null
        for (i in 0 until 12) {
            delay(1_000)
            inf = ble.readString(GaugeBle.INFO)?.let { GaugeInfo.parse(it) } ?: continue
            if (inf.wifiOn || inf.wifiErr.isNotEmpty()) break
        }
        val ok = inf ?: throw IllegalStateException("Zaslon ne odgovara preko Bluetootha")
        info.value = ok
        if (!ok.wifiOn) {
            val why = ok.wifiErr.ifEmpty { "nije se upalio" }
            throw IllegalStateException("WiFi na zaslonu: $why (RAM ${ok.heap / 1024} kB)")
        }
        delay(1_500) // mreza treba trenutak da se pojavi u eteru
        job.value = WorkState(title, "Potvrdi spajanje na mrezu ${ok.ssid}\n(lozinka ${ok.pass})")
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
        suspend fun st(): JSONObject =
            ble.readString(GaugeBle.XFER)?.let { runCatching { JSONObject(it) }.getOrNull() }
                ?: throw IllegalStateException("Zaslon ne odgovara")
        ble.fastLink(true)
        try {
            delay(300)
            if (!ble.command("xfer:$kind:${data.size}")) throw IllegalStateException("Zaslon nije primio naredbu")
            st().let { if (it.optString("st") != "rx") throw IllegalStateException(it.optString("err").ifEmpty { "Zaslon nije spreman" }) }
            val chunk = (ble.mtu - 3 - 4).coerceIn(20, 240)
            var off = 0
            var lastCheck = 0
            val t0 = System.currentTimeMillis()
            while (off < data.size) {
                val n = minOf(chunk, data.size - off)
                val pkt = ByteArray(4 + n)
                pkt[0] = off.toByte(); pkt[1] = (off shr 8).toByte(); pkt[2] = (off shr 16).toByte(); pkt[3] = (off shr 24).toByte()
                System.arraycopy(data, off, pkt, 4, n)
                var sent = false
                for (attempt in 0 until 3) {
                    if (ble.writeNoRsp(GaugeBle.XFER, pkt)) { sent = true; break }
                    delay(50)
                }
                if (!sent) throw IllegalStateException("Bluetooth veza je prekinuta")
                off += n
                if (off - lastCheck >= 64 * 1024 || off == data.size) {
                    lastCheck = off
                    val s = st()
                    if (s.optString("st") == "err") throw IllegalStateException(s.optString("err"))
                    val secs = (System.currentTimeMillis() - t0) / 1000f
                    val kbs = if (secs > 0) (off / 1024f / secs).toInt() else 0
                    job.value = WorkState(title, "$label  ($kbs kB/s)", off.toFloat() / data.size)
                }
            }
            job.value = WorkState(title, "Provjeravam...", 1f)
            ble.command("xfer:end")
            delay(300)
            val fin = st()
            if (fin.optString("st") != "ok") throw IllegalStateException(fin.optString("err").ifEmpty { "Provjera nije uspjela" })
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
            job.value = WorkState("Slika", "Ne mogu ucitati sliku", error = true)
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
                sendOverBle("boot", png, "Boot slika", "Saljem sliku preko Bluetootha...")
            } else viaWifi("Boot slika") { network, ip ->
                net.post(network, ip, "/boot", png, "image/png") { p ->
                    job.value = WorkState("Boot slika", "Saljem sliku...", p)
                }
            }
            job.value = WorkState("Boot slika", "Gotovo! Slika ce se prikazati pri sljedecem paljenju zaslona.", done = true)
            refresh()
        } catch (e: Exception) {
            job.value = WorkState("Boot slika", e.message ?: "Greska", error = true)
        }
    }

    fun restoreBootLogo() = viewModelScope.launch {
        try {
            if (info.value?.xfer == true) {
                ble.command("boot:del")
            } else viaWifi("Originalni logo") { network, ip -> net.delete(network, ip, "/boot") }
            job.value = WorkState("Originalni logo", "Vracena je animacija paljenja.", done = true)
            refresh()
        } catch (e: Exception) {
            job.value = WorkState("Originalni logo", e.message ?: "Greska", error = true)
        }
    }

    fun checkFirmware() = viewModelScope.launch { latestFw.value = FirmwareRepo.latest() }

    fun updateFirmware() = viewModelScope.launch {
        val rel = latestFw.value ?: FirmwareRepo.latest() ?: run {
            job.value = WorkState("Nadogradnja", "Ne mogu dohvatiti novu verziju s interneta", error = true)
            return@launch
        }
        try {
            job.value = WorkState("Nadogradnja", "Preuzimam ${rel.version}...", 0f)
            val bin = FirmwareRepo.download(rel.binUrl) { p -> job.value = WorkState("Nadogradnja", "Preuzimam ${rel.version}...", p) }
            if (info.value?.xfer == true) {
                sendOverBle("fw", bin, "Nadogradnja", "Saljem preko Bluetootha...")
            } else viaWifi("Nadogradnja") { network, ip ->
                net.post(network, ip, "/ota", bin, "application/octet-stream") { p ->
                    job.value = WorkState("Nadogradnja", "Saljem na zaslon...", p)
                }
            }
            job.value = WorkState("Nadogradnja", "Gotovo! Zaslon se ponovno pokrece s verzijom ${rel.version}.", done = true)
        } catch (e: Exception) {
            job.value = WorkState("Nadogradnja", e.message ?: "Greska", error = true)
        }
    }

    override fun onCleared() {
        stop()
        super.onCleared()
    }
}
