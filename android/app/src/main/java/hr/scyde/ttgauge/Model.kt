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
    // prosirenje (firmware s 70-bajtnim paketom)
    val pedalPct: Int = 0,
    val gpsPresent: Boolean = false,
    val gpsFix: Boolean = false,
    val pullActive: Boolean = false,
    val stft: Float = 0f,
    val ltft: Float = 0f,
    val mafGs: Float = 0f,
    val catC: Int = 0,
    val knock: List<Float> = List(6) { 0f },
    val gLat: Float = 0f,
    val gLon: Float = 0f,
    val gpsSpeed: Float = 0f,
    val course: Float = 0f,
    val sats: Int = 0,
    val lat: Double = 0.0,
    val lon: Double = 0.0,
    val altM: Int = 0,
    val powerKs: Int = 0,
    val ghostPts: Long = 0,
    val lambdaTarget: Float = 1f,
    val ext: Boolean = false,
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
            ).let { base ->
                if (b.size < 70) base else {
                    fun i8(o: Int) = b[o].toInt()
                    fun i32(o: Int) = bb.getInt(o)
                    val f2 = u8(27)
                    base.copy(
                        pedalPct = u8(26),
                        gpsPresent = (f2 and 1) != 0, gpsFix = (f2 and 2) != 0, pullActive = (f2 and 4) != 0,
                        stft = i16(28) / 10f, ltft = i16(30) / 10f, mafGs = u16(32) / 10f, catC = i16(34),
                        knock = List(6) { i8(36 + it) / 10f },
                        gLat = i16(42) / 100f, gLon = i16(44) / 100f,
                        gpsSpeed = u16(46) / 10f, course = u16(48) / 10f, sats = u8(50),
                        lat = i32(52) / 1e7, lon = i32(56) / 1e7, altM = i16(60),
                        powerKs = u16(62), ghostPts = i32(64).toLong() and 0xFFFFFFFFL,
                        lambdaTarget = u16(68) / 1000f, ext = true,
                    )
                }
            }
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
    val gpsPresent: Boolean = false,
    val gpsFix: Boolean = false,
    val gpsDiag: String = "",
    val obdOn: Boolean = false,
    val obdStatus: String = "",
    val oilFromCoolant: Boolean = false,
    val rotState: Int = -9,
    val rotFrames: Long = 0,
    val rotCalls: Long = 0,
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
                gpsPresent = o.optJSONObject("gps")?.optBoolean("present") ?: false,
                gpsFix = o.optJSONObject("gps")?.optBoolean("fix") ?: false,
                gpsDiag = o.optJSONObject("gps")?.optString("diag") ?: "",
                obdOn = o.optJSONObject("obd")?.optBoolean("on") ?: false,
                obdStatus = o.optJSONObject("obd")?.optString("st") ?: "",
                oilFromCoolant = o.optJSONObject("obd")?.optBoolean("oilw") ?: false,
                rotState = o.optJSONObject("rot")?.optInt("st", -9) ?: -9,
                rotFrames = o.optJSONObject("rot")?.optLong("f") ?: 0,
                rotCalls = o.optJSONObject("rot")?.optLong("c") ?: 0,
            )
        }.getOrNull()
    }
}

/** Izgled zaslona (boje i luk); zaslon se nakon promjene ponovno pokrene. */
data class GaugeTheme(
    val accent: Int = 0x2E7BFF,
    val light: Int = 0x7FB2FF,
    val ice: Int = 0xA9D6FF,
    val deep: Int = 0x123C9C,
    val warn: Int = 0xFF2D2D,
    val text: Int = 0xF4F6FA,
    val ring: Int = 0,          // 0 = segmenti, 1 = puni luk
    val segN: Int = 60,
    val segW: Int = 10,
    val glow: Int = 70,
) {
    fun toJson(): JSONObject = JSONObject()
        .put("accent", accent).put("light", light).put("ice", ice).put("deep", deep)
        .put("warn", warn).put("text", text).put("ring", ring).put("seg_n", segN)
        .put("seg_w", segW).put("glow", glow)

    companion object {
        fun parse(o: JSONObject?): GaugeTheme {
            if (o == null) return GaugeTheme()
            val d = GaugeTheme()
            return GaugeTheme(
                accent = o.optInt("accent", d.accent), light = o.optInt("light", d.light),
                ice = o.optInt("ice", d.ice), deep = o.optInt("deep", d.deep),
                warn = o.optInt("warn", d.warn), text = o.optInt("text", d.text),
                ring = o.optInt("ring", d.ring), segN = o.optInt("seg_n", d.segN),
                segW = o.optInt("seg_w", d.segW), glow = o.optInt("glow", d.glow),
            )
        }
    }
}

