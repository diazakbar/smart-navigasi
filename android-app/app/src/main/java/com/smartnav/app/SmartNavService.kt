package com.smartnav.app

import android.Manifest
import android.annotation.SuppressLint
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.bluetooth.BluetoothAdapter
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCallback
import android.bluetooth.BluetoothGattCharacteristic
import android.bluetooth.BluetoothGattDescriptor
import android.bluetooth.BluetoothManager
import android.bluetooth.BluetoothProfile
import android.bluetooth.le.BluetoothLeScanner
import android.bluetooth.le.ScanCallback
import android.bluetooth.le.ScanFilter
import android.bluetooth.le.ScanResult
import android.bluetooth.le.ScanSettings
import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.content.pm.ServiceInfo
import android.location.Location
import android.location.LocationListener
import android.location.LocationManager
import android.media.MediaMetadata
import android.media.session.MediaSessionManager
import android.media.session.PlaybackState
import android.os.BatteryManager
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.IBinder
import android.os.Looper
import android.os.ParcelUuid
import android.os.SystemClock
import androidx.core.app.NotificationCompat
import androidx.core.content.ContextCompat
import java.text.SimpleDateFormat
import java.util.ArrayDeque
import java.util.Date
import java.util.Locale

class SmartNavService : Service(), LocationListener {

    companion object {
        const val ACTION_START = "com.smartnav.app.ACTION_START"
        const val ACTION_STOP = "com.smartnav.app.ACTION_STOP"
        const val ACTION_PUSH_NAV = "com.smartnav.app.ACTION_PUSH_NAV"
        const val ACTION_SET_BRIGHTNESS = "com.smartnav.app.ACTION_SET_BRIGHTNESS"
        const val ACTION_SET_MODE = "com.smartnav.app.ACTION_SET_MODE"
        const val ACTION_PUSH_MEDIA = "com.smartnav.app.ACTION_PUSH_MEDIA"
        const val ACTION_PUSH_ALERT = "com.smartnav.app.ACTION_PUSH_ALERT"
        const val ACTION_SET_BUZZER = "com.smartnav.app.ACTION_SET_BUZZER"
        const val ACTION_TEST_BUZZER = "com.smartnav.app.ACTION_TEST_BUZZER"

        private const val CHANNEL_ID = "smartnav_service_channel"
        private const val NOTIF_ID = 1001
        private const val SCAN_TIMEOUT_MS = 12_000L
        private const val RECONNECT_DELAY_MS = 3_500L
        private const val TELEMETRY_INTERVAL_MS = 1_000L
        private const val LYRICS_TICK_MS = 350L
        private const val WRITE_TIMEOUT_MS = 800L
        private const val GPS_IDLE_PAUSE_MS = 60_000L
    }

    private val handler = Handler(Looper.getMainLooper())
    private var bluetoothAdapter: BluetoothAdapter? = null
    private var bleScanner: BluetoothLeScanner? = null
    private var bluetoothGatt: BluetoothGatt? = null
    private var dataChar: BluetoothGattCharacteristic? = null
    private var iconChar: BluetoothGattCharacteristic? = null

    private var locationManager: LocationManager? = null
    private var isScanning = false
    private var isReadyToSend = false
    private var shouldAutoReconnect = true
    private var isInitialScan = true
    private var isGpsRunning = false
    private var userChangedModeWhileDisconnected = false
    private var maxWriteBytes = 20 // Diperbarui otomatis setelah MTU negotiation

    private var currentSpeedKmh = 0
    private var hasGpsFix = false
    private var lastGpsTimeMs = 0L

    private var lastSentIconCrc = 0L
    private var lastNavSentActive = false

    // State sinkronisasi lirik lagu real-time
    private var activeLyricsKey = ""
    private var activeLyricsTrack: LyricsTrack? = null
    private var lastSentLyrics = LyricsData()
    private var lastLivePosMs = 0L
    private var lastLiveDurationMs = 0L

    // Antrean tulis BLE agar paket tidak pernah bertabrakan
    private val writeQueue = ArrayDeque<Pair<BluetoothGattCharacteristic, ByteArray>>()
    private var isWriting = false

    private val writeTimeoutRunnable = Runnable {
        isWriting = false
        processNextWrite()
    }

    private val telemetryRunnable = object : Runnable {
        override fun run() {
            sendTelemetryNow()
            handler.postDelayed(this, TELEMETRY_INTERVAL_MS)
        }
    }

    private val lyricsTickRunnable = object : Runnable {
        override fun run() {
            pollMediaAndSyncLyrics()
            handler.postDelayed(this, LYRICS_TICK_MS)
        }
    }

