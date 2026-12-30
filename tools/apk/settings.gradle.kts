// The tool that makes Kortavo's APK outside of a phone, with NativeForge's own code. It needs a checkout of NativeForge,
// at the commit the workflow names (.github/workflows/apk.yml), beside this file or where -Pnativeforge says.
pluginManagement {
    val nativeforge = providers.gradleProperty("nativeforge").getOrElse("nativeforge")
    includeBuild("$nativeforge/build-logic")
    repositories {
        google()
        mavenCentral()
        gradlePluginPortal()
    }
}

val nativeforge = providers.gradleProperty("nativeforge").getOrElse("nativeforge")

dependencyResolutionManagement {
    repositories {
        google()
        mavenCentral()
    }
    versionCatalogs {
        create("libs") { from(files("$nativeforge/gradle/libs.versions.toml")) }
    }
}

rootProject.name = "kortavo-apk"

includeBuild(nativeforge) {
    name = "nativeforge"
    dependencySubstitution {
        substitute(module("nativeforge:usecases")).using(project(":core:usecases"))
    }
}