/** Gotove teme za brzi odabir. */
val THEME_PRESETS = listOf(
    "R32 blue" to GaugeTheme(),
    "Red" to GaugeTheme(accent = 0xFF3B30, light = 0xFF8A80, ice = 0xFFC2B8, deep = 0x8A1010, warn = 0xFFFFFF),
    "Orange" to GaugeTheme(accent = 0xFF7A1A, light = 0xFFB066, ice = 0xFFD9A8, deep = 0x8A3A00, warn = 0xFF2D2D),
    "Green" to GaugeTheme(accent = 0x2FD66B, light = 0x8CF0AE, ice = 0xC9FFD9, deep = 0x0E6B30, warn = 0xFF2D2D),
    "Purple" to GaugeTheme(accent = 0x8A5CFF, light = 0xB9A0FF, ice = 0xDCD0FF, deep = 0x3A1E9C, warn = 0xFF2D6A),
    "White" to GaugeTheme(accent = 0xE8ECF2, light = 0xFFFFFF, ice = 0xFFFFFF, deep = 0x6A7386, warn = 0xFF2D2D),
    "Gold" to GaugeTheme(accent = 0xFFC83D, light = 0xFFE08A, ice = 0xFFF0C4, deep = 0x8A6400, warn = 0xFF2D2D),
)

/** Postavke zaslona (CONFIG). */
data class GaugeConfig(
    val day: Int = 60,
    val night: Int = 15,
    val demo: Boolean = true,
    val order: List<Int> = (0..8).toList(),
    val shift: Int = 6200,
    val shiftCold: Int = 4500,
    val coldOil: Int = 70,
    val theme: GaugeTheme = GaugeTheme(),
    val rotX10: Int = 0,
    val autoOff: Boolean = true,
    val offDelay: Int = 30,
) {
    companion object {
        fun parse(s: String): GaugeConfig? = runCatching {
            val o = JSONObject(s)
            val a = o.optJSONArray("order") ?: JSONArray()
            GaugeConfig(
                day = o.optInt("day", 60),
                night = o.optInt("night", 15),
                demo = o.optBoolean("demo", true),
                order = List(a.length()) { a.getInt(it) },
                shift = o.optInt("shift", 6200),
                shiftCold = o.optInt("shift_cold", 4500),
                coldOil = o.optInt("cold_oil", 70),
                theme = GaugeTheme.parse(o.optJSONObject("theme")),
                rotX10 = o.optInt("rot", 0),
                autoOff = o.optBoolean("auto_off", true),
                offDelay = o.optInt("off_delay", 30),
            )
        }.getOrNull()
    }
}

/** Povijest: najbolji potezi, vremena, maskota. */
data class Pull(val ks: Int, val ksRpm: Int, val nm: Int, val nmRpm: Int, val r0: Int, val r1: Int, val s0: Int, val s1: Int, val gear: Int, val knock: Double)

data class GaugeStats(
    val pulls: List<Pull> = emptyList(),
    val t0100: Int = 0,
    val t100200: Int = 0,
    val ghostPts: Int = 0,
    val ghostKm: Int = 0,
    val ghostMedals: Int = 0,
) {
    companion object {
        fun parse(s: String): GaugeStats? = runCatching {
            val o = JSONObject(s)
            val a = o.optJSONArray("pulls") ?: JSONArray()
            val g = o.optJSONObject("ghost") ?: JSONObject()
            GaugeStats(
                pulls = List(a.length()) {
                    val p = a.getJSONObject(it)
                    Pull(p.optInt("ks"), p.optInt("ks_rpm"), p.optInt("nm"), p.optInt("nm_rpm"), p.optInt("r0"), p.optInt("r1"),
                        p.optInt("s0"), p.optInt("s1"), p.optInt("g"), p.optDouble("k", 0.0))
                },
                t0100 = o.optInt("t0100"), t100200 = o.optInt("t100200"),
                ghostPts = g.optInt("pts"), ghostKm = g.optInt("km"), ghostMedals = g.optInt("med"),
            )
        }.getOrNull()
    }
}

