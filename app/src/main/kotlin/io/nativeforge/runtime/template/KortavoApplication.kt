package io.nativeforge.runtime.template

import android.app.Activity
import android.app.Application
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.view.View
import android.view.ViewGroup.LayoutParams
import android.view.ViewGroup.LayoutParams.MATCH_PARENT
import io.nativeforge.feature.runner.SdlProgramActivity
import java.lang.ref.WeakReference

/**
 * Keeps the splash screen over the program until it has drawn. Its surface is black before that, whatever the window
 * behind it shows, and hands on what comes for it. The program's process has an instance of its own.
 */
class KortavoApplication : Application(), Application.ActivityLifecycleCallbacks {

    override fun onCreate() {
        super.onCreate()
        current = this
        registerActivityLifecycleCallbacks(this)
        SdlProgramActivity.onLaterIntent = SharedMedia::receive
    }

    override fun onActivityCreated(activity: Activity, savedInstanceState: Bundle?) {
        if (activity !is SdlProgramActivity) return
        shown = WeakReference(activity)
        // One that Android brings back has had its files before.
        if (savedInstanceState == null) SharedMedia.receive(activity.intent)
    }

    /** After onCreate, so that the splash lies over the content SDL has set. */
    override fun onActivityStarted(activity: Activity) {
        if (activity !is SdlProgramActivity) return
        isSeen = true
        WorkNotice.forgetEnded(this)
        SplashCover.show(activity)
    }

    override fun onActivityDestroyed(activity: Activity) {
        if (activity is SdlProgramActivity) SplashCover.forget()
    }

    override fun onActivityResumed(activity: Activity) = Unit
    override fun onActivityPaused(activity: Activity) = Unit
    override fun onActivityStopped(activity: Activity) {
        if (activity is SdlProgramActivity) isSeen = false
    }

    override fun onActivitySaveInstanceState(activity: Activity, outState: Bundle) = Unit

    companion object {
        /** Of this process. */
        @Volatile
        internal var current: KortavoApplication? = null
            private set

        /** Whether the program is on the screen. */
        internal var isSeen = false
            private set

        private var shown = WeakReference<Activity>(null)
        internal val program: Activity? get() = shown.get()
    }
}

object SplashCover {
    private const val FADE_MS = 160L
    private const val LONGEST_MS = 6000L

    private val main = Handler(Looper.getMainLooper())
    private var cover = WeakReference<View>(null)
    private var isDone = false

    internal fun show(activity: Activity) {
        if (isDone || cover.get() != null) return
        val view = View(activity).apply { setBackgroundResource(R.drawable.splash) }
        activity.addContentView(view, LayoutParams(MATCH_PARENT, MATCH_PARENT))
        cover = WeakReference(view)
        // A program that never draws has something to say, such as an error.
        main.postDelayed(::hide, LONGEST_MS)
    }

    internal fun forget() {
        cover.clear()
        isDone = false
    }

    /** Called by the program, from its own thread, after its first picture: see platform/splash.cpp. */
    @JvmStatic
    fun hide() {
        main.post {
            isDone = true
            val view = cover.get() ?: return@post
            cover.clear()
            // Nothing of the splash shall be seen when the window changes its size.
            (view.context as? Activity)?.window?.setBackgroundDrawableResource(android.R.color.black)
            view.animate().alpha(0f).setDuration(FADE_MS).withEndAction { (view.parent as? android.view.ViewGroup)?.removeView(view) }
        }
    }
}
