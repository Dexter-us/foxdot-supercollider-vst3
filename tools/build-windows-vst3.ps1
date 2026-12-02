param(
    [string]$BuildRoot,
    [int]$BuildJobs = 2,
    [switch]$UseCachedSuperColliderBuild,
    [switch]$SkipValidator
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest

if ([string]::IsNullOrWhiteSpace($BuildRoot)) {
    $BuildRoot = Join-Path $env:TEMP "Dexter-SuperCollider-VST3"
}

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$pluginSource = Join-Path $repoRoot "spikes/vst3-callback"
if (-not (Test-Path (Join-Path $pluginSource "CMakeLists.txt"))) {
    $pluginSource = $repoRoot
}

$scCommit = "ef5771bce3d1c9c780cafd58cf032ec4a3f36d10"
$vst3Tag = "v3.8.1_build_84"

$vswhere = Join-Path ([Environment]::GetFolderPath("ProgramFilesX86")) "Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) {
    throw "Visual Studio 2022 or 2026 Build Tools are required for the Windows build."
}
$vsVersion = (& $vswhere -latest -products "*" -property installationVersion).Trim()
if ($LASTEXITCODE -ne 0 -or $vsVersion -notmatch "^(?<major>\d+)\.") {
    throw "Could not determine the installed Visual Studio version from vswhere."
}
switch ([int]$Matches["major"]) {
    17 { $vsGenerator = "Visual Studio 17 2022" }
    18 { $vsGenerator = "Visual Studio 18 2026" }
    default { throw "Unsupported Visual Studio version $vsVersion; use Visual Studio 2022 or 2026." }
}
$scSource = Join-Path $BuildRoot "deps/supercollider"
$scBuild = Join-Path $BuildRoot "supercollider-build"
$vst3Sdk = Join-Path $BuildRoot "deps/vst3sdk"
$pythonRuntime = Join-Path $BuildRoot "deps/python-3.12-embed"
$pluginBuild = Join-Path $BuildRoot "plugin-build"

function Invoke-Checked {
    param(
        [Parameter(Mandatory = $true)][string]$Executable,
        [Parameter(Mandatory = $true)][string[]]$Arguments
    )

    Write-Host "`n> $Executable $($Arguments -join ' ')"
    & $Executable @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "$Executable failed with exit code $LASTEXITCODE"
    }
}

foreach ($tool in @("git", "cmake")) {
    if (-not (Get-Command $tool -ErrorAction SilentlyContinue)) {
        throw "Required command '$tool' was not found. Install Git, CMake, and Visual Studio 2022 or 2026 Build Tools."
    }
}

New-Item -ItemType Directory -Force -Path $BuildRoot | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $BuildRoot "deps") | Out-Null

$pythonVersion = "3.12.10"
$pythonArchive = Join-Path $BuildRoot "deps/python-3.12-embed-amd64.zip"
if (-not (Test-Path (Join-Path $pythonRuntime "python312.dll"))) {
    New-Item -ItemType Directory -Force -Path $pythonRuntime | Out-Null
    Invoke-WebRequest `
        -Uri "https://www.python.org/ftp/python/$pythonVersion/python-$pythonVersion-embed-amd64.zip" `
        -OutFile $pythonArchive
    Expand-Archive -Path $pythonArchive -DestinationPath $pythonRuntime -Force
}
if (-not (Test-Path (Join-Path $pythonRuntime "PYTHON-LICENSE.txt"))) {
    $packageLicense = Join-Path $pythonRuntime "LICENSE.txt"
    if (Test-Path $packageLicense) {
        Copy-Item $packageLicense (Join-Path $pythonRuntime "PYTHON-LICENSE.txt")
    }
    else {
        Invoke-WebRequest `
            -Uri "https://raw.githubusercontent.com/python/cpython/v$pythonVersion/LICENSE" `
            -OutFile (Join-Path $pythonRuntime "PYTHON-LICENSE.txt")
    }
}
if (-not (Test-Path (Join-Path $pythonRuntime "python312._pth"))) {
    throw "The CPython embeddable distribution is missing python312._pth."
}
if (-not (Test-Path (Join-Path $pythonRuntime "python312.zip"))) {
    throw "The CPython embeddable distribution is missing python312.zip."
}
if (-not (Test-Path (Join-Path $pythonRuntime "python312.dll"))) {
    throw "The CPython embeddable distribution is missing python312.dll."
}
if (-not (Test-Path (Join-Path $pythonRuntime "python3.dll"))) {
    throw "The CPython embeddable distribution is missing python3.dll."
}
if (-not (Test-Path (Join-Path $pythonRuntime "vcruntime140.dll"))) {
    throw "The CPython embeddable distribution is missing vcruntime140.dll."
}
$pythonExe = Join-Path $pythonRuntime "python.exe"
if (-not (Test-Path $pythonExe)) {
    throw "The CPython embeddable distribution is missing python.exe."
}
Write-Host "Prepared bundled CPython $pythonVersion runtime."

