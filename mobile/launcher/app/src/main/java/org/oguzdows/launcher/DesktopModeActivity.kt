package org.oguzdows.launcher

import android.content.Intent
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.compose.animation.core.*
import androidx.compose.foundation.*
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyRow
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.*
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.*
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.*
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.*
import kotlinx.coroutines.*
import java.text.SimpleDateFormat
import java.util.*

class DesktopModeActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContent {
            MaterialTheme(colorScheme = darkColorScheme(primary = Color(0xFF00D8FF), secondary = Color(0xFF0D6EFD))) {
                DexoraSplashHost(onExit = { finish() })
            }
        }
    }
}

@Composable
private fun DesktopShell(onExit: () -> Unit) {
    val ctx = LocalContext.current
    var apps by remember { mutableStateOf<List<AppEntry>>(emptyList()) }
    var menuOpen by remember { mutableStateOf(false) }
    var clock by remember { mutableStateOf("") }
    LaunchedEffect(Unit) {
        apps = withContext(Dispatchers.Default) { loadInstalledApps(ctx) }
    }
    LaunchedEffect(Unit) {
        val tf = SimpleDateFormat("HH:mm", Locale("tr", "TR"))
        while (true) { clock = tf.format(Date()); delay(15_000) }
    }
    fun open(pkg: String) {
        ctx.packageManager.getLaunchIntentForPackage(pkg)?.let { ctx.startActivity(it.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) }
    }
    Box(Modifier.fillMaxSize().background(Brush.linearGradient(listOf(Color(0xFF10124F), Color(0xFF0D1B5E), Color(0xFF0A1440)))).systemBarsPadding()) {
        Column(Modifier.fillMaxSize().padding(18.dp)) {
            Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween, verticalAlignment = Alignment.CenterVertically) {
                Surface(shape = RoundedCornerShape(16.dp), color = Color.White.copy(alpha = 0.12f)) {
                    Text("OğuzDows Dexora · Masaüstü Modu", color = Color(0xFF00D8FF), fontSize = 13.sp, fontWeight = FontWeight.SemiBold, modifier = Modifier.padding(12.dp, 6.dp))
                }
                TextButton(onClick = onExit) { Text("Telefon Moduna Dön", color = Color.White) }
            }
            Spacer(Modifier.height(16.dp))
            Row(Modifier.weight(1f).fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(16.dp)) {
                Surface(shape = RoundedCornerShape(22.dp), color = Color.White.copy(alpha = 0.10f), border = BorderStroke(1.dp, Color.White.copy(alpha = 0.18f)), modifier = Modifier.weight(1.2f).fillMaxHeight()) {
                    Column(Modifier.padding(18.dp), verticalArrangement = Arrangement.SpaceBetween) {
                        Column {
                            Text("Kablolu & PC/Pi Bağlantı", color = Color.White, fontWeight = FontWeight.Bold, fontSize = 16.sp)
                            Spacer(Modifier.height(6.dp))
                            Text("HDMI / USB-C monitör bağlandığında bu görünüm otomatik önerilir. OğuzDows PC veya Raspberry Pi ile aynı ağda OğuzKöprü üzerinden güvenle eşleşir.", color = Color.White.copy(alpha = 0.8f), fontSize = 13.sp)
                        }
                        Surface(shape = RoundedCornerShape(14.dp), color = Color(0xFF0D6EFD).copy(alpha = 0.25f)) {
                            Text("Play Protect güvenli · Ek izin gerekmez", color = Color(0xFF80DEEA), fontSize = 12.sp, modifier = Modifier.padding(12.dp, 8.dp))
                        }
                    }
                }
                Surface(shape = RoundedCornerShape(22.dp), color = Color.White.copy(alpha = 0.08f), border = BorderStroke(1.dp, Color.White.copy(alpha = 0.16f)), modifier = Modifier.weight(1f).fillMaxHeight()) {
                    Column(Modifier.padding(16.dp)) {
                        Text("Hızlı Uygulamalar (${apps.size})", color = Color.White, fontWeight = FontWeight.SemiBold, fontSize = 14.sp)
                        Spacer(Modifier.height(10.dp))
                        apps.take(6).forEach { app ->
                            Row(Modifier.fillMaxWidth().clip(RoundedCornerShape(10.dp)).clickable { open(app.packageName) }.padding(6.dp), verticalAlignment = Alignment.CenterVertically) {
                                if (app.icon != null) Image(app.icon, app.label, Modifier.size(28.dp).clip(RoundedCornerShape(7.dp)), contentScale = ContentScale.Crop)
                                Spacer(Modifier.width(10.dp))
                                Text(app.label, color = Color.White, fontSize = 13.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
                            }
                        }
                    }
                }
            }
            Spacer(Modifier.height(12.dp))
            Surface(shape = RoundedCornerShape(22.dp), color = Color.Black.copy(alpha = 0.45f), border = BorderStroke(1.dp, Color.White.copy(alpha = 0.18f)), modifier = Modifier.fillMaxWidth()) {
                Row(Modifier.fillMaxWidth().padding(10.dp, 6.dp), verticalAlignment = Alignment.CenterVertically) {
                    FilledTonalIconButton(onClick = { menuOpen = !menuOpen }) { Icon(Icons.Default.Menu, "Başlat") }
                    Spacer(Modifier.width(8.dp))
                    LazyRow(Modifier.weight(1f), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        items(apps.take(10), key = { it.packageName }) { app ->
                            Box(Modifier.size(40.dp).clip(RoundedCornerShape(10.dp)).background(Color.White.copy(alpha = 0.12f)).clickable { open(app.packageName) }, contentAlignment = Alignment.Center) {
                                if (app.icon != null) Image(app.icon, app.label, Modifier.size(32.dp).clip(RoundedCornerShape(8.dp)), contentScale = ContentScale.Crop)
                                else Text(app.label.take(1), color = Color.White, fontWeight = FontWeight.Bold)
                            }
                        }
                    }
                    Spacer(Modifier.width(10.dp))
                    Text(clock.ifBlank { "--:--" }, color = Color.White, fontSize = 13.sp, fontWeight = FontWeight.Medium, modifier = Modifier.padding(end = 6.dp))
                }
            }
        }
        if (menuOpen) Surface(shape = RoundedCornerShape(20.dp), color = Color(0xEE0D2137), border = BorderStroke(1.dp, Color.White.copy(alpha = 0.22f)),
            modifier = Modifier.align(Alignment.BottomStart).padding(start = 18.dp, bottom = 76.dp).width(260.dp).heightIn(max = 320.dp)) {
            Column(Modifier.padding(12.dp).verticalScroll(rememberScrollState())) {
                Text("Tüm Uygulamalar", color = Color(0xFF00D8FF), fontWeight = FontWeight.SemiBold, fontSize = 13.sp, modifier = Modifier.padding(bottom = 6.dp))
                apps.forEach { app ->
                    Text(app.label, color = Color.White, fontSize = 13.sp, modifier = Modifier.fillMaxWidth().clip(RoundedCornerShape(8.dp)).clickable { menuOpen = false; open(app.packageName) }.padding(8.dp))
                }
            }
        }
    }
}

