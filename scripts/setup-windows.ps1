<#
.SYNOPSIS
  Sets up a Windows machine to build E2C: installs every prerequisite, then builds and tests.

.DESCRIPTION
  One-step setup for Windows developers. Each step installs what is missing and skips what is
  already there, so the script is safe to re-run:

    1. Git for Windows (winget).
    2. Visual Studio 2022 Build Tools with the "Desktop development with C++" workload (winget),
       unless a Visual Studio with the x64 C++ toolset is already installed. CMake and Ninja come
       with it; for an existing Visual Studio without its CMake component they come from winget.
    3. The Qt 6 MSVC kit with the modules E2C needs (Positioning, WebChannel, WebEngine, gRPC,
       Multimedia), through aqtinstall in a private Python environment under .deps\tools.
       Python itself comes from winget when no Python 3.9+ is installed.
    4. The proto and orchestrator git submodules.
    5. The pinned gRPC toolchain (setup-grpc.ps1) and, with -WithWhisper, whisper.cpp.
    6. A build of the app plus the test suite (build.ps1 -NoRun).

  The script runs from a normal PowerShell prompt. Installers that need administrator rights
  (Visual Studio, Git, CMake) ask for them through a UAC prompt. Compiling gRPC the first time
  takes a while (roughly 20-60 minutes depending on the machine).

  -CheckOnly reports what is installed and changes nothing; it exits with code 1 when a
  prerequisite is missing.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File .\scripts\setup-windows.ps1
  .\scripts\setup-windows.ps1 -Release        # set up for, and build, Release
  .\scripts\setup-windows.ps1 -WithWhisper    # also build whisper.cpp (speech-to-text)
  .\scripts\setup-windows.ps1 -QtDir D:\Qt    # install (or reuse) Qt under D:\Qt
  .\scripts\setup-windows.ps1 -CheckOnly      # report only, install nothing
#>
[CmdletBinding()]
param(
  # Qt version to install. Qt 6.11 moved its Windows packages to a layout aqtinstall can't read
  # yet, so this stays on the 6.10 release CI uses.
  [string]$QtVersion = '6.10.3',
  # aqtinstall architecture of the Qt kit.
  [string]$QtArch = 'win64_msvc2022_64',
  # Directory Qt is installed into (the kit lands in <QtDir>\<QtVersion>\msvc2022_64).
  [string]$QtDir = 'C:\Qt',
  # Set up and build Release instead of Debug.
  [switch]$Release,
  # Set up and build RelWithDebInfo instead of Debug.
  [switch]$RelWithDebInfo,
  # Also build whisper.cpp, which enables speech-to-text in the voice module.
  [switch]$WithWhisper,
  # Download this whisper GGML model (e.g. large-v3-turbo-q5_0); implies -WithWhisper.
  [string]$WhisperModel = '',
  # Install the prerequisites and dependencies, but don't build the app.
  [switch]$SkipBuild,
  # Report what is installed without installing or building anything.
  [switch]$CheckOnly,
  # Parallel build jobs. Defaults to the number of logical processors.
  [int]$Jobs = 0
)

$ErrorActionPreference = 'Stop'

if ($env:OS -ne 'Windows_NT') { throw 'setup-windows.ps1 sets up Windows machines only.' }

. "$PSScriptRoot\lib\common.ps1"

$rootDir = Get-E2CRootDir

$buildType = 'Debug'
if ($Release -and $RelWithDebInfo) { throw 'Pass only one of -Release and -RelWithDebInfo' }
if ($Release) { $buildType = 'Release' }
if ($RelWithDebInfo) { $buildType = 'RelWithDebInfo' }
# Debug links the debug C++ runtime; every other build type shares the release one.
$depsFlavour = 'Release'
if ($buildType -eq 'Debug') { $depsFlavour = 'Debug' }
if ($WhisperModel -ne '') { $WithWhisper = $true }
if ($Jobs -le 0) { $Jobs = Get-E2CJobCount }

# An explicit Qt choice is honoured as given; otherwise an existing complete kit is reused.
$qtExplicit = $PSBoundParameters.ContainsKey('QtVersion') -or
  $PSBoundParameters.ContainsKey('QtArch') -or $PSBoundParameters.ContainsKey('QtDir')
