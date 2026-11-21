<#
.SYNOPSIS
  Builds a self-contained Windows release archive: dist\e2c-<version>-windows-x64.zip.

.DESCRIPTION
  Windows counterpart of scripts/release.sh. Configures and builds Release, installs into a
  staging directory, runs windeployqt to copy the Qt DLLs, plugins and Qt WebEngine runtime
  next to e2c.exe, copies the MSVC runtime DLLs there too, then zips the result. The archive
  runs on a machine with no Qt, Visual Studio or VC++ redistributable installed.

.EXAMPLE
  .\scripts\release.ps1
  .\scripts\release.ps1 -Clean -Prefix C:\Qt\6.10.3\msvc2022_64
#>
[CmdletBinding()]
param(
  # Override the release build directory (default: build\release).
  [string]$BuildDir = 'build\release',
  # Override the output directory for release artifacts (default: dist).
  [string]$DistDir = 'dist',
  # CMAKE_PREFIX_PATH for Qt discovery, e.g. C:\Qt\6.10.3\msvc2022_64.
  [string]$Prefix = '',
  # Parallel build jobs. Defaults to the number of logical processors.
  [int]$Jobs = 0,
  # Remove the release build directory before building.
  [switch]$Clean,
  # Don't bootstrap the pinned repo-local gRPC toolchain. Implied when CI is set.
  [switch]$NoGrpcSetup,
  # Use the gRPC + protobuf install at this prefix instead of the repo-local toolchain (see
  # build.ps1). Implies -NoGrpcSetup; the DLLs in its bin directory are bundled with the app.
  [string]$GrpcRoot = ''
)

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\lib\common.ps1"

$rootDir = Get-E2CRootDir
$BuildDir = Resolve-E2CPath $BuildDir
$DistDir = Resolve-E2CPath $DistDir
$stageRoot = Join-Path $DistDir 'stage'
if ($Jobs -le 0) { $Jobs = Get-E2CJobCount }

