package io.github.deuzivanviana.kortavo.apk

import kotlinx.coroutines.runBlocking
import java.io.FileNotFoundException
import kotlin.io.path.createTempDirectory
import kotlin.test.AfterTest
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFailsWith

class BundledLibrariesTest {
    private val folder = createTempDirectory().toFile()
    private val libraries = BundledLibraries(folder)

    @AfterTest
    fun cleanUp() {
        folder.deleteRecursively()
    }

    @Test
    fun `reads the index and the archives from the checkout`() = runBlocking {
        folder.resolve("index.json").writeText("{}")
        folder.resolve("arm").mkdir()
        folder.resolve("arm/sdl3.tar.xz").writeText("archive")
        val copy = folder.resolve("cache/sdl3")

        libraries.download("asset:packages/arm/sdl3.tar.xz", copy)

        assertEquals("{}", libraries.getBytes(BundledLibraries.INDEX).decodeToString())
        assertEquals("archive", copy.readText())
    }

    @Test
    fun `never goes to the network`() {
        assertFailsWith<FileNotFoundException> { runBlocking { libraries.getBytes("https://example.com/index.json") } }
    }
}
