param(
    [ValidateSet("windows-x64-debug", "windows-x64-release")]
    [string]$Preset = "windows-x64-release",
    [switch]$Reconfigure,
    [switch]$RunTests,
    [switch]$SmokeTest,
    [switch]$Package,
    [switch]$Clean,
    [string]$Version = "0.1.0",
    [string]$CertPfxPath = $env:WINDOWS_CERT_PFX_PATH,
    [string]$CertPassword = $env:WINDOWS_CERT_PFX_PASSWORD
)

$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Parent $PSScriptRoot
Push-Location $repoRoot

function Import-MsvcEnv {
    if (Get-Command cl.exe -ErrorAction SilentlyContinue) { return }
    $vsRoots = @(
        "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools",
        "C:\Program Files\Microsoft Visual Studio\2022\Enterprise",
        "C:\Program Files\Microsoft Visual Studio\2022\Professional",
        "C:\Program Files\Microsoft Visual Studio\2022\Community",
        "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools"
    )
    foreach ($root in $vsRoots) {
        $vcvars = Join-Path $root "VC\Auxiliary\Build\vcvars64.bat"
        if (Test-Path $vcvars) {
            cmd /c "`"$vcvars`" && set" | ForEach-Object {
                if ($_ -match "^(.*?)=(.*)$") {
                    Set-Item -Path "env:$($matches[1])" -Value $matches[2]
                }
            }
            return
        }
    }
    throw "Could not locate vcvars64.bat. Run inside a Visual Studio Developer Prompt or install VS C++ BuildTools."
}

function Resolve-VcpkgRoot {
    if ($env:VCPKG_ROOT -and (Test-Path (Join-Path $env:VCPKG_ROOT "scripts\buildsystems\vcpkg.cmake"))) {
        return
    }
    $candidates = @(
        "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\vcpkg",
        "C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\vcpkg",
        "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\vcpkg",
        "C:\vcpkg"
    )
    foreach ($cand in $candidates) {
        if (Test-Path (Join-Path $cand "scripts\buildsystems\vcpkg.cmake")) {
            $env:VCPKG_ROOT = $cand
            return
        }
    }
    throw "VCPKG_ROOT is not set and bundled VS vcpkg was not found."
}

function Invoke-CodeSignIfConfigured([string[]]$Binaries) {
    if ([string]::IsNullOrWhiteSpace($CertPfxPath) -or -not (Test-Path $CertPfxPath)) {
        return
    }
    $signtool = Get-ChildItem "C:\Program Files (x86)\Windows Kits\10\bin" -Recurse -Filter "signtool.exe" -ErrorAction SilentlyContinue |
        Where-Object { $_.FullName -match "\\x64\\" } | Sort-Object FullName -Descending | Select-Object -First 1 -ExpandProperty FullName
    if (-not $signtool) {
        throw "WINDOWS_CERT_PFX_PATH provided, but signtool.exe was not found in Windows Kits 10."
    }
    foreach ($bin in $Binaries) {
        if (Test-Path $bin) {
            & $signtool sign /fd SHA256 /f $CertPfxPath /p $CertPassword /tr "http://timestamp.digicert.com" /td SHA256 $bin
            if ($LASTEXITCODE -ne 0) { throw "signtool failed for $bin" }
        }
    }
}

try {
    Resolve-VcpkgRoot
    Import-MsvcEnv

    $shadercPath = Join-Path $repoRoot "tools\bin\windows\shaderc.exe"
    if (-not (Test-Path $shadercPath)) {
        & (Join-Path $PSScriptRoot "asset_pipeline\fetch_bgfx_tools.ps1") -Platform windows
    }

    $buildDir = Join-Path $repoRoot "build\$Preset"
    if ($Clean -and (Test-Path $buildDir)) {
        Remove-Item $buildDir -Recurse -Force
    }

    $cacheFile = Join-Path $buildDir "CMakeCache.txt"
    if ($Reconfigure -or -not (Test-Path $cacheFile)) {
        cmake --preset $Preset -DVCPKG_MANIFEST_INSTALL=ON
        if ($LASTEXITCODE -ne 0) { throw "CMake configure failed." }
    } else {
        cmake -B $buildDir -DVCPKG_MANIFEST_INSTALL=OFF
        if ($LASTEXITCODE -ne 0) { throw "CMake refresh failed." }
    }

    cmake --build --preset $Preset
    if ($LASTEXITCODE -ne 0) { throw "CMake build failed." }

    if ($RunTests) {
        ctest --preset $Preset --output-on-failure --timeout 120
        if ($LASTEXITCODE -ne 0) { throw "CTest failed." }
    }

    $binDir = Join-Path $buildDir "bin"
    $clientExe = Join-Path $binDir "fps_client.exe"
    $serverExe = Join-Path $binDir "fps_dedicated_server.exe"

    if ($SmokeTest) {
        cmd /c "`"$clientExe`" --smoke-test-frames 10 2>&1"
        if ($LASTEXITCODE -ne 0) { throw "Client smoke test failed with exit code $LASTEXITCODE." }
        if (Test-Path $serverExe) {
            & $serverExe --no-backend --bots 2 --max-ticks 60
            if ($LASTEXITCODE -ne 0) { throw "Dedicated server smoke check failed with exit code $LASTEXITCODE." }
        }
    }

    if ($Package) {
        Invoke-CodeSignIfConfigured @($clientExe, $serverExe)

        $distRoot = Join-Path $repoRoot "dist"
        $stageDir = Join-Path $distRoot "windows-x64\ironline-ops"
        if (Test-Path $stageDir) { Remove-Item $stageDir -Recurse -Force }
        New-Item -ItemType Directory -Force -Path $stageDir | Out-Null

        Copy-Item $clientExe $stageDir -Force
        if (Test-Path $serverExe) { Copy-Item $serverExe $stageDir -Force }
        Get-ChildItem $binDir -Filter "*.dll" -ErrorAction SilentlyContinue | Copy-Item -Destination $stageDir -Force

        $stageAssets = Join-Path $stageDir "assets"
        New-Item -ItemType Directory -Force -Path $stageAssets | Out-Null
        robocopy (Join-Path $repoRoot "assets") $stageAssets /E /XD "compiled\essl" | Out-Null
        if ($LASTEXITCODE -ge 8) { throw "robocopy assets failed with exit code $LASTEXITCODE." }
        $global:LASTEXITCODE = 0

        foreach ($docFile in @("LICENSE", "THIRD_PARTY_NOTICES.md", "README.md")) {
            $srcDoc = Join-Path $repoRoot $docFile
            if (Test-Path $srcDoc) { Copy-Item $srcDoc $stageDir -Force }
        }

        $zipName = "ironline-ops-$Version-windows-x64.zip"
        $zipPath = Join-Path $distRoot $zipName
        if (Test-Path $zipPath) { Remove-Item $zipPath -Force }
        Compress-Archive -Path "$stageDir\*" -DestinationPath $zipPath -CompressionLevel Optimal
        $hash = (Get-FileHash $zipPath -Algorithm SHA256).Hash.ToLowerInvariant()
        Set-Content -Path "$zipPath.sha256" -Value "$hash  $zipName" -Encoding Ascii
        Write-Host "Packaged Windows release: $zipPath (SHA256: $hash)"
    }
}
finally {
    Pop-Location
}