& $pythonExe -c "import sys, time, traceback; assert sys.version_info[:2] == (3, 12)"
if ($LASTEXITCODE -ne 0) {
    throw "The bundled CPython runtime did not pass its startup smoke test."
}
$patternApiTest = Join-Path $repoRoot "tools/test-pattern-api.py"
if (-not (Test-Path $patternApiTest)) {
    throw "The pattern API smoke test is missing: $patternApiTest"
}
Invoke-Checked $pythonExe @($patternApiTest, (Join-Path $pluginSource 'python_runtime.cpp'), (Join-Path $pluginSource 'Portable'))

if (-not (Test-Path (Join-Path $scSource ".git"))) {
    if (Test-Path $scSource) {
        throw "The SuperCollider source path exists but is not a Git checkout: $scSource"
    }
    Invoke-Checked "git" @(
        "clone", "--recurse-submodules",
        "https://github.com/supercollider/supercollider.git", $scSource
    )
}
Invoke-Checked "git" @("-C", $scSource, "checkout", "--detach", $scCommit)
Invoke-Checked "git" @("-C", $scSource, "submodule", "update", "--init", "--recursive")

$scLangCmake = Join-Path $scSource "lang/CMakeLists.txt"
if (-not (Test-Path $scLangCmake)) {
    throw "The pinned SuperCollider language CMake file is missing: $scLangCmake"
}
$scLangCmakeText = [System.IO.File]::ReadAllText($scLangCmake)
$scLineEnding = if ($scLangCmakeText.Contains("`r`n")) { "`r`n" } else { "`n" }
$unsupportedInstallOptions = '            COMMENT "Looking for libraries..."' +
    $scLineEnding + '            VERBATIM'
$installOptionsIndex = $scLangCmakeText.IndexOf(
    $unsupportedInstallOptions, [System.StringComparison]::Ordinal)
if ($installOptionsIndex -lt 0 -or
    $scLangCmakeText.IndexOf(
        $unsupportedInstallOptions,
        $installOptionsIndex + $unsupportedInstallOptions.Length,
        [System.StringComparison]::Ordinal) -ge 0) {
    throw "The pinned SuperCollider install(CODE) block changed; refusing an unverified build-only patch."
}
$scLangCmakeText = $scLangCmakeText.Remove(
    $installOptionsIndex, $unsupportedInstallOptions.Length)
[System.IO.File]::WriteAllText(
    $scLangCmake,
    $scLangCmakeText,
    [System.Text.UTF8Encoding]::new($false))
Write-Host "Applied build-only CMake compatibility patch: removed unsupported COMMENT/VERBATIM options from SuperCollider install(CODE)."

if (-not (Test-Path (Join-Path $vst3Sdk "CMakeLists.txt"))) {
    if (Test-Path $vst3Sdk) {
        throw "The VST3 SDK path exists but is not a checkout: $vst3Sdk"
    }
    Invoke-Checked "git" @(
        "clone", "--recurse-submodules", "--branch", $vst3Tag,
        "https://github.com/steinbergmedia/vst3sdk.git", $vst3Sdk
    )
}
Invoke-Checked "git" @("-C", $vst3Sdk, "checkout", "--detach", $vst3Tag)
Invoke-Checked "git" @("-C", $vst3Sdk, "submodule", "update", "--init", "--recursive")

