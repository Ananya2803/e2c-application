<#
.SYNOPSIS
  Builds the repo-local whisper.cpp library on Windows (MSVC), and optionally downloads models.

.DESCRIPTION
  Windows counterpart of scripts/setup-whisper.sh. whisper.cpp is optional: without it the app
  still builds with speech-to-text disabled (typed voice commands keep working).

  Acceleration is CUDA when the CUDA toolkit (nvcc) is on PATH, otherwise CPU (OpenMP).

  Like gRPC, the library is built per C++ runtime flavour: -BuildType Release installs into
  .deps\whisper, -BuildType Debug into .deps\whisper-debug. Use the flavour that matches the app
  build (Debug for scripts\build.ps1's default, Release for -Release or -RelWithDebInfo).

.EXAMPLE
  .\scripts\setup-whisper.ps1 -BuildType Debug
  .\scripts\setup-whisper.ps1 -Model large-v3-turbo-q5_0
#>
[CmdletBinding()]
param(
  # whisper.cpp git tag to install locally.
  [string]$Version = 'v1.8.2',
  # C++ runtime flavour to build; must match the app build (Debug vs. everything else).
  [ValidateSet('Debug', 'Release')][string]$BuildType = 'Release',
  # Download the GGML model <name> (e.g. large-v3-turbo-q5_0, small.en) into
  # .deps\whisper-models\. Can be combined with the build.
  [string]$Model = '',
  # Install prefix. Defaults to .deps\whisper (Release) or .deps\whisper-debug (Debug).
  [string]$InstallDir = '',
  # Clone destination for the whisper.cpp source checkout, shared by both flavours.
  [string]$SourceDir = '.deps\src\whisper',
  # CMake build directory. Defaults to .deps\build\whisper or .deps\build\whisper-debug.
  [string]$BuildDir = '',
  # Parallel build jobs. Defaults to the number of logical processors.
  [int]$Jobs = 0,
  # Remove the source, build and install trees before rebuilding.
  [switch]$Clean,
  # Remove the source, build and install trees and exit.
  [switch]$Remove
)

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\lib\common.ps1"

$suffix = Get-E2CDepsSuffix $BuildType
if ($InstallDir -eq '') { $InstallDir = ".deps\whisper$suffix" }
if ($BuildDir -eq '') { $BuildDir = ".deps\build\whisper$suffix" }
$InstallDir = Resolve-E2CPath $InstallDir
$SourceDir = Resolve-E2CPath $SourceDir
$BuildDir = Resolve-E2CPath $BuildDir
$modelsDir = Resolve-E2CPath '.deps\whisper-models'
if ($Jobs -le 0) { $Jobs = Get-E2CJobCount }

$versionFile = Join-Path $InstallDir '.whisper-version'

function Test-WhisperInstalled {
  $configs = @(Get-ChildItem -Path $InstallDir -Filter 'whisper-config.cmake' -Recurse `
      -ErrorAction SilentlyContinue)
  return ($configs.Count -gt 0) -and (Test-Path $versionFile) -and
    ((Get-Content $versionFile -TotalCount 1) -eq $Version)
}

function Get-WhisperModel([string]$Name) {
  $modelFile = "ggml-$Name.bin"
  $modelPath = Join-Path $modelsDir $modelFile
  if (Test-Path $modelPath) {
    Write-Host "Model already present: $modelPath"
    return
  }

  New-Item -ItemType Directory -Force -Path $modelsDir | Out-Null
  $url = "https://huggingface.co/ggerganov/whisper.cpp/resolve/main/$modelFile"
  Write-Host "Downloading $modelFile from Hugging Face"
  # curl.exe ships with Windows 10 1803+ and streams large files far faster than
  # Invoke-WebRequest does in Windows PowerShell 5.1.
  Invoke-E2CNative curl.exe @('-L', '--fail', '--progress-bar', '-o', "$modelPath.partial", $url)
  Move-Item -Force "$modelPath.partial" $modelPath
  Write-Host "Model ready: $modelPath"
}

if ($Clean -or $Remove) {
  Remove-E2CDepsPath $InstallDir 'install'
  Remove-E2CDepsPath $BuildDir 'build'
  if ($Remove) { Remove-E2CDepsPath $SourceDir 'source' }
}

if ($Remove) {
  Write-Host 'Removed local whisper.cpp from:'
  Write-Host "  $InstallDir"
  Write-Host "  $SourceDir"
  Write-Host "  $BuildDir"
  exit 0
}

if ($Model -ne '') { Get-WhisperModel $Model }

if (Test-WhisperInstalled) {
  Write-Host "Local whisper.cpp $Version ($BuildType) already available at $InstallDir"
  exit 0
}

Enter-E2CVsDevEnvironment
Assert-E2CBuildTools

Sync-E2CGitCheckout -Url 'https://github.com/ggml-org/whisper.cpp' -Tag $Version `
  -SourceDir $SourceDir

$acceleration = 'CPU (OpenMP)'
$platformArgs = @()
if (Test-E2CCommand 'nvcc') {
  $platformArgs += '-DGGML_CUDA=ON'
  $acceleration = 'CUDA'
}

New-Item -ItemType Directory -Force -Path $BuildDir, $InstallDir | Out-Null

Write-Host "Configuring local whisper.cpp $Version ($BuildType) in $BuildDir ($acceleration)"
$configureArgs = @(
  '-S', $SourceDir,
  '-B', $BuildDir,
  '-G', 'Ninja',
  # Ninja takes the first compiler on PATH; CI runners also carry MinGW gcc, so be explicit.
  '-DCMAKE_C_COMPILER=cl',
  '-DCMAKE_CXX_COMPILER=cl',
  "-DCMAKE_BUILD_TYPE=$BuildType",
  '-DCMAKE_POLICY_DEFAULT_CMP0091=NEW',
  '-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded$<$<CONFIG:Debug>:Debug>DLL',
  "-DCMAKE_INSTALL_PREFIX=$InstallDir",
  '-DBUILD_SHARED_LIBS=OFF',
  '-DWHISPER_BUILD_TESTS=OFF',
  '-DWHISPER_BUILD_EXAMPLES=OFF',
  '-DWHISPER_BUILD_SERVER=OFF'
) + $platformArgs
Invoke-E2CNative cmake $configureArgs

Write-Host "Building local whisper.cpp with $Jobs job(s)"
Invoke-E2CNative cmake @('--build', $BuildDir, '--parallel', "$Jobs", '--target', 'install')

# whisper-config.cmake's set_and_check requires bin\ to exist, but nothing installs there when
# the examples and server are disabled.
New-Item -ItemType Directory -Force -Path (Join-Path $InstallDir 'bin') | Out-Null

Set-Content -Path $versionFile -Value $Version -Encoding Ascii

Write-Host "Local whisper.cpp $Version ($BuildType) is ready in $InstallDir (acceleration: $acceleration)"
if ($Model -eq '') {
  Write-Host 'Tip: download the default speech model with:'
  Write-Host '  .\scripts\setup-whisper.ps1 -Model large-v3-turbo-q5_0'
}
