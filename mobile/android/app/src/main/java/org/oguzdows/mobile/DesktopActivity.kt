package org.oguzdows.mobile

import android.content.Context
import android.content.Intent
import android.hardware.display.DisplayManager
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.provider.Settings
import android.view.Display
import androidx.activity.ComponentActivity
import androidx.activity.compose.BackHandler
import androidx.activity.compose.setContent
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.core.view.WindowCompat

data class ConnectedDisplay(val id: Int, val name: String, val label: String, val width: Int, val height: Int)

/** Phone-side desktop control screen and full-window preview. */
class DesktopActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        NativeUi.theme(this); super.onCreate(savedInstanceState)
        WindowCompat.setDecorFitsSystemWindows(window, false)
        DesktopDisplayService.start(this)
        setContent { DesktopController() }
    }
}

private fun scanDisplays(context: Context): List<ConnectedDisplay> {
    val manager = context.getSystemService(DisplayManager::class.java) ?: return emptyList()
    return manager.displays.filter { DesktopRules.externalDisplay(it.displayId, it.flags, it.state) }.map { display ->
        val name = display.name ?: "Harici ekran"
        val mode = display.mode
        ConnectedDisplay(
            display.displayId, name,
            when {
                DesktopRules.wirelessDisplay(name) -> "Kablosuz ekran"
                DesktopRules.cableDisplay(name) -> "HDMI / kablolu ekran"
                else -> "Harici ekran"
            },
            mode?.physicalWidth ?: 0, mode?.physicalHeight ?: 0
        )
    }
}

@Composable
private fun rememberDisplays(): List<ConnectedDisplay> {
    val context = LocalContext.current
    val manager = remember { context.getSystemService(DisplayManager::class.java) }
    var list by remember { mutableStateOf(scanDisplays(context)) }
    DisposableEffect(manager) {
        val listener = object : DisplayManager.DisplayListener {
            override fun onDisplayAdded(displayId: Int) { list = scanDisplays(context) }
            override fun onDisplayRemoved(displayId: Int) { list = scanDisplays(context) }
            override fun onDisplayChanged(displayId: Int) { list = scanDisplays(context) }
        }
        manager?.registerDisplayListener(listener, Handler(Looper.getMainLooper()))
        onDispose { manager?.unregisterDisplayListener(listener) }
    }
    return list
}

