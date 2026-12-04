package hr.scyde.ttgauge

import org.json.JSONArray
import org.json.JSONObject
import java.nio.ByteBuffer
import java.nio.ByteOrder

/** Podaci uzivo s zaslona (LIVE paket, 26 B, vidi docs/PROTOCOL.md). */
data class LiveData(
    val rpm: Int = 0,
    val speedKmh: Float = 0f,
    val gear: Int = 0,
    val page: Int = 0,
    val coolantC: Float = 0f,
    val oilC: Float = 0f,
    val intakeC: Float = 0f,
    val mapKpa: Float = 0f,
    val loadPct: Int = 0,
    val throttlePct: Int = 0,
    val lambda: Float = 1f,
    val batteryV: Float = 0f,
    val ignDeg: Float = 0f,
    val torqueNm: Int = 0,
    val demo: Boolean = false,
    val wifiOn: Boolean = false,
    val brightness: Int = 0,
) {
    companion object {
        fun parse(b: ByteArray): LiveData? {
            if (b.size < 26) return null
            val bb = ByteBuffer.wrap(b).order(ByteOrder.LITTLE_ENDIAN)
            fun u16(o: Int) = bb.getShort(o).toInt() and 0xFFFF
            fun i16(o: Int) = bb.getShort(o).toInt()
            fun u8(o: Int) = b[o].toInt() and 0xFF
            val flags = u8(24)
            return LiveData(
                rpm = u16(0),
                speedKmh = u16(2) / 10f,
                gear = b[4].toInt(),
                page = u8(5),
                coolantC = i16(6) / 10f,
                oilC = i16(8) / 10f,
                intakeC = i16(10) / 10f,
                mapKpa = u16(12) / 10f,
                loadPct = u8(14),
                throttlePct = u8(15),
                lambda = u16(16) / 1000f,
                batteryV = u16(18) / 1000f,
                ignDeg = i16(20) / 10f,
                torqueNm = i16(22),
                demo = (flags and 1) != 0,
                wifiOn = (flags and 2) != 0,
                brightness = u8(25),
            )
        }
    }
}

/** INFO s zaslona. */
data class GaugeInfo(
    val fw: String = "",
    val pages: List<String> = emptyList(),
    val wifiOn: Boolean = false,
    val ssid: String = "",
    val pass: String = "",
    val ip: String = "192.168.4.1",
    val bootCustom: Boolean = false,
    val wifiErr: String = "",
    val heap: Int = 0,
    val xfer: Boolean = false,
) {
    companion object {
        fun parse(s: String): GaugeInfo? = runCatching {
            val o = JSONObject(s)
            val pa = o.optJSONArray("pages") ?: JSONArray()
            val w = o.optJSONObject("wifi") ?: JSONObject()
            GaugeInfo(
                fw = o.optString("fw"),
                pages = List(pa.length()) { pa.getString(it) },
                wifiOn = w.optBoolean("on"),
                ssid = w.optString("ssid"),
                pass = w.optString("pass"),
                ip = w.optString("ip", "192.168.4.1"),
                bootCustom = o.optBoolean("boot_custom"),
                wifiErr = w.optString("err"),
                heap = o.optInt("heap"),
                xfer = o.optInt("xfer") >= 1,
            )
        }.getOrNull()
    }
}

/** Postavke zaslona (CONFIG). */
data class GaugeConfig(
    val day: Int = 60,
    val night: Int = 15,
    val demo: Boolean = true,
    val order: List<Int> = (0..8).toList(),
) {
    fun toJson(): String {
        val o = JSONObject()
        o.put("day", day)
        o.put("night", night)
        o.put("demo", demo)
        o.put("order", JSONArray(order))
        return o.toString()
    }

    companion object {
        fun parse(s: String): GaugeConfig? = runCatching {
            val o = JSONObject(s)
            val a = o.optJSONArray("order") ?: JSONArray()
            GaugeConfig(
                day = o.optInt("day", 60),
                night = o.optInt("night", 15),
                demo = o.optBoolean("demo", true),
                order = List(a.length()) { a.getInt(it) },
            )
        }.getOrNull()
    }
}

val DEFAULT_PAGE_NAMES = listOf("Clock", "Engine", "Temps", "Intake", "Live data", "Fuel", "Knock", "0-100", "G-force")

/** Hrvatski nazivi ekrana za prikaz u aplikaciji. */
val PAGE_LABELS_HR = listOf(
    "Sat", "Motor (okretaji)", "Temperature", "Usis", "Podaci uzivo", "Gorivo", "Detonacije", "0-100 km/h", "G-sila", "Ghost (maskota)", "GPS", "Karta", "Dyno", "Top pulls", "Ispuh (katalizator)",
)