val DEFAULT_PAGE_NAMES = listOf("Clock", "Engine", "Temps", "Intake", "Live data", "Fuel", "Knock", "0-100", "G-force")

/** Hrvatski nazivi ekrana za prikaz u aplikaciji. */
val PAGE_LABELS_HR = listOf(
    "Clock", "Engine (RPM)", "Oil & water", "Intake", "Live data", "Fueling", "Knock", "0-100 km/h", "G-force", "Ghost (mascot)", "GPS", "Map", "Dyno", "Top pulls", "Exhaust (catalyst)",
)


data class Dtc(val code: String, val pending: Boolean)

/** VAG greska iz modula (kao u VCDS-u). */
data class VagDtc(val module: Int, val code: Int, val status: Int) {
    val moduleName: String get() = vagModuleName(module)
    /** VAG 16384-17383 su OBD P0xxx kodovi. */
    val pCode: String? get() = if (code in 16384..17383) "P%04d".format(code - 16384) else null
}

fun vagModuleName(a: Int): String = when (a) {
    0x01 -> "01 Engine"
    0x02 -> "02 Transmission"
    0x03 -> "03 ABS / ESP"
    0x08 -> "08 Climate"
    0x09 -> "09 Central electrics"
    0x15 -> "15 Airbag"
    0x16 -> "16 Steering wheel"
    0x17 -> "17 Instruments"
    0x19 -> "19 CAN gateway"
    0x25 -> "25 Immobilizer"
    0x42 -> "42 Driver door"
    0x44 -> "44 Power steering"
    0x46 -> "46 Comfort system"
    0x52 -> "52 Passenger door"
    0x53 -> "53 Parking brake"
    0x55 -> "55 Headlight range"
    0x56 -> "56 Radio"
    0x5F -> "5F Navigation (RNS-E)"
    0x62 -> "62 Rear spoiler"
    0x77 -> "77 Phone"
    else -> "%02X Module".format(a)
}

data class DtcState(
    val connected: Boolean, val valid: Boolean, val ageS: Int, val list: List<Dtc>,
    val busy: Boolean = false, val modules: Int = -1, val vag: List<VagDtc> = emptyList(),
) {
    companion object {
        fun parse(txt: String): DtcState? = runCatching {
            val o = org.json.JSONObject(txt)
            val a = o.optJSONArray("list")
            val l = (0 until (a?.length() ?: 0)).map { i ->
                val e = a!!.getJSONObject(i)
                Dtc(e.optString("c"), e.optInt("p") == 1)
            }
            val v = o.optJSONArray("v")
            val vl = (0 until (v?.length() ?: 0)).map { i ->
                val e = v!!.getJSONArray(i)
                VagDtc(e.getInt(0), e.getInt(1), e.getInt(2))
            }
            DtcState(o.optBoolean("ok"), o.optBoolean("valid"), o.optInt("age", -1), l, o.optBoolean("busy"), o.optInt("mods", -1), vl)
        }.getOrNull()
    }
}

/** Kratki opis najcescih kodova (genericki OBD-II). */
fun dtcHint(code: String): String = when {
    code.matches(Regex("P030[1-6]")) -> "Misfire, cylinder ${code.last()}"
    code == "P0300" -> "Random misfire"
    code == "P0171" -> "Running lean, bank 1"
    code == "P0174" -> "Running lean, bank 2"
    code == "P0172" -> "Running rich, bank 1"
    code == "P0175" -> "Running rich, bank 2"
    code == "P0420" -> "Catalyst efficiency low, bank 1"
    code == "P0430" -> "Catalyst efficiency low, bank 2"
    code.startsWith("P010") -> "Air mass (MAF) sensor"
    code.startsWith("P011") -> "Intake air temperature sensor"
    code.startsWith("P012") || code.startsWith("P022") -> "Throttle / pedal position"
    code.startsWith("P013") || code.startsWith("P014") || code.startsWith("P015") || code.startsWith("P016") -> "Oxygen (lambda) sensor"
    code.startsWith("P032") || code.startsWith("P033") -> "Knock / crank sensor"
    code.startsWith("P034") || code.startsWith("P001") -> "Camshaft position / timing"
    code.startsWith("P044") || code.startsWith("P045") -> "EVAP system"
    code.startsWith("P050") -> "Idle control"
    code.startsWith("P056") -> "System voltage"
    code.startsWith("P07") -> "Transmission"
    code.startsWith("U") -> "Network / module communication"
    else -> ""
}