@Composable
private fun DesktopController() {
    val context = LocalContext.current
    val activity = context as? ComponentActivity
    val displays = rememberDisplays()
    var preview by remember { mutableStateOf(false) }
    val wallpaper = remember { LauncherStore(context).wallpaper() }
    val accent = Color(ShellStyles.accent(wallpaper, true))
    val ink = Color(0xFFE9F3F0)
    val muted = Color(0xFFA7BFB8)

    LaunchedEffect(preview) { activity?.shellFullscreen(preview) }
    if (preview) {
        BackHandler { preview = false }
        Box(Modifier.fillMaxSize().background(Color(0xFF0B181D))) {
            DesktopScreen(0, "Telefon önizlemesi", wallpaper)
            Box(
                Modifier.align(Alignment.TopEnd).padding(top = 46.dp, end = 12.dp)
                    .clip(RoundedCornerShape(12.dp)).background(Color(0xCC0B181D))
                    .border(1.dp, Color(0x44FFFFFF), RoundedCornerShape(12.dp))
                    .clickable { preview = false }.padding(horizontal = 12.dp, vertical = 7.dp)
            ) { Text("Önizlemeyi kapat", color = ink, fontSize = 12.sp, fontWeight = FontWeight.Medium) }
        }
        return
    }

    fun open(action: String, fallback: String? = null) {
        try { context.startActivity(Intent(action)) }
        catch (_: Exception) {
            if (fallback != null) runCatching { context.startActivity(Intent(fallback)) }
        }
    }

    Box(Modifier.fillMaxSize().background(Brush.verticalGradient(listOf(Color(0xFF0B181D), Color(0xFF16313A), Color(0xFF0B181D))))) {
        Column(Modifier.fillMaxSize().statusBarsPadding().navigationBarsPadding().verticalScroll(rememberScrollState()).padding(horizontal = 20.dp, vertical = 18.dp)) {
            Text("OğuzDows Masaüstü", color = ink, fontSize = 26.sp, fontWeight = FontWeight.Bold)
            Spacer(Modifier.height(4.dp))
            Text("HDMI kablosu, USB-C ekran kablosu veya kablosuz ekran bağlanınca masaüstü kendiliğinden açılır.", color = muted, fontSize = 13.sp, lineHeight = 18.sp)
            Spacer(Modifier.height(18.dp))

            Column(Modifier.fillMaxWidth().clip(RoundedCornerShape(20.dp)).background(Color(0xCC1A3038)).border(1.dp, Color(0x2EFFFFFF), RoundedCornerShape(20.dp)).padding(18.dp)) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Box(Modifier.size(9.dp).clip(CircleShape).background(if (displays.isEmpty()) Color(0xFFE0B45A) else accent))
                    Spacer(Modifier.width(9.dp))
                    Text(if (displays.isEmpty()) "Harici ekran bekleniyor" else "${displays.size} harici ekran bağlı", color = ink, fontSize = 15.sp, fontWeight = FontWeight.SemiBold)
                }
                Spacer(Modifier.height(10.dp))
                if (displays.isEmpty()) {
                    Text("Telefonun ekranı ana ekran olarak kalır. Bir ekran bağlandığında masaüstü o ekrana gelir; telefon kullanılabilir kalır.", color = muted, fontSize = 12.sp, lineHeight = 17.sp)
                } else {
                    displays.forEach { display ->
                        Row(Modifier.fillMaxWidth().padding(vertical = 5.dp), verticalAlignment = Alignment.CenterVertically) {
                            Column(Modifier.weight(1f)) {
                                Text(display.name, color = ink, fontSize = 13.sp, fontWeight = FontWeight.Medium, maxLines = 1)
                                Text(display.label, color = accent, fontSize = 11.sp)
                            }
                            if (display.width > 0) Text("${display.width}×${display.height}", color = muted, fontSize = 11.sp)
                        }
                    }
                }
            }
            Spacer(Modifier.height(14.dp))

            DesktopAction("Masaüstünü bu telefonda dene", filled = true, accent = accent, ink = ink) { preview = true }
            Spacer(Modifier.height(10.dp))
            DesktopAction("Kablosuz ekran ayarlarını aç", filled = false, accent = accent, ink = ink) {
                open(Settings.ACTION_CAST_SETTINGS, "android.settings.WIFI_DISPLAY_SETTINGS")
            }
            Spacer(Modifier.height(10.dp))
            DesktopAction("Görüntü ve HDMI ayarları", filled = false, accent = accent, ink = ink) {
                open(Settings.ACTION_DISPLAY_SETTINGS)
            }
            Spacer(Modifier.height(18.dp))

            Column(Modifier.fillMaxWidth().clip(RoundedCornerShape(20.dp)).background(Color(0x99132A31)).border(1.dp, Color(0x22FFFFFF), RoundedCornerShape(20.dp)).padding(18.dp)) {
                Text("Masaüstünde neler var?", color = ink, fontSize = 14.sp, fontWeight = FontWeight.SemiBold)
                Spacer(Modifier.height(8.dp))
                listOf(
                    "20 OğuzDows uygulaması pencere içinde açılır: Mağaza, Atölye, Haber, Koleksiyon, Dosyalar, Telefon, Mesajlar, Kişiler, Takvim, Saat, Müzik, Tarayıcı, Galeri, Hesap, Defter, Günüm, Ayarlar, Rıfkı ve daha fazlası.",
                    "Başlat menüsü, masaüstü kısayolları, görev çubuğu; pencereleri başlığından sürükle, küçült, büyüt veya kapat.",
                    "Telefona kurduğun Android uygulamaları da Başlat menüsünde görünür ve bağlı ekranda açılır.",
                    "Kablosuz bağlantı: TV veya monitörün Kablosuz ekran / Miracast özelliğini aç, buradan ayarları başlat. Bağlanınca masaüstü otomatik gelir.",
                    "Sistem onayları güvenlik için telefon ekranında tamamlanır: SMS gönderimi, arama, rol ve izin istekleri, dosya seçimi.",
                    "Bu deneysel bir masaüstü kabuğudur. Her TV, monitör ve üretici Android sürümü aynı harici ekran davranışını sunmayabilir.",
                ).forEach { line ->
                    Row(Modifier.padding(vertical = 4.dp)) {
                        Box(Modifier.padding(top = 6.dp).size(5.dp).clip(CircleShape).background(accent))
                        Spacer(Modifier.width(9.dp))
                        Text(line, color = muted, fontSize = 12.sp, lineHeight = 17.sp)
                    }
                }
            }
            Spacer(Modifier.height(14.dp))
            Text("OğuzDows ${BuildConfig.VERSION_NAME} · Masaüstü modu", color = muted.copy(alpha = .7f), fontSize = 10.sp)
        }
    }
}

@Composable
private fun DesktopAction(label: String, filled: Boolean, accent: Color, ink: Color, onClick: () -> Unit) {
    Box(
        Modifier.fillMaxWidth().clip(RoundedCornerShape(16.dp))
            .background(if (filled) accent else Color(0x22FFFFFF))
            .border(1.dp, if (filled) Color.Transparent else Color(0x33FFFFFF), RoundedCornerShape(16.dp))
            .clickable(onClick = onClick).padding(horizontal = 18.dp, vertical = 15.dp),
        contentAlignment = Alignment.CenterStart
    ) {
        Text(label, color = if (filled) Color(0xFF0B1E22) else ink, fontSize = 14.sp, fontWeight = FontWeight.SemiBold)
    }
}
