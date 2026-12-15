package org.oguzdows.mobile

import android.content.Intent
import android.content.IntentFilter
import android.os.BatteryManager
import android.webkit.WebView
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.OutlinedTextFieldDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import kotlinx.coroutines.delay
import java.time.LocalDateTime
import java.time.format.DateTimeFormatter
import java.util.Locale
import kotlin.math.roundToInt

private val DesktopInk = Color(0xFFE9F3F0)
private val DesktopMuted = Color(0xFFA7BFB8)
private val DesktopGlass = Color(0xE615272D)
private val DesktopGlassLight = Color(0x22FFFFFF)
private val DesktopDanger = Color(0xFFFF9E93)

/** Modern OğuzDows desktop shell: wallpaper, shortcuts, start menu, movable windows and taskbar. */
@Composable
fun DesktopScreen(
    displayId: Int,
    displayLabel: String,
    wallpaper: Int = 0,
    onBrightness: (Int) -> Unit = {},
) {
    ConnectedTheme(dark = true, wallpaper = wallpaper) {
        DesktopContent(displayId, displayLabel, wallpaper.coerceIn(0, 3), onBrightness)
    }
}

@Composable
private fun DesktopContent(displayId: Int, displayLabel: String, wallpaper: Int, onBrightness: (Int) -> Unit) {
    val context = LocalContext.current
    val density = LocalDensity.current.density
    val accent = Color(ShellStyles.accent(wallpaper, true))
    var windows by remember { mutableStateOf(listOf<DesktopWindowState>()) }
    var zOrder by remember { mutableStateOf(listOf<Int>()) }
    var activeId by remember { mutableStateOf<Int?>(null) }
    var nextId by remember { mutableIntStateOf(1) }
    var cascade by remember { mutableIntStateOf(0) }
    var startOpen by remember { mutableStateOf(false) }
    var query by remember { mutableStateOf("") }
    var now by remember { mutableStateOf(LocalDateTime.now()) }
    var battery by remember { mutableIntStateOf(-1) }
    var entries by remember { mutableStateOf(listOf<LauncherEntry>()) }
    val repository = remember { LauncherRepository(context) }
    val webViews = remember { mutableMapOf<Int, WebView>() }
    val latestWindows = rememberUpdatedState(windows)
    val latestZ = rememberUpdatedState(zOrder)

    DisposableEffect(Unit) {
        repository.start { list, _ -> entries = list }
        onDispose {
            repository.stop(); repository.close()
            webViews.values.forEach { view ->
                runCatching { (view.parent as? android.view.ViewGroup)?.removeView(view); view.destroy() }
            }
            webViews.clear()
        }
    }
    LaunchedEffect(Unit) {
        while (true) {
            now = LocalDateTime.now()
            val batteryIntent = context.registerReceiver(null, IntentFilter(Intent.ACTION_BATTERY_CHANGED))
            val level = batteryIntent?.getIntExtra(BatteryManager.EXTRA_LEVEL, -1) ?: -1
            val scale = batteryIntent?.getIntExtra(BatteryManager.EXTRA_SCALE, -1) ?: -1
            battery = if (level >= 0 && scale > 0) level * 100 / scale else -1
            delay(15_000)
        }
    }

    BoxWithConstraints(Modifier.fillMaxSize()) {
        val areaW = maxWidth.value
        val areaH = maxHeight.value
        val workH = (areaH - DesktopRules.TOPBAR_DP - DesktopRules.TASKBAR_DP).coerceAtLeast(180f)
        val menuW = minOf(560f, areaW - 24f).coerceAtLeast(280f)
        val menuH = minOf(500f, workH - 12f).coerceAtLeast(220f)

        fun focus(id: Int) {
            activeId = id
            zOrder = (latestZ.value - id) + id
        }

        fun closeWindow(id: Int) {
            windows = latestWindows.value.filterNot { it.id == id }
            zOrder = latestZ.value - id
            webViews.remove(id)?.let { view ->
                runCatching { (view.parent as? android.view.ViewGroup)?.removeView(view); view.destroy() }
            }
            if (activeId == id) activeId = latestZ.value.lastOrNull { it != id && latestWindows.value.firstOrNull { w -> w.id == it && !w.minimized } != null }
        }

        fun openInternal(dest: ShellDestination) {
            startOpen = false
            val key = "internal:${dest.id}"
            val existing = latestWindows.value.firstOrNull { it.appId == key }
            if (existing != null) {
                windows = latestWindows.value.map { if (it.id == existing.id) it.copy(minimized = false) else it }
                focus(existing.id); return
            }
            val id = nextId; nextId += 1
            val bounds = DesktopRules.initialBounds(cascade, areaW, workH); cascade += 1
            windows = latestWindows.value + DesktopWindowState(id, key, dest.label, bounds.x, bounds.y, bounds.width, bounds.height)
            zOrder = latestZ.value + id
            activeId = id
        }

        fun dragWindow(id: Int, dx: Float, dy: Float) {
            windows = latestWindows.value.map { win ->
                if (win.id != id || win.maximized) win
                else DesktopRules.clampWindow(win.copy(x = win.x + dx, y = win.y + dy), areaW, workH)
            }
        }

        fun focusFromPointer(id: Int) {
            if (activeId != id) focus(id)
        }

        // Wallpaper and readability gradient.
        Image(painterResource(ShellWallpapers[wallpaper]), null, Modifier.fillMaxSize(), contentScale = ContentScale.Crop)
        Box(Modifier.fillMaxSize().background(Brush.verticalGradient(listOf(Color(0xAA08151A), Color(0x3308151A), Color(0xCC08151A)))))

        // Desktop shortcuts.
        Column(Modifier.align(Alignment.TopStart).padding(start = 14.dp, top = (DesktopRules.TOPBAR_DP + 12f).dp).width(196.dp)) {
            DesktopRules.desktopShortcuts.chunked(2).forEach { row ->
                Row(Modifier.fillMaxWidth()) {
                    row.forEach { dest ->
                        DesktopShortcut(dest) { openInternal(dest) }
                        Spacer(Modifier.width(8.dp))
                    }
                    if (row.size == 1) Spacer(Modifier.width(96.dp))
                }
            }
        }

        // Windows, back to front.
        zOrder.forEach { id ->
            val win = windows.firstOrNull { it.id == id } ?: return@forEach
            key(id) {
                val w = if (win.maximized) areaW else win.width
                val h = if (win.maximized) workH else win.height
                val x = if (win.maximized) 0f else win.x
                val y = if (win.maximized) 0f else win.y
                val boxModifier = if (win.minimized) Modifier.size(0.dp) else Modifier
                    .offset { IntOffset((x * density).roundToInt(), ((y + DesktopRules.TOPBAR_DP) * density).roundToInt()) }
                    .size(w.dp, h.dp)
                Box(
                    boxModifier
                        .clip(RoundedCornerShape(14.dp))
                        .background(Color(0xFF0F1F24))
                        .border(1.dp, if (id == activeId) accent.copy(alpha = .55f) else Color(0x33FFFFFF), RoundedCornerShape(14.dp))
                        .pointerInput(id) {
                            awaitEachGesture {
                                awaitFirstDown(requireUnconsumed = false)
                                focusFromPointer(id)
                            }
                        }
                ) {
                    Column(Modifier.fillMaxSize()) {
                        val dest = LauncherRules.destinations.firstOrNull { win.appId == "internal:${it.id}" }
                        Row(
                            Modifier.fillMaxWidth().height(38.dp).background(Color(0xFF1A2E35))
                                .pointerInput(id, w, h, areaW, workH) {
                                    detectDragGestures(onDragStart = { focus(id) }) { change, drag ->
                                        change.consume()
                                        dragWindow(id, drag.x / density, drag.y / density)
                                    }
                                }
                                .padding(start = 10.dp, end = 4.dp),
                            verticalAlignment = Alignment.CenterVertically
                        ) {
                            if (dest != null) DestinationIcon(dest, 22) else Box(Modifier.size(20.dp).clip(RoundedCornerShape(6.dp)).background(accent.copy(alpha = .5f)))
                            Spacer(Modifier.width(8.dp))
                            Text(win.title, color = DesktopInk, fontSize = 13.sp, fontWeight = FontWeight.Medium, maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f))
                            WindowButton("—") {
                                windows = latestWindows.value.map { if (it.id == id) it.copy(minimized = true) else it }
                                if (activeId == id) activeId = null
                            }
                            WindowButton(if (win.maximized) "❐" else "□") {
                                windows = latestWindows.value.map { if (it.id == id) it.copy(maximized = !it.maximized, minimized = false) else it }
                                focus(id)
                            }
                            WindowButton("✕", danger = true) { closeWindow(id) }
                        }
                        Box(Modifier.fillMaxWidth().weight(1f)) {
                            DesktopAppHost(win, webViews, displayId, wallpaper, onBrightness)
                        }
                    }
                }
            }
        }

        // Top bar.
        Row(
            Modifier.align(Alignment.TopCenter).fillMaxWidth().height(DesktopRules.TOPBAR_DP.dp)
                .background(Color(0xCC0B181D)).padding(horizontal = 16.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            Text("OğuzDows", color = DesktopInk, fontSize = 15.sp, fontWeight = FontWeight.Bold)
            Spacer(Modifier.width(5.dp))
            Text("Masaüstü", color = DesktopMuted, fontSize = 13.sp)
            Spacer(Modifier.width(14.dp))
            Row(Modifier.clip(RoundedCornerShape(20.dp)).background(DesktopGlassLight).padding(horizontal = 10.dp, vertical = 4.dp), verticalAlignment = Alignment.CenterVertically) {
                Box(Modifier.size(7.dp).clip(CircleShape).background(accent))
                Spacer(Modifier.width(6.dp))
                Text(displayLabel, color = DesktopInk, fontSize = 11.sp)
            }
            Spacer(Modifier.weight(1f))
            if (battery >= 0) {
                Text("Batarya %$battery", color = DesktopMuted, fontSize = 11.sp)
                Spacer(Modifier.width(12.dp))
            }
            Text(now.format(DateTimeFormatter.ofPattern("d MMMM, HH:mm", Locale("tr", "TR"))), color = DesktopInk, fontSize = 12.sp, fontWeight = FontWeight.Medium)
        }

        // Start menu.
        if (startOpen) {
            Column(
                Modifier.align(Alignment.BottomStart)
                    .padding(start = 12.dp, bottom = (DesktopRules.TASKBAR_DP + 8f).dp)
                    .width(menuW.dp).height(menuH.dp)
                    .clip(RoundedCornerShape(18.dp)).background(DesktopGlass)
                    .border(1.dp, Color(0x2EFFFFFF), RoundedCornerShape(18.dp)).padding(16.dp)
            ) {
                Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                    Column(Modifier.weight(1f)) {
                        Text("Uygulamalar", color = DesktopInk, fontSize = 17.sp, fontWeight = FontWeight.SemiBold)
                        Text("${LauncherRules.destinations.size} OğuzDows uygulaması · ${entries.size} kurulu uygulama", color = DesktopMuted, fontSize = 11.sp)
                    }
                    Box(Modifier.size(30.dp).clip(CircleShape).clickable { startOpen = false }.background(DesktopGlassLight), contentAlignment = Alignment.Center) {
                        Text("✕", color = DesktopInk, fontSize = 12.sp)
                    }
                }
                Spacer(Modifier.height(10.dp))
                OutlinedTextField(
                    value = query, onValueChange = { query = it.take(80) }, singleLine = true,
                    placeholder = { Text("Uygulama ara", color = DesktopMuted, fontSize = 13.sp) },
                    textStyle = androidx.compose.ui.text.TextStyle(color = DesktopInk, fontSize = 13.sp),
                    shape = RoundedCornerShape(12.dp),
                    colors = OutlinedTextFieldDefaults.colors(
                        focusedBorderColor = accent, unfocusedBorderColor = Color(0x33FFFFFF),
                        cursorColor = accent, focusedContainerColor = Color(0x1FFFFFFF), unfocusedContainerColor = Color(0x12FFFFFF),
                    ),
                    modifier = Modifier.fillMaxWidth().height(48.dp)
                )
                Spacer(Modifier.height(10.dp))
                val q = LauncherRules.normalize(query).trim()
                val builtins = LauncherRules.destinations.filter { q.isEmpty() || LauncherRules.normalize(it.label + " " + it.keywords).contains(q) }
                val installed = entries.filter { q.isEmpty() || LauncherRules.normalize(it.label + " " + it.packageName).contains(q) }
                Column(Modifier.fillMaxWidth().weight(1f).verticalScroll(rememberScrollState())) {
                    if (builtins.isNotEmpty()) {
                        Text("OĞUZDOWS", color = accent, fontSize = 10.sp, letterSpacing = 1.6.sp, fontWeight = FontWeight.Bold, modifier = Modifier.padding(vertical = 8.dp))
                        builtins.chunked(4).forEach { row ->
                            Row(Modifier.fillMaxWidth()) {
                                row.forEach { dest ->
                                    Column(Modifier.weight(1f).clip(RoundedCornerShape(12.dp)).clickable { openInternal(dest) }.padding(vertical = 8.dp), horizontalAlignment = Alignment.CenterHorizontally) {
                                        DestinationIcon(dest, 42)
                                        Spacer(Modifier.height(5.dp))
                                        Text(dest.label, color = DesktopInk, fontSize = 11.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
                                    }
                                }
                                repeat(4 - row.size) { Spacer(Modifier.weight(1f)) }
                            }
                        }
                    }
                    if (installed.isNotEmpty()) {
                        Text("KURULU UYGULAMALAR", color = accent, fontSize = 10.sp, letterSpacing = 1.6.sp, fontWeight = FontWeight.Bold, modifier = Modifier.padding(top = 10.dp, bottom = 6.dp))
                        installed.take(24).forEach { entry ->
                            Row(
                                Modifier.fillMaxWidth().clip(RoundedCornerShape(10.dp)).clickable {
                                    startOpen = false
                                    if (!DesktopHost.launchEntry(context, entry, displayId)) {
                                        android.widget.Toast.makeText(context, "Uygulama açılamadı. Kaldırılmış veya profil kapalı olabilir.", android.widget.Toast.LENGTH_SHORT).show()
                                    }
                                }.padding(horizontal = 6.dp, vertical = 5.dp),
                                verticalAlignment = Alignment.CenterVertically
                            ) {
                                InstalledIcon(entry, repository, 30)
                                Spacer(Modifier.width(10.dp))
                                Column(Modifier.weight(1f)) {
                                    Text(entry.label, color = DesktopInk, fontSize = 12.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
                                    Text(entry.packageName, color = DesktopMuted, fontSize = 9.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
                                }
                            }
                        }
                    }
                    if (builtins.isEmpty() && installed.isEmpty()) {
                        Text("Burada bir eşleşme yok. Başka bir ad deneyelim.", color = DesktopMuted, fontSize = 12.sp, modifier = Modifier.padding(vertical = 20.dp))
                    }
                }
            }
        }

        // Taskbar.
        Row(
            Modifier.align(Alignment.BottomCenter).fillMaxWidth().height(DesktopRules.TASKBAR_DP.dp)
                .background(Color(0xE60B181D)).border(1.dp, Color(0x22FFFFFF))
                .padding(horizontal = 10.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            Row(
                Modifier.clip(RoundedCornerShape(12.dp)).clickable { startOpen = !startOpen }
                    .background(if (startOpen) accent.copy(alpha = .38f) else DesktopGlassLight)
                    .padding(horizontal = 12.dp, vertical = 9.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                ShellGlyph("apps", Modifier.size(18.dp), tint = Color.White)
                Spacer(Modifier.width(7.dp))
                Text("Başlat", color = DesktopInk, fontSize = 13.sp, fontWeight = FontWeight.Medium)
            }
            Spacer(Modifier.width(10.dp))
            Row(Modifier.weight(1f).horizontalScroll(rememberScrollState()), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                zOrder.forEach { id ->
                    val win = windows.firstOrNull { it.id == id } ?: return@forEach
                    val selected = id == activeId && !win.minimized
                    val dest = LauncherRules.destinations.firstOrNull { win.appId == "internal:${it.id}" }
                    Row(
                        Modifier.height(40.dp).clip(RoundedCornerShape(10.dp))
                            .background(if (selected) accent.copy(alpha = .30f) else Color(0x14FFFFFF))
                            .clickable {
                                if (win.minimized || id != activeId) {
                                    windows = latestWindows.value.map { if (it.id == id) it.copy(minimized = false) else it }
                                    focus(id)
                                } else {
                                    windows = latestWindows.value.map { if (it.id == id) it.copy(minimized = true) else it }
                                    activeId = null
                                }
                            }.padding(start = 8.dp, end = 4.dp),
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        if (dest != null) DestinationIcon(dest, 20) else Box(Modifier.size(18.dp).clip(RoundedCornerShape(6.dp)).background(accent.copy(alpha = .5f)))
                        Spacer(Modifier.width(7.dp))
                        Text(win.title, color = DesktopInk, fontSize = 12.sp, maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.widthIn(max = 150.dp))
                        Spacer(Modifier.width(4.dp))
                        Box(Modifier.size(24.dp).clip(CircleShape).clickable { closeWindow(id) }, contentAlignment = Alignment.Center) {
                            Text("✕", color = DesktopMuted, fontSize = 10.sp)
                        }
                    }
                }
            }
            Spacer(Modifier.width(10.dp))
            Text(
                when {
                    windows.isEmpty() -> "Başlat’tan bir OğuzDows uygulaması aç"
                    windows.count { !it.minimized } == 1 -> "1 pencere açık"
                    else -> "${windows.count { !it.minimized }} pencere açık"
                },
                color = DesktopMuted, fontSize = 11.sp, maxLines = 1
            )
        }
    }
}

@Composable
private fun DesktopShortcut(dest: ShellDestination, onClick: () -> Unit) {
    Column(
        Modifier.width(94.dp).clip(RoundedCornerShape(14.dp)).clickable(onClick = onClick).padding(vertical = 8.dp),
        horizontalAlignment = Alignment.CenterHorizontally
    ) {
        DestinationIcon(dest, 48)
        Spacer(Modifier.height(6.dp))
        Text(dest.label, color = DesktopInk, fontSize = 12.sp, lineHeight = 15.sp, maxLines = 2,
            textAlign = TextAlign.Center, overflow = TextOverflow.Ellipsis, modifier = Modifier.padding(horizontal = 2.dp))
    }
}

@Composable
private fun WindowButton(label: String, danger: Boolean = false, onClick: () -> Unit) {
    Box(Modifier.size(34.dp, 28.dp).clip(RoundedCornerShape(8.dp)).clickable(onClick = onClick), contentAlignment = Alignment.Center) {
        Text(label, color = if (danger) DesktopDanger else DesktopMuted, fontSize = 13.sp)
    }
}

@Composable
private fun DesktopAppHost(
    win: DesktopWindowState,
    webViews: MutableMap<Int, WebView>,
    displayId: Int,
    wallpaper: Int,
    onBrightness: (Int) -> Unit,
) {
    val context = LocalContext.current
    val view = remember(win.id) {
        webViews.getOrPut(win.id) {
            DesktopWeb.create(context, win.appId.removePrefix("internal:"), displayId, wallpaper, onBrightness)
        }
    }
    AndroidView(factory = { view }, modifier = Modifier.fillMaxSize())
}
