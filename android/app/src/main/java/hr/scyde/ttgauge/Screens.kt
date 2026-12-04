package hr.scyde.ttgauge

import org.json.JSONArray
import org.json.JSONObject

/** Izvor podatka za vlastiti ekran (kljuc mora odgovarati firmwareu). */
data class Source(val key: String, val label: String, val unit: String, val min: Float, val max: Float, val warn: Float, val dec: Int) {
    /** Kratki natpis na zaslonu (kao firmware kad je natpis prazan). */
    val short: String get() = SHORT[key] ?: unit
}

private val SHORT = mapOf(
    "rpm" to "RPM", "speed" to "KM/H", "gear" to "GEAR", "water" to "WATER \u00B0C", "oil" to "OIL \u00B0C",
    "intake" to "INTAKE \u00B0C", "map" to "MAP KPA", "vac" to "VACUUM BAR", "load" to "LOAD %", "thr" to "THROTTLE %",
    "pedal" to "PEDAL %", "ign" to "IGNITION \u00B0", "maf" to "AIR G/S", "batt" to "BATTERY V", "lambda" to "LAMBDA",
    "afr" to "AFR", "stft" to "STFT %", "ltft" to "LTFT %", "torque" to "TORQUE NM", "power" to "POWER KS",
)

val SOURCES = listOf(
    Source("rpm", "RPM", "RPM", 0f, 7000f, 6500f, 0),
    Source("speed", "Speed", "KM/H", 0f, 250f, 0f, 0),
    Source("gear", "Gear", "GEAR", 0f, 6f, 0f, 0),
    Source("water", "Coolant temperature", "°C", 50f, 130f, 110f, 0),
    Source("oil", "Oil temperature", "°C", 50f, 150f, 125f, 0),
    Source("intake", "Intake temperature", "°C", -20f, 80f, 60f, 0),
    Source("map", "Manifold pressure", "KPA", 20f, 105f, 0f, 0),
    Source("vac", "Vacuum", "BAR", -0.8f, 0f, 0f, 2),
    Source("load", "Engine load", "%", 0f, 100f, 0f, 0),
    Source("thr", "Throttle", "%", 0f, 100f, 0f, 0),
    Source("pedal", "Accelerator pedal", "%", 0f, 100f, 0f, 0),
    Source("ign", "Ignition", "°", -10f, 45f, 0f, 1),
    Source("maf", "Air flow", "G/S", 0f, 250f, 0f, 0),
    Source("batt", "Battery voltage", "V", 10f, 15f, 0f, 1),
    Source("lambda", "Lambda", "", 0.7f, 1.3f, 0f, 2),
    Source("afr", "AFR", "AFR", 10f, 18f, 0f, 1),
    Source("stft", "Short term fuel trim", "%", -25f, 25f, 0f, 1),
    Source("ltft", "Long term fuel trim", "%", -25f, 25f, 0f, 1),
    Source("torque", "Torque (estimate)", "NM", 0f, 350f, 0f, 0),
    Source("power", "Power (estimate)", "KS", 0f, 280f, 0f, 0),
)

fun sourceOf(key: String) = SOURCES.firstOrNull { it.key == key } ?: SOURCES[0]

/** Predlosci rasporeda na zaslonu. */
data class Template(val key: String, val label: String, val widgets: Int, val desc: String)

val TEMPLATES = listOf(
    Template("gauge", "Arc", 3, "Segmented arc with a big value and two values below"),
    Template("number", "Big number", 3, "One big value and two values below"),
    Template("quad", "4 values", 4, "Four values in a 2 x 2 grid"),
    Template("bars", "Bars", 3, "Three horizontal bars with values"),
)

/** Nazivi ikona redom kako ih firmware broji (0-18). */
val ICON_NAMES = listOf(
    "car", "temp", "oil", "water", "bolt", "speed", "flag", "trophy", "air", "battery",
    "fire", "chart", "timer", "target", "fuel", "eq", "press", "tune", "waves",
)

data class Widget(
    val src: String = "rpm",
    val label: String = "",
    val min: Float = 0f,
    val max: Float = 100f,
    val warn: Float = 0f,
    val dec: Int = 0,
) {
    fun toJson(): JSONObject = JSONObject().apply {
        put("s", src); put("l", label); put("mn", min.toDouble()); put("mx", max.toDouble())
        put("wr", warn.toDouble()); put("d", dec)
    }

    companion object {
        fun fromSource(s: Source) = Widget(s.key, "", s.min, s.max, s.warn, s.dec)
        fun parse(o: JSONObject) = Widget(
            src = o.optString("s", "rpm"),
            label = o.optString("l", ""),
            min = o.optDouble("mn", 0.0).toFloat(),
            max = o.optDouble("mx", 100.0).toFloat(),
            warn = o.optDouble("wr", 0.0).toFloat(),
            dec = o.optInt("d", 0),
        )
    }
}

