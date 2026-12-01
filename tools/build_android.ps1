param(
    [ValidateSet("apk", "aab", "both")]
    [string]$Format = "apk",
    [switch]$DebugSign,
    [switch]$Package,
    [switch]$Install,
    [switch]$Clean,
    [string]$DeviceSerial,
    [string]$Version = "0.1.0",
    [string]$KeystorePath = $env:ANDROID_KEYSTORE_PATH,
    [string]$KeystorePassword = $env:ANDROID_KEYSTORE_PASSWORD,
    [string]$KeyAlias = $env:ANDROID_KEY_ALIAS,
    [string]$KeyPassword = $env:ANDROID_KEY_PASSWORD
)

$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Parent $PSScriptRoot
Push-Location $repoRoot

function Resolve-VcpkgRoot {
    if ($env:VCPKG_ROOT -and (Test-Path (Join-Path $env:VCPKG_ROOT "scripts\buildsystems\vcpkg.cmake"))) { return }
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

function Resolve-Jdk17 {
    if ($env:JAVA_HOME -and (Test-Path (Join-Path $env:JAVA_HOME "bin\java.exe"))) {
        $verOut = & (Join-Path $env:JAVA_HOME "bin\java.exe") -version 2>&1 | Out-String
        if ($verOut -match '"17\.') {
            $env:PATH = "$(Join-Path $env:JAVA_HOME 'bin');$env:PATH"
            return
        }
    }
    $cand = Get-ChildItem "C:\Program Files\Microsoft\jdk-17*","C:\Program Files\Eclipse Adoptium\jdk-17*","C:\Program Files\Java\jdk-17*" -Directory -ErrorAction SilentlyContinue | Select-Object -First 1 -ExpandProperty FullName
    if ($cand) {
        $env:JAVA_HOME = $cand
        $env:PATH = "$(Join-Path $cand 'bin');$env:PATH"
        return
    }
    throw "JDK 17 is required for Android Gradle 8.7 / AGP 8.5.2. Set JAVA_HOME to JDK 17."
}

function Resolve-AndroidSdkAndNdk {
    if (-not $env:ANDROID_HOME) {
        foreach ($cand in @("C:\Android", (Join-Path $env:LOCALAPPDATA "Android\Sdk"))) {
            if (Test-Path $cand) { $env:ANDROID_HOME = $cand; break }
        }
    }
    if (-not $env:ANDROID_HOME -or -not (Test-Path $env:ANDROID_HOME)) {
        throw "ANDROID_HOME is not set and Android SDK was not found."
    }
    $env:ANDROID_SDK_ROOT = $env:ANDROID_HOME

    if (-not $env:ANDROID_NDK_HOME -or -not (Test-Path $env:ANDROID_NDK_HOME)) {
        $pref = Join-Path $env:ANDROID_HOME "ndk\26.3.11579264"
        if (Test-Path $pref) {
            $env:ANDROID_NDK_HOME = $pref
        } else {
            $anyNdk = Get-ChildItem (Join-Path $env:ANDROID_HOME "ndk") -Directory -ErrorAction SilentlyContinue | Sort-Object Name -Descending | Select-Object -First 1 -ExpandProperty FullName
            if ($anyNdk) { $env:ANDROID_NDK_HOME = $anyNdk }
        }
    }
    if (-not $env:ANDROID_NDK_HOME -or -not (Test-Path $env:ANDROID_NDK_HOME)) {
        throw "ANDROID_NDK_HOME (r26+) was not found under $env:ANDROID_HOME\ndk."
    }
}

function Ensure-SdlJavaSources([string]$AndroidDir) {
    $javaRoot = Join-Path $AndroidDir "app\src\main\java"
    $sdlActivity = Join-Path $javaRoot "org\libsdl\app\SDLActivity.java"
    if (Test-Path $sdlActivity) { return }

    New-Item -ItemType Directory -Force -Path $javaRoot | Out-Null
    $cachedTgz = Get-ChildItem "$env:LOCALAPPDATA\vcpkg\downloads" -Filter "libsdl-org-SDL-release-3.*.tar.gz" -ErrorAction SilentlyContinue | Sort-Object Name -Descending | Select-Object -First 1 -ExpandProperty FullName
    $tmpTgz = $null
    if (-not $cachedTgz) {
        $tmpTgz = Join-Path $env:TEMP "SDL-release-3.4.8.tar.gz"
        Write-Host "Fetching SDL3 3.4.8 Android Java sources..."
        Invoke-WebRequest -Uri "https://github.com/libsdl-org/SDL/archive/refs/tags/release-3.4.8.tar.gz" -OutFile $tmpTgz
        $cachedTgz = $tmpTgz
    }
    tar -xf $cachedTgz -C $javaRoot --strip-components=6 "SDL-release-3.4.8/android-project/app/src/main/java/org/libsdl/app"
    if ($tmpTgz -and (Test-Path $tmpTgz)) { Remove-Item $tmpTgz -Force -ErrorAction SilentlyContinue }
    if (-not (Test-Path $sdlActivity)) { throw "Failed to bootstrap org.libsdl.app Java sources." }
}

function Resolve-GradleBin([string]$AndroidDir) {
    $gradlew = Join-Path $AndroidDir "gradlew.bat"
    if (Test-Path $gradlew) { return $gradlew }
    foreach ($cand in @("C:\Gradle\gradle-8.7\bin\gradle.bat", (Get-Command gradle -ErrorAction SilentlyContinue).Source)) {
        if ($cand -and (Test-Path $cand)) { return $cand }
    }
    throw "Gradle 8.7+ not found. Install Gradle 8.7 or add gradle wrapper to $AndroidDir."
}

try {
    Resolve-VcpkgRoot
    Resolve-Jdk17
    Resolve-AndroidSdkAndNdk

    $shaderc = Join-Path $repoRoot "tools\bin\windows\shaderc.exe"
    if (-not (Test-Path $shaderc)) {
        & (Join-Path $PSScriptRoot "asset_pipeline\fetch_bgfx_tools.ps1") -Platform windows
    }

    $androidDir = Join-Path $repoRoot "game\platforms\android"
    Ensure-SdlJavaSources $androidDir

    $cmakeExe = (Get-Command cmake -ErrorAction Stop).Source
    $cmakeRoot = (Split-Path -Parent (Split-Path -Parent $cmakeExe)) -replace '\\', '/'
    $sdkSlash = $env:ANDROID_HOME -replace '\\', '/'
    Set-Content -Path (Join-Path $androidDir "local.properties") -Value "sdk.dir=$sdkSlash`ncmake.dir=$cmakeRoot`n" -Encoding Ascii

    if ($Clean) {
        foreach ($cleanTarget in @(".cxx", "app\.cxx", "app\build", "build")) {
            $p = Join-Path $androidDir $cleanTarget
            if (Test-Path $p) { Remove-Item $p -Recurse -Force }
        }
    }

    $hasReleaseKey = (-not [string]::IsNullOrWhiteSpace($KeystorePath)) -and (Test-Path $KeystorePath)
    if ($hasReleaseKey) {
        $env:ANDROID_KEYSTORE_PATH = (Resolve-Path $KeystorePath).Path
        $env:ANDROID_KEYSTORE_PASSWORD = $KeystorePassword
        $env:ANDROID_KEY_ALIAS = $KeyAlias
        $env:ANDROID_KEY_PASSWORD = if ($KeyPassword) { $KeyPassword } else { $KeystorePassword }
    } else {
        Remove-Item Env:ANDROID_KEYSTORE_PATH -ErrorAction SilentlyContinue
    }

    $gradleBin = Resolve-GradleBin $androidDir
    [string[]]$gradleTasks = switch ($Format) {
        "apk"  { @("assembleRelease") }
        "aab"  { @("bundleRelease") }
        "both" { @("assembleRelease", "bundleRelease") }
    }
    [string[]]$gradleArgs = @("-p", $androidDir) + $gradleTasks + @("--console=plain", "--no-daemon")
    & $gradleBin $gradleArgs
    if ($LASTEXITCODE -ne 0) { throw "Android Gradle build failed." }

    $buildToolsDir = Get-ChildItem (Join-Path $env:ANDROID_HOME "build-tools") -Directory | Sort-Object Name -Descending | Select-Object -First 1 -ExpandProperty FullName
    $apksigner = Join-Path $buildToolsDir "apksigner.bat"
    $zipalign = Join-Path $buildToolsDir "zipalign.exe"

    $distDir = Join-Path $repoRoot "dist\android"
    if ($Package -or $Install -or $DebugSign) {
        New-Item -ItemType Directory -Force -Path $distDir | Out-Null
    }

    $finalApk = $null
    if ($Format -in @("apk", "both")) {
        $apkOutDir = Join-Path $androidDir "app\build\outputs\apk\release"
        $signedBuilt = Join-Path $apkOutDir "app-release.apk"
        $unsignedBuilt = Join-Path $apkOutDir "app-release-unsigned.apk"

        if (Test-Path $signedBuilt) {
            $finalApk = Join-Path $distDir "ironline-ops-$Version-android-arm64.apk"
            Copy-Item $signedBuilt $finalApk -Force
        } elseif (Test-Path $unsignedBuilt) {
            if ($DebugSign) {
                $ksDir = Join-Path $env:USERPROFILE ".android"
                New-Item -ItemType Directory -Force -Path $ksDir | Out-Null
                $debugKs = Join-Path $ksDir "debug.keystore"
                if (-not (Test-Path $debugKs)) {
                    $keytool = Join-Path $env:JAVA_HOME "bin\keytool.exe"
                    & $keytool -genkeypair -v -keystore $debugKs -storepass android -alias androiddebugkey -keypass android -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=Android Debug,O=Android,C=US"
                }
                $aligned = Join-Path $apkOutDir "app-release-aligned.apk"
                $signedDbg = Join-Path $apkOutDir "app-release-signed.apk"
                & $zipalign -f -p 4 $unsignedBuilt $aligned
                if ($LASTEXITCODE -ne 0) { throw "zipalign failed." }
                & $apksigner sign --ks $debugKs --ks-pass "pass:android" --ks-key-alias "androiddebugkey" --key-pass "pass:android" --out $signedDbg $aligned
                if ($LASTEXITCODE -ne 0) { throw "apksigner debug signing failed." }
                Remove-Item $aligned -Force -ErrorAction SilentlyContinue
                $finalApk = Join-Path $distDir "ironline-ops-$Version-android-arm64-debugsigned.apk"
                Copy-Item $signedDbg $finalApk -Force
            } else {
                $finalApk = Join-Path $distDir "ironline-ops-$Version-android-arm64-unsigned.apk"
                Copy-Item $unsignedBuilt $finalApk -Force
            }
        }

        if ($finalApk -and (Test-Path $finalApk) -and ($hasReleaseKey -or $DebugSign)) {
            & $apksigner verify --print-certs $finalApk
            if ($LASTEXITCODE -ne 0) { throw "APK signature verification failed." }
        }
    }

    $finalAab = $null
    if ($Format -in @("aab", "both")) {
        $aabOutDir = Join-Path $androidDir "app\build\outputs\bundle\release"
        $aabBuilt = Join-Path $aabOutDir "app-release.aab"
        if (Test-Path $aabBuilt) {
            $suffix = if ($hasReleaseKey) { "" } else { "-unsigned" }
            $finalAab = Join-Path $distDir "ironline-ops-$Version-android-arm64$suffix.aab"
            Copy-Item $aabBuilt $finalAab -Force
        }
    }

    if ($Package) {
        foreach ($art in @($finalApk, $finalAab)) {
            if ($art -and (Test-Path $art)) {
                $hash = (Get-FileHash $art -Algorithm SHA256).Hash.ToLowerInvariant()
                $name = Split-Path -Leaf $art
                Set-Content -Path "$art.sha256" -Value "$hash  $name" -Encoding Ascii
                Write-Host "Packaged Android artifact: $art (SHA256: $hash)"
            }
        }
    }

    if ($Install) {
        if (-not $finalApk -or -not (Test-Path $finalApk)) {
            throw "No APK found to install. Pass -Format apk or both (and -DebugSign if no release keystore)."
        }
        $adb = Join-Path $env:ANDROID_HOME "platform-tools\adb.exe"
        [string[]]$adbBase = if ($DeviceSerial) { @("-s", $DeviceSerial) } else { @() }
        & $adb ($adbBase + @("install", "-r", $finalApk))
        if ($LASTEXITCODE -ne 0) { throw "adb install failed." }
        & $adb ($adbBase + @("shell", "am", "start", "-n", "com.ironlineops.game/.FpsActivity"))
    }
}
finally {
    Pop-Location
}
