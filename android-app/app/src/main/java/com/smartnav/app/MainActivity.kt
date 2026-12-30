package com.smartnav.app

import android.Manifest
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.os.Build
import android.os.Bundle
import android.provider.Settings
import android.widget.CompoundButton
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.SeekBar
import android.widget.TextView
import android.widget.Toast
import androidx.activity.result.contract.ActivityResultContracts
import androidx.appcompat.app.AppCompatActivity
import androidx.core.app.NotificationManagerCompat
import androidx.core.content.ContextCompat
import com.google.android.material.button.MaterialButton
import com.google.android.material.switchmaterial.SwitchMaterial

class MainActivity : AppCompatActivity() {

    private lateinit var tvBleStatus: TextView
    private lateinit var tvBleDetail: TextView
    private lateinit var btnToggleConnect: MaterialButton

    private lateinit var tvSpeedValue: TextView
    private lateinit var tvGpsStatus: TextView
    private lateinit var tvBatteryStatus: TextView

    private lateinit var ivNavIcon: ImageView
    private lateinit var tvNavDistance: TextView
    private lateinit var tvNavStreet: TextView
    private lateinit var tvNavMeta: TextView

    private lateinit var tvNotifAccess: TextView
    private lateinit var btnNotifSettings: MaterialButton
    private lateinit var switchPopupAlert: SwitchMaterial
    private lateinit var btnTestNav: MaterialButton
    private lateinit var btnTestPopup: MaterialButton

    private lateinit var btnModeSpeed: MaterialButton
    private lateinit var btnModeMochi: MaterialButton
    private lateinit var btnModeClock: MaterialButton
    private lateinit var btnModeLyrics: MaterialButton
    private lateinit var tvMediaNowPlaying: TextView
    private lateinit var tvLyricsPreview: TextView

    private lateinit var tvBrightnessValue: TextView
    private lateinit var seekBrightness: SeekBar
    private lateinit var btnPresetNight: MaterialButton
    private lateinit var btnPresetDay: MaterialButton

    private lateinit var switchBuzzerMaster: SwitchMaterial
    private lateinit var layoutBuzzerCategories: LinearLayout
    private lateinit var tvBuzzerVolume: TextView
    private lateinit var seekBuzzerVolume: SeekBar
    private lateinit var switchBuzzerMaps: SwitchMaterial
    private lateinit var switchBuzzerNotif: SwitchMaterial
    private lateinit var switchBuzzerBattery: SwitchMaterial
    private lateinit var switchBuzzerSystem: SwitchMaterial
    private lateinit var btnTestBuzzer: MaterialButton

    private var lastBrightnessPushMs = 0L
    private var lastBuzzerVolPushMs = 0L
    private var isDraggingBrightness = false
    private var isDraggingBuzzerVol = false
    private var isUpdatingBuzzerUi = false

    private val stateListener: () -> Unit = {
        runOnUiThread { renderUi() }
    }

