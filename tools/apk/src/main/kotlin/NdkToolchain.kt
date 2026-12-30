package io.github.deuzivanviana.kortavo.apk

import io.nativeforge.core.toolchain.Abi
import io.nativeforge.core.toolchain.ClangToolchain
import io.nativeforge.core.toolchain.Toolchain
import java.io.File

/** The build programs of the computer, found on [path] (the value of `PATH`). */
class HostTools(private val path: String) {
    val environment: Map<String, String> get() = mapOf("PATH" to path)

    /** Where [name] is; a file that does not exist when it is nowhere. */
    fun find(name: String): File =
        path.split(File.pathSeparatorChar).map { File(it, name) }.firstOrNull { it.canExecute() } ?: File(name)
}

/** The compiler of the Android NDK, in the place of Termux's, which NativeForge uses on a phone. */
class NdkToolchain(ndk: File, override val abi: Abi, private val tools: HostTools) : Toolchain {
    private val llvm = File(ndk, "toolchains/llvm/prebuilt/linux-x86_64")

    override val apiLevel: Int = ClangToolchain.DEFAULT_API_LEVEL
    override val cCompiler: File = File(llvm, "bin/clang")
    override val cxxCompiler: File = File(llvm, "bin/clang++")
    override val cmake: File = tools.find("cmake")
    override val ninja: File = tools.find("ninja")
    override val make: File = tools.find("make")
    override val shell: File = File("/bin/sh")

    override fun environment(): Map<String, String> = tools.environment

    override fun baseCompileFlags(): List<String> = listOf(target)

    /** The NDK aligns to 4 KB unless told; newer phones have pages of 16 KB. */
    override fun baseLinkFlags(): List<String> = listOf(target, "-fuse-ld=lld", "-Wl,-z,max-page-size=16384")

    override fun runtimeLibraries(): List<File> = listOf(File(llvm, "sysroot/usr/lib/$libraryFolder/libc++_shared.so"))

    override fun missingComponents(): List<String> =
        (listOf(cCompiler, cxxCompiler, cmake, ninja) + runtimeLibraries()).filterNot { it.isFile }.map { it.name }

    private val target get() = "--target=${abi.targetTriple}$apiLevel"

    /** The compiler calls 32-bit ARM armv7a, the folders of the NDK only arm. */
    private val libraryFolder get() = abi.targetTriple.replace("armv7a", "arm")
}
