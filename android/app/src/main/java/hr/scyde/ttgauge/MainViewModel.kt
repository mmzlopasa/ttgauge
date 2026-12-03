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

class MainViewModel(app: Application) : AndroidViewModel(app) {

    val ble = GaugeBle(app)
    private val net = GaugeNet(app)

    val conn: StateFlow<ConnState> = ble.state
    val live: StateFlow<LiveData?> = ble.live
        .map { it?.let { b -> LiveData.parse(b) } }
        .stateIn(viewModelScope, SharingStarted.Eagerly, null)

    val info = MutableStateFlow<GaugeInfo?>(null)
    val config = MutableStateFlow<GaugeConfig?>(null)
    val job = MutableStateFlow<WorkState?>(null)
    val latestFw = MutableStateFlow<FirmwareRepo.Release?>(null)
    val bootPreview = MutableStateFlow<Bitmap?>(null)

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
                        refresh()
                    }
                }
                delay(4_000)
            }
        }
        viewModelScope.launch { latestFw.value = FirmwareRepo.latest() }
    }

    fun stop() {
        keepConnected = false
        watcher?.cancel()
        ble.disconnect()
    }

    suspend fun refresh() {
        ble.readString(GaugeBle.INFO)?.let { GaugeInfo.parse(it) }?.let { info.value = it }
        ble.readString(GaugeBle.CONFIG)?.let { GaugeConfig.parse(it) }?.let { config.value = it }
    }

    private fun writeConfigPart(json: String) = viewModelScope.launch {
        ble.writeString(GaugeBle.CONFIG, json)
        ble.readString(GaugeBle.CONFIG)?.let { GaugeConfig.parse(it) }?.let { config.value = it }
    }

    fun setBrightness(day: Int, night: Int) = writeConfigPart("{\"day\":$day,\"night\":$night}")
    fun setDemo(on: Boolean) = writeConfigPart("{\"demo\":$on}")
    fun saveOrder(order: List<Int>) = writeConfigPart("{\"order\":[${order.joinToString(",")}]}")
    fun showPage(id: Int) = viewModelScope.launch { ble.command("page:$id") }
    fun resetBest() = viewModelScope.launch { ble.command("best:reset") }
    fun reboot() = viewModelScope.launch { ble.command("reboot") }
    fun dismissJob() {
        job.value = null
    }

    /** Ukljuci WiFi na zaslonu, spoji mobitel, izvrsi posao, iskljuci WiFi. */
    private suspend fun <T> viaWifi(title: String, block: suspend (Network, String) -> T): T {
        job.value = WorkState(title, "Pali WiFi na zaslonu...")
        ble.command("wifi:on")
        delay(2_500)
        val inf = ble.readString(GaugeBle.INFO)?.let { GaugeInfo.parse(it) }
            ?: throw IllegalStateException("Zaslon ne odgovara preko Bluetootha")
        info.value = inf
        job.value = WorkState(title, "Potvrdi spajanje na mrezu ${inf.ssid}")
        try {
            return net.withGaugeWifi(inf.ssid, inf.pass) { network ->
                delay(800)
                block(network, inf.ip)
            }
        } finally {
            runCatching { ble.command("wifi:off") }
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
            viaWifi("Boot slika") { network, ip ->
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
            viaWifi("Originalni logo") { network, ip -> net.delete(network, ip, "/boot") }
            job.value = WorkState("Originalni logo", "Vracen je ugradeni logo.", done = true)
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
            viaWifi("Nadogradnja") { network, ip ->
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
