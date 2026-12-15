package org.oguzdows.mobile

/** Pure desktop-mode rules: display eligibility, window bounds and bounded app list. */
data class DesktopWindowState(
    val id: Int, val appId: String, val title: String,
    val x: Float, val y: Float, val width: Float, val height: Float,
    val minimized: Boolean = false, val maximized: Boolean = false,
)

object DesktopRules {
    const val TOPBAR_DP = 40f
    const val TASKBAR_DP = 60f
    const val MIN_WINDOW_W = 320f
    const val MIN_WINDOW_H = 240f
    const val EDGE_DP = 12f

    // Stable public Display constants (DEFAULT_DISPLAY=0, STATE_OFF=1, FLAG_PRIVATE=4,
    // FLAG_PRESENTATION=32); kept as literals so JVM unit tests do not depend on stub fields.
    private const val DEFAULT_DISPLAY = 0
    private const val FLAG_PRESENTATION = 32
    private const val FLAG_PRIVATE = 4
    private const val STATE_OFF = 1

    /** Public presentation display: HDMI, USB-C DP, Wi-Fi Display. */
    fun externalDisplay(displayId: Int, flags: Int, state: Int): Boolean {
        if (displayId == DEFAULT_DISPLAY) return false
        if (flags and FLAG_PRIVATE != 0) return false
        if (state == STATE_OFF) return false
        return flags and FLAG_PRESENTATION != 0
    }

    /** Any public secondary display, including Samsung DeX desktop displays without the presentation flag. */
    fun publicSecondaryDisplay(displayId: Int, flags: Int, state: Int): Boolean {
        if (displayId == DEFAULT_DISPLAY) return false
        if (flags and FLAG_PRIVATE != 0) return false
        if (state == STATE_OFF) return false
        return true
    }

    // AudioDeviceInfo.TYPE_HDMI=9, TYPE_HDMI_ARC=10, TYPE_HDMI_EARC=29 (public values).
    private const val HDMI_AUDIO = 9
    private const val HDMI_ARC_AUDIO = 10
    private const val HDMI_EARC_AUDIO = 29

    /** HDMI audio output also disappears when the cable is unplugged on mirror-only devices. */
    fun hdmiAudio(type: Int): Boolean = type == HDMI_AUDIO || type == HDMI_ARC_AUDIO || type == HDMI_EARC_AUDIO

    /** Wi-Fi Display / Miracast produces display type 3 (TYPE_WIFI); its name also carries a wireless hint. */
    fun wirelessDisplay(type: Int, name: String): Boolean = type == 3 || wirelessDisplay(name)

    fun wirelessDisplay(name: String): Boolean {
        val n = name.lowercase()
        return listOf("wifi", "wi-fi", "wireless", "miracast", "kablosuz", "cast").any(n::contains)
    }

    fun cableDisplay(name: String): Boolean {
        val n = name.lowercase()
        return listOf("hdmi", "displayport", "usb", "dp-", "dock").any(n::contains)
    }

    /** Window chrome stays inside the desktop work area (top bar and taskbar excluded). */
    fun clampWindow(window: DesktopWindowState, areaW: Float, areaH: Float): DesktopWindowState {
        val maxW = maxOf(MIN_WINDOW_W, areaW - EDGE_DP * 2)
        val maxH = maxOf(MIN_WINDOW_H, areaH - EDGE_DP * 2)
        val width = window.width.coerceIn(MIN_WINDOW_W, maxW)
        val height = window.height.coerceIn(MIN_WINDOW_H, maxH)
        val x = window.x.coerceIn(EDGE_DP, maxOf(EDGE_DP, areaW - width - EDGE_DP))
        val y = window.y.coerceIn(0f, maxOf(0f, areaH - height))
        return window.copy(x = x, y = y, width = width, height = height)
    }

    /** Cascade placement for the n-th window inside the desktop work area. */
    fun initialBounds(index: Int, areaW: Float, areaH: Float): DesktopWindowState {
        val width = (areaW * 0.72f).coerceIn(MIN_WINDOW_W, maxOf(MIN_WINDOW_W, areaW - EDGE_DP * 2)).coerceAtMost(1280f)
        val height = (areaH * 0.82f).coerceIn(MIN_WINDOW_H, maxOf(MIN_WINDOW_H, areaH - EDGE_DP * 2))
        val step = (index.coerceIn(0, 6)) * 28f
        val x = ((areaW - width) / 2f + step - 84f).coerceAtLeast(EDGE_DP)
        val y = ((areaH - height) / 2f + step - 42f).coerceAtLeast(EDGE_DP)
        return clampWindow(DesktopWindowState(0, "", "", x, y, width, height), areaW, areaH)
    }

    val webRoutes = listOf(
        "home", "phone", "messages", "contacts", "calendar", "clock", "media", "browser",
        "gallery", "calculator", "notes", "tasks", "workbench", "news", "culture", "files",
        "google", "monitor", "settings", "rifki", "store", "apps", "search",
    )

    fun route(value: String?): String = if (value != null && value in webRoutes) value else "home"

    val desktopShortcuts: List<ShellDestination> get() = LauncherRules.destinations.take(10)
}
