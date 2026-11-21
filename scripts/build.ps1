<#
.SYNOPSIS
  Configures, builds and tests E2C on Windows (MSVC + Ninja), then launches the app.

.DESCRIPTION
  Windows counterpart of scripts/build.sh, with the same defaults: a Debug build in
  build\debug, the test suite run afterwards, and the app launched at the end.

  It loads the Visual Studio C++ environment by itself, so it works from a plain PowerShell
  prompt. Qt is taken from -Prefix, then CMAKE_PREFIX_PATH, then QT_ROOT_DIR, then the newest
  C:\Qt\6.x.y\msvc*_64 kit. The pinned gRPC toolchain is bootstrapped through setup-grpc.ps1
  unless -NoGrpcSetup or -GrpcRoot is given, or CI is set.

.EXAMPLE
  .\scripts\build.ps1 -NoRun              # configure + build + run tests (Debug), don't launch
  .\scripts\build.ps1                     # same, then launch the app
  .\scripts\build.ps1 -Release            # Release build
  .\scripts\build.ps1 -NoTests            # skip the test run
  .\scripts\build.ps1 -Prefix C:\Qt\6.10.3\msvc2022_64
#>
[CmdletBinding()]
param(
  # Configure a Release build (the default is Debug).
  [switch]$Release,
  # Configure a RelWithDebInfo build: optimised, with debugger symbols.
  [switch]$RelWithDebInfo,
  # Override the build directory (default: build\<buildtype>).
  [string]$BuildDir = '',
  # CMAKE_PREFIX_PATH for Qt discovery, e.g. C:\Qt\6.10.3\msvc2022_64.
  [string]$Prefix = '',
  # Parallel build jobs. Defaults to the number of logical processors.
  [int]$Jobs = 0,
  # Build without running the test suite.
  [switch]$NoTests,
  # Build without launching the app.
  [switch]$NoRun,
  # Don't bootstrap the pinned repo-local gRPC toolchain; use whatever gRPC CMake finds.
  # Implied when CI is set.
  [switch]$NoGrpcSetup,
  # Use the gRPC + protobuf install at this prefix (it must hold lib\cmake\grpc) instead of the
  # repo-local toolchain, e.g. a conda-forge environment's Library directory as CI does. Implies
  # -NoGrpcSetup; its bin directory goes on PATH for the tests and the app, for a DLL build.
  [string]$GrpcRoot = ''
)

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\lib\common.ps1"

$rootDir = Get-E2CRootDir

$buildType = 'Debug'
if ($Release -and $RelWithDebInfo) { throw 'Pass only one of -Release and -RelWithDebInfo' }
if ($Release) { $buildType = 'Release' }
if ($RelWithDebInfo) { $buildType = 'RelWithDebInfo' }

if ($BuildDir -eq '') { $BuildDir = Join-Path 'build' $buildType.ToLowerInvariant() }
$BuildDir = Resolve-E2CPath $BuildDir
if ($Jobs -le 0) { $Jobs = Get-E2CJobCount }

$projectLine = Select-String -Path (Join-Path $rootDir 'CMakeLists.txt') `
  -Pattern '^project\(([A-Za-z0-9_]+) VERSION ' | Select-Object -First 1
if (-not $projectLine) { throw 'Unable to determine project name from CMakeLists.txt' }
$appName = $projectLine.Matches[0].Groups[1].Value

if ($Prefix -eq '') { $Prefix = $env:CMAKE_PREFIX_PATH }
if ([string]::IsNullOrWhiteSpace($Prefix)) { $Prefix = Find-E2CQtPrefix }
if ([string]::IsNullOrWhiteSpace($Prefix)) {
  throw ('Qt 6 was not found. Run .\scripts\setup-windows.ps1 once to install it along with ' +
    'everything else the build needs, or install the Qt 6 MSVC 64-bit kit with the Qt ' +
    'Positioning, WebChannel, WebEngine, gRPC and Multimedia modules yourself and pass ' +
    '-Prefix <qt-kit-dir> (e.g. C:\Qt\6.10.3\msvc2022_64). See README.md, "Build on Windows".')
}
# A trailing backslash (tab completion adds one) would escape the closing quote that 5.1 adds
# around an argument containing spaces.
$Prefix = $Prefix.TrimEnd('\')

Enter-E2CVsDevEnvironment
Assert-E2CBuildTools

# The pinned, statically linked gRPC toolchain keeps the app independent of any system gRPC.
# setup-grpc.ps1 is a no-op once the flavour this build needs is installed. CI passes -GrpcRoot
# with a prebuilt conda-forge gRPC instead, since compiling the toolchain there takes 2h+.
if ($GrpcRoot -ne '') { $GrpcRoot = (Resolve-E2CPath $GrpcRoot).TrimEnd('\') }
if ($GrpcRoot -eq '' -and -not $NoGrpcSetup -and [string]::IsNullOrEmpty($env:CI)) {
  $grpcFlavour = 'Release'
  if ($buildType -eq 'Debug') { $grpcFlavour = 'Debug' }
  & "$PSScriptRoot\setup-grpc.ps1" -BuildType $grpcFlavour -Jobs $Jobs
  if ($LASTEXITCODE -ne 0) { throw 'setup-grpc.ps1 failed' }
}

Reset-E2CStaleCMakeCache $BuildDir

$configureArgs = @()
if ($GrpcRoot -ne '') { $configureArgs += "-DE2C_GRPC_ROOT=$GrpcRoot" }

Write-Host "Configuring $buildType build in $BuildDir"
Invoke-E2CNative cmake (@(
  '-S', $rootDir,
  '-B', $BuildDir,
  '-G', 'Ninja',
  # Ninja takes the first compiler on PATH; CI runners also carry MinGW gcc, so be explicit.
  '-DCMAKE_C_COMPILER=cl',
  '-DCMAKE_CXX_COMPILER=cl',
  "-DCMAKE_BUILD_TYPE=$buildType",
  "-DCMAKE_PREFIX_PATH=$Prefix"
) + $configureArgs)

Write-Host "Building with $Jobs job(s)"
Invoke-E2CNative cmake @('--build', $BuildDir, '--parallel', "$Jobs")

# Tests and the app load the Qt DLLs from the kit (and gRPC's from -GrpcRoot, when it is a DLL
# build), so put those bin directories first on PATH.
if ($GrpcRoot -ne '') { $env:PATH = "$GrpcRoot\bin;$env:PATH" }
$qtBin = Get-E2CQtBinDir $Prefix
if ($qtBin -ne '') { $env:PATH = "$qtBin;$env:PATH" }

if (-not $NoTests) {
  Write-Host 'Running tests'
  Invoke-E2CNative ctest @('-C', $buildType, '--test-dir', $BuildDir, '--output-on-failure')
}

# Editor tooling reads compile_commands.json from the repo root. Copy it, because creating a
# symlink needs Developer Mode or an elevated prompt on Windows.
$compileCommands = Join-Path $BuildDir 'compile_commands.json'
if (Test-Path $compileCommands) {
  Copy-Item $compileCommands (Join-Path $rootDir 'compile_commands.json') -Force
}

$appPath = Join-Path $BuildDir "$appName.exe"
if (-not (Test-Path $appPath)) { throw "Unable to locate built app at $appPath" }
Write-Host "Build ready: $appPath"

if (-not $NoRun) {
  Write-Host "Launching $appPath"
  Start-Process -FilePath $appPath -WorkingDirectory $BuildDir
}
