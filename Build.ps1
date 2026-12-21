param(
    [string]$EngineRoot = $env:UE_ROOT,
    [switch]$Play,
    [switch]$Test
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
$Launcher = Join-Path $PSScriptRoot 'SimulationGame.exe'
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /target:winexe /optimize+ "/out:$Launcher" "$PSScriptRoot\Tools\Launcher.cs"
if ($LASTEXITCODE -ne 0) { throw 'Failed to build SimulationGame.exe.' }
[IO.File]::WriteAllText("$PSScriptRoot\Binaries\EngineRoot.txt", (Resolve-Path $EngineRoot).Path)
if ($Test) {
    $Log = Join-Path $PSScriptRoot 'Saved\Logs\GarageTest.log'
    $TestName = 'Simulation.Garage.WalkAndUse'
    & "$EngineRoot\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" $Project -game -unattended -nullrhi -nosound -nosplash -nopause -NoP4 "-abslog=$Log" "-ExecCmds=Automation RunTests $TestName" "-TestExit=Automation Test Queue Empty"
    if ($LASTEXITCODE -ne 0 -or !(Select-String -LiteralPath $Log -SimpleMatch "Result={Success}" -Quiet)) {
        throw "Garage test failed or did not run. See $Log"
    }
}
if ($Play) {
    & $Launcher
}
