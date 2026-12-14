package com.smartnav.app

import android.app.Notification
import android.content.Intent
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.drawable.BitmapDrawable
import android.graphics.drawable.Drawable
import android.os.Build
import android.service.notification.NotificationListenerService
import android.service.notification.StatusBarNotification

class MapsNotificationListener : NotificationListenerService() {

    companion object {
        private const val GMAPS_PACKAGE = "com.google.android.apps.maps"
    }

    override fun onListenerConnected() {
        super.onListenerConnected()
        // Cek apakah Google Maps sedang navigasi saat listener baru tersambung
        try {
            activeNotifications?.forEach { sbn ->
                if (sbn.packageName == GMAPS_PACKAGE) {
                    processMapsNotification(sbn)
                }
            }
        } catch (_: Exception) {
        }
    }

    override fun onNotificationPosted(sbn: StatusBarNotification?) {
        if (sbn == null || sbn.packageName != GMAPS_PACKAGE) return
        processMapsNotification(sbn)
    }

    override fun onNotificationRemoved(sbn: StatusBarNotification?) {
        if (sbn == null || sbn.packageName != GMAPS_PACKAGE) return
        val notif = sbn.notification ?: return
        val isOngoing = (notif.flags and Notification.FLAG_ONGOING_EVENT) != 0
        val isNavCategory = notif.category == Notification.CATEGORY_NAVIGATION

        if (isOngoing || isNavCategory) {
            if (!SmartNavState.navData.isSimulated) {
                SmartNavState.updateNavigation(NavData(active = false))
                notifyServiceNavChanged()
            }
        }
    }

    private fun processMapsNotification(sbn: StatusBarNotification) {
        val notification = sbn.notification ?: return
        val isOngoing = (notification.flags and Notification.FLAG_ONGOING_EVENT) != 0
        val isNavCategory = notification.category == Notification.CATEGORY_NAVIGATION

        // Abaikan notifikasi promo / review Google Maps yang bukan navigasi aktif
        if (!isOngoing && !isNavCategory) return

        val extras = notification.extras ?: return
        val rawTitle = extras.getCharSequence(Notification.EXTRA_TITLE)?.toString()?.trim().orEmpty()
        val rawText = extras.getCharSequence(Notification.EXTRA_TEXT)?.toString()?.trim().orEmpty()
        val rawBigText = extras.getCharSequence(Notification.EXTRA_BIG_TEXT)?.toString()?.trim().orEmpty()
        val rawSubText = extras.getCharSequence(Notification.EXTRA_SUB_TEXT)?.toString()?.trim().orEmpty()

        if (rawTitle.isEmpty() && rawText.isEmpty() && rawBigText.isEmpty()) {
            return
        }

        // Pisahkan jarak belok dan nama jalan / instruksi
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

        // Parse subText (contoh: "15 mnt · 5,4 km · 11.20 ETA" atau "12 min · 4.1 km · 10:45 AM ETA")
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

        // Ambil bitmap ikon panah dari LargeIcon notifikasi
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
        notifyServiceNavChanged()
    }

    @Suppress("DEPRECATION")
    private fun extractLargeIconBitmap(notification: Notification): Bitmap? {
        try {
            val icon = notification.getLargeIcon()
            if (icon != null) {
                val drawable = icon.loadDrawable(this)
                if (drawable != null) {
                    return drawableToBitmap(drawable)
                }
            }
        } catch (_: Exception) {
        }

        return try {
            val parcelable = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
                notification.extras?.getParcelable(Notification.EXTRA_LARGE_ICON, Bitmap::class.java)
            } else {
                notification.extras?.getParcelable(Notification.EXTRA_LARGE_ICON) as? Bitmap
            }
            parcelable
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

    private fun notifyServiceNavChanged() {
        if (!SmartNavState.isServiceRunning) return
        try {
            val intent = Intent(this, SmartNavService::class.java).apply {
                action = SmartNavService.ACTION_PUSH_NAV
            }
            startService(intent)
        } catch (_: Exception) {
        }
    }
}
