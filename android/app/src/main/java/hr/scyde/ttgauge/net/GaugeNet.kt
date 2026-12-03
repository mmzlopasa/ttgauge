package hr.scyde.ttgauge.net

import android.content.Context
import android.net.ConnectivityManager
import android.net.Network
import android.net.NetworkCapabilities
import android.net.NetworkRequest
import android.net.wifi.WifiNetworkSpecifier
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import kotlinx.coroutines.withTimeout
import org.json.JSONObject
import java.io.ByteArrayOutputStream
import java.net.HttpURLConnection
import java.net.URL

/**
 * WiFi veza sa zaslonom (njegova pristupna tocka) i HTTP prijenos.
 * Android prikaze jedan prozor "Spoji se na TTGauge-xxxx" koji treba potvrditi.
 */
class GaugeNet(private val context: Context) {

    private val cm = context.getSystemService(Context.CONNECTIVITY_SERVICE) as ConnectivityManager

    /** Spoji se na mrezu zaslona, izvrsi [block] i odspoji se. */
    suspend fun <T> withGaugeWifi(ssid: String, pass: String, block: suspend (Network) -> T): T {
        val spec = WifiNetworkSpecifier.Builder()
            .setSsid(ssid)
            .setWpa2Passphrase(pass)
            .build()
        val req = NetworkRequest.Builder()
            .addTransportType(NetworkCapabilities.TRANSPORT_WIFI)
            .removeCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET)
            .setNetworkSpecifier(spec)
            .build()
        val got = CompletableDeferred<Network>()
        val cb = object : ConnectivityManager.NetworkCallback() {
            override fun onAvailable(network: Network) {
                got.complete(network)
            }

            override fun onUnavailable() {
                got.completeExceptionally(IllegalStateException("Spajanje na zaslon odbijeno ili nije uspjelo"))
            }
        }
        cm.requestNetwork(req, cb)
        try {
            val net = withTimeout(60_000) { got.await() }
            return block(net)
        } finally {
            runCatching { cm.unregisterNetworkCallback(cb) }
        }
    }

    /** POST tijela na zaslon, s napretkom 0..1. */
    suspend fun post(
        network: Network,
        ip: String,
        path: String,
        data: ByteArray,
        contentType: String,
        progress: (Float) -> Unit,
    ): String = withContext(Dispatchers.IO) {
        val url = URL("http://$ip$path")
        val c = network.openConnection(url) as HttpURLConnection
        try {
            c.requestMethod = "POST"
            c.doOutput = true
            c.connectTimeout = 10_000
            c.readTimeout = 60_000
            c.setRequestProperty("Content-Type", contentType)
            c.setFixedLengthStreamingMode(data.size)
            c.outputStream.use { out ->
                val chunk = 4096
                var off = 0
                while (off < data.size) {
                    val n = minOf(chunk, data.size - off)
                    out.write(data, off, n)
                    off += n
                    progress(off.toFloat() / data.size)
                }
                out.flush()
            }
            val code = c.responseCode
            val body = (if (code in 200..299) c.inputStream else c.errorStream)?.use { it.readBytes().toString(Charsets.UTF_8) } ?: ""
            if (code !in 200..299) throw IllegalStateException("Zaslon je odbio ($code): $body")
            body
        } finally {
            c.disconnect()
        }
    }

    suspend fun delete(network: Network, ip: String, path: String): Boolean = withContext(Dispatchers.IO) {
        val c = network.openConnection(URL("http://$ip$path")) as HttpURLConnection
        try {
            c.requestMethod = "DELETE"
            c.connectTimeout = 10_000
            c.readTimeout = 10_000
            c.responseCode in 200..299
        } finally {
            c.disconnect()
        }
    }
}

/** Najnovija verzija firmwarea s GitHuba (release "latest"). */
object FirmwareRepo {
    private const val API = "https://api.github.com/repos/mmzlopasa/ttgauge/releases/tags/latest"

    data class Release(val version: String, val binUrl: String, val size: Long)

    suspend fun latest(): Release? = withContext(Dispatchers.IO) {
        runCatching {
            val c = URL(API).openConnection() as HttpURLConnection
            c.setRequestProperty("Accept", "application/vnd.github+json")
            c.connectTimeout = 10_000
            c.readTimeout = 15_000
            val txt = c.inputStream.use { it.readBytes().toString(Charsets.UTF_8) }
            c.disconnect()
            val o = JSONObject(txt)
            val assets = o.getJSONArray("assets")
            var bin: String? = null
            var size = 0L
            var verUrl: String? = null
            for (i in 0 until assets.length()) {
                val a = assets.getJSONObject(i)
                when (a.getString("name")) {
                    "ttgauge-firmware.bin" -> {
                        bin = a.getString("browser_download_url")
                        size = a.optLong("size")
                    }
                    "firmware-version.txt" -> verUrl = a.getString("browser_download_url")
                }
            }
            val ver = verUrl?.let { download(it).toString(Charsets.UTF_8).trim() } ?: "?"
            if (bin == null) null else Release(ver, bin, size)
        }.getOrNull()
    }

    suspend fun download(url: String, progress: (Float) -> Unit = {}): ByteArray = withContext(Dispatchers.IO) {
        var u = URL(url)
        var c: HttpURLConnection
        var hops = 0
        while (true) {
            c = u.openConnection() as HttpURLConnection
            c.instanceFollowRedirects = false
            c.connectTimeout = 15_000
            c.readTimeout = 60_000
            val code = c.responseCode
            if (code in 300..399 && hops < 5) {
                u = URL(u, c.getHeaderField("Location"))
                c.disconnect()
                hops++
                continue
            }
            if (code !in 200..299) throw IllegalStateException("Preuzimanje nije uspjelo ($code)")
            break
        }
        val total = c.contentLengthLong
        val out = ByteArrayOutputStream(if (total > 0) total.toInt() else 1 shl 20)
        c.inputStream.use { inp ->
            val buf = ByteArray(16 * 1024)
            var read = 0L
            while (true) {
                val n = inp.read(buf)
                if (n < 0) break
                out.write(buf, 0, n)
                read += n
                if (total > 0) progress(read.toFloat() / total)
            }
        }
        c.disconnect()
        out.toByteArray()
    }
}
