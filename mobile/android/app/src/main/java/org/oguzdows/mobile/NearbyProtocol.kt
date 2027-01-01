package org.oguzdows.mobile

import android.content.Context
import android.os.Build
import android.provider.Settings
import android.util.JsonReader
import android.util.JsonToken
import org.json.JSONArray
import org.json.JSONObject
import java.io.StringReader
import java.nio.ByteBuffer
import java.nio.charset.CodingErrorAction

/** Public LAN advertisements are self-asserted names, never authenticated identities. */
object NearbyRules {
    const val GROUP = "239.255.79.71"
    const val PORT = 49771
    const val MAX_BEACON = 1200
    const val MAX_FILE = 4L * 1024 * 1024 * 1024
    const val BUDGET = 8L * 1024 * 1024 * 1024
    const val MAX_ITEMS = 8
    const val STALE = 12000L
    const val VISIBLE_TTL = 60L * 60 * 1000
    const val REQUEST_TTL = 120000L
    const val TRANSFER_TTL = 30L * 60 * 1000
    const val MAX_NOTIFICATIONS = 64
    const val NOTIFICATION_POLL_MS = 5000L
    val terminal = setOf("completed", "rejected", "expired", "cancelled", "failed")
    fun text(value: String, max: Int = 80): String {
        require(value.isNotBlank() && value.codePointCount(0, value.length) <= max && value.codePoints().noneMatch {
            Character.getType(it) in setOf(Character.CONTROL.toInt(), Character.FORMAT.toInt(), Character.SURROGATE.toInt(), Character.PRIVATE_USE.toInt(), Character.UNASSIGNED.toInt())
        }) { "Geçersiz cihaz adı veya sürüm bilgisi" }
        return value.trim()
    }
    fun keys(value: JSONObject, expected: Set<String>) { require(value.keys().asSequence().toSet() == expected) }
    fun integer(value: JSONObject, key: String): Long {
        val number = value.get(key)
        require(number is Int || number is Long) { "Tam sayı gerekli" }
        return (number as Number).toLong()
    }
    fun file(value: JSONObject): BridgeItem {
        keys(value, setOf("name", "bytes", "sha256"))
        val name = BridgeRules.name(value.getString("name"))
        require(name.toByteArray(Charsets.UTF_8).size <= 200)
        val bytes = integer(value, "bytes"); val hash = value.getString("sha256")
        require(bytes in 0..MAX_FILE && BridgeRules.hash(hash)) { "En çok 4 GiB dosya ve SHA-256 gerekli" }
        return BridgeItem(BridgeRules.token(16), name, bytes, hash)
    }
    fun fileJson(item: BridgeItem) = JSONObject().put("name", item.name).put("bytes", item.bytes).put("sha256", item.sha256)
    /** Reject duplicate keys, malformed UTF-8, noninteger numbers and trailing data. */
    fun decode(raw: ByteArray, limit: Int = 8192): JSONObject {
        require(raw.size <= limit)
        val string = Charsets.UTF_8.newDecoder().onMalformedInput(CodingErrorAction.REPORT).onUnmappableCharacter(CodingErrorAction.REPORT).decode(ByteBuffer.wrap(raw)).toString()
        JsonReader(StringReader(string)).use { reader ->
            reader.isLenient = false
            fun readValue(depth: Int): Any {
                require(depth <= 6)
                return when (reader.peek()) {
                    JsonToken.BEGIN_OBJECT -> {
                        val result = JSONObject(); val seen = mutableSetOf<String>(); reader.beginObject()
                        while (reader.hasNext()) { val key = reader.nextName(); require(seen.add(key)); result.put(key, readValue(depth + 1)) }
                        reader.endObject(); result
                    }
                    JsonToken.BEGIN_ARRAY -> {
                        val result = JSONArray(); reader.beginArray()
                        while (reader.hasNext()) { require(result.length() < 16); result.put(readValue(depth + 1)) }
                        reader.endArray(); result
                    }
                    JsonToken.STRING -> reader.nextString()
                    JsonToken.NUMBER -> reader.nextString().toLong()
                    JsonToken.BOOLEAN -> reader.nextBoolean()
                    else -> throw IllegalArgumentException("Geçersiz protokol alanı")
                }
            }
            val value = readValue(0); require(value is JSONObject && reader.peek() == JsonToken.END_DOCUMENT)
            return value
        }
    }
    fun error(error: Exception): String = when (error) {
        is BridgeDenied -> when (error.status) {
            403 -> "Alıcı izin vermedi veya bağlantı kimliği değişti."
            409 -> "Alıcı reddetti ya da aktarım iptal edildi."
            410 -> "Görünürlük veya aktarım süresi doldu."
            413 -> "Sınır: 4 GiB/dosya, 8 dosya, 8 GiB/kuyruk."
            429 -> "Çok fazla istek var. Bir dakika bekle."
            507 -> "Geçici ve kalıcı kayıt için yeterli boş alan yok."
            else -> "Alıcı isteği tamamlayamadı."
        }
        is java.io.InterruptedIOException -> "Gönderim iptal edildi veya zaman aşımına uğradı."
        is IllegalArgumentException -> "Dosya, cihaz bilgisi veya SHA-256 uygun değil."
        else -> "Cihaza ulaşılamadı. Aynı ağı, görünürlüğü ve boş alanı kontrol et."
    }
}

data class NearbyIdentity(val id: String, val name: String, val os: String, val kind: String) {
    fun json() = JSONObject().put("id", id).put("name", name).put("os", os).put("kind", kind)
    companion object {
        fun parse(value: JSONObject): NearbyIdentity {
            NearbyRules.keys(value, setOf("id", "name", "os", "kind"))
            val id = value.getString("id"); val kind = value.getString("kind")
            require(BridgeRules.id(id) && kind in setOf("pc", "pi", "android", "cardputer"))
            return NearbyIdentity(id, NearbyRules.text(value.getString("name")), NearbyRules.text(value.getString("os"), 128), kind)
        }
        fun local(context: Context): NearbyIdentity {
            val prefs = context.getSharedPreferences("oguzkopru-nearby", Context.MODE_PRIVATE)
            val system = try { Settings.Global.getString(context.contentResolver, Settings.Global.DEVICE_NAME) ?: Build.MODEL } catch (_: Exception) { Build.MODEL }
            val name = try { NearbyRules.text(prefs.getString("name", null) ?: system) } catch (_: Exception) { "OğuzDows telefon" }
            return NearbyIdentity(BridgeRules.token(16), name, "OğuzDows Mobile ${BuildConfig.VERSION_NAME} · Android ${Build.VERSION.RELEASE}", "android")
        }
    }
}
data class NearbyPeer(val device: NearbyIdentity, val host: String, val port: Int, val pin: String, val seen: Long)
data class NearbyIncoming(val id: String, val sender: NearbyIdentity, val item: BridgeItem, var status: String, var progress: Long,
                          var until: Long, val capabilityHash: String, var savedTo: String = "", var savedUri: String = "")
data class NearbyOutgoing(val id: String, val name: String, val target: String, var status: String = "Dosya hazırlanıyor",
                          var current: Long = 0, var total: Long = 0, var done: Boolean = false, @Volatile var cancelled: Boolean = false)
/** One validated desktop notification event from an approved subscription. */
data class BridgeNotification(val seq: Long, val app: String, val title: String, val body: String, val ts: Long)
