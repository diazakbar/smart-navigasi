package com.smartnav.app

import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Path
import java.util.UUID
import java.util.zip.CRC32

object BleProtocol {
    const val DEVICE_NAME = "SmartNav"

    val SERVICE_UUID: UUID = UUID.fromString("6e400001-b5a3-f393-e0a9-e50e24dcca9e")
    val CHAR_DATA_UUID: UUID = UUID.fromString("6e400002-b5a3-f393-e0a9-e50e24dcca9e")
    val CHAR_ICON_UUID: UUID = UUID.fromString("6e400003-b5a3-f393-e0a9-e50e24dcca9e")
    val CCCD_UUID: UUID = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb")

    const val ICON_WIDTH = 48
    const val ICON_HEIGHT = 48
    const val ICON_BYTES = (ICON_WIDTH * ICON_HEIGHT) / 8 // 288 bytes

    fun sanitize(text: String, maxLen: Int = 80): String {
        val cleaned = text
            .replace("|", " ")
            .replace("\n", " ")
            .replace("\r", " ")
            .replace("\t", " ")
            .replace(Regex("\\s+"), " ")
            .trim()
        return if (cleaned.length > maxLen) cleaned.substring(0, maxLen) else cleaned
    }

    /**
     * Format paket Telemetri (Jam, Tanggal, Baterai, Kecepatan GPS, Status GPS):
     * T|HH:MM|Day, DD Mon|battery|speedKmh|gpsFix
     */
    fun buildTelemetryPacket(
        timeStr: String,
        dateStr: String,
        battery: Int,
        speedKmh: Int,
        gpsFix: Boolean
    ): ByteArray {
        val payload = "T|${sanitize(timeStr, 8)}|${sanitize(dateStr, 16)}|$battery|$speedKmh|${if (gpsFix) 1 else 0}"
        return payload.toByteArray(Charsets.UTF_8)
    }

    /**
     * Format paket Kecerahan Layar (PWM 10..100%):
     * B|percent
     */
    fun buildBrightnessPacket(percent: Int): ByteArray {
        val clamped = percent.coerceIn(10, 100)
        return "B|$clamped".toByteArray(Charsets.UTF_8)
    }

    /**
     * Format paket Mode Standby:
     * M|mode (0 = Speed + Musik, 1 = Animasi Mochi, 2 = Jam Digital, 3 = Mode Lirik)
     */
    fun buildStandbyModePacket(mode: Int): ByteArray {
        val clamped = mode.coerceIn(0, SmartNavState.MODE_LYRICS)
        return "M|$clamped".toByteArray(Charsets.UTF_8)
    }

    /**
     * Format paket Lirik Lagu Real-Time:
     * L|status(0..4)|progressPct(0..100)|currentLine|nextLine
     */
    fun buildLyricsPacket(
        status: Int,
        progressPct: Int,
        currentLine: String,
        nextLine: String
    ): ByteArray {
        val st = status.coerceIn(0, 4)
        val pct = progressPct.coerceIn(0, 100)
        val cur = sanitize(LyricsRepository.normalizeDisplayText(currentLine), 100)
        val nxt = sanitize(LyricsRepository.normalizeDisplayText(nextLine), 76)
        return "L|$st|$pct|$cur|$nxt".toByteArray(Charsets.UTF_8)
    }

    /**
     * Format paket Now Playing Musik:
     * P|playing(0/1)|title|artist
     */
    fun buildMediaPacket(playing: Boolean, title: String, artist: String): ByteArray {
        if (!playing) {
            return "P|0||".toByteArray(Charsets.UTF_8)
        }
        val payload = "P|1|${sanitize(title, 44)}|${sanitize(artist, 32)}"
        return payload.toByteArray(Charsets.UTF_8)
    }

    /**
     * Format paket Popup Notifikasi (Telepon / WhatsApp):
     * A|kind(C/W)|sender|message
     */
    fun buildAlertPacket(kind: String, sender: String, message: String): ByteArray {
        val k = if (kind == "C") "C" else "W"
        val payload = "A|$k|${sanitize(sender, 32)}|${sanitize(message, 130)}"
        return payload.toByteArray(Charsets.UTF_8)
    }

    /**
     * Format paket Pengaturan Buzzer:
     * S|master|maps|notif|battery|system|volume  (flag 0/1, volume 10..100)
     */
    fun buildBuzzerConfigPacket(
        master: Boolean,
        maps: Boolean,
        notif: Boolean,
        battery: Boolean,
        system: Boolean,
        volume: Int = 100
    ): ByteArray {
        val m = if (master) 1 else 0
        val nav = if (maps) 1 else 0
        val al = if (notif) 1 else 0
        val bat = if (battery) 1 else 0
        val sys = if (system) 1 else 0
        val vol = volume.coerceIn(10, 100)
        return "S|$m|$nav|$al|$bat|$sys|$vol".toByteArray(Charsets.UTF_8)
    }

