package com.smartnav.app

import android.graphics.Bitmap
import java.util.concurrent.CopyOnWriteArraySet

enum class ConnectionStatus {
    DISCONNECTED,
    SCANNING,
    CONNECTING,
    CONNECTED
}

data class NavData(
    val active: Boolean = false,
    val turnDistance: String = "",
    val street: String = "",
    val eta: String = "",
    val tripInfo: String = "",
    val iconBytes: ByteArray? = null,
    val iconCrc: Long = 0L,
    val previewBitmap: Bitmap? = null,
    val isSimulated: Boolean = false
)

data class TelemetryData(
    val speedKmh: Int = 0,
    val gpsFix: Boolean = false,
    val battery: Int = -1
)

data class MediaData(
    val playing: Boolean = false,
    val title: String = "",
    val artist: String = "",
    val durationMs: Long = 0L
)

data class LyricsData(
    val status: Int = LyricsRepository.STATUS_NONE,
    val progressPct: Int = 0,
    val currentLine: String = "",
    val nextLine: String = ""
)

data class AlertData(
    val id: Long = 0L,
    val kind: String = "W", // "C" = Call, "W" = WhatsApp
    val sender: String = "",
    val message: String = ""
)

data class BuzzerSettings(
    val master: Boolean = true,
    val maps: Boolean = true,
    val notif: Boolean = true,
    val battery: Boolean = true,
    val system: Boolean = true,
    val volume: Int = 100
)

object SmartNavState {
    const val MODE_SPEED = 0
    const val MODE_MOCHI = 1
    const val MODE_CLOCK = 2
    const val MODE_LYRICS = 3

    @Volatile
    var connectionStatus: ConnectionStatus = ConnectionStatus.DISCONNECTED
        private set

    @Volatile
    var connectedDeviceName: String = ""
        private set

    @Volatile
    var statusMessage: String = "Tekan tombol di bawah untuk mencari SmartNav"
        private set

    @Volatile
    var isServiceRunning: Boolean = false
        private set

    @Volatile
    var navData: NavData = NavData()
        private set

    @Volatile
    var telemetry: TelemetryData = TelemetryData()
        private set

    @Volatile
    var brightnessPercent: Int = 100
        private set

    @Volatile
    var standbyMode: Int = MODE_SPEED
        private set

    @Volatile
    var popupEnabled: Boolean = true
        private set

    @Volatile
    var mediaData: MediaData = MediaData()
        private set

    @Volatile
    var lyricsData: LyricsData = LyricsData()
        private set

    @Volatile
    var latestAlert: AlertData? = null
        private set

    @Volatile
    var buzzerSettings: BuzzerSettings = BuzzerSettings()
        private set

    private val listeners = CopyOnWriteArraySet<() -> Unit>()

    fun addListener(listener: () -> Unit) {
        listeners.add(listener)
    }

    fun removeListener(listener: () -> Unit) {
        listeners.remove(listener)
    }

    private fun notifyListeners() {
        for (l in listeners) {
            l()
        }
    }

    fun updateConnection(status: ConnectionStatus, message: String, deviceName: String = "") {
        connectionStatus = status
        statusMessage = message
        connectedDeviceName = deviceName
        notifyListeners()
    }

    fun updateServiceRunning(running: Boolean) {
        isServiceRunning = running
        notifyListeners()
    }

    fun updateTelemetry(speedKmh: Int, gpsFix: Boolean, battery: Int) {
        telemetry = TelemetryData(speedKmh = speedKmh, gpsFix = gpsFix, battery = battery)
        notifyListeners()
    }

    fun updateNavigation(data: NavData) {
        navData = data
        notifyListeners()
    }

    fun updateBrightness(percent: Int) {
        brightnessPercent = percent.coerceIn(10, 100)
        notifyListeners()
    }

    fun updateStandbyMode(mode: Int) {
        standbyMode = mode.coerceIn(0, MODE_LYRICS)
        notifyListeners()
    }

    fun updatePopupEnabled(enabled: Boolean) {
        popupEnabled = enabled
        notifyListeners()
    }

    fun updateMedia(data: MediaData) {
        if (mediaData == data) return
        mediaData = data
        notifyListeners()
    }

    fun updateLyrics(data: LyricsData) {
        if (lyricsData == data) return
        lyricsData = data
        notifyListeners()
    }

    fun postAlert(kind: String, sender: String, message: String) {
        latestAlert = AlertData(
            id = System.currentTimeMillis(),
            kind = kind,
            sender = sender,
            message = message
        )
        notifyListeners()
    }

    fun updateBuzzerSettings(settings: BuzzerSettings) {
        if (buzzerSettings == settings) return
        buzzerSettings = settings
        notifyListeners()
    }
}
