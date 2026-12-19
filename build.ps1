param(
    [Parameter(Position = 0)]
    [string]$ModSdkDir
)

$ErrorActionPreference = 'Stop'
$source = $PSScriptRoot

function Find-ModSdkConfig([string]$Root) {
    if ([string]::IsNullOrWhiteSpace($Root) -or -not (Test-Path -LiteralPath $Root -PathType Container)) {
        return $null
    }

    $config = Get-ChildItem -LiteralPath $Root -Recurse -File -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -match '^modsdk(-config|Config)\.cmake$' } |
        Select-Object -First 1

    return $config
}

# Resolve the SDK folder from an explicit argument, environment variable,
# common sibling/download locations, or an interactive prompt.
$candidates = @()
if (-not [string]::IsNullOrWhiteSpace($ModSdkDir)) { $candidates += $ModSdkDir }
if (-not [string]::IsNullOrWhiteSpace($env:MODSDK_DIR)) { $candidates += $env:MODSDK_DIR }
$candidates += @(
    (Join-Path (Split-Path -Parent $source) 'modsdk-1.7.1-sdk'),
    (Join-Path (Split-Path -Parent $source) 'modsdk-1.7.1'),
    (Join-Path $env:USERPROFILE 'Downloads\modsdk-1.7.1-sdk'),
    (Join-Path $env:USERPROFILE 'Desktop\modsdk-1.7.1-sdk'),
    (Join-Path $env:USERPROFILE 'Documents\modsdk-1.7.1-sdk')
)

$sdkConfig = $null
$sdkRoot = $null
foreach ($candidate in ($candidates | Where-Object { $_ } | Select-Object -Unique)) {
    $resolved = Find-ModSdkConfig $candidate
    if ($resolved) {
        $sdkConfig = $resolved
        $sdkRoot = (Resolve-Path -LiteralPath $candidate).Path
        break
    }
}

while (-not $sdkConfig) {
    Write-Host ''
    Write-Host 'GTA6MapBlips needs the MODSDK 1.7.1 SDK package (not the runtime package).' -ForegroundColor Yellow
    Write-Host 'Download: https://git.gtahub.st/jack/mod-sdk/releases/tag/v1.7.1-alpha.1'
    Write-Host 'Extract modsdk-1.7.1-sdk.zip, then paste its extracted folder path below.'
    $entered = Read-Host 'SDK folder (or press Ctrl+C to cancel)'
    if ([string]::IsNullOrWhiteSpace($entered)) { continue }

    $entered = $entered.Trim().Trim('"')
    $resolved = Find-ModSdkConfig $entered
    if ($resolved) {
        $sdkConfig = $resolved
        $sdkRoot = (Resolve-Path -LiteralPath $entered).Path
    }
    else {
        Write-Host "No modsdk CMake package was found under: $entered" -ForegroundColor Red
        Write-Host 'Make sure you extracted modsdk-1.7.1-sdk.zip, not modsdk-1.7.1-runtime.zip.'
    }
}

$cmake = Get-Command cmake -ErrorAction SilentlyContinue
if (-not $cmake) {
    throw 'CMake was not found. Install Visual Studio 2022 with the Desktop development with C++ workload, then run this again from a Developer Command Prompt/PowerShell.'
}
$cmakeVersionText = (& cmake --version | Select-Object -First 1)
if ($cmakeVersionText -match '([0-9]+\.[0-9]+\.[0-9]+)') {
    $cmakeVersion = [version]$Matches[1]
    if ($cmakeVersion -lt [version]'3.25.0') {
        throw "CMake 3.25 or newer is required by this project's preset (found $cmakeVersion). Update CMake or use the version bundled with Visual Studio 2022."
    }
}

$env:MODSDK_DIR = $sdkRoot
Write-Host "Using MODSDK SDK: $sdkRoot" -ForegroundColor Green
Write-Host "CMake package: $($sdkConfig.FullName)"

Push-Location $source
try {
    cmake --preset vs2022 "-Dmodsdk_DIR=$($sdkConfig.DirectoryName)"
    if ($LASTEXITCODE -ne 0) { throw 'CMake configure failed. Check that Visual Studio 2022 C++ tools and CMake are installed.' }

    cmake --build --preset vs2022
    if ($LASTEXITCODE -ne 0) { throw 'Build failed. See the compiler errors above.' }
}
finally {
    Pop-Location
}

Write-Host ''
Write-Host 'Build finished: build\vs2022\out\mods\gta6mapblips' -ForegroundColor Green
Write-Host 'Copy that entire folder into <Vodka mods>\modsdk\mods\.'
