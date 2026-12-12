<#
.SYNOPSIS
  Configure, build and test StudioApp from a plain PowerShell terminal by
  entering the Visual Studio x64 developer environment first.
.EXAMPLE
  scripts\build.ps1                     # windows-debug: configure + build + test
  scripts\build.ps1 -Preset windows-release
  scripts\build.ps1 -NoTest
#>
[CmdletBinding()]
param(
    [ValidateSet('windows-debug', 'windows-release')]
    [string]$Preset = 'windows-debug',
    [switch]$NoTest
)

$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot

# A terminal opened before these user variables were set does not see them. Load them from the
# user scope so vcpkg uses the same download and binary cache folders as Visual Studio (ADR-008).
foreach ($name in 'Qt6_ROOT', 'VCPKG_DOWNLOADS', 'VCPKG_DEFAULT_BINARY_CACHE') {
    if (-not [Environment]::GetEnvironmentVariable($name, 'Process')) {
        $value = [Environment]::GetEnvironmentVariable($name, 'User')
        if ($value) { [Environment]::SetEnvironmentVariable($name, $value, 'Process') }
    }
}

if (-not $env:VSCMD_VER) {
    $installer = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer'
    $vsPath = & (Join-Path $installer 'vswhere.exe') -latest -prerelease -products * `
        -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $vsPath) { throw 'Visual Studio with C++ tools not found. Run scripts\bootstrap.ps1.' }
    $env:PATH = "$installer;$env:PATH"
    Import-Module (Join-Path $vsPath 'Common7\Tools\Microsoft.VisualStudio.DevShell.dll')
    Enter-VsDevShell -VsInstallPath $vsPath -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64' | Out-Null
}

Push-Location $repo
try {
    cmake --preset $Preset
    if ($LASTEXITCODE) { throw "configure failed ($LASTEXITCODE)" }
    cmake --build --preset $Preset
    if ($LASTEXITCODE) { throw "build failed ($LASTEXITCODE)" }
    if (-not $NoTest) {
        ctest --preset $Preset
        if ($LASTEXITCODE) { throw "tests failed ($LASTEXITCODE)" }
    }
} finally {
    Pop-Location
}
