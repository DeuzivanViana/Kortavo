package io.nativeforge.runtime.template

import android.app.Activity
import android.app.ActivityManager
import android.content.ClipData
import android.content.ContentResolver
import android.content.Context
import android.content.Intent
import android.net.Uri
import android.provider.OpenableColumns
import android.webkit.MimeTypeMap
import io.nativeforge.feature.runner.SdlProgramActivity

/**
 * Videos and photos other apps share with this one. [LauncherActivity] gets them in the app's main process and sends them
 * on with the intent for the program, which has a process of its own and asks for them with [take].
 */
object SharedMedia {
    private const val EXTRA_SHARED = "io.nativeforge.runtime.SHARED"

    /** For the program only: nothing outside of the app shall tell it to read the app's own files. */
    private const val SCHEME = ContentResolver.SCHEME_CONTENT

    private val waiting = ArrayList<Uri>()

    // ---------------------------------------------------------------- in the main process

    /** Whether [intent] brings something. */
    fun isIn(intent: Intent?): Boolean = filesOf(intent).isNotEmpty()

    /** Puts what [from] brings into [to], with the right to read it. */
    fun handOn(from: Intent?, to: Intent) {
        val files = filesOf(from)
        if (files.isEmpty()) return
        val clip = ClipData.newRawUri(null, files.first())
        files.drop(1).forEach { clip.addItem(ClipData.Item(it)) }
        to.clipData = clip
        to.putExtra(EXTRA_SHARED, true)
        to.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
    }

    /** Gives it to the program that runs already. False when none does. */
    fun handToRunning(activity: Activity): Boolean {
        val manager = activity.getSystemService(Context.ACTIVITY_SERVICE) as ActivityManager
        val runs = runCatching {
            manager.appTasks.any { task ->
                val info = task.taskInfo
                info.baseActivity?.className == SdlProgramActivity::class.java.name || info.topActivity?.className == SdlProgramActivity::class.java.name
            }
        }.getOrDefault(false)
        if (!runs) return false
        val intent = Intent(activity, SdlProgramActivity::class.java)
            .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_SINGLE_TOP or Intent.FLAG_ACTIVITY_CLEAR_TOP)
        handOn(activity.intent, intent)
        return runCatching { activity.startActivity(intent) }.isSuccess
    }

    @Suppress("DEPRECATION")
    private fun filesOf(intent: Intent?): List<Uri> {
        if (intent?.action != Intent.ACTION_SEND && intent?.action != Intent.ACTION_SEND_MULTIPLE) return emptyList()
        // Another app may have put anything there.
        val files: List<Uri> = runCatching {
            val clip = intent.clipData
            val inClip: List<Uri> = if (clip == null) emptyList() else (0 until clip.itemCount).mapNotNull { clip.getItemAt(it).uri }
            inClip.ifEmpty {
                if (intent.action == Intent.ACTION_SEND) listOfNotNull(intent.getParcelableExtra<Uri>(Intent.EXTRA_STREAM))
                else intent.getParcelableArrayListExtra<Uri>(Intent.EXTRA_STREAM).orEmpty().filterNotNull()
            }
        }.getOrDefault(emptyList())
        return files.filter { it.scheme == SCHEME }.distinct()
    }

    // ---------------------------------------------------------------- in the process of the program

    /** Keeps what the program was started with, or got later. */
    fun receive(intent: Intent?) {
        if (intent == null || !intent.getBooleanExtra(EXTRA_SHARED, false)) return
        // Brought back from the recent apps, the program gets the same intent again.
        if (intent.flags and Intent.FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY != 0) return
        val clip = intent.clipData ?: return
        val files = (0 until clip.itemCount).mapNotNull { clip.getItemAt(it).uri }
        synchronized(waiting) { waiting.addAll(files) }
    }

    /** Called by the program, from its own thread: an address and a name for each file, or null. See platform/android_phone.cpp. */
    @JvmStatic
    fun take(): Array<ByteArray>? {
        val files = synchronized(waiting) { waiting.toList().also { waiting.clear() } }
        if (files.isEmpty()) return null
        val resolver = KortavoApplication.current?.contentResolver ?: return null
        return files.flatMap { listOf(it.toString().toByteArray(), nameOf(resolver, it).toByteArray()) }.toTypedArray()
    }

    /** Called by the program, which chose [address] itself: what the file is called. Null when nobody knows. */
    @JvmStatic
    fun name(address: ByteArray): ByteArray? {
        val resolver = KortavoApplication.current?.contentResolver ?: return null
        return nameOf(resolver, Uri.parse(String(address))).toByteArray()
    }

    private fun nameOf(resolver: ContentResolver, file: Uri): String {
        val shown = runCatching {
            resolver.query(file, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { if (it.moveToFirst()) it.getString(0) else null }
        }.getOrNull()
        val name = shown?.takeIf { it.isNotBlank() } ?: "Clip"
        if ('.' in name) return name
        val type = runCatching { MimeTypeMap.getSingleton().getExtensionFromMimeType(resolver.getType(file)) }.getOrNull()
        return if (type == null) name else "$name.$type"
    }
}
