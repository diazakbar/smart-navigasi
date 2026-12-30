package com.smartnav.app

import org.json.JSONArray
import org.json.JSONObject
import java.io.BufferedReader
import java.io.InputStreamReader
import java.net.HttpURLConnection
import java.net.URL
import java.net.URLEncoder
import java.text.Normalizer
import java.util.Collections
import java.util.concurrent.Executors

data class LyricLine(
    val timeMs: Long,
    val text: String
)

data class LyricsTrack(
    val key: String,
    val status: Int, // 1=SYNCED, 3=PLAIN, 4=NOT_FOUND
    val lines: List<LyricLine>,
    val note: String = ""
)

/**
 * Mengambil lirik lagu tersinkronisasi (format LRC) dari LRCLIB (gratis, tanpa API key)
 * dengan fallback ke plainLyrics (auto-scroll proporsional) dan cache RAM 24 lagu terakhir.
 */
object LyricsRepository {

    const val STATUS_NONE = 0
    const val STATUS_SYNCED = 1
    const val STATUS_LOADING = 2
    const val STATUS_PLAIN = 3
    const val STATUS_NOT_FOUND = 4

    private const val USER_AGENT = "SmartNavMotor/3.0 (https://github.com/diazakbar/smart-navigasi)"
    private const val TIMEOUT_MS = 6500

    private val executor = Executors.newSingleThreadExecutor()

    private val cache: MutableMap<String, LyricsTrack> = Collections.synchronizedMap(
        object : LinkedHashMap<String, LyricsTrack>(24, 0.75f, true) {
            override fun removeEldestEntry(eldest: MutableMap.MutableEntry<String, LyricsTrack>?): Boolean {
                return size > 24
            }
        }
    )

    @Volatile
    private var inFlightKey: String? = null

    fun buildKey(title: String, artist: String): String {
        return "${title.trim().lowercase()}|${artist.trim().lowercase()}"
    }

    fun getCached(title: String, artist: String): LyricsTrack? {
        return cache[buildKey(title, artist)]
    }

    fun fetchAsync(
        title: String,
        artist: String,
        durationMs: Long,
        onResult: (LyricsTrack) -> Unit
    ) {
        val key = buildKey(title, artist)
        cache[key]?.let {
            onResult(it)
            return
        }
        if (inFlightKey == key) return
        inFlightKey = key

        executor.execute {
            val result = try {
                fetchBlocking(key, title, artist, durationMs)
            } catch (_: Exception) {
                LyricsTrack(
                    key = key,
                    status = STATUS_NOT_FOUND,
                    lines = emptyList(),
                    note = "Gagal memuat lirik"
                )
            }
            // Jangan cache permanen jika gagal jaringan; cache hasil valid/not-found
            if (result.note != "Gagal memuat lirik") {
                cache[key] = result
            }
            if (inFlightKey == key) {
                inFlightKey = null
            }
            onResult(result)
        }
    }

    private fun fetchBlocking(
        key: String,
        rawTitle: String,
        rawArtist: String,
        durationMs: Long
    ): LyricsTrack {
        val durSec = if (durationMs > 10_000L) (durationMs / 1000L).toInt() else 0
        val cleanTitle = cleanTrackTitle(rawTitle)
        val cleanArtist = cleanArtistName(rawArtist)

        // 1. Coba exact match /api/get dengan metadata asli
        if (rawArtist.isNotBlank()) {
            queryGetEndpoint(rawTitle, rawArtist, durSec)?.let { obj ->
                parseTrackJson(key, obj)?.let { return it }
            }
        }

        // 2. Coba exact match /api/get dengan judul & artis yang dibersihkan (YouTube Music / feat.)
        if (cleanArtist.isNotBlank() && (cleanTitle != rawTitle || cleanArtist != rawArtist)) {
            queryGetEndpoint(cleanTitle, cleanArtist, durSec)?.let { obj ->
                parseTrackJson(key, obj)?.let { return it }
            }
        }

        // 3. Fallback pencarian fuzzy /api/search
        val searchQuery = listOf(cleanTitle, cleanArtist)
            .filter { it.isNotBlank() }
            .joinToString(" ")
        if (searchQuery.isNotBlank()) {
            val results = querySearchEndpoint(searchQuery)
            val best = pickBestCandidate(results, durSec)
            if (best != null) {
                parseTrackJson(key, best)?.let { return it }
            }
        }

        // 4. Fallback terakhir: cari berdasarkan judul saja (jika nama artis di YouTube adalah nama channel)
        if (cleanArtist.isNotBlank() && cleanTitle.length >= 3) {
            val results = querySearchEndpoint(cleanTitle)
            val best = pickBestCandidate(results, durSec)
            if (best != null) {
                parseTrackJson(key, best)?.let { return it }
            }
        }

        return LyricsTrack(
            key = key,
            status = STATUS_NOT_FOUND,
            lines = emptyList(),
            note = "Lirik tidak tersedia"
        )
    }