data class ScreenDef(
    val title: String = "MY SCREEN",
    val icon: Int = 0,
    val template: String = "gauge",
    val widgets: List<Widget> = listOf(
        Widget.fromSource(sourceOf("rpm")),
        Widget.fromSource(sourceOf("speed")),
        Widget.fromSource(sourceOf("water")),
    ),
) {
    fun normalized(): ScreenDef {
        val n = TEMPLATES.firstOrNull { it.key == template }?.widgets ?: 3
        val w = widgets.take(n).toMutableList()
        val fill = listOf("speed", "water", "oil", "intake")
        var i = 0
        while (w.size < n) w += Widget.fromSource(sourceOf(fill[i++ % fill.size]))
        return copy(title = title.take(20), icon = icon.coerceIn(0, ICON_NAMES.size - 1), widgets = w)
    }

    fun toJson(): JSONObject = JSONObject().apply {
        put("t", title); put("ic", icon); put("tp", template)
        put("w", JSONArray().apply { widgets.forEach { put(it.toJson()) } })
    }

    companion object {
        fun parse(s: String): ScreenDef? = runCatching {
            val o = JSONObject(s)
            if (!o.has("tp") && !o.has("w")) return@runCatching null
            val a = o.optJSONArray("w") ?: JSONArray()
            ScreenDef(
                title = o.optString("t", "MY SCREEN"),
                icon = o.optInt("ic", 0),
                template = o.optString("tp", "gauge"),
                widgets = List(a.length()) { Widget.parse(a.getJSONObject(it)) },
            ).normalized()
        }.getOrNull()
    }
}

/** Vrijednost izvora iz podataka uzivo (za pregled u aplikaciji). */
fun LiveData.valueOf(key: String): Float? = when (key) {
    "rpm" -> rpm.toFloat()
    "speed" -> speedKmh
    "gear" -> gear.toFloat()
    "water" -> coolantC
    "oil" -> oilC
    "intake" -> intakeC
    "map" -> mapKpa
    "vac" -> (mapKpa - 100f) / 100f
    "load" -> loadPct.toFloat()
    "thr" -> throttlePct.toFloat()
    "ign" -> ignDeg
    "batt" -> batteryV
    "lambda" -> lambda
    "afr" -> lambda * 14.7f
    "torque" -> torqueNm.toFloat()
    "power" -> if (ext) powerKs.toFloat() else torqueNm * rpm / 7023.5f
    "pedal" -> pedalPct.toFloat()
    "maf" -> mafGs
    "stft" -> stft
    "ltft" -> ltft
    else -> null
}


/** Polazna tocka za uredivanje ugradenog ekrana: isti podaci u urednom predlosku.
 *  Spremljena verzija zauzme mjesto ugradenog ekrana (ugradeni se moze vratiti u Screens). */
fun builtinAsCustom(id: Int): ScreenDef {
    fun w(k: String) = Widget.fromSource(sourceOf(k))
    return when (id) {
        1 -> ScreenDef("ENGINE", 0, "gauge", listOf(w("rpm"), w("speed"), w("water")))
        2 -> ScreenDef("TEMPS", 1, "number", listOf(w("oil"), w("water"), w("intake")))
        3 -> ScreenDef("INTAKE", 16, "gauge", listOf(w("map"), w("load"), w("thr")))
        4 -> ScreenDef("LIVE DATA", 17, "quad", listOf(w("torque"), w("ign"), w("maf"), w("batt")))
        5 -> ScreenDef("FUEL", 18, "number", listOf(w("lambda"), w("stft"), w("ltft")))
        6 -> ScreenDef("KNOCK", 10, "number", listOf(w("ign"), w("rpm"), w("load")))
        14 -> ScreenDef("EXHAUST", 10, "number", listOf(w("afr"), w("lambda"), w("intake")))
        else -> ScreenDef(PAGE_LABELS_HR.getOrElse(id) { "SCREEN" }.uppercase().take(14), 0, "gauge",
            listOf(w("rpm"), w("speed"), w("oil")))
    }
}