    private val scanTimeoutRunnable = Runnable {
        if (isScanning) {
            stopBleScan()
            if (shouldAutoReconnect && SmartNavState.connectionStatus != ConnectionStatus.CONNECTED) {
                isInitialScan = false
                SmartNavState.updateConnection(
                    ConnectionStatus.SCANNING,
                    "SmartNav belum ditemukan, mencoba ulang..."
                )
                handler.postDelayed({ startBleScan() }, RECONNECT_DELAY_MS)
            }
        }
    }

    private val gpsIdlePauseRunnable = Runnable {
        if (!isReadyToSend && isGpsRunning) {
            stopGpsUpdates()
            hasGpsFix = false
            currentSpeedKmh = 0
        }
    }

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onCreate() {
        super.onCreate()
        val btManager = getSystemService(Context.BLUETOOTH_SERVICE) as? BluetoothManager
        bluetoothAdapter = btManager?.adapter
        locationManager = getSystemService(Context.LOCATION_SERVICE) as? LocationManager
        createNotificationChannel()

        val prefs = getSharedPreferences("smartnav_prefs", Context.MODE_PRIVATE)
        SmartNavState.updateBrightness(prefs.getInt("brightness", 100))
        SmartNavState.updateStandbyMode(prefs.getInt("standby_mode", SmartNavState.MODE_SPEED))
        SmartNavState.updatePopupEnabled(prefs.getBoolean("popup_enabled", true))
        SmartNavState.updateBuzzerSettings(
            BuzzerSettings(
                master = prefs.getBoolean("bz_master", true),
                maps = prefs.getBoolean("bz_maps", true),
                notif = prefs.getBoolean("bz_notif", true),
                battery = prefs.getBoolean("bz_battery", true),
                system = prefs.getBoolean("bz_system", true),
                volume = prefs.getInt("bz_vol", 100).coerceIn(10, 100)
            )
        )
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        when (intent?.action) {
            ACTION_STOP -> {
                shouldAutoReconnect = false
                stopEverything()
                stopSelf()
                return START_NOT_STICKY
            }

            ACTION_PUSH_NAV -> {
                if (isReadyToSend) {
                    pushNavigationNow(forceIcon = false)
                }
                return START_STICKY
            }

            ACTION_SET_BRIGHTNESS -> {
                if (isReadyToSend) {
                    sendBrightnessNow()
                }
                return START_STICKY
            }

            ACTION_SET_MODE -> {
                if (isReadyToSend) {
                    userChangedModeWhileDisconnected = false
                    sendStandbyModeNow()
                    if (SmartNavState.standbyMode == SmartNavState.MODE_LYRICS) {
                        sendLyricsNow(force = true)
                    }
                } else {
                    userChangedModeWhileDisconnected = true
                }
                return START_STICKY
            }

            ACTION_PUSH_MEDIA -> {
                if (isReadyToSend) {
                    sendMediaNow()
                }
                pollMediaAndSyncLyrics()
                return START_STICKY
            }

            ACTION_PUSH_ALERT -> {
                if (isReadyToSend) {
                    sendLatestAlertNow()
                }
                return START_STICKY
            }

            ACTION_SET_BUZZER -> {
                if (isReadyToSend) {
                    sendBuzzerConfigNow()
                }
                return START_STICKY
            }

            ACTION_TEST_BUZZER -> {
                if (isReadyToSend) {
                    sendBuzzerTestNow()
                }
                return START_STICKY
            }

            else -> {
                shouldAutoReconnect = true
                isInitialScan = true
                startForegroundSafe()
                SmartNavState.updateServiceRunning(true)
                startGpsUpdates()
                scheduleGpsIdlePause()
                handler.removeCallbacks(telemetryRunnable)
                handler.post(telemetryRunnable)
                handler.removeCallbacks(lyricsTickRunnable)
                handler.post(lyricsTickRunnable)

                if (SmartNavState.connectionStatus == ConnectionStatus.DISCONNECTED) {
                    startBleScan()
                }
                return START_STICKY
            }
        }
    }

    override fun onDestroy() {
        shouldAutoReconnect = false
        stopEverything()
        super.onDestroy()
    }

