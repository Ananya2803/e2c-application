<#
.SYNOPSIS
  Builds the pinned, repo-local gRPC + protobuf toolchain on Windows (MSVC).

.DESCRIPTION
  Windows counterpart of scripts/setup-grpc.sh. gRPC and everything it depends on (protobuf,
  abseil, re2, c-ares, BoringSSL, zlib) is built from gRPC's pinned submodules as static
  libraries, so the app doesn't depend on any system-installed copy of that stack.

  MSVC can't mix the debug and release C++ runtimes in one binary, so the toolchain is built per
  runtime flavour: -BuildType Release installs into .deps\grpc (used by Release, RelWithDebInfo and
  MinSizeRel app builds), -BuildType Debug into .deps\grpc-debug. scripts\build.ps1 runs this
  script for the flavour it needs. Re-running it is a no-op once that flavour is installed.

.EXAMPLE
  .\scripts\setup-grpc.ps1                    # Release flavour
  .\scripts\setup-grpc.ps1 -BuildType Debug   # Debug flavour
  .\scripts\setup-grpc.ps1 -Clean             # rebuild from scratch
  .\scripts\setup-grpc.ps1 -Remove            # delete the source, build and install trees
#>
[CmdletBinding()]
param(
  # gRPC git tag to install locally.
  [string]$Version = 'v1.76.0',
  # C++ runtime flavour to build; must match the app build (Debug vs. everything else).
  [ValidateSet('Debug', 'Release')][string]$BuildType = 'Release',
  # Install prefix. Defaults to .deps\grpc (Release) or .deps\grpc-debug (Debug).
  [string]$InstallDir = '',
  # Clone destination for the gRPC source checkout, shared by both flavours.
  [string]$SourceDir = '.deps\src\grpc',
  # CMake build directory. Defaults to .deps\build\grpc or .deps\build\grpc-debug.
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
if ($InstallDir -eq '') { $InstallDir = ".deps\grpc$suffix" }
if ($BuildDir -eq '') { $BuildDir = ".deps\build\grpc$suffix" }
$InstallDir = Resolve-E2CPath $InstallDir
$SourceDir = Resolve-E2CPath $SourceDir
$BuildDir = Resolve-E2CPath $BuildDir
if ($Jobs -le 0) { $Jobs = Get-E2CJobCount }

$versionFile = Join-Path $InstallDir '.grpc-version'

function Test-GrpcInstalled {
  return (Test-Path (Join-Path $InstallDir 'lib\cmake\grpc\gRPCConfig.cmake')) -and
    (Test-Path (Join-Path $InstallDir 'bin\protoc.exe')) -and
    (Test-Path (Join-Path $InstallDir 'bin\grpc_cpp_plugin.exe')) -and
    (Test-Path $versionFile) -and
    ((Get-Content $versionFile -TotalCount 1) -eq $Version)
}

if ($Clean -or $Remove) {
  Remove-E2CDepsPath $InstallDir 'install'
  Remove-E2CDepsPath $BuildDir 'build'
  if ($Remove) { Remove-E2CDepsPath $SourceDir 'source' }
}

if ($Remove) {
  Write-Host 'Removed local gRPC toolchain from:'
  Write-Host "  $InstallDir"
  Write-Host "  $SourceDir"
  Write-Host "  $BuildDir"
  exit 0
}

if (Test-GrpcInstalled) {
  Write-Host "Local gRPC $Version ($BuildType) already available at $InstallDir"
  exit 0
}

Enter-E2CVsDevEnvironment
Assert-E2CBuildTools

Sync-E2CGitCheckout -Url 'https://github.com/grpc/grpc' -Tag $Version -SourceDir $SourceDir `
  -Recursive

New-Item -ItemType Directory -Force -Path $BuildDir, $InstallDir | Out-Null

Write-Host "Configuring local gRPC $Version ($BuildType) in $BuildDir"
# Same provider and plugin choices as setup-grpc.sh. The MSVC-specific additions:
#  - CMAKE_MSVC_RUNTIME_LIBRARY + protobuf_MSVC_STATIC_RUNTIME=OFF build everything against the
#    shared CRT (/MD, /MDd) like Qt; protobuf defaults to the static CRT (/MT) otherwise and the
#    app would fail to link.
#  - OPENSSL_NO_ASM builds BoringSSL's portable C code, so NASM isn't required.
$configureArgs = @(
  '-S', $SourceDir,
  '-B', $BuildDir,
  '-G', 'Ninja',
  # Ninja takes the first compiler on PATH; CI runners also carry MinGW gcc, so be explicit.
  '-DCMAKE_C_COMPILER=cl',
  '-DCMAKE_CXX_COMPILER=cl',
  "-DCMAKE_BUILD_TYPE=$BuildType",
  '-DCMAKE_CXX_STANDARD=17',
  '-DCMAKE_POLICY_VERSION_MINIMUM=3.5',
  '-DCMAKE_POLICY_DEFAULT_CMP0091=NEW',
  '-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded$<$<CONFIG:Debug>:Debug>DLL',
  "-DCMAKE_INSTALL_PREFIX=$InstallDir",
  '-DBUILD_SHARED_LIBS=OFF',
  '-Dprotobuf_MSVC_STATIC_RUNTIME=OFF',
  '-DOPENSSL_NO_ASM=ON',
  '-DgRPC_ABSL_PROVIDER=module',
  '-DgRPC_CARES_PROVIDER=module',
  '-DgRPC_PROTOBUF_PROVIDER=module',
  '-DgRPC_RE2_PROVIDER=module',
  '-DgRPC_SSL_PROVIDER=module',
  '-DgRPC_ZLIB_PROVIDER=module',
  '-DgRPC_INSTALL=ON',
  '-DgRPC_BUILD_CODEGEN=ON',
  '-DgRPC_BUILD_GRPC_CPP_PLUGIN=ON',
  '-DgRPC_BUILD_GRPC_CSHARP_PLUGIN=OFF',
  '-DgRPC_BUILD_GRPC_NODE_PLUGIN=OFF',
  '-DgRPC_BUILD_GRPC_OBJECTIVE_C_PLUGIN=OFF',
  '-DgRPC_BUILD_GRPC_PHP_PLUGIN=OFF',
  '-DgRPC_BUILD_GRPC_PYTHON_PLUGIN=OFF',
  '-DgRPC_BUILD_GRPC_RUBY_PLUGIN=OFF',
  '-DgRPC_BUILD_GRPCPP_OTEL_PLUGIN=OFF',
  '-DgRPC_BUILD_TESTS=OFF'
)
Invoke-E2CNative cmake $configureArgs

Write-Host "Building local gRPC with $Jobs job(s)"
Invoke-E2CNative cmake @('--build', $BuildDir, '--parallel', "$Jobs", '--target', 'install')

Set-Content -Path $versionFile -Value $Version -Encoding Ascii

Write-Host "Local gRPC $Version ($BuildType) is ready in $InstallDir"
