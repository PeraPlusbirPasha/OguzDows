package org.oguzdows.mobile

import android.content.ContentValues
import android.content.Context
import android.os.Environment
import android.os.SystemClock
import android.provider.MediaStore
import org.json.JSONObject
import java.io.File
import java.io.InputStream
import java.security.MessageDigest

/** A random capability authorizes one transfer, not a device filesystem or paired session. */
class NearbyHost(private val context: Context, @Volatile var device: NearbyIdentity,
                 private val onIncoming: () -> Unit = {}) : BridgeEndpoint {
    val root = File(context.cacheDir, "kopru-nearby-${BridgeRules.token(16)}").apply { check(mkdirs()) }
    val started = SystemClock.elapsedRealtime()
    private val guard = Any()
    private val transfers = linkedMapOf<String, NearbyIncoming>()
    private val attempts = ArrayDeque<Long>()
    @Volatile var closed = false; private set
    val server = BridgeServer(context, this)
    override val localOnly: Boolean get() = true
    override fun maxRequest(path: String) = if (path.startsWith("/v2/")) NearbyRules.MAX_FILE else 0L
    fun start(): NearbyHost { try { server.start(); return this } catch (error: Exception) { close(); throw error } }
    override fun live() { if (closed || SystemClock.elapsedRealtime() - started > NearbyRules.VISIBLE_TTL) throw BridgeDenied(410) }
    private fun cleanup() {
        val now = SystemClock.elapsedRealtime()
        for (row in transfers.values) if (row.status !in NearbyRules.terminal && now > row.until) {
            row.status = "expired"; File(root, row.id).delete()
        }
        val terminal = transfers.values.filter { it.status in NearbyRules.terminal }
        terminal.take((terminal.size - 32).coerceAtLeast(0)).forEach { transfers.remove(it.id) }
    }
    fun snapshot(): List<NearbyIncoming> = synchronized(guard) { cleanup(); transfers.values.map { it.copy() } }
    fun approve(id: String, allow: Boolean) = synchronized(guard) {
        live(); cleanup(); val row = transfers[id] ?: throw BridgeDenied(404)
        if (row.status != "pending") throw BridgeDenied(409)
        if (allow) {
            val reserved = transfers.values.filter { it.status in setOf("approved", "receiving") }.sumOf { (it.item.bytes - it.progress) + it.item.bytes }
            // Private receive + verified MediaStore publication need real disk space, not just a RAM/file-count cap.
            if (root.usableSpace < reserved + row.item.bytes * 2 + 16L * 1024 * 1024) throw BridgeDenied(507)
            row.status = "approved"; row.until = SystemClock.elapsedRealtime() + NearbyRules.TRANSFER_TTL
        } else row.status = "rejected"
    }
    fun cancel(id: String) = synchronized(guard) {
        val row = transfers[id] ?: return@synchronized
        if (row.status !in NearbyRules.terminal) { row.status = "cancelled"; File(root, id).delete() }
    }
    private fun offer(value: JSONObject): JSONObject {
        NearbyRules.keys(value, setOf("sender", "file"))
        val sender = NearbyIdentity.parse(value.getJSONObject("sender")); val item = NearbyRules.file(value.getJSONObject("file"))
        return synchronized(guard) {
            live(); cleanup(); val now = SystemClock.elapsedRealtime()
            while (attempts.isNotEmpty() && now - attempts.first() > 60000) attempts.removeFirst()
            if (attempts.size >= 20) throw BridgeDenied(429)
            attempts.addLast(now)
            val active = transfers.values.filter { it.status !in NearbyRules.terminal }
            if (active.size >= NearbyRules.MAX_ITEMS || active.sumOf { it.item.bytes } + item.bytes > NearbyRules.BUDGET) throw BridgeDenied(413)
            val id = BridgeRules.token(16); val token = BridgeRules.token()
            transfers[id] = NearbyIncoming(id, sender, item.copy(id = id), "pending", 0, now + NearbyRules.REQUEST_TTL, BridgeRules.sha(token.toByteArray()))
            onIncoming()
            JSONObject().put("id", id).put("token", token).put("status", "pending")
        }
    }
    private fun authorized(id: String, header: String): NearbyIncoming {
        live(); cleanup(); val row = transfers[id] ?: throw BridgeDenied(403)
        if (!header.startsWith("Bearer ") || !MessageDigest.isEqual(row.capabilityHash.toByteArray(), BridgeRules.sha(header.substring(7).toByteArray()).toByteArray())) throw BridgeDenied(403)
        return row
    }
    override fun ensureAuthorized(header: String) { throw BridgeDenied(404) } // Protocol 2 exposes no unauthenticated file/download listing.
    private fun json(value: JSONObject, status: Int = 200) = BridgeReply(status, bytes = value.toString().toByteArray(Charsets.UTF_8))
    private fun saveDownloads(file: File, row: NearbyIncoming): String {
        val values = ContentValues().apply {
            put(MediaStore.MediaColumns.DISPLAY_NAME, row.item.name)
            put(MediaStore.MediaColumns.MIME_TYPE, "application/octet-stream")
            put(MediaStore.MediaColumns.RELATIVE_PATH, Environment.DIRECTORY_DOWNLOADS + "/OguzKopru")
            put(MediaStore.MediaColumns.IS_PENDING, 1)
        }
        val resolver = context.contentResolver
        val uri = resolver.insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, values) ?: throw IllegalStateException("Kayıt oluşturulamadı")
        try {
            requireNotNull(resolver.openOutputStream(uri, "w")).use { output -> file.inputStream().use { input ->
                val buffer = ByteArray(65536)
                while (true) {
                    synchronized(guard) { live(); if (row.status != "receiving") throw BridgeDenied(410) }
                    val n = input.read(buffer); if (n < 0) break; output.write(buffer, 0, n)
                }
            } }
            synchronized(guard) {
                live(); if (row.status != "receiving") throw BridgeDenied(410)
                check(resolver.update(uri, ContentValues().apply { put(MediaStore.MediaColumns.IS_PENDING, 0) }, null, null) == 1)
                row.status = "completed"; row.savedUri = uri.toString(); row.savedTo = "İndirilenler/OguzKopru · ${row.item.name}"
            }
            return uri.toString()
        } catch (error: Exception) { resolver.delete(uri, null, null); throw error }
    }
    override fun route(method: String, path: String, headers: Map<String, String>, input: InputStream): BridgeReply {
        live(); val length = headers["content-length"]?.toLongOrNull() ?: 0L
        if (method == "POST" && path == "/v2/transfers") {
            if (length !in 1..8192) throw BridgeDenied(413)
            val bytes = ByteArray(length.toInt()); var at = 0
            while (at < bytes.size) { val n = input.read(bytes, at, bytes.size - at); if (n <= 0) throw BridgeDenied(400); at += n }
            return json(offer(NearbyRules.decode(bytes)), 201)
        }
        val match = Regex("/v2/transfers/([a-f0-9]{32})(/cancel)?").matchEntire(path) ?: throw BridgeDenied(404)
        val id = match.groupValues[1]
        val row = synchronized(guard) {
            val row = authorized(id, headers["authorization"] ?: "")
            if (method == "POST" && match.groupValues[2] == "/cancel") { cancel(id); return json(JSONObject().put("id", id).put("status", row.status)) }
            if (match.groupValues[2].isNotEmpty()) throw BridgeDenied(404)
            if (method == "GET") return json(JSONObject().put("id", id).put("status", row.status).put("bytes", row.item.bytes).put("sha256", row.item.sha256).put("progress", row.progress))
            if (method != "PUT" || row.status != "approved" || length != row.item.bytes) throw BridgeDenied()
            row.status = "receiving"; row
        }
        val target = File(root, id)
        try {
            check(target.createNewFile())
            val digest = MessageDigest.getInstance("SHA-256"); var remaining = length
            target.outputStream().use { output ->
                val buffer = ByteArray(65536)
                while (remaining > 0) {
                    synchronized(guard) { authorized(id, headers["authorization"] ?: ""); if (row.status != "receiving") throw BridgeDenied(410) }
                    val n = input.read(buffer, 0, minOf(buffer.size.toLong(), remaining).toInt())
                    if (n <= 0) throw IllegalArgumentException("Eksik dosya")
                    output.write(buffer, 0, n); digest.update(buffer, 0, n); remaining -= n
                    synchronized(guard) { row.progress = length - remaining }
                }
                output.fd.sync()
            }
            val actual = digest.digest().joinToString("") { "%02x".format(it.toInt() and 255) }
            require(MessageDigest.isEqual(actual.toByteArray(), row.item.sha256.toByteArray()))
            synchronized(guard) { authorized(id, headers["authorization"] ?: ""); if (row.status != "receiving") throw BridgeDenied(410) }
            saveDownloads(target, row)
            return json(JSONObject().put("id", id).put("status", "completed").put("bytes", length).put("sha256", actual), 201)
        } catch (error: Exception) {
            synchronized(guard) { if (row.status !in NearbyRules.terminal) row.status = "failed" }
            throw error
        } finally { target.delete() }
    }
    override fun close() {
        synchronized(guard) { if (closed) return; closed = true; transfers.values.filter { it.status !in NearbyRules.terminal }.forEach { it.status = "cancelled" } }
        server.close(); root.deleteRecursively()
    }
}