$projectLine = Select-String -Path (Join-Path $rootDir 'CMakeLists.txt') `
  -Pattern '^project\(([A-Za-z0-9_]+) VERSION ([^ ]+) ' | Select-Object -First 1
if (-not $projectLine) { throw 'Unable to determine project name/version from CMakeLists.txt' }
$appName = $projectLine.Matches[0].Groups[1].Value
$appVersion = $projectLine.Matches[0].Groups[2].Value

$packageName = "$appName-$appVersion-windows-x64"
$installDir = Join-Path $stageRoot $packageName
$archivePath = Join-Path $DistDir "$packageName.zip"

if ($Prefix -eq '') { $Prefix = $env:CMAKE_PREFIX_PATH }
if ([string]::IsNullOrWhiteSpace($Prefix)) { $Prefix = Find-E2CQtPrefix }
if ([string]::IsNullOrWhiteSpace($Prefix)) {
  throw 'Qt 6 was not found. Pass -Prefix <qt-kit-dir> (e.g. C:\Qt\6.10.3\msvc2022_64).'
}
# A trailing backslash would escape the closing quote 5.1 adds around paths with spaces.
$Prefix = $Prefix.TrimEnd('\')
$qtBin = Get-E2CQtBinDir $Prefix
if ($qtBin -eq '') { throw "No Qt 6 bin directory (Qt6Core.dll) found under $Prefix" }

Enter-E2CVsDevEnvironment
Assert-E2CBuildTools

if ($GrpcRoot -ne '') { $GrpcRoot = (Resolve-E2CPath $GrpcRoot).TrimEnd('\') }
if ($GrpcRoot -eq '' -and -not $NoGrpcSetup -and [string]::IsNullOrEmpty($env:CI)) {
  & "$PSScriptRoot\setup-grpc.ps1" -BuildType Release -Jobs $Jobs
  if ($LASTEXITCODE -ne 0) { throw 'setup-grpc.ps1 failed' }
}

if ($Clean -and (Test-Path $BuildDir)) { Remove-Item -LiteralPath $BuildDir -Recurse -Force }
if (Test-Path $installDir) { Remove-Item -LiteralPath $installDir -Recurse -Force }
New-Item -ItemType Directory -Force -Path $DistDir, $stageRoot | Out-Null

Reset-E2CStaleCMakeCache $BuildDir

$configureArgs = @()
if ($GrpcRoot -ne '') { $configureArgs += "-DE2C_GRPC_ROOT=$GrpcRoot" }

Write-Host "Configuring Release build in $BuildDir"
Invoke-E2CNative cmake (@(
  '-S', $rootDir,
  '-B', $BuildDir,
  '-G', 'Ninja',
  # Ninja takes the first compiler on PATH; CI runners also carry MinGW gcc, so be explicit.
  '-DCMAKE_C_COMPILER=cl',
  '-DCMAKE_CXX_COMPILER=cl',
  '-DCMAKE_BUILD_TYPE=Release',
  "-DCMAKE_PREFIX_PATH=$Prefix"
) + $configureArgs)

Write-Host "Building release artifact with $Jobs job(s)"
Invoke-E2CNative cmake @('--build', $BuildDir, '--parallel', "$Jobs")

Write-Host "Installing into $installDir"
Invoke-E2CNative cmake @('--install', $BuildDir, '--prefix', $installDir)

$exePath = Join-Path $installDir "bin\$appName.exe"
if (-not (Test-Path $exePath)) { throw "Installed executable not found at $exePath" }

Write-Host 'Bundling the Qt runtime with windeployqt'
$windeployqt = Join-Path $qtBin 'windeployqt.exe'
# For a release build, windeployqt's --compiler-runtime only copies the vc_redist.x64.exe
# installer, so the app still wouldn't start on a machine without the VC++ runtime installed.
# Skip it and deploy the runtime DLLs app-locally instead (below).
Invoke-E2CNative $windeployqt @('--release', '--no-compiler-runtime', '--no-translations',
  $exePath)

# App-local copy of the MSVC runtime (msvcp140, vcruntime140, ...) from the redist folder of the
# toolset that built the app, plus OpenMP (vcomp140), which whisper.cpp's CPU backend loads.
# QtWebEngineProcess.exe sits in the same directory, so it finds them too.
if ([string]::IsNullOrWhiteSpace($env:VCToolsRedistDir)) {
  throw 'VCToolsRedistDir is not set; cannot bundle the MSVC runtime DLLs'
}
$redistArchDir = Join-Path $env:VCToolsRedistDir 'x64'
$runtimeDirs = @(Get-ChildItem -Path $redistArchDir -Directory -ErrorAction SilentlyContinue |
    Where-Object { $_.Name -match '^Microsoft\.VC\d+\.(CRT|OpenMP)$' })
$exeDir = Split-Path -Parent $exePath
foreach ($runtimeDir in $runtimeDirs) {
  Copy-Item -Path (Join-Path $runtimeDir.FullName '*.dll') -Destination $exeDir -Force
}
foreach ($requiredDll in @('msvcp140.dll', 'vcruntime140.dll', 'vcruntime140_1.dll')) {
  if (-not (Test-Path (Join-Path $exeDir $requiredDll))) {
    throw "MSVC runtime DLL $requiredDll not found under $redistArchDir"
  }
}
Write-Host "Bundled the MSVC runtime from $redistArchDir"

# The repo-local toolchain is static, but a -GrpcRoot install may be a DLL build (conda-forge's
# is), so ship its DLLs too.
if ($GrpcRoot -ne '') {
  $grpcBin = Join-Path $GrpcRoot 'bin'
  if (Test-Path (Join-Path $grpcBin '*.dll')) {
    Copy-Item -Path (Join-Path $grpcBin '*.dll') -Destination $exeDir -Force
    Write-Host "Bundled the gRPC DLLs from $grpcBin"
  }
}

if (Test-Path $archivePath) { Remove-Item -LiteralPath $archivePath -Force }
# Windows' own tar.exe (bsdtar, part of Windows 10 1803+) writes standard zips with forward-slash
# entry names and is far faster than Compress-Archive on a Qt WebEngine-sized tree. Call it by
# path: a GNU tar from Git or MSYS earlier on PATH would write a tarball named .zip instead.
$tar = Join-Path $env:SystemRoot 'System32\tar.exe'
Invoke-E2CNative $tar @('-a', '-c', '-f', $archivePath, '-C', $stageRoot, $packageName)

Write-Host "Release archive created: $archivePath"
