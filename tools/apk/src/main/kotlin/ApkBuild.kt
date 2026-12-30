package io.github.deuzivanviana.kortavo.apk

import io.nativeforge.core.build.BuildExecutor
import io.nativeforge.core.build.BuildService
import io.nativeforge.core.build.model.BuildArtifact
import io.nativeforge.core.build.model.BuildEvent
import io.nativeforge.core.build.system.BuildSystemRegistry
import io.nativeforge.core.common.Outcome
import io.nativeforge.core.common.process.JvmProcessRunner
import io.nativeforge.core.export.AbiBinaries
import io.nativeforge.core.export.ApkExporter
import io.nativeforge.core.export.ExportRequest
import io.nativeforge.core.export.RuntimeLibraries
import io.nativeforge.core.export.license.LicenseCatalog
import io.nativeforge.core.export.signing.ApksigSigningEngine
import io.nativeforge.core.export.signing.SigningKey
import io.nativeforge.core.packages.PackageManager
import io.nativeforge.core.packages.install.InstalledPackageDatabase
import io.nativeforge.core.packages.source.JsonIndexSource
import io.nativeforge.core.project.ProjectJson
import io.nativeforge.core.project.model.BuildType
import io.nativeforge.core.project.model.ExportSettings
import io.nativeforge.core.project.model.Project
import io.nativeforge.core.project.model.ProjectConfig
import io.nativeforge.core.toolchain.Abi
import io.nativeforge.core.toolchain.ToolchainLayout
import io.nativeforge.core.usecases.BuildProjectUseCase
import io.nativeforge.core.usecases.ExportAppUseCase
import io.nativeforge.core.usecases.ExportLicenses
import io.nativeforge.core.usecases.ManagedProjectPackages
import io.nativeforge.core.usecases.ProjectPackages
import io.nativeforge.core.usecases.asBuildEvents
import java.io.File

/** The files of a NativeForge checkout that an export needs. */
class NativeForgeFiles(root: File) {
    val libraries = File(root, "app/bundled-packages")
    val licenses = File(root, "app/src/main/assets/legal")
    val template = File(root, "runtime-template/build/outputs/apk/release/runtime-template-release-unsigned.apk")
}

/** Makes the APK of a project the way NativeForge's Export does (see [ExportAppUseCase]), for several ABIs at once. */
class ApkBuild(
    private val nativeforge: NativeForgeFiles,
    private val ndk: File,
    private val tools: HostTools,
    /** Where libraries are unpacked, programs built and the APK written. */
    private val output: File,
    private val log: (String) -> Unit,
) {
    suspend fun run(projectRoot: File, signingKey: SigningKey): File {
        val config = ProjectJson.decodeFromString(ProjectConfig.serializer(), File(projectRoot, ProjectConfig.FILE_NAME).readText())
        val settings = config.export
        // NativeForge draws it with Android's own classes, which are not here.
        require(settings.iconPath == null) { "An icon of the project's own is not supported here yet" }

        val project = Project(projectRoot, config)
        var licenses = ""
        val binaries = abisOf(settings).map { abi ->
            val packages = packagesFor(abi)
            val program = compile(project.copy(buildRoot = File(output, "program/${abi.androidName}")), abi, packages)
            licenses = licenseNotices(project, packages)
            AbiBinaries(abi, program.file, program.runtimeLibraries)
        }
        binaries.forEach(::requireLargePages)
        return pack(project, binaries, licenses, signingKey)
    }

    private suspend fun packagesFor(abi: Abi): ProjectPackages {
        val folder = File(output, "libraries/${abi.androidName}")
        val files = BundledLibraries(nativeforge.libraries)
        val manager = PackageManager(
            sources = listOf(JsonIndexSource(files, BundledLibraries.INDEX, id = SOURCE)),
            http = files,
            layout = ToolchainLayout(folder).also { it.ensureDirectories() },
            database = InstalledPackageDatabase(File(folder, "installed.json")),
            abi = abi,
        )
        manager.loadInstalled()
        return ManagedProjectPackages(manager, SOURCE)
    }

    private suspend fun compile(project: Project, abi: Abi, packages: ProjectPackages): BuildArtifact {
        log("Building for ${abi.androidName}")
        val service = BuildService(BuildSystemRegistry.default(), BuildExecutor(JvmProcessRunner()))
        val build = BuildProjectUseCase(packages, NdkToolchain(ndk, abi, tools), isTrusted = { true }, service::build)
        var artifact: BuildArtifact? = null
        build.build(project, if (project.config.export.releaseBuild) BuildType.RELEASE else BuildType.DEBUG).asBuildEvents().collect { event ->
            when (event) {
                is BuildEvent.Output -> log(event.line)
                is BuildEvent.Finished -> artifact = event.result.takeIf { it.success }?.artifact
                else -> Unit
            }
        }
        return checkNotNull(artifact) { "The build for ${abi.androidName} failed" }
    }

    private fun licenseNotices(project: Project, packages: ProjectPackages): String {
        val catalog = LicenseCatalog.parse(File(nativeforge.licenses, "components.json").readText()) {
            File(nativeforge.licenses, "texts/$it").readText()
        }
        return ExportLicenses({ catalog }, packages).forApp(project, project.config.export.appName)
    }

    /** Phones with memory pages of 16 KB only load libraries aligned to them. */
    private fun requireLargePages(binaries: AbiBinaries) {
        if (!binaries.abi.is64Bit) return
        val unready = RuntimeLibraries.notReadyFor16Kb(binaries.program, binaries.runtimeLibraries)
        check(unready.isEmpty()) { "Not ready for pages of 16 KB: ${unready.joinToString()}" }
    }

    private fun pack(project: Project, binaries: List<AbiBinaries>, licenses: String, signingKey: SigningKey): File {
        val settings = project.config.export.copy(format = ExportSettings.Format.APK)
        val request = ExportRequest(
            templateApk = nativeforge.template,
            outputApk = File(output, "apk/${ExportAppUseCase.outputFileName(settings)}"),
            settings = settings,
            binaries = binaries,
            runtime = project.config.runtime,
            arguments = project.config.runArguments,
            signingKey = signingKey,
            assetsDirectory = File(project.root, ApkExporter.BUNDLED_ASSETS_DIR).takeIf { settings.bundleAssets && it.isDirectory },
            licenseNotices = licenses,
        )
        return when (val result = ApkExporter(ApksigSigningEngine()).export(request)) {
            is Outcome.Success -> result.value
            is Outcome.Failure -> error(result.error.message)
        }
    }

    companion object {
        private const val SOURCE = "nativeforge-bundled"

        /** What phones have. x86_64 is for emulators. */
        private val PHONES = listOf(Abi.ARM64_V8A, Abi.ARMEABI_V7A)

        /** The ABIs [settings] name, or those of phones when they name none. */
        fun abisOf(settings: ExportSettings): List<Abi> =
            settings.abis.map { requireNotNull(Abi.fromAndroidName(it)) { "'$it' is not an ABI of Android" } }.ifEmpty { PHONES }
    }
}
