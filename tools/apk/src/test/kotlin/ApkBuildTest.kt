package io.github.deuzivanviana.kortavo.apk

import io.nativeforge.core.project.model.ExportSettings
import io.nativeforge.core.toolchain.Abi
import kotlin.test.Test
import kotlin.test.assertContains
import kotlin.test.assertEquals
import kotlin.test.assertFailsWith

class ApkBuildTest {
    private fun settings(vararg abis: String) = ExportSettings(appName = "Kortavo", packageId = "a.b", abis = abis.toList())

    @Test
    fun `builds for phones unless the project names ABIs`() {
        assertEquals(listOf(Abi.ARM64_V8A, Abi.ARMEABI_V7A), ApkBuild.abisOf(settings()))
        assertEquals(listOf(Abi.X86_64), ApkBuild.abisOf(settings("x86_64")))
    }

    @Test
    fun `refuses an unknown ABI`() {
        assertContains(assertFailsWith<IllegalArgumentException> { ApkBuild.abisOf(settings("mips")) }.message.orEmpty(), "mips")
    }
}