    private fun startForegroundSafe() {
        val notif = buildForegroundNotification("SmartNav aktif di latar belakang")
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            var types = 0
            if (hasLocationPermission()) {
                types = types or ServiceInfo.FOREGROUND_SERVICE_TYPE_LOCATION
            }
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.UPSIDE_DOWN_CAKE && hasBleConnectPermission()) {
                types = types or ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE
            }
            try {
                if (types != 0) {
                    startForeground(NOTIF_ID, notif, types)
                } else {
                    startForeground(NOTIF_ID, notif)
                }
            } catch (_: Exception) {
                startForeground(NOTIF_ID, notif)
            }
        } else {
            startForeground(NOTIF_ID, notif)
        }
    }

    private fun updateForegroundNotification(text: String) {
        val nm = getSystemService(Context.NOTIFICATION_SERVICE) as? NotificationManager ?: return
        nm.notify(NOTIF_ID, buildForegroundNotification(text))
    }

    private fun buildForegroundNotification(contentText: String): Notification {
        val openIntent = Intent(this, MainActivity::class.java)
        val openPending = PendingIntent.getActivity(
            this, 0, openIntent,
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE
        )

        val stopIntent = Intent(this, SmartNavService::class.java).apply {
            action = ACTION_STOP
        }
        val stopPending = PendingIntent.getService(
            this, 1, stopIntent,
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE
        )

        return NotificationCompat.Builder(this, CHANNEL_ID)
            .setSmallIcon(R.drawable.ic_stat_nav)
            .setContentTitle("SmartNav Motor")
            .setContentText(contentText)
            .setOngoing(true)
            .setSilent(true)
            .setContentIntent(openPending)
            .addAction(0, "Putuskan", stopPending)
            .build()
    }

    private fun createNotificationChannel() {
        val nm = getSystemService(Context.NOTIFICATION_SERVICE) as? NotificationManager ?: return
        val channel = NotificationChannel(
            CHANNEL_ID,
            "SmartNav Koneksi & GPS",
            NotificationManager.IMPORTANCE_LOW
        ).apply {
            description = "Menjaga koneksi BLE ke ESP32 dan Speedometer GPS tetap aktif"
        }
        nm.createNotificationChannel(channel)
    }

    // ===================== GPS SPEEDOMETER =====================
    @SuppressLint("MissingPermission")
    private fun startGpsUpdates() {
        if (isGpsRunning || !hasLocationPermission()) return
        try {
            val lm = locationManager ?: return
            if (lm.isProviderEnabled(LocationManager.GPS_PROVIDER)) {
                lm.requestLocationUpdates(
                    LocationManager.GPS_PROVIDER,
                    500L,
                    0f,
                    this,
                    Looper.getMainLooper()
                )
                isGpsRunning = true
            }
        } catch (_: Exception) {
        }
    }

    private fun stopGpsUpdates() {
        handler.removeCallbacks(gpsIdlePauseRunnable)
        if (!isGpsRunning) return
        try {
            locationManager?.removeUpdates(this)
        } catch (_: Exception) {
        }
        isGpsRunning = false
    }

    private fun scheduleGpsIdlePause() {
        handler.removeCallbacks(gpsIdlePauseRunnable)
        if (!isReadyToSend) {
            handler.postDelayed(gpsIdlePauseRunnable, GPS_IDLE_PAUSE_MS)
        }
    }

    override fun onLocationChanged(location: Location) {
        lastGpsTimeMs = System.currentTimeMillis()
        hasGpsFix = true

        // Konversi m/s -> km/h dengan filter noise rendah saat motor berhenti
        val kmh = if (location.hasSpeed()) {
            val raw = (location.speed * 3.6f).toInt()
            if (raw < 2) 0 else raw
        } else {
            0
        }

        val speedChanged = (kmh != currentSpeedKmh)
        currentSpeedKmh = kmh

        val bat = getPhoneBattery()
        SmartNavState.updateTelemetry(currentSpeedKmh, hasGpsFix, bat)

        // Jika kecepatan berubah dan BLE siap, kirim segera agar responsif
        if (speedChanged && isReadyToSend) {
            sendTelemetryNow()
        }
    }

    override fun onProviderEnabled(provider: String) {}

    override fun onProviderDisabled(provider: String) {
        if (provider == LocationManager.GPS_PROVIDER) {
            hasGpsFix = false
            currentSpeedKmh = 0
        }
    }

    @Deprecated("Deprecated in Java")
    override fun onStatusChanged(provider: String?, status: Int, extras: Bundle?) {}

    // ===================== BLE SCAN & CONNECT =====================
    @SuppressLint("MissingPermission")
    private fun startBleScan() {
        val adapter = bluetoothAdapter
        if (adapter == null || !adapter.isEnabled) {
            SmartNavState.updateConnection(
                ConnectionStatus.DISCONNECTED,
                "Bluetooth HP mati. Nyalakan Bluetooth dulu."
            )
            return
        }
        if (!hasBleScanPermission()) {
            SmartNavState.updateConnection(
                ConnectionStatus.DISCONNECTED,
                "Izin Bluetooth belum diberikan."
            )
            return
        }

        stopBleScan()
        bleScanner = adapter.bluetoothLeScanner
        if (bleScanner == null) {
            SmartNavState.updateConnection(ConnectionStatus.DISCONNECTED, "Scanner BLE tidak tersedia.")
            return
        }

        isScanning = true
        SmartNavState.updateConnection(ConnectionStatus.SCANNING, "Mencari ESP32 SmartNav...")
        updateForegroundNotification("Mencari ESP32 SmartNav...")

        // ScanFilter wajib dipakai di Android 8.1+ agar auto-reconnect tetap jalan saat layar HP mati
        val filters = listOf(
            ScanFilter.Builder()
                .setServiceUuid(ParcelUuid(BleProtocol.SERVICE_UUID))
                .build()
        )
        val scanMode = if (isInitialScan) {
            ScanSettings.SCAN_MODE_LOW_LATENCY
        } else {
            ScanSettings.SCAN_MODE_BALANCED
        }
        val settings = ScanSettings.Builder()
            .setScanMode(scanMode)
            .build()

        try {
            bleScanner?.startScan(filters, settings, scanCallback)
            handler.removeCallbacks(scanTimeoutRunnable)
            handler.postDelayed(scanTimeoutRunnable, SCAN_TIMEOUT_MS)
        } catch (e: Exception) {
            isScanning = false
            SmartNavState.updateConnection(ConnectionStatus.DISCONNECTED, "Gagal scan BLE: ${e.message}")
        }
    }

    @SuppressLint("MissingPermission")
    private fun stopBleScan() {
        handler.removeCallbacks(scanTimeoutRunnable)
        if (!isScanning) return
        isScanning = false
        try {
            if (hasBleScanPermission()) {
                bleScanner?.stopScan(scanCallback)
            }
        } catch (_: Exception) {
        }
    }

    private val scanCallback = object : ScanCallback() {
        @SuppressLint("MissingPermission")
        override fun onScanResult(callbackType: Int, result: ScanResult) {
            val device = result.device ?: return
            val name = result.scanRecord?.deviceName ?: device.name ?: ""
            val hasServiceUuid = result.scanRecord?.serviceUuids?.contains(ParcelUuid(BleProtocol.SERVICE_UUID)) == true

            if (hasServiceUuid || name.equals(BleProtocol.DEVICE_NAME, ignoreCase = true)) {
                stopBleScan()
                connectToDevice(device, if (name.isNotEmpty()) name else BleProtocol.DEVICE_NAME)
            }
        }

        override fun onScanFailed(errorCode: Int) {
            isScanning = false
            SmartNavState.updateConnection(
                ConnectionStatus.DISCONNECTED,
                "Scan BLE gagal (kode $errorCode)"
            )
        }
    }

    @SuppressLint("MissingPermission")
    private fun connectToDevice(device: BluetoothDevice, name: String) {
        if (!hasBleConnectPermission()) return
        closeGatt()

        SmartNavState.updateConnection(ConnectionStatus.CONNECTING, "Menghubungkan ke $name...", name)
        updateForegroundNotification("Menghubungkan ke $name...")

        bluetoothGatt = device.connectGatt(this, false, gattCallback, BluetoothDevice.TRANSPORT_LE)
    }

    private val gattCallback = object : BluetoothGattCallback() {
        @SuppressLint("MissingPermission")
        override fun onConnectionStateChange(gatt: BluetoothGatt, status: Int, newState: Int) {
            handler.post {
                if (newState == BluetoothProfile.STATE_CONNECTED) {
                    val devName = try {
                        gatt.device.name ?: BleProtocol.DEVICE_NAME
                    } catch (_: Exception) {
                        BleProtocol.DEVICE_NAME
                    }
                    SmartNavState.updateConnection(
                        ConnectionStatus.CONNECTING,
                        "Menyiapkan layanan $devName...",
                        devName
                    )
                    maxWriteBytes = 20
                    if (!gatt.requestMtu(517)) {
                        gatt.discoverServices()
                    }
                } else if (newState == BluetoothProfile.STATE_DISCONNECTED) {
                    isReadyToSend = false
                    dataChar = null
                    iconChar = null
                    writeQueue.clear()
                    isWriting = false
                    handler.removeCallbacks(writeTimeoutRunnable)
                    closeGatt()

                    if (shouldAutoReconnect) {
                        isInitialScan = false
                        scheduleGpsIdlePause()
                        SmartNavState.updateConnection(
                            ConnectionStatus.SCANNING,
                            "Koneksi terputus, mencari ulang SmartNav..."
                        )
                        updateForegroundNotification("Koneksi terputus, menyambung ulang...")
                        handler.postDelayed({ startBleScan() }, RECONNECT_DELAY_MS)
                    } else {
                        SmartNavState.updateConnection(
                            ConnectionStatus.DISCONNECTED,
                            "Terputus dari SmartNav"
                        )
                    }
                }
            }
        }

        @SuppressLint("MissingPermission")
        override fun onMtuChanged(gatt: BluetoothGatt, mtu: Int, status: Int) {
            handler.post {
                if (status == BluetoothGatt.GATT_SUCCESS && mtu > 23) {
                    maxWriteBytes = (mtu - 3).coerceAtMost(512)
                }
                gatt.discoverServices()
            }
        }

        @SuppressLint("MissingPermission")
        override fun onServicesDiscovered(gatt: BluetoothGatt, status: Int) {
            handler.post {
                if (status != BluetoothGatt.GATT_SUCCESS) {
                    gatt.disconnect()
                    return@post
                }

                val service = gatt.getService(BleProtocol.SERVICE_UUID)
                dataChar = service?.getCharacteristic(BleProtocol.CHAR_DATA_UUID)
                iconChar = service?.getCharacteristic(BleProtocol.CHAR_ICON_UUID)

                if (dataChar == null || iconChar == null) {
                    SmartNavState.updateConnection(
                        ConnectionStatus.DISCONNECTED,
                        "ESP32 belum memakai firmware SmartNav terbaru!"
                    )
                    shouldAutoReconnect = false
                    gatt.disconnect()
                    return@post
                }

                isReadyToSend = true
                lastSentIconCrc = 0L
                handler.removeCallbacks(gpsIdlePauseRunnable)
                startGpsUpdates()
                val devName = try {
                    gatt.device.name ?: BleProtocol.DEVICE_NAME
                } catch (_: Exception) {
                    BleProtocol.DEVICE_NAME
                }

                SmartNavState.updateConnection(
                    ConnectionStatus.CONNECTED,
                    "Terhubung ke $devName (MTU ${maxWriteBytes + 3})",
                    devName
                )
                updateForegroundNotification("Terhubung ke $devName")

                // Aktifkan notifikasi 2 arah (agar double-tap touch di ESP32 ikut sinkron ke APK)
                enableDataNotifications(gatt, dataChar!!)

                // Langsung sinkron jam, speed, kecerahan, buzzer, musik, dan navigasi
                sendTelemetryNow()
                sendBrightnessNow()
                sendBuzzerConfigNow()
                // Kirim mode hanya jika user mengubahnya di APK saat terputus, agar tidak menimpa pilihan touch ESP32
                if (userChangedModeWhileDisconnected) {
                    userChangedModeWhileDisconnected = false
                    sendStandbyModeNow()
                }
                sendMediaNow()
                sendLyricsNow(force = true)
                pushNavigationNow(forceIcon = true)
            }
        }

        override fun onDescriptorWrite(
            gatt: BluetoothGatt,
            descriptor: BluetoothGattDescriptor,
            status: Int
        ) {
            handler.post {
                handler.removeCallbacks(writeTimeoutRunnable)
                isWriting = false
                processNextWrite()
            }
        }

        @Deprecated("Deprecated in Java")
        override fun onCharacteristicChanged(
            gatt: BluetoothGatt,
            characteristic: BluetoothGattCharacteristic
        ) {
            if (Build.VERSION.SDK_INT < Build.VERSION_CODES.TIRAMISU) {
                @Suppress("DEPRECATION")
                val bytes = characteristic.value ?: return
                handleIncomingDataPacket(bytes)
            }
        }

        override fun onCharacteristicChanged(
            gatt: BluetoothGatt,
            characteristic: BluetoothGattCharacteristic,
            value: ByteArray
        ) {
            handleIncomingDataPacket(value)
        }

        override fun onCharacteristicWrite(
            gatt: BluetoothGatt,
            characteristic: BluetoothGattCharacteristic,
            status: Int
        ) {
            handler.post {
                handler.removeCallbacks(writeTimeoutRunnable)
                isWriting = false
                processNextWrite()
            }
        }
    }

    // ===================== NOTIFIKASI 2 ARAH (ESP32 -> APK) =====================
    @SuppressLint("MissingPermission")
    @Suppress("DEPRECATION")
    private fun enableDataNotifications(gatt: BluetoothGatt, characteristic: BluetoothGattCharacteristic) {
        if (!hasBleConnectPermission()) return
        try {
            gatt.setCharacteristicNotification(characteristic, true)
            val cccd = characteristic.getDescriptor(BleProtocol.CCCD_UUID) ?: return
            isWriting = true
            handler.removeCallbacks(writeTimeoutRunnable)
            handler.postDelayed(writeTimeoutRunnable, WRITE_TIMEOUT_MS)

            val started = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
                gatt.writeDescriptor(cccd, BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE) == BluetoothGatt.GATT_SUCCESS
            } else {
                cccd.value = BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE
                gatt.writeDescriptor(cccd)
            }
            if (!started) {
                handler.removeCallbacks(writeTimeoutRunnable)
                isWriting = false
            }
        } catch (_: Exception) {
            handler.removeCallbacks(writeTimeoutRunnable)
            isWriting = false
        }
    }

    private fun handleIncomingDataPacket(bytes: ByteArray) {
        val text = String(bytes, Charsets.UTF_8).trim()
        if (text.startsWith("M|")) {
            val mode = text.substring(2).toIntOrNull()?.coerceIn(0, SmartNavState.MODE_LYRICS) ?: return
            handler.post {
                getSharedPreferences("smartnav_prefs", Context.MODE_PRIVATE)
                    .edit()
                    .putInt("standby_mode", mode)
                    .apply()
                userChangedModeWhileDisconnected = false
                SmartNavState.updateStandbyMode(mode)
                if (mode == SmartNavState.MODE_LYRICS) {
                    sendLyricsNow(force = true)
                }
            }
        }
    }

    // ===================== PENGIRIMAN DATA KE ESP32 =====================
    private fun sendBrightnessNow() {
        if (!isReadyToSend) return
        val dc = dataChar ?: return
        val packet = BleProtocol.buildBrightnessPacket(SmartNavState.brightnessPercent)
        enqueueWrite(dc, packet)
    }

    private fun sendStandbyModeNow() {
        if (!isReadyToSend) return
        val dc = dataChar ?: return
        val packet = BleProtocol.buildStandbyModePacket(SmartNavState.standbyMode)
        enqueueWrite(dc, packet)
    }

    private fun sendMediaNow() {
        if (!isReadyToSend) return
        val dc = dataChar ?: return
        val media = SmartNavState.mediaData
        val packet = BleProtocol.buildMediaPacket(media.playing, media.title, media.artist)
        enqueueWrite(dc, packet)
    }

    private fun sendLyricsNow(force: Boolean = false) {
        if (!isReadyToSend) return
        val dc = dataChar ?: return
        val lyr = SmartNavState.lyricsData
        val contentChanged = (lyr.status != lastSentLyrics.status) ||
            (lyr.currentLine != lastSentLyrics.currentLine) ||
            (lyr.nextLine != lastSentLyrics.nextLine)
        val progChangedEnough = (SmartNavState.standbyMode == SmartNavState.MODE_LYRICS) &&
            (kotlin.math.abs(lyr.progressPct - lastSentLyrics.progressPct) >= 2)

        if (!force && !contentChanged && !progChangedEnough) return

        lastSentLyrics = lyr
        val packet = BleProtocol.buildLyricsPacket(
            status = lyr.status,
            progressPct = lyr.progressPct,
            currentLine = lyr.currentLine,
            nextLine = lyr.nextLine
        )
        enqueueWrite(dc, packet)
    }

    // ===================== SINKRONISASI LIRIK REAL-TIME (LRCLIB + MEDIASESSION) =====================
    private fun pollMediaAndSyncLyrics() {
        var sessionReadable = false
        var foundPlaying = false
        var title = ""
        var artist = ""
        var durationMs = 0L
        var positionMs = 0L

        try {
            val msm = getSystemService(Context.MEDIA_SESSION_SERVICE) as? MediaSessionManager
            val controllers = msm?.getActiveSessions(ComponentName(this, MapsNotificationListener::class.java))
            if (controllers != null) {
                sessionReadable = true
                for (controller in controllers) {
                    val pb = controller.playbackState ?: continue
                    val state = pb.state
                    if (state == PlaybackState.STATE_PLAYING || state == PlaybackState.STATE_BUFFERING) {
                        val meta = controller.metadata
                        val t = meta?.getString(MediaMetadata.METADATA_KEY_TITLE)?.trim().orEmpty()
                        val a = meta?.getString(MediaMetadata.METADATA_KEY_ARTIST)?.trim().orEmpty()
                        val d = meta?.getLong(MediaMetadata.METADATA_KEY_DURATION) ?: 0L
                        if (t.isNotEmpty()) {
                            foundPlaying = true
                            title = t
                            artist = a
                            durationMs = if (d > 0L) d else 0L

                            val basePos = pb.position.coerceAtLeast(0L)
                            val speed = if (pb.playbackSpeed > 0f) pb.playbackSpeed else 1f
                            val updatedAt = pb.lastPositionUpdateTime
                            val elapsed = if (state == PlaybackState.STATE_PLAYING && updatedAt > 0L) {
                                ((SystemClock.elapsedRealtime() - updatedAt) * speed).toLong()
                            } else 0L
                            positionMs = (basePos + elapsed).coerceAtLeast(0L)
                            break
                        }
                    }
                }
            }
        } catch (_: Exception) {
            sessionReadable = false
        }

        if (sessionReadable) {
            val newMedia = if (foundPlaying) {
                MediaData(playing = true, title = title, artist = artist, durationMs = durationMs)
            } else {
                MediaData(playing = false, title = "", artist = "", durationMs = 0L)
            }
            if (SmartNavState.mediaData != newMedia) {
                SmartNavState.updateMedia(newMedia)
                sendMediaNow()
            }
        } else {
            val fallback = SmartNavState.mediaData
            foundPlaying = fallback.playing && fallback.title.isNotEmpty()
            title = fallback.title
            artist = fallback.artist
            durationMs = fallback.durationMs
            positionMs = lastLivePosMs
        }

        if (!foundPlaying || title.isEmpty()) {
            activeLyricsKey = ""
            activeLyricsTrack = null
            lastLivePosMs = 0L
            lastLiveDurationMs = 0L
            val cleared = LyricsData(LyricsRepository.STATUS_NONE, 0, "", "")
            if (SmartNavState.lyricsData != cleared) {
                SmartNavState.updateLyrics(cleared)
                sendLyricsNow(force = true)
            }
            return
        }

        lastLivePosMs = positionMs
        lastLiveDurationMs = durationMs
        val progressPct = if (durationMs > 0L) {
            ((positionMs * 100L) / durationMs).toInt().coerceIn(0, 100)
        } else 0

        val songKey = LyricsRepository.buildKey(title, artist)
        if (songKey != activeLyricsKey) {
            activeLyricsKey = songKey
            val cached = LyricsRepository.getCached(title, artist)
            if (cached != null) {
                activeLyricsTrack = cached
            } else {
                activeLyricsTrack = null
                val loading = LyricsData(LyricsRepository.STATUS_LOADING, progressPct, "", "")
                SmartNavState.updateLyrics(loading)
                sendLyricsNow(force = true)

                LyricsRepository.fetchAsync(title, artist, durationMs) { fetched ->
                    handler.post {
                        if (activeLyricsKey == fetched.key) {
                            activeLyricsTrack = fetched
                            val pct = if (lastLiveDurationMs > 0L) {
                                ((lastLivePosMs * 100L) / lastLiveDurationMs).toInt().coerceIn(0, 100)
                            } else 0
                            val (cur, nxt) = LyricsRepository.resolveLinesAt(fetched, lastLivePosMs, lastLiveDurationMs)
                            SmartNavState.updateLyrics(LyricsData(fetched.status, pct, cur, nxt))
                            sendLyricsNow(force = true)
                        }
                    }
                }
                return
            }
        }

        val track = activeLyricsTrack ?: return
        val (curLine, nextLine) = LyricsRepository.resolveLinesAt(track, positionMs, durationMs)
        val updated = LyricsData(
            status = track.status,
            progressPct = progressPct,
            currentLine = curLine,
            nextLine = nextLine
        )
        SmartNavState.updateLyrics(updated)
        sendLyricsNow(force = false)
    }

    private fun sendLatestAlertNow() {
        if (!isReadyToSend) return
        val dc = dataChar ?: return
        val alert = SmartNavState.latestAlert ?: return
        val packet = BleProtocol.buildAlertPacket(alert.kind, alert.sender, alert.message)
        enqueueWrite(dc, packet)
    }

    private fun sendBuzzerConfigNow() {
        if (!isReadyToSend) return
        val dc = dataChar ?: return
        val bz = SmartNavState.buzzerSettings
        val packet = BleProtocol.buildBuzzerConfigPacket(
            master = bz.master,
            maps = bz.maps,
            notif = bz.notif,
            battery = bz.battery,
            system = bz.system,
            volume = bz.volume
        )
        enqueueWrite(dc, packet)
    }

    private fun sendBuzzerTestNow() {
        if (!isReadyToSend) return
        val dc = dataChar ?: return
        enqueueWrite(dc, BleProtocol.buildBuzzerTestPacket())
    }

    private fun sendTelemetryNow() {
        // Jika tidak ada sinyal GPS > 6 detik, reset speed ke 0
        val now = System.currentTimeMillis()
        if (hasGpsFix && (now - lastGpsTimeMs) > 6_000L) {
            hasGpsFix = false
            currentSpeedKmh = 0
        }

        val bat = getPhoneBattery()
        SmartNavState.updateTelemetry(currentSpeedKmh, hasGpsFix, bat)

        if (!isReadyToSend) return
        val dc = dataChar ?: return

        val currentDate = Date()
        val timeStr = SimpleDateFormat("HH:mm", Locale.getDefault()).format(currentDate)
        val dateStr = SimpleDateFormat("EEE, dd MMM", Locale.ENGLISH).format(currentDate)

        val packet = BleProtocol.buildTelemetryPacket(
            timeStr = timeStr,
            dateStr = dateStr,
            battery = bat,
            speedKmh = currentSpeedKmh,
            gpsFix = hasGpsFix
        )
        enqueueWrite(dc, packet)
    }

    private fun pushNavigationNow(forceIcon: Boolean) {
        if (!isReadyToSend) return
        val dc = dataChar ?: return
        val ic = iconChar ?: return

        val nav = SmartNavState.navData

        if (!nav.active) {
            if (lastNavSentActive || forceIcon) {
                lastNavSentActive = false
                lastSentIconCrc = 0L
                enqueueWrite(dc, BleProtocol.buildNavigationPacket(false, "", "", "", ""))
            }
            return
        }

        lastNavSentActive = true
        val navPacket = BleProtocol.buildNavigationPacket(
            active = true,
            turnDistance = nav.turnDistance,
            street = nav.street,
            eta = nav.eta,
            tripInfo = nav.tripInfo
        )
        enqueueWrite(dc, navPacket)

        val iconBytes = nav.iconBytes
        if (iconBytes != null && iconBytes.size == BleProtocol.ICON_BYTES) {
            if (forceIcon || nav.iconCrc != lastSentIconCrc) {
                lastSentIconCrc = nav.iconCrc
                val chunks = BleProtocol.buildIconChunks(iconBytes, maxWriteBytes)
                for (chunk in chunks) {
                    enqueueWrite(ic, chunk)
                }
            }
        }
    }

    private fun enqueueWrite(characteristic: BluetoothGattCharacteristic, payload: ByteArray) {
        // Batasi antrean supaya tidak menumpuk jika link lambat
        if (writeQueue.size > 30) {
            writeQueue.clear()
        }
        writeQueue.addLast(Pair(characteristic, payload))
        if (!isWriting) {
            processNextWrite()
        }
    }

    @SuppressLint("MissingPermission")
    @Suppress("DEPRECATION")
    private fun processNextWrite() {
        if (isWriting) return
        val gatt = bluetoothGatt ?: return
        if (!isReadyToSend || !hasBleConnectPermission()) return

        val job = writeQueue.pollFirst() ?: return
        val (characteristic, payload) = job

        isWriting = true
        handler.removeCallbacks(writeTimeoutRunnable)
        handler.postDelayed(writeTimeoutRunnable, WRITE_TIMEOUT_MS)

        val started = try {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
                gatt.writeCharacteristic(
                    characteristic,
                    payload,
                    BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT
                ) == BluetoothGatt.GATT_SUCCESS
            } else {
                characteristic.writeType = BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT
                characteristic.value = payload
                gatt.writeCharacteristic(characteristic)
            }
        } catch (_: Exception) {
            false
        }

        if (!started) {
            handler.removeCallbacks(writeTimeoutRunnable)
            isWriting = false
            handler.postDelayed({ processNextWrite() }, 40L)
        }
    }

    // ===================== HELPER & CLEANUP =====================
    private fun getPhoneBattery(): Int {
        val bm = getSystemService(Context.BATTERY_SERVICE) as? BatteryManager ?: return -1
        return bm.getIntProperty(BatteryManager.BATTERY_PROPERTY_CAPACITY)
    }

    @SuppressLint("MissingPermission")
    private fun closeGatt() {
        try {
            bluetoothGatt?.close()
        } catch (_: Exception) {
        }
        bluetoothGatt = null
    }

    private fun stopEverything() {
        handler.removeCallbacksAndMessages(null)
        stopBleScan()
        stopGpsUpdates()
        isReadyToSend = false
        dataChar = null
        iconChar = null
        writeQueue.clear()
        isWriting = false
        closeGatt()
        SmartNavState.updateServiceRunning(false)
        SmartNavState.updateConnection(
            ConnectionStatus.DISCONNECTED,
            "Tekan tombol di bawah untuk mencari SmartNav"
        )
    }

    private fun hasLocationPermission(): Boolean {
        return ContextCompat.checkSelfPermission(
            this, Manifest.permission.ACCESS_FINE_LOCATION
        ) == PackageManager.PERMISSION_GRANTED
    }

    private fun hasBleScanPermission(): Boolean {
        return if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
            ContextCompat.checkSelfPermission(
                this, Manifest.permission.BLUETOOTH_SCAN
            ) == PackageManager.PERMISSION_GRANTED
        } else {
            hasLocationPermission()
        }
    }

    private fun hasBleConnectPermission(): Boolean {
        return if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
            ContextCompat.checkSelfPermission(
                this, Manifest.permission.BLUETOOTH_CONNECT
            ) == PackageManager.PERMISSION_GRANTED
        } else {
            true
        }
    }
}
