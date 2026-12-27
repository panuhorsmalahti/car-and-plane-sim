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
    $gear[1].location.x = $gear[2].location.x = '681'
    $gear[1].location.y = '-113'
    $gear[2].location.y = '113'
    $xml.Save("$PWD\$data\aircraft\B738\B738.xml")
    [xml]$engine = Get-Content -Raw "$source\engine\CFM56.xml"
    $engine.turbine_engine.milthrust = '26000'
    $engine.Save("$PWD\$data\engine\CFM56.xml")
    & $cm -S Tools\Flight -B Intermediate\BridgeBuild -G 'Visual Studio 17 2022' -A x64
    if ($LASTEXITCODE) { throw 'Flight adapter configuration failed' }
    & $cm --build Intermediate\BridgeBuild --config Release --parallel 3
    if ($LASTEXITCODE) { throw 'Flight adapter build failed' }
} finally { Pop-Location }