$vcpkgRootWasSet = Test-Path Env:VCPKG_ROOT
$savedVcpkgRoot = $env:VCPKG_ROOT
Remove-Item Env:VCPKG_ROOT -ErrorAction SilentlyContinue
try {
    Invoke-Checked "cmake" @(
        "-S", $scSource,
        "-B", $scBuild,
        "-G", $vsGenerator,
        "-A", "x64",
        "-DCMAKE_POSITION_INDEPENDENT_CODE=ON",
        "-DSC_QT=OFF",
        "-DSC_IDE=OFF",
        "-DSC_DOC_RENDER=OFF",
        "-DNO_LIBSNDFILE=ON",
        "-DFFT_GREEN=ON",
        "-DLIBSCSYNTH=OFF",
        "-DSTATIC_PLUGINS=OFF",
        "-DSUPERNOVA=OFF",
        "-DSC_HIDAPI=OFF",
        "-DSC_ABLETON_LINK=OFF",
        "-DENABLE_TESTSUITE=OFF",
        "-DNO_X11=OFF",
        "-DAUDIOAPI=portaudio",
        "-DSYSTEM_PORTAUDIO=OFF"
    )
}
finally {
    if ($vcpkgRootWasSet) {
        $env:VCPKG_ROOT = $savedVcpkgRoot
    }
}

$requiredModules = @("BinaryOpUGens.scx", "ChaosUGens.scx", "DelayUGens.scx", "DemandUGens.scx", "DemoUGens.scx", "DynNoiseUGens.scx", "FilterUGens.scx", "GendynUGens.scx", "GrainUGens.scx", "IOUGens.scx", "LFUGens.scx", "MulAddUGens.scx", "NoiseUGens.scx", "OscUGens.scx", "PanUGens.scx", "PhysicalModelingUGens.scx", "ReverbUGens.scx", "TestUGens.scx", "TriggerUGens.scx", "UIUGens.scx", "UnaryOpUGens.scx", "UnpackFFTUGens.scx", "FFT_UGens.scx", "PV_ThirdParty.scx", "ML_UGens.scx")
if ($UseCachedSuperColliderBuild) {
    Write-Host "Using cached SuperCollider outputs; SuperCollider and UGen compilation is disabled for this VST-only build."
    $cachedLibraryChecks = @(
        @{
            Name = "libscsynth"
            Path = (Join-Path $scBuild "server/scsynth")
            Filter = "*scsynth*.lib"
        },
        @{
            Name = "TLSF"
            Path = (Join-Path $scBuild "external_libraries")
            Filter = "tlsf*.lib"
        },
        @{
            Name = "PortAudio"
            Path = (Join-Path $scBuild "external_libraries/portaudio/portaudio_submodule")
            Filter = "portaudio*.lib"
        }
    )
    $missingCachedLibraries = @(
        foreach ($check in $cachedLibraryChecks) {
            $library = Get-ChildItem -Path $check.Path -Filter $check.Filter -File -Recurse -ErrorAction SilentlyContinue |
                Select-Object -First 1
            if (-not $library) {
                $check.Name
            }
        }
    )
    if ($missingCachedLibraries.Count -gt 0) {
        throw "Cached SuperCollider build is incomplete; missing libraries: $($missingCachedLibraries -join ', '). No SuperCollider or UGen compilation was started."
    }
}
else {
    Write-Host "Building SuperCollider engine and bundled UGen modules."
    Invoke-Checked "cmake" @(
        "--build", $scBuild,
        "--config", "Release",
        "--target", "libscsynth", "BinaryOpUGens", "ChaosUGens", "DelayUGens", "DemandUGens", "DemoUGens", "DynNoiseUGens", "FilterUGens", "GendynUGens", "GrainUGens", "IOUGens", "LFUGens", "MulAddUGens", "NoiseUGens", "OscUGens", "PanUGens", "PhysicalModelingUGens", "ReverbUGens", "TestUGens", "TriggerUGens", "UIUGens", "UnaryOpUGens", "UnpackFFTUGens", "FFT_UGens", "PV_ThirdParty", "ML_UGens",
        "--", "/m:$BuildJobs"
    )
}

