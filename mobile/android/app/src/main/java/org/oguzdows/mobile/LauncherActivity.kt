package org.oguzdows.mobile

import android.Manifest
import android.app.AlertDialog
import android.app.role.RoleManager
import android.content.Intent
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.provider.Settings
import android.telecom.TelecomManager
import android.telephony.TelephonyManager
import android.widget.Toast
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.result.contract.ActivityResultContracts
import androidx.activity.viewModels
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.ui.Modifier
import androidx.compose.ui.input.pointer.pointerInput
import androidx.core.view.WindowCompat
import androidx.lifecycle.compose.collectAsStateWithLifecycle

/** Actual HOME/LAUNCHER entry point. The home surface is native Compose, not a website. */
class LauncherActivity : ComponentActivity() {
    val model: LauncherViewModel by viewModels()
    lateinit var widgets: LauncherWidgets
        private set
    private var homeSignal by mutableIntStateOf(0)
    private var desktopMirror by mutableStateOf(false)
    private val desktopStateListener: (DesktopDisplayService.Snapshot) -> Unit = { snapshot ->
        val apply = { if (desktopMirror != snapshot.mirrorFallback) { desktopMirror = snapshot.mirrorFallback; shellFullscreen(desktopMirror || model.ui.value.fullscreen) } }
        if (android.os.Looper.myLooper() == android.os.Looper.getMainLooper()) apply() else runOnUiThread { apply() }
    }
    private val roleResult = registerForActivityResult(ActivityResultContracts.StartActivityForResult()) { model.refreshSystem() }

    private var desktopRoleOk: ((Any?) -> Unit)? = null
    private var desktopRoleFail: ((String) -> Unit)? = null
    private var desktopPermOk: ((Any?) -> Unit)? = null
    private var desktopPermFail: ((String) -> Unit)? = null
    private var desktopFileDone: ((List<Uri>?) -> Unit)? = null

