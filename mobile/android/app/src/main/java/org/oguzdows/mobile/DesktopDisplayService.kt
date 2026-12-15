package org.oguzdows.mobile

import android.app.ActivityOptions
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.pm.ServiceInfo
import android.graphics.drawable.Icon
import android.hardware.display.DisplayManager
import android.media.AudioDeviceCallback
import android.media.AudioManager
import android.os.Build
import android.os.Handler
import android.os.IBinder
import android.os.Looper
import android.os.SystemClock
import android.util.Log
import android.view.Display
import androidx.core.app.ServiceCompat
import androidx.core.content.ContextCompat
import java.util.concurrent.CopyOnWriteArraySet
import java.util.concurrent.ConcurrentHashMap

/**
 * DeX-style display engine: watches Samsung DeX desktop displays, presentation displays
 * (HDMI, USB-C DP, Miracast / Wi-Fi Display) and HDMI audio, then puts the desktop on the
 * external display, or falls back to the phone's own desktop surface when the device only mirrors.
 * Uses public APIs only: no overlay window, no screen capture, no secure settings.
 */
class DesktopDisplayService : Service(), DisplayManager.DisplayListener {
    data class Snapshot(
        val displays: List<Pair<Int, String>> = emptyList(),
        val externalActive: Boolean = false,
        val mirrorFallback: Boolean = false,
        val hdmiCable: Boolean = false,
        val dexMode: Boolean = false,
        val lastError: String? = null,
    )

    private lateinit var displayManager: DisplayManager
    private lateinit var audioManager: AudioManager
    private val handler = Handler(Looper.getMainLooper())
    private val presentations = mutableMapOf<Int, DesktopPresentation>()
    private val launchAttempts = mutableMapOf<Int, Long>()
    private var events: BroadcastReceiver? = null
    private var wasMirrorFallback = false
    private var lastHomeAttempt = 0L
    @Volatile private var snapshotState = Snapshot()

    private val audioCallback = object : AudioDeviceCallback() {
        override fun onAudioDevicesAdded(addedDevices: Array<out android.media.AudioDeviceInfo>?) = sync()
        override fun onAudioDevicesRemoved(removedDevices: Array<out android.media.AudioDeviceInfo>?) = sync()
    }

    override fun onCreate() {
        super.onCreate()
        displayManager = getSystemService(DisplayManager::class.java)
        audioManager = getSystemService(AudioManager::class.java)
        createChannel()
        try {
            ServiceCompat.startForeground(
                this, NOTIFICATION_ID, buildNotification(snapshotState),
                if (Build.VERSION.SDK_INT >= 34) ServiceInfo.FOREGROUND_SERVICE_TYPE_SPECIAL_USE else 0
            )
        } catch (error: Exception) {
            Log.w(TAG, "Foreground desktop service could not start", error)
            stopSelf()
            return
        }
        instance = this
        displayManager.registerDisplayListener(this, handler)
        audioManager.registerAudioDeviceCallback(audioCallback, handler)
        val filter = IntentFilter().apply {
            addAction("android.app.action.ENTER_KNOX_DESKTOP_MODE")
            addAction("android.app.action.EXIT_KNOX_DESKTOP_MODE")
            addAction("android.intent.action.HDMI_PLUGGED")
            addAction("android.media.action.HDMI_AUDIO_PLUG")
            addAction("android.intent.action.DOCK_EVENT")
            addAction("android.hardware.usb.action.USB_DEVICE_ATTACHED")
            addAction("android.hardware.usb.action.USB_DEVICE_DETACHED")
        }
        val receiver = object : BroadcastReceiver() {
            override fun onReceive(context: Context?, intent: Intent?) { sync() }
        }
        events = receiver
        try { ContextCompat.registerReceiver(this, receiver, filter, ContextCompat.RECEIVER_EXPORTED) }
        catch (error: Exception) { Log.w(TAG, "Desktop display events unavailable", error) }
        sync()
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        sync()
        return START_STICKY
    }

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onDestroy() {
        runCatching { displayManager.unregisterDisplayListener(this) }
        runCatching { audioManager.unregisterAudioDeviceCallback(audioCallback) }
        events?.let { runCatching { unregisterReceiver(it) } }
        events = null
        presentations.values.forEach { runCatching { it.dismiss() } }
        presentations.clear()
        if (instance === this) instance = null
        super.onDestroy()
    }

