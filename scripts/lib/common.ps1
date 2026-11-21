# Shared helpers for the Windows (PowerShell) build scripts. Mirrors scripts/lib/common.sh.
# Dot-source it from a script under scripts/:  . "$PSScriptRoot\lib\common.ps1"
#
# Written for Windows PowerShell 5.1 as well as PowerShell 7+, so it avoids newer syntax
# (ternaries, null-coalescing, pipeline chain operators). Keep this file ASCII-only: 5.1 reads
# BOM-less scripts in the ANSI code page.

Set-StrictMode -Version 3.0

# Inside a dot-sourced file $PSScriptRoot is that file's own directory (scripts\lib).
$script:E2CRootDir = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path

function Get-E2CRootDir {
  return $script:E2CRootDir
}

function Get-E2CJobCount {
  $count = [Environment]::ProcessorCount
  if ($count -lt 1) { return 4 }
  return $count
}

# Resolves <path> against the repo root when it is relative, and returns a full Windows path.
function Resolve-E2CPath([string]$Path) {
  if ([string]::IsNullOrWhiteSpace($Path)) { return '' }
  if (-not [System.IO.Path]::IsPathRooted($Path)) {
    $Path = Join-Path $script:E2CRootDir $Path
  }
  return [System.IO.Path]::GetFullPath($Path)
}

# Runs a native command and throws when it exits non-zero, since Windows PowerShell 5.1 has no
# equivalent of `set -e` for external programs. Success is judged by the exit code alone: when
# this script's stderr is redirected (a git hook started from an IDE, a log file), 5.1 turns
# every stderr line a tool prints (git progress, CMake warnings) into an error record, which
# ErrorActionPreference=Stop would make fatal even though the tool succeeded.
function Invoke-E2CNative {
  param(
    [Parameter(Mandatory = $true)][string]$FilePath,
    [string[]]$ArgumentList = @()
  )
  $previousPreference = $ErrorActionPreference
  $ErrorActionPreference = 'Continue'
  try {
    & $FilePath @ArgumentList
    $exitCode = $LASTEXITCODE
  } finally {
    $ErrorActionPreference = $previousPreference
  }
  if ($exitCode -ne 0) {
    throw "'$FilePath $($ArgumentList -join ' ')' failed with exit code $exitCode"
  }
}

function Test-E2CCommand([string]$Name) {
  return [bool](Get-Command $Name -ErrorAction SilentlyContinue)
}

# MSVC refuses to link objects built against the debug C++ runtime (/MDd, _ITERATOR_DEBUG_LEVEL=2)
# with ones built against the release runtime (/MD), so every C++ dependency we build ourselves
# (gRPC, whisper.cpp) gets one install tree per runtime flavour. Release, RelWithDebInfo and
# MinSizeRel all use the release runtime and share a tree. cmake/E2CGrpc.cmake and
# cmake/E2CWhisper.cmake pick the same default directory names.
function Get-E2CDepsSuffix([string]$BuildType) {
  if ($BuildType -eq 'Debug') { return '-debug' }
  return ''
}

# Makes the MSVC toolchain (cl, link, the Windows SDK, and the CMake/Ninja that ship with Visual
# Studio) available in this PowerShell session. No-op when an x64 cl.exe is already on PATH, e.g.
# from a "Developer PowerShell for VS" prompt or a CI step that set the environment up.
function Enter-E2CVsDevEnvironment {
  if (Test-E2CCommand 'cl.exe') {
    # Qt and the dependencies are x64, so an x86 or ARM64 developer prompt can't build them.
    $targetArch = $env:VSCMD_ARG_TGT_ARCH
    if ([string]::IsNullOrEmpty($targetArch) -or $targetArch -eq 'x64') { return }
    throw ("This prompt targets $targetArch, but E2C builds for x64. Use a plain PowerShell " +
      'prompt (the scripts load the x64 toolchain) or an x64 Native Tools prompt.')
  }

  $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
  if (-not (Test-Path $vswhere)) {
    throw ('Visual Studio was not found. Install Visual Studio 2022 or newer (or the Build ' +
      'Tools) with the "Desktop development with C++" workload.')
  }

  $installPath = & $vswhere -latest -products * -prerelease `
    -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath |
    Select-Object -First 1
  if ([string]::IsNullOrWhiteSpace($installPath)) {
    throw ('No Visual Studio installation with the C++ x64 toolset was found. Add the ' +
      '"Desktop development with C++" workload in the Visual Studio Installer.')
  }

  $vcvars = Join-Path $installPath 'VC\Auxiliary\Build\vcvars64.bat'
  if (-not (Test-Path $vcvars)) {
    throw "vcvars64.bat not found under $installPath"
  }

  Write-Host "Loading the MSVC x64 environment from $installPath"
  $envDump = & cmd.exe /s /c "`"$vcvars`" >nul 2>&1 && set"
  if ($LASTEXITCODE -ne 0) {
    throw "Failed to initialise the MSVC environment with $vcvars"
  }
  foreach ($line in $envDump) {
    $separator = $line.IndexOf('=')
    if ($separator -gt 0) {
      [Environment]::SetEnvironmentVariable($line.Substring(0, $separator),
        $line.Substring($separator + 1), 'Process')
    }
  }

  if (-not (Test-E2CCommand 'cl.exe')) {
    throw "cl.exe is still not on PATH after running $vcvars"
  }
}

