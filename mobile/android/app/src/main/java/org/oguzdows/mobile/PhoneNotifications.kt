package org.oguzdows.mobile

import android.app.Notification
import android.app.PendingIntent
import android.content.Context
import android.service.notification.NotificationListenerService
import android.service.notification.StatusBarNotification
import androidx.core.app.NotificationManagerCompat
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow

/** One active system notification, mirrored read-only for the launcher panel. */
data class PhoneNotification(
    val key: String,
    val packageName: String,
    val title: String,
    val text: String,
    val timeMs: Long,
    val ongoing: Boolean,
)

/**
 * In-process bridge between the system-bound [OguzNotificationListener] and the
 * launcher UI. The listener only exists after the user grants notification
 * access in system settings; nothing is read before that grant.
 */
object NotificationCenter {
    private const val MAX_ITEMS = 50
    private val _items = MutableStateFlow<List<PhoneNotification>>(emptyList())
    val items: StateFlow<List<PhoneNotification>> = _items.asStateFlow()
    private val lock = Any()
    private val byKey = LinkedHashMap<String, PhoneNotification>()
    private val intents = HashMap<String, PendingIntent>()
    @Volatile private var listener: OguzNotificationListener? = null

    fun granted(context: Context): Boolean = try {
        NotificationManagerCompat.getEnabledListenerPackages(context).contains(context.packageName)
    } catch (_: Exception) { false }

    internal fun attach(service: OguzNotificationListener) { listener = service }
    internal fun detach(service: OguzNotificationListener) { if (listener === service) listener = null }

    fun reloadCurrent() { listener?.let { reload(it) } }

    internal fun reload(service: OguzNotificationListener) {
        synchronized(lock) {
            byKey.clear(); intents.clear()
            for (sbn in service.activeNotifications) putLocked(sbn)
            publishLocked()
        }
    }

    internal fun upsert(service: OguzNotificationListener, sbn: StatusBarNotification) {
        synchronized(lock) { putLocked(sbn); publishLocked() }
    }

    internal fun remove(key: String) {
        synchronized(lock) {
            if (byKey.remove(key) != null) { intents.remove(key); publishLocked() }
        }
    }

    /** Opens the notification's own content intent (system behavior), then dismisses it. */
    fun open(key: String): Boolean {
        val intent = synchronized(lock) { intents[key] } ?: return false
        val sent = try { intent.send(); true } catch (_: Exception) { false }
        if (sent) dismiss(key)
        return sent
    }

    fun dismiss(key: String) {
        try { listener?.cancelNotification(key) } catch (_: Exception) { /* already gone */ }
        remove(key)
    }

    fun dismissAll() {
        val keys = synchronized(lock) { byKey.values.filter { !it.ongoing }.map { it.key } }
        keys.forEach { dismiss(it) }
    }

    private fun putLocked(sbn: StatusBarNotification) {
        val notification = sbn.notification
        val extras = notification.extras
        val title = extras?.getCharSequence(Notification.EXTRA_TITLE)?.toString().orEmpty()
        val text = (extras?.getCharSequence(Notification.EXTRA_TEXT)
            ?: extras?.getCharSequence(Notification.EXTRA_BIG_TEXT))?.toString().orEmpty()
        byKey[sbn.key] = PhoneNotification(
            key = sbn.key,
            packageName = sbn.packageName.orEmpty(),
            title = title,
            text = text,
            timeMs = sbn.postTime,
            ongoing = (notification.flags and Notification.FLAG_ONGOING_EVENT) != 0,
        )
        val intent = notification.contentIntent
        if (intent != null) intents[sbn.key] = intent else intents.remove(sbn.key)
    }

    private fun publishLocked() {
        _items.value = byKey.values.sortedByDescending { it.timeMs }.take(MAX_ITEMS)
    }
}

/**
 * System-bound listener. Declared in the manifest with
 * BIND_NOTIFICATION_LISTENER_SERVICE; the system binds it only while the user
 * has granted notification access to OğuzDows.
 */
class OguzNotificationListener : NotificationListenerService() {
    override fun onListenerConnected() {
        NotificationCenter.attach(this)
        NotificationCenter.reload(this)
    }

    override fun onListenerDisconnected() {
        NotificationCenter.detach(this)
    }

    override fun onNotificationPosted(sbn: StatusBarNotification?) {
        if (sbn != null) NotificationCenter.upsert(this, sbn)
    }

    override fun onNotificationPosted(sbn: StatusBarNotification?, ranking: Ranking?) {
        if (sbn != null) NotificationCenter.upsert(this, sbn)
    }

    override fun onNotificationRemoved(sbn: StatusBarNotification?) {
        if (sbn != null) NotificationCenter.remove(sbn.key)
    }
}
