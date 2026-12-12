param(
    [string]$QtVersion         = "6.11.1",
    [string]$NdkVersion        = "27.2.12479018",
    [string]$BuildToolsVersion = "36.0.0",
    [string]$QtRoot            = "C:\Qt",
    [string]$AndroidSdkRoot    = "$env:LOCALAPPDATA\Android\Sdk",
    [string]$JavaHome          = "C:\Program Files\Android\Android Studio\jbr",
    [string]$HostQtPath        = "",
    [string]$CMakePath         = "",
    [string]$NinjaPath         = ""
)

$ErrorActionPreference = "Stop"
$repoRoot = $PSScriptRoot

# ── Signing（任意。android-signing.properties が無ければ未署名でビルド）─────────
$signEnabled = $false
$signingPropsPath = Join-Path $repoRoot "android-signing.properties"
if (Test-Path $signingPropsPath) {
    $signing = @{}
    Get-Content $signingPropsPath | ForEach-Object {
        if ($_ -match '^\s*([^#][^=]*)=(.*)$') { $signing[$matches[1].Trim()] = $matches[2] }
    }
    foreach ($k in @("storeFile", "keyAlias", "storePassword", "keyPassword")) {
        if ([string]::IsNullOrWhiteSpace($signing[$k])) {
            throw "$k missing in android-signing.properties."
        }
    }
    $storeFile = $signing.storeFile
    if (![System.IO.Path]::IsPathRooted($storeFile)) {
        $storeFile = Join-Path $repoRoot $storeFile
    }
    $storeFile = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($storeFile)
    if (!(Test-Path $storeFile)) { throw "Keystore not found: $storeFile" }
    $signEnabled = $true
} else {
    Write-Host "android-signing.properties not found -> building UNSIGNED release."
    Write-Host "（署名付きにするには .\create_android_keystore.ps1 を実行してください）"
}

# ── Toolchain ──────────────────────────────────────────────────────────────
$buildDir = Join-Path $repoRoot "build-android-release"
$qtPrefix = Join-Path $QtRoot "$QtVersion\android_arm64_v8a"
$hostQtCandidates = @(
    (Join-Path $QtRoot "$QtVersion\mingw_64"),
    (Join-Path $QtRoot "$QtVersion\msvc2022_64"),
    (Join-Path $QtRoot "$QtVersion\llvm-mingw_64")
)
if (!$HostQtPath) {
    foreach ($c in $hostQtCandidates) {
        if (Test-Path "$c\lib\cmake\Qt6\Qt6Config.cmake") { $HostQtPath = $c; break }
    }
}
$cmake = if ($CMakePath) { $CMakePath } elseif (Test-Path "$QtRoot\Tools\CMake_64\bin\cmake.exe") { "$QtRoot\Tools\CMake_64\bin\cmake.exe" } else { "cmake.exe" }
$ninja = if ($NinjaPath) { $NinjaPath } elseif (Test-Path "$QtRoot\Tools\Ninja\ninja.exe") { "$QtRoot\Tools\Ninja\ninja.exe" } else { "ninja.exe" }

$env:JAVA_HOME        = $JavaHome
$env:ANDROID_SDK_ROOT = $AndroidSdkRoot
$env:ANDROID_NDK_ROOT = "$env:ANDROID_SDK_ROOT\ndk\$NdkVersion"
$env:Path             = "$env:JAVA_HOME\bin;$env:ANDROID_SDK_ROOT\platform-tools;$env:Path"

# androiddeployqt には署名させず未署名 APK を作り、後段で apksigner で署名する
Remove-Item Env:QT_ANDROID_KEYSTORE_PATH -ErrorAction SilentlyContinue

# build-tools の場所（zipalign / apksigner 用 — ビルド前に事前検証）
$buildTools = Join-Path $AndroidSdkRoot "build-tools\$BuildToolsVersion"
$zipalign   = Join-Path $buildTools "zipalign.exe"
$apksigner  = Join-Path $buildTools "apksigner.bat"

if (!(Test-Path "$qtPrefix\lib\cmake\Qt6\qt.toolchain.cmake")) { throw "Qt Android kit not found: $qtPrefix" }
if (!(Test-Path $env:ANDROID_NDK_ROOT))                        { throw "NDK not found: $env:ANDROID_NDK_ROOT" }
if ($signEnabled) {
    if (!(Test-Path $zipalign))  { throw "zipalign not found: $zipalign" }
    if (!(Test-Path $apksigner)) { throw "apksigner not found: $apksigner" }
}

