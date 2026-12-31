package io.nativeforge.runtime.template

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.ServiceInfo
import android.os.Build
import android.os.Handler
import android.os.IBinder
import android.os.Looper
import io.nativeforge.feature.runner.SdlProgramActivity

/**
 * Keeps the program at work, such as on an export, while another app is on the screen: Android stops programs out of sight
 * that have no such service. The work itself is done by the program, in the same process.
 */
class WorkService : Service() {

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        val notice = WorkNotice.current()
        // Over before it began.
        if (notice == null) stopSelf()
        else runCatching {
            when {
                Build.VERSION.SDK_INT >= 35 -> startForeground(WorkNotice.WORKING, notice, ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PROCESSING)
                Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q -> startForeground(WorkNotice.WORKING, notice, ServiceInfo.FOREGROUND_SERVICE_TYPE_DATA_SYNC)
                else -> startForeground(WorkNotice.WORKING, notice)
            }
        }.onFailure { stopSelf() }  // the work goes on as long as Android lets it
        return START_NOT_STICKY
    }

    /** Android gives such work some hours a day. The program goes on while it is on the screen. */
    override fun onTimeout(startId: Int, fgsType: Int) = stopSelf()

    override fun onTaskRemoved(rootIntent: Intent?) = stopSelf()
}

/** What the program tells about its long work: a notification with a bar, and one that says how it ended. */
object WorkNotice {
    internal const val WORKING = 7001
    private const val ENDED = 7002
    private const val QUIET = "kortavo.work"
    private const val RESULTS = "kortavo.results"

    private val main = Handler(Looper.getMainLooper())

    // Only on the main thread.
    private var title = ""
    private var percent = 0
    private var isWorking = false

    /** Called by the program, from any thread: see platform/android_phone.cpp. */
    @JvmStatic
    fun show(title: ByteArray, percent: Int) {
        main.post {
            val context = KortavoApplication.current ?: return@post
            this.title = String(title)
            this.percent = percent.coerceIn(0, 100)
            if (isWorking) {
                manager(context).notify(WORKING, working(context))
                return@post
            }
            isWorking = true
            manager(context).cancel(ENDED)
            // Allowed as long as the program is on the screen, which it is when work begins.
            runCatching { context.startService(Intent(context, WorkService::class.java)) }
        }
    }

    /** The work is over. Its end is told only to who is not looking; without a [title] nothing is told. */
    @JvmStatic
    fun end(title: ByteArray, text: ByteArray) {
        main.post {
            val context = KortavoApplication.current ?: return@post
            isWorking = false
            context.stopService(Intent(context, WorkService::class.java))
            manager(context).cancel(WORKING)
            if (title.isEmpty() || KortavoApplication.isSeen) return@post
            val notice = builder(context, RESULTS).setContentTitle(String(title)).setContentText(String(text)).setAutoCancel(true)
            manager(context).notify(ENDED, notice.build())
        }
    }

    internal fun current(): Notification? = KortavoApplication.current?.takeIf { isWorking }?.let(::working)

    /** The user is back: the result is on the screen. */
    internal fun forgetEnded(context: Context) = manager(context).cancel(ENDED)

    private fun working(context: Context): Notification =
        builder(context, QUIET).setContentTitle(title).setContentText("$percent %").setProgress(100, percent, false).setOngoing(true).setOnlyAlertOnce(true).apply {
            // Otherwise Android waits some seconds, and who leaves at once sees nothing.
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) setForegroundServiceBehavior(Notification.FOREGROUND_SERVICE_IMMEDIATE)
        }.build()

    private fun builder(context: Context, channel: String): Notification.Builder {
        manager(context).createNotificationChannels(
            listOf(
                NotificationChannel(QUIET, "Work in progress", NotificationManager.IMPORTANCE_LOW),
                NotificationChannel(RESULTS, "Finished work", NotificationManager.IMPORTANCE_DEFAULT),
            ),
        )
        return Notification.Builder(context, channel).setSmallIcon(R.drawable.ic_notice).setContentIntent(wayBack(context))
    }

    /** To the program as it is, not through the launcher, which would start it anew. */
    private fun wayBack(context: Context): PendingIntent {
        // With what it was started with, in case Android has ended it meanwhile; but shared files come only once.
        val intent = KortavoApplication.program?.intent?.let(::Intent) ?: Intent()
        intent.setClass(context, SdlProgramActivity::class.java).setClipData(null)
        intent.flags = Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_SINGLE_TOP or Intent.FLAG_ACTIVITY_CLEAR_TOP
        return PendingIntent.getActivity(context, WORKING, intent, PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE)
    }

    private fun manager(context: Context) = context.getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
}
