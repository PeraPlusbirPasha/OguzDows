package org.oguzdows.mobile

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.ServiceInfo
import android.hardware.display.DisplayManager
import android.os.Build
import android.os.Handler
import android.os.IBinder
import android.os.Looper
import android.view.Display
import androidx.core.app.ServiceCompat
import androidx.core.content.ContextCompat

/**
 * Watches for public secondary displays (HDMI, USB-C DisplayPort, Miracast / Wi-Fi Display)
 * and shows the OğuzDows desktop there. No overlay permission, no screen capture, no new data.
 */
class DesktopDisplayService : Service(), DisplayManager.DisplayListener {
    private lateinit var displayManager: DisplayManager
    private val handler = Handler(Looper.getMainLooper())
    private val presentations = mutableMapOf<Int, DesktopPresentation>()

    override fun onCreate() {
        super.onCreate()
        displayManager = getSystemService(DisplayManager::class.java)
        createChannel()
        ServiceCompat.startForeground(
            this, NOTIFICATION_ID, buildNotification(0),
            if (Build.VERSION.SDK_INT >= 34) ServiceInfo.FOREGROUND_SERVICE_TYPE_SPECIAL_USE else 0
        )
        displayManager.registerDisplayListener(this, handler)
        sync()
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        sync()
        return START_NOT_STICKY
    }

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onDestroy() {
        runCatching { displayManager.unregisterDisplayListener(this) }
        presentations.values.forEach { runCatching { it.dismiss() } }
        presentations.clear()
        super.onDestroy()
    }

    override fun onDisplayAdded(displayId: Int) = sync()
    override fun onDisplayRemoved(displayId: Int) = sync()
    override fun onDisplayChanged(displayId: Int) = sync()

    private fun sync() {
        val displays = displayManager.displays
        val wanted = displays.filter { DesktopRules.externalDisplay(it.displayId, it.flags, it.state) }
        val wantedIds = wanted.map { it.displayId }.toSet()
        presentations.keys.filter { it !in wantedIds }.forEach { id ->
            presentations.remove(id)?.let { runCatching { it.dismiss() } }
        }
        wanted.forEach { display ->
            val existing = presentations[display.displayId]
            if (existing == null || !existing.isShowing) {
                if (existing != null) presentations.remove(display.displayId)
                showOn(display)
            }
        }
        val manager = getSystemService(NotificationManager::class.java)
        manager?.notify(NOTIFICATION_ID, buildNotification(presentations.size))
    }

    private fun showOn(display: Display) {
        val wallpaper = LauncherStore(this).wallpaper()
        val presentation = DesktopPresentation(this, display, label(display), wallpaper)
        presentations[display.displayId] = presentation
        try {
            presentation.show()
        } catch (_: Exception) {
            presentations.remove(display.displayId)
        }
    }

    private fun label(display: Display): String {
        val name = display.name ?: ""
        return when {
            DesktopRules.wirelessDisplay(name) -> "Kablosuz ekran"
            DesktopRules.cableDisplay(name) -> "HDMI / kablolu ekran"
            else -> "Harici ekran"
        }
    }

    private fun createChannel() {
        val manager = getSystemService(NotificationManager::class.java) ?: return
        val channel = NotificationChannel(CHANNEL, "OğuzDows Masaüstü", NotificationManager.IMPORTANCE_LOW)
        channel.description = "Bağlı harici ekranlarda masaüstü modunu hazır tutar."
        channel.setShowBadge(false)
        manager.createNotificationChannel(channel)
    }

    private fun buildNotification(count: Int): Notification {
        val open = PendingIntent.getActivity(
            this, 0, Intent(this, DesktopActivity::class.java),
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE
        )
        val text = if (count > 0) "$count harici ekranda masaüstü açık" else "HDMI veya kablosuz ekran bağlanınca masaüstü açılır"
        return Notification.Builder(this, CHANNEL)
            .setSmallIcon(R.drawable.nazar)
            .setContentTitle("OğuzDows Masaüstü")
            .setContentText(text)
            .setContentIntent(open)
            .setOngoing(true)
            .setOnlyAlertOnce(true)
            .build()
    }

    companion object {
        private const val CHANNEL = "oguzdows_desktop"
        private const val NOTIFICATION_ID = 731
        fun start(context: Context) {
            try { ContextCompat.startForegroundService(context, Intent(context, DesktopDisplayService::class.java)) }
            catch (_: Exception) { /* Foreground start restrictions keep the phone app usable. */ }
        }
    }
}
