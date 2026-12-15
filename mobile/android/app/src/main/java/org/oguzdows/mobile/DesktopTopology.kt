package org.oguzdows.mobile

import android.content.Context
import android.hardware.display.DisplayManager
import android.media.AudioManager
import android.view.Display

/**
 * Discovers the displays and signals that Samsung DeX / AOSP desktop mode use, with public APIs only:
 * - DeX desktop display category ("com.samsung.android.hardware.display.category.DESKTOP")
 * - Presentation displays (HDMI, USB-C DP, Miracast / Wi-Fi Display)
 * - Any other public, non-private, powered-on secondary display
 * - HDMI / ARC / eARC audio output, which also reports a cable connection when video is mirrored
 */
object DesktopTopology {
    const val DEX_DISPLAY_CATEGORY = "com.samsung.android.hardware.display.category.DESKTOP"

    fun externalDisplays(manager: DisplayManager): List<Display> {
        val found = LinkedHashMap<Int, Display>()
        fun add(display: Display?) {
            if (display != null && DesktopRules.publicSecondaryDisplay(display.displayId, display.flags, display.state)) {
                found.putIfAbsent(display.displayId, display)
            }
        }
        try { manager.getDisplays(DEX_DISPLAY_CATEGORY).forEach(::add) } catch (_: Exception) { }
        try { manager.getDisplays(DisplayManager.DISPLAY_CATEGORY_PRESENTATION).forEach(::add) } catch (_: Exception) { }
        try { manager.displays.forEach { display -> if (display.displayId != Display.DEFAULT_DISPLAY) add(display) } } catch (_: Exception) { }
        return found.values.sortedBy { it.displayId }
    }

    fun hdmiAudio(manager: AudioManager?): Boolean {
        if (manager == null) return false
        return try {
            manager.getDevices(AudioManager.GET_DEVICES_OUTPUTS).any { DesktopRules.hdmiAudio(it.type) }
        } catch (_: Exception) {
            false
        }
    }

    fun label(display: Display): String {
        val name = display.name ?: ""
        return when {
            DesktopRules.wirelessDisplay(name) -> "Kablosuz ekran"
            DesktopRules.cableDisplay(name) -> "HDMI / kablolu ekran"
            else -> "Harici ekran"
        }
    }

    /** Samsung DeX reports its desktop mode through Configuration and the "desktopmode" service. */
    fun isDexMode(context: Context): Boolean {
        try {
            val config = context.resources.configuration
            val cls = config.javaClass
            if (cls.getField("SEM_DESKTOP_MODE_ENABLED").getInt(cls) == cls.getField("semDesktopModeEnabled").getInt(config)) {
                return true
            }
        } catch (_: Exception) { }
        try {
            val manager = context.applicationContext.getSystemService("desktopmode") ?: return false
            val state = manager.javaClass.getDeclaredMethod("getDesktopModeState").invoke(manager) ?: return false
            val stateClass = state.javaClass
            val enabled = stateClass.getDeclaredMethod("getEnabled").invoke(state) as? Int ?: return false
            return enabled == stateClass.getDeclaredField("ENABLED").getInt(null)
        } catch (_: Exception) { }
        return false
    }
}