# ── Configure ──────────────────────────────────────────────────────────────
$configureArgs = @(
    "-S", $repoRoot, "-B", $buildDir, "-G", "Ninja", "-Wno-dev",
    "-DCMAKE_TOOLCHAIN_FILE=$qtPrefix\lib\cmake\Qt6\qt.toolchain.cmake",
    "-DANDROID_ABI=arm64-v8a", "-DANDROID_PLATFORM=latest",
    "-DANDROID_SDK_ROOT=$env:ANDROID_SDK_ROOT",
    "-DANDROID_NDK_ROOT=$env:ANDROID_NDK_ROOT",
    "-DSSG_ANDROID_BUILD_TOOLS=$BuildToolsVersion",
    "-DCMAKE_MAKE_PROGRAM=$ninja",
    "-DCMAKE_BUILD_TYPE=Release"
)
if ($HostQtPath) { $configureArgs += "-DQT_HOST_PATH=$HostQtPath" }

& $cmake @configureArgs
if ($LASTEXITCODE -ne 0) { throw "CMake configure failed (exit $LASTEXITCODE)." }

# ── Clean stale artefacts ──────────────────────────────────────────────────
$apkDir = Join-Path $buildDir "android-build\build\outputs\apk\release"
foreach ($p in @(
    (Join-Path $buildDir "android-build\libs"),
    (Join-Path $buildDir "android-build\build\intermediates\merged_native_libs"),
    (Join-Path $buildDir "android-build\build\intermediates\stripped_native_libs"),
    $apkDir)) {
    if (Test-Path $p) { Remove-Item -LiteralPath $p -Recurse -Force }
}

# ── Build ──────────────────────────────────────────────────────────────────
& $cmake --build $buildDir
if ($LASTEXITCODE -ne 0) { throw "Release build failed (exit $LASTEXITCODE)." }

# ── Locate the unsigned APK androiddeployqt produced ────────────────────────
$unsignedApk = Join-Path $apkDir "android-build-release-unsigned.apk"
if (!(Test-Path $unsignedApk)) {
    $alt = Join-Path $apkDir "android-build-release.apk"
    if (Test-Path $alt) { $unsignedApk = $alt }
}
if (!(Test-Path $unsignedApk)) {
    throw "Release APK was not created."
}

if (-not $signEnabled) {
    $dest = Join-Path $buildDir "SolarSystemGazer-release-unsigned.apk"
    Copy-Item -LiteralPath $unsignedApk -Destination $dest -Force
    Write-Host "Release APK (UNSIGNED): $dest"
    exit 0
}

# ── zipalign + apksigner で署名（パスワードは env: 経由で安全に渡す） ────────
$aligned = Join-Path $buildDir "SolarSystemGazer-aligned.apk"
$signed  = Join-Path $buildDir "SolarSystemGazer-release.apk"
if (Test-Path $aligned) { Remove-Item -LiteralPath $aligned -Force }
if (Test-Path $signed)  { Remove-Item -LiteralPath $signed  -Force }

& $zipalign -f -p 4 $unsignedApk $aligned
if ($LASTEXITCODE -ne 0) { throw "zipalign failed (exit $LASTEXITCODE)." }

try {
    $env:SSG_KS_PASS  = $signing.storePassword
    $env:SSG_KEY_PASS = $signing.keyPassword
    & $apksigner sign `
        --ks $storeFile `
        --ks-key-alias $signing.keyAlias `
        --ks-pass "env:SSG_KS_PASS" `
        --key-pass "env:SSG_KEY_PASS" `
        --out $signed $aligned
    if ($LASTEXITCODE -ne 0) { throw "apksigner sign failed (exit $LASTEXITCODE)." }
} finally {
    Remove-Item Env:SSG_KS_PASS  -ErrorAction SilentlyContinue
    Remove-Item Env:SSG_KEY_PASS -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath $aligned -Force -ErrorAction SilentlyContinue
}

& $apksigner verify --print-certs $signed
if ($LASTEXITCODE -ne 0) { throw "apksigner verify failed (exit $LASTEXITCODE)." }

Write-Host "Signed release APK: $signed"
exit 0
