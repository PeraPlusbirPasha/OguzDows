package org.oguzdows.launcher

import android.content.Intent
import android.content.pm.ApplicationInfo
import android.content.pm.PackageManager
import android.os.Build
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.drawable.Drawable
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
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.unit.*
import kotlinx.coroutines.*
import java.text.SimpleDateFormat
import java.util.*

data class AppEntry(val label: String, val packageName: String, val category: String, val icon: ImageBitmap?)
private fun Drawable.toBmp(): ImageBitmap? = runCatching { val b = Bitmap.createBitmap(96, 96, Bitmap.Config.ARGB_8888); setBounds(0, 0, 96, 96); draw(Canvas(b)); b.asImageBitmap() }.getOrNull()

private val AeroBlue = Color(0xFF0D6EFD)
private val AeroCyan = Color(0xFF00D8FF)

private fun categoryFor(info: ApplicationInfo): String =
    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) when (info.category) {
        ApplicationInfo.CATEGORY_GAME -> "Oyun"
        ApplicationInfo.CATEGORY_AUDIO, ApplicationInfo.CATEGORY_VIDEO, ApplicationInfo.CATEGORY_IMAGE -> "Medya"
        ApplicationInfo.CATEGORY_SOCIAL -> "İletişim"
        ApplicationInfo.CATEGORY_PRODUCTIVITY, ApplicationInfo.CATEGORY_MAPS, ApplicationInfo.CATEGORY_NEWS -> "Araçlar"
        else -> "Diğer"
    } else "Araçlar"

