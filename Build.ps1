param(
    [string]$EngineRoot = $env:UE_ROOT,
    [switch]$Play,
    [switch]$Test,
    [switch]$TestDrive,
    [switch]$TestLake,
    [switch]$TestTrack,
    [switch]$TestMenu,
    [switch]$TestCareer,
    [switch]$TestRace,
    [switch]$TestMap,
    [switch]$TestDamage,
    [switch]$TestShaders,
    [switch]$TestSound,
    [switch]$TestResolution,
    [switch]$TestWorld,
    [switch]$TestTraffic,
    [switch]$TestCold,
    [switch]$TestFlight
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
$Bin = "$PSScriptRoot\Binaries\Win64"
$Required = @("$Bin\SimFlight.dll","$Bin\JSBSim.dll","$Bin\FlightCheck.exe","$Bin\CircuitCheck.exe",
    "$Bin\FlightData\aircraft\B738\B738.xml","$Bin\FlightData\engine\CFM56.xml",
    "$Bin\FlightData\engine\direct.xml","$PSScriptRoot\Intermediate\BridgeBuild\Release\SimFlight.lib")
$Sources = Get-Item "$PSScriptRoot\Tools\PrepareFlight.ps1","$PSScriptRoot\Tools\Flight\*"
if (($Required | Where-Object { !(Test-Path $_) }) -or
    ($Sources | Where-Object { $_.LastWriteTime -gt (Get-Item "$Bin\FlightData\aircraft\B738\B738.xml").LastWriteTime })) {
    & "$PSScriptRoot\Tools\PrepareFlight.ps1"
}
if ($TestFlight) {
    & "$Bin\FlightCheck.exe" "$Bin\FlightData"
    if ($LASTEXITCODE) { throw 'Native flight test failed' }
    & "$Bin\FlightFigures.exe" "$Bin\FlightData"
    if ($LASTEXITCODE) { throw 'The 737 strays from its published figures' }
    & "$Bin\CircuitCheck.exe" "$Bin\FlightData"
    if ($LASTEXITCODE) { throw 'Runway circuit failed' }
    & "$Bin\CircuitCheck.exe" "$Bin\FlightData" stand
    if ($LASTEXITCODE) { throw 'Hangar circuit failed' }
    & "$Bin\CircuitCheck.exe" "$Bin\FlightData" stand wet
    if ($LASTEXITCODE) { throw 'Wet hangar circuit failed' }
}
& $Build SimulationGameEditor Win64 Development "-Project=$Project" -WaitMutex
if ($LASTEXITCODE -ne 0) { throw "Editor build failed with exit code $LASTEXITCODE." }
$Launcher = Join-Path $PSScriptRoot 'SimulationGame.exe'
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /target:winexe /optimize+ "/out:$Launcher" "$PSScriptRoot\Tools\Launcher.cs"
if ($LASTEXITCODE -ne 0) { throw 'Failed to build SimulationGame.exe.' }
[IO.File]::WriteAllText("$PSScriptRoot\Binaries\EngineRoot.txt", (Resolve-Path $EngineRoot).Path)
function Invoke-SimulationCheck($TestName, $Map, $LogName, $Device = @('-nullrhi','-nosound')) {
    $Log = Join-Path $PSScriptRoot "Saved\Logs\$LogName.log"
    & "$EngineRoot\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" $Project $Map -game -unattended @Device -nosplash -nopause -NoP4 "-abslog=$Log" "-ExecCmds=Automation RunTests $TestName" "-TestExit=Automation Test Queue Empty"
    if ($LASTEXITCODE -ne 0 -or !(Select-String -LiteralPath $Log -Pattern ("Result=\{Success\}.*Path=\{" + [regex]::Escape($TestName) + "\}") -Quiet)) {
        throw "$TestName failed or did not run. See $Log"
    }
}
if ($Test) { Invoke-SimulationCheck 'Simulation.Garage.WalkAndUse' '/Engine/Maps/Entry' 'GarageTest' }
if ($TestLake) { Invoke-SimulationCheck 'Simulation.Helsinki.Lake' '/Engine/Maps/Entry?Lake' 'LakeTest' }
if ($TestRace) { Invoke-SimulationCheck 'Simulation.Race.Ahvenisto' '/Engine/Maps/Entry?Track?Race' 'RaceTest'; Invoke-SimulationCheck 'Simulation.Race.Weekend' '/Engine/Maps/Entry?Track?Race' 'WeekendTest' }
if ($TestMap) { Invoke-SimulationCheck 'Simulation.Map.World' '/Engine/Maps/Entry?Track' 'MapTest' }
if ($TestDamage) { Invoke-SimulationCheck 'Simulation.Damage.Crush' '/Engine/Maps/Entry?Drive' 'CrushTest' }
if ($TestDamage) { Invoke-SimulationCheck 'Simulation.Damage.Crash' '/Engine/Maps/Entry?Drive' 'CrashTest' }
if ($TestShaders) { Invoke-SimulationCheck 'Simulation.Menu.Shaders' '/Engine/Maps/Entry?Drive' 'ShaderTest' @('-RenderOffscreen','-ResX=1600','-ResY=900','-Rehearse','-nosound') }
if ($TestResolution) { Invoke-SimulationCheck 'Simulation.Performance.Resolution' '/Engine/Maps/Entry?Drive' 'ResolutionTest' @('-RenderOffscreen','-ResX=1600','-ResY=900','-nosound') }
if ($TestSound) { Invoke-SimulationCheck 'Simulation.Sound.Stage' '/Engine/Maps/Entry' 'StageTest' }
if ($TestSound) { Invoke-SimulationCheck 'Simulation.Sound.Rooms' '/Engine/Maps/Entry?Airport' 'RoomsTest' @('-RenderOffscreen','-ResX=1600','-ResY=900') }
if ($TestMenu) { Invoke-SimulationCheck 'Simulation.Menu.NewGame' '/Engine/Maps/Entry' 'MenuTest' }
if ($TestMenu) { Invoke-SimulationCheck 'Simulation.Menu.Photo' '/Engine/Maps/Entry?Drive' 'PhotoTest' }
if ($TestCareer) { Invoke-SimulationCheck 'Simulation.Career.Wear' '/Engine/Maps/Entry?Drive' 'CareerWearTest' }
if ($TestCareer) { Invoke-SimulationCheck 'Simulation.Career.Drives' '/Engine/Maps/Entry?Drive' 'CareerDrivesTest' }
if ($TestCareer) { Invoke-SimulationCheck 'Simulation.Career.Flights' '/Engine/Maps/Entry?Fly?Depart' 'CareerFlightsTest' }
if ($TestTrack) { Invoke-SimulationCheck 'Simulation.Track.Ahvenisto' '/Engine/Maps/Entry?Track' 'TrackTest' }
if ($TestDrive) { Invoke-SimulationCheck 'Simulation.Drive.R34' '/Engine/Maps/Entry?Drive' 'DriveTest' }
if ($TestDrive) { Invoke-SimulationCheck 'Simulation.Controls.Devices' '/Engine/Maps/Entry?Drive' 'DevicesTest' }
if ($TestDrive) { Invoke-SimulationCheck 'Simulation.Weather.Seasons' '/Engine/Maps/Entry?Drive' 'WeatherTest' }
if ($TestDrive) { Invoke-SimulationCheck 'Simulation.Sound.Engine' '/Engine/Maps/Entry?Drive' 'EngineSoundTest' }
if ($TestDrive) { Invoke-SimulationCheck 'Simulation.Sound.Effects' '/Engine/Maps/Entry?Drive' 'EffectsSoundTest' }
if ($TestDrive) { Invoke-SimulationCheck 'Simulation.Sound.World' '/Engine/Maps/Entry?Drive' 'WorldSoundTest' }
if ($TestDrive) { Invoke-SimulationCheck 'Simulation.Drive.Marks' '/Engine/Maps/Entry?Drive' 'MarksTest' }
if ($TestDrive) { Invoke-SimulationCheck 'Simulation.Drive.Suspension' '/Engine/Maps/Entry?Drive' 'SuspensionTest' }
if ($TestDrive) { Invoke-SimulationCheck 'Simulation.Drive.Tires' '/Engine/Maps/Entry?Drive' 'TireTest' }
if ($TestDrive) { Invoke-SimulationCheck 'Simulation.Drive.Aero' '/Engine/Maps/Entry?Drive' 'AeroTest' }
if ($TestDrive) { Invoke-SimulationCheck 'Simulation.Drive.Coast' '/Engine/Maps/Entry?Drive' 'CoastTest' }
if ($TestDrive) { Invoke-SimulationCheck 'Simulation.Drive.Brakes' '/Engine/Maps/Entry?Drive' 'BrakeTest' }
if ($TestDrive) { Invoke-SimulationCheck 'Simulation.Drive.Cabin' '/Engine/Maps/Entry?Drive' 'CabinTest' }
if ($TestFlight) { Invoke-SimulationCheck 'Simulation.Flight.B738' '/Engine/Maps/Entry?Fly' 'FlightTest' }
if ($TestTraffic) { Invoke-SimulationCheck 'Simulation.Helsinki.Traffic' '/Engine/Maps/Entry?Airport' 'TrafficTest' }
if ($TestTraffic) { Invoke-SimulationCheck 'Simulation.Helsinki.People' '/Engine/Maps/Entry?Airport' 'PeopleTest' }
if ($TestWorld) { Invoke-SimulationCheck 'Simulation.Helsinki.RoundTrip' '/Engine/Maps/Entry?Airport' 'WorldTest' }
if ($TestWorld) { Invoke-SimulationCheck 'Simulation.World.Streaming' '/Engine/Maps/Entry?Airport' 'StreamingTest' }
if ($TestFlight) { Invoke-SimulationCheck 'Simulation.Flight.Route' '/Engine/Maps/Entry?Fly?Depart?From=EFHK?To=EFTP' 'RouteTest'; Invoke-SimulationCheck 'Simulation.Controls.Devices' '/Engine/Maps/Entry?Fly?Depart' 'YokeTest' }
if ($TestCold) { Invoke-SimulationCheck 'Simulation.Flight.ColdStart' '/Engine/Maps/Entry?Fly?Cold' 'ColdTest' }
if ($TestCold) { Invoke-SimulationCheck 'Simulation.Flight.StartUp' '/Engine/Maps/Entry?Fly?Cold' 'StartUpTest' }
if ($Play) {
    & $Launcher
}
