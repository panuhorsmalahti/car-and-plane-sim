# Master plan for a walking, driving and flight simulator

**Status** — Approved on 20 December 2026  
**Platform** — Native Windows desktop application targeting Windows 11 x64 and DirectX 12. No browser build.  
**Initial scope** — Single-player, offline play on high-end PCs with scalable graphics settings.

## Vision

Build one continuous, physically simulated world with photorealistic graphics. The player can walk, drive and fly without loading screens between modes. Aim for realistic handling, believable mechanical systems and consistent environmental effects at every scale.

## First playable milestone

Start at home, walk outside and open the garage. Get into the car, start the engine, drive to the airport and park. Walk to the hangar, open its doors and inspect the aircraft. Climb into the cockpit, start the engine, taxi, take off, fly a circuit and land. Return to the parked car and drive home.

The milestone is complete when the player can finish the trip in one session, switch between first-person and third-person views and find both vehicles where they left them, with their mechanical state preserved.

For now, support exactly one playable car and one playable aircraft.

- **Car** — Blue 1999 Nissan Skyline GT-R V-spec (BNR34) with a manual transmission.
- **Aircraft** — Boeing 737-800 in a mostly white United Airlines livery.

**Vehicle art scope and references**

The R34 includes the exterior, cabin and driver controls. The 737 includes the exterior and cockpit only. The flight deck door stays closed, with an opaque aft bulkhead. Passenger cabin, galley, lavatory and cargo interiors are outside the initial modeling scope. Aircraft exterior doors and windows are modeled as part of the outer airframe.

Store the real vehicle photographs under [References](References/README.md), including model-specific comparisons, angles and close-ups. The photo index and source metadata identify reference vehicles and original sources. Use the existing N35204 aircraft identity and a right-hand-drive BNR34 GT-R interior for future modeling.

**Cockpit reference for future modeling**

