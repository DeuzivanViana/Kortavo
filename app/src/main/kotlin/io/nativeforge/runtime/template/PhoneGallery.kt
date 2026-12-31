package io.nativeforge.runtime.template

import android.Manifest
import android.annotation.SuppressLint
import android.app.Activity
import android.content.ContentUris
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.ImageDecoder
import android.graphics.Paint
import android.graphics.Rect
import android.net.Uri
import android.os.Build
import android.provider.MediaStore
import android.provider.Settings
import android.util.Size
import java.io.File
import java.nio.ByteBuffer
import kotlin.math.max
import kotlin.math.min

/**
 * The videos and photos of the phone, for the window in which the program adds them. The program calls it from
 * platform/android_gallery.cpp; list, picture and convert on threads of its own.
 */
object PhoneGallery {
    private const val REQUEST = 7301 // far from the numbers SDL counts up for its own
    private const val MEMORY = "gallery"
    private const val KEY_ASKED = "asked"
    private const val LONGEST_SIDE = 4096
    private const val JPEG_QUALITY = 95

    private const val NONE = 0
    private const val SOME = 1
    private const val ALL = 2

    /** What [ask] asks for. The launcher leaves these alone: they are asked for where they are needed. */
    internal val permissions: Array<String> = when {
        Build.VERSION.SDK_INT >= Build.VERSION_CODES.UPSIDE_DOWN_CAKE -> arrayOf(
            Manifest.permission.READ_MEDIA_IMAGES,
            Manifest.permission.READ_MEDIA_VIDEO,
            Manifest.permission.READ_MEDIA_VISUAL_USER_SELECTED,
        )
        Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU -> arrayOf(
            Manifest.permission.READ_MEDIA_IMAGES,
            Manifest.permission.READ_MEDIA_VIDEO,
        )
        else -> arrayOf(Manifest.permission.READ_EXTERNAL_STORAGE)
    }

    /** 0: nothing may be seen, 1: some of it, 2: all. */
    @JvmStatic
    fun access(context: Context): Int {
        val granted = permissions.filter { context.checkSelfPermission(it) == PackageManager.PERMISSION_GRANTED }
        val whole = permissions.filter { !it.endsWith("USER_SELECTED") }
        return if (granted.containsAll(whole)) ALL else if (granted.isNotEmpty()) SOME else NONE
    }

