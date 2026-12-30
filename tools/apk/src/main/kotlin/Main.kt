package io.github.deuzivanviana.kortavo.apk

import kotlinx.coroutines.runBlocking
import java.io.File

/** Arguments: the project, the checkout of NativeForge, and the folder to write to. The rest comes from the environment. */
fun main(args: Array<String>) {
    val (project, nativeforge, output) = args.map(::File)
    val environment = System.getenv()
    val ndk = requireNotNull(environment["ANDROID_NDK_HOME"]) { "Set ANDROID_NDK_HOME to the folder of the NDK" }

    val key = SigningKeys.from(environment) ?: SigningKeys.temporary().also {
        println("No signing key was given: this APK cannot update an app that is already installed.")
    }
    val build = ApkBuild(NativeForgeFiles(nativeforge), File(ndk), HostTools(environment["PATH"].orEmpty()), output, ::println)
    val apk = runBlocking { build.run(project, key) }
    println("APK: $apk")
    println("Signed by: ${key.sha256Fingerprint}")
}