    private val permissionLauncher = registerForActivityResult(
        ActivityResultContracts.RequestMultiplePermissions()
    ) { results ->
        val allEssentialGranted = getRequiredPermissions().all { perm ->
            results[perm] == true ||
                ContextCompat.checkSelfPermission(this, perm) == PackageManager.PERMISSION_GRANTED
        }
        if (allEssentialGranted) {
            startSmartNavService()
        } else {
            Toast.makeText(
                this,
                "Izin Bluetooth & Lokasi diperlukan agar SmartNav & Speedometer bekerja.",
                Toast.LENGTH_LONG
            ).show()
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.activity_main)

        tvBleStatus = findViewById(R.id.tvBleStatus)
        tvBleDetail = findViewById(R.id.tvBleDetail)
        btnToggleConnect = findViewById(R.id.btnToggleConnect)

        tvSpeedValue = findViewById(R.id.tvSpeedValue)
        tvGpsStatus = findViewById(R.id.tvGpsStatus)
        tvBatteryStatus = findViewById(R.id.tvBatteryStatus)

        ivNavIcon = findViewById(R.id.ivNavIcon)
        tvNavDistance = findViewById(R.id.tvNavDistance)
        tvNavStreet = findViewById(R.id.tvNavStreet)
        tvNavMeta = findViewById(R.id.tvNavMeta)

        tvNotifAccess = findViewById(R.id.tvNotifAccess)
        btnNotifSettings = findViewById(R.id.btnNotifSettings)
        switchPopupAlert = findViewById(R.id.switchPopupAlert)
        btnTestNav = findViewById(R.id.btnTestNav)
        btnTestPopup = findViewById(R.id.btnTestPopup)

        btnModeSpeed = findViewById(R.id.btnModeSpeed)
        btnModeMochi = findViewById(R.id.btnModeMochi)
        btnModeClock = findViewById(R.id.btnModeClock)
        btnModeLyrics = findViewById(R.id.btnModeLyrics)
        tvMediaNowPlaying = findViewById(R.id.tvMediaNowPlaying)
        tvLyricsPreview = findViewById(R.id.tvLyricsPreview)

        tvBrightnessValue = findViewById(R.id.tvBrightnessValue)
        seekBrightness = findViewById(R.id.seekBrightness)
        btnPresetNight = findViewById(R.id.btnPresetNight)
        btnPresetDay = findViewById(R.id.btnPresetDay)

        switchBuzzerMaster = findViewById(R.id.switchBuzzerMaster)
        layoutBuzzerCategories = findViewById(R.id.layoutBuzzerCategories)
        tvBuzzerVolume = findViewById(R.id.tvBuzzerVolume)
        seekBuzzerVolume = findViewById(R.id.seekBuzzerVolume)
        switchBuzzerMaps = findViewById(R.id.switchBuzzerMaps)
        switchBuzzerNotif = findViewById(R.id.switchBuzzerNotif)
        switchBuzzerBattery = findViewById(R.id.switchBuzzerBattery)
        switchBuzzerSystem = findViewById(R.id.switchBuzzerSystem)
        btnTestBuzzer = findViewById(R.id.btnTestBuzzer)

        // Muat preferensi tersimpan terakhir
        val prefs = getSharedPreferences("smartnav_prefs", Context.MODE_PRIVATE)
        val savedBrightness = prefs.getInt("brightness", 100).coerceIn(10, 100)
        val savedMode = prefs.getInt("standby_mode", SmartNavState.MODE_SPEED).coerceIn(0, SmartNavState.MODE_LYRICS)
        val savedPopup = prefs.getBoolean("popup_enabled", true)
        val savedBuzzer = BuzzerSettings(
            master = prefs.getBoolean("bz_master", true),
            maps = prefs.getBoolean("bz_maps", true),
            notif = prefs.getBoolean("bz_notif", true),
            battery = prefs.getBoolean("bz_battery", true),
            system = prefs.getBoolean("bz_system", true),
            volume = prefs.getInt("bz_vol", 100).coerceIn(10, 100)
        )

        SmartNavState.updateBrightness(savedBrightness)
        SmartNavState.updateStandbyMode(savedMode)
        SmartNavState.updatePopupEnabled(savedPopup)
        SmartNavState.updateBuzzerSettings(savedBuzzer)

        seekBrightness.progress = savedBrightness - 10
        tvBrightnessValue.text = "$savedBrightness%"
        switchPopupAlert.isChecked = savedPopup

        btnModeSpeed.setOnClickListener { selectStandbyMode(SmartNavState.MODE_SPEED) }
        btnModeMochi.setOnClickListener { selectStandbyMode(SmartNavState.MODE_MOCHI) }
        btnModeClock.setOnClickListener { selectStandbyMode(SmartNavState.MODE_CLOCK) }
        btnModeLyrics.setOnClickListener { selectStandbyMode(SmartNavState.MODE_LYRICS) }

        switchPopupAlert.setOnCheckedChangeListener { _, isChecked ->
            prefs.edit().putBoolean("popup_enabled", isChecked).apply()
            SmartNavState.updatePopupEnabled(isChecked)
        }

        btnTestPopup.setOnClickListener {
            sendTestWhatsAppPopup()
        }

        seekBrightness.setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
            override fun onProgressChanged(seekBar: SeekBar?, progress: Int, fromUser: Boolean) {
                val percent = (progress + 10).coerceIn(10, 100)
                tvBrightnessValue.text = "$percent%"
                if (fromUser) {
                    applyBrightness(percent, immediate = false)
                }
            }

            override fun onStartTrackingTouch(seekBar: SeekBar?) {
                isDraggingBrightness = true
            }

            override fun onStopTrackingTouch(seekBar: SeekBar?) {
                isDraggingBrightness = false
                val percent = ((seekBar?.progress ?: 90) + 10).coerceIn(10, 100)
                applyBrightness(percent, immediate = true)
            }
        })

        btnPresetNight.setOnClickListener {
            applyBrightness(25, immediate = true)
        }

        btnPresetDay.setOnClickListener {
            applyBrightness(100, immediate = true)
        }

        btnToggleConnect.setOnClickListener {
            if (SmartNavState.isServiceRunning) {
                stopSmartNavService()
            } else {
                requestPermissionsAndStart()
            }
        }

        btnNotifSettings.setOnClickListener {
            startActivity(Intent(Settings.ACTION_NOTIFICATION_LISTENER_SETTINGS))
        }

        btnTestNav.setOnClickListener {
            toggleTestNavigation()
        }

        val buzzerToggleListener = CompoundButton.OnCheckedChangeListener { _, _ ->
            if (!isUpdatingBuzzerUi) {
                saveAndPushBuzzerSettings()
            }
        }
        switchBuzzerMaster.setOnCheckedChangeListener(buzzerToggleListener)
        switchBuzzerMaps.setOnCheckedChangeListener(buzzerToggleListener)
        switchBuzzerNotif.setOnCheckedChangeListener(buzzerToggleListener)
        switchBuzzerBattery.setOnCheckedChangeListener(buzzerToggleListener)
        switchBuzzerSystem.setOnCheckedChangeListener(buzzerToggleListener)

        seekBuzzerVolume.setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
            override fun onProgressChanged(seekBar: SeekBar?, progress: Int, fromUser: Boolean) {
                val vol = (progress + 10).coerceIn(10, 100)
                tvBuzzerVolume.text = "$vol%"
                if (fromUser) {
                    saveAndPushBuzzerSettings(volOverride = vol, immediate = false)
                }
            }

            override fun onStartTrackingTouch(seekBar: SeekBar?) {
                isDraggingBuzzerVol = true
            }

            override fun onStopTrackingTouch(seekBar: SeekBar?) {
                isDraggingBuzzerVol = false
                val vol = ((seekBar?.progress ?: 90) + 10).coerceIn(10, 100)
                saveAndPushBuzzerSettings(volOverride = vol, immediate = true)
            }
        })

        btnTestBuzzer.setOnClickListener {
            if (!SmartNavState.buzzerSettings.master) {
                Toast.makeText(this, "Aktifkan saklar Buzzer dulu untuk tes bunyi", Toast.LENGTH_SHORT).show()
            } else if (!SmartNavState.isServiceRunning) {
                Toast.makeText(this, "Hubungkan dulu ke SmartNav untuk tes buzzer", Toast.LENGTH_SHORT).show()
            } else {
                val intent = Intent(this, SmartNavService::class.java).apply {
                    action = SmartNavService.ACTION_TEST_BUZZER
                }
                startService(intent)
            }
        }
    }

    override fun onStart() {
        super.onStart()
        SmartNavState.addListener(stateListener)
        renderUi()
    }

    override fun onResume() {
        super.onResume()
        renderUi()
    }

    override fun onStop() {
        SmartNavState.removeListener(stateListener)
        super.onStop()
    }

    private fun getRequiredPermissions(): List<String> {
        val perms = mutableListOf(
            Manifest.permission.ACCESS_FINE_LOCATION,
            Manifest.permission.ACCESS_COARSE_LOCATION
        )
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
            perms.add(Manifest.permission.BLUETOOTH_SCAN)
            perms.add(Manifest.permission.BLUETOOTH_CONNECT)
        }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            perms.add(Manifest.permission.POST_NOTIFICATIONS)
        }
        return perms
    }

    private fun requestPermissionsAndStart() {
        val missing = getRequiredPermissions().filter {
            ContextCompat.checkSelfPermission(this, it) != PackageManager.PERMISSION_GRANTED
        }
        if (missing.isEmpty()) {
            startSmartNavService()
        } else {
            permissionLauncher.launch(missing.toTypedArray())
        }
    }

    private fun startSmartNavService() {
        val intent = Intent(this, SmartNavService::class.java).apply {
            action = SmartNavService.ACTION_START
        }
        ContextCompat.startForegroundService(this, intent)
    }

    private fun stopSmartNavService() {
        val intent = Intent(this, SmartNavService::class.java).apply {
            action = SmartNavService.ACTION_STOP
        }
        startService(intent)
    }

    private fun toggleTestNavigation() {
        val current = SmartNavState.navData
        if (current.active && current.isSimulated) {
            SmartNavState.updateNavigation(NavData(active = false))
        } else {
            val sampleBmp = BleProtocol.createSampleTurnRightBitmap()
            val encoded = BleProtocol.encodeIconTo1Bit(sampleBmp)
            SmartNavState.updateNavigation(
                NavData(
                    active = true,
                    turnDistance = "250 m",
                    street = "Belok kanan ke Jl. Sudirman",
                    eta = "11:25",
                    tripInfo = "12 mnt 4.2 km",
                    iconBytes = encoded,
                    iconCrc = BleProtocol.crc32(encoded),
                    previewBitmap = sampleBmp,
                    isSimulated = true
                )
            )
        }

        if (SmartNavState.isServiceRunning) {
            val intent = Intent(this, SmartNavService::class.java).apply {
                action = SmartNavService.ACTION_PUSH_NAV
            }
            startService(intent)
        } else {
            Toast.makeText(this, "Hubungkan dulu ke SmartNav untuk mengirim tes ke ESP32", Toast.LENGTH_SHORT).show()
        }
    }

    private fun selectStandbyMode(mode: Int) {
        getSharedPreferences("smartnav_prefs", Context.MODE_PRIVATE)
            .edit()
            .putInt("standby_mode", mode)
            .apply()
        SmartNavState.updateStandbyMode(mode)

        if (SmartNavState.isServiceRunning) {
            val intent = Intent(this, SmartNavService::class.java).apply {
                action = SmartNavService.ACTION_SET_MODE
            }
            startService(intent)
        }
    }

    private fun sendTestWhatsAppPopup() {
        SmartNavState.postAlert(
            "W",
            "Budi",
            "Hati-hati di jalan bro! Kalau sempat mampir beli kopi sama gorengan dulu ya, aku tunggu di rumah"
        )
        if (SmartNavState.isServiceRunning) {
            val intent = Intent(this, SmartNavService::class.java).apply {
                action = SmartNavService.ACTION_PUSH_ALERT
            }
            startService(intent)
        } else {
            Toast.makeText(this, "Hubungkan dulu ke SmartNav untuk tes popup", Toast.LENGTH_SHORT).show()
        }
    }

    private fun saveAndPushBuzzerSettings(volOverride: Int? = null, immediate: Boolean = true) {
        val vol = (volOverride ?: (seekBuzzerVolume.progress + 10)).coerceIn(10, 100)
        val updated = BuzzerSettings(
            master = switchBuzzerMaster.isChecked,
            maps = switchBuzzerMaps.isChecked,
            notif = switchBuzzerNotif.isChecked,
            battery = switchBuzzerBattery.isChecked,
            system = switchBuzzerSystem.isChecked,
            volume = vol
        )
        getSharedPreferences("smartnav_prefs", Context.MODE_PRIVATE)
            .edit()
            .putBoolean("bz_master", updated.master)
            .putBoolean("bz_maps", updated.maps)
            .putBoolean("bz_notif", updated.notif)
            .putBoolean("bz_battery", updated.battery)
            .putBoolean("bz_system", updated.system)
            .putInt("bz_vol", updated.volume)
            .apply()

        SmartNavState.updateBuzzerSettings(updated)

        val now = System.currentTimeMillis()
        if (SmartNavState.isServiceRunning && (immediate || now - lastBuzzerVolPushMs >= 100L)) {
            lastBuzzerVolPushMs = now
            val intent = Intent(this, SmartNavService::class.java).apply {
                action = SmartNavService.ACTION_SET_BUZZER
            }
            startService(intent)
        }
    }

    private fun applyBrightness(percent: Int, immediate: Boolean) {
        val clamped = percent.coerceIn(10, 100)
        getSharedPreferences("smartnav_prefs", Context.MODE_PRIVATE)
            .edit()
            .putInt("brightness", clamped)
            .apply()

        SmartNavState.updateBrightness(clamped)

        val now = System.currentTimeMillis()
        if (SmartNavState.isServiceRunning && (immediate || now - lastBrightnessPushMs >= 80L)) {
            lastBrightnessPushMs = now
            val intent = Intent(this, SmartNavService::class.java).apply {
                action = SmartNavService.ACTION_SET_BRIGHTNESS
            }
            startService(intent)
        }
    }

    private fun isNotificationAccessEnabled(): Boolean {
        val enabledPackages = NotificationManagerCompat.getEnabledListenerPackages(this)
        return enabledPackages.contains(packageName)
    }

    private fun renderUi() {
        // 1. Status Koneksi BLE
        when (SmartNavState.connectionStatus) {
            ConnectionStatus.CONNECTED -> {
                tvBleStatus.text = "Terhubung (${SmartNavState.connectedDeviceName})"
                tvBleStatus.setTextColor(ContextCompat.getColor(this, R.color.accent_green_bright))
            }
            ConnectionStatus.CONNECTING -> {
                tvBleStatus.text = "Menghubungkan..."
                tvBleStatus.setTextColor(ContextCompat.getColor(this, R.color.accent_yellow))
            }
            ConnectionStatus.SCANNING -> {
                tvBleStatus.text = "Mencari SmartNav..."
                tvBleStatus.setTextColor(ContextCompat.getColor(this, R.color.accent_cyan))
            }
            ConnectionStatus.DISCONNECTED -> {
                tvBleStatus.text = "Belum terhubung"
                tvBleStatus.setTextColor(ContextCompat.getColor(this, R.color.accent_red))
            }
        }
        tvBleDetail.text = SmartNavState.statusMessage

        if (SmartNavState.isServiceRunning) {
            btnToggleConnect.text = "Putuskan Koneksi"
            btnToggleConnect.backgroundTintList =
                ContextCompat.getColorStateList(this, R.color.accent_red)
        } else {
            btnToggleConnect.text = "Hubungkan ke SmartNav"
            btnToggleConnect.backgroundTintList =
                ContextCompat.getColorStateList(this, R.color.accent_green)
        }

        // 2. Speedometer & Baterai
        val tel = SmartNavState.telemetry
        tvSpeedValue.text = tel.speedKmh.toString()
        tvGpsStatus.text = if (tel.gpsFix) "GPS: Terkunci" else "GPS: Mencari..."
        tvGpsStatus.setTextColor(
            ContextCompat.getColor(
                this,
                if (tel.gpsFix) R.color.accent_green_bright else R.color.text_secondary
            )
        )
        tvBatteryStatus.text = if (tel.battery >= 0) "Baterai: ${tel.battery}%" else "Baterai: --%"

        // 3. Preview Navigasi
        val nav = SmartNavState.navData
        if (nav.active) {
            tvNavDistance.text = nav.turnDistance.ifEmpty { "Navigasi Aktif" }
            tvNavStreet.text = nav.street.ifEmpty { "Ikuti rute" }
            val metaParts = listOfNotNull(
                nav.tripInfo.takeIf { it.isNotEmpty() },
                nav.eta.takeIf { it.isNotEmpty() }?.let { "ETA $it" }
            )
            tvNavMeta.text = metaParts.joinToString(" • ")
            if (nav.previewBitmap != null) {
                ivNavIcon.setImageBitmap(nav.previewBitmap)
            } else {
                ivNavIcon.setImageDrawable(null)
            }
        } else {
            tvNavDistance.text = "Menunggu Google Maps..."
            tvNavStreet.text = "Mulai navigasi di Google Maps"
            tvNavMeta.text = ""
            ivNavIcon.setImageDrawable(null)
        }

        // 4. Status Izin Notifikasi & Tombol Tes
        val notifOk = isNotificationAccessEnabled()
        tvNotifAccess.text = if (notifOk) {
            "Akses Notifikasi: Aktif ✓"
        } else {
            "Akses Notifikasi: Belum aktif (wajib untuk Google Maps)"
        }
        tvNotifAccess.setTextColor(
            ContextCompat.getColor(
                this,
                if (notifOk) R.color.accent_green_bright else R.color.accent_yellow
            )
        )

        btnTestNav.text = if (nav.active && nav.isSimulated) {
            "Hentikan Tes Navigasi"
        } else {
            "Tes Kirim Navigasi ke ESP32"
        }

        // 5. Kecerahan Layar
        if (!isDraggingBrightness) {
            val b = SmartNavState.brightnessPercent.coerceIn(10, 100)
            seekBrightness.progress = b - 10
            tvBrightnessValue.text = "$b%"
        }

        // 6. Mode Tampilan & Now Playing + Preview Lirik
        val mode = SmartNavState.standbyMode
        styleModeButton(btnModeSpeed, mode == SmartNavState.MODE_SPEED)
        styleModeButton(btnModeMochi, mode == SmartNavState.MODE_MOCHI)
        styleModeButton(btnModeClock, mode == SmartNavState.MODE_CLOCK)
        styleModeButton(btnModeLyrics, mode == SmartNavState.MODE_LYRICS)

        val media = SmartNavState.mediaData
        tvMediaNowPlaying.text = if (media.playing && media.title.isNotEmpty()) {
            val artistPart = if (media.artist.isNotEmpty()) " - ${media.artist}" else ""
            "Musik: ${media.title}$artistPart"
        } else {
            "Musik: Tidak ada lagu diputar"
        }

        val lyr = SmartNavState.lyricsData
        tvLyricsPreview.text = when {
            !media.playing || media.title.isEmpty() -> "Lirik: Putar lagu untuk sinkronisasi otomatis"
            lyr.status == LyricsRepository.STATUS_LOADING -> "Lirik: Mencari lirik..."
            lyr.status == LyricsRepository.STATUS_SYNCED -> "♪ ${lyr.currentLine.ifEmpty { "~ ~ ~" }}"
            lyr.status == LyricsRepository.STATUS_PLAIN -> "♪ (Auto) ${lyr.currentLine}"
            lyr.status == LyricsRepository.STATUS_NOT_FOUND -> "Lirik: ${lyr.currentLine.ifEmpty { "Tidak tersedia" }}"
            else -> "Lirik: Siap"
        }

        // 7. Pengaturan Buzzer & Suara
        val bz = SmartNavState.buzzerSettings
        isUpdatingBuzzerUi = true
        switchBuzzerMaster.isChecked = bz.master
        switchBuzzerMaps.isChecked = bz.maps
        switchBuzzerNotif.isChecked = bz.notif
        switchBuzzerBattery.isChecked = bz.battery
        switchBuzzerSystem.isChecked = bz.system
        isUpdatingBuzzerUi = false

        val subEnabled = bz.master
        if (!isDraggingBuzzerVol) {
            val v = bz.volume.coerceIn(10, 100)
            seekBuzzerVolume.progress = v - 10
            tvBuzzerVolume.text = "$v%"
        }
        seekBuzzerVolume.isEnabled = subEnabled
        switchBuzzerMaps.isEnabled = subEnabled
        switchBuzzerNotif.isEnabled = subEnabled
        switchBuzzerBattery.isEnabled = subEnabled
        switchBuzzerSystem.isEnabled = subEnabled
        layoutBuzzerCategories.alpha = if (subEnabled) 1.0f else 0.45f
    }

    private fun styleModeButton(button: MaterialButton, selected: Boolean) {
        if (selected) {
            button.backgroundTintList = ContextCompat.getColorStateList(this, R.color.accent_green)
            button.setTextColor(ContextCompat.getColor(this, R.color.text_primary))
        } else {
            button.backgroundTintList = ContextCompat.getColorStateList(this, R.color.card_bg)
            button.setTextColor(ContextCompat.getColor(this, R.color.text_secondary))
        }
    }
}
