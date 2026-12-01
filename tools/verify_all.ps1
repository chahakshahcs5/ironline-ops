param(
    [switch]$IncludeWeb = $true,
    [switch]$IncludeAndroid = $false,
    [switch]$Package = $false,
    [string]$Version = "0.1.0"
)

$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Parent $PSScriptRoot
Push-Location $repoRoot

try {
    Write-Host "=== 1/5 Validating Maps, GLBs, Audio & Icons ==="
    python tools/map_tools/validate_maps.py
    if ($LASTEXITCODE -ne 0) { throw "validate_maps.py failed." }

    Write-Host "=== 2/5 Building & Testing NestJS Backend ==="
    & (Join-Path $PSScriptRoot "build_backend.ps1") -RunTests -Package:$Package -Version $Version

    Write-Host "=== 3/5 Building, Testing & Smoke-Checking Windows x64 ==="
    & (Join-Path $PSScriptRoot "build_win.ps1") -Preset "windows-x64-debug" -Reconfigure -RunTests -SmokeTest -Package:$Package -Version $Version

    if ($IncludeWeb) {
        Write-Host "=== 4/5 Building & Validating WebAssembly ==="
        & (Join-Path $PSScriptRoot "build_web.ps1") -Package:$Package -Version $Version
    }

    if ($IncludeAndroid) {
        Write-Host "=== 5/5 Building & Signing Android arm64 APK ==="
        & (Join-Path $PSScriptRoot "build_android.ps1") -Format apk -DebugSign -Package:$Package -Version $Version
    }

    Write-Host "All requested Ironline Ops checks completed cleanly."
}
finally {
    Pop-Location
}
