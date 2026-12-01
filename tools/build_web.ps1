param(
    [switch]$Reconfigure,
    [switch]$Package,
    [switch]$Serve,
    [switch]$Clean,
    [int]$Port = 8770,
    [string]$Version = "0.1.0"
)

$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Parent $PSScriptRoot
Push-Location $repoRoot

function Resolve-VcpkgRoot {
    if ($env:VCPKG_ROOT -and (Test-Path (Join-Path $env:VCPKG_ROOT "scripts\buildsystems\vcpkg.cmake"))) {
        return
    }
    foreach ($cand in @(
        "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\vcpkg",
        "C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\vcpkg",
        "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\vcpkg",
        "C:\vcpkg"
    )) {
        if (Test-Path (Join-Path $cand "scripts\buildsystems\vcpkg.cmake")) {
            $env:VCPKG_ROOT = $cand
            return
        }
    }
    throw "VCPKG_ROOT is not set and vcpkg.cmake was not found."
}

function Resolve-Emsdk {
    if ($env:EMSDK -and (Test-Path (Join-Path $env:EMSDK "emsdk_env.bat"))) {
        return $env:EMSDK
    }
    foreach ($cand in @("C:\emsdk", (Join-Path $env:USERPROFILE "emsdk"))) {
        if (Test-Path (Join-Path $cand "emsdk_env.bat")) {
            $env:EMSDK = $cand
            return $cand
        }
    }
    throw "EMSDK is not set and C:\emsdk was not found. Install Emscripten SDK 3.1.64 first."
}

try {
    Resolve-VcpkgRoot
    $emsdk = Resolve-Emsdk

    $shaderc = Join-Path $repoRoot "tools\bin\windows\shaderc.exe"
    if (-not (Test-Path $shaderc)) {
        & (Join-Path $PSScriptRoot "asset_pipeline\fetch_bgfx_tools.ps1") -Platform windows
    }

    $preset = "web-wasm-release"
    $buildDir = Join-Path $repoRoot "build\$preset"
    if ($Clean -and (Test-Path $buildDir)) {
        Remove-Item $buildDir -Recurse -Force
    }

    $emsdkBat = Join-Path $emsdk "emsdk_env.bat"
    if ($Reconfigure -or -not (Test-Path (Join-Path $buildDir "CMakeCache.txt"))) {
        cmd /c "call `"$emsdkBat`" && cmake --preset $preset -DVCPKG_MANIFEST_INSTALL=ON"
        if ($LASTEXITCODE -ne 0) { throw "WebAssembly CMake configure failed." }
    }

    cmd /c "call `"$emsdkBat`" && cmake --build --preset $preset"
    if ($LASTEXITCODE -ne 0) { throw "WebAssembly build failed." }

    $binDir = Join-Path $buildDir "bin"
    $wasmFile = Join-Path $binDir "fps_client.wasm"
    $nodeExe = Get-ChildItem (Join-Path $emsdk "node") -Recurse -Filter "node.exe" -ErrorAction SilentlyContinue | Select-Object -First 1 -ExpandProperty FullName
    if (-not $nodeExe) { $nodeExe = (Get-Command node -ErrorAction SilentlyContinue).Source }
    if ($nodeExe -and (Test-Path $wasmFile)) {
        & $nodeExe -e "const fs=require('fs'); const b=fs.readFileSync(process.argv[1]); if(!WebAssembly.validate(b)) process.exit(1); console.log('Validated WebAssembly module:', b.length, 'bytes');" $wasmFile
        if ($LASTEXITCODE -ne 0) { throw "WebAssembly.validate failed for $wasmFile" }
    }

    if ($Package) {
        $distRoot = Join-Path $repoRoot "dist"
        $stageDir = Join-Path $distRoot "web"
        if (Test-Path $stageDir) { Remove-Item $stageDir -Recurse -Force }
        New-Item -ItemType Directory -Force -Path $stageDir | Out-Null

        foreach ($f in @("fps_client.html", "fps_client.js", "fps_client.wasm", "fps_client.data", "net_transport.js", "favicon.ico", "icon-192.png", "icon-512.png", "manifest.webmanifest")) {
            $src = Join-Path $binDir $f
            if (Test-Path $src) { Copy-Item $src $stageDir -Force }
        }
        Copy-Item (Join-Path $binDir "fps_client.html") (Join-Path $stageDir "index.html") -Force
        foreach ($doc in @("LICENSE", "THIRD_PARTY_NOTICES.md")) {
            $d = Join-Path $repoRoot $doc
            if (Test-Path $d) { Copy-Item $d $stageDir -Force }
        }

        $zipName = "ironline-ops-$Version-web-wasm.zip"
        $zipPath = Join-Path $distRoot $zipName
        if (Test-Path $zipPath) { Remove-Item $zipPath -Force }
        Compress-Archive -Path "$stageDir\*" -DestinationPath $zipPath -CompressionLevel Optimal
        $hash = (Get-FileHash $zipPath -Algorithm SHA256).Hash.ToLowerInvariant()
        Set-Content -Path "$zipPath.sha256" -Value "$hash  $zipName" -Encoding Ascii
        Write-Host "Packaged WebAssembly release: $zipPath (SHA256: $hash)"
    }

    if ($Serve) {
        $pyExe = Get-ChildItem (Join-Path $emsdk "python") -Recurse -Filter "python.exe" -ErrorAction SilentlyContinue | Select-Object -First 1 -ExpandProperty FullName
        if (-not $pyExe) { $pyExe = (Get-Command python).Source }
        Write-Host "Serving Ironline Ops WebAssembly at http://127.0.0.1:$Port/fps_client.html (Ctrl+C to stop)"
        & $pyExe -u -c "import functools, http.server; H = functools.partial(http.server.SimpleHTTPRequestHandler, directory=r'$binDir'); H.extensions_map = {**http.server.SimpleHTTPRequestHandler.extensions_map, '.wasm': 'application/wasm', '.js': 'application/javascript', '.data': 'application/octet-stream'}; http.server.ThreadingHTTPServer(('127.0.0.1', $Port), H).serve_forever()"
    }
}
finally {
    Pop-Location
}
