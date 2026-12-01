param(
    [switch]$RunTests,
    [switch]$Package,
    [string]$Version = "0.1.0"
)

$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Parent $PSScriptRoot
$backendDir = Join-Path $repoRoot "game\backend"
Push-Location $backendDir

try {
    if (Test-Path "package-lock.json") {
        npm ci
    } else {
        npm install
    }
    if ($LASTEXITCODE -ne 0) { throw "npm install failed." }

    npm run build
    if ($LASTEXITCODE -ne 0) { throw "Backend tsc build failed." }

    if ($RunTests) {
        npm test
        if ($LASTEXITCODE -ne 0) { throw "Backend tests failed." }
    }

    if ($Package) {
        $distRoot = Join-Path $repoRoot "dist"
        $stageDir = Join-Path $distRoot "backend\ironline-ops-backend"
        if (Test-Path $stageDir) { Remove-Item $stageDir -Recurse -Force }
        New-Item -ItemType Directory -Force -Path $stageDir | Out-Null

        Copy-Item "dist" (Join-Path $stageDir "dist") -Recurse -Force
        Copy-Item "package.json", "package-lock.json", "tsconfig.json" $stageDir -Force
        $infraSrc = Join-Path $repoRoot "infrastructure"
        if (Test-Path $infraSrc) { Copy-Item $infraSrc (Join-Path $stageDir "infrastructure") -Recurse -Force }
        $licSrc = Join-Path $repoRoot "LICENSE"
        if (Test-Path $licSrc) { Copy-Item $licSrc $stageDir -Force }

        $zipName = "ironline-ops-$Version-backend-nestjs.zip"
        $zipPath = Join-Path $distRoot $zipName
        if (Test-Path $zipPath) { Remove-Item $zipPath -Force }
        Compress-Archive -Path "$stageDir\*" -DestinationPath $zipPath -CompressionLevel Optimal
        $hash = (Get-FileHash $zipPath -Algorithm SHA256).Hash.ToLowerInvariant()
        Set-Content -Path "$zipPath.sha256" -Value "$hash  $zipName" -Encoding Ascii
        Write-Host "Packaged Backend release: $zipPath (SHA256: $hash)"
    }
}
finally {
    Pop-Location
}
