# Build locally so the executable can run offline without Python or a flight service.
$ErrorActionPreference = 'Stop'
Push-Location (Split-Path $PSScriptRoot)
try {
    $source = 'Intermediate\JSBSim'
    $release = 'Intermediate\FlightBuild\src\Release'
    $cm = "$PWD\Intermediate\FlightTools\cmake\data\bin\cmake.exe"
    $bin = 'Binaries\Win64'
    $data = "$bin\FlightData"
    $rev = '66f7fafc07fe13e7ede9db20873030fed2881713'
    if (!(Test-Path "$source\.git")) {
        git clone --depth 1 --branch v1.3.3 https://github.com/JSBSim-Team/jsbsim.git $source
        if ($LASTEXITCODE) { throw 'Cannot fetch JSBSim' }
    }
    if ((git -C $source rev-parse HEAD) -ne $rev) { throw 'Unexpected JSBSim revision' }
    if (!(Test-Path $cm)) {
        python -m pip install --target Intermediate\FlightTools --only-binary=:all: --no-deps cmake==4.5.1
        if ($LASTEXITCODE) { throw 'Install CMake failed' }
    }
    if (!(Test-Path "$release\JSBSim.dll")) {
        & $cm -S $source -B Intermediate\FlightBuild -G 'Visual Studio 17 2022' -A x64 -DBUILD_SHARED_LIBS=ON -DBUILD_DOCS=OFF -DBUILD_PYTHON_MODULE=OFF '-DCMAKE_POLICY_VERSION_MINIMUM=3.5'
        if ($LASTEXITCODE) { throw 'JSBSim configuration failed' }
        & $cm --build Intermediate\FlightBuild --config Release --target libJSBSim --parallel 3
        if ($LASTEXITCODE) { throw 'JSBSim build failed' }
    }
    New-Item -ItemType Directory -Force "$data\aircraft\B738","$data\engine","$data\systems" | Out-Null
    Copy-Item "$release\JSBSim.dll" $bin
    Copy-Item "$source\engine\direct.xml" "$data\engine"
    # Local entertainment model derived from the upstream beta 737. Preserve notices.
    [xml]$xml = Get-Content -Raw "$source\aircraft\737\737.xml"
    $jet = $xml.fdm_config
    $jet.name = 'B738 prototype'
    $jet.metrics.wingspan.InnerText = '117.45'
    $jet.metrics.wingarea.InnerText = '1341'
    $jet.mass_balance.emptywt.InnerText = '91400'
    $jet.mass_balance.ixx.InnerText = '860000'
    $jet.mass_balance.iyy.InnerText = '2120000'
    $jet.mass_balance.izz.InnerText = '2870000'
    $gear = $jet.ground_reactions.contact
    foreach ($leg in $gear) { $leg.location.z = '-145' }
    $gear[0].location.x = '58'
    $gear[1].location.x = $gear[2].location.x = '670'
    $gear[1].location.y = '-113'
    $gear[2].location.y = '113'
    # Slats and flaps carry the wing to a larger angle and more lift. Set against published stalling speeds.
    $find = { param($name) $jet.SelectSingleNode("aerodynamics//function[@name='aero/coefficient/$name']") }
    $table = { param($text) $xml.ImportNode(([xml]$text).DocumentElement,$true) }
    $lift = (& $find 'CLalpha').product
    [void]$lift.ReplaceChild((& $table @'
<table>
  <independentVar lookup="row">aero/alpha-rad</independentVar>
  <independentVar lookup="column">fcs/flap-pos-norm</independentVar>
  <tableData>
           0.000  0.125  0.375  0.625  0.875  1.000
    -0.20  -0.72  -0.62  -0.45  -0.25  -0.02   0.10
     0.00   0.20   0.28   0.48   0.70   0.95   1.08
     0.10   0.68   0.76   0.96   1.18   1.42   1.54
     0.18   1.05   1.14   1.34   1.55   1.78   1.90
     0.23   1.25   1.38   1.58   1.78   2.00   2.11
     0.27   1.32   1.57   1.77   1.96   2.15   2.24
     0.31   1.22   1.72   1.90   2.05   2.12   2.18
     0.40   0.95   1.35   1.50   1.60   1.65   1.65
     0.60   0.70   0.90   1.00   1.00   1.00   1.00
  </tableData>
</table>
'@),$lift.SelectSingleNode('table'))
    (& $find 'dCLflap').product.value = '0'
    $drag = (& $find 'CDflap').product
    [void]$drag.ReplaceChild((& $table '<table><independentVar>fcs/flap-pos-norm</independentVar><tableData>0 0
      0.125 0.005
      0.375 0.012
      0.625 0.028
      0.875 0.052
      1 0.070</tableData></table>'),$drag.SelectSingleNode('value'))
    [void]$drag.RemoveChild($drag.SelectSingleNode("property[.='fcs/flap-pos-norm']"))
    (& $find 'CD0').product.SelectSingleNode('table/tableData').InnerText = "`n -1.57 1.5`n -0.26 0.042`n -0.08 0.019`n 0.12 0.019`n 0.26 0.045`n 0.40 0.16`n 1.57 1.5`n"
    # Enough elevator to lift the nose at rotation speed.
    (& $find 'Cmde').product.SelectSingleNode('table/tableData').InnerText = "`n 0.0 -1.75`n 2.0 -0.45`n"
    (& $find 'CDi').product.value = '0.040'
    (& $find 'CDgear').product.value = '0.018'
    foreach ($leg in $gear) { $leg.static_friction = '0.55'; $leg.dynamic_friction = '0.42' }
    # Passengers, bags and freight, at the centre of gravity.
    $load = $xml.ImportNode(([xml]'<pointmass name="Payload"><weight unit="LBS">22046</weight><location unit="IN"><x>639</x><y>0</y><z>-40</z></location></pointmass>').DocumentElement,$true)
    [void]$jet.mass_balance.AppendChild($load)
    $xml.Save("$PWD\$data\aircraft\B738\B738.xml")
    [xml]$engine = Get-Content -Raw "$source\engine\CFM56.xml"
    $engine.turbine_engine.milthrust = '26000'
    $engine.turbine_engine.tsfc = '0.59'
    # Thrust falls off with height as the real engine's climb and cruise ratings do.
    $power = $engine.SelectSingleNode("//function[@name='MilThrust']/table/tableData")
    $keep = 1,1,1,.92,.83,.77,.75,.75,1
    $row = 0
    $power.InnerText = (($power.InnerText -split "`n" | Where-Object { $_.Trim() } | ForEach-Object {
        $column = 0
        if ($row++) { ($_.Trim() -split '\s+' | ForEach-Object { ([double]$_*$keep[$column++]).ToString('0.0000',[cultureinfo]::InvariantCulture) }) -join ' ' } else { $_ }
    }) -join "`n")
    $engine.Save("$PWD\$data\engine\CFM56.xml")
    & $cm -S Tools\Flight -B Intermediate\BridgeBuild -G 'Visual Studio 17 2022' -A x64
    if ($LASTEXITCODE) { throw 'Flight adapter configuration failed' }
    & $cm --build Intermediate\BridgeBuild --config Release --parallel 3
    if ($LASTEXITCODE) { throw 'Flight adapter build failed' }
} finally { Pop-Location }
