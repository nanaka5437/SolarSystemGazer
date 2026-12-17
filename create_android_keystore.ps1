param(
    [string]$KeystorePath       = ".\keystore\solarsystemgazer-release.jks",
    [string]$Alias              = "solarsystemgazer",
    [string]$CommonName         = "Solar System Gazer",
    [string]$OrganizationalUnit = "Personal",
    [string]$Organization       = "nanaka5437",
    [string]$Country            = "JP",
    [int]   $ValidityDays       = 10950,   # 30 years
    [string]$JavaHome           = ""
)

$ErrorActionPreference = "Stop"
$repoRoot = $PSScriptRoot

$keytoolCandidates = @()
if ($JavaHome)      { $keytoolCandidates += (Join-Path $JavaHome "bin\keytool.exe") }
if ($env:JAVA_HOME) { $keytoolCandidates += (Join-Path $env:JAVA_HOME "bin\keytool.exe") }
$keytoolCandidates += "C:\Program Files\Android\Android Studio\jbr\bin\keytool.exe"

$keytool = $null
foreach ($c in $keytoolCandidates) {
    if (Test-Path $c) { $keytool = $c; break }
}
if (!$keytool) { throw "keytool.exe not found. Set -JavaHome or JAVA_HOME." }

$propsPath = Join-Path $repoRoot "android-signing.properties"
if (Test-Path $propsPath) { throw "android-signing.properties already exists: $propsPath" }

$keystoreFullPath = if ([System.IO.Path]::IsPathRooted($KeystorePath)) {
    $KeystorePath
} else {
    Join-Path $repoRoot $KeystorePath
}
$keystoreFullPath = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($keystoreFullPath)
if (Test-Path $keystoreFullPath) { throw "Keystore already exists: $keystoreFullPath" }

$storePassword        = Read-Host "Keystore password (min 6 chars)" -AsSecureString
$storePasswordConfirm = Read-Host "Confirm keystore password"       -AsSecureString
$keyPassword          = Read-Host "Key password (min 6 chars)"      -AsSecureString
$keyPasswordConfirm   = Read-Host "Confirm key password"            -AsSecureString

$storePasswordText        = [System.Net.NetworkCredential]::new("", $storePassword).Password
$storePasswordConfirmText = [System.Net.NetworkCredential]::new("", $storePasswordConfirm).Password
$keyPasswordText          = [System.Net.NetworkCredential]::new("", $keyPassword).Password
$keyPasswordConfirmText   = [System.Net.NetworkCredential]::new("", $keyPasswordConfirm).Password

if ($storePasswordText.Length -lt 6) { throw "Keystore password must be at least 6 characters." }
if ($keyPasswordText.Length   -lt 6) { throw "Key password must be at least 6 characters." }
if ($storePasswordText -cne $storePasswordConfirmText) { throw "Keystore passwords do not match." }
if ($keyPasswordText   -cne $keyPasswordConfirmText)   { throw "Key passwords do not match." }

New-Item -ItemType Directory -Force -Path (Split-Path -Parent $keystoreFullPath) | Out-Null

try {
    $env:SSG_KS_PASS  = $storePasswordText
    $env:SSG_KEY_PASS = $keyPasswordText
    & $keytool -genkeypair -v `
        -keystore $keystoreFullPath -storetype JKS `
        -alias $Alias -keyalg RSA -keysize 2048 -validity $ValidityDays `
        -dname "CN=$CommonName, OU=$OrganizationalUnit, O=$Organization, C=$Country" `
        -storepass:env SSG_KS_PASS -keypass:env SSG_KEY_PASS
    if ($LASTEXITCODE -ne 0) { throw "keytool failed (exit $LASTEXITCODE)." }
} finally {
    Remove-Item Env:SSG_KS_PASS  -ErrorAction SilentlyContinue
    Remove-Item Env:SSG_KEY_PASS -ErrorAction SilentlyContinue
}

$content = "storeFile=$KeystorePath`nstorePassword=$storePasswordText`nkeyAlias=$Alias`nkeyPassword=$keyPasswordText`n"
[System.IO.File]::WriteAllText($propsPath, $content, [System.Text.UTF8Encoding]::new($false))

Write-Host "Created keystore : $keystoreFullPath"
Write-Host "Created          : $propsPath"
Write-Host "Keep both private. Do NOT commit them."