@Composable
private fun DexoraSplashHost(onExit: () -> Unit) {
    var ready by remember { mutableStateOf(false) }
    val scale = remember { Animatable(0.72f) }
    val alpha = remember { Animatable(0f) }
    LaunchedEffect(Unit) {
        launch { scale.animateTo(1f, tween(650, easing = FastOutSlowInEasing)) }
        launch { alpha.animateTo(1f, tween(550)) }
        delay(1150)
        ready = true
    }
    if (ready) { DesktopShell(onExit = onExit); return }
    Box(Modifier.fillMaxSize().background(Brush.radialGradient(listOf(Color(0xFF1A2580), Color(0xFF0A0D38)))), contentAlignment = Alignment.Center) {
        Column(horizontalAlignment = Alignment.CenterHorizontally, modifier = Modifier.graphicsLayer(scaleX = scale.value, scaleY = scale.value, alpha = alpha.value)) {
            Image(androidx.compose.ui.res.painterResource(R.drawable.ic_dexora), "OğuzDows Dexora", Modifier.size(96.dp).clip(RoundedCornerShape(24.dp)))
            Spacer(Modifier.height(16.dp))
            Text("OğuzDows Dexora", color = Color.White, fontSize = 24.sp, fontWeight = FontWeight.Bold)
            Spacer(Modifier.height(4.dp))
            Text("Masaüstü hazırlanıyor…", color = Color(0xFF00D8FF), fontSize = 13.sp)
        }
    }
}
