<#
.SYNOPSIS
  Checks StudioApp build prerequisites. Reports only: it never installs,
  downloads or changes system settings. Install missing items yourself as
  described in docs/BUILD_WINDOWS.md.
#>
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$missing = 0

function Report([string]$name, [bool]$ok, [string]$detail, [string]$fix) {
    if ($ok) {
        Write-Host ("[ OK ] {0,-26} {1}" -f $name, $detail) -ForegroundColor Green
    } else {
        Write-Host ("[MISS] {0,-26} {1}" -f $name, $detail) -ForegroundColor Yellow
        if ($fix) { Write-Host "       -> $fix" }
        $script:missing++
    }
}

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = $null
if (Test-Path $vswhere) {
    $vs = & $vswhere -latest -prerelease -products * -format json -include packages | ConvertFrom-Json | Select-Object -First 1
}
Report 'Visual Studio' ($null -ne $vs) ($(if ($vs) { "$($vs.displayName) $($vs.installationVersion)" } else { 'not found' })) `
    'Install Visual Studio with the "Desktop development with C++" workload.'

if ($vs) {
    $ids = $vs.packages | Select-Object -ExpandProperty id
    $required = [ordered]@{
        'Microsoft.VisualStudio.Workload.NativeDesktop'           = 'Workload: Desktop development with C++'
        'Microsoft.VisualStudio.Component.VC.Tools.x86.x64'       = 'MSVC x64/x86 build tools'
        'Microsoft.VisualStudio.Component.VC.CMake.Project'       = 'C++ CMake tools for Windows'
        'Microsoft.VisualStudio.Component.Vcpkg'                  = 'vcpkg package manager'
        'Microsoft.VisualStudio.Component.Windows11SDK.26100'     = 'Windows 11 SDK (10.0.26100)'
    }
    foreach ($id in $required.Keys) {
        Report $required[$id] ($ids -contains $id) $id "Visual Studio Installer -> Modify -> Individual components -> '$($required[$id])'"
    }
    $optional = [ordered]@{
        'Microsoft.VisualStudio.Component.VC.ASAN'                     = 'C++ AddressSanitizer'
        'Microsoft.VisualStudio.Component.VC.TestAdapterForGoogleTest' = 'Test Adapter for Google Test'
    }
    foreach ($id in $optional.Keys) {
        $state = if ($ids -contains $id) { 'present' } else { 'optional, not installed' }
        Write-Host ("[INFO] {0,-26} {1}" -f $optional[$id], $state)
    }

    $msvc = Get-ChildItem (Join-Path $vs.installationPath 'VC\Tools\MSVC') -Directory -ErrorAction SilentlyContinue |
        Select-Object -ExpandProperty Name
    Report 'MSVC toolset' ([bool]$msvc) ($msvc -join ', ') ''
    $cmake = Join-Path $vs.installationPath 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
    Report 'CMake (VS bundled)' (Test-Path $cmake) ($(if (Test-Path $cmake) { (& $cmake --version | Select-Object -First 1) } else { 'missing' })) ''
    $ninja = Join-Path $vs.installationPath 'Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe'
    Report 'Ninja (VS bundled)' (Test-Path $ninja) ($(if (Test-Path $ninja) { 'ninja ' + (& $ninja --version) } else { 'missing' })) ''
    $vcpkg = Join-Path $vs.installationPath 'VC\vcpkg\vcpkg.exe'
    Report 'vcpkg (VS bundled)' (Test-Path $vcpkg) ($(if (Test-Path $vcpkg) { (& $vcpkg --version | Select-Object -First 1) } else { 'missing' })) ''
}

# Qt: honour Qt6_ROOT, otherwise look for <drive>:\Qt on every local drive.
$qtCandidates = @()
if ($env:Qt6_ROOT) { $qtCandidates += $env:Qt6_ROOT }
$qtRoots = Get-PSDrive -PSProvider FileSystem | ForEach-Object { Join-Path $_.Root 'Qt' }
foreach ($root in $qtRoots) {
    if (Test-Path $root) {
        $qtCandidates += Get-ChildItem $root -Directory -Filter '6.*' -ErrorAction SilentlyContinue |
            ForEach-Object { Get-ChildItem $_.FullName -Directory -Filter 'msvc20*_64' -ErrorAction SilentlyContinue } |
            Select-Object -ExpandProperty FullName
    }
}
$qt = $qtCandidates | Where-Object { Test-Path (Join-Path $_ 'lib\cmake\Qt6\Qt6Config.cmake') } | Select-Object -First 1
Report 'Qt 6 MSVC x64 kit' ([bool]$qt) ($(if ($qt) { $qt } else { 'not found' })) `
    'Install Qt 6.12 (MSVC 64-bit kit) with the Qt Online Installer, then set Qt6_ROOT. See docs/BUILD_WINDOWS.md.'
if ($qt -and -not $env:Qt6_ROOT) {
    Write-Host "       -> Qt found but Qt6_ROOT is not set. Set it to: $qt" -ForegroundColor Yellow
    $missing++
}

Write-Host ''
if ($missing -eq 0) {
    Write-Host 'All prerequisites found.' -ForegroundColor Green
} else {
    Write-Host "$missing item(s) need attention. Nothing was installed or changed." -ForegroundColor Yellow
}
exit $missing
