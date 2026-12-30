package io.github.deuzivanviana.kortavo.apk

import io.nativeforge.core.packages.net.HttpClient
import java.io.File
import java.io.FileNotFoundException

/** The libraries NativeForge carries, read from [folder] of its repository. Nothing comes from the network. */
class BundledLibraries(private val folder: File) : HttpClient {
    override suspend fun getBytes(url: String): ByteArray = file(url).readBytes()

    override suspend fun download(url: String, destination: File, onProgress: (Long, Long?) -> Unit) {
        val copy = file(url).copyTo(destination, overwrite = true)
        onProgress(copy.length(), copy.length())
    }

    private fun file(url: String): File {
        if (!url.startsWith(ADDRESS)) throw FileNotFoundException("$url is not a library of NativeForge")
        return File(folder, url.removePrefix(ADDRESS))
    }

    companion object {
        /** How the index names its files, as assets of the app. */
        private const val ADDRESS = "asset:packages/"
        const val INDEX = "${ADDRESS}index.json"
    }
}