    private val desktopRoleResult = registerForActivityResult(ActivityResultContracts.StartActivityForResult()) {
        val ok = desktopRoleOk; val fail = desktopRoleFail
        desktopRoleOk = null; desktopRoleFail = null
        try { ok?.invoke(PlatformState.snapshot(this)) } catch (_: Exception) { fail?.invoke("Rol durumu okunamadı.") }
        model.refreshSystem()
    }
    private val desktopPermResult = registerForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) {
        val ok = desktopPermOk; val fail = desktopPermFail
        desktopPermOk = null; desktopPermFail = null
        try { ok?.invoke(PlatformState.snapshot(this)) } catch (_: Exception) { fail?.invoke("İzin durumu okunamadı.") }
        model.refreshSystem()
    }
    private val desktopFileResult = registerForActivityResult(ActivityResultContracts.StartActivityForResult()) { result ->
        val done = desktopFileDone; desktopFileDone = null
        val uris = ArrayList<Uri>()
        if (result.resultCode == RESULT_OK && result.data != null) {
            val data = result.data!!
            val clip = data.clipData
            if (clip != null) {
                for (i in 0 until minOf(6, clip.itemCount)) {
                    val uri = clip.getItemAt(i).uri
                    if (uri != null && uri.scheme == "content") uris.add(uri)
                }
            } else {
                val uri = data.data
                if (uri != null && uri.scheme == "content") uris.add(uri)
            }
        }
        done?.invoke(if (uris.isEmpty()) null else uris)
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        NativeUi.theme(this); super.onCreate(savedInstanceState)
        WindowCompat.setDecorFitsSystemWindows(window, false)
        DesktopHost.attach(this)
        DesktopDisplayService.start(this)
        DesktopDisplayService.addListener(desktopStateListener)
        widgets = LauncherWidgets(this, { model.ui.value.widgetIds }, model::widgets, ::report)
        setContent {
            Box(Modifier.fillMaxSize()) {
                val state by model.ui.collectAsStateWithLifecycle()
                NativeLauncherScreen(state, model, widgets, homeSignal, ::openRoute, ::openEntry, ::requestRole, ::systemPanel, ::report,
                    brightness = { value -> window.attributes = window.attributes.apply { screenBrightness = value.coerceIn(.08f, 1f) } })
                if (desktopMirror) {
                    val wallpaper = remember { LauncherStore(this@LauncherActivity).wallpaper() }
                    // Mirror fallback covers this HOME window; stop pointer events reaching the launcher below.
                    Box(Modifier.fillMaxSize().pointerInput(Unit) {
                        awaitPointerEventScope { while (true) { awaitPointerEvent() } }
                    }) {
                        DesktopScreen(0, "Telefon ekranı · yansıtma", wallpaper)
                    }
                }
            }
        }
    }
    override fun onStart() { super.onStart(); model.start(); widgets.start() }
    override fun onResume() { super.onResume(); model.refreshSystem(); shellFullscreen(desktopMirror || model.ui.value.fullscreen) }
    override fun onWindowFocusChanged(hasFocus: Boolean) { super.onWindowFocusChanged(hasFocus); if(hasFocus) shellFullscreen(desktopMirror || model.ui.value.fullscreen) }
    override fun onStop() { widgets.stop(); model.stop(); super.onStop() }
    override fun onNewIntent(intent: Intent) { super.onNewIntent(intent); homeSignal++ }
    override fun onDestroy() { DesktopDisplayService.removeListener(desktopStateListener); DesktopHost.detach(this); super.onDestroy() }
    private fun report(message: String) { Toast.makeText(this, message, Toast.LENGTH_LONG).show() }
    private fun openEntry(key: String) {
        val entry = model.ui.value.entries.find { it.key == key }
        if (entry == null || !model.repository.launch(entry)) report("Uygulama açılamadı. Kaldırılmış veya profil kapalı olabilir.")
    }
    private fun openRoute(route: String) {
        if (LauncherRules.destinations.none { it.id == route }) return
        try {
            when (route) {
                "contacts" -> startActivity(Intent(this, ContactsActivity::class.java))
                "files" -> startActivity(Intent(this, NearbyActivity::class.java))
                "store" -> startActivity(Intent(this, SourceStoreActivity::class.java))
                else -> startActivity(Intent(this, HomeActivity::class.java).putExtra("screen", route)
                    .putExtra("fromLauncher", true).putExtra("launcherTheme", if (model.ui.value.dark) "dark" else "light"))
            }
        } catch (_: Exception) { report("Bu ekran şu anda açılamadı.") }
    }
    private fun requestRole(role: String) {
        if (role !in listOf(RoleManager.ROLE_HOME, RoleManager.ROLE_ASSISTANT)) return
        val manager = getSystemService(RoleManager::class.java)
        if (!manager.isRoleAvailable(role)) { report("Bu sistemde bu rol seçilemiyor."); return }
        if (manager.isRoleHeld(role)) { report("OğuzDows zaten seçili."); return }
        roleResult.launch(manager.createRequestRoleIntent(role))
    }
    private fun systemPanel(panel: String) {
        val action = when (panel) {
            "wifi" -> Settings.Panel.ACTION_WIFI
            "bluetooth" -> Settings.ACTION_BLUETOOTH_SETTINGS
            "dnd" -> Settings.ACTION_NOTIFICATION_POLICY_ACCESS_SETTINGS
            "battery" -> Settings.ACTION_BATTERY_SAVER_SETTINGS
            "all" -> Settings.ACTION_SETTINGS
            "display" -> Settings.ACTION_DISPLAY_SETTINGS
            "security" -> Settings.ACTION_SECURITY_SETTINGS
            "notifications" -> Settings.ACTION_APP_NOTIFICATION_SETTINGS
            "defaults" -> Settings.ACTION_MANAGE_DEFAULT_APPS_SETTINGS
            "lock" -> { startActivity(Intent(this, LockActivity::class.java)); return }
            "bridge" -> { startActivity(Intent(this, NearbyActivity::class.java)); return }
            "contacts" -> { startActivity(Intent(this, ContactsActivity::class.java)); return }
            else -> return
        }
        try { startActivity(Intent(action).apply { if(panel=="notifications") putExtra(Settings.EXTRA_APP_PACKAGE, packageName) }) } catch (_: Exception) { report("Bu sistem paneli bulunamadı.") }
    }

    // Desktop windows delegate real system consent to this Activity; nothing is auto-approved.
    fun desktopRequestRole(name: String, ok: (Any?) -> Unit, fail: (String) -> Unit) {
        DesktopHost.onMain {
            val role = when (name) {
                "dialer" -> RoleManager.ROLE_DIALER
                "sms" -> RoleManager.ROLE_SMS
                "home" -> RoleManager.ROLE_HOME
                "assistant" -> RoleManager.ROLE_ASSISTANT
                else -> { fail("Bilinmeyen rol."); return@onMain }
            }
            val manager = getSystemService(RoleManager::class.java)
            if (manager == null || !manager.isRoleAvailable(role)) { fail("Bu sistem rolü cihazda sunulmuyor."); return@onMain }
            if (manager.isRoleHeld(role)) {
                try { ok(PlatformState.snapshot(this)) } catch (_: Exception) { fail("Durum okunamadı.") }
                return@onMain
            }
            if (desktopRoleOk != null || desktopPermOk != null) { fail("Önceki sistem seçimini tamamla."); return@onMain }
            val launch = Runnable {
                desktopRoleOk = ok; desktopRoleFail = fail
                desktopRoleResult.launch(manager.createRequestRoleIntent(role))
            }
            if (role == RoleManager.ROLE_SMS) {
                AlertDialog.Builder(this).setTitle("Varsayılan SMS · telefon onayı")
                    .setMessage("OğuzDows düz SMS alır ve gönderir; MMS, RCS ve ekler tamamlanmış değildir. Rol seçimi telefon ekranında onaylanır. Her SMS için ayrıca alıcı/ücret onayı istenir.")
                    .setPositiveButton("Sistem seçimine geç") { _, _ -> launch.run() }
                    .setNegativeButton("Vazgeç") { _, _ -> fail("Rol değiştirilmedi.") }
                    .setOnCancelListener { fail("Rol değiştirilmedi.") }.show()
            } else launch.run()
        }
    }

    fun desktopRequestPermissions(scope: String, ok: (Any?) -> Unit, fail: (String) -> Unit) {
        DesktopHost.onMain {
            if (desktopRoleOk != null || desktopPermOk != null) { fail("Önceki sistem seçimini tamamla."); return@onMain }
            val permissions = ArrayList<String>()
            if (scope == "phone") { permissions.add(Manifest.permission.CALL_PHONE); permissions.add(Manifest.permission.READ_PHONE_STATE) }
            else if (scope == "sms" && PlatformState.role(this, RoleManager.ROLE_SMS)) {
                permissions.add(Manifest.permission.SEND_SMS); permissions.add(Manifest.permission.RECEIVE_SMS); permissions.add(Manifest.permission.READ_SMS)
            } else { fail("SMS izinlerinden önce SMS rolünü açıkça seç. Bilinmeyen izin kapsamı reddedildi."); return@onMain }
            if (Build.VERSION.SDK_INT >= 33) permissions.add(Manifest.permission.POST_NOTIFICATIONS)
            permissions.removeAll { PlatformState.granted(this, it) }
            if (permissions.isEmpty()) {
                try { ok(PlatformState.snapshot(this)) } catch (_: Exception) { fail("İzin durumu okunamadı.") }
                return@onMain
            }
            desktopPermOk = ok; desktopPermFail = fail
            desktopPermResult.launch(permissions.toTypedArray())
        }
    }

    fun desktopPlaceCall(raw: String, ok: (Any?) -> Unit, fail: (String) -> Unit) {
        DesktopHost.onMain {
            val number = PlatformRules.number(raw)
            if (number.isEmpty()) { fail("3–20 rakam ve isteğe bağlı + kullan. USSD/servis kodları reddedildi."); return@onMain }
            val telecom = getSystemService(TelecomManager::class.java)
            val telephony = getSystemService(TelephonyManager::class.java)
            var emergency = number == "112" || number == "911"
            try { emergency = emergency || (telephony != null && telephony.isEmergencyNumber(number)) } catch (_: RuntimeException) {}
            if (emergency) {
                AlertDialog.Builder(this).setTitle("Acil arama · sistem yolu")
                    .setMessage("Acil arama, cihazın ön yüklü sistem acil arayıcısında yapılmalıdır. Bu arayüzden acil çağrı başlatılmaz; emülatörde acil numara test edilmez.")
                    .setPositiveButton("Sistem acil arayıcısını aç") { _, _ ->
                        try {
                            val systemDialer = telecom.systemDialerPackage
                            if (systemDialer == null || systemDialer == packageName) throw android.content.ActivityNotFoundException()
                            startActivity(Intent(Intent.ACTION_DIAL, Uri.fromParts("tel", number, null)).setPackage(systemDialer))
                            fail("Ön yüklü sistem arayıcısı açıldı; burada arama yapılmadı.")
                        } catch (_: RuntimeException) { fail("Ön yüklü arayıcı açılamadı. Cihazın fiziksel acil arama yolunu kullan.") }
                    }
                    .setNegativeButton("Vazgeç") { _, _ -> fail("Arama yapılmadı.") }.show()
                return@onMain
            }
            if (!PlatformState.role(this, RoleManager.ROLE_DIALER) || !PlatformState.granted(this, Manifest.permission.CALL_PHONE)) {
                fail("Önce varsayılan Telefon rolünü ve arama iznini ayrı düğmelerden seç. Arama otomatik tekrar başlatılmaz."); return@onMain
            }
            AlertDialog.Builder(this).setTitle("Aramayı onayla · telefon ekranı")
                .setMessage(number + "\n\nCihazın telefon hattından arama isteği gönderilecek; operatör ücreti olabilir. Bağlantı durumu Telecom servisinden okunur.")
                .setPositiveButton("Aramayı başlat") { _, _ ->
                    try {
                        if (!PlatformState.role(this, RoleManager.ROLE_DIALER)
                            || checkSelfPermission(Manifest.permission.CALL_PHONE) != PackageManager.PERMISSION_GRANTED) throw SecurityException()
                        telecom.placeCall(Uri.fromParts("tel", number, null), Bundle())
                        try { ok(org.json.JSONObject().put("state", "requested").put("message", "Telecom’a arama isteği iletildi; henüz bağlantı doğrulanmadı.")) }
                        catch (_: Exception) { fail("Arama yanıtı hazırlanamadı.") }
                    } catch (_: SecurityException) { fail("Arama izni veya Telefon rolü değişti. Arama yeniden denenmedi.") }
                    catch (_: Exception) { fail("Telecom arama isteğini kabul etmedi. İzin, hat ve şebeke durumunu kontrol et.") }
                }
                .setNegativeButton("Vazgeç") { _, _ -> fail("Arama iptal edildi.") }
                .setOnCancelListener { fail("Arama iptal edildi.") }.show()
        }
    }

    fun desktopSendSms(number: String, body: String, result: SmsController.Result, fail: (String) -> Unit) {
        DesktopHost.onMain {
            try { SmsController.confirmSend(this, number, body, result) }
            catch (_: Exception) { fail("SMS onayı açılamadı.") }
        }
    }

    fun desktopPickFile(multiple: Boolean, done: (List<Uri>?) -> Unit) {
        DesktopHost.onMain {
            if (desktopFileDone != null) { done(null); return@onMain }
            desktopFileDone = done
            val intent = Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*")
            intent.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, multiple)
            try { desktopFileResult.launch(intent) }
            catch (_: Exception) { desktopFileDone = null; done(null) }
        }
    }
}