    /** Shows the question of the system, or the settings of the app when the system would not ask any more. */
    @JvmStatic
    fun ask(activity: Activity) {
        activity.runOnUiThread {
            val memory = activity.getSharedPreferences(MEMORY, Context.MODE_PRIVATE)
            val isRefused = access(activity) == NONE && memory.getBoolean(KEY_ASKED, false) &&
                permissions.none(activity::shouldShowRequestPermissionRationale)
            if (isRefused) {
                val page = Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, Uri.fromParts("package", activity.packageName, null))
                runCatching { activity.startActivity(page) }
            } else {
                memory.edit().putBoolean(KEY_ASKED, true).apply()
                activity.requestPermissions(permissions, REQUEST)
            }
        }
    }

    /**
     * The newest first, as UTF-8: records that end with 0x1E, with fields between 0x1F. They are the address, "v" or "p",
     * the milliseconds of a video, the album and the name.
     */
    @SuppressLint("InlinedApi") // the columns are older than their names
    @JvmStatic
    fun list(context: Context): ByteArray {
        val files = MediaStore.Files.getContentUri("external")
        val type = MediaStore.Files.FileColumns.MEDIA_TYPE
        val columns = arrayOf(
            MediaStore.MediaColumns._ID,
            type,
            MediaStore.MediaColumns.DURATION,
            MediaStore.MediaColumns.BUCKET_DISPLAY_NAME,
            MediaStore.MediaColumns.DISPLAY_NAME,
        )
        val picture = MediaStore.Files.FileColumns.MEDIA_TYPE_IMAGE
        val video = MediaStore.Files.FileColumns.MEDIA_TYPE_VIDEO
        val newest = "${MediaStore.MediaColumns.DATE_ADDED} DESC, ${MediaStore.MediaColumns._ID} DESC"
        val out = StringBuilder()
        context.contentResolver.query(files, columns, "$type IN ($picture, $video)", null, newest)?.use { rows ->
            while (rows.moveToNext()) {
                val isVideo = rows.getInt(1) == video
                val shelf = if (isVideo) MediaStore.Video.Media.EXTERNAL_CONTENT_URI else MediaStore.Images.Media.EXTERNAL_CONTENT_URI
                out.append(ContentUris.withAppendedId(shelf, rows.getLong(0))).append('\u001F')
                    .append(if (isVideo) 'v' else 'p').append('\u001F')
                    .append(rows.getLong(2)).append('\u001F')
                    .append(plain(rows.getString(3))).append('\u001F')
                    .append(plain(rows.getString(4))).append('\u001E')
            }
        }
        return out.toString().toByteArray()
    }

    private fun plain(text: String?) = text.orEmpty().replace('\u001E', ' ').replace('\u001F', ' ')

    /** The middle of a video's or photo's small picture, [side] pixels wide and high, as RGBA. Null when it has none. */
    @JvmStatic
    fun picture(context: Context, address: String, side: Int): ByteArray? {
        val whole = thumbnail(context, Uri.parse(address), side) ?: return null
        val length = min(whole.width, whole.height)
        val left = (whole.width - length) / 2
        val top = (whole.height - length) / 2
        val square = Bitmap.createBitmap(side, side, Bitmap.Config.ARGB_8888)
        Canvas(square).drawBitmap(whole, Rect(left, top, left + length, top + length), Rect(0, 0, side, side), Paint(Paint.FILTER_BITMAP_FLAG))
        whole.recycle()
        val bytes = ByteArray(side * side * 4)
        square.copyPixelsToBuffer(ByteBuffer.wrap(bytes))
        square.recycle()
        return bytes
    }

    @Suppress("DEPRECATION")
    private fun thumbnail(context: Context, address: Uri, side: Int): Bitmap? {
        val resolver = context.contentResolver
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            // The short side shall not be less than what is shown.
            return resolver.loadThumbnail(address, Size(side * 2, side * 2), null)
        }
        val id = ContentUris.parseId(address)
        return if (address.toString().startsWith(MediaStore.Video.Media.EXTERNAL_CONTENT_URI.toString())) {
            MediaStore.Video.Thumbnails.getThumbnail(resolver, id, MediaStore.Video.Thumbnails.MINI_KIND, null)
        } else {
            MediaStore.Images.Thumbnails.getThumbnail(resolver, id, MediaStore.Images.Thumbnails.MINI_KIND, null)
        }
    }

    /** Writes a photo of a kind that only the phone can read, such as HEIC, to [path] as a JPEG. */
    @JvmStatic
    fun convert(context: Context, address: String, path: String): Boolean {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.P) return false
        val source = if (address.startsWith("content:")) {
            ImageDecoder.createSource(context.contentResolver, Uri.parse(address))
        } else {
            ImageDecoder.createSource(File(address))
        }
        val photo = ImageDecoder.decodeBitmap(source) { decoder, info, _ ->
            decoder.allocator = ImageDecoder.ALLOCATOR_SOFTWARE
            val longest = max(info.size.width, info.size.height)
            if (longest > LONGEST_SIDE) {
                decoder.setTargetSize(max(1, info.size.width * LONGEST_SIDE / longest), max(1, info.size.height * LONGEST_SIDE / longest))
            }
        }
        val written = File(path).outputStream().use { photo.compress(Bitmap.CompressFormat.JPEG, JPEG_QUALITY, it) }
        photo.recycle()
        return written
    }
}
