package com.smartnav.app

import android.app.Notification
import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.drawable.BitmapDrawable
import android.graphics.drawable.Drawable
import android.media.MediaMetadata
import android.media.session.MediaSessionManager
import android.media.session.PlaybackState
import android.os.Build
import android.service.notification.NotificationListenerService
import android.service.notification.StatusBarNotification

class MapsNotificationListener : NotificationListenerService() {

    companion object {
        private const val GMAPS_PACKAGE = "com.google.android.apps.maps"
        private val WHATSAPP_PACKAGES = setOf("com.whatsapp", "com.whatsapp.w4b")
        private val CALL_PACKAGES = setOf(
            "com.android.incallui",
            "com.google.android.dialer",
            "com.samsung.android.incallui",
            "com.android.server.telecom",
            "com.miui.phone"
        )
    }

    private var lastAlertSignature = ""
    private var lastAlertTimeMs = 0L

    override fun onListenerConnected() {
        super.onListenerConnected()
        try {
            activeNotifications?.forEach { sbn ->
                if (sbn.packageName == GMAPS_PACKAGE) {
                    processMapsNotification(sbn)
                }
            }
            refreshActiveMedia(fallbackNotification = null)
        } catch (_: Exception) {
        }
    }

    override fun onNotificationPosted(sbn: StatusBarNotification?) {
        if (sbn == null) return
        val pkg = sbn.packageName ?: return
        val notif = sbn.notification ?: return

        when {
            pkg == GMAPS_PACKAGE -> {
                processMapsNotification(sbn)
            }

            isMediaNotification(notif) -> {
                refreshActiveMedia(fallbackNotification = notif)
            }

            isIncomingCall(pkg, notif) -> {
                processAlertNotification(kind = "C", sbn = sbn)
            }

            pkg in WHATSAPP_PACKAGES -> {
                processWhatsAppNotification(sbn)
            }
        }
    }

    override fun onNotificationRemoved(sbn: StatusBarNotification?) {
        if (sbn == null) return
        val pkg = sbn.packageName ?: return
        val notif = sbn.notification ?: return

        if (pkg == GMAPS_PACKAGE) {
            val isOngoing = (notif.flags and Notification.FLAG_ONGOING_EVENT) != 0
            val isNavCategory = notif.category == Notification.CATEGORY_NAVIGATION
            if (isOngoing || isNavCategory) {
                if (!SmartNavState.navData.isSimulated) {
                    SmartNavState.updateNavigation(NavData(active = false))
                    notifyService(SmartNavService.ACTION_PUSH_NAV)
                }
            }
        } else if (isMediaNotification(notif)) {
            refreshActiveMedia(fallbackNotification = null)
        }
    }

