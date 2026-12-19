param(
    [Parameter(Mandatory = $true)]
    [string]$VodkaModsFolder
)

$ErrorActionPreference = 'Stop'
$source = Join-Path $PSScriptRoot 'build\vs2022\out\mods\gta6mapblips'
if (-not (Test-Path $source)) {
    throw "Built mod folder not found: $source. Run build.ps1 first."
}

$destination = Join-Path $VodkaModsFolder 'modsdk\mods\gta6mapblips'
New-Item -ItemType Directory -Force -Path $destination | Out-Null
Copy-Item -Path (Join-Path $source '*') -Destination $destination -Recurse -Force
Write-Host "Installed GTA6MapBlips to: $destination"