$QtDir = (Resolve-E2CPath $QtDir).TrimEnd('\')
$qtKitDir = Join-Path (Join-Path $QtDir $QtVersion) ($QtArch -replace '^win64_', '')
$qtModules = @('qtpositioning', 'qtwebchannel', 'qtwebengine', 'qtgrpc', 'qtmultimedia')

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vcToolsComponent = 'Microsoft.VisualStudio.Component.VC.Tools.x86.x64'

$script:Report = @()
$script:Missing = $false
$script:RebootNeeded = $false

function Write-Step([string]$Message) {
  Write-Host ''
  Write-Host "==> $Message" -ForegroundColor Cyan
}

# Records a line for the summary. -Missing marks a prerequisite the build can't do without.
function Add-Status {
  param([string]$Name, [string]$Status, [switch]$Missing)
  $script:Report += [pscustomobject]@{ Item = $Name; Status = $Status }
  if ($Missing) { $script:Missing = $true }
}

# Runs a native command and returns its exit code instead of throwing, with stderr kept out of
# PowerShell's error stream (see Invoke-E2CNative).
function Invoke-NativeExitCode([string]$FilePath, [string[]]$ArgumentList = @()) {
  $previousPreference = $ErrorActionPreference
  $ErrorActionPreference = 'Continue'
  try {
    # Out-Host keeps the command's output out of this function's return value.
    & $FilePath @ArgumentList | Out-Host
    return $LASTEXITCODE
  } finally {
    $ErrorActionPreference = $previousPreference
  }
}

# Installers write the new PATH to the registry, not to running sessions. Reload it, keeping this
# session's own entries (such as the MSVC environment) first.
function Update-SessionPath {
  $seen = New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
  $entries = @()
  $sources = @($env:Path,
    [Environment]::GetEnvironmentVariable('Path', 'Machine'),
    [Environment]::GetEnvironmentVariable('Path', 'User'))
  foreach ($source in $sources) {
    if ([string]::IsNullOrEmpty($source)) { continue }
    foreach ($entry in $source.Split(';')) {
      if ([string]::IsNullOrWhiteSpace($entry)) { continue }
      if ($seen.Add($entry)) { $entries += $entry }
    }
  }
  $env:Path = $entries -join ';'
}

function Test-Elevated {
  $identity = [Security.Principal.WindowsIdentity]::GetCurrent()
  $principal = New-Object Security.Principal.WindowsPrincipal $identity
  return $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
}

# Installs a winget package. Failures only warn: each caller checks afterwards whether the tool
# is usable and stops with a specific message when it isn't.
function Install-WingetPackage {
  param([string]$Id, [string]$Name, [string[]]$ExtraArgs = @())
  if (-not (Test-E2CCommand 'winget')) {
    throw ("$Name is missing, and winget isn't available to install it. Install 'App " +
      "Installer' from the Microsoft Store (it provides winget) or install $Name yourself, " +
      'then re-run this script.')
  }
  Write-Host "Installing $Name ($Id) with winget"
  $wingetArgs = @('install', '--id', $Id, '--exact', '--source', 'winget',
    '--accept-package-agreements', '--accept-source-agreements') + $ExtraArgs
  $code = Invoke-NativeExitCode 'winget' $wingetArgs
  # 0x8A15002B and 0x8A150061: already installed, nothing newer to install.
  $alreadyInstalled = @(-1978335189, -1978335135)
  # 0x8A150109, 3010 and 1641: installed, but a restart is needed to finish.
  $restartNeeded = @(-1978334967, 3010, 1641)
  if ($restartNeeded -contains $code) {
    $script:RebootNeeded = $true
  } elseif ($code -ne 0 -and -not ($alreadyInstalled -contains $code)) {
    Write-Warning "winget exited with code $code while installing $Name"
  }
  Update-SessionPath
}

# --- Git ---------------------------------------------------------------------------------------

function Initialize-Git {
  Write-Step 'Git'
  if (-not (Test-E2CCommand 'git')) {
    if ($CheckOnly) {
      Add-Status 'Git' 'missing' -Missing
      return
    }
    Install-WingetPackage 'Git.Git' 'Git for Windows'
    $gitCmd = Join-Path $env:ProgramFiles 'Git\cmd'
    if (-not (Test-E2CCommand 'git') -and (Test-Path (Join-Path $gitCmd 'git.exe'))) {
      $env:Path = "$gitCmd;$env:Path"
    }
    if (-not (Test-E2CCommand 'git')) {
      throw 'Git is still not available. Install Git for Windows, then re-run this script.'
    }
  }
  $version = (& git --version) -replace '^git version ', ''
  Write-Host "git $version"
  Add-Status 'Git' "ok ($version)"
}

# --- Visual Studio, CMake, Ninja ------------------------------------------------------------------

# Returns the installation path of the newest Visual Studio with the x64 C++ toolset: the same one
# Enter-E2CVsDevEnvironment loads.
function Get-VsInstallPath {
  if (-not (Test-Path $vswhere)) { return '' }
  $path = & $vswhere -latest -products * -prerelease -requires $vcToolsComponent `
    -property installationPath | Select-Object -First 1
  if ($null -eq $path) { return '' }
  return [string]$path
}

function Initialize-VisualStudio {
  Write-Step 'Visual Studio C++ toolset'
  $vsPath = Get-VsInstallPath
  if ($vsPath -eq '') {
    if ($CheckOnly) {
      Add-Status 'Visual Studio C++ (x64)' 'missing' -Missing
      return
    }
    # The VCTools workload's recommended components include the Windows SDK and the "C++ CMake
    # tools for Windows" component, which provides CMake and Ninja.
    Install-WingetPackage 'Microsoft.VisualStudio.2022.BuildTools' 'Visual Studio 2022 Build Tools' `
      @('--override', ('--wait --passive --norestart --add Microsoft.VisualStudio.Workload.VCTools ' +
          '--includeRecommended'))
    $vsPath = Get-VsInstallPath
    if ($vsPath -eq '') {
      throw ('Visual Studio Build Tools did not finish installing. Restart Windows if the ' +
        'installer asked for it, or add the "Desktop development with C++" workload in the ' +
        'Visual Studio Installer, then re-run this script.')
    }
  }
  Write-Host "Visual Studio: $vsPath"
  Add-Status 'Visual Studio C++ (x64)' "ok ($vsPath)"

  # Visual Studio's "C++ CMake tools for Windows" component ships both tools; build.ps1 finds them
  # on the PATH the MSVC environment sets up.
  $vsCMake = Join-Path $vsPath 'Common7\IDE\CommonExtensions\Microsoft\CMake'
  $tools = @(
    @{ Name = 'cmake'; Id = 'Kitware.CMake'; Label = 'CMake'; Bundled = 'CMake\bin\cmake.exe' },
    @{ Name = 'ninja'; Id = 'Ninja-build.Ninja'; Label = 'Ninja'; Bundled = 'Ninja\ninja.exe' }
  )
  foreach ($tool in $tools) {
    if (Test-Path (Join-Path $vsCMake $tool.Bundled)) {
      Add-Status $tool.Label 'ok (bundled with Visual Studio)'
      continue
    }
    if (-not (Test-E2CCommand $tool.Name)) {
      if ($CheckOnly) {
        Add-Status $tool.Label 'missing' -Missing
        continue
      }
      Install-WingetPackage $tool.Id $tool.Label
      if (-not (Test-E2CCommand $tool.Name)) {
        throw ("$($tool.Label) is still not available. Add the ""C++ CMake tools for " +
          'Windows" component in the Visual Studio Installer, then re-run this script.')
      }
    }
    Add-Status $tool.Label 'ok (on PATH)'
  }
}