    // ===================== GOOGLE MAPS =====================
    private fun processMapsNotification(sbn: StatusBarNotification) {
        val notification = sbn.notification ?: return
        val isOngoing = (notification.flags and Notification.FLAG_ONGOING_EVENT) != 0
        val isNavCategory = notification.category == Notification.CATEGORY_NAVIGATION
        if (!isOngoing && !isNavCategory) return

        val extras = notification.extras ?: return
        val rawTitle = extras.getCharSequence(Notification.EXTRA_TITLE)?.toString()?.trim().orEmpty()
        val rawText = extras.getCharSequence(Notification.EXTRA_TEXT)?.toString()?.trim().orEmpty()
        val rawBigText = extras.getCharSequence(Notification.EXTRA_BIG_TEXT)?.toString()?.trim().orEmpty()
        val rawSubText = extras.getCharSequence(Notification.EXTRA_SUB_TEXT)?.toString()?.trim().orEmpty()

        if (rawTitle.isEmpty() && rawText.isEmpty() && rawBigText.isEmpty()) return

        var turnDistance = rawTitle
        var street = if (rawBigText.isNotEmpty()) rawBigText else rawText

        if (rawTitle.contains("·")) {
            val parts = rawTitle.split("·").map { it.trim() }.filter { it.isNotEmpty() }
            if (parts.isNotEmpty()) {
                turnDistance = parts[0]
                if (parts.size > 1 && street.isEmpty()) {
                    street = parts.drop(1).joinToString(" - ")
                }
            }
        }

        if (turnDistance.isEmpty()) {
            turnDistance = street
            street = ""
        }

        var eta = ""
        val tripParts = mutableListOf<String>()
        if (rawSubText.isNotEmpty()) {
            val segments = rawSubText.split("·", "•", "-")
                .map { it.trim() }
                .filter { it.isNotEmpty() }

            for (seg in segments) {
                val lower = seg.lowercase()
                if (lower.contains("eta") || lower.contains("tiba") ||
                    Regex("^\\d{1,2}[:.]\\d{2}(\\s?[ap]m)?$").matches(lower)
                ) {
                    eta = seg.replace(Regex("(?i)\\b(eta|tiba)\\b"), "").trim()
                } else {
                    tripParts.add(seg)
                }
            }
        }
        val tripInfo = tripParts.joinToString(" ")

        val arrowBitmap = extractLargeIconBitmap(notification)
        var iconBytes: ByteArray? = SmartNavState.navData.iconBytes
        var iconCrc: Long = SmartNavState.navData.iconCrc
        var previewBmp: Bitmap? = SmartNavState.navData.previewBitmap

        if (arrowBitmap != null) {
            val encoded = BleProtocol.encodeIconTo1Bit(arrowBitmap)
            iconBytes = encoded
            iconCrc = BleProtocol.crc32(encoded)
            previewBmp = arrowBitmap
        }

        val updated = NavData(
            active = true,
            turnDistance = turnDistance,
            street = street,
            eta = eta,
            tripInfo = tripInfo,
            iconBytes = iconBytes,
            iconCrc = iconCrc,
            previewBitmap = previewBmp,
            isSimulated = false
        )

        SmartNavState.updateNavigation(updated)
        notifyService(SmartNavService.ACTION_PUSH_NAV)
    }

    // ===================== NOW PLAYING MEDIA =====================
    private fun isMediaNotification(notification: Notification): Boolean {
        val extras = notification.extras
        val hasMediaSession = extras != null && extras.containsKey(Notification.EXTRA_MEDIA_SESSION)
        val isTransport = notification.category == Notification.CATEGORY_TRANSPORT
        return hasMediaSession || isTransport
    }

