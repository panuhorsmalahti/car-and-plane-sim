# Fetches Intel's XeSS plugin for this Unreal version into Plugins/XeSS, where the game finds it by itself.
# The game runs without it; Settings > Graphics > Upscaler then offers only Unreal's own.
# By downloading you accept Intel's licence, kept in Plugins/XeSS/Licenses.
param([string]$Archive)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$Release = 'v3.2.2'
$Name = "XeSS_UE5.9_Plugin_$Release.zip"
$Sum = '21dce073872a87569b375204a1ccf5670fff8ce78f717f072f138ea396e18968'
$Root = Split-Path $PSScriptRoot
$Target = Join-Path $Root 'Plugins\XeSS'
if (Test-Path -LiteralPath $Target) { Write-Host "Already there: $Target"; exit 0 }
if (!$Archive) {
    $Folder = Join-Path $Root 'Intermediate\XeSS'
    New-Item -ItemType Directory -Force $Folder | Out-Null
    $Archive = Join-Path $Folder $Name
    if (!(Test-Path -LiteralPath $Archive)) {
        Write-Host "Downloading $Name (252 MB)"
        [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
        Invoke-WebRequest -UseBasicParsing "https://github.com/GameTechDev/XeSSUnrealPlugin/releases/download/$Release/$Name" -OutFile $Archive
    }
}
if ((Get-FileHash -LiteralPath $Archive -Algorithm SHA256).Hash -ne $Sum) { throw "$Archive is not the file Intel published. Delete it and try again." }
Add-Type -AssemblyName System.IO.Compression.FileSystem
[IO.Compression.ZipFile]::ExtractToDirectory($Archive, $Target)
Write-Host "Installed $Target"
