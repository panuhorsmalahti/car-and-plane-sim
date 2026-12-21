param(
    [string]$EngineRoot = $env:UE_ROOT,
    [switch]$Play
)
$ErrorActionPreference = 'Stop'
$Project = Join-Path $PSScriptRoot 'SimulationGame.uproject'
$Version = (Get-Content -Raw $Project | ConvertFrom-Json).EngineAssociation
if (!$EngineRoot) {
    $Candidates = @(
        "$env:USERPROFILE\Epic Games\UE_$Version"
        Get-ItemPropertyValue "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$Version" InstalledDirectory -ErrorAction SilentlyContinue
        "$env:ProgramFiles\Epic Games\UE_$Version"
    )
    $EngineRoot = $Candidates | Where-Object {
        $_ -and (Test-Path -LiteralPath "$_\Engine\Build\BatchFiles\Build.bat")
    } | Select-Object -First 1
    if (!$EngineRoot) { throw "Unreal Engine $Version missing. Supply -EngineRoot with the UE_$Version directory." }
}
$Build = Join-Path $EngineRoot 'Engine\Build\BatchFiles\Build.bat'
if (!(Test-Path -LiteralPath $Build)) {
    throw "Unreal build tools missing at $Build."
}
& $Build SimulationGameEditor Win64 Development "-Project=$Project" -WaitMutex
if ($LASTEXITCODE -ne 0) { throw "Editor build failed with exit code $LASTEXITCODE." }
if ($Play) {
    & "$EngineRoot\Engine\Binaries\Win64\UnrealEditor.exe" $Project -game -windowed -log
}