    private fun refreshActiveMedia(fallbackNotification: Notification?) {
        var foundPlaying = false
        var title = ""
        var artist = ""
        var durationMs = 0L

        try {
            val msm = getSystemService(Context.MEDIA_SESSION_SERVICE) as? MediaSessionManager
            val controllers = msm?.getActiveSessions(ComponentName(this, MapsNotificationListener::class.java))
            if (!controllers.isNullOrEmpty()) {
                for (controller in controllers) {
                    val state = controller.playbackState?.state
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
                            break
                        }
                    }
                }
            }
        } catch (_: Exception) {
            // Fallback ke extras notifikasi jika OEM membatasi MediaSessionManager
            if (fallbackNotification != null) {
                val extras = fallbackNotification.extras
                val t = extras?.getCharSequence(Notification.EXTRA_TITLE)?.toString()?.trim().orEmpty()
                val a = extras?.getCharSequence(Notification.EXTRA_TEXT)?.toString()?.trim().orEmpty()
                if (t.isNotEmpty()) {
                    foundPlaying = true
                    title = t
                    artist = a
                }
            }
        }

        val newMedia = if (foundPlaying) {
            MediaData(playing = true, title = title, artist = artist, durationMs = durationMs)
        } else {
            MediaData(playing = false, title = "", artist = "", durationMs = 0L)
        }

        if (SmartNavState.mediaData != newMedia) {
            SmartNavState.updateMedia(newMedia)
            notifyService(SmartNavService.ACTION_PUSH_MEDIA)
        }
    }

    // ===================== TELEPON & WHATSAPP POPUP =====================
    private fun isIncomingCall(pkg: String, notification: Notification): Boolean {
        if (notification.category == Notification.CATEGORY_CALL) return true
        val isOngoing = (notification.flags and Notification.FLAG_ONGOING_EVENT) != 0
        return pkg in CALL_PACKAGES && isOngoing
    }

    private fun processWhatsAppNotification(sbn: StatusBarNotification) {
        val notif = sbn.notification ?: return
        // Abaikan ringkasan grup ("5 pesan dari 2 chat")
        if ((notif.flags and Notification.FLAG_GROUP_SUMMARY) != 0) return

        // Jika panggilan suara/video WhatsApp -> tandai sebagai Call ("C")
        if (notif.category == Notification.CATEGORY_CALL) {
            processAlertNotification(kind = "C", sbn = sbn)
            return
        }

        // Abaikan notifikasi latar belakang WA (misal "Mencadangkan pesan..." / "WhatsApp Web aktif")
        if ((notif.flags and Notification.FLAG_ONGOING_EVENT) != 0) return

        processAlertNotification(kind = "W", sbn = sbn)
    }

    private fun processAlertNotification(kind: String, sbn: StatusBarNotification) {
        val prefs = getSharedPreferences("smartnav_prefs", Context.MODE_PRIVATE)
        val enabled = prefs.getBoolean("popup_enabled", true)
        if (!enabled) return

        val extras = sbn.notification?.extras ?: return
        val sender = extras.getCharSequence(Notification.EXTRA_TITLE)?.toString()?.trim().orEmpty()
        val rawBig = extras.getCharSequence(Notification.EXTRA_BIG_TEXT)?.toString()?.trim().orEmpty()
        val rawText = extras.getCharSequence(Notification.EXTRA_TEXT)?.toString()?.trim().orEmpty()
        val msg = if (rawBig.isNotEmpty()) rawBig else rawText
        if (sender.isEmpty()) return

        // Abaikan pesan sistem WA yang bukan chat
        val lowerSender = sender.lowercase()
        val lowerMsg = msg.lowercase()
        if (kind == "W" && (lowerSender == "whatsapp" || lowerMsg.contains("checking for new messages") ||
                lowerMsg.contains("memeriksa pesan baru"))
        ) {
            return
        }

        val sig = "$kind|$sender|$msg"
        val now = System.currentTimeMillis()
        if (sig == lastAlertSignature && (now - lastAlertTimeMs) < 3500L) {
            return
        }
        lastAlertSignature = sig
        lastAlertTimeMs = now

        val finalMsg = if (msg.isNotEmpty()) msg else if (kind == "C") "Panggilan masuk..." else "Pesan baru"
        SmartNavState.postAlert(kind = kind, sender = sender, message = finalMsg)
        notifyService(SmartNavService.ACTION_PUSH_ALERT)
    }

    // ===================== BITMAP HELPER =====================
    @Suppress("DEPRECATION")
    private fun extractLargeIconBitmap(notification: Notification): Bitmap? {
        try {
            val icon = notification.getLargeIcon()
            if (icon != null) {
                val drawable = icon.loadDrawable(this)
                if (drawable != null) return drawableToBitmap(drawable)
            }
        } catch (_: Exception) {
        }

        return try {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
                notification.extras?.getParcelable(Notification.EXTRA_LARGE_ICON, Bitmap::class.java)
            } else {
                notification.extras?.getParcelable(Notification.EXTRA_LARGE_ICON) as? Bitmap
            }
        } catch (_: Exception) {
            null
        }
    }

    private fun drawableToBitmap(drawable: Drawable): Bitmap {
        if (drawable is BitmapDrawable && drawable.bitmap != null) {
            return drawable.bitmap
        }
        val width = if (drawable.intrinsicWidth > 0) drawable.intrinsicWidth else 96
        val height = if (drawable.intrinsicHeight > 0) drawable.intrinsicHeight else 96
        val bmp = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888)
        val canvas = Canvas(bmp)
        drawable.setBounds(0, 0, canvas.width, canvas.height)
        drawable.draw(canvas)
        return bmp
    }

    private fun notifyService(action: String) {
        if (!SmartNavState.isServiceRunning) return
        try {
            val intent = Intent(this, SmartNavService::class.java).apply {
                this.action = action
            }
            startService(intent)
        } catch (_: Exception) {
        }
    }
}