$moduleFiles = foreach ($module in $requiredModules) {
    $moduleCandidates = @(Get-ChildItem -Path $scBuild -Filter $module -File -Recurse)
    $releaseMatch = @($moduleCandidates | Where-Object { $_.FullName -match "[\\/]Release[\\/]" })
    if ($releaseMatch.Count -gt 0) {
        $match = $releaseMatch[0]
    }
    elseif ($moduleCandidates.Count -gt 0) {
        $match = $moduleCandidates[0]
    }
    else {
        throw "Could not find $module under the SuperCollider build directory: $scBuild"
    }
    $match
}

$moduleDirectories = @($moduleFiles | ForEach-Object { $_.DirectoryName } | Select-Object -Unique)
if ($moduleDirectories.Count -ne 1) {
    throw "The required UGen modules were built into different directories: $($moduleDirectories -join ', ')"
}
$ugenPluginPath = $moduleDirectories[0]

Invoke-Checked "cmake" @(
    "-S", $pluginSource,
    "-B", $pluginBuild,
    "-G", $vsGenerator,
    "-A", "x64",
    "-DVST3_SDK_ROOT=$vst3Sdk",
    "-DSC_SOURCE_DIR=$scSource",
    "-DSC_BUILD_DIR=$scBuild",
    "-DSC_UGEN_PLUGIN_PATH=$ugenPluginPath",
    "-DPYTHON_RUNTIME_DIR=$pythonRuntime",
    "-DSMTG_RUN_VST_VALIDATOR=OFF"
)
Invoke-Checked "cmake" @(
    "--build", $pluginBuild,
    "--config", "Release",
    "--target", "dexter_sc_tone", "validator",
    "--", "/m:$BuildJobs"
)

$bundle = Get-ChildItem -Path (Join-Path $pluginBuild "VST3") -Filter "dexter_sc_tone.vst3" -Directory -Recurse |
    Select-Object -First 1
if (-not $bundle) {
    throw "The VST3 bundle was not produced under $pluginBuild"
}

$portableDirectory = Join-Path $bundle.FullName "Portable"
New-Item -ItemType Directory -Force -Path $portableDirectory | Out-Null
$portableSource = Join-Path $pluginSource "Portable"
if (-not (Test-Path $portableSource)) {
    throw "Portable examples folder is missing: $portableSource"
}
Get-ChildItem -Path $portableSource -Force |
    Copy-Item -Destination $portableDirectory -Recurse -Force