# Loads the MSVC environment into this session (build.ps1 then reuses it) and checks that it has
# a Windows SDK, without which nothing links.
function Enter-BuildEnvironment {
  Write-Step 'MSVC build environment'
  try {
    Enter-E2CVsDevEnvironment
    Assert-E2CBuildTools
  } catch {
    if ($CheckOnly) {
      Add-Status 'MSVC environment' "unusable: $($_.Exception.Message)" -Missing
      return
    }
    throw
  }
  if ([string]::IsNullOrEmpty($env:WindowsSdkDir)) {
    $message = ('no Windows SDK. Add a Windows 11 SDK component in the Visual Studio Installer ' +
      '(Modify > Individual components), then re-run this script.')
    if ($CheckOnly) {
      Add-Status 'Windows SDK' "missing: $message" -Missing
      return
    }
    throw "The Visual Studio installation has $message"
  }
  $sdkVersion = "$env:WindowsSDKVersion".TrimEnd('\')
  Add-Status 'Windows SDK' "ok ($sdkVersion)"
}

# --- Python + Qt ---------------------------------------------------------------------------------

# Returns the path of a Python 3.9+ interpreter (what aqtinstall supports), or ''. The
# "python.exe" Windows ships in WindowsApps only opens the Microsoft Store, so each candidate is
# run to check that it is a real interpreter.
function Find-Python {
  $probe = 'import sys; print(sys.version_info >= (3, 9)); print(sys.executable)'
  $candidates = @()
  if (Test-E2CCommand 'py') { $candidates += , @('py', '-3') }
  foreach ($name in @('python', 'python3')) {
    if (Test-E2CCommand $name) { $candidates += , @($name) }
  }
  $installDirs = @((Join-Path $env:LOCALAPPDATA 'Programs\Python'), $env:ProgramFiles)
  foreach ($dir in $installDirs) {
    if ([string]::IsNullOrEmpty($dir) -or -not (Test-Path $dir)) { continue }
    $found = Get-ChildItem -Path $dir -Directory -Filter 'Python3*' -ErrorAction SilentlyContinue |
      Sort-Object Name -Descending
    foreach ($pythonDir in $found) {
      $exe = Join-Path $pythonDir.FullName 'python.exe'
      if (Test-Path $exe) { $candidates += , @($exe) }
    }
  }

  foreach ($candidate in $candidates) {
    $arguments = @($candidate | Select-Object -Skip 1) + @('-c', $probe)
    $previousPreference = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
      $output = @(& $candidate[0] @arguments 2>$null)
      $code = $LASTEXITCODE
    } catch {
      $code = 1
    } finally {
      $ErrorActionPreference = $previousPreference
    }
    if ($code -eq 0 -and $output.Count -ge 2 -and "$($output[0])".Trim() -eq 'True') {
      return "$($output[1])".Trim()
    }
  }
  return ''
}