# Checks the tools every build needs once the MSVC environment is loaded.
function Assert-E2CBuildTools {
  foreach ($tool in @('git', 'cmake', 'ninja')) {
    if (-not (Test-E2CCommand $tool)) {
      throw ("$tool is required but was not found on PATH. Visual Studio's " +
        '"C++ CMake tools for Windows" component provides cmake and ninja.')
    }
  }
}

# The Qt CMake packages E2C's find_package(Qt6 ...) needs, plus Positioning, which Qt WebEngine
# needs at run time. A kit installed without one of the add-on modules fails at configure.
$script:E2CQtPackages = @('Qt6', 'Qt6Widgets', 'Qt6Network', 'Qt6Test', 'Qt6WebChannel',
  'Qt6WebEngineWidgets', 'Qt6Positioning', 'Qt6Protobuf', 'Qt6Grpc', 'Qt6Multimedia',
  'Qt6MultimediaWidgets')

# Returns the Qt CMake packages missing from the kit at <KitDir> (all of them when it isn't a kit).
function Get-E2CQtMissingPackages([string]$KitDir) {
  if ([string]::IsNullOrWhiteSpace($KitDir)) { return $script:E2CQtPackages }
  $missing = @()
  foreach ($package in $script:E2CQtPackages) {
    if (-not (Test-Path (Join-Path $KitDir "lib\cmake\$package\$($package)Config.cmake"))) {
      $missing += $package
    }
  }
  return $missing
}

function Test-E2CQtKit([string]$KitDir) {
  return @(Get-E2CQtMissingPackages $KitDir).Count -eq 0
}

