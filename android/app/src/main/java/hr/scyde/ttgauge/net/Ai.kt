package hr.scyde.ttgauge.net

import hr.scyde.ttgauge.ICON_NAMES
import hr.scyde.ttgauge.SOURCES
import hr.scyde.ttgauge.ScreenDef
import hr.scyde.ttgauge.TEMPLATES
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import org.json.JSONArray
import org.json.JSONObject
import java.net.HttpURLConnection
import java.net.URL

/** AI pomocnik: od opisa ("napravi ekran za temperaturu ulja s upozorenjem na 120") slozi ekran. */
object AiDesigner {
    private const val URL_API = "https://api.anthropic.com/v1/messages"
    const val MODEL = "claude-sonnet-5-5"

    private fun systemPrompt(): String = buildString {
        append("You design screens for a round 466x466 AMOLED car gauge (Audi TT 3.2 V6, naturally aspirated). ")
        append("Reply with ONLY one JSON object, no prose, in this exact format:\n")
        append("{\"t\":\"TITLE (max 14 chars, uppercase)\",\"ic\":<icon index>,\"tp\":\"<template>\",\"w\":[{\"s\":\"<source>\",\"l\":\"<label, max 10 chars, uppercase>\",\"mn\":<min>,\"mx\":<max>,\"wr\":<warning threshold or 0>,\"d\":<decimals 0-2>}]}\n")
        append("Templates (tp): ")
        TEMPLATES.forEach { append("${it.key} = ${it.desc} (exactly ${it.widgets} widgets); ") }
        append("\nFor 'gauge' the first widget drives the arc (min/max/warn matter); stats only show values.\n")
        append("Sources (s): ")
        SOURCES.forEach { append("${it.key} = ${it.label} [${it.unit}, typical ${it.min}..${it.max}]; ") }
        append("\nIcons (ic, index): ")
        ICON_NAMES.forEachIndexed { i, n -> append("$i=$n ") }
        append("\nUse metric units (Croatia/EU). Labels in English uppercase like the rest of the gauge. ")
        append("If the user writes Croatian, still output only the JSON.")
    }

    suspend fun design(apiKey: String, request: String, current: ScreenDef?): ScreenDef = withContext(Dispatchers.IO) {
        val userText = buildString {
            append(request)
            if (current != null) append("\n\nCurrent screen JSON (modify it if the request is a change): ${current.toJson()}")
        }
        val body = JSONObject().apply {
            put("model", MODEL)
            put("max_tokens", 1024)
            put("system", systemPrompt())
            put("messages", JSONArray().put(JSONObject().put("role", "user").put("content", userText)))
        }.toString().toByteArray(Charsets.UTF_8)

        val c = URL(URL_API).openConnection() as HttpURLConnection
        try {
            c.requestMethod = "POST"
            c.doOutput = true
            c.connectTimeout = 15_000
            c.readTimeout = 60_000
            c.setRequestProperty("x-api-key", apiKey.trim())
            c.setRequestProperty("anthropic-version", "2023-06-01")
            c.setRequestProperty("content-type", "application/json")
            c.outputStream.use { it.write(body) }
            val code = c.responseCode
            val txt = (if (code in 200..299) c.inputStream else c.errorStream)?.use { it.readBytes().toString(Charsets.UTF_8) } ?: ""
            if (code !in 200..299) {
                val msg = runCatching { JSONObject(txt).getJSONObject("error").getString("message") }.getOrDefault(txt.take(200))
                throw IllegalStateException(if (code == 401) "AI kljuc nije ispravan" else "AI greska ($code): $msg")
            }
            val content = JSONObject(txt).getJSONArray("content")
            val sb = StringBuilder()
            for (i in 0 until content.length()) {
                val part = content.getJSONObject(i)
                if (part.optString("type") == "text") sb.append(part.getString("text"))
            }
            val out = sb.toString()
            val start = out.indexOf('{')
            val end = out.lastIndexOf('}')
            if (start < 0 || end <= start) throw IllegalStateException("AI nije vratio opis ekrana")
            ScreenDef.parse(out.substring(start, end + 1)) ?: throw IllegalStateException("AI opis ekrana nije ispravan")
        } finally {
            c.disconnect()
        }
    }
}