function Install-QtKit {
  $python = Find-Python
  if ($python -eq '') {
    Install-WingetPackage 'Python.Python.3.12' 'Python 3.12'
    $python = Find-Python
    if ($python -eq '') {
      throw 'Python 3.9+ is still not available. Install Python 3, then re-run this script.'
    }
  }
  Write-Host "Python: $python"

  # A private environment keeps aqtinstall off the user's own Python packages.
  $venvDir = Resolve-E2CPath '.deps\tools\aqtinstall'
  $venvPython = Join-Path $venvDir 'Scripts\python.exe'
  if (-not (Test-Path $venvPython)) {
    Write-Host "Creating a Python environment for aqtinstall in $venvDir"
    Invoke-E2CNative $python @('-m', 'venv', $venvDir)
  }
  Invoke-E2CNative $venvPython @('-m', 'pip', 'install', '--disable-pip-version-check',
    '--upgrade', 'aqtinstall')

  Write-Host "Installing Qt $QtVersion ($QtArch) into $QtDir"
  try {
    Invoke-E2CNative $venvPython (@('-m', 'aqt', 'install-qt', 'windows', 'desktop', $QtVersion,
        $QtArch, '--outputdir', $QtDir, '--modules') + $qtModules)
  } catch {
    throw ("Installing Qt with aqtinstall failed: $($_.Exception.Message). Check the network " +
      "connection and that $QtDir is writable (pass -QtDir to use another directory).")
  }
}

