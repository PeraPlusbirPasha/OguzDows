package org.oguzdows.mobile

import android.os.SystemClock
import org.json.JSONObject
import java.io.File
import java.io.InterruptedIOException

/** No pairing step: post metadata, await the recipient's ONE accept, then stream automatically. */
class NearbyClient(private val peer: NearbyPeer) : AutoCloseable {
    private val tls: BridgeClient
    init {
        require(BridgeRules.localAddress(peer.host) && peer.port in 1024..65535 && BridgeRules.hash(peer.pin))
        NearbyIdentity.parse(peer.device.json())
        // Only reuse the pinned TLS transport. This empty compatibility value is never encoded, advertised or paired.
        tls = BridgeClient(BridgeInvitation(peer.host, peer.port, peer.pin, ""))
    }
    fun send(sender: NearbyIdentity, item: BridgeItem, file: File,
             update: (String, Long, Long) -> Unit = { _, _, _ -> }, cancelled: () -> Boolean = { false }): JSONObject {
        NearbyRules.file(NearbyRules.fileJson(item)); require(file.length() == item.bytes)
        if (cancelled()) throw InterruptedIOException("İptal edildi")
        tls.cancelled = cancelled; tls.progress = { current, total -> update("Gönderiliyor", current, total) }
        fun json(method: String, path: String, value: JSONObject? = null, source: File? = null) = NearbyRules.decode(tls.request(method, path, value, source))
        val reply = json("POST", "/v2/transfers", JSONObject().put("sender", sender.json()).put("file", NearbyRules.fileJson(item)))
        NearbyRules.keys(reply, setOf("id", "token", "status"))
        val id = reply.getString("id"); val token = reply.getString("token")
        require(BridgeRules.id(id) && BridgeRules.hash(token) && reply.getString("status") == "pending")
        val path = "/v2/transfers/$id"; tls.bearer = token
        try {
            val until = SystemClock.elapsedRealtime() + NearbyRules.REQUEST_TTL
            while (true) {
                if (cancelled() || SystemClock.elapsedRealtime() > until) throw InterruptedIOException("Alıcı kabul etmedi veya gönderim iptal edildi")
                val state = json("GET", path)
                require(state.getString("id") == id && NearbyRules.integer(state, "bytes") == item.bytes && state.getString("sha256") == item.sha256)
                val status = state.getString("status")
                if (status == "approved") break
                if (status != "pending") throw BridgeDenied(409)
                update("Alıcının kabulü bekleniyor", 0, item.bytes)
                Thread.sleep(500)
            }
            val result = json("PUT", path, source = file)
            require(result.getString("id") == id && result.getString("status") == "completed" && NearbyRules.integer(result, "bytes") == item.bytes && result.getString("sha256") == item.sha256)
            update("Gönderildi · alıcıya kaydedildi", item.bytes, item.bytes)
            return result
        } catch (error: Exception) {
            tls.cancelled = { false }
            try { json("POST", "$path/cancel") } catch (_: Exception) { }
            throw error
        } finally { tls.bearer = null }
    }
    /** Ask the desktop once; the user approves in the desktop bridge window. Returns the subscription token. */
    fun subscribeNotifications(sender: NearbyIdentity, cancelled: () -> Boolean = { false }): String {
        fun json(method: String, path: String, value: JSONObject? = null, limit: Int = 8192) =
            NearbyRules.decode(tls.request(method, path, value, limit = limit.toLong()), limit)
        tls.cancelled = cancelled
        val reply = json("POST", "/v2/notifications/subscribe", JSONObject().put("device", sender.json()))
        NearbyRules.keys(reply, setOf("id", "token", "status"))
        val id = reply.getString("id"); val token = reply.getString("token")
        require(BridgeRules.id(id) && BridgeRules.hash(token) && reply.getString("status") == "pending")
        tls.bearer = token
        try {
            val until = SystemClock.elapsedRealtime() + NearbyRules.REQUEST_TTL
            while (true) {
                if (cancelled()) throw InterruptedIOException("İptal edildi")
                if (SystemClock.elapsedRealtime() > until) throw InterruptedIOException("Masaüstü onayı gelmedi")
                val state = json("GET", "/v2/notifications/subscribe/$id")
                NearbyRules.keys(state, setOf("id", "status"))
                require(state.getString("id") == id)
                when (state.getString("status")) {
                    "approved" -> { tls.cancelled = { false }; return token }
                    "pending" -> Thread.sleep(500)
                    "expired" -> throw BridgeDenied(410)
                    else -> throw BridgeDenied(409)
                }
            }
        } catch (error: Exception) {
            tls.cancelled = { false }; tls.bearer = null; throw error
        }
    }

    fun pollNotifications(since: Long): List<BridgeNotification> {
        require(tls.bearer != null) { "Bildirim aboneliği yok" }
        require(since >= 0)
        val reply = NearbyRules.decode(
            tls.request("POST", "/v2/notifications/poll", JSONObject().put("since", since), limit = 262144), 262144)
        NearbyRules.keys(reply, setOf("notifications", "last"))
        val last = NearbyRules.integer(reply, "last"); require(last >= since)
        val array = reply.getJSONArray("notifications"); require(array.length() <= NearbyRules.MAX_NOTIFICATIONS)
        fun text(value: String, max: Int, allowNewline: Boolean = false): String {
            require(value.length <= max && value.none { it.code < 0x20 && !(allowNewline && (it == '\n' || it == '\t')) }) { "Bildirim metni uygun değil" }
            return value
        }
        val events = (0 until array.length()).map { i ->
            val item = array.getJSONObject(i)
            NearbyRules.keys(item, setOf("seq", "app", "title", "body", "ts"))
            val seq = NearbyRules.integer(item, "seq"); val ts = NearbyRules.integer(item, "ts")
            require(seq > since && ts >= 0)
            BridgeNotification(seq, text(item.getString("app"), 64).trim().also { require(it.isNotEmpty()) },
                text(item.getString("title"), 120).trim(), text(item.getString("body"), 480, true), ts)
        }
        require(events.map { it.seq }.distinct().size == events.size)
        require(events.zipWithNext().all { (a, b) -> b.seq > a.seq })
        return events
    }

    fun unsubscribeNotifications() {
        try {
            if (tls.bearer != null) NearbyRules.decode(tls.request("POST", "/v2/notifications/unsubscribe"), 8192)
        } finally { tls.bearer = null; tls.cancelled = { false } }
    }

    override fun close() = tls.forget()
}