    /**
     * Format paket Tes Bunyi Buzzer:
     * S|T
     */
    fun buildBuzzerTestPacket(): ByteArray {
        return "S|T".toByteArray(Charsets.UTF_8)
    }

    /**
     * Format paket Navigasi:
     * N|active|turnDistance|streetOrDirections|eta|tripInfo
     */
    fun buildNavigationPacket(
        active: Boolean,
        turnDistance: String,
        street: String,
        eta: String,
        tripInfo: String
    ): ByteArray {
        if (!active) {
            return "N|0||||".toByteArray(Charsets.UTF_8)
        }
        val payload = "N|1|${sanitize(turnDistance, 24)}|${sanitize(street, 90)}|${sanitize(eta, 16)}|${sanitize(tripInfo, 32)}"
        return payload.toByteArray(Charsets.UTF_8)
    }

    /**
     * Mengonversi Bitmap menjadi array 48x48 1-bit MSB-first (288 byte)
     * yang cocok langsung dengan Adafruit_GFX::drawBitmap().
     */
    fun encodeIconTo1Bit(source: Bitmap): ByteArray {
        val scaled = Bitmap.createScaledBitmap(source, ICON_WIDTH, ICON_HEIGHT, true)
        val out = ByteArray(ICON_BYTES)

        val cornerPixel = scaled.getPixel(0, 0)
        val cornerAlpha = Color.alpha(cornerPixel)
        val cornerLum = luminance(cornerPixel)

        val useAlphaMode = cornerAlpha < 80
        val invertLuminance = !useAlphaMode && cornerLum > 160

        for (y in 0 until ICON_HEIGHT) {
            for (x in 0 until ICON_WIDTH) {
                val px = scaled.getPixel(x, y)
                val alpha = Color.alpha(px)
                val isOn = when {
                    useAlphaMode -> alpha >= 100
                    invertLuminance -> alpha >= 100 && luminance(px) < 150
                    else -> alpha >= 100 && luminance(px) > 100
                }
                if (isOn) {
                    val byteIndex = (y * ICON_WIDTH + x) / 8
                    val bitPos = 7 - (x % 8)
                    out[byteIndex] = (out[byteIndex].toInt() or (1 shl bitPos)).toByte()
                }
            }
        }

        if (scaled != source) {
            scaled.recycle()
        }
        return out
    }

    fun crc32(bytes: ByteArray): Long {
        val crc = CRC32()
        crc.update(bytes)
        return crc.value
    }

    /*
     * Memecah 288 byte ikon menjadi potongan paket dengan header 3 byte:
     * byte 0 = offsetLo, byte 1 = offsetHi, byte 2 = flags (0x01 = chunk terakhir), byte 3.. = data
     */
    fun buildIconChunks(iconBytes: ByteArray, maxWriteBytes: Int): List<ByteArray> {
        val payloadPerChunk = (maxWriteBytes - 3).coerceAtLeast(16)
        val chunks = mutableListOf<ByteArray>()
        var offset = 0

        while (offset < iconBytes.size) {
            val len = minOf(payloadPerChunk, iconBytes.size - offset)
            val isLast = (offset + len) >= iconBytes.size
            val packet = ByteArray(3 + len)
            packet[0] = (offset and 0xFF).toByte()
            packet[1] = ((offset shr 8) and 0xFF).toByte()
            packet[2] = if (isLast) 0x01 else 0x00
            System.arraycopy(iconBytes, offset, packet, 3, len)
            chunks.add(packet)
            offset += len
        }
        return chunks
    }

    /**
     * Membuat ikon panah belok kanan 48x48 untuk tombol "Tes Kirim Navigasi".
     */
    fun createSampleTurnRightBitmap(): Bitmap {
        val bmp = Bitmap.createBitmap(ICON_WIDTH, ICON_HEIGHT, Bitmap.Config.ARGB_8888)
        val canvas = Canvas(bmp)
        canvas.drawColor(Color.TRANSPARENT)

        val paint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
            color = Color.WHITE
            style = Paint.Style.FILL
        }

        // Batang vertikal bawah
        canvas.drawRect(14f, 18f, 22f, 44f, paint)
        // Batang horizontal ke kanan
        canvas.drawRect(14f, 16f, 32f, 24f, paint)

        // Kepala panah ke kanan
        val head = Path().apply {
            moveTo(28f, 8f)
            lineTo(44f, 20f)
            lineTo(28f, 32f)
            close()
        }
        canvas.drawPath(head, paint)
        return bmp
    }

    private fun luminance(color: Int): Int {
        val r = Color.red(color)
        val g = Color.green(color)
        val b = Color.blue(color)
        return (r * 299 + g * 587 + b * 114) / 1000
    }
}
