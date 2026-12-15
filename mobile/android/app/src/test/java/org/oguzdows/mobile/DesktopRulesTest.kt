package org.oguzdows.mobile

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class DesktopRulesTest {
    @Test fun onlyPublicSecondaryPresentationDisplaysHostTheDesktop() {
        // Default display, private displays and powered-off panels never receive the desktop.
        assertFalse(DesktopRules.externalDisplay(0, 32, 2))
        assertFalse(DesktopRules.externalDisplay(2, 32 or 4, 2))
        assertFalse(DesktopRules.externalDisplay(3, 32, 1))
        assertTrue(DesktopRules.externalDisplay(2, 32, 2))
        assertTrue(DesktopRules.externalDisplay(4, 32 or 1, 2))
        assertFalse(DesktopRules.externalDisplay(5, 0, 2))
    }

    @Test fun wirelessAndCableLabelsAreDistinct() {
        assertTrue(DesktopRules.wirelessDisplay(3, "HDMI Screen"))
        assertTrue(DesktopRules.wirelessDisplay(2, "Kablosuz Ekran"))
        assertTrue(DesktopRules.wirelessDisplay(2, "Living Room Miracast"))
        assertFalse(DesktopRules.wirelessDisplay(2, "HDMI Screen"))
        assertFalse(DesktopRules.wirelessDisplay(2, "DELL U2720Q"))
    }

    @Test fun windowsStayInsideTheWorkArea() {
        val areaW = 1280f
        val areaH = 660f
        val moved = DesktopRules.clampWindow(DesktopWindowState(1, "internal:workbench", "Atölye", 5000f, -300f, 900f, 100f), areaW, areaH)
        assertEquals(areaW - moved.width - DesktopRules.EDGE_DP, moved.x, 0.01f)
        assertEquals(0f, moved.y, 0.01f)
        assertEquals(DesktopRules.MIN_WINDOW_H, moved.height, 0.01f)
        assertTrue(moved.width <= areaW - DesktopRules.EDGE_DP * 2)
        val initial = DesktopRules.initialBounds(2, areaW, areaH)
        assertTrue(initial.width >= DesktopRules.MIN_WINDOW_W && initial.height >= DesktopRules.MIN_WINDOW_H)
        assertTrue(initial.x >= DesktopRules.EDGE_DP && initial.x + initial.width <= areaW - DesktopRules.EDGE_DP + 0.01f)
        assertTrue(initial.y >= 0f && initial.y <= areaH - initial.height + 0.01f)
    }

    @Test fun allTwentyOguzDowsAppsAndShortcutsExist() {
        assertEquals(20, LauncherRules.destinations.size)
        assertEquals(10, DesktopRules.desktopShortcuts.size)
        assertEquals("home", DesktopRules.route("bilinmeyen"))
        assertEquals("store", DesktopRules.route("store"))
        assertTrue(DesktopRules.webRoutes.containsAll(LauncherRules.destinations.map { it.id }))
    }
}