private fun quickMath(s: String): String? {
    val m = Regex("""^(-?\d+(?:\.\d+)?)([+\-*/])(-?\d+(?:\.\d+)?)$""")
        .matchEntire(s.trim().replace(',', '.').replace(" ", "")) ?: return null
    val a = m.groupValues[1].toDoubleOrNull() ?: return null
    val b = m.groupValues[3].toDoubleOrNull() ?: return null
    val r = when (m.groupValues[2]) {
        "+" -> a + b; "-" -> a - b; "*" -> a * b
        "/" -> if (b != 0.0) a / b else return null
        else -> return null
    }
    return if (r % 1.0 == 0.0) r.toLong().toString() else String.format(Locale("tr", "TR"), "%.4f", r)
}

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContent {
            val dark = isSystemInDarkTheme()
            val ctx = LocalContext.current
            val scheme = when {
                Build.VERSION.SDK_INT >= Build.VERSION_CODES.S && dark -> dynamicDarkColorScheme(ctx)
                Build.VERSION.SDK_INT >= Build.VERSION_CODES.S -> dynamicLightColorScheme(ctx)
                dark -> darkColorScheme(primary = AeroCyan, secondary = AeroBlue)
                else -> lightColorScheme(primary = AeroBlue, secondary = AeroCyan)
            }
            MaterialTheme(colorScheme = scheme) { LauncherHome() }
        }
    }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun LauncherHome() {
    val ctx = LocalContext.current
    var apps by remember { mutableStateOf<List<AppEntry>>(emptyList()) }
    var drawer by remember { mutableStateOf(false) }
    var query by remember { mutableStateOf("") }
    var cat by remember { mutableStateOf("Tümü") }
    var clock by remember { mutableStateOf("") }
    var dateText by remember { mutableStateOf("") }

    LaunchedEffect(Unit) {
        apps = withContext(Dispatchers.Default) {
            val pm = ctx.packageManager
            val intent = Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_LAUNCHER)
            val list = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU)
                pm.queryIntentActivities(intent, PackageManager.ResolveInfoFlags.of(0))
            else @Suppress("DEPRECATION") pm.queryIntentActivities(intent, 0)
            list.filter { it.activityInfo.packageName != ctx.packageName }
                .map { AppEntry(it.loadLabel(pm).toString(), it.activityInfo.packageName, categoryFor(it.activityInfo.applicationInfo), it.loadIcon(pm).toBmp()) }
                .distinctBy { it.packageName }
                .sortedBy { it.label.lowercase(Locale("tr", "TR")) }
        }
    }
    LaunchedEffect(Unit) {
        val tf = SimpleDateFormat("HH:mm", Locale("tr", "TR"))
        val df = SimpleDateFormat("d MMMM EEEE", Locale("tr", "TR"))
        while (true) { val n = Date(); clock = tf.format(n); dateText = df.format(n); delay(15_000) }
    }
    fun launch(pkg: String) {
        ctx.packageManager.getLaunchIntentForPackage(pkg)?.let { ctx.startActivity(it.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) }
    }
    val cats = listOf("Tümü", "İletişim", "Medya", "Araçlar", "Oyun", "Diğer")
    val math = remember(query) { quickMath(query) }
    val filtered = remember(apps, query, cat) {
        apps.filter { (cat == "Tümü" || it.category == cat) && (query.isBlank() || it.label.contains(query, true)) }
    }

    Box(Modifier.fillMaxSize().background(Brush.verticalGradient(listOf(Color(0x440A1929), Color(0x18000000), Color(0x77081523)))).systemBarsPadding().padding(20.dp)) {
        Column(Modifier.fillMaxSize()) {
            Text(clock.ifBlank { "--:--" }, color = Color.White, fontSize = 54.sp, fontWeight = FontWeight.Light)
            Text(dateText, color = Color.White.copy(alpha = 0.85f), fontSize = 15.sp)
            Spacer(Modifier.height(16.dp))
            Surface(shape = RoundedCornerShape(24.dp), color = Color.White.copy(alpha = 0.16f), border = BorderStroke(1.dp, Color.White.copy(alpha = 0.24f)), modifier = Modifier.fillMaxWidth()) {
                Column(Modifier.padding(16.dp)) {
                    Text("OğuzDows 3.1 Devrim", color = AeroCyan, fontWeight = FontWeight.SemiBold, fontSize = 13.sp)
                    Text("${apps.size} uygulama hazır · Play Protect güvenli", color = Color.White.copy(alpha = 0.9f), fontSize = 13.sp)
                }
            }
            Spacer(Modifier.weight(1f))
            Surface(shape = RoundedCornerShape(28.dp), color = Color.White.copy(alpha = 0.18f),
                modifier = Modifier.fillMaxWidth().clickable { drawer = true }) {
                Row(Modifier.padding(16.dp, 12.dp), verticalAlignment = Alignment.CenterVertically) {
                    Icon(Icons.Default.Search, contentDescription = "Ara", tint = Color.White)
                    Spacer(Modifier.width(10.dp))
                    Text("Uygulama ara veya hesapla (15*24)", color = Color.White.copy(alpha = 0.85f), fontSize = 14.sp)
                }
            }
            Spacer(Modifier.height(14.dp))
            Surface(shape = RoundedCornerShape(30.dp), color = Color.White.copy(alpha = 0.14f), border = BorderStroke(1.dp, Color.White.copy(alpha = 0.22f)), modifier = Modifier.fillMaxWidth()) {
                Row(Modifier.fillMaxWidth().padding(12.dp, 10.dp), horizontalArrangement = Arrangement.SpaceEvenly, verticalAlignment = Alignment.CenterVertically) {
                    apps.take(4).forEach { app ->
                        Column(horizontalAlignment = Alignment.CenterHorizontally, modifier = Modifier.width(56.dp).clip(RoundedCornerShape(14.dp)).clickable { launch(app.packageName) }.padding(6.dp)) {
                            if (app.icon != null) Image(app.icon, app.label, Modifier.size(46.dp).clip(RoundedCornerShape(14.dp)), contentScale = ContentScale.Crop) else Box(Modifier.size(44.dp).clip(CircleShape).background(Color.White.copy(alpha = 0.22f)), contentAlignment = Alignment.Center) {
                                Text(app.label.take(1).uppercase(Locale("tr", "TR")), color = Color.White, fontWeight = FontWeight.Bold, fontSize = 18.sp)
                            }
                            Text(app.label, color = Color.White, fontSize = 11.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
                        }
                    }
                    Column(horizontalAlignment = Alignment.CenterHorizontally, modifier = Modifier.clip(RoundedCornerShape(14.dp)).clickable { drawer = true }.padding(6.dp)) {
                        Box(Modifier.size(44.dp).clip(CircleShape).background(AeroBlue), contentAlignment = Alignment.Center) {
                            Icon(Icons.Default.Menu, contentDescription = "Tümü", tint = Color.White)
                        }
                        Text("Tümü", color = Color.White, fontSize = 11.sp, maxLines = 1)
                    }
                }
            }
        }
        if (drawer) ModalBottomSheet(onDismissRequest = { drawer = false }) {
            Column(Modifier.fillMaxWidth().fillMaxHeight(0.85f).padding(horizontal = 16.dp)) {
                OutlinedTextField(value = query, onValueChange = { query = it }, modifier = Modifier.fillMaxWidth(), singleLine = true,
                    shape = RoundedCornerShape(20.dp), placeholder = { Text("Uygulama ara veya 12+34 yaz") }, leadingIcon = { Icon(Icons.Default.Search, null) })
                if (math != null) Surface(shape = RoundedCornerShape(14.dp), color = MaterialTheme.colorScheme.primaryContainer, modifier = Modifier.fillMaxWidth().padding(top = 8.dp)) {
                    Text("= $math", Modifier.padding(12.dp), fontSize = 18.sp, fontWeight = FontWeight.Bold)
                }
                Row(Modifier.padding(vertical = 10.dp).horizontalScroll(rememberScrollState())) {
                    cats.forEach { c -> FilterChip(selected = cat == c, onClick = { cat = c }, label = { Text(c) }, modifier = Modifier.padding(end = 6.dp)) }
                }
                LazyVerticalGrid(columns = GridCells.Fixed(4), verticalArrangement = Arrangement.spacedBy(12.dp), horizontalArrangement = Arrangement.spacedBy(8.dp), modifier = Modifier.weight(1f)) {
                    items(filtered, key = { it.packageName }) { app ->
                        Column(horizontalAlignment = Alignment.CenterHorizontally, modifier = Modifier.clip(RoundedCornerShape(12.dp)).clickable { drawer = false; launch(app.packageName) }.padding(6.dp)) {
                            if (app.icon != null) Image(app.icon, app.label, Modifier.size(50.dp).clip(RoundedCornerShape(14.dp)), contentScale = ContentScale.Crop) else Box(Modifier.size(48.dp).clip(RoundedCornerShape(14.dp)).background(MaterialTheme.colorScheme.primaryContainer), contentAlignment = Alignment.Center) {
                                Text(app.label.take(1).uppercase(Locale("tr", "TR")), fontSize = 20.sp, fontWeight = FontWeight.Bold, color = MaterialTheme.colorScheme.onPrimaryContainer)
                            }
                            Text(app.label, fontSize = 11.sp, maxLines = 1, overflow = TextOverflow.Ellipsis, textAlign = TextAlign.Center)
                        }
                    }
                }
            }
        }
    }
}
