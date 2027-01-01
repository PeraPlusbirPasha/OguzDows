package org.oguzdows.mobile

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.Context
import android.content.Intent
import android.net.Uri
import android.os.Handler
import android.os.IBinder
import android.os.Looper
import android.os.SystemClock
import android.provider.OpenableColumns
import java.io.File
import java.io.InterruptedIOException
import java.io.InputStream
import java.security.MessageDigest
import java.util.concurrent.Executors

/** Explicit, stop-notification-owned lifetime. Switching apps does NOT disconnect file transfers. */
class NearbyService : Service() {
    companion object {
        @Volatile var current: NearbyService? = null; private set
        const val STOP = "org.oguzdows.mobile.NEARBY_STOP"
        fun start(context: Context) = androidx.core.content.ContextCompat.startForegroundService(context, Intent(context, NearbyService::class.java))
    }
    @Volatile var identity: NearbyIdentity? = null; private set
    @Volatile var host: NearbyHost? = null; private set
    @Volatile var discovery: NearbyDiscovery? = null; private set
    @Volatile var status = "Yakındaki cihazlar aranıyor…"; private set
    @Volatile private var closed = false
    private val guard = Any()
    private val jobs = linkedMapOf<String, NearbyOutgoing>()
    private val activeClients = mutableMapOf<String, NearbyClient>()
    private val activeSources = mutableMapOf<String, InputStream>()
    @Volatile var desktopNotificationsEnabled = false; private set
    @Volatile var desktopNotificationsStatus = ""; private set
    private var notificationClient: NearbyClient? = null
    private var notificationPeerKey = ""
    private var notificationSeq = 0L
    private var notificationSubscribed = false
    private var notificationWorkerRunning = false
    private var selecting = false
    private val workers = Executors.newFixedThreadPool(3)
    private val handler = Handler(Looper.getMainLooper())
    private val expires = Runnable { status = "Bir saatlik görünürlük doldu."; stopSelf() }
    override fun onCreate() {
        super.onCreate(); current = this
        val manager = getSystemService(NotificationManager::class.java)
        manager.createNotificationChannel(NotificationChannel("oguzkopru-nearby", "OğuzKöprü dosya aktarımı", NotificationManager.IMPORTANCE_LOW))
        startForeground(709, notification("Yerel ağda görünürlük başlatılıyor"))
        handler.postDelayed(expires, NearbyRules.VISIBLE_TTL)
        desktopNotificationsEnabled = getSharedPreferences("oguzkopru-nearby", MODE_PRIVATE).getBoolean("desktop_notifications", false)
        workers.execute {
            var opened: NearbyHost? = null; var found: NearbyDiscovery? = null
            try {
                val own = NearbyIdentity.local(this)
                opened = NearbyHost(this, own) { incomingNotice() }.start()
                found = NearbyDiscovery(this, own, opened.server.port, opened.server.pin).start()
                synchronized(guard) {
                    if (closed) { found.close(); opened.close(); return@execute }
                    identity = own; host = opened; discovery = found
                    status = "Görünürsün. Cihazı seçip dosyanı gönder."
                }
                handler.post { if (!closed) getSystemService(NotificationManager::class.java).notify(709, notification("Yerel ağda görünür · aktarımlar uygulama dışında da sürer")) }
                if (desktopNotificationsEnabled) startNotificationWorker()
            } catch (error: Exception) {
                found?.close(); opened?.close(); status = NearbyRules.error(error)
                handler.post { if (!closed) stopSelf() }
            }
        }
    }
    private fun notification(message: String): Notification {
        val open = PendingIntent.getActivity(this, 709, Intent(this, NearbyActivity::class.java), PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE)
        val stop = PendingIntent.getService(this, 710, Intent(this, NearbyService::class.java).setAction(STOP), PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE)
        return Notification.Builder(this, "oguzkopru-nearby").setSmallIcon(R.drawable.nazar)
            .setContentTitle("OğuzKöprü · yakındaki cihazlar").setContentText(message).setContentIntent(open)
            .setVisibility(Notification.VISIBILITY_PRIVATE).setOngoing(true).setOnlyAlertOnce(true)
            .addAction(Notification.Action.Builder(null, "Durdur", stop).build()).build()
    }
    private fun incomingNotice() {
        handler.post { if (!closed) getSystemService(NotificationManager::class.java).notify(709, notification("Yeni dosya isteği · kabul etmek için aç")) }
    }
    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        if (intent?.action == STOP) stopSelf()
        return START_NOT_STICKY
    }
    fun setDesktopNotifications(enabled: Boolean) {
        getSharedPreferences("oguzkopru-nearby", MODE_PRIVATE).edit().putBoolean("desktop_notifications", enabled).apply()
        desktopNotificationsEnabled = enabled
        if (enabled) {
            desktopNotificationsStatus = "Masaüstü bildirimleri: görünen masaüstünün onayı bekleniyor…"
            startNotificationWorker()
        } else {
            desktopNotificationsStatus = ""
            RemoteNotificationCenter.clear()
            val client = synchronized(guard) {
                val current = notificationClient; notificationClient = null; notificationSubscribed = false
                notificationPeerKey = ""; notificationSeq = 0L; current
            }
            Thread({
                try { client?.unsubscribeNotifications() } catch (_: Exception) { }
                try { client?.close() } catch (_: Exception) { }
            }, "oguzkopru-notif-off").start()
        }
    }

    private fun startNotificationWorker() {
        synchronized(guard) { if (notificationWorkerRunning) return; notificationWorkerRunning = true }
        try { workers.execute { notificationLoop() } }
        catch (_: java.util.concurrent.RejectedExecutionException) { synchronized(guard) { notificationWorkerRunning = false } }
    }

    private fun notificationLoop() {
        try {
            while (!closed) {
                if (!desktopNotificationsEnabled) { Thread.sleep(250); continue }
                try {
                    val own = identity
                    val peer = peers().firstOrNull { it.device.kind == "pc" || it.device.kind == "pi" }
                    if (own == null || peer == null) {
                        desktopNotificationsStatus = "Masaüstü bildirimleri: görünen masaüstü bekleniyor…"
                        Thread.sleep(3000); continue
                    }
                    val key = "${peer.device.id}|${peer.host}|${peer.port}|${peer.pin}"
                    val client = synchronized(guard) {
                        if (notificationPeerKey != key) {
                            try { notificationClient?.close() } catch (_: Exception) { }
                            notificationClient = null; notificationSubscribed = false; notificationSeq = 0L
                            notificationPeerKey = key
                            RemoteNotificationCenter.clear()
                        }
                        notificationClient ?: NearbyClient(peer).also { notificationClient = it }
                    }
                    if (!notificationSubscribed) {
                        desktopNotificationsStatus = "Masaüstü bildirimleri: ${peer.device.name} üzerinde onayla…"
                        client.subscribeNotifications(own) { closed }
                        synchronized(guard) { notificationSubscribed = true }
                        desktopNotificationsStatus = "Masaüstü bildirimleri: ${peer.device.name} onaylandı, alınıyor…"
                    }
                    val since = synchronized(guard) { notificationSeq }
                    val events = client.pollNotifications(since)
                    if (events.isNotEmpty()) {
                        synchronized(guard) { notificationSeq = maxOf(notificationSeq, events.last().seq) }
                        RemoteNotificationCenter.replace(events)
                        events.lastOrNull()?.let { MessageNotifications.showDesktop(this, it.app, it.title, it.body) }
                    }
                    Thread.sleep(NearbyRules.NOTIFICATION_POLL_MS)
                } catch (_: InterruptedException) { break }
                catch (error: Exception) {
                    synchronized(guard) {
                        try { notificationClient?.close() } catch (_: Exception) { }
                        notificationClient = null; notificationSubscribed = false; notificationPeerKey = ""; notificationSeq = 0L
                    }
                    RemoteNotificationCenter.clear()
                    if (!closed && desktopNotificationsEnabled) {
                        desktopNotificationsStatus = "Masaüstü bildirimleri: " + NearbyRules.error(error) + " Yeniden denenecek…"
                        try { Thread.sleep(10000) } catch (_: InterruptedException) { break }
                    }
                }
            }
        } catch (_: InterruptedException) { }
        finally { synchronized(guard) { notificationWorkerRunning = false } }
    }

    fun rename(name: String) {
        val valid = NearbyRules.text(name)
        getSharedPreferences("oguzkopru-nearby", MODE_PRIVATE).edit().putString("name", valid).apply()
        val own = identity?.copy(name = valid) ?: return
        identity = own; host?.device = own; discovery?.device = own
        workers.execute { discovery?.announce() }
    }
    fun peers() = discovery?.snapshot() ?: emptyList()
    fun incoming() = host?.snapshot() ?: emptyList()
    fun outgoing(): List<NearbyOutgoing> = synchronized(guard) { jobs.values.map { it.copy() } }
    fun refresh() { if (!closed) try { workers.execute { discovery?.announce() } } catch (_: java.util.concurrent.RejectedExecutionException) { } }
    fun accept(id: String, allow: Boolean) {
        try { requireNotNull(host).approve(id, allow); status = if (allow) "Kabul edildi. Alım ve kalıcı kayıt otomatik." else "Dosya reddedildi." }
        catch (error: Exception) { status = NearbyRules.error(error) }
    }
    fun cancelIncoming(id: String) { host?.cancel(id) }
    fun cancelOutgoing(id: String) {
        val handles = synchronized(guard) { jobs[id]?.cancelled = true; activeClients[id] to activeSources[id] }
        Thread({ handles.first?.close(); try { handles.second?.close() } catch (_: Exception) { } }, "oguzkopru-cancel").start()
    }
    fun send(peer: NearbyPeer, uris: List<Uri>) {
        if (closed || host == null || peers().none { it.device.id == peer.device.id && it.pin == peer.pin && it.host == peer.host }) {
            status = "Seçtiğin cihaz artık görünür değil. Yenile ve tekrar seç."; return
        }
        if (uris.size !in 1..NearbyRules.MAX_ITEMS) { status = "En çok 8 dosya seç."; return }
        synchronized(guard) {
            if (selecting || closed) { status = "Seçilen dosyalar hazırlanıyor; kısa bir süre bekle."; return }
            selecting = true
        }
        // A document provider query may block. Never perform it on the Activity/UI thread.
        try { workers.execute { try { enqueue(peer, uris.toList()) } finally { synchronized(guard) { selecting = false } } } }
        catch (_: java.util.concurrent.RejectedExecutionException) { synchronized(guard) { selecting = false } }
    }
    private fun enqueue(peer: NearbyPeer, uris: List<Uri>) {
        // Only user-selected SAF content URIs. No arbitrary file paths, permissions or persisted document grants.
        for (uri in uris) {
            try {
                if (closed) throw InterruptedIOException("Görünürlük kapalı")
                require(uri.scheme == "content")
                var name = "Seçilen dosya"; var expected = -1L
                contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE), null, null, null)?.use { cursor ->
                    if (cursor.moveToFirst()) {
                        name = cursor.getString(0) ?: name
                        if (!cursor.isNull(1)) expected = cursor.getLong(1)
                    }
                }
                NearbyRules.file(org.json.JSONObject().put("name", name).put("bytes", expected.coerceAtLeast(0)).put("sha256", "0".repeat(64)))
                val reserved = if (expected >= 0) expected else NearbyRules.MAX_FILE
                val row = NearbyOutgoing(BridgeRules.token(16), name, peer.device.name, total = reserved)
                synchronized(guard) {
                    val active = jobs.values.filter { !it.done }
                    if (active.size >= NearbyRules.MAX_ITEMS || active.sumOf { it.total } + reserved > NearbyRules.BUDGET) throw BridgeDenied(413)
                    jobs[row.id] = row
                    val finished = jobs.values.filter { it.done }
                    finished.take((finished.size - 24).coerceAtLeast(0)).forEach { jobs.remove(it.id) }
                }
                workers.execute { sendOne(peer, uri, expected, row) }
            } catch (error: Exception) { status = NearbyRules.error(error); return }
        }
    }

    private fun sendOne(peer: NearbyPeer, uri: Uri, expected: Long, row: NearbyOutgoing) {
        val folder = File(cacheDir, "kopru-send-${row.id}")
        val file = File(folder, "selected")
        try {
            check(folder.mkdir())
            val estimate = if (expected >= 0) expected else 0L
            if (folder.usableSpace < estimate + 16L * 1024 * 1024) throw BridgeDenied(507)
            val digest = MessageDigest.getInstance("SHA-256"); var size = 0L
            requireNotNull(contentResolver.openInputStream(uri)).use { input ->
                synchronized(guard) { if (closed || row.cancelled) { input.close(); throw InterruptedIOException("İptal edildi") }; activeSources[row.id] = input }
                file.outputStream().use { output ->
                val buffer = ByteArray(65536)
                while (true) {
                    if (closed || row.cancelled) throw InterruptedIOException("İptal edildi")
                    val n = input.read(buffer); if (n < 0) break
                    size += n; require(size <= NearbyRules.MAX_FILE && (expected < 0 || size <= expected))
                    if (size % (4L * 1024 * 1024) < buffer.size && folder.usableSpace < 16L * 1024 * 1024) throw BridgeDenied(507)
                    output.write(buffer, 0, n); digest.update(buffer, 0, n)
                }
            } }
            synchronized(guard) { activeSources.remove(row.id) }
            require(expected < 0 || expected == size)
            val hash = digest.digest().joinToString("") { "%02x".format(it.toInt() and 255) }
            synchronized(guard) { row.total = size }
            val own = identity ?: throw InterruptedIOException("Görünürlük kapalı")
            NearbyClient(peer).use { client ->
                synchronized(guard) { if (closed || row.cancelled) throw InterruptedIOException("İptal edildi"); activeClients[row.id] = client }
                client.send(own, BridgeItem(row.id, row.name, size, hash), file,
                    update = { message, current, total -> synchronized(guard) { row.status = message; row.current = current; row.total = total } },
                    cancelled = { closed || row.cancelled })
            }
        } catch (error: Exception) { synchronized(guard) { row.status = NearbyRules.error(error) } }
        finally { folder.deleteRecursively(); synchronized(guard) { activeClients.remove(row.id); activeSources.remove(row.id); row.done = true } }
    }
    override fun onBind(intent: Intent?): IBinder? = null
    override fun onTimeout(startId: Int, fgsType: Int) { stopSelf() }
    override fun onDestroy() {
        handler.removeCallbacks(expires)
        synchronized(guard) { closed = true; jobs.values.forEach { it.cancelled = true } }
        val handles = synchronized(guard) { (activeClients.values + listOfNotNull(notificationClient)).toList() to activeSources.values.toList() }
        val found = discovery; val opened = host
        discovery = null; host = null
        if (current === this) current = null
        Thread({
            handles.first.forEach { it.close() }; handles.second.forEach { try { it.close() } catch (_: Exception) { } }
            found?.close(); opened?.close()
        }, "oguzkopru-stop").start()
        workers.shutdown() // Accepted tasks observe cancellation and always clean their private snapshots.
        stopForeground(STOP_FOREGROUND_REMOVE)
        super.onDestroy()
    }
}
