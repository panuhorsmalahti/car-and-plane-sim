param(
    [string]$EngineRoot = $env:UE_ROOT,
    [switch]$Play
)
$ErrorActionPreference = 'Stop'
if (!$EngineRoot) {
    $EngineRoot = Get-ItemPropertyValue 'HKLM:\SOFTWARE\EpicGames\Unreal Engine\5.7' InstalledDirectory -ErrorAction SilentlyContinue
}
if (!$EngineRoot) { $EngineRoot = "$env:ProgramFiles\Epic Games\UE_5.7" }
$Build = Join-Path $EngineRoot 'Engine\Build\BatchFiles\Build.bat'
if (!(Test-Path -LiteralPath $Build)) {
    throw "Unreal Engine 5.7 build tools missing at $Build. Supply -EngineRoot with the UE_5.7 directory."
}
$Project = Join-Path $PSScriptRoot 'SimulationGame.uproject'
& $Build SimulationGameEditor Win64 Development "-Project=$Project" -WaitMutex
if ($LASTEXITCODE -ne 0) { throw "Editor build failed with exit code $LASTEXITCODE." }
if ($Play) {
    & "$EngineRoot\Engine\Binaries\Win64\UnrealEditor.exe" $Project -game -windowed -log
}
