plugins {
    alias(libs.plugins.kotlin.jvm)
    application
}

dependencies {
    implementation("nativeforge:usecases")
    testImplementation(libs.kotlin.test)
}

application { mainClass = "io.github.deuzivanviana.kortavo.apk.MainKt" }

val nativeforge = gradle.includedBuild("nativeforge")

tasks.run<JavaExec> {
    // The app every exported program lives in.
    dependsOn(nativeforge.task(":runtime-template:assembleRelease"))
    args(
        rootDir.resolve("../..").canonicalPath,
        nativeforge.projectDir.path,
        layout.buildDirectory.get().asFile.path,
    )
}
