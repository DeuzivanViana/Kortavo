package io.github.deuzivanviana.kortavo.apk

import io.nativeforge.core.toolchain.Abi
import java.io.File
import kotlin.test.Test
import kotlin.test.assertContains
import kotlin.test.assertEquals
import kotlin.test.assertTrue

class NdkToolchainTest {
    private fun toolchain(abi: Abi) = NdkToolchain(File("/ndk"), abi, HostTools("/nowhere"))

    @Test
    fun `compiles for the ABI at the level of Android that NativeForge uses`() {
        assertEquals(listOf("--target=aarch64-linux-android24"), toolchain(Abi.ARM64_V8A).baseCompileFlags())
        assertEquals(listOf("--target=armv7a-linux-androideabi24"), toolchain(Abi.ARMEABI_V7A).baseCompileFlags())
    }

    @Test
    fun `links for memory pages of 16 KB`() = assertContains(toolchain(Abi.ARM64_V8A).baseLinkFlags(), "-Wl,-z,max-page-size=16384")

    @Test
    fun `takes the C++ library from the folder of the ABI`() {
        fun folder(abi: Abi) = toolchain(abi).runtimeLibraries().single().parentFile.name
        assertEquals("aarch64-linux-android", folder(Abi.ARM64_V8A))
        assertEquals("arm-linux-androideabi", folder(Abi.ARMEABI_V7A))
    }

    @Test
    fun `names the programs that are missing`() =
        assertTrue(toolchain(Abi.ARM64_V8A).missingComponents().containsAll(listOf("clang", "clang++", "cmake", "ninja")))
}
