param(
    [ValidateSet("windows", "linux")]
    [string]$Platform = "windows"
)

$ErrorActionPreference = "Stop"
$version = "1.129.8940-496"
$repoRoot = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$outDir = Join-Path $repoRoot "tools\bin\$Platform"
New-Item -ItemType Directory -Force -Path $outDir | Out-Null

if ($Platform -eq "windows") {
    $url = "https://github.com/bkaradzic/bgfx.cmake/releases/download/v$version/bgfx.cmake.binary.windows.v$version.zip"
    $tmpZip = Join-Path $env:TEMP "bgfx.cmake.binary.windows.v$version.zip"
    $tmpDir = Join-Path $env:TEMP "bgfx_tools_extract"
    Write-Host "Downloading $url ..."
    Invoke-WebRequest -Uri $url -OutFile $tmpZip
    Expand-Archive -Path $tmpZip -DestinationPath $tmpDir -Force
    Copy-Item "$tmpDir\bgfx.cmake\bin\shaderc.exe", "$tmpDir\bgfx.cmake\bin\geometryc.exe", "$tmpDir\bgfx.cmake\bin\texturec.exe" $outDir -Force
    Remove-Item $tmpZip, $tmpDir -Recurse -Force -ErrorAction SilentlyContinue
} else {
    $url = "https://github.com/bkaradzic/bgfx.cmake/releases/download/v$version/bgfx.cmake.binary.linux.v$version.tar.gz"
    $tmpTgz = Join-Path $env:TEMP "bgfx.cmake.binary.linux.v$version.tar.gz"
    Write-Host "Downloading $url ..."
    Invoke-WebRequest -Uri $url -OutFile $tmpTgz
    tar -xzf $tmpTgz -C $outDir --strip-components=2 "bgfx.cmake/bin/shaderc" "bgfx.cmake/bin/geometryc" "bgfx.cmake/bin/texturec"
    Remove-Item $tmpTgz -Force -ErrorAction SilentlyContinue
}

Write-Host "Installed bgfx tools ($version) to $outDir"