$resourceRoot = Join-Path $bundle.FullName "Contents/Resources"
foreach ($module in $requiredModules) {
    if (-not (Test-Path (Join-Path $resourceRoot "SCPlugins/$module"))) {
        throw "The VST3 bundle is missing UGen module $module"
    }
}
foreach ($license in @("Licenses/COPYING", "Licenses/LICENSE.txt", "Licenses/Boost-1.0.txt", "Licenses/PYTHON-LICENSE.txt",
        "Licenses/FoxDot-CC-BY-SA-4.0.txt", "Licenses/FoxDot-ATTRIBUTION.txt",
        "Licenses/Scintilla-Lexilla-License.txt")) {
    if (-not (Test-Path (Join-Path $resourceRoot $license))) {
        throw "The VST3 bundle is missing license file $license"
    }
}
foreach ($pythonFile in @("Python/python312.dll", "Python/python3.dll", "Python/python312.zip",
        "Python/python312._pth", "Python/vcruntime140.dll")) {
    if (-not (Test-Path (Join-Path $resourceRoot $pythonFile))) {
        throw "The VST3 bundle is missing portable Python runtime file $pythonFile"
    }
}
if (-not (Test-Path (Join-Path $resourceRoot "Licenses/PYTHON-LICENSE.txt"))) {
    throw "The VST3 bundle is missing Python's license file"
}
if (-not (Test-Path (Join-Path $portableDirectory "README.txt"))) {
    throw "The VST3 bundle is missing its Portable scripts folder"
}
$portableUgenDirectory = Join-Path $portableDirectory "SCPlugins"
if (-not (Test-Path (Join-Path $portableUgenDirectory "README.txt"))) {
    throw "The VST3 bundle is missing its Portable UGen module folder and loader instructions"
}
$portableSynthDefDirectory = Join-Path $portableDirectory "SynthDefs"
foreach ($requiredSynthDefFile in @("README.txt", "CustomPluck.scd", "CustomPluck.scsyndef")) {
    if (-not (Test-Path (Join-Path $portableSynthDefDirectory $requiredSynthDefFile))) {
        throw "The VST3 bundle is missing Portable/SynthDefs/$requiredSynthDefFile"
    }
}
if (-not (Test-Path (Join-Path $portableDirectory "94-user-synthdef-loader.py"))) {
    throw "The VST3 bundle is missing Portable example 94 for the user SynthDef loader"
}
$bundledUgenCount = @(Get-ChildItem -Path (Join-Path $resourceRoot "SCPlugins") -Filter "*.scx" -File).Count
if ($bundledUgenCount -ne $requiredModules.Count) {
    throw "Expected $($requiredModules.Count) bundled UGen modules; found $bundledUgenCount."
}
$portableExamples = @(Get-ChildItem -Path $portableDirectory -Filter "*.py" -File)
if ($portableExamples.Count -lt 9) {
    throw "Expected at least nine packaged starter Python scripts in Portable; found $($portableExamples.Count)."
}

if ($SkipValidator) {
    Write-Host "Skipping VST3 validator execution; CI can run it as a separate bounded check."
}
else {
    $validator = Get-ChildItem -Path $pluginBuild -Filter "validator.exe" -File -Recurse |
        Select-Object -First 1
    if (-not $validator) {
        throw "The VST3 validator executable was not produced under $pluginBuild"
    }
    $validatorStdout = Join-Path $BuildRoot "validator.stdout.log"
    $validatorStderr = Join-Path $BuildRoot "validator.stderr.log"
    Remove-Item -Path $validatorStdout, $validatorStderr -Force -ErrorAction SilentlyContinue
    $validatorArgument = '"' + $bundle.FullName + '"'
    $validatorProcess = Start-Process `
        -FilePath $validator.FullName `
        -ArgumentList $validatorArgument `
        -WorkingDirectory $pluginBuild `
        -NoNewWindow `
        -RedirectStandardOutput $validatorStdout `
        -RedirectStandardError $validatorStderr `
        -PassThru
    $validatorTimeoutSeconds = 300
    if (-not $validatorProcess.WaitForExit($validatorTimeoutSeconds * 1000)) {
        Write-Host "VST3 validator exceeded the $validatorTimeoutSeconds-second limit; terminating it."
        Stop-Process -Id $validatorProcess.Id -Force -ErrorAction SilentlyContinue
        $validatorProcess.WaitForExit()
        if (Test-Path $validatorStdout) {
            Get-Content -Path $validatorStdout -Tail 80
        }
        if (Test-Path $validatorStderr) {
            Get-Content -Path $validatorStderr -Tail 80
        }
        throw "VST3 validator timed out after $validatorTimeoutSeconds seconds."
    }
    if (Test-Path $validatorStdout) {
        Get-Content -Path $validatorStdout
    }
    if (Test-Path $validatorStderr) {
        Get-Content -Path $validatorStderr
    }
    if ($validatorProcess.ExitCode -ne 0) {
        throw "VST3 validator failed with exit code $($validatorProcess.ExitCode)."
    }
}

Write-Host "`nWindows VST3 build completed successfully."
Write-Host "Bundle: $($bundle.FullName)"