    override fun onDisplayAdded(displayId: Int) = sync()
    override fun onDisplayRemoved(displayId: Int) = sync()
    override fun onDisplayChanged(displayId: Int) = sync()

    private fun sync() {
        val displays = DesktopTopology.externalDisplays(displayManager)
        val wantedIds = displays.map { it.displayId }.toSet()
        presentations.keys.filter { it !in wantedIds }.forEach { id ->
            presentations.remove(id)?.let { runCatching { it.dismiss() } }
        }
        launchAttempts.keys.filter { it !in wantedIds }.forEach { launchAttempts.remove(it) }
        activeActivityDisplays.removeAll { it != Display.DEFAULT_DISPLAY && it !in wantedIds }

        displays.forEach { display ->
            val existing = presentations[display.displayId]
            if (existing == null || !existing.isShowing) {
                if (existing != null) presentations.remove(display.displayId)
                showOn(display)
            }
        }

        val activeExternal = presentations.keys.any { it in wantedIds } ||
            activeActivityDisplays.any { it != Display.DEFAULT_DISPLAY && it in wantedIds }
        val hdmiAudio = DesktopTopology.hdmiAudio(audioManager)
        val cable = displays.isNotEmpty() || hdmiAudio
        val fallback = !activeExternal && cable
        val hdmiCable = hdmiAudio || displays.any { DesktopRules.cableDisplay(it.name ?: "") }
        val snapshot = Snapshot(
            displays = displays.map { it.displayId to (it.name ?: DesktopTopology.label(it)) },
            externalActive = activeExternal,
            mirrorFallback = fallback,
            hdmiCable = hdmiCable,
            dexMode = DesktopTopology.isDexMode(this),
            lastError = lastError,
        )
        snapshotState = snapshot
        listeners.forEach { runCatching { it(snapshot) } }
        if (fallback && !wasMirrorFallback) bringDesktopHome()
        wasMirrorFallback = fallback
        try { getSystemService(NotificationManager::class.java)?.notify(NOTIFICATION_ID, buildNotification(snapshot)) }
        catch (_: Exception) { }
    }

    private fun showOn(display: Display) {
        val id = display.displayId
        if (!DesktopRules.externalDisplay(id, display.flags, display.state)) {
            // Samsung DeX desktop displays and non-presentation displays cannot host a Presentation dialog.
            launchActivityOn(display)
            return
        }
        val wallpaper = LauncherStore(this).wallpaper()
        try {
            val presentation = DesktopPresentation(this, display, DesktopTopology.label(display), wallpaper)
            presentations[id] = presentation
            try {
                presentation.show()
                lastError = null
            } catch (error: Exception) {
                presentations.remove(id)
                lastError = "Presentation: ${error.javaClass.simpleName}"
                Log.w(TAG, "Presentation failed on display $id; launching desktop Activity", error)
                launchActivityOn(display)
            }
        } catch (error: Exception) {
            lastError = error.javaClass.simpleName
            Log.w(TAG, "Desktop presentation could not be created for display $id", error)
            launchActivityOn(display)
        }
    }

    private fun launchActivityOn(display: Display) {
        val id = display.displayId
        if (activeActivityDisplays.contains(id)) return
        val now = SystemClock.uptimeMillis()
        if (now - (launchAttempts[id] ?: 0L) < RETRY_MS) return
        launchAttempts[id] = now
        if (!launchDesktop(this, id, display.name ?: DesktopTopology.label(display))) {
            lastError = "Harici ekran Activity başlatılamadı"
        }
    }