Use United Airlines **Boeing 737-824** (737-800 NG), registration **N35204**, serial **30576**, manufactured in **2000** per the [FAA aircraft record](https://registry.faa.gov/AircraftInquiry/Search/NNumberResult?nNumberTxt=N35204). Match the flight deck as photographed on [28 November 2024](https://www.jetphotos.com/photo/11631903). Search for `N35204 cockpit` or `United 737-824 30576 flight deck` and check photo dates for equipment changes.

The December 23 cockpit revision uses [Axel Olander's United N73283 flight deck](https://www.planespotters.net/photo/230834/n73283-united-airlines-boeing-737-824-wl) for panel arrangement and [United N77530](https://imgur.com/gallery/united-airlines-2011-boeing-737-800-n77530-c-n-39998-flightdeck-san-francisco-airport-2020-OyWgGJQ) for switch finishes, lighting and the pedestal. These are comparison aircraft. Verify tail-specific equipment against N35204 before claiming an exact match.

The Blender exterior and JSBSim flight dynamics remain generic 737-800 prototypes. The exterior now carries `N35204`, and the flight deck has begun a reference-driven rebuild from the dated N35204 photo (six-display NG layout, live PFD/standby attitude, MCP, overhead and pedestal). Use `N35204` for reference searches; do not reuse the former `N738UA` placeholder.

Build the route around one character, a house with a garage, a connecting road and an airport with a runway, taxiways, apron and hangar sized for the 737-800. For the current prototype the house, garage, parked Skyline and default start sit about 1 km south-west of the airport with a short access road to Hangar 01 (added 21 December 2026). Include forests, fields, lakes, dynamic sunlight and interactive vehicle controls.

## Technology stack

| Area | Choice |
|---|---|
| Engine and gameplay | Unreal Engine 5, C++ and Blueprints |
| Rendering | DirectX 12, Nanite, Lumen and Virtual Shadow Maps |
| Characters | Unreal Character Movement and MetaHuman |
| Driving | Chaos Vehicles with custom C++ physics |
| Flight | JSBSim with an Unreal integration |
| World streaming | World Partition, Large World Coordinates and hierarchical levels of detail (HLOD) |
| Terrain and environments | Gaea, Unreal Landscape, Unreal PCG and Megascans assets from Fab |
| Asset creation | Blender, Python automation and Substance 3D Painter |
| Audio, interface and input | MetaSounds, UMG and Enhanced Input |
| Development | Visual Studio 2022 or Rider, Git and Git LFS |

The local Windows prototype uses a native DLL adapter in `Tools/Flight` with JSBSim 1.3.3 and Unreal 5.9. The launcher runs the editor runtime in game mode. Before pinning the Unreal version for distribution, test the [JSBSim reference integration](https://github.com/JSBSim-Team/jsbsim/tree/master/UnrealEngine) in the editor and a packaged Windows build.

## Simulation architecture

Keep physics and system state separate from rendering, animation and player input. Use C++ for simulation and Blueprints for gameplay interactions and presentation.

- Keep one persistent player identity. Use Unreal's [Controller and Pawn framework](https://dev.epicgames.com/documentation/en-us/unreal-engine/gameplay-framework-quick-reference-in-unreal-engine) to move control between the walking character, car and aircraft.
- Switch input mappings and camera behavior when the player enters or exits a vehicle. Preserve unattended vehicles and their state across world streaming.
- Share terrain, weather, traffic and time across all three modes. Each simulation reads conditions at its location.
- Give each physical effect a single owner. In particular, coordinate JSBSim ground reactions with Unreal terrain queries and collisions so touchdown forces are applied once.

### Walking and interaction

Press Space to jump while standing. Support walking around buildings, vehicle inspection, opening doors, entering and leaving seats and operating physical controls. Make controls accessible from the first-person camera and support a third-person view for navigation.

### Driving

Start with [Chaos Vehicles](https://dev.epicgames.com/documentation/unreal-engine/chaos-vehicles). Extend the model in C++ and validate handling against vehicle data as fidelity increases.

- **Chassis and tires** — Independent suspension, weight transfer, tire deformation, Pacejka tire forces, pressure, temperature, wear, surface friction and aquaplaning.
- **Powertrain** — Engine torque curves, clutch, manual and automatic transmissions, differentials and fuel consumption.
- **Braking and stability** — Brake temperature and fade, ABS, traction control and stability control.
- **Other forces and failures** — Aerodynamic drag, downforce and mechanical failures.
- **Interior** — Functional ignition, steering wheel, gear selector, indicators, headlights, wipers, instruments, mirrors, doors, windows and parking brake.
- **Hardware** — Design input support for steering wheels, pedals, H-pattern shifters and force feedback from the beginning.

### Flight

Use JSBSim for six-degree-of-freedom flight dynamics. Unreal handles the surrounding world, rendering and interaction. Validate each aircraft's aerodynamic, mass and propulsion data.

- **Aerodynamics** — Lift, drag, angle of attack, stalls, spins and ground effect.
- **Propulsion and loading** — Twin turbofan thrust, spool response, reverse thrust, mass, balance and fuel distribution.
- **Environment and contact** — Air density, wind, turbulence, control surfaces, landing gear and runway contact.
- **Aircraft systems** — Cold and dark startup, battery, alternator, electrical circuits, fuel system, engine management and mechanical failures.
- **Cockpit** — Working switches, analog and digital instruments, navigation, autopilot and radio communication.

## World and environment

Set the world in **Helsinki, Finland, in summer**, with **Helsinki-Vantaa Airport (HEL / EFHK)** as the destination. Start with a simplified route from a home in Helsinki to the airport in Vantaa, using summer daylight and green vegetation. Keep the initial 20 × 20 km footprint flexible so the drive and flight circuit fit.

Use placeholder geometry for early gameplay tests. In a later mapping pass, refine the coastline, terrain, streets, buildings, landmarks and airport layout against real-world references. Handcraft key interiors and use procedural vegetation for the surrounding landscape. Keep other seasons outside the initial scope.

Use [World Partition](https://dev.epicgames.com/documentation/en-us/unreal-engine/world-partition-in-unreal-engine), predictive streaming, HLOD and distant terrain representations. Test streaming at different speeds.

| Mode | Representative speed | Priorities |
|---|---:|---|
| On foot | Run at 18 km/h by default, hold Shift to walk at 5.2 km/h or Ctrl to crouch at 4 km/h | Nearby objects, interiors and vegetation |
| Driving | 100 km/h | Road surface, traffic and roadside scenery |
| Approach | 250 km/h | Terrain, clouds, airports and distant scenery |
| Jet cruise | 900 km/h | Long sightlines and advance loading beyond the initial region |

Simulate day and night, seasons, temperature, atmospheric pressure, humidity, wind, gusts, clouds, fog, rain, snow, surface wetness, accumulation and ice.

Use rain as an integration test. The same storm should create puddles, wet pedestrians and windshields, reduce road grip, increase braking distances, limit flight visibility and change runway braking performance.

## Graphics and asset production

Use Nanite for detailed static geometry, Lumen for dynamic lighting and reflections, and Virtual Shadow Maps for shadows. Use Sky Atmosphere, volumetric clouds and fog for visibility at ground level and altitude. Offer hardware ray tracing and DLSS or FSR where supported. Profile interiors, roads and aerial views separately.

1. Model at real scale in Blender. Prepare UVs, rigs, collision meshes and animations. Automate repeated work with Python.
2. Keep moving parts separate with correct pivots, including steering, suspension, doors, pedals, switches and instrument needles.
3. Create physically based materials in Substance 3D Painter. Add decals for road markings, dirt, scratches and wear.
4. Import into Unreal, connect animations to simulation state and verify scale, materials, collisions and interaction under different lighting conditions.

## Performance and simulation timing

Decouple simulation updates from rendering. Treat these rates as starting points for profiling. Check that changing the graphics frame rate preserves vehicle behavior.

| System | Initial target |
|---|---:|
| Graphics | 60–144 FPS |
| Character movement | 60–120 Hz |
| Car physics | 240 Hz |
| Tire simulation | 240–500 Hz |
| Aircraft dynamics | 120–240 Hz |
| Force feedback | 500–1,000 Hz |
| Weather | 1–10 Hz |
| Distant traffic | 5–20 Hz |

## Proposed project structure

```text
SimulationGame/
├── Source/
│   ├── SimulationCore/
│   ├── WorldSimulation/
│   ├── CharacterSimulation/
│   ├── VehicleSimulation/
│   ├── AircraftSimulation/
│   ├── WeatherSimulation/
│   ├── TrafficSimulation/
│   ├── InteractionSystem/
│   ├── InputSystem/
│   └── SimulationUI/
├── Plugins/JSBSim/
├── Content/
│   ├── Characters/
│   ├── Cars/
│   ├── Aircraft/
│   ├── Environments/
│   ├── Materials/
│   ├── Audio/
│   └── Maps/
├── ArtSource/
│   ├── Blender/
│   ├── Textures/
│   └── References/
├── Tools/Python/
├── Tests/
└── Documentation/
```

## Development roadmap

| Phase | Deliverable | Progress |
|---:|---|---|
| 1 | Unreal C++ project, walking and interaction | Complete (21 December 2026). Windows build, door tests and [gameplay checks](README.md) passed headlessly and through the DirectX 12 launcher. |
| 2 | Driveable car with realistic physics | Prototype complete (21 December 2026). [R34 driving and handling course](README.md#drive-the-skyline) passed rendered and headless tests. On 22 December 2026 added optional held-Shift clutch (neutral rev/preselection), driver-view mouse look with H recenter, procedural tire squeal and persistent skid marks; rendered and headless drive tests passed. On 24 December 2026 added a custom [multilink suspension](README.md#suspension) with unsprung hubs, tire springs, two-stage damping, anti-roll bars, camber and toe changes and animated hardware; rates and geometry are estimates. Also on 24 December 2026 replaced the stock friction with a [tyre model](README.md#tyres): combined slip, relaxation length, tread, carcass and gas temperatures, pressure, wear, flat spots and aquaplaning; coefficients are estimates, and wheel force feedback remains open. On 25 December 2026 added a per-wheel [brake model](README.md#brakes) with temperature-dependent pads, disc surface and core heat, fluid boiling, wear and wet discs. Added car [aerodynamics](README.md#aerodynamics) with wind, slipstream and wing angle (25 December 2026); headless tests passed, handling not yet judged in live play. On 27 December 2026 added tyre smoke. [Wheels, pedals, shifters and yokes](README.md#wheel-pedals-and-yoke) with force from the tyre model (30 December 2026), tested with simulated devices only. |
| 3 | Entering and exiting vehicles while preserving state | R34 complete (21 December 2026). [In-world entry and exit](README.md#drive-the-skyline), blocked-door handling and same-session persistence passed both rendered tests. Cabin refined with animated steering, gear lever and pedals, a factory-style display, rebuilt seats and door cards, and new headlights (24 December 2026). Photorealism remains open: the body shape and dashboard are still approximate. Phase 4 extends boarding to the aircraft. |
| 4 | Flyable aircraft using JSBSim | Prototype complete (21 December 2026). [United 737-800](README.md#fly-the-737-800) passed native takeoff, touchdown and stop checks plus rendered and headless Unreal boarding, climb, bank, gear and reset tests. Walking and driving regressions passed. Distribution permissions remain open. On 27 December 2026 added synthesised CFM56 sound, and rubber and smoke when the wheels touch down. On 28 December 2026 the flight deck got new warning, switch, fan, rain and wiper [sounds](README.md#other-sounds). The 737 has a full [electrical network](README.md#flight-model-and-checks), a start-up by its own switches, fire bottles, an aft overhead, and other traffic and the ground on its map (29 December 2026). It [flies to Tampere-Pirkkala](README.md#from-helsinki-to-tampere) and back by route, instrument approach and automatic landing (30 December 2026); both directions passed. |
| 5 | Summer Helsinki, the drive to Helsinki-Vantaa Airport and the flight circuit | Prototype complete (21 December 2026). [~1 km relocated home-to-airport route and Helsinki-Vantaa circuit](README.md#summer-helsinki-to-helsinki-vantaa). The garage, car and default start now sit about 1 km south-west of Hangar 01 with a dedicated access road; background traffic keeps its longer ring road. Rendered and headless walking, driving, traffic and world tests passed road clearance, hangar access, guided flight, stand return and car re-entry. On 27 December 2026 the cathedral became a detailed model. |
| 6 | Photorealistic car exterior/interior and aircraft exterior/cockpit | [Playable Blender models](README.md#vehicle-art) integrated (21 December 2026). First N35204 flight-deck rebuild: 737-800 six-display panel, live PFD and standby attitude render targets, live MCP/EICAS/N1/N2 readouts, functional NG-style overhead, glareshield, main-panel, quadrant and aft electronic panels (24 December 2026), pedestal CDUs, thrust/flap/speed-brake levers, standby instruments, detailed yokes with captain checklist, window/visor framing, `A/C 0204` decals, `N35204` exterior registration and a texture/decal material pipeline (v2 mesh UVs). R34 driver view, live instruments, cabin trim, glazing and central car mirror remain integrated. The reference-based R34 cabin rebuild (23 December 2026) includes cloth bucket seats, sculpted door cards, brushed instrument cluster with speed, RPM, fuel, coolant and approximate oil pressure, trip odometer, live multifunction display, animated shifter and parking brake, textured center stack, HUD toggle and working door mirrors. 24 December 2026 wheel rebuild models factory six-spoke 18x9 rims, 245/40ZR18 tire tread and markings, mapped roughness/normal detail, covered hubs, gold stationary calipers, spinning rotors and wheelhouse liners. The existing Chaos wheel radius and suspension behavior are preserved. 24 December 2026 mirror rebuild adds sculpted factory-style blue door housings, recessed rounded glass, triangular sail panels, interior mirror and mount, eye-position-dependent HDR reflections and wider convex-style side mirror coverage. 24 December 2026 body rebuild uses the [1999 Nissan GT-R dimensions](https://uk.nissannews.com/en-GB/releases/nissan-skyline-gt-r-technical-specifications), with a 4,600 × 1,785 × 1,360 mm shell, 130 mm nominal clearance, 2,665 mm wheelbase and 1,480/1,490 mm tracks. The revised exterior includes curved glass, fender flares, panel seams, grille openings, detailed lamps, rear wing and metallic clear-coat paint. Cockpit and cabin views support mouse free look with **H** recenter (22 December 2026). 23 December 2026 cockpit revision adds outboard PFDs, an integrated glare shield with paired EFIS panels, floor-mounted columns, pedal wells, shaded faceplates, a HUD toggle, bus-powered panel lighting, moving thrust and gear levers and working down-lock lights. The exterior now uses six framed panes. Both cabins support non-inverted mouse look. Right-click in the 737 to operate marked controls including overhead switches, engine controls and guided flight buttons. Reference photography collected across exterior angles and cabin/flight-deck details (23 December 2026). 24 December 2026 live avionics pass replaces fixed ND and engine pages with local ground-track maps, wind and true airspeed, turbine telemetry, moving PFD tapes, standby dials, compass and clocks. 24 December 2026 dual CDU pass adds raised clickable keys, zoom, scratchpads, local route editing, EXEC, fix sequencing and live progress pages. 24 December 2026 MCP and EFIS pass adds clickable selectors, mode lamps, flight directors, heading, altitude, speed and local route guidance, plus independent pilot display settings. Photorealism remains in progress: exterior shapes, reflections and lighting still need refinement against references. R34 front end rebuilt from the reference photographs (25 December 2026): swept lamps, creased bonnet, grille mask and bumper. Tail rebuilt the same way: stepped bumper, round lamps, boot lid and wing. On 27 December 2026 corrected the R34 gauges, gear knob, floor mats and rear lettering, and the 737 nose, its windows and the IRS panel. Added a faint ripple and gloss variation to paint and trim the same day. On 28 December 2026 vehicles became static meshes with Nanite, distance fields and Lumen lighting; the car body still deforms in crashes. Their paint now mirrors the surroundings beyond the screen without Lumen. On 28 December 2026 the 737 flight deck was checked against the reference photographs: closed aft end with door and breaker panels, new thrust, flap, speed brake and trim controls, tiller, colours and legible print. The same day its circuit breakers and crew oxygen became working systems and the side walls and consoles were rebuilt. |
| 7 | Dynamic weather and environmental physics | Summer prototype complete (21 December 2026). [Shared weather and F6 controls](README.md#weather-and-seasons), clouds, fog, rain, pavement wetness, R34 grip, JSBSim atmosphere, gusts and runway braking. Dry and wet stops, guided circuits and the wet Helsinki round trip passed. Grip on snow and ice is an estimate. On 27 December 2026 photographed clear and overcast skies replaced the painted sky as light source and backdrop, blended by the weather. On 28 December 2026 added [time of day](README.md#time-of-day) with moon, stars and working lamps, rain that falls through the world, wet surfaces, drops on glass, wipers, tyre spray and trees that sway, and the [sound](README.md#other-sounds) of rain, wind, birds, road and tyres. Four seasons, snow and ice, puddles in low spots and weather that differs by area added (29 December 2026). |
| 8 | Road traffic, pedestrians and AI aircraft | Prototype complete (21 December 2026). [Helsinki traffic](README.md#helsinki-traffic) includes 36 cars and vans, seven pedestrians and two non-playable 737s. Rendered lane, yielding, crossing, touchdown and go-around checks and the headless wet round trip passed. On 27 December 2026 the traffic got modelled hatchbacks, saloons, estates and vans. On 28 December 2026 passing cars became audible. Cars that choose their way on the real roads and overtake, four airliners with full flights, and a control tower you can talk to (29 December 2026). |
| 9 | Advanced mechanical systems and failures | Prototype complete (21 December 2026). [Mechanical systems](README.md#mechanical-systems) include cold starts, R34 fuel, oil temperature, thermal failures, tire damage and brake fade, 737 battery and generators, independent JSBSim engines and service. Headless driving and cold start, native thrust and rendered airborne failure checks passed. Thermal tuning remains simplified. R34 and 737 calibrated to published figures, with uneven roads, suspension bushes and real flap settings (29 December 2026). |
| 10 | Performance optimization and world expansion | Prototype complete (22 December 2026). Added a full-size [Ahvenisto race circuit](README.md#ahvenisto-race-circuit) by the airport with surveyed heights and lap timing (25 December 2026); an automatic timed lap passed headlessly and rendered. Added a [main menu](README.md#main-menu) on Esc with race and flight starts (26 December 2026); its test launches both. Added a [race](README.md#race) against four simulated computer drivers with collisions, laps, standings and results (26 December 2026); three-lap races passed headlessly, including rain, and one lap passed rendered. Added a [radar and world map](README.md#world-map) drawn from the world geometry (26 December 2026). Added [crash damage](README.md#crash-damage) with a deforming body and effects on handling, aerodynamics, cooling and power (26 December 2026); its crash tests and three-lap races passed. Replaced the engine tone with a [synthesised RB26DETT](README.md#engine-sound) with twin turbos (26 December 2026). Added [low grip, mud tracks and quiet tyres on grass](README.md#grass), a new tyre squeal and mouse look in every car view (26 December 2026). [8.53 km lake road and benchmarks](README.md#lake-road-and-performance). Predictive roadside detail, 10 Hz distant traffic, instance batching and culling. Rendered lake drive, parked-car persistence, benchmark, headless traffic and wet round trip passed. Cheaper mirrors and High shadows and anti-aliasing defaults added 25 December 2026. With 75% render scale chosen, the 1080p average rose from 28 to 52 FPS on a GTX 1060 3GB. The game can record its own [demo video](README.md#demo-video) (27 December 2026). Added [image-based lighting, scanned materials, grass and camera effects](README.md#graphics) (27 December 2026), at 3 to 17% lower frame rate in the six benchmark views. Second graphics phase complete (28 December 2026): worn roads, blended terrain, undergrowth, grown trees, lake and sea water, drifting clouds and their shade, light shafts, modelled buildings, roadside and airport props, lit smoke and flames, heat shimmer, dirt and wear, camera feel, controller vibration, and Lumen as an option at every quality level; see [tasks.md](tasks.md). Vehicle models refined against photographs (29 December 2026): the Skyline's bumper, skirts and flaked paint, and the 737's nose, windscreen, fin, tail globe and wing. The ray tracing option still has to be checked on a card that supports it, and vibration with a real controller. Added finer cabin surfaces (29 December 2026): layered grain, cloth sheen, brushed metal, baked occlusion and smoother shadow edges; vehicle, crash, flight, race and traffic tests passed. The 737's wings bend with lift, load and rough air (29 December 2026); flight, cold start and traffic tests passed. Grass bends under wheels, feet and jet blast (29 December 2026); marks, garage, flight, race, handling and traffic tests passed. Asphalt stones and cracks have relief up close (29 December 2026), checked in still pictures. Area lights in the garage and hangar, light levels in lux with eye adaptation, and a grade for each hour and weather (29 December 2026); garage, cabin, flight, cold start, traffic, race, menu and handling tests passed. Photo mode with lens, focus and exposure, crash debris with dust, skinned pedestrians with planted feet, shaders compiled while loading, and a GPU frame budget per quality level (29 December 2026), their tests passed. Added headphone sound, room echo, muffling by walls, lake, city and airport ambience, and ducking under crashes and warnings (29 December 2026). Forests load by region and distant trees are merged into groves, and the settings offer Intel XeSS, frame generation and dynamic resolution (29 December 2026); streaming, resolution, traffic, flight, race, lake, map and menu tests passed. DLSS and FSR wait for plugins for Unreal 5.9. Real terrain, coast, roads, buildings and forests of [Greater Helsinki](README.md#greater-helsinki) (29 December 2026). Racing has qualifying, pit stops, tyre choice, car setup, driver levels, a ghost car and a lap list (30 December 2026). [Tampere-Pirkkala](README.md#tampere-pirkkala) is a second real airport (30 December 2026). A [career](README.md#career) with licences, paid jobs, saved wear and repairs for car and aircraft (31 December 2026); its tests passed. The 737's flight deck fits its [frame budget](README.md#frame-budget) (31 December 2026): 31.5 ms on the graphics card, from 38.5. |

Use the home-to-airport round trip as a repeatable test throughout development. Expand the world after the core experience works reliably. Keep the playable fleet limited to the R34 and 737-800 until the scope changes.
