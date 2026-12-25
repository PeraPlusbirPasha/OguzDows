package org.oguzdows.launcher

import android.content.Context
import android.content.Intent
import android.content.pm.ApplicationInfo
import android.content.pm.PackageManager
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.drawable.Drawable
import android.hardware.display.DisplayManager
import android.os.Build
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.compose.foundation.*
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.grid.*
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
import androidx.compose.ui.text.style.*
import androidx.compose.ui.unit.*
import kotlinx.coroutines.*
import java.text.SimpleDateFormat
import java.util.*

data class AppEntry(val label: String, val packageName: String, val category: String, val icon: ImageBitmap?)

private fun Drawable.toBmp(): ImageBitmap? = runCatching {
    val b = Bitmap.createBitmap(96, 96, Bitmap.Config.ARGB_8888)
    setBounds(0, 0, 96, 96); draw(Canvas(b)); b.asImageBitmap()
}.getOrNull()

private fun categoryFor(info: ApplicationInfo): String =
    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) when (info.category) {
        ApplicationInfo.CATEGORY_GAME -> "Oyun"
        ApplicationInfo.CATEGORY_AUDIO, ApplicationInfo.CATEGORY_VIDEO, ApplicationInfo.CATEGORY_IMAGE -> "Medya"
        ApplicationInfo.CATEGORY_SOCIAL -> "İletişim"
        ApplicationInfo.CATEGORY_PRODUCTIVITY, ApplicationInfo.CATEGORY_MAPS, ApplicationInfo.CATEGORY_NEWS -> "Araçlar"
        else -> "Diğer"
    } else "Araçlar"

fun loadInstalledApps(ctx: Context): List<AppEntry> {
    val pm = ctx.packageManager
    val intent = Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_LAUNCHER)
    val list = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU)
        pm.queryIntentActivities(intent, PackageManager.ResolveInfoFlags.of(0))
    else @Suppress("DEPRECATION") pm.queryIntentActivities(intent, 0)
    return list.filter { it.activityInfo.packageName != ctx.packageName }
        .map { AppEntry(it.loadLabel(pm).toString(), it.activityInfo.packageName, categoryFor(it.activityInfo.applicationInfo), it.loadIcon(pm).toBmp()) }
        .distinctBy { it.packageName }.sortedBy { it.label.lowercase(Locale("tr", "TR")) }
}

private fun quickMath(s: String): String? {
    val m = Regex("""^(-?\d+(?:\.\d+)?)([+\-*/])(-?\d+(?:\.\d+)?)$""").matchEntire(s.trim().replace(',', '.').replace(" ", "")) ?: return null
    val a = m.groupValues[1].toDoubleOrNull() ?: return null; val b = m.groupValues[3].toDoubleOrNull() ?: return null
    val r = when (m.groupValues[2]) { "+" -> a + b; "-" -> a - b; "*" -> a * b; "/" -> if (b != 0.0) a / b else return null; else -> return null }
    return if (r % 1.0 == 0.0) r.toLong().toString() else String.format(Locale("tr", "TR"), "%.4f", r)
}

