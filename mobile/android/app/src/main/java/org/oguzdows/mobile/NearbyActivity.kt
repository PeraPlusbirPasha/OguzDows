package org.oguzdows.mobile

import android.Manifest
import android.content.Intent
import android.os.Build
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.testTagsAsResourceId
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.compose.LocalLifecycleOwner
import androidx.lifecycle.repeatOnLifecycle
import kotlinx.coroutines.delay

/** Modern file flow. No invitation, manual IP, pairing code or post-accept Send/Save step. */
class NearbyActivity : ComponentActivity() {
    private var pickerPeer: NearbyPeer? = null
    private var localMessage by mutableStateOf("")
    private val notifications = registerForActivityResult(ActivityResultContracts.RequestPermission()) { allowed ->
        if (!allowed) localMessage = "Bildirim izni kapalı. İstekleri görmek ve kabul etmek için bu ekranı aç; görünürlüğü buradan durdurabilirsin."
    }
    private val choose = registerForActivityResult(ActivityResultContracts.OpenMultipleDocuments()) { uris ->
        val peer = pickerPeer; pickerPeer = null
        if (uris.isNotEmpty() && peer != null) NearbyService.current?.send(peer, uris)
    }
    override fun onCreate(savedInstanceState: Bundle?) {
        NativeUi.theme(this); super.onCreate(savedInstanceState)
        try { NearbyService.start(this) } catch (_: Exception) { localMessage = "Yerel aktarım başlatılamadı. Görünürlüğü yeniden aç." }
        val prefs = getSharedPreferences("oguzkopru-nearby", MODE_PRIVATE)
        if (Build.VERSION.SDK_INT >= 33 && !PlatformState.granted(this, Manifest.permission.POST_NOTIFICATIONS) && !prefs.getBoolean("notification_asked", false)) {
            prefs.edit().putBoolean("notification_asked", true).apply(); notifications.launch(Manifest.permission.POST_NOTIFICATIONS)
        }
        setContent {
            val store = remember { LauncherStore(this) }
            ConnectedTheme(NativeUi.dark(this), store.wallpaper(), store.glass(), store.lightEffects()) { Screen() }
        }
    }
    // Deliberately no onStop disconnect: the explicit foreground service owns visibility and transfers.
    @OptIn(androidx.compose.ui.ExperimentalComposeUiApi::class)
    @Composable private fun Screen() {
        val lifecycle = LocalLifecycleOwner.current
        var runtime by remember { mutableStateOf(NearbyService.current) }
        var peers by remember { mutableStateOf(emptyList<NearbyPeer>()) }
        var incoming by remember { mutableStateOf(emptyList<NearbyIncoming>()) }
        var outgoing by remember { mutableStateOf(emptyList<NearbyOutgoing>()) }
        var identity by remember { mutableStateOf<NearbyIdentity?>(null) }
        var status by remember { mutableStateOf("Yakındaki cihazlar aranıyor…") }
        var selected by remember { mutableStateOf<NearbyPeer?>(null) }
        var name by remember { mutableStateOf("") }
        var advanced by remember { mutableStateOf(false) }
        LaunchedEffect(lifecycle) {
            lifecycle.lifecycle.repeatOnLifecycle(Lifecycle.State.STARTED) {
                while (true) {
                    val service = NearbyService.current; runtime = service
                    peers = service?.peers() ?: emptyList(); incoming = service?.incoming() ?: emptyList(); outgoing = service?.outgoing() ?: emptyList()
                    identity = service?.identity
                    if (name.isEmpty()) name = identity?.name ?: ""
                    status = service?.status ?: "Görünürlük kapalı. Açmak için anahtarı kullan."
                    delay(600)
                }
            }
        }
        Surface(Modifier.fillMaxSize().testTag("nearby-root").semantics { testTagsAsResourceId = true }, color = MaterialTheme.colorScheme.background) {
            LazyColumn(Modifier.fillMaxSize().systemBarsPadding().imePadding().testTag("nearby-scroll"),
                contentPadding = PaddingValues(20.dp), verticalArrangement = Arrangement.spacedBy(14.dp)) {
                item {
                    Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween, verticalAlignment = Alignment.CenterVertically) {
                        TextButton(onClick = { finish() }) { Text("Geri") }
                        Text("OĞUZKÖPRÜ / 2", fontSize = 11.sp, letterSpacing = 2.sp)
                        TextButton(onClick = { stopService(Intent(this@NearbyActivity, NearbyService::class.java)) }, modifier = Modifier.testTag("nearby-stop")) { Text("Durdur") }
                    }
                    Text("Yakınındakine\ngönder.", fontSize = 34.sp, lineHeight = 38.sp, fontWeight = FontWeight.ExtraBold)
                    Spacer(Modifier.height(8.dp))
                    Text("Cihazı seç. Dosyanı seç. Alıcı kabul etsin.", color = MaterialTheme.colorScheme.onSurfaceVariant)
                }
                item {
                    Card(shape = RoundedCornerShape(22.dp), colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceContainer)) {
                        Column(Modifier.fillMaxWidth().padding(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                            Text("BU CİHAZ", fontSize = 10.sp, letterSpacing = 2.sp)
                            OutlinedTextField(name, { name = it.take(160) }, singleLine = true, label = { Text("Cihaz adı") }, modifier = Modifier.fillMaxWidth().testTag("nearby-name"))
                            if (name.isNotBlank() && name != identity?.name) TextButton(onClick = {
                                try { runtime?.rename(name); localMessage = "Cihaz adı güncellendi." } catch (_: Exception) { localMessage = "Cihaz adı uygun değil." }
                            }) { Text("Adı kaydet") }
                            Text(identity?.os ?: "OğuzDows Mobile ${BuildConfig.VERSION_NAME}", fontSize = 12.sp, color = MaterialTheme.colorScheme.onSurfaceVariant)
                            Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.SpaceBetween) {
                                Text("Yerel ağda görünür")
                                Switch(checked = runtime != null, onCheckedChange = { visible ->
                                    if (visible) try { NearbyService.start(this@NearbyActivity) } catch (_: Exception) { localMessage = "Görünürlük açılamadı." }
                                    else stopService(Intent(this@NearbyActivity, NearbyService::class.java))
                                }, modifier = Modifier.testTag("nearby-visible"))
                            }
                            Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.SpaceBetween) {
                                Text("Masaüstü bildirimlerini al")
                                Switch(checked = runtime?.desktopNotificationsEnabled == true, onCheckedChange = { on ->
                                    val service = runtime
                                    if (service != null) service.setDesktopNotifications(on)
                                    else if (on) {
                                        getSharedPreferences("oguzkopru-nearby", MODE_PRIVATE).edit().putBoolean("desktop_notifications", true).apply()
                                        try { NearbyService.start(this@NearbyActivity) } catch (_: Exception) { localMessage = "Görünürlük açılamadı." }
                                    }
                                    localMessage = if (on) "Masaüstü bildirimleri açılıyor; masaüstünde Köprü ekranından onayla." else "Masaüstü bildirimleri kapatıldı."
                                }, modifier = Modifier.testTag("nearby-desktop-notifications"))
                            }
                            Text("Açıkken görünen ilk masaüstünden bildirim istenir; onay masaüstünde verilir. Bildirim metni telefonda yalnız bellekte tutulur.", fontSize = 11.sp, color = MaterialTheme.colorScheme.onSurfaceVariant)
                            if (!runtime?.desktopNotificationsStatus.isNullOrBlank()) Text(runtime?.desktopNotificationsStatus ?: "", fontSize = 11.sp, color = MaterialTheme.colorScheme.onSurfaceVariant)
                        }
                    }
                }
                item {
                    Text(if (localMessage.isNotEmpty()) localMessage else status, fontSize = 13.sp, modifier = Modifier.testTag("nearby-status"))
                    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.SpaceBetween) {
                        Text("Yakındaki cihazlar", style = MaterialTheme.typography.titleLarge)
                        TextButton(onClick = { runtime?.refresh(); localMessage = "" }) { Text("Yenile") }
                    }
                    if (peers.isEmpty()) Text("Diğer cihazda da OğuzKöprü 2’yi aç. Aynı Wi-Fi/Ethernet’te görünür cihazlar burada adları ve sürümleriyle belirir.", fontSize = 13.sp, color = MaterialTheme.colorScheme.onSurfaceVariant)
                }
                items(peers, key = { "peer-" + it.device.id }) { peer ->
                    val active = selected?.device?.id == peer.device.id
                    Card(Modifier.fillMaxWidth().clickable { selected = peer; localMessage = "" }.testTag("nearby-peer-${peer.device.id}"),
                        shape = RoundedCornerShape(20.dp), colors = CardDefaults.cardColors(containerColor = if (active) MaterialTheme.colorScheme.primaryContainer else MaterialTheme.colorScheme.surfaceContainer)) {
                        Row(Modifier.padding(16.dp), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(14.dp)) {
                            Box(Modifier.size(48.dp).background(MaterialTheme.colorScheme.secondaryContainer, RoundedCornerShape(16.dp)), contentAlignment = Alignment.Center) {
                                Text(when (peer.device.kind) { "pi" -> "Pi"; "android" -> "CEP"; "cardputer" -> "KART"; else -> "PC" }, fontWeight = FontWeight.Bold, fontSize = 12.sp)
                            }
                            Column(Modifier.weight(1f)) {
                                Text(peer.device.name, fontWeight = FontWeight.Bold, maxLines = 2, overflow = TextOverflow.Ellipsis)
                                Text(peer.device.os, fontSize = 12.sp, color = MaterialTheme.colorScheme.onSurfaceVariant, maxLines = 3, overflow = TextOverflow.Ellipsis)
                                Text(peer.host, fontSize = 11.sp, color = MaterialTheme.colorScheme.onSurfaceVariant)
                            }
                            if (active) Text("✓", fontSize = 22.sp)
                        }
                    }
                }
                item {
                    val target = selected
                    Button(onClick = {
                        if (target != null) { pickerPeer = target; try { choose.launch(arrayOf("*/*")) } catch (_: Exception) { localMessage = "Sistem dosya seçicisi açılamadı." } }
                    }, enabled = target != null && peers.any { it.device.id == target.device.id && it.pin == target.pin },
                        modifier = Modifier.fillMaxWidth().heightIn(min = 54.dp).testTag("nearby-send"), shape = RoundedCornerShape(18.dp)) {
                        Text(if (target == null) "Önce bir cihaz seç" else "Dosya seç ve gönder · ${target.device.name}")
                    }
                    Spacer(Modifier.height(12.dp)); Text("Aktarımlar", style = MaterialTheme.typography.titleLarge)
                    if (incoming.isEmpty() && outgoing.isEmpty()) Text("Henüz aktarım yok.", fontSize = 13.sp, color = MaterialTheme.colorScheme.onSurfaceVariant)
                }
                items(incoming, key = { "in-" + it.id }) { row ->
                    Card(Modifier.fillMaxWidth(), shape = RoundedCornerShape(20.dp)) {
                        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                            Text("${row.sender.name} → bu cihaz", fontWeight = FontWeight.Bold)
                            Text(row.sender.os, fontSize = 12.sp)
                            Text("${row.item.name} · ${size(row.item.bytes)}")
                            Text(when (row.status) {
                                "pending" -> "Bu dosyayı almak istiyor musun?"
                                "approved" -> "Kabul edildi · gönderici başlatıyor"
                                "receiving" -> "Alınıyor ve doğrulanıyor"
                                "completed" -> "Alındı ve kaydedildi"
                                "rejected" -> "Reddedildi"
                                "expired" -> "İsteğin süresi doldu"
                                "cancelled" -> "İptal edildi"
                                else -> "Aktarım başarısız; dosya kaydedilmedi"
                            }, fontSize = 13.sp)
                            if (row.status == "pending") {
                                Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                                    Button(onClick = { runtime?.accept(row.id, true) }, modifier = Modifier.testTag("nearby-accept-${row.id}")) { Text("Kabul et") }
                                    OutlinedButton(onClick = { runtime?.accept(row.id, false) }) { Text("Reddet") }
                                }
                            }
                            if (row.status == "receiving") {
                                LinearProgressIndicator(progress = { (row.progress.toDouble() / row.item.bytes.coerceAtLeast(1)).toFloat() }, modifier = Modifier.fillMaxWidth())
                                TextButton(onClick = { runtime?.cancelIncoming(row.id) }) { Text("İptal et") }
                            }
                            if (row.savedTo.isNotEmpty()) Text(row.savedTo, fontSize = 12.sp)
                        }
                    }
                }
                items(outgoing, key = { "out-" + it.id }) { row ->
                    Card(Modifier.fillMaxWidth(), shape = RoundedCornerShape(20.dp)) {
                        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                            Text("${row.name} → ${row.target}", fontWeight = FontWeight.Bold)
                            Text(row.status, fontSize = 13.sp)
                            if (!row.done) {
                                LinearProgressIndicator(progress = { (row.current.toDouble() / row.total.coerceAtLeast(1)).toFloat() }, modifier = Modifier.fillMaxWidth())
                                TextButton(onClick = { runtime?.cancelOutgoing(row.id) }) { Text("İptal et") }
                            }
                        }
                    }
                }
                item {
                    Text("Alınanlar: İndirilenler/OguzKopru\nTek Kabul et; aktarım ve kalıcı kayıt otomatik. Dosyalar açılmaz/kurulmaz. 4 GiB/dosya · 8 dosya · 8 GiB/kuyruk.", fontSize = 12.sp, color = MaterialTheme.colorScheme.onSurfaceVariant)
                    Spacer(Modifier.height(12.dp))
                    Text("Bildirimde Durdur’a basana kadar veya en çok bir saat görünürsün. Başka uygulamaya geçmek aktarımı kapatmaz; Android’in süreci sonlandırması veya ağın kesilmesi yine aktarımı durdurabilir.", fontSize = 12.sp, color = MaterialTheme.colorScheme.onSurfaceVariant)
                    Spacer(Modifier.height(12.dp))
                    Text("Yalnız güvendiğin ağda kullan. Cihaz adı ve sürümü cihazın kendi beyanıdır; doğrulanmış kimlik değildir. TLS, seçilen ağ duyurusunun sertifikasına sabitlenir; sahte yerel cihaz duyurularına karşı kimlik garantisi yoktur.", fontSize = 11.sp, color = MaterialTheme.colorScheme.onSurfaceVariant)
                    TextButton(onClick = { advanced = !advanced }) { Text("Gelişmiş · ayrı izinli ekran paylaşımı") }
                    if (advanced) OutlinedButton(onClick = { startActivity(Intent(this@NearbyActivity, BridgeActivity::class.java)) }) { Text("Eski ekran paylaşım aracını aç") }
                }
            }
        }
    }
    private fun size(bytes: Long): String = when {
        bytes >= 1024L * 1024 * 1024 -> "%.1f GiB".format(bytes.toDouble() / (1024L * 1024 * 1024))
        bytes >= 1024L * 1024 -> "%.1f MiB".format(bytes.toDouble() / (1024L * 1024))
        bytes >= 1024 -> "%.1f KiB".format(bytes.toDouble() / 1024)
        else -> "$bytes B"
    }
}