    private fun queryGetEndpoint(title: String, artist: String, durationSec: Int): JSONObject? {
        val sb = StringBuilder("https://lrclib.net/api/get?track_name=")
        sb.append(urlEncode(title))
        sb.append("&artist_name=").append(urlEncode(artist))
        if (durationSec > 0) {
            sb.append("&duration=").append(durationSec)
        }
        val body = httpGet(sb.toString()) ?: return null
        return try {
            JSONObject(body)
        } catch (_: Exception) {
            null
        }
    }

    private fun querySearchEndpoint(query: String): JSONArray {
        val url = "https://lrclib.net/api/search?q=${urlEncode(query)}"
        val body = httpGet(url) ?: return JSONArray()
        return try {
            JSONArray(body)
        } catch (_: Exception) {
            JSONArray()
        }
    }

    private fun pickBestCandidate(arr: JSONArray, targetDurationSec: Int): JSONObject? {
        if (arr.length() == 0) return null
        var bestObj: JSONObject? = null
        var bestScore = Int.MIN_VALUE

        for (i in 0 until arr.length()) {
            val obj = arr.optJSONObject(i) ?: continue
            val hasSynced = !obj.optString("syncedLyrics", "").isNullOrBlank() &&
                obj.optString("syncedLyrics", "null") != "null"
            val hasPlain = !obj.optString("plainLyrics", "").isNullOrBlank() &&
                obj.optString("plainLyrics", "null") != "null"
            val isInst = obj.optBoolean("instrumental", false)

            var score = when {
                hasSynced -> 100
                hasPlain -> 50
                isInst -> 10
                else -> -100
            }

            if (targetDurationSec > 0) {
                val candDur = obj.optDouble("duration", -1.0)
                if (candDur > 0) {
                    val diff = kotlin.math.abs(candDur - targetDurationSec)
                    score += when {
                        diff <= 3.0 -> 40
                        diff <= 8.0 -> 25
                        diff <= 15.0 -> 10
                        else -> -20
                    }
                }
            }

            if (score > bestScore) {
                bestScore = score
                bestObj = obj
            }
        }
        return bestObj
    }

    private fun parseTrackJson(key: String, obj: JSONObject): LyricsTrack? {
        if (obj.optBoolean("instrumental", false)) {
            return LyricsTrack(
                key = key,
                status = STATUS_NOT_FOUND,
                lines = emptyList(),
                note = "Instrumental"
            )
        }

        val syncedRaw = if (obj.isNull("syncedLyrics")) "" else obj.optString("syncedLyrics", "")
        if (syncedRaw.isNotBlank()) {
            val parsed = parseLrc(syncedRaw)
            if (parsed.isNotEmpty()) {
                return LyricsTrack(key = key, status = STATUS_SYNCED, lines = parsed)
            }
        }

        val plainRaw = if (obj.isNull("plainLyrics")) "" else obj.optString("plainLyrics", "")
        if (plainRaw.isNotBlank()) {
            val plainLines = plainRaw.lines()
                .map { normalizeDisplayText(it) }
                .filter { it.isNotEmpty() }
                .mapIndexed { idx, txt -> LyricLine(idx.toLong(), txt) }
            if (plainLines.isNotEmpty()) {
                return LyricsTrack(key = key, status = STATUS_PLAIN, lines = plainLines)
            }
        }

        return null
    }

    private fun parseLrc(lrc: String): List<LyricLine> {
        val tagRegex = Regex("\\[(\\d{1,3}):(\\d{2})(?:[.:](\\d{1,3}))?]")
        val wordTagRegex = Regex("<\\d{1,3}:\\d{2}(?:[.:]\\d{1,3})?>")
        val result = mutableListOf<LyricLine>()

        for (rawLine in lrc.lines()) {
            val matches = tagRegex.findAll(rawLine).toList()
            if (matches.isEmpty()) continue

            val textPart = rawLine
                .replace(tagRegex, "")
                .replace(wordTagRegex, "")
            val cleaned = normalizeDisplayText(textPart)

            for (m in matches) {
                val min = m.groupValues[1].toLongOrNull() ?: continue
                val sec = m.groupValues[2].toLongOrNull() ?: continue
                val fracStr = m.groupValues[3]
                val ms = when (fracStr.length) {
                    0 -> 0L
                    1 -> (fracStr.toLongOrNull() ?: 0L) * 100L
                    2 -> (fracStr.toLongOrNull() ?: 0L) * 10L
                    else -> fracStr.substring(0, 3).toLongOrNull() ?: 0L
                }
                val totalMs = min * 60_000L + sec * 1_000L + ms
                result.add(LyricLine(totalMs, cleaned))
            }
        }

        return result.sortedBy { it.timeMs }
    }