    /** On mirror-only devices, bring the OğuzDows HOME surface forward; it switches itself to desktop. */
    private fun bringDesktopHome() {
        val now = SystemClock.uptimeMillis()
        if (now - lastHomeAttempt < 5000L) return
        lastHomeAttempt = now
        try {
            startActivity(
                Intent(this, LauncherActivity::class.java)
                    .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_SINGLE_TOP)
            )
        } catch (error: Exception) {
            Log.w(TAG, "Mirror desktop HOME could not be brought forward", error)
        }
    }

    private fun createChannel() {
        val manager = getSystemService(NotificationManager::class.java) ?: return
        val channel = NotificationChannel(CHANNEL, "OğuzDows Masaüstü", NotificationManager.IMPORTANCE_LOW)
        channel.description = "Bağlı harici ekranlarda masaüstü modunu hazır tutar."
        channel.setShowBadge(false)
        manager.createNotificationChannel(channel)
    }

    private fun buildNotification(snapshot: Snapshot): Notification {
        val controller = PendingIntent.getActivity(
            this, 0, Intent(this, DesktopActivity::class.java),
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE
        )
        val targetId = snapshot.displays.firstOrNull()?.first ?: Display.DEFAULT_DISPLAY
        val targetLabel = snapshot.displays.firstOrNull()?.second ?: "Telefon ekranı"
        val desktopIntent = Intent(this, DesktopActivity::class.java)
            .putExtra(DesktopActivity.EXTRA_DESKTOP_ON_DISPLAY, true)
            .putExtra(DesktopActivity.EXTRA_DESKTOP_DISPLAY_ID, targetId)
            .putExtra(DesktopActivity.EXTRA_DESKTOP_LABEL, targetLabel)
        val options = ActivityOptions.makeBasic().apply {
            if (targetId != Display.DEFAULT_DISPLAY) setLaunchDisplayId(targetId)
        }.toBundle()
        val desktop = PendingIntent.getActivity(
            this, 1, desktopIntent,
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE, options
        )
        val text = when {
            snapshot.externalActive -> "${snapshot.displays.size.coerceAtLeast(1)} harici ekranda masaüstü açık"
            snapshot.mirrorFallback -> "HDMI bağlı: telefon ekranı masaüstü moduna geçiyor"
            else -> "HDMI veya kablosuz ekran bağlanınca masaüstü açılır"
        }
        val title = if (snapshot.dexMode) "OğuzDows Masaüstü · DeX" else "OğuzDows Masaüstü"
        val action = Notification.Action.Builder(
            Icon.createWithResource(this, R.drawable.nazar), "Masaüstünü aç", desktop
        ).build()
        return Notification.Builder(this, CHANNEL)
            .setSmallIcon(R.drawable.nazar)
            .setContentTitle(title)
            .setContentText(text)
            .setContentIntent(controller)
            .addAction(action)
            .setOngoing(true)
            .setOnlyAlertOnce(true)
            .build()
    }

    companion object {
        private const val TAG = "OguzDesktop"
        private const val CHANNEL = "oguzdows_desktop"
        private const val NOTIFICATION_ID = 731
        private const val RETRY_MS = 4000L

        @Volatile private var instance: DesktopDisplayService? = null
        @Volatile private var lastError: String? = null
        private val activeActivityDisplays = ConcurrentHashMap.newKeySet<Int>()
        private val listeners = CopyOnWriteArraySet<(Snapshot) -> Unit>()

        fun snapshot(): Snapshot = instance?.snapshotState ?: Snapshot()
        fun addListener(listener: (Snapshot) -> Unit) {
            listeners.add(listener)
            listener(snapshot())
        }
        fun removeListener(listener: (Snapshot) -> Unit) { listeners.remove(listener) }

        internal fun activityOpened(displayId: Int) {
            activeActivityDisplays.add(displayId)
            lastError = null
            instance?.sync()
        }
        internal fun activityClosed(displayId: Int) {
            activeActivityDisplays.remove(displayId)
            instance?.sync()
        }

        fun launchDesktop(context: Context, displayId: Int, label: String = "Harici ekran"): Boolean {
            val intent = Intent(context, DesktopActivity::class.java)
                .putExtra(DesktopActivity.EXTRA_DESKTOP_ON_DISPLAY, true)
                .putExtra(DesktopActivity.EXTRA_DESKTOP_DISPLAY_ID, displayId)
                .putExtra(DesktopActivity.EXTRA_DESKTOP_LABEL, label)
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
            val options = ActivityOptions.makeBasic().apply {
                if (displayId != Display.DEFAULT_DISPLAY) setLaunchDisplayId(displayId)
            }
            return try {
                context.startActivity(intent, options.toBundle())
                true
            } catch (error: Exception) {
                Log.w(TAG, "Desktop Activity could not start on display $displayId", error)
                false
            }
        }

        fun start(context: Context) {
            try { ContextCompat.startForegroundService(context, Intent(context, DesktopDisplayService::class.java)) }
            catch (_: Exception) { /* Foreground start restrictions keep the phone app usable. */ }
        }
    }
}
