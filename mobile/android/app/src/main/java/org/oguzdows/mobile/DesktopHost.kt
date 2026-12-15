package org.oguzdows.mobile

import android.app.ActivityOptions
import android.content.Context
import android.content.Intent
import android.net.Uri
import android.os.Handler
import android.os.Looper
import java.lang.ref.WeakReference

/**
 * In-process link between the desktop windows and the HOME Activity. System confirmations
 * (role, permission, call, SMS, file picker) stay on the real Activity so no consent is skipped.
 */
object DesktopHost {
    private val main = Handler(Looper.getMainLooper())
    @Volatile private var activityRef: WeakReference<LauncherActivity>? = null
    @Volatile var lastError: String? = null

    fun attach(activity: LauncherActivity) { activityRef = WeakReference(activity) }
    fun detach(activity: LauncherActivity) {
        if (activityRef?.get() === activity) activityRef = null
    }
    private fun host(): LauncherActivity? = activityRef?.get()

    fun requestRole(role: String, ok: (Any?) -> Unit, fail: (String) -> Unit) {
        val activity = host()
        if (activity == null) fail("Sistem rolü seçimi için telefon ekranında OğuzDows'u aç ve yeniden dene.")
        else activity.desktopRequestRole(role, ok, fail)
    }

    fun requestPermissions(scope: String, ok: (Any?) -> Unit, fail: (String) -> Unit) {
        val activity = host()
        if (activity == null) fail("İzin isteği için telefon ekranında OğuzDows'u aç ve yeniden dene.")
        else activity.desktopRequestPermissions(scope, ok, fail)
    }

    fun placeCall(number: String, ok: (Any?) -> Unit, fail: (String) -> Unit) {
        val activity = host()
        if (activity == null) fail("Arama onayı için telefon ekranında OğuzDows'u aç ve yeniden dene.")
        else activity.desktopPlaceCall(number, ok, fail)
    }

    fun sendSms(number: String, body: String, result: SmsController.Result, fail: (String) -> Unit) {
        val activity = host()
        if (activity == null) fail("SMS onayı için telefon ekranında OğuzDows'u aç ve yeniden dene.")
        else activity.desktopSendSms(number, body, result, fail)
    }

    fun pickFile(multiple: Boolean, done: (List<Uri>?) -> Unit) {
        val activity = host()
        if (activity == null) done(null) else activity.desktopPickFile(multiple, done)
    }

    /** Start an activity on the connected display when the platform allows it; otherwise keep it usable. */
    fun launchOnDisplay(context: Context, intent: Intent, displayId: Int) {
        lastError = null
        try {
            val options = ActivityOptions.makeBasic()
            if (displayId != 0) options.setLaunchDisplayId(displayId)
            context.startActivity(intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK), options.toBundle())
        } catch (_: Exception) {
            try { context.startActivity(intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) }
            catch (_: Exception) { lastError = "Bu ekran şu anda açılamadı." }
        }
    }

    fun launchEntry(context: Context, entry: LauncherEntry, displayId: Int): Boolean {
        try {
            val options = ActivityOptions.makeBasic()
            if (displayId != 0) options.setLaunchDisplayId(displayId)
            val launcher = context.getSystemService(android.content.pm.LauncherApps::class.java)
            val intent = Intent().setComponent(entry.component)
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK).setPackage(entry.packageName)
            @Suppress("DEPRECATION")
            launcher.startMainActivity(entry.component, entry.user, null, options.toBundle())
            return true
        } catch (_: Exception) {
            return try { LauncherRepository(context).launch(entry) } catch (_: Exception) { false }
        }
    }

    fun onMain(block: () -> Unit) {
        if (Looper.myLooper() == Looper.getMainLooper()) block() else main.post(block)
    }
}
