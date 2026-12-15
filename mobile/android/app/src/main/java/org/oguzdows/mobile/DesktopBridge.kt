package org.oguzdows.mobile

import android.content.Context
import android.content.Intent
import android.media.AudioManager
import android.net.Uri
import android.provider.Settings
import androidx.webkit.JavaScriptReplyProxy
import org.json.JSONObject
import java.util.concurrent.Executors

/**
 * Origin-bound platform adapter for desktop app windows. It accepts only the same
 * bounded action list as HomeActivity; system consents are delegated to DesktopHost.
 */
class DesktopBridge(
    private val context: Context,
    private val displayId: Int,
    private val onBrightness: (Int) -> Unit,
) {
    private val worker get() = sharedWorker

    fun close() { /* Shared bounded worker stays alive for the app process. */ }

    companion object {
        private val sharedWorker = Executors.newSingleThreadExecutor { runnable ->
            Thread(runnable, "oguzdows-desktop-bridge").apply { isDaemon = true }
        }
    }

    fun receive(raw: String?, proxy: JavaScriptReplyProxy) {
        if (raw == null || raw.length > 16384) return
        val request = try { JSONObject(raw) } catch (_: Exception) { return }
        val id = request.optString("id")
        if (!Regex("[A-Za-z0-9-]{1,80}").matches(id)) return
        val args = request.optJSONObject("args") ?: JSONObject()
        fun send(ok: Boolean, key: String, value: Any?) = DesktopHost.onMain {
            try {
                val payload = JSONObject().put("id", id).put("ok", ok)
                payload.put(key, if (value == null) JSONObject.NULL else value)
                proxy.postMessage(payload.toString())
            } catch (_: Exception) { /* Page may have closed. */ }
        }
        val ok: (Any?) -> Unit = { send(true, "result", it) }
        val fail: (String) -> Unit = { send(false, "error", it.ifBlank { "İşlem tamamlanamadı." }) }
        try {
            when (request.optString("action")) {
                "ui.ready", "launcher.home" -> ok(true)
                "status" -> ok(PlatformState.snapshot(context))
                "messages.list" -> worker.execute {
                    try { ok(SmsController.messages(context)) }
                    catch (_: Exception) { fail("SMS listesi okunamadı. Varsayılan SMS rolü ve okuma iznini kontrol et.") }
                }
                "messages.pendingReply" -> {
                    val p = context.getSharedPreferences("pending-reply", Context.MODE_PRIVATE)
                    ok(JSONObject().put("number", p.getString("number", "")).put("body", p.getString("body", "")))
                }
                "messages.clearPendingReply" -> {
                    context.getSharedPreferences("pending-reply", Context.MODE_PRIVATE).edit().clear().apply(); ok(true)
                }
                "messages.send" -> DesktopHost.sendSms(args.optString("number"), args.optString("body"),
                    object : SmsController.Result {
                        override fun success(result: JSONObject) = ok(result)
                        override fun error(text: String) = fail(text)
                    }, fail)
                "contacts.list" -> worker.execute {
                    try { ok(SystemContacts.json(context)) }
                    catch (_: Exception) { fail("Rehber okunamadı. Kişiler ekranından açık okuma iznini kontrol et.") }
                }
                "contacts.open" -> { DesktopHost.launchOnDisplay(context, Intent(context, ContactsActivity::class.java), displayId); ok(true) }
                "bridge.open" -> { DesktopHost.launchOnDisplay(context, Intent(context, NearbyActivity::class.java), displayId); ok(true) }
                "store.open" -> { DesktopHost.launchOnDisplay(context, Intent(context, SourceStoreActivity::class.java), displayId); ok(true) }
                "apk.pick" -> { DesktopHost.launchOnDisplay(context, Intent(context, InstallReviewActivity::class.java), displayId); ok(true) }
                "apps.open" -> { DesktopHost.launchOnDisplay(context, Intent(context, InstalledAppsActivity::class.java), displayId); ok(true) }
                "call.show" -> { DesktopHost.launchOnDisplay(context, Intent(context, CallActivity::class.java), displayId); ok(true) }
                "call.place" -> DesktopHost.placeCall(args.optString("number"), ok, fail)
                "role.request" -> DesktopHost.requestRole(args.optString("role"), ok, fail)
                "permissions.request" -> DesktopHost.requestPermissions(args.optString("scope"), ok, fail)
                "google.play" -> { openPlay(args.optString("package")); ok(true) }
                "settings.open" -> { openSettings(args.optString("panel")); ok(true) }
                "device.volume" -> {
                    val value = args.getInt("value")
                    if (value < 0 || value > 100) throw IllegalArgumentException()
                    val audio = context.getSystemService(AudioManager::class.java)
                    val max = audio.getStreamMaxVolume(AudioManager.STREAM_MUSIC)
                    audio.setStreamVolume(AudioManager.STREAM_MUSIC, Math.round(value * max / 100f), 0)
                    ok(PlatformState.snapshot(context))
                    PlatformState.changed(context)
                }
                "device.theme" -> {
                    val theme = args.getString("value")
                    if (theme != "dark" && theme != "light") throw IllegalArgumentException()
                    context.getSharedPreferences("native-ui", Context.MODE_PRIVATE).edit().putBoolean("dark", theme == "dark").apply()
                    PlatformState.changed(context); ok(theme)
                }
                "device.brightness" -> {
                    val value = args.getInt("value")
                    if (value < 25 || value > 100) throw IllegalArgumentException()
                    onBrightness(value); ok(value)
                }
                else -> fail("Bu yerel işlem izin listesinde yok.")
            }
        } catch (_: Exception) {
            fail("İşlem tamamlanamadı; istek, uygulama veya sistem izni uygun değil.")
        }
    }

    private fun openPlay(packageName: String) {
        if (packageName.isNotEmpty() && !PlatformRules.packageName(packageName)) return
        val intent = if (packageName.isEmpty())
            context.packageManager.getLaunchIntentForPackage("com.android.vending")
        else Intent(Intent.ACTION_VIEW, Uri.parse("market://details?id=" + packageName)).setPackage("com.android.vending")
        if (intent != null) DesktopHost.launchOnDisplay(context, intent, displayId)
    }

    private fun openSettings(panel: String) {
        val action = when (panel) {
            "all" -> Settings.ACTION_SETTINGS
            "security" -> Settings.ACTION_SECURITY_SETTINGS
            "wifi" -> Settings.Panel.ACTION_WIFI
            "bluetooth" -> Settings.ACTION_BLUETOOTH_SETTINGS
            "airplane" -> Settings.ACTION_AIRPLANE_MODE_SETTINGS
            "focus" -> Settings.ACTION_ZEN_MODE_PRIORITY_SETTINGS
            "display" -> Settings.ACTION_DISPLAY_SETTINGS
            "volume" -> Settings.Panel.ACTION_VOLUME
            "sim" -> Settings.ACTION_WIRELESS_SETTINGS
            "defaults" -> Settings.ACTION_MANAGE_DEFAULT_APPS_SETTINGS
            "home" -> Settings.ACTION_HOME_SETTINGS
            "battery" -> Intent.ACTION_POWER_USAGE_SUMMARY
            "app" -> Settings.ACTION_APPLICATION_DETAILS_SETTINGS
            "notifications" -> Settings.ACTION_APP_NOTIFICATION_SETTINGS
            else -> return
        }
        val intent = Intent(action)
        if (panel == "app") intent.data = Uri.parse("package:" + context.packageName)
        if (panel == "notifications") intent.putExtra(Settings.EXTRA_APP_PACKAGE, context.packageName)
        DesktopHost.launchOnDisplay(context, intent, displayId)
    }
}
