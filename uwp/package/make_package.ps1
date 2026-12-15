# Packs and signs the UWP build for Xbox Dev Mode, from a Visual Studio developer prompt.
#   make_package.ps1 -Exe build\SCDA.exe [-CodeDll path\SCDA.dll] -Out AppPackages
# Without -CodeDll it is a test package: it installs and starts, then logs that SCDA.dll is missing.
# Out gets SCDA.msix, SCDA.cer (the signing certificate, new each run) and the VCLibs framework package it needs.
param(
    [Parameter(Mandatory)] [string]$Exe,
    [string]$CodeDll,
    [Parameter(Mandatory)] [string]$Out
)
$ErrorActionPreference = "Stop"
$here = $PSScriptRoot
$layout = Join-Path $Out "layout"
Remove-Item -Recurse -Force $layout -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force (Join-Path $layout "Assets") | Out-Null

# the C++ runtime for apps comes as a framework package from the Windows SDK's extension SDKs
$sdkRoot = "${env:ProgramFiles(x86)}\Microsoft SDKs\Windows Kits\10\ExtensionSDKs\Microsoft.VCLibs\14.0\Appx\Retail\x64"
$vclibs = Get-ChildItem $sdkRoot -Filter "Microsoft.VCLibs.x64.14.00.appx" -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $vclibs) { throw "Microsoft.VCLibs.x64.14.00.appx not found under $sdkRoot" }
Add-Type -AssemblyName System.IO.Compression.FileSystem
$zip = [System.IO.Compression.ZipFile]::OpenRead($vclibs.FullName)
$entry = $zip.Entries | Where-Object FullName -eq "AppxManifest.xml"
$reader = New-Object System.IO.StreamReader($entry.Open())
[xml]$vcManifest = $reader.ReadToEnd()
$reader.Close(); $zip.Dispose()
$vcVersion = $vcManifest.Package.Identity.Version
Write-Host "VCLibs $vcVersion"

(Get-Content (Join-Path $here "AppxManifest.xml") -Raw).Replace("@VCLIBS_VERSION@", $vcVersion) |
    Set-Content -Encoding utf8 (Join-Path $layout "AppxManifest.xml")
Copy-Item (Join-Path $here "Assets\*.png") (Join-Path $layout "Assets")
Copy-Item $Exe (Join-Path $layout "SCDA.exe")
if ($CodeDll) { Copy-Item $CodeDll (Join-Path $layout "SCDA.dll") }

$msix = Join-Path $Out "SCDA.msix"
makeappx pack /o /d $layout /p $msix
if ($LASTEXITCODE -ne 0) { throw "makeappx failed" }

# a self-signed certificate whose subject is the manifest's Publisher
$cert = New-SelfSignedCertificate -Type Custom -Subject "CN=SCDA-Xbox" -KeyUsage DigitalSignature `
    -FriendlyName "SCDA Xbox test signing" -CertStoreLocation "Cert:\CurrentUser\My" `
    -TextExtension @("2.5.29.37={text}1.3.6.1.5.5.7.3.3", "2.5.29.19={text}")
$pfx = Join-Path $env:RUNNER_TEMP "scda.pfx"
if (-not $env:RUNNER_TEMP) { $pfx = Join-Path $Out "scda.pfx" }
$password = ConvertTo-SecureString -String "scda" -Force -AsPlainText
Export-PfxCertificate -Cert $cert -FilePath $pfx -Password $password | Out-Null
Export-Certificate -Cert $cert -FilePath (Join-Path $Out "SCDA.cer") | Out-Null
signtool sign /fd SHA256 /a /f $pfx /p scda $msix
if ($LASTEXITCODE -ne 0) { throw "signtool failed" }
Remove-Item $pfx -Force
Copy-Item $vclibs.FullName $Out
Remove-Item -Recurse -Force $layout
Get-ChildItem $Out