    /**
     * Mengambil pasangan (currentLine, nextLine) sesuai posisi putar lagu saat ini.
     */
    fun resolveLinesAt(track: LyricsTrack, positionMs: Long, durationMs: Long): Pair<String, String> {
        if (track.lines.isEmpty()) {
            return Pair(track.note, "")
        }

        if (track.status == STATUS_SYNCED) {
            // Sedikit lookahead (+250ms) untuk kompensasi jeda pengiriman BLE
            val targetMs = positionMs + 250L
            var curIdx = -1
            for (i in track.lines.indices) {
                if (track.lines[i].timeMs <= targetMs) {
                    curIdx = i
                } else {
                    break
                }
            }

            if (curIdx < 0) {
                // Intro sebelum baris pertama muncul
                val firstText = track.lines.firstOrNull { it.text.isNotEmpty() }?.text.orEmpty()
                return Pair("~ ~ ~", firstText)
            }

            val curText = track.lines[curIdx].text.ifEmpty { "~ ~ ~" }
            var nextText = ""
            for (j in (curIdx + 1) until track.lines.size) {
                if (track.lines[j].text.isNotEmpty()) {
                    nextText = track.lines[j].text
                    break
                }
            }
            return Pair(curText, nextText)
        }

        if (track.status == STATUS_PLAIN) {
            val totalMs = if (durationMs > 10_000L) durationMs else 210_000L
            val ratio = (positionMs.toFloat() / totalMs.toFloat()).coerceIn(0f, 0.999f)
            val idx = (ratio * track.lines.size).toInt().coerceIn(0, track.lines.lastIndex)
            val curText = track.lines[idx].text
            val nextText = if (idx + 1 < track.lines.size) track.lines[idx + 1].text else ""
            return Pair(curText, nextText)
        }

        return Pair(track.note, "")
    }

    private fun cleanTrackTitle(raw: String): String {
        return raw
            .replace(Regex("\\s*[\\(\\[]\\s*(official|lyric|lyrics|audio|video|mv|hd|hq|remaster|live|visualizer|sped up|slowed)[^\\)\\]]*[\\)\\]]", RegexOption.IGNORE_CASE), "")
            .replace(Regex("\\s*[-|]\\s*(official|lyric|lyrics|audio|video|mv|remaster).*$", RegexOption.IGNORE_CASE), "")
            .replace(Regex("\\s*[\\(\\[]?\\b(feat\\.?|ft\\.?)\\s+[^\\)\\]]+[\\)\\]]?", RegexOption.IGNORE_CASE), "")
            .replace(Regex("\\s+"), " ")
            .trim()
            .ifEmpty { raw.trim() }
    }

    private fun cleanArtistName(raw: String): String {
        return raw
            .replace(Regex("\\s*-\\s*Topic$", RegexOption.IGNORE_CASE), "")
            .replace(Regex("\\s*VEVO$", RegexOption.IGNORE_CASE), "")
            .split(",", "&", " feat.", " ft.", " x ", " X ")
            .firstOrNull()
            ?.trim()
            .orEmpty()
            .ifEmpty { raw.trim() }
    }

    /**
     * Normalisasi karakter ke ASCII bersih agar 100% terbaca rapi oleh font TFT Adafruit_GFX.
     */
    fun normalizeDisplayText(input: String): String {
        if (input.isBlank()) return ""
        val replaced = input
            .replace('\u2018', '\'')
            .replace('\u2019', '\'')
            .replace('\u201C', '"')
            .replace('\u201D', '"')
            .replace('\u2013', '-')
            .replace('\u2014', '-')
            .replace("\u2026", "...")
            .replace('|', ' ')
            .replace('\n', ' ')
            .replace('\r', ' ')
            .replace('\t', ' ')

        val decomposed = Normalizer.normalize(replaced, Normalizer.Form.NFD)
        val ascii = StringBuilder(decomposed.length)
        for (ch in decomposed) {
            if (ch.code in 0x20..0x7E) {
                ascii.append(ch)
            }
        }
        return ascii.toString().replace(Regex("\\s+"), " ").trim()
    }

    private fun urlEncode(value: String): String {
        return URLEncoder.encode(value, "UTF-8")
    }

    private fun httpGet(urlStr: String): String? {
        var conn: HttpURLConnection? = null
        return try {
            conn = (URL(urlStr).openConnection() as HttpURLConnection).apply {
                requestMethod = "GET"
                connectTimeout = TIMEOUT_MS
                readTimeout = TIMEOUT_MS
                setRequestProperty("User-Agent", USER_AGENT)
                setRequestProperty("Accept", "application/json")
            }
            val code = conn.responseCode
            if (code !in 200..299) return null
            BufferedReader(InputStreamReader(conn.inputStream, Charsets.UTF_8)).use { it.readText() }
        } catch (_: Exception) {
            null
        } finally {
            conn?.disconnect()
        }
    }
}