# Locates a Qt 6 MSVC kit for CMAKE_PREFIX_PATH when none was given: QT_ROOT_DIR (set by
# install-qt-action in CI and by setup-windows.ps1 for a kit outside C:\Qt), then the newest
# C:\Qt\6.*\msvc*_64 install. A kit with every module E2C needs wins over a newer one without,
# so an extra Qt version installed for another project doesn't break the build.
function Find-E2CQtPrefix {
  $candidates = @()
  if (-not [string]::IsNullOrWhiteSpace($env:QT_ROOT_DIR) -and (Test-Path $env:QT_ROOT_DIR)) {
    $candidates += $env:QT_ROOT_DIR.TrimEnd('\')
  }

  $qtRoot = 'C:\Qt'
  if (Test-Path $qtRoot) {
    $versions = Get-ChildItem -Path $qtRoot -Directory -Filter '6.*' -ErrorAction SilentlyContinue |
      Where-Object { $_.Name -match '^\d+\.\d+\.\d+$' } |
      Sort-Object { [version]$_.Name } -Descending
    foreach ($version in $versions) {
      $kits = Get-ChildItem -Path $version.FullName -Directory -Filter 'msvc*_64' `
        -ErrorAction SilentlyContinue
      foreach ($kit in $kits) {
        if (Test-Path (Join-Path $kit.FullName 'lib\cmake\Qt6')) { $candidates += $kit.FullName }
      }
    }
  }

  foreach ($candidate in $candidates) {
    if (Test-E2CQtKit $candidate) { return $candidate }
  }
  # Nothing complete: return the first kit anyway, so CMake names the missing component.
  if ($candidates.Count -gt 0) { return $candidates[0] }
  return ''
}

# Returns the bin directory (Qt DLLs, windeployqt) of the first Qt 6 kit in a prefix list.
function Get-E2CQtBinDir([string]$PrefixPath) {
  foreach ($prefix in ($PrefixPath -split ';')) {
    if ([string]::IsNullOrWhiteSpace($prefix)) { continue }
    $bin = Join-Path $prefix 'bin'
    if (Test-Path (Join-Path $bin 'Qt6Core.dll')) { return $bin }
  }
  return ''
}

# Windows counterpart of e2c_reset_stale_cmake_cache: drops the CMake cache of <BuildDir> when it
# references absolute paths that no longer exist (a removed Qt kit or Visual Studio version).
# Reconfiguring on top of such a cache fails or links libraries that are gone. Object files are
# kept, so the next build stays incremental.
function Reset-E2CStaleCMakeCache([string]$BuildDir) {
  $cacheFile = Join-Path $BuildDir 'CMakeCache.txt'
  if (-not (Test-Path $cacheFile)) { return }

  $pattern = '^([A-Za-z0-9_.+-]+:FILEPATH|[A-Za-z0-9_.+-]+_DIR:PATH)=(.*)$'
  foreach ($line in (Get-Content $cacheFile)) {
    if ($line -notmatch $pattern) { continue }
    $key = $Matches[1]
    $value = $Matches[2]
    if ($value -eq '' -or $value -like '*-NOTFOUND' -or $value.Contains(';')) { continue }
    if ($value -notmatch '^[A-Za-z]:[\\/]') { continue }

    if (-not (Test-Path -LiteralPath $value)) {
      Write-Host ("CMake cache in $BuildDir references a missing path ($key -> $value); " +
        'reconfiguring from scratch')
      Remove-Item -LiteralPath $cacheFile -Force
      $cmakeFiles = Join-Path $BuildDir 'CMakeFiles'
      if (Test-Path $cmakeFiles) { Remove-Item -LiteralPath $cmakeFiles -Recurse -Force }
      return
    }
  }
}

# Removes <Path> only when it lives inside the repo's .deps directory, so a bad -InstallDir can't
# wipe something else.
function Remove-E2CDepsPath([string]$Path, [string]$Label) {
  if ([string]::IsNullOrWhiteSpace($Path) -or -not (Test-Path -LiteralPath $Path)) { return }

  $full = [System.IO.Path]::GetFullPath($Path).TrimEnd('\')
  $deps = [System.IO.Path]::GetFullPath((Join-Path $script:E2CRootDir '.deps')).TrimEnd('\')
  if (-not $full.StartsWith($deps + '\', [System.StringComparison]::OrdinalIgnoreCase)) {
    throw "Refusing to remove $Label path outside $deps`: $full"
  }
  Remove-Item -LiteralPath $full -Recurse -Force
}

# Clones <Url> at <Tag> into <SourceDir>, replacing an existing checkout of a different tag.
function Sync-E2CGitCheckout {
  param(
    [string]$Url,
    [string]$Tag,
    [string]$SourceDir,
    [switch]$Recursive
  )

  if (Test-Path -LiteralPath (Join-Path $SourceDir '.git')) {
    # Windows PowerShell 5.1 turns a redirected stderr line into a terminating error under
    # ErrorActionPreference=Stop, and `describe` prints one when HEAD isn't exactly on a tag.
    $previousPreference = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
      $currentTag = & git -C $SourceDir describe --tags --exact-match 2>$null
    } finally {
      $ErrorActionPreference = $previousPreference
    }
    if ($currentTag -ne $Tag) {
      Write-Host "Replacing existing checkout at $SourceDir to match $Tag"
      Remove-E2CDepsPath $SourceDir 'source'
    }
  } elseif (Test-Path -LiteralPath $SourceDir) {
    Write-Host "Replacing existing non-git directory at $SourceDir"
    Remove-E2CDepsPath $SourceDir 'source'
  }

  # Inside a git hook (the pre-commit build bootstraps gRPC on first use) git exports GIT_DIR,
  # GIT_INDEX_FILE and GIT_WORK_TREE for the E2C repository; a clone must not inherit them.
  foreach ($gitVar in @('GIT_DIR', 'GIT_INDEX_FILE', 'GIT_WORK_TREE')) {
    Remove-Item -Path "Env:$gitVar" -ErrorAction SilentlyContinue
  }

  # core.longpaths lets git write the deeply nested third_party trees on systems where Win32
  # long paths are disabled.
  if (Test-Path -LiteralPath (Join-Path $SourceDir '.git')) {
    if ($Recursive) {
      Invoke-E2CNative git @('-c', 'core.longpaths=true', '-C', $SourceDir, 'submodule',
        'update', '--init', '--recursive', '--depth', '1')
    }
    return
  }

  New-Item -ItemType Directory -Force -Path (Split-Path -Parent $SourceDir) | Out-Null
  $cloneArgs = @('-c', 'core.longpaths=true', '-c', 'core.autocrlf=false', 'clone', '--depth',
    '1', '--branch', $Tag)
  if ($Recursive) { $cloneArgs += @('--recurse-submodules', '--shallow-submodules') }
  $cloneArgs += @($Url, $SourceDir)
  Invoke-E2CNative git $cloneArgs
  Invoke-E2CNative git @('-C', $SourceDir, 'config', 'core.longpaths', 'true')
}