# Sets $script:QtPrefix to a Qt kit with every module E2C needs, installing one when none is found.
function Initialize-Qt {
  Write-Step "Qt $QtVersion"
  $script:QtPrefix = ''
  if (Test-E2CQtKit $qtKitDir) {
    $script:QtPrefix = $qtKitDir
  } elseif (-not $qtExplicit) {
    # Reuse a complete kit the build scripts already find, e.g. from the Qt online installer.
    $existing = Find-E2CQtPrefix
    if ($existing -ne '' -and (Test-E2CQtKit $existing)) { $script:QtPrefix = $existing }
  }

  if ($script:QtPrefix -eq '') {
    if ($CheckOnly) {
      $missing = @(Get-E2CQtMissingPackages $qtKitDir) -join ', '
      Add-Status 'Qt kit' "missing at $qtKitDir ($missing)" -Missing
      return
    }
    Install-QtKit
    $missing = @(Get-E2CQtMissingPackages $qtKitDir)
    if ($missing.Count -gt 0) {
      throw "Qt was installed into $qtKitDir, but these modules are missing: $($missing -join ', ')"
    }
    $script:QtPrefix = $qtKitDir
  }
  Write-Host "Qt kit: $script:QtPrefix"
  Add-Status 'Qt kit' "ok ($script:QtPrefix)"

  # build.ps1 and release.ps1 look for Qt in CMAKE_PREFIX_PATH, then QT_ROOT_DIR, then C:\Qt. Point
  # QT_ROOT_DIR at a kit they wouldn't find, so later builds need no -Prefix.
  if (-not [string]::IsNullOrWhiteSpace($env:CMAKE_PREFIX_PATH)) {
    $complete = @($env:CMAKE_PREFIX_PATH -split ';' | Where-Object { $_ -ne '' } |
        Where-Object { Test-E2CQtKit $_.TrimEnd('\') })
    if ($complete.Count -eq 0) {
      Write-Warning ("CMAKE_PREFIX_PATH is set to '$env:CMAKE_PREFIX_PATH', which build.ps1 " +
        "prefers over other kits. Remove it, or put $script:QtPrefix in it.")
    }
  }
  $found = Find-E2CQtPrefix
  if ($found -ne $script:QtPrefix -and -not (Test-E2CQtKit $found)) {
    if ($CheckOnly) {
      Write-Host "build.ps1 won't find this kit on its own; pass -Prefix $script:QtPrefix"
    } else {
      Write-Host "Setting the user environment variable QT_ROOT_DIR=$script:QtPrefix"
      [Environment]::SetEnvironmentVariable('QT_ROOT_DIR', $script:QtPrefix, 'User')
      $env:QT_ROOT_DIR = $script:QtPrefix
    }
  }
}

# --- Repository ------------------------------------------------------------------------------------

function Initialize-Submodules {
  Write-Step 'Git submodules'
  if (-not (Test-E2CCommand 'git')) {
    Add-Status 'Submodules' 'unknown (git is missing)'
    return
  }
  if (-not (Test-Path (Join-Path $rootDir '.git'))) {
    throw ("$rootDir is not a git checkout (a ZIP download can't fetch the submodules). Clone " +
      'the repository with git instead, then re-run this script.')
  }
  $previousPreference = $ErrorActionPreference
  $ErrorActionPreference = 'Continue'
  try {
    $status = @(& git -C $rootDir submodule status --recursive 2>$null)
  } finally {
    $ErrorActionPreference = $previousPreference
  }
  # Uninitialised submodules are listed with a leading '-'.
  $uninitialised = @($status | Where-Object { "$_" -match '^-' } |
      ForEach-Object { ("$_".Substring(1) -split '\s+')[1] })
  if ($uninitialised.Count -eq 0) {
    Add-Status 'Submodules' 'ok'
    return
  }
  if ($CheckOnly) {
    Add-Status 'Submodules' "not fetched: $($uninitialised -join ', ')" -Missing
    return
  }

  Write-Host "Fetching submodules: $($uninitialised -join ', ')"
  try {
    Invoke-E2CNative git @('-C', $rootDir, '-c', 'core.longpaths=true', 'submodule', 'update',
      '--init', '--recursive')
  } catch {
    throw ("Fetching the submodules failed: $($_.Exception.Message). The proto and orchestrator " +
      'repositories are private: make sure your GitHub account can read them and that git is ' +
      'signed in (Git Credential Manager asks on first use), then re-run this script.')
  }
  Add-Status 'Submodules' 'ok (fetched)'
}

# Deep dependency trees can exceed Windows' 260-character path limit. git copes on its own
# (core.longpaths), but enabling long paths system-wide also covers the other tools.
function Initialize-LongPaths {
  $key = 'HKLM:\SYSTEM\CurrentControlSet\Control\FileSystem'
  $value = Get-ItemProperty -Path $key -Name 'LongPathsEnabled' -ErrorAction SilentlyContinue
  if ($null -ne $value -and $value.LongPathsEnabled -eq 1) {
    Add-Status 'Long paths' 'ok (enabled)'
    return
  }
  if (-not $CheckOnly -and (Test-Elevated)) {
    Set-ItemProperty -Path $key -Name 'LongPathsEnabled' -Value 1 -Type DWord
    Add-Status 'Long paths' 'ok (enabled now)'
    return
  }
  Add-Status 'Long paths' 'disabled (optional: re-run from an administrator prompt to enable)'
}

# --- Dependencies and build ------------------------------------------------------------------------

function Initialize-Dependencies {
  $suffix = Get-E2CDepsSuffix $buildType
  $grpcConfig = Resolve-E2CPath ".deps\grpc$suffix\lib\cmake\grpc\gRPCConfig.cmake"
  if ($CheckOnly) {
    if (Test-Path $grpcConfig) {
      Add-Status "gRPC toolchain ($depsFlavour)" 'ok'
    } else {
      Add-Status "gRPC toolchain ($depsFlavour)" 'not built yet (built on the first run)'
    }
    return
  }

  Write-Step "gRPC toolchain ($depsFlavour runtime)"
  if (-not (Test-Path $grpcConfig)) {
    Write-Host 'Compiling gRPC for the first time; this takes a while.'
  }
  & "$PSScriptRoot\setup-grpc.ps1" -BuildType $depsFlavour -Jobs $Jobs
  if ($LASTEXITCODE -ne 0) { throw 'setup-grpc.ps1 failed' }
  Add-Status "gRPC toolchain ($depsFlavour)" 'ok'

  if ($WithWhisper) {
    Write-Step "whisper.cpp ($depsFlavour runtime)"
    $whisperArgs = @{ BuildType = $depsFlavour; Jobs = $Jobs }
    if ($WhisperModel -ne '') { $whisperArgs['Model'] = $WhisperModel }
    & "$PSScriptRoot\setup-whisper.ps1" @whisperArgs
    if ($LASTEXITCODE -ne 0) { throw 'setup-whisper.ps1 failed' }
    Add-Status "whisper.cpp ($depsFlavour)" 'ok'
  }
}

function Invoke-Build {
  if ($CheckOnly -or $SkipBuild) { return }
  Write-Step "Building E2C ($buildType) and running the tests"
  $buildArgs = @{ NoRun = $true; Prefix = $script:QtPrefix; Jobs = $Jobs }
  if ($Release) { $buildArgs['Release'] = $true }
  if ($RelWithDebInfo) { $buildArgs['RelWithDebInfo'] = $true }
  & "$PSScriptRoot\build.ps1" @buildArgs
  Add-Status "E2C build ($buildType)" 'ok (tests passed)'
}

# --- Main ----------------------------------------------------------------------------------------

if ($CheckOnly) {
  Write-Host 'Checking the E2C build prerequisites (-CheckOnly: nothing is installed).'
} else {
  Write-Host "Setting up this machine to build E2C ($buildType)."
}
if ($env:PROCESSOR_ARCHITECTURE -eq 'ARM64') {
  Write-Warning 'E2C builds for x64; on ARM64 Windows the x64 toolchain runs under emulation.'
}

Initialize-Git
Initialize-VisualStudio
Initialize-Qt
if (-not $script:Missing) { Enter-BuildEnvironment }
Initialize-Submodules
Initialize-LongPaths
if (-not $script:Missing) {
  Initialize-Dependencies
  Invoke-Build
}

Write-Step 'Summary'
$script:Report | Format-Table -AutoSize | Out-String -Width 200 | Write-Host

if ($script:RebootNeeded) {
  Write-Warning 'An installer asked for a restart. Restart Windows before building again.'
}

if ($CheckOnly) {
  if ($script:Missing) {
    Write-Host 'Some prerequisites are missing. Run .\scripts\setup-windows.ps1 to install them.'
    exit 1
  }
  Write-Host 'All prerequisites are installed.'
  exit 0
}

Write-Host 'E2C is set up. From now on:'
Write-Host '  .\scripts\build.ps1            # build, test and launch the app'
Write-Host '  .\scripts\build.ps1 -NoRun     # build and test only'
Write-Host '  .\scripts\release.ps1          # package dist\e2c-<version>-windows-x64.zip'
