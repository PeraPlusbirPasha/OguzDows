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
        require(peer.device.kind != "cardputer" || item.bytes <= NearbyRules.CARDPUTER_MAX_FILE) {
            "Cardputer ADV için dosya sınırı 16 MiB."
        }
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
    override fun close() = tls.forget()
}
