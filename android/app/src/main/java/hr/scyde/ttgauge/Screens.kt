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
    Source("rpm", "Okretaji", "RPM", 0f, 7000f, 6500f, 0),
    Source("speed", "Brzina", "KM/H", 0f, 250f, 0f, 0),
    Source("gear", "Stupanj prijenosa", "GEAR", 0f, 6f, 0f, 0),
    Source("water", "Temperatura vode", "°C", 50f, 130f, 110f, 0),
    Source("oil", "Temperatura ulja", "°C", 50f, 150f, 125f, 0),
    Source("intake", "Temperatura usisa", "°C", -20f, 80f, 60f, 0),
    Source("map", "Tlak usisne grane", "KPA", 20f, 105f, 0f, 0),
    Source("vac", "Podtlak", "BAR", -0.8f, 0f, 0f, 2),
    Source("load", "Opterecenje motora", "%", 0f, 100f, 0f, 0),
    Source("thr", "Zaklopka", "%", 0f, 100f, 0f, 0),
    Source("pedal", "Papucica gasa", "%", 0f, 100f, 0f, 0),
    Source("ign", "Paljenje", "°", -10f, 45f, 0f, 1),
    Source("maf", "Protok zraka", "G/S", 0f, 250f, 0f, 0),
    Source("batt", "Napon akumulatora", "V", 10f, 15f, 0f, 1),
    Source("lambda", "Lambda", "", 0.7f, 1.3f, 0f, 2),
    Source("afr", "AFR", "AFR", 10f, 18f, 0f, 1),
    Source("stft", "Kratka korekcija goriva", "%", -25f, 25f, 0f, 1),
    Source("ltft", "Duga korekcija goriva", "%", -25f, 25f, 0f, 1),
    Source("torque", "Moment (procjena)", "NM", 0f, 350f, 0f, 0),
    Source("power", "Snaga (procjena)", "KS", 0f, 280f, 0f, 0),
)

fun sourceOf(key: String) = SOURCES.firstOrNull { it.key == key } ?: SOURCES[0]

/** Predlosci rasporeda na zaslonu. */
data class Template(val key: String, val label: String, val widgets: Int, val desc: String)

val TEMPLATES = listOf(
    Template("gauge", "Luk", 3, "Segmentirani luk s velikom vrijednoscu i dva podatka ispod"),
    Template("number", "Velika brojka", 3, "Jedna velika vrijednost i dva podatka ispod"),
    Template("quad", "4 podatka", 4, "Cetiri podatka u mrezi 2 x 2"),
    Template("bars", "Trake", 3, "Tri vodoravne trake s vrijednostima"),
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
    val title: String = "MOJ EKRAN",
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
                title = o.optString("t", "MOJ EKRAN"),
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
    "power" -> torqueNm * rpm / 7023.5f
    else -> null
}