class MainActivity : ComponentActivity() {
    private var bridge: DexoraBridgeServer? = null
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        bridge = DexoraBridgeServer(applicationContext).also { it.start() }
        setContent {
            val dark = isSystemInDarkTheme(); val ctx = LocalContext.current
            val scheme = when {
                Build.VERSION.SDK_INT >= Build.VERSION_CODES.S && dark -> dynamicDarkColorScheme(ctx)
                Build.VERSION.SDK_INT >= Build.VERSION_CODES.S -> dynamicLightColorScheme(ctx)
                dark -> darkColorScheme(primary = Color(0xFF00D8FF), secondary = Color(0xFF0D6EFD))
                else -> lightColorScheme(primary = Color(0xFF0D6EFD), secondary = Color(0xFF00B4FF))
            }
            MaterialTheme(colorScheme = scheme) { NovaHome() }
        }
    }
    override fun onDestroy() { bridge?.stop(); super.onDestroy() }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun NovaHome() {
    val ctx = LocalContext.current
    var apps by remember { mutableStateOf<List<AppEntry>>(emptyList()) }
    var drawer by remember { mutableStateOf(false) }
    var query by remember { mutableStateOf("") }
    var cat by remember { mutableStateOf("Tümü") }
    var clock by remember { mutableStateOf("") }
    var dateText by remember { mutableStateOf("") }
    LaunchedEffect(Unit) { apps = withContext(Dispatchers.Default) { loadInstalledApps(ctx) } }
    LaunchedEffect(Unit) { val tf = SimpleDateFormat("HH:mm", Locale("tr", "TR")); val df = SimpleDateFormat("d MMMM EEEE", Locale("tr", "TR")); while (true) { val n = Date(); clock = tf.format(n); dateText = df.format(n); delay(15_000) } }
    fun launch(pkg: String) { ctx.packageManager.getLaunchIntentForPackage(pkg)?.let { ctx.startActivity(it.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) } }
    val cats = listOf("Tümü", "İletişim", "Medya", "Araçlar", "Oyun", "Diğer")
    val math = remember(query) { quickMath(query) }
    val filtered = remember(apps, query, cat) { apps.filter { (cat == "Tümü" || it.category == cat) && (query.isBlank() || it.label.contains(query, true)) } }
    Box(Modifier.fillMaxSize().background(Brush.verticalGradient(listOf(Color(0x33000000), Color.Transparent, Color(0x55000000)))).systemBarsPadding()) {
        Column(Modifier.fillMaxSize().padding(14.dp, 12.dp)) {
            Column(Modifier.padding(horizontal = 6.dp)) { Text(clock.ifBlank { "--:--" }, color = Color.White, fontSize = 44.sp, fontWeight = FontWeight.Light); Text(dateText, color = Color.White.copy(alpha = 0.88f), fontSize = 14.sp) }
            Spacer(Modifier.weight(1f))
            LazyVerticalGrid(GridCells.Fixed(5), verticalArrangement = Arrangement.spacedBy(14.dp), horizontalArrangement = Arrangement.spacedBy(4.dp)) { items(apps.drop(4).take(15), key = { it.packageName }) { a -> AppTile(a, 48.dp, Color.White) { launch(a.packageName) } } }
            Spacer(Modifier.height(14.dp))
            Surface(shape = RoundedCornerShape(26.dp), color = Color.Black.copy(alpha = 0.34f), border = BorderStroke(0.5.dp, Color.White.copy(alpha = 0.2f)), modifier = Modifier.fillMaxWidth().clickable { drawer = true }) { Row(Modifier.padding(14.dp, 11.dp), verticalAlignment = Alignment.CenterVertically) { Icon(Icons.Default.Search, "Ara", tint = Color.White, modifier = Modifier.size(18.dp)); Spacer(Modifier.width(10.dp)); Text("Uygulama ara", color = Color.White.copy(alpha = 0.82f), fontSize = 14.sp) } }
            Spacer(Modifier.height(10.dp))
            Surface(shape = RoundedCornerShape(26.dp), color = Color.Black.copy(alpha = 0.28f), modifier = Modifier.fillMaxWidth()) { Row(Modifier.fillMaxWidth().padding(6.dp, 8.dp), horizontalArrangement = Arrangement.SpaceEvenly, verticalAlignment = Alignment.CenterVertically) { apps.take(4).forEach { a -> AppTile(a, 46.dp, Color.White, false) { launch(a.packageName) } }; IconButton({ drawer = true }, Modifier.size(46.dp).clip(CircleShape).background(Color.White.copy(alpha = 0.16f))) { Icon(Icons.Default.Menu, "Tümü", tint = Color.White) } } }
        }
        if (drawer) ModalBottomSheet({ drawer = false }) { Column(Modifier.fillMaxWidth().fillMaxHeight(0.88f).padding(horizontal = 16.dp)) { OutlinedTextField(query, { query = it }, Modifier.fillMaxWidth(), singleLine = true, shape = RoundedCornerShape(22.dp), placeholder = { Text("Ara") }, leadingIcon = { Icon(Icons.Default.Search, null) }); if (math != null) Surface(shape = RoundedCornerShape(12.dp), color = MaterialTheme.colorScheme.primaryContainer, modifier = Modifier.fillMaxWidth().padding(top = 8.dp)) { Text("= $math", Modifier.padding(12.dp), fontSize = 18.sp, fontWeight = FontWeight.Bold) }; Row(Modifier.padding(vertical = 10.dp).horizontalScroll(rememberScrollState())) { cats.forEach { c -> FilterChip(cat == c, { cat = c }, { Text(c) }, Modifier.padding(end = 6.dp)) } }; LazyVerticalGrid(GridCells.Fixed(4), verticalArrangement = Arrangement.spacedBy(14.dp), horizontalArrangement = Arrangement.spacedBy(6.dp), modifier = Modifier.weight(1f)) { items(filtered, key = { it.packageName }) { a -> AppTile(a, 52.dp, MaterialTheme.colorScheme.onSurface) { drawer = false; launch(a.packageName) } } } } }
    }
}
@Composable private fun AppTile(app: AppEntry, size: Dp, textColor: Color, showLabel: Boolean = true, onClick: () -> Unit) {
    Column(horizontalAlignment = Alignment.CenterHorizontally, modifier = Modifier.clip(RoundedCornerShape(12.dp)).clickable(onClick = onClick).padding(4.dp)) {
        if (app.icon != null) Image(app.icon, app.label, Modifier.size(size).clip(RoundedCornerShape(14.dp)), contentScale = ContentScale.Crop)
        else Box(Modifier.size(size).clip(RoundedCornerShape(14.dp)).background(Color.White.copy(alpha = 0.2f)), contentAlignment = Alignment.Center) { Text(app.label.take(1).uppercase(Locale("tr", "TR")), color = textColor, fontWeight = FontWeight.Bold, fontSize = 18.sp) }
        if (showLabel) { Spacer(Modifier.height(4.dp)); Text(app.label, color = textColor, fontSize = 11.sp, maxLines = 1, overflow = TextOverflow.Ellipsis, textAlign = TextAlign.Center) }
    }
}
