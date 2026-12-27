package org.oguzdows.mobile

import android.app.Presentation
import android.content.Context
import android.graphics.Color
import android.graphics.drawable.ColorDrawable
import android.os.Bundle
import android.view.Display
import android.view.Window
import android.view.WindowManager
import androidx.compose.ui.platform.ComposeView
import androidx.compose.ui.platform.ViewCompositionStrategy
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleOwner
import androidx.lifecycle.LifecycleRegistry
import androidx.lifecycle.setViewTreeLifecycleOwner
import androidx.savedstate.SavedStateRegistry
import androidx.savedstate.SavedStateRegistryController
import androidx.savedstate.SavedStateRegistryOwner
import androidx.savedstate.setViewTreeSavedStateRegistryOwner

/** Secondary-display window (HDMI, USB-C DP, Wi-Fi Display) that hosts the Compose desktop. */
class DesktopPresentation(
    context: Context,
    display: Display,
    private val label: String,
    private val wallpaper: Int,
) : Presentation(context, display) {
    private val owner = DesktopLifecycleOwner()

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        requestWindowFeature(Window.FEATURE_NO_TITLE)
        window?.apply {
            setBackgroundDrawable(ColorDrawable(Color.BLACK))
            addFlags(
                WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON or
                    WindowManager.LayoutParams.FLAG_SHOW_WHEN_LOCKED or
                    WindowManager.LayoutParams.FLAG_TURN_SCREEN_ON
            )
        }
        setOnDismissListener { owner.destroy() }
        val view = ComposeView(context)
        view.setViewTreeLifecycleOwner(owner)
        view.setViewTreeSavedStateRegistryOwner(owner)
        view.setViewCompositionStrategy(ViewCompositionStrategy.DisposeOnDetachedFromWindow)
        view.setContent {
            DesktopScreen(display.displayId, label, wallpaper) { value ->
                window?.let { target ->
                    val attributes = target.attributes
                    attributes.screenBrightness = value / 100f
                    target.attributes = attributes
                }
            }
        }
        setContentView(view)
    }

    override fun onStart() { super.onStart(); owner.resume() }
    override fun onStop() { owner.pause(); super.onStop() }
}

private class DesktopLifecycleOwner : LifecycleOwner, SavedStateRegistryOwner {
    private val registry = LifecycleRegistry(this)
    private val controller = SavedStateRegistryController.create(this)
    private var restored = false
    override val lifecycle: Lifecycle get() = registry
    override val savedStateRegistry: SavedStateRegistry get() = controller.savedStateRegistry

    fun resume() {
        if (registry.currentState == Lifecycle.State.DESTROYED) return
        if (!restored) { controller.performRestore(null); restored = true }
        registry.currentState = Lifecycle.State.RESUMED
    }

    fun pause() { if (registry.currentState == Lifecycle.State.RESUMED) registry.currentState = Lifecycle.State.CREATED }

    fun destroy() {
        if (registry.currentState != Lifecycle.State.DESTROYED) {
            if (registry.currentState == Lifecycle.State.RESUMED) registry.currentState = Lifecycle.State.CREATED
            registry.currentState = Lifecycle.State.DESTROYED
        }
    }
}
