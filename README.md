# Racing and flight sim

![The Skyline GT-R R34 at Ahvenisto with a 737-800 climbing out overhead](Screenshots/skyline-and-737.jpg)

Double-click **SimulationGame.exe** in this folder to play. A loading screen covers the engine's start-up, about half a minute. Behind it every effect, view and kind of weather is drawn once, so that nothing stutters the first time you meet it (`Rehearsal.cpp`; `./Build.ps1 -TestShaders` counts the shaders compiled in play). Walk toward either front door of the blue R34 and press **Tab** when the entry prompt appears. Use **WASD** to run by default. Hold **Shift** to walk or **Ctrl** to crouch. Release Ctrl to stand and press **Space** to jump. Use the **mouse** to look, **E** to operate the switch under the crosshair and **Alt+F4** to quit. Allow time for Unreal to load on the first launch.

This local launcher opens a 1280 × 720 game window using the installed Unreal Engine. Keep it alongside the project and its Binaries folder. Run `./Build.ps1` after cloning, moving the engine or changing C++ code. The executable and local engine path are generated and excluded from Git.

The game mode builds the garage, handling oval and airport at runtime in the engine's Entry map. The house, garage, parked Skyline and default starting point now sit about **1 km south-west of Helsinki-Vantaa Airport (HEL / EFHK)**, joined to Hangar 01 by a short access road. Press Play in the editor to see it. See the [master plan](master-plan.md) for the visual targets and remaining map work.

## Weather and seasons

Press **F6** on foot, in the Skyline or in the 737 to cycle **Auto → Shower → Fog → Clear → Auto**. **Options > Game > Season** changes between summer, autumn, winter and spring, and is remembered. Start with `?Winter`, `?Autumn` or `?Spring` in the map options, or the same as a launch parameter (`-Winter`), for one session. The top-right readout shows the mode, what is falling, the state of the ground, the wind at the camera and the conditions at the surface.

**By area.** In Auto, showers and the fog behind them cross the region from the south-west at 70 km/h, about 11 km apart. It can rain over the airport while the city is dry, and driving or flying there takes you into it. Every place keeps its own wet roads, puddles and snow. The clouds seen from the air follow the same map, and the weather radar of the 737 (**WXR**) shows where the showers are. Wherever you start, the first three minutes are fine:

| Auto time | Conditions at the start |
|---|---|
| 0–3 min | Clear |
| 3–5 min 15 s | Shower with gusts and lower clouds, or snowfall in winter |
| 5 min 15 s–6 min 30 s | Fog |
| 6 min 30 s–9 min | Clear and drying, then the cycle repeats |

The other modes are the same everywhere. They blend over roughly three seconds, Auto over twenty.

**Water.** A road is wet after some 14 seconds of full rain. The low spots (`LowSpots.h`) fill more slowly, cover about a fifth of a street and stand for minutes after the road around them has dried. They are real hollows a couple of centimetres deep, seen, felt and driven through in the same places. Standing water slows the car and lifts its tyres from about 75 km/h, sooner when they are worn. The runway drains better, and the circuit a little.

**Winter.** The ground, roofs and trees are under snow, lakes and the sea are frozen, the birches are bare, and the sun of mid-February stays low. Ploughed roads have patches of packed snow, banks at the edges and ice in the low spots. A snowfall covers them within two minutes, and they take several to clear. The Skyline is on studded winter tyres:

| Full stop from 60 km/h on the runway | |
|---|---|
| Summer, dry | 16 m |
| Summer, wet | 21 m |
| Winter, swept | 16 m |
| Winter, fresh snow | 44 m |

Tyres throw snow up and press grooves with a ridge on each side, darker on a road where the asphalt shows through. Traffic, aircraft and your own feet leave tracks too. Those on roads go when the plough has been. Traffic slows down and brakes earlier, and race rivals drive to the grip they have. The tower information on 135.075 gives the state of the runway, and the 737 brakes less on it.

**Autumn and spring.** Golden birches in early October, bare ones and faded grass in late April, with the light and the temperatures of the season.

- **Flying** uses JSBSim wind, vertical gusts, pressure, temperature and relative humidity. Full wetness reduces available wheel braking by 35% above 5 knots. Guided circuits steer against crosswinds on takeoff and rollout.
- **Visuals** use a volumetric cloud layer, height fog, sun and sky lighting, and rain or snow that falls through the world: streaks and splashes lit by lamps, rings in the puddles, wet walls, roofs, bark and grass, beads on paintwork and drops that run down the glass or are blown up it. Roofs keep it off, from a height map traced around the camera (`Source/SimulationGame/Rainfall.cpp`). Trees sway with the wind.
- **Wipers:** **V** turns the Skyline's wipers through automatic, off, slow and fast. In the 737 use the WIPER L and WIPER R knobs overhead.
- **Materials** come from `photo_materials.py`, `road_materials.py`, `rain_materials.py` and `wet_vehicles.py` in `Tools/Art`. `Graph.seasons` in `material_graph.py` lays the snow and turns the leaves.

Timings are shorter than real ones and grip on snow and ice is an estimate. Snow does not pile up on vehicles or drift, and it cannot be deep enough to get stuck in.

## Time of day

Press **F5** to step the clock through the day. The sun follows its path over Helsinki in the chosen season, with sunset colours, moonlight and stars. Street, airport and window lights come on at dusk. Start with `?Hour=22` in the map options for a given hour.

### Weather checks

`./Build.ps1 -TestDrive` checks the automatic cycle, the seasons, stops on dry, wet and snowy ground, driving through puddles, F6 transitions and a pair of dry and saturated braking runs with an initial chassis speed of 60 km/h. The rendered `.\SimulationGame.exe --test-drive` also captures Shower.png and Mist.png under Saved/Screenshots/WindowsEditor. `./Build.ps1 -TestFlight` compares wet and dry landing rolls, checks headwind and density, and runs guided circuits with and without gusts. `./Build.ps1 -TestWorld` starts a shower on foot, flies from the hangar and checks the wet road on returning to the car.

In the 737 flight deck the **scroll wheel** zooms the view up to 4x, except over a knob or lever it turns. **H** resets it.

## Main menu

Press **Esc** to pause and open the main menu. Use the arrows or WASD and **Enter**, or the mouse. **Esc** steps back and finally resumes the game.

- **New game** offers two fresh starts. Both rebuild the world, so the current session is left behind.
  - **Race:** Ahvenisto in the Skyline, [against four rivals](#race) or alone against the clock.
  - **Fly:** opens the **Flight** page: choose the airports to fly from and to, and whether the aircraft is cold and dark. You start in the captain's seat of the 737 on the runway, engines running, take-off flaps and overhead switches set. Hold **W** for thrust and **Down** to rotate at about 145 knots.
- **Career** opens your [licences, jobs and workshop](#career).
- **Options** opens the settings below.
- **Quit** closes the game.

`./Build.ps1 -TestMenu` or `.\SimulationGame.exe --test-menu` walks through the menu, launches a race and flies a take-off. The rendered run saves Menu_*.png in `Saved/Screenshots/WindowsEditor`.

## Career

**Career** in the main menu keeps a driver's and a pilot's progress. You begin with €4,000, a Skyline of your own and no licences.

- **Licences:** three for the car (club, national, international) and three for the 737 (type rating, instrument rating, captain). Each has its exams, such as an emergency stop, a lap within a time, a landing, an approach in fog or an engine failure after take-off.
- **Work:** deliveries with a clock, races with prize money and flights between Helsinki and Tampere. Dents cost part of a delivery's pay. A soft landing near the centreline pays up to a quarter more. If the crew flies (**T**), you get half, and exams do not count.
- **Your car keeps what happens to it:** tread, flat spots, brake pads, clutch, fuel, dirt, bent suspension, engine damage and every dent, also when you leave early. It cannot go to work with bald tyres, worn pads or serious damage.
- **The 737 on lease** wears its tyres and brakes with every landing. Worn brakes hold less, and a landing harder than 600 ft/min grounds it until it has been inspected.
- **Workshop:** fuel, five kinds of tyres, brakes, clutch, engine, suspension, bodywork and a wash, each at its price. The bank lends up to €10,000. Exams and the shuttle drive use somebody else's car, so there is always a way back.
- **R** brings the car back to the road for €100, and €400 more if it was broken. During a job, **F9** does nothing.

A diamond on the map and an arrow in the view show where a delivery goes. **Enter** after a job leads back to the career. Progress is saved after every job and every 20 seconds of driving in `Saved/Career.sav`; **Start over** in the logbook clears it. New game and its cars are not affected.

`./Build.ps1 -TestCareer` checks saving, repairs, driving jobs and flights with a career of its own.

## Photo mode

**F10** or **Photo mode** in the main menu stops time and hands over a free camera. **WASD**, **Q** and **E** move it, the mouse aims and the wheel zooms. The arrow keys set the focal length, aperture, focus, exposure, tilt, vignette, grain and bloom. **F** switches auto focus, **H** hides the panel, a click takes the picture and **Esc** goes back to the game. Pictures are saved in `Saved/Photos`.

## Crash damage

Hitting something bends the car, and it drives like it. The player's car and the race rivals share the same model:

- **Bodywork.** Each blow presses the shape of the obstacle into the body: a wall flattens the nose, a pole leaves a deep notch. The depth follows the speed lost at the contact and how much of the car met it. Panels fold, paint scrapes off, lamps go dark, the windscreen cracks and side and rear glass shatters. Mirrors and the rear wing can come off.
- **Debris.** The bumper breaks into plastic and painted pieces, lamps into clear, red and amber splinters, and side glass into crumbs. They bounce, slide and stay on the road for about two minutes, and dust bursts from the point of impact (`CrashShards.cpp`, `shard_materials.py`).
- **Handling.** Blows near a wheel bend its toe and camber, push the hub back and weaken the spring and damper, so the car pulls to one side and the steering wheel sits off centre. Bodywork can rub on a tyre and a hard hit can make it lose air. The worst hits break the suspension and that wheel's drive. Heavy landings bend the arms too.
- **Performance.** A crushed nose adds drag and loses front downforce, and a lost wing takes the rear downforce with it. A holed radiator steams and the engine overheats, a damaged intercooler costs boost, and a hit that reaches the engine costs power or stops it.

With **Options > Game > Tyre and damage panels** on, a small plan of the car beside the tyre panel shows what is hurt. Both panels are off by default. With the systems panel open (**M**) it also lists the faults. **P** repairs everything when stopped with the engine off. **R** repairs the car too, except during a race, where the marshals only get it running again. Every race starts with a sound car. **Options > Game > Crash damage** chooses Full, Bodywork only or Off.

Careless driving does damage too. Letting the clutch up in too low a gear over-revs the engine and costs power. Slipping the clutch heats it; past about 260 C it passes less torque and past 330 C the lining burns away. The systems panel shows its temperature and grip.

**Compared with Live for Speed**, going by the [LFS Manual](https://en.lfsmanual.net/wiki/Car_Damage) and not by driving the two side by side:

| Damage | Live for Speed | Here |
|---|---|---|
| Body | Deforms, visual only | Deforms, with scraped paint, broken glass and lamps and parts that come off |
| Aerodynamics | Not affected | More drag, less downforce, wing can be lost |
| Suspension | Arm lengths change camber and toe; dampers can fail | Camber and toe bend, springs and dampers weaken, a wheel can lose its drive |
| Engine | Over-revving costs power, never fatal | Over-revving costs power; crashes can also stop it |
| Cooling | Oil cooler damage not enabled | Radiator and intercooler |
| Clutch | Overheats and burns out | Overheats and burns out |
| Tyres | Flat spots, wear, blowouts | Flat spots, wear, punctures |
| Display | Bars per suspension arm | Plan of the car and a list of faults, no bar per arm |
| Repair | In a timed pit stop | At once, when stopped |

The numbers are estimates for a road car, not crash test data. The collision shape stays the same size as the body crumples, so a wrecked nose stops a little short of the wall. The engine bay behind torn panels is not modelled.

`./Build.ps1 -TestDamage` or `.\SimulationGame.exe --test-damage` runs eleven crashes and a hard landing. The rendered run saves `Damage*.png`. `Tools/Art/wet_vehicles.py` rebuilds the car paint, trim and glass materials together with their damaged and wet looks; run it instead of `materials.py`, `skyline_paint.py` and `damage_materials.py`.

## Engine sound

The car's sound is computed from what the engine is doing, with no recordings. `EngineSynth.h` sends one exhaust pulse per cylinder down the front or rear manifold in the RB26DETT's firing order (1-5-3-6-2-4), through that side's turbo and the shared exhaust and silencer. Intake, valve gear and starter are separate layers.

- **Turbos.** Two shafts spool up under load with a faint whistle and a rush of air. Lifting off or changing gear releases the boost with a short hiss.
- **Revs.** The fuel cut stutters at 8,000 rpm. Lifting off after a hard pull can crackle a little. A damaged engine misses beats.
- **Listener.** The cabin muffles the exhaust and booms on low notes. From outside, the exhaust dominates behind the car and the intake and turbos in front of it. Sound takes time to arrive, so passing cars drop in pitch.

It is tuned by measurement and estimates, not against a recording of a real car. **Options > Audio > Car engine** sets the volume. `./Build.ps1 -TestDrive` includes the sound checks.

## Other sounds

Every other sound is computed as well. Each has its own plain C++ model, built from shared parts in `SynthParts.h` (noise bands, struck bodies, drops), and `SynthSound` plays it.

- **Car** (`RideSynth.h`): tread on asphalt, wind with gusts, water in the arches, rain on the roof and glass, wiper motor and blades, gear lever, handbrake ratchet, doors, stalks, flasher relay, and knocks from kerbs and landings. The cabin passes mostly the low notes.
- **Traffic** (`PasserSynth.h`): the five nearest cars are heard, with their engine, tyres and spray, and drop in pitch as they pass. Vans knock like diesels.
- **Crashes** (`CrashSynth.h`): a thump, sheet metal folding in many small cracks, breaking plastic, glass that keeps falling, and scraping.
- **Flight deck** (`DeckSynth.h`): fire bell, steady gear horn, chimes, switches, cooling fans while there is power, rain on the windshield, wipers, radio static and Morse. `AirframeSynth.h` adds the wheels rolling over the slabs of the runway.
- **Outdoors** (`OutdoorSynth.h`, stereo): rain on the ground or drumming on a roof, wind in the leaves, birds by day in fair weather, your own steps on hard ground and grass, the garage and hangar doors, and light switches. A closed cabin muffles all of it. Near Helsinki the city murmurs, quietest at night, and gulls join the birds.
- **Places** (`PlaceSynth.h`): waves on the nearest shore, livelier in a wind, and a ground power unit on the apron with a truck backing up now and then.

### Rooms, walls and ears

`SoundStage.cpp` treats every sound on its way to the listener.

- **3D sound for headphones** (**Options > Audio**, on by default): each sound reaches the two ears at slightly different times and with a different tone, so you can hear whether it is left, right or behind (`HeadSynth.h`). Turn it off for loudspeakers. With surround speakers the game uses those instead.
- **Rooms** (`RoomSynth.h`): rays around the listener measure how large and how closed the space is. A hangar rings for almost three seconds, the garage for about half a second, a street between buildings a little, and an open field not at all. Cabins are nearly dry.
- **Walls** make what is behind them quieter and duller.
- **Crashes and warnings:** a hard crash dulls your hearing for a second or two. The fire bell and gear horn lower the other sounds in the 737.

`./Build.ps1 -TestSound` checks the models, then stands in a field, the hangar, the garage, by the lake, on the apron and in town and measures what reaches the sound card.

The levels are tuned by measurement and estimates, not by ear or against recordings. **Options > Audio** has a volume for road, wind and rain in the car and one for traffic, weather and birds. `Simulation.Sound.World` drives, brakes, sits in rain and walks away while it measures each sound, and saves the mix to `Saved/SoundTest.wav`.

## Grass

Off the paved surface a tyre has less than half its dry grip, less again when the grass is wet, and the ground drags on the wheels. Tyres do not squeal there; they rustle. Every wheel leaves a track: faint when rolling, torn up to mud when it spins, brakes or slides. The newest 3,000 pieces are kept. The grip values are estimates for road tyres.

On hard ground each tyre squeals by itself (`TireSynth.h`), from how far it is past its grip limit, its load and how wet the road is. `Tools/Art/mud_material.py` builds the mud material. A tread dragged long enough to get hot smokes (`TyreTrace`), less on a wet road and never on grass. The wheels of a landing 737 are spun up from rest by the runway: they leave rubber and a puff of smoke, the main wheels first and the nose wheels when the nose comes down. They bark as they do so.

The landing gear swings on its hinges (`GearRig`): the nose leg forwards between two doors, the main legs inwards with a door each. As on the real aircraft, the main wheels themselves have no doors and end up flush with the belly. `AirframeSynth.h` makes the noise of the flap drive, the gear, its locks and the touchdown, on the engine volume slider. `-Film=jet` with `?Fly?Depart` and `-Film=car` with `?Drive`, both with `-FilmStills`, take stills of both vehicles for checking.

## World map

A radar in the top right corner shows the roads, runway, water, fields, forests and buildings around you, with traffic, aircraft, race rivals and your parked vehicles. It turns with you, and covers more ground as you go faster or higher.

Press **N** for the world map, which fills most of the screen while the car or aircraft keeps running. The wheel zooms at the pointer, dragging moves the map, a right click follows you again, and **N** or **Esc** closes it.

Both are drawn from the geometry the world is built from. **Options > Game > Radar** hides the radar. `./Build.ps1 -TestMap` or `.\SimulationGame.exe --test-map` checks them; the rendered run saves Map*.png in `Saved/Screenshots/WindowsEditor`.

## Settings menu

Open it with **Options** in the main menu. Use the arrows or WASD to select and change, **Q / E** to switch pages, or the mouse.

- **Display:** window mode, resolution, vertical sync, frame rate limit and gamma.
- **Graphics:** quality preset, render scale, [upscaler, frame generation and dynamic resolution](#upscaling-and-dynamic-resolution), each quality group and live car mirrors.
- **Audio:** master, car engine, tyre, road and rain, surroundings, and jet volume.
- **Controls:** mouse sensitivity, inverted Y and field of view for each camera.
- **Game:** HUD, control hints, speed units, weather and frame rate display.
- **Race**, **Car setup** and **Lap times:** see [Race](#race).
- **Keys** lists the bindings. **System** restores defaults or returns to the main menu.

Settings are saved between sessions. Automated test runs never save them.

## Wheel, pedals and yoke

Any wheel, pedal set, shifter, yoke, stick or throttle that Windows lists as a game controller can be used, several at once. Steering works as soon as a wheel is plugged in. Set up the rest in **Options > Wheel** or **Options > Yoke**: *step by step* asks for one control after another, or pick a row and press **Enter**. The left arrow clears a row and **Esc** skips a question.

- **Steering** is degree for degree: the car's own wheel turns 2.6 times from end to end. Set how far yours turns in its driver, and the same number here. Wheels that turn less get quicker towards their ends.
- **Force** comes from the tyre model: the side force of the front tyres behind the steering axis, drive and brake forces, and the weight the steering lifts, less the help of the power steering. The rim goes light as the front tyres begin to slide, tugs over bumps and stops at the ends of the rack. The strength, the bumps, the damping and the least force can be set. *Direction of the force* nudges the wheel and sorts out which way it pushes.
- **Clutch and H shifter:** the clutch bites between a quarter and three quarters of its travel, and heats up when it slips. Without a clutch pedal the lever changes gear by itself.
- **737:** the yoke moves the elevator and ailerons directly, stiffer with speed, and the stick shaker is felt. *Trims itself when you let go* holds the attitude; without it, use the trim buttons. A firm pull takes the autopilot out. The thrust levers take over when they are moved.
- Buttons do what the matching keys do. The keyboard and gamepads work alongside.

The force is switched off when the game is paused or in the background. `Simulation.Controls.Devices` drives and flies with simulated devices. No real wheel or yoke has been tried yet.

## Mechanical systems

Normal launches keep the engines running at spawn. Use these optional Windows shortcuts to practice starting from rest.

| PowerShell command | Starting state |
|---|---|
| `.\SimulationGame.exe --cold` | On foot at home, both vehicles shut down |
| `.\SimulationGame.exe --cold-drive` | Seated in the Skyline with ignition off |
| `.\SimulationGame.exe --cold-fly` | In the runway 737 with battery and engines off |

Press **M** to expand the systems panel. **7** and **8** inject failures only while the panel is open. They persist after you close it and when you leave and re-enter a vehicle. The top number row controls the systems. **P** services the current vehicle with the panel open under the conditions below.

| Key | Skyline | 737 |
|---|---|---|
| I | Start or stop the engine | Connect or disconnect the battery |
| 1 / 2 | | Start or cut the left / right engine |
| 7 | Puncture the front-right tire | Fail the left engine |
| 8 | Start a coolant leak | Fail the right engine |
| P | Repair crash damage and faults, cool and refuel when stopped with ignition off | Repair engines and charge battery when parked at idle with both engines off |

**Skyline.** Press **I** and wait for RUNNING. Fuel consumption depends on throttle and speed. A leaking cooling system leads to reduced torque and eventually a seized engine. A puncture progressively lowers the front-right tire pressure and grip. Repeated hard braking causes [brake](#brakes) fade. Use **I** to switch off before leaving the car if you want to avoid idle fuel use. An empty tank or seized engine requires service.

**737.** The **M** panel names the next step of the start-up at any time. The quick way: battery on with **I**, throttle at idle, then **1** and **2** once each. The ground crew then does the rest, generators, fuel pumps and inertial reference included. Wait for both engines to show RUN before using **T** for the guided circuit. The real way uses the switches (right click for the cursor):

1. BAT on. The battery alone feeds the captain's screens and the standby buses for about 50 minutes.
2. GRD POWER on, or APU to START (wheel) and, after half a minute, both APU GEN switches on.
3. Fuel pumps on, IRS selectors to NAV on the aft overhead.
4. APU BLEED on, both packs off.
5. ENGINE START 2 to GRD (wheel down). When N2 passes 22%, click start lever 2 behind the thrust levers. The switch springs back at 56%. Then engine 1.
6. GEN 1 and GEN 2 on, packs AUTO, probe heat on, APU BLEED and APU off.

Fuel before 20% N2 gives a hot start: the exhaust passes 725 °C and the engine control shuts the fuel off. Put the lever to CUTOFF, let the starter cool the engine and try again. With the EEC switch at ALTN nothing protects the engine. The left igniters need a transfer bus, the right ones also work from the battery.

These are simplified simulator controls with accelerated wear and thermal behavior. The failure modes are gameplay approximations. The parked aircraft simulation pauses when unoccupied. The marked cockpit switches use these same simulator systems.

Run `./Build.ps1 -TestDrive` for cooling, brake fade, tire pressure, fuel exhaustion, service, restored torque, the optional clutch, tire-squeal synthesis, skid marks and cabin mouse look. `./Build.ps1 -TestFlight` checks native engine starts, thrust loss, restart, an airborne failure and cockpit mouse look in Unreal. `./Build.ps1 -TestCold` checks the cold aircraft startup and service controls.

## Drive the Skyline

The parked R34 points down the access road toward the oval. Drive straight through the opening, slow down at the end of the road and turn right onto the marked straight. The garage, road and course share one world.

Stop and press **Tab** to get out. The driver tries the right door first, then the left. If both sides are blocked, move the car to a clear spot. The parking brake engages automatically while you walk around. Re-entering releases it and keeps the position, orientation, selected gear and camera view. The engine keeps its ignition state. This state lasts until you quit or deliberately restart with **R**.

Start directly on the course with `.\SimulationGame.exe --drive` in PowerShell. The engine is running in first gear. Hold **W** to accelerate and tap **E** as the rev bar turns red. Brake before the right-hand bend. The three, two and one stripe boards mark 150, 100 and 50 metres to the turn.

| Key | Action |
|---|---|
| W / S | Throttle / brake |
| A / D | Steer left / right |
| L / K | Headlamps automatic, on, off / main beam |
| Z / X / B | Left signal / right signal / hazard lights |
| V | Wipers automatic, off, slow, fast |
| Esc | Open or close the main menu. It pauses the game and frees the mouse for other windows |
| Q / E | Shift down / up through R, N and gears 1–6 |
| Space | Hold the rear handbrake |
| Shift | Optional clutch pedal: hold to coast and rev, tap **Q/E** to preselect a gear, release to engage |
| Mouse | Look around in every car view. Outside, the camera circles the car; the chase camera swings back when the mouse rests and the car moves |
| H | Recenter the driver view |
| C | Cycle chase, hood, driver and front three-quarter views |
| R | Reset the session and restart at the grid. On the circuit, put the car back on the road and repair it |
| F8 | Testing shortcut: leave the car or walk straight to the 737's boarding door |
| N | World map: wheel zooms, drag moves, right click follows |
| F9 | Put the car on the grid at the Ahvenisto circuit, with you in it (from the car or on foot). During a race, start it again |
| F10 | Photo mode: time stops and a free camera takes over |
| Tab | Enter beside a door or exit while stopped |

For reverse, stop, tap **Q** from first to neutral, then tap **Q** again for R. Use **W** to back up. The clutch is assisted and remains automatic unless you hold **Shift**. With the clutch held, the gearbox opens into neutral so the engine can rev freely and a gear can be preselected; releasing **Shift** drops the clutch into that gear. The gearbox rejects shifts that would over-rev the engine or engage the opposite direction at speed. On hard ground, braking, wheelspin, handbrake slides and sideways skids trigger procedural tire squeal and leave persistent black skid marks on asphalt, concrete and kerbs, but not on grass (the newest 1,600 trail segments are kept).

### Tyres
`Source/SimulationGame/TireModel.h` replaces the Chaos friction circle with a model of the kind racing simulations use. The readout at the bottom right shows each tyre: inner, middle and outer tread temperature, remaining tread, pressure, core temperature and the peak friction available (yellow while sliding).

- **Grip:** Pacejka-shaped curves with combined braking and cornering, load sensitivity, a relaxation length and self-aligning moment. ABS releases a locking wheel on the pedal, not on the handbrake. A limited slip rear differential and ATTESA-style torque transfer drive the wheels.
- **Temperature and pressure:** three tread zones, carcass and inflation gas, heated by sliding, flexing and the brakes, cooled by air, road and water. Grip is best with the tread around 75 to 95 C and about 2.5 bar hot. Tyres start at air temperature at 2.3 bar.
- **Wear and damage:** tread wears with sliding energy, faster when overheated; sliding cold tyres grain, very hot ones blister, and a locked wheel leaves a flat spot that thumps. **P** with the engine off fits new tyres.
- **Wet:** grip falls with road water, more on worn tread, and standing water lifts the tyre at speed.
- **Choice:** road tyres, or soft, medium and hard racing tyres and wets. Racing tyres have 4 to 10% more grip, want to be hotter, wear 1.2 to 3.2 times as fast and are worse in the wet. In winter every car is on studs.

The coefficients are estimates for a 245/40 R18 road-sport tyre, not measured or manufacturer data. There is no separate grass or gravel surface, no rubbered racing line and no force feedback.

### Brakes
`Source/SimulationGame/BrakeModel.h` simulates each disc on its own. Pad friction varies with temperature (a little weak cold, fading above about 420 C), each disc has a fast friction surface over a slower core cooled by airflow and radiation, heat soaks into the caliper after you stop, boiling fluid gives a long soft pedal, pads wear, and a wet disc bites late until the pads wipe it. Disc heat also warms the air in the tyres. The tyre readout shows each disc temperature; the **M** panel adds fluid temperature and pad thickness. **P** with the engine off fits new pads and fluid. Coefficients are estimates for the V-spec's Brembo discs, not measured data.

### Aerodynamics
`Source/SimulationGame/AeroModel.h` gives the Skyline drag, side force and separate front and rear downforce, all rising with the square of the speed through the air. The air moves with the [weather](#weather-and-seasons): headwinds and tailwinds change drag, crosswinds push the car and turn its nose, and temperature, pressure and humidity set the air density. Downforce presses the body onto the springs, so tyre loads and grip follow from it. A lower nose adds front downforce. Close behind another car the slipstream cuts drag by up to about a third and takes some downforce with it. **Settings > Game > R34 rear wing angle** trades rear downforce for drag. The **M** panel shows airspeed, drag and front and rear downforce. The drag coefficient (0.34) is the commonly quoted figure. The downforce and side force coefficients are estimates, as no published figures were found. `./Build.ps1 -TestDrive` coasts the car from about 200 km/h and checks that it slows and loads its tyres as the model says, and that drag and power give a top speed near the roughly 250 km/h quoted for the unrestricted car (258 km/h from the model). The physics engine's default body damping and its engine braking in neutral are switched off, since both dragged like a second atmosphere. The 737's aerodynamics, including wind and ground effect, come from JSBSim.

### Suspension

The R34 has its own multilink suspension model in place of the Chaos springs. Each corner has a 44 kg hub on a tire spring, a coil spring, two-stage bump and rebound damping, progressive bump stops, top-out springs and front and rear anti-roll bars. Camber and toe change with travel, camber produces side force, grip falls off slightly as tire load rises, and roll-centre, anti-dive and anti-squat forces bypass the springs. A five-ray tire envelope lets wheels roll up edges. The links, coil-overs, uprights, half shafts and anti-roll bar arms move with the simulated hubs. Press **M** to see travel, tire load and camber at each corner.

The springs are the quoted factory 39 and 49 N/mm seen through the arms; damper, bar rates and hardpoints are estimates. The hardpoints are in `Source/SimulationGame/R34Hardpoints.h`. The rubber bushes give under load: the front wheels steer slightly out of a bend, the rear ones into it, and the wheels lean and move back a little (`SteerGive`, `CamberGive`). Links are posed between simulated points, so their length can change slightly.

Every surface is uneven in the way real roads are (`RoadSurface.h`, after the ISO 8608 road classes): the runway and the circuit are smooth, streets a little rougher, and grass throws the car about. The same place always has the same bumps.

`./Build.ps1 -TestDrive` also checks ride height, tire loads, squat, dive, roll, full droop, a 1.2 m drop and the F8 shortcut.

### Against the road tests

`Simulation.Drive.Figures` drives the car on the runway and compares it with [Autocar's 1999 test](https://autozine.org/Archive/Nissan/old/Skyline_GTR.html):

| | Game | Autocar |
|---|---|---|
| 0–60 mph | 4.6 s | 4.6 s |
| 0–100 mph | 10.9 s | 10.8 s |
| 30–70 mph | 4.0 s | 3.9 s |
| Quarter mile | 13.1 s at 110 mph | 13.2 s at 111 mph |
| Standing kilometre | 23.7 s at 141 mph | 23.1 s at 137 mph |

It also stops from 100 km/h in 39 m and corners at 0.95 g on warm tyres, for which no published figures were found. The engine makes about 340 hp rather than the official 280, which is what those times take. The clutch slips to pull away, and the turbochargers need time to spool.

### Physics and checks

The prototype uses the [Nissan GT-R V·spec II specifications](https://www.nissan-global.com/EN/HERITAGE_COLLECTION/280_skyline_gt-r_v-spec_ii.html) for dimensions, tire size, mass and engine peaks. The [six forward ratios and final drive](https://www.gtrusablog.com/2014/03/nissan-skyline-gt-r-transmissions-and.html) feed the Chaos transmission. Torque between reference points, rear-biased fixed AWD split, suspension rates, tire grip, brake torque and aerodynamics are approximations. The course uses a single dry surface, including its painted runoff. Engine and tire-squeal audio are synthesized.

Run `./Build.ps1 -TestDrive` for the headless driving test or `.\SimulationGame.exe --test-drive` for a rendered run. Check `Saved/Logs/DriveTest.log` or `Saved/Logs/LauncherTest.log` respectively for the test result and sampled speeds. Rendered checks also save the chase, hood, driver and front three-quarter views under `Saved/Screenshots/WindowsEditor/`.

## Summer Helsinki to Helsinki-Vantaa

The home, garage and handling oval were moved beside the airport, so the drive from the garage to Hangar 01 is now approximately **1 km**. The skyline, waterfront, lakes, background ring road and HEL / EFHK layout are stylized placeholders for a later geographic pass.

1. From the driveway, drive straight across the oval and through the opposite opening. Turn right at the **AIRPORT >** sign and follow the short access road east past the birch and lamp posts, then curve right onto the airport parking approach. The HUD gives the approximate remaining distance to the hangar.
2. Park in a white bay opposite the blue Hangar 01 sign and press **Tab** to get out. Walk across the zebra crossing.
3. Aim at the blue switch beside the entrance and press **E**. Walk through to the forward left door of the United 737 and press **Tab**. Use `.\SimulationGame.exe --airport` for a shortcut directly to the switch with the Skyline parked in a bay.
4. Press **T** at the stand for an optional guided circuit. The aircraft taxis out, takes off, flies a left circuit, lands, brakes and follows the return taxiway to the hangar. Allow about 15 minutes or press **X** for 8× flight simulation speed. Press **T** again to take over manually. Guidance can start only while parked at the starting position.
5. After the aircraft stops, press **Tab** to return to the same walker. Walk back to the parked Skyline and follow the access road back to the garage. The open ends of the hangar let aircraft pass through. The personnel entrance switch works from both sides.

Run `./Build.ps1 -TestWorld` for a headless check or `.\SimulationGame.exe --test-world` for the rendered version. The test samples road clearance and ground support, operates the hangar door, boards the plane, runs a full accelerated circuit and verifies the walker, car and stand on return. It uses test placements between walking checkpoints. Logs are in `Saved/Logs/WorldTest.log` and `Saved/Logs/LauncherTest.log` respectively.

## Greater Helsinki

A 41 × 41 km square of the real country surrounds the airport: measured heights, the coast with its islands, lakes, 5,480 km of roads, 228,000 building parts with their real outlines and heights, and forests of pine, spruce and birch where they grow. Another 82 km square of land and sea lies behind it. The ground reaches from the Gulf of Finland, 38 m below the runway, to hills 60 m above it.

Every road can be driven. Leave the city streets by the roads on the west and north sides, or the lake loop by its west side. The ground, roads and walls near you, your car and low aircraft are solid. The 737 knows the height of the ground below, for its radio altimeter and for crashes.

The airport, home, race circuit, lake road and the streets of the town are the game's own and lie on level ground in the middle. The runway points north, not along the real 04/22.

Sources, all open data:

- Heights: Elevation model 10 m, © National Land Survey of Finland, CC BY 4.0
- Land cover: Corine 2018, © Finnish Environment Institute (SYKE), CC BY 4.0
- Trees: Multi-source national forest inventory, © Natural Resources Institute Finland (Luke), CC BY 4.0
- Satellite picture: contains modified Copernicus Sentinel data 2022
- Buildings: © Helsinki Region Environmental Services Authority (HSY) and the cities, CC BY 4.0
- Roads, further buildings and names: © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright), ODbL 1.0. The road, building and name data in `Content/Land/Helsinki.land` stays under that licence.

To rebuild it, run `Tools/Land/download.py` and `Tools/Land/helsinki.py` (Python with numpy, scipy, pillow, tifffile, imagecodecs, shapely and mapbox-earcut), `Tools/Land/houses.py` in Blender, then `Tools/Art/land_assets.py` in the editor. The automation test `Simulation.World.Land` checks heights, water, the edge of the level ground, solid roads and streaming cost.

## Tampere-Pirkkala

The second airport stands where it really is, 142 km north-north-west of the first, with its 2,700 m runway 06/24, taxiways, aprons, terminal, control tower and lights. Around it lies 41 × 41 km of the real country: measured heights, lakes, 1,216 km of roads, 40,000 building parts and forests, with a satellite picture of the land between the two airports. The city of Tampere is not modelled beyond these. The aircraft can reach it; there is no road from Helsinki.

The sources are the same open data as for Helsinki, except that all buildings come from OpenStreetMap. The runway and its lighting follow the published aerodrome chart. The road, building and airfield data in `Content/Land/Tampere.land` and `Content/Land/Pirkkala.field` stays under the ODbL. `Tools/Land/tampere.py` builds both.

## Graphics

The game renders with DirectX 12 Shader Model 6, virtual shadow maps and Nanite trees and grass.

- **Light:** two photographed skies (HDRI), clear and overcast, light the scene and form the backdrop, blended by the weather. The sun is aligned with the photograph. Above about 2.1 km the view changes to volumetric clouds. Below that the clouds are a photograph and do not drift.
- **Materials:** asphalt, concrete, plaster, brick, bark and turf use scanned colour, normal, roughness and occlusion maps projected in world space. Car paint and trim get a faint ripple and gloss variation.
- **Shade and reflections:** contact shadows, distance-field sky occlusion and screen-space reflections. Beyond the edge of the screen, paint, glass and wet roads mirror views of the world caught along the way (`Surroundings.cpp`), taken again when the hour or the weather changes. **Graphics > Bounced light** chooses how light gets around corners: *Sky light* (default), *Lumen* at any quality level, or *Ray tracing*. Lumen roughly halved the frame rate in an earlier test. Ray tracing appears only on cards that support it and starts with the next launch of `SimulationGame.exe`, which first compiles shaders for several minutes. It has not been seen on such a card yet: the development PC has none.
- **Camera:** filmic tone curve, local exposure, bloom, vignette, light grain, height fog, temporal super resolution and motion blur. **Graphics > Motion blur** sets its strength. It is off on the flight deck.
- **Roads:** cracks, sealed cracks, trenches, wheel paths, oil, manhole covers, tyre rubber on the runway and the racing line, worn paint and broken edges on gravel verges, all from where a point lies on its road (`Tools/Art/road_materials.py`).
- **Plants:** spruces, pines and birches are modelled down to their needles and leaves. Tall grass, lupins, flowers, ferns, bilberry, bushes, reeds, stones and dead wood grow within about 130 m of the camera where the ground suits them (`Undergrowth.cpp`).
- **Buildings:** apartment blocks are put together from modelled wall bays, balconies, entrances and roofs, with rooms behind the glass that light up at night (`kit.py`, `buildings.py`, `prop_assets.py`).
- **Props:** signs, kerbs, guard rails, shelters, bicycles, benches, bins, grandstands, marshal posts, trackside boards, pit tools and airport ground vehicles are modelled in `props.py` and placed by rule in `Scenery.cpp`.
- **Smoke and fire:** tyre smoke, steam, dust, spray and burning engines share one set of puffs lit from the side the sun stands on. They roll along the ground and drift with the wind (`smoke_textures.py`, `effect_materials.py`, `TyreTrace.cpp`). Smoke is pushed round the body of a car and is never drawn inside it, so the cabin stays clear. The 737 leaves furrows and dust instead of rubber when its wheels leave the tarmac.
- **Dirt and wear:** the Skyline gathers dust on the road, mud on grass, brake dust on its wheels and fine scratches in its paint. Rain washes it slowly, and **P** in the systems panel makes it clean and new. Grime runs along the airflow on the 737 (`wet_vehicles.py`, `ASkyline::UpdateGrime`).
- **Hot air** shimmers behind the jet engines and the exhaust, and over asphalt around midday on clear days. Effects at Low turns it off.
- **Camera feel:** the view widens with speed, leans with acceleration, looks into corners and shakes with kerbs, crashes and touchdowns. A controller vibrates with sliding tyres, kerbs, gear shifts, crashes and touchdown. Each has a slider under **Options > Controls** (`CameraFeel.cpp`).
- **Clouds:** cloud shade drifts over the land with the wind. On the way up the photographed sky gives way to volumetric clouds in the same places, which you can fly through and above (`sky_materials.py`).
- **Air:** mist, rain and low sun are lit in depth, so headlights cut beams and trees throw shafts (Shadows at High or above).
- **Water:** ripples and whitecaps follow the wind; shallows show the bottom, foam gathers along the shore and small waves run up a wet beach (`water_material.py`).
- **Grass:** blades grow within about 35 m of the camera, except on paving, water and crops, and thinly in woods. **Graphics > Foliage** at its lowest level removes them from the next start.

`Source/SimulationGame/Daylight.cpp` sets up the light and camera, `Lawn.cpp` the grass. To rebuild the assets, run `Tools/Art/photo_assets.py` (ordinary Python; downloads the sources), then `photo_materials.py` and `scenery_assets.py` in the editor commandlet. `road_textures.py` and `road_materials.py` make the roads, `plant_assets.py` the undergrowth. `trees.py`, `plants.py` and `grass.py` model the plants in Blender. The skies and scans are from [Poly Haven](https://polyhaven.com) under CC0.

The runway carries designators, touchdown zone bars, tyre rubber and lighting (approach, threshold, edge, centre line, taxiway and a working precision approach path indicator), laid out in `Source/SimulationGame/RunwayDetail.cpp`. Apartment blocks have framed windows, balconies, entrances and gabled or parapet roofs, set along streets with yard trees. Forest density follows **Graphics > Foliage** from the next start. The first start after a shader model change compiles shaders for several minutes.

For frame rate, shadows and anti-aliasing default to High and everything else to Epic, at native resolution. Lowering **Graphics > Render scale** upscales the image and is much faster: on a GTX 1060 3GB at 1920 x 1080 the six benchmark views averaged 52 FPS at 75%, against 28 FPS for Epic at 100% (measured 25 December 2026). At the defaults, the same views at 1920 x 1080 and 100% on that card before and after the new lighting and materials (27 December 2026, one run each):

| View | Before FPS | After FPS |
|---|---:|---:|
| Approach | 33.3 | 32.1 |
| Crossing | 40.5 | 36.9 |
| Final | 34.4 | 32.8 |
| Home | 30.1 | 25.0 |
| Lake | 42.3 | 39.2 |
| Town | 45.2 | 40.2 |

Raise **Graphics > Render scale** and the individual levels on faster hardware. **Restore default settings** returns to this profile. Settings saved by earlier builds move to it once. The car mirrors render without Lumen, contact shadows, bloom or distant objects, at most one per frame and only while on screen.

### Upscaling and dynamic resolution

- **Upscaler:** *Unreal TSR* is the default. *Intel XeSS* works on cards of any make. Install it once with `powershell -ExecutionPolicy Bypass -File Tools/GetXeSS.ps1` (252 MB, under Intel's licence), then run `./Build.ps1`. At 100% render scale it took about 4 ms less than TSR on a GTX 1060 3GB at 1920 x 1080. At 60% the two cost about the same.
- **Frame generation:** XeSS draws frames in between, where the card supports it. It takes effect at the next start of `SimulationGame.exe`. It adds a little delay to the controls. It has been switched on in a short test on a GTX 1060, but its smoothness has not been judged.
- **Dynamic resolution:** holds a chosen frame rate by lowering the render scale, down to 50% and never above **Render scale**. Off by default. Photo mode always uses the full scale.
- DLSS and FSR are not offered: neither has a finished plugin for Unreal 5.9 yet.

`./Build.ps1 -TestResolution` goes through the upscalers and checks that the resolution gives way and recovers.

### Forests

About 200,000 to 340,000 trees stand in groves of sixteen, depending on **Foliage**. Single trees load by region within 700 m of the camera and a few seconds ahead of it, and unload beyond 900 m. Farther off a grove is one light mesh with the same trees in the same places, drawn as far as the horizon (`Woods.cpp`, `Tools/Art/groves.py`, `grove_assets.py`). `./Build.ps1 -TestWorld` includes a flight across the map that checks the loading.

On a GTX 1060 3GB at 1920 x 1080 and the default settings, milliseconds a frame on the graphics card before and after (29 December 2026, one run each):

| Scene | Before | After |
|---|---:|---:|
| Home | 31.0 | 27.8 |
| Crossing | 37.3 | 34.0 |
| Approach | 37.7 | 29.1 |
| Lake | 33.4 | 31.0 |
| Town | 25.8 | 24.1 |
| Rain | 48.8 | 42.7 |
| Night | 48.6 | 41.0 |
| Hangar | 59.8 | 54.4 |
| Grid | 40.3 | 37.5 |
| Cabin | 43.4 | 40.6 |
| Cockpit | 38.8 | 35.4 |

### Frame budget

`Tools/budget.json` sets how many milliseconds a frame may take on the graphics card at each quality level. `Tools/budget.py` records eleven scenes, lists the cost by kind of work and marks what is over. Record before and after a change and compare the two:

```
python Tools/budget.py record before
python Tools/budget.py record after
python Tools/budget.py compare before after
```

`--levels Low,Epic` and `--scenes Cabin,Rain` narrow it down. Milliseconds on a GTX 1060 3GB at 1920 x 1080 and 100% render scale, in clear weather except where named, 31 December 2026:

| Scene | Low | Medium | High | Default | Epic |
|---|---:|---:|---:|---:|---:|
| **Budget** | **16.7** | **22.2** | **28.6** | **33.3** | **40.0** |
| Home | 10.6 | 19.2 | 27.1 | 31.2 | 48.4 |
| Crossing | 12.3 | 24.2 | 32.7 | 36.3 | 58.0 |
| Approach | 13.5 | 22.5 | 27.8 | 29.9 | 49.1 |
| Lake | 13.0 | 22.1 | 27.6 | 31.9 | 53.3 |
| Town | 10.6 | 17.3 | 19.7 | 21.4 | 36.4 |
| Rain | 13.2 | 28.9 | 41.4 | 40.0 | 66.9 |
| Night | 13.1 | 29.2 | 39.1 | 38.0 | 66.0 |
| Hangar | 16.0 | 36.2 | 49.3 | 51.8 | 79.3 |
| Grid | 14.1 | 28.4 | 38.3 | 37.4 | 67.8 |
| Cabin | 17.4 | 30.5 | 38.0 | 37.8 | 66.8 |
| Cockpit | 15.8 | 25.9 | 29.0 | 31.5 | 54.9 |

Low fits, apart from the cabin. At the default settings home, the approach, the lake, the town and the 737's flight deck fit too. The hangar with its many lights is the furthest off. One start can differ from the next by a tenth or more when the card runs out of memory, so repeat a recording that surprises.

`--tries file.txt` records every scene once more after each line of a file, such as `nofog; ShowFlag.Fog 0`: a name, then console commands. It shows what a feature costs within one run.

## Lake road and performance

Drive across the handling oval and out the same opening used for the airport. **Turn left for the lake** or right for the hangar. The new road runs west for about 4 km to the east shore. Follow either direction around the loop, or drive straight into the parking area and walk to the jetty between the sauna and cafe. Return via the east junction. The branch and loop total **8.53 km** of two-way pavement. This is a fictional summer destination. Buildings are exterior scenery and the water is a visual surface.

| Control or command | What it does |
|---|---|
| `.\SimulationGame.exe --lake` | Start in the Skyline approaching the lake junction. |
| **F7** | Toggle frame rate, mean frame time and the number of loaded lake scenery sections. |
| `.\SimulationGame.exe --benchmark` | Run an offscreen 1280 x 720 comparison at home, at the airport crossing, on approach and at the lake. |
| `.\SimulationGame.exe --test-lake` | Check route clearance and support, drive and stop, unload and reload shore detail, and verify the same parked vehicle. |
| `./Build.ps1 -TestLake` | Run the lane, movement, prediction and parking checks without rendering. |

Run rendered checks separately. Search **Scene benchmark** in `Saved/Logs/LauncherTest.log` after each run. The benchmark warms each fixed view for three seconds and measures six seconds of frame intervals, reporting mean FPS, 95th-percentile frame time and background car updates per frame. The lake test also measures the initial four-second acceleration and saves LakeDrive.png and LakePier.png under Saved/Screenshots/WindowsEditor.

The road, ground collision, landmarks and vehicles persist. The game loads detailed forest and roadside posts in up to two sections per 10 Hz tick, out of 54. It looks two seconds ahead up to 1 km, loads within 570 m of that predicted path and unloads beyond 780 m to avoid repeated changes at the boundary. Distant cars update at 10 Hz beyond 200 m. Nearby cars update every frame. This runtime system covers the procedural lake corridor. The forests on the rest of the map load by region ([Forests](#forests)). Ground, buildings and roads stay loaded.

### Local performance sample

One offscreen Windows run per build on 22 December 2026 compared the same views at 1280 x 720. The baseline was commit `0551e5c`. Each of the 36 background cars updated every frame before the change. The modest FPS differences can vary between runs. These are short samples of the editor runtime on one machine.

| View | Baseline FPS | Expanded FPS | Baseline p95 ms | Expanded p95 ms | Car updates per frame after |
|---|---:|---:|---:|---:|---:|
| Home | 85.4 | 88.0 | 12.38 | 11.88 | 4.1 |
| Crossing | 89.3 | 90.3 | 11.70 | 11.58 | 5.8 |
| Approach | 87.0 | 89.1 | 12.03 | 11.62 | 4.0 |
| Lake | n/a | 99.2 | n/a | 10.55 | 3.6 |

The separate lake drive averaged 92.1 FPS with 11.40 ms p95 before the screenshot request. The HUD showed a short 29 FPS interval at capture. Twelve of 54 lake sections were resident by the pier. The test samples both lanes for clearance, physically drives the approach, then uses test placements to verify unloading, reloading and vehicle persistence.

## Ahvenisto race circuit

A full-size copy of Finland's Ahvenisto circuit lies just south of the airport apron. Press **F9** to go to the grid, or drive: leave the main road at the blue **AHVENISTO** signs and follow the access road into the paddock. It crosses the lap, as it does at the real circuit.

- **Layout:** OpenStreetMap centreline at 1:1 and true north, driven clockwise. The model measures 2,797 m along the centreline; the published length is 2,840 m.
- **Height:** the National Land Survey's 2 m elevation model, unscaled. The lap spans 32.0 m, the same as the published figure, with gradients up to 14%. The survey shows bare ground, so the bridge where the lap crosses itself is interpolated from the road on both sides.
- **Estimated:** track width where no edge is mapped (10 m, 13 m by the pits), camber, kerbs, barriers, brake markers, the paddock buildings' height and the exact start line, which is placed beside the mapped pit shelter.
- **Timing:** the clock starts when you cross the line. The panel shows the current, last and best lap, the gap to your best lap in this session and a map. Leaving the road with the whole car marks the lap TRACK LIMITS and it cannot become the best. The best lap is saved with the settings.
- **Ghost:** a see-through car drives your quickest lap beside you when there is no race on. The ten quickest laps are listed under **Lap times**, with tyres, weather and date, and kept in `Saved/Laps`.
- **R** puts the car back on the nearest piece of road instead of reloading the world.

| Command | Purpose |
|---|---|
| `.\SimulationGame.exe --track` | Start on the grid. |
| `./Build.ps1 -TestTrack` | Check length, heights, road surface and clearance along the lap and access road, then drive a timed lap and try R and F9. |
| `.\SimulationGame.exe --test-track` | The same with rendering; saves Track*.png in `Saved/Screenshots/WindowsEditor`. |

`python Tools/Track/ahvenisto.py` rebuilds `Content/Tracks/Ahvenisto.track` from the source extracts beside it.

Layout data © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright), ODbL 1.0. The extract in `Tools/Track/ahvenisto_osm.json` stays under that licence. Contains data from the National Land Survey of Finland Elevation model 2 m, [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Published circuit figures: [Wikipedia](https://en.wikipedia.org/wiki/Ahvenisto_Race_Circuit), [Racing Circuits](https://racingcircuits.info/europe/finland/ahvenisto.html).

## Race

**New game > Race** opens the race page. **Start the race** lines you up behind four computer drivers in red, yellow, white and green Skylines; **Start a time trial** gives you the circuit to yourself. Hold the throttle whenever you like: the cars are released when the five red lights go out.

- **Rivals** drive the same simulated car as you, through the same throttle, brake, steering and gears. Each plans its own pace round a computed racing line, follows, overtakes and leaves room alongside, and slows for rain or worn brakes by the grip it feels. Skill differs between them, and they make mistakes now and then. **Rivals** sets how good they are, from relaxed to expert. In the dry they lap in about 1:35 to 2:00. Marshals put a stranded car back on the road after four seconds.
- **Collisions** are physical between all cars. Slipstreaming works too.
- **Display:** position, lap, current, last and best lap, the running order with gaps, and a map with every car. Cutting across the infield does not count.
- **Finish:** the winner, everyone's race time, gap and best lap, and your own laps. **Enter** hides the result, **F9** races again (it also restarts a race in progress).
- **Leaving:** drive out on the access road, get out of the car or jump to the 737, and the rivals, times and positions disappear.
- **Length:** 1 to 30 laps, three to begin with.
- **Qualifying** (0 to 3 laps): everybody drives alone, and the quickest clean lap starts first. **Enter** skips it. Without it you start last.
- **Pit lane:** on the inside before the start line, with a 60 km/h limit; speeding costs 5 seconds. Stop between the boards to choose tyres, fuel and repairs with the arrows, and press **Enter**. The work takes as long as it needs. Rivals come in for worn tyres, damage, fuel, or when the weather no longer suits their tyres.
- **One pit stop required:** missing it costs 30 seconds.
- **Tyre wear and fuel use** can run up to ten times faster, to make a short race need a plan.
- **Car setup:** tyres, pressures, springs, dampers, anti-roll bars, brake balance and rear wing. Changes work at once, except in a race, where they are made at a pit stop.

| Command | Purpose |
|---|---|
| `.\SimulationGame.exe --race` | Go straight to the grid. |
| `./Build.ps1 -TestRace` | Drive a full three-lap race with the computer in every car at four times speed, then check timing, results, a collision and leaving. Then a race weekend with qualifying and pit stops. |
| `.\SimulationGame.exe --test-race` | One rendered lap at normal speed; saves Race*.png in `Saved/Screenshots/WindowsEditor`. |

The rivals use `SkylineRival.vmesh`, a copy of the car at a tenth of its triangles. Rebuild it with `Tools/Art/skyline_rival.py` in Blender after changing the Skyline.

## Helsinki traffic

- **Real roads:** up to 44 cars and vans drive the real streets, roads and motorways around you. At every junction they choose where to go, signal, slow down and give way to larger roads and to the right. They keep to the speed limit of the road, pass slower cars in the second lane or, where the view is clear, on the other side, and stop for you and for people on foot.
- **Home road:** 36 more use the road between home, town and airport. They pass each other on the straights, and go round a car you have left on the road.
- **Pedestrians** walk near the relocated home beside the airport and outside the hangar: seven people with their own builds, faces and clothes. Their feet stay planted while the body moves over them, heel first and off the ball of the foot, and find the height of the ground at every step. They slow down, stop, turn round on the spot and set off again without a jump (`PersonRig.cpp`). Passengers check approaching traffic before crossing. In showers they put up umbrellas and walk faster. Bodies, clothes and hair come from MakeHuman's CC0 assets (`people.py`, `people_assets.py`); `./Build.ps1 -TestTraffic` checks their gait.
- **Airliners:** four 737s fly in from other cities, join the approach three nautical miles apart, land, taxi to a gate, wait there, push back and leave again. They go round when the runway is occupied, and climb or descend away from you in the air.
- **Tower:** Helsinki Tower (118.600) and Ground (121.700) clear every movement. In the 737, press **Y** to call: for taxi, for take-off, for landing and after vacating the runway. You wait your turn, are told about other aircraft nearby, and are sent round if somebody is on the runway. Messages are shown, and spoken inside the flight deck by the English voices installed in Windows. The guided circuit makes its own calls.

The automation tests `Simulation.Helsinki.Traffic`, `.Tower` (an hour of flights: separation, runway use, touchdowns) and `.Roads` (four places on the map) check all this.

## Fly the 737-800

Run `.\SimulationGame.exe --fly` in PowerShell to start on the prototype runway with both engines running. This shortcut skips the drive and taxi. A guided circuit started here ends on the runway. Boarding and exiting keep the same aircraft, fuel and car in the world.

For a first flight in this game, hold **W** for full power. At 140 kt hold **Down** for about two seconds until the pitch target reads +12, then release. The nose comes up at about three degrees a second. After liftoff press **G**. Use **C** to cycle between chase, captain and exterior views. In the captain view, move the **mouse** to look around the flight deck and press **H** to recenter. Press **J** to toggle the cockpit HUD. The captain view opens with the HUD hidden while the systems panel is closed. The HUD shows airspeed in knots, height above the flat field in feet, heading and vertical speed in feet per minute.

| Key | Action |
|---|---|
| W / S | Increase / decrease throttle, release to maintain |
| Down / Up | Raise / lower pitch target |
| A / D | Bank left / right, release to maintain target |
| Home | Set both attitude targets to zero |
| Q / E | Rudder and ground steering left / right |
| F | Next flap setting: 1, 5, 15, 30, 40, then up. Over the lever, the mouse wheel moves through all nine detents |
| G | Toggle gear when clear of the ground |
| B | Hold speed brake |
| Space | Hold wheel brakes |
| V | Hold reverse on the ground above 20 kt, throttle returns to idle |
| Tab | Exit when stopped at idle, or board on foot |
| T / X | Start guided circuit or take over / toggle 8× while guided |
| Mouse / H | Look around the cockpit / recenter the view |
| Right mouse | Freeze the view and show the cockpit cursor, or resume looking around |
| Left mouse | Operate the highlighted control |
| Mouse wheel over thrust levers | Increase or decrease thrust by 5 percentage points |
| J | Toggle the cockpit HUD |
| R | Reset the aircraft on the runway |

### From Helsinki to Tampere

**New game > Fly** goes between Helsinki runway 36 and Tampere-Pirkkala runway 24 or 06, 77 nautical miles and about 25 minutes. The route is in the flight computer when you sit down, with its cruise altitude, descent and landing.

- **Fly it yourself:** take off, then press LNAV, VNAV, A/T and CMD A on the autopilot panel. VNAV climbs, holds the cruise and follows the path down. Within about 14 miles press APP and then CMD B: both autopilots together land, keep to the centreline and brake if AUTO BRAKE is set. One autopilot alone lets go at 100 ft.
- **Let the crew fly it:** **T** hands over the whole flight, and takes it back at any moment.
- **X** runs time at 8× while the autopilot holds the route.
- Both runways have an instrument landing system. Helsinki 36 is on 110.30, Tampere 24 on 110.10, with the VOR beacon PIR on 116.20. The flight display shows the diamonds and the approach's name, and the map the route and centrelines.
- Set the landing altitude and the runway course on the panels for the airport ahead, or leave them as the crew set them. Tampere's tower, ground and weather information have their own frequencies on the radio panel.

`Simulation.Flight.Route` flies the whole way and checks the climb, both beams, the touchdown and the stop.

For a return in the prototype, line up with the long white markings, extend the gear and use power and pitch to manage descent. Ease the nose up before touchdown. Lower the nose, reduce power to idle and hold **Space** to stop. The parking brake engages automatically. Use **R** to recover from a failed flight.

### Flight model and checks

In the 737 captain view, look toward a panel before right-clicking. Move the crosshair over a cyan square for the control name and status. Right-click again to look elsewhere. Moving the mouse up looks up in both vehicle interiors.

- Look up for the **forward overhead**, printed and laid out like the NG panel: flight controls and fuel, electrical, anti-ice, hydraulics, cabin signs, air conditioning, cabin pressure, and the lights and engine start strip. Click a control, or turn selectors with the wheel. Red-guarded switches need one click to lift the cover and another to throw them.
  - Annunciators, meters, gauges and digital windows follow the simulation: pumps and generators, bus transfer, crossfeed, hydraulic pressure, bleed ducts and packs, APU exhaust temperature, cabin altitude and differential pressure.
  - **Electrical:** the two engine generators, the APU and ground power each feed a transfer bus, never two on one. The generator switches are sprung: ON takes the bus from whatever fed it. With BUS TRANS at AUTO one source feeds both, and the galleys are shed. Three rectifiers, the battery charger, the standby inverter and eleven buses follow from that (`JetElectrics.h`), and every circuit breaker hangs on its real bus, so screens, pumps, heaters and radios go dark with it. The meters read any source or rectifier. DRIVE disconnects a generator until ground service.
  - **ENG START** at GRD needs duct pressure with both packs off: use APU bleed, or ground power on the stand. Keys 1 / 2 are a shortcut that skips this.
  - **Aft overhead:** inertial reference, slat and gear lights with a test, engine control (EEC), passenger oxygen (drops by itself above 14,000 ft of cabin), flight recorder and the overspeed and stall warning tests. The clacker also sounds above 340 kt or Mach 0.82.
  - Anti-ice bleed costs a little thrust, the wipers sweep, and armed emergency lighting comes on if power is lost. 
- **Glareshield:** fire warning, master caution and system annunciators follow the overhead. Press master caution to acknowledge, a system light to recall, fire warning to silence.
- **Main panel:** display selectors and brightness knobs change what the six screens show; N1 and speed reference bugs, fuel flow/used and autobrake (RTO to MAX) work.
- **Fire switches:** click to pull one, which shuts that engine's fuel, hydraulics, bleed and generator, then turn it with the wheel to discharge the left or right bottle.
- **Behind the thrust levers:** parking brake, stabiliser trim cutouts and gear horn cutout.
- **Aft electronic panel** (look down and back): COM and NAV radios with tune and transfer, transponder, fire test, audio selectors, pedestal flood light, lamp test, aileron and rudder trim.
  - **ILS and VOR:** NAV 110.30 is the runway 36 ILS (localiser, glideslope and DME on the flight display); 114.20 is a VOR with a bearing pointer on the map.
  - **Yokes and instruments:** autopilot disconnect, trim and push-to-talk buttons on both yokes; click any clock to start, stop and reset the chronometer; wheel over the standby altimeter to set its pressure.
  - **EFIS:** WXR (returns only in rain), STA, WPT, ARPT, DATA, POS, TERR, FPV, MTRS and the VOR1/VOR2 selectors all change the displays. TERR colours the ground by how far it lies below the aircraft. With the transponder at TA/RA the map shows other aircraft with their height difference, amber when they come close.
  - **Radio:** with VHF1 or VHF2 selected on an audio panel, tune 135.075 for weather information, 118.6 for the tower (which reacts to your transponder code and mode) or 121.7 for ground. NAV1 / NAV2 plays the station identifier in Morse.
  - **Sound:** fire bell, gear horn, caution and cabin chimes, switch clicks and equipment fans. **IRS** selectors sit on the aft overhead; off or realigning removes attitude and map, and alignment needs a parked aircraft (about 20 seconds).
  - Unheated forward windows fog up in rain, mist or freezing air, and an unheated probe gives an airspeed disagreement in heavy rain. FLT, CAB, PA and SVC on the audio panels reach the first officer, cabin crew, passenger address and ground crew.
- On the glare shield, CMD starts or stops the guided circuit and CWS commands level flight. These are simulator shortcuts. Gear selection retains the ground lock.
- Look down and right for engine start/cutoff switches, flaps, speed brake and thrust. Clicking the thrust levers selects idle. Clicking the speed brake latches it until the next click. The B key still extends it while held.
- The cursor temporarily hides the HUD. Changing views, resetting or leaving the plane returns to mouse look.

JSBSim runs at 120 Hz and handles propulsion, aerodynamics, fuel and wheel contact. Unreal displays the local north/east motion over a flat test field. The sound of the two CFM56 engines is synthesised in `TurbofanSynth.h` from their shaft speeds: the blade passing note of the fan, the buzz-saw of its supersonic tips at take-off power, the core, and a jet roar that grows steeply with thrust. It depends on where you stand, whine ahead and roar behind, arrives late and duller from far away, and is muffled on the flight deck by the wall and the rush of air. The passing traffic uses the same engines. `Simulation.Sound.Jet` checks it. The 3.4 km runway, circuit headings and guidance are local to the game world. The aircraft has simplified collision for boarding. Terrain following, obstacle impacts, expanded navigation data, physically simulated cockpit switches and a geographically accurate airport remain open.

The local build adapts the [generic JSBSim 737](https://github.com/JSBSim-Team/jsbsim/blob/v1.3.3/aircraft/737/737.xml) by Dave Culp and Aeromatic. The exterior uses [Boeing's 737-800 dimensions](https://www.boeing.com/Commercial/737ng). Mass, inertia, gear and engine tuning are estimates. Lift with each flap setting, drag, thrust with height and fuel burn are set so that the aircraft flies to published figures, which `FlightFigures.exe` (part of `./Build.ps1 -TestFlight`) measures:

| | Game | Published |
|---|---|---|
| Take-off field at 70.5 t, flaps 5 | 1,800 m | [2,300 m](https://learningzone.eurocontrol.int/ilp/customs/ATCPFDB/details.aspx?ICAO=B738) |
| Initial climb at 165 kt | 3,400 ft/min | 3,000 ft/min |
| Climb at 290 kt to FL240 | 1,700 ft/min | 2,000 ft/min |
| Cruise at FL350, Mach 0.785 | 457 kt, 2,380 kg/h | 460 kt, about 2,400 kg/h |
| Stall at 54.4 t: clean, flaps 5, 30, 40 | 140, 115, 107, 105 kt | 140–160 clean, 110 with flaps 30 |
| Landing from 50 ft at 65.3 t | 1,050 m | [1,600 m field length](https://booksite.elsevier.com/9780340741528/appendices/data%2Da/table-2/table.htm) |

The published field lengths include safety margins. In play the aircraft weighs 62 t with ten tonnes of passengers and freight. The autopilot and guided circuit fly the approach speed for the weight and flaps, the speed tape shows an amber and a red band above the stall, and the stick shaker rattles the yokes 6% above it.

The remaining aerodynamic tables are generic. This is an entertainment prototype, unsuitable for flight training. The upstream beta XML carries a GPL notice and a separate note against sale. Keep the generated data local and resolve permissions or replace it before distribution.

Run `./Build.ps1 -TestFlight` for the native takeoff, touchdown, braking and full circuit checks followed by the Unreal headless flight test. Run `.\SimulationGame.exe --test-flight` for the rendered Unreal test. Check `Saved/Logs/FlightTest.log` or `Saved/Logs/LauncherTest.log` for the result. The rendered run saves FlightDeck.png, FlightDeckPedestal.png, DeckCursor.png, FlightDeckClimb.png, United.png and Flight.png under `Saved/Screenshots/WindowsEditor/`.

## Vehicle art

The Bayside Blue body follows the 1999 BNR34 GT-R V-spec. The exported shell measures 4,600 × 1,785 × 1,360 mm from the road plane, excluding mirrors. The wheelbase is 2,665 mm, with 1,480 mm front and 1,490 mm rear tracks. The static model uses 130 mm ground clearance. See [Nissan's 1999 technical specifications](https://uk.nissannews.com/en-GB/releases/nissan-skyline-gt-r-technical-specifications). Panel contours, overhang split, trim and paint color are estimates from the reference photographs. The driving suspension changes the ride height.

The sides, windows, roofline and wheel openings are measured from the profile photographs: a plain door with one pressed crease, haunches that run out into it, a black sash around the glass and joints for the side skirts. `flank` in `skyline_body.py` holds that shape. The car has about 865,000 triangles in the full model with its cabin and suspension, drawn with Nanite, and 157,000 in the rivals' copy.

The exterior uses a separate `Coachwork` mesh with flared arches, curved glazing, a two-stage rear wing, recessed grilles, reflector bowls, lens covers and panel seams. `M_R34Paint` uses a metallic base with fine aluminium flake and a glossy clear coat with a faint orange peel (`wet_vehicles.py`). Screen-traced reflections are off for the whole game because they speckled the paint, so glossy surfaces reflect the sky. The mesh checks measure the shell independently from the cabin, wheels and mirrors.

Press **C** twice from the Skyline chase camera to sit on the right. Use **J** to toggle the cabin HUD and **H** to center the view. The cabin follows the [R34 reference collection](References/README.md), especially the 1999 V-spec dashboard and seat photos.

- The brushed instrument cluster has a 180 km/h speedometer, 10,000 RPM tachometer, fuel and coolant gauges, simulated oil-pressure inset and a session odometer. Speed and RPM follow Chaos Vehicles, fuel and coolant follow RoadSystems, and oil pressure is estimated from RPM and oil temperature. The speedometer saturates at the top of its factory scale.
- The multifunction display follows the factory layout with boost, throttle, injector duty, oil temperature, water temperature, exhaust temperature and intake temperature. Boost, injector, exhaust and intake values are estimates from engine load and RPM. Oil temperature warms more slowly than the water, rises with sustained high RPM and load, thins the oil (lower pressure) and reduces power when overheated. The **M** panel also shows it.
- The steering wheel follows the front wheels through about 2.4 turns lock to lock. The gear lever moves through the H pattern by way of neutral, and the clutch, brake and throttle pedals move. The radio, climate panel and MFD buttons are decorative.
- The wheel, gear selector and parking brake animate with vehicle inputs and selected gear. The cabin includes patterned cloth seat surfaces, bolsters, molded door cards, switches, speaker grilles, carpet, pedals and headliner. The center rear-view mirror and both door mirrors have sculpted OEM-style housings, recessed glass and live HDR reflections projected from the driver's eye position. The side glass uses a wider field of view to approximate convex optics. Reflections also update when viewed near the car from outside.

The R34 front end is one skin wrapped from wheel arch to wheel arch in `Tools/Art/skyline_front.py`. The bumper, grille mask, swept lamps, wing tips and creased bonnet are all cut from it, following the reference photographs and Nissan's overall dimensions. `Tools/Art/skyline_rear.py` builds the tail the same way: stepped bumper, lower opening with strakes, lamp panels, boot lid and wing. The proportions are read from photographs, not measured from a car.

The R34 wheel model follows the photographed factory six-spoke titanium-finish alloy, with broad spokes tapering out from a small hexagonal GT-R cap, bead flange, valve stem, wheel weights, convex tire sidewalls, 245/40ZR18 markings and tread blocks modeled with recessed channels. Nissan lists 18x9JJ wheels and 245/40ZR18 tires in the [R34 factory wheel specification](https://faq2.nissan.co.jp/faq/show/988?category_id=230&site_domain=default). The original tire branding is represented in the generated texture and the tread is an approximate summer performance pattern. The tire's material uses albedo, normal and roughness maps. Smooth swept rotor faces have fine circumferential wear, visible vent ribs and gold calipers. Each brake upright moves with suspension and steering, while its wheel and rotor spin independently. Black wheelhouse liners shield the opposite side of the car. Tire deformation under load and brake hardware dimensions remain approximations.

The rendered test checks the wheelbase and tracks and captures `R34BodyFront.png`, `R34BodyRear.png`, `R34BodyProfile.png` and `R34BodyNose.png`. It also captures `R34Wheel.png`, `R34Tread.png` and `R34RearWheel.png` at wheel height and verifies the four separate steering/suspension and spinning pivots.

`./Build.ps1 -TestDrive` also checks the steering wheel, gear lever, pedals and oil temperature, and captures `Cabin*.png` views. The cabin is hand-built from the reference photos, so shapes, leather grain, stitching and labels are approximations. The door cards, console and switches follow the photos part by part: the driver and passenger doors differ, and the trim has a projected leather grain (`M_Trim`, texture `T_R34_GRAIN`). The controls added for appearance, such as the window switches, hazard switch and door handles, do not operate.

The 737's wings bend (`WingFlex.h`). Each is a sprung mass driven by the lift and load factor from JSBSim: the tips rise about a metre in level flight, more in a hard pull, shake in rough air and dip at touchdown. The `Wing` layer and the flaps, slats, spoilers and ailerons share one curve, drawn by `M_Airframe`; the fans, lamps and engines follow it. The stiffness is an estimate, not Boeing data.

Grass bends (`Trodden.h`). A map of the 64 m around the camera tells every blade which way it leans and how far. Wheel tracks stay down and return when you come back to them, up to the last 6,000 pieces; footprints rise within half a minute, and tall plants spring back after a car has passed over. Behind the 737's engines the grass flattens and flutters with thrust, ahead of them with the reversers out. `lean` in `material_graph.py` reads the map for `M_Grass` and `M_Plant`. Other aircraft do not blow on the grass.

Asphalt has depth within 17 m of the camera: `relief` in `road_materials.py` marches the line of sight through the stones (about 5 mm) and cracks (over 1 cm), moves the pictures to match and adds the small shadows the sun casts. Paint on the road follows the same relief. Joints between paving passes and repairs are still flat.

Light levels and exposure (`Eyesight.h`): the outdoor light is known in lux for every height of the sun and cloud cover, and lamps are given in candelas, lumens and kelvin. The scene keeps units of its own. Lamps are scaled by the root of the real ratio, which keeps half of the real gap in stops: headlamps vanish in sunlight, and garages do not turn black. A light meter at the eye and at what it looks at opens or closes the exposure over a second or so. **F7** shows lux, EV and the eye's adaptation. The garage has four 4000 K battens on its switch and Hangar 01 has high-bay lamps, all rectangular area lights; `Ceiling` in `Daylight.cpp` adds more rooms.

The grade follows the hour and the weather: noon, low sun, night, cloud and lit rooms each have a white balance, colour and contrast of their own. The filmic curve was compared with plain ACES and AgX and kept, as AgX looked flat and grey here.

Vehicle surfaces up close:

- **Grain:** `Tools/Art/trim.py` makes leather and plastic (`M_Trim`) and fabrics (`M_Cloth`). Two sizes of grain are measured on the mesh itself, and fade before they get smaller than a pixel. Tyres, castings and concrete have a fine layer of their own.
- **Cloth:** seats, carpet, mats, headliner and sheepskin catch light where they are seen edge on.
- **Brushed metal:** brake discs, wheel lips, the console plate and the 737's engine lips stretch their highlights across the lines. The engine does not draw this on Nanite meshes, so those parts have separate `_Brushed` meshes.
- **Occlusion:** the `VehicleMeshes` commandlet works out how open each point is to the light, and from which side. It stores this in the vertex colours: green, and blue with alpha; red stays crash damage. Rerun it after exporting a model.
- **Calm highlights:** curved edges and distant window glass turn blurrier instead of sparkling.

Run `SimulationGame.exe --test-drive` for the rendered driving and cabin checks, including fuel and coolant gauge tracking and odometer distance. The test saves R34Cabin.png and R34CabinConsole.png in `Saved/Screenshots/WindowsEditor`.

Press **C** once from the 737 chase camera for the left seat. The flight deck was rebuilt towards the **United Boeing 737-824 N35204** flight deck photographed on 28 November 2024 ([JetPhotos 11631903](https://www.jetphotos.com/photo/11631903)):

- Six display units: captain and first officer PFD/ND pairs, the upper EICAS and the lower centre engine/system display. Both PFDs draw moving tapes, attitude, heading and vertical speed. Each navigation display plots the local runway, stand, wind, true ground track, heading and guided-course cue. The upper and lower engine pages display JSBSim N1, N2, exhaust temperature, fuel flow, oil pressure and temperature, thrust, fuel load and configuration. The standby attitude indicator, airspeed and altitude needles, compass and elapsed flight clocks update in real time.
- Recessed mode control panel between two EFIS control panels with live MCP windows, the left/right `A/C 0204` placards, warning annunciators, painted legends and 3D knobs and switches.
- Overhead panel with guarded, rotary and three-position controls, annunciators and gauges, a detailed centre pedestal with CDUs, thrust levers, speed brake and flap handles and stabiliser trim wheels, floor-mounted yokes with the captain's clipped checklist, ribbed rudder pedals and panel lighting controls, landing-gear lever, standby instruments, chronometer, window frames, pillars, tinted visors, parked wipers, side consoles, the nose wheel tiller, the cabin door between two circuit breaker panels and a radio panel with fixed frequencies.
- The quadrant follows the photographs: white thrust levers with cross handles and reverse levers, the speed brake and flap levers beside them with their scales, and smooth trim wheels outboard. The dimmers on the shelf under the displays work.
- The 104 circuit breakers on the side walls behind the seats (P18 left, P6 right) work: right click for the cursor, look back and click one to pull it, and again to push it in. Each cuts what it names, from screens, radios and pumps to the gear lever.
- Each side console has a map light, windshield air and crew oxygen. Click the red grips to put the mask on. Above 12,000 ft of cabin altitude the pilot slowly loses sight and then consciousness without it: about 20 minutes at 18,000 ft, 45 seconds at 35,000 ft. The bottle runs down with use.
- The paired thrust levers follow throttle demand. The gear handle follows the gear command, and the three green lamps follow the gear and the battery bus. The panel lighting needs transfer bus 1.
- Window and cockpit materials use PBR trim, printed decals, emissive screen textures and glass.

The exterior follows the photographs of N35204: the step of the nose at the windscreen, the straight-edged panes, the long fillet ahead of the fin and the globe, whose stripes and circles were measured from its pole. `Tools/Art/airframe.py` holds the measured shape (39.5 m long, 12.5 m high, standing 1.4 m clear of the ground) and `airliner.py` builds it. Flaps with their track fairings, slats, spoilers, ailerons, elevators and the rudder are separate parts that `AirframeRig` moves with the controls, about hinges that the script writes to `AirframeHinges.h`. The flight deck is roomier than the slim real nose, so it is drawn only for an eye inside it.

**Flight computers.** In captain view, look down toward the centre pedestal, right-click, then click either CDU screen to zoom in. Click its raised keys. Right-click returns to free look. The two units share the active route and performance settings, with separate pages and scratchpads.

- Press **DEP ARR** for the routes between the two airports and their landings, or the first left line-select key for the local circuit or the first right key for final approach. Press **EXEC** to commit. The navigation displays plot the active fixes. **PROG** shows distance, groundspeed, fuel and flow.
- For a custom route, use **FIX** to find local fix names, then **LEGS** to insert a name with a left line-select key or replace it with a right key. **DEL** followed by a line-select key removes a leg. **CLR** clears a message or the last character. **EXEC** confirms edits and the bottom-left **ERASE** line cancels them.
- Use **INIT REF** to enter cruise altitude in feet on the left and speed in knots on the right. The local FMC uses a small simulator database. It does not import real flight plans or provide real-world navigation. The guided circuit remains a separate mode.

**Mode panel.** In cursor mode, use the mouse wheel over a rotary control to adjust its setting. The two EFIS panels independently adjust map range, centred display, airport and waypoint overlays, data labels, minimums, barometric setting, metric altitude and flight path symbols. Click BARO to set 1013 hPa.

Select HDG SEL for heading or LNAV for the next executed fix. ALT HLD captures the current altitude. V/S uses the selected rate and altitude, LVL CHG uses the selected altitude, and VNAV uses the CDU cruise profile. Arm A/T before selecting SPEED or N1. Use FD for steering cues and CMD A or B in flight to couple the selected modes to the controls. Click the active CMD button again or press Home to disconnect. VOR LOC and APP arm the localiser and glide slope of the tuned runway and capture them when the aircraft gets there.

The flight deck is still an approximation rather than a photorealistic, certification-accurate replica. The navigation display uses true headings. Altitude is relative to the field. Exterior livery, reflections and lighting still need further passes. Cabin geometry, lighting, texture depth and trim still need further refinement for photorealism.

The game loads the committed meshes, textures and Unreal materials from `Content/Vehicles`. The Blender scripts generate geometry in centimetres, with independent layers for moving parts. Generated source textures live in `Tools/Art/Textures`. To regenerate from PowerShell with Blender 5.2, NumPy and Pillow installed:

```powershell
$Blender = 'C:\Program Files\Blender Foundation\Blender 5.2\blender.exe'
python -m pip install pillow numpy
python Tools/Art/cockpit_textures.py
python Tools/Art/skyline_textures.py
python Tools/Art/skyline_wheel_textures.py
python Tools/Art/skyline_paint_texture.py
& "$env:USERPROFILE\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" `
  "$PWD\SimulationGame.uproject" -run=pythonscript -script="$PWD\Tools\Art\cockpit_assets.py" `
  -unattended -nullrhi -nosplash -nopause -NoP4
& "$env:USERPROFILE\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" `
  "$PWD\SimulationGame.uproject" -run=pythonscript -script="$PWD\Tools\Art\skyline_wheel_assets.py" `
  -unattended -nullrhi -nosplash -nopause -NoP4
& "$env:USERPROFILE\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" `
  "$PWD\SimulationGame.uproject" -run=pythonscript -script="$PWD\Tools/Art/mirror.py" `
  -unattended -nullrhi -nosplash -nopause -NoP4
& "$env:USERPROFILE\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" `
  "$PWD\SimulationGame.uproject" -run=pythonscript -script="$PWD\Tools\Art\mud_material.py" `
  -unattended -nullrhi -nosplash -nopause -NoP4
& "$env:USERPROFILE\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" `
  "$PWD\SimulationGame.uproject" -run=pythonscript -script="$PWD\Tools\Art\damage_materials.py" `
  -unattended -nullrhi -nosplash -nopause -NoP4
& $Blender --background --factory-startup --python-exit-code 1 --python Tools/Art/skyline.py
& $Blender --background --factory-startup --python-exit-code 1 --python Tools/Art/skyline_rival.py
& $Blender --background --factory-startup --python-exit-code 1 --python Tools/Art/airliner.py
& $Blender --background --factory-startup --python-exit-code 1 --python Tools/Art/traffic.py
& $Blender --background --factory-startup --python-exit-code 1 --python Tools/Art/cathedral.py
python Tools/Art/check.py
```

Then turn the meshes into static meshes, which get Nanite, distance fields and Lumen lighting:

```powershell
& "$(Get-Content Binaries\EngineRoot.txt)\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "$PWD\SimulationGame.uproject" -run=VehicleMeshes
```

Add `-only=<Model>` for a single model. They are saved in `Content/Vehicles/Meshes`. A model whose source has changed since is drawn as before from its `.vmesh`, with a warning in the log. The Skyline's body changes to a deformable mesh at the first dent and back when repaired.

This creates editable inspection scenes in `Intermediate/Skyline.blend` and `Intermediate/Airliner.blend`. The scripts and layout constants (`Tools/Art/cockpit_layout.py`) are the source of truth. Moving layers use pivot-local coordinates. Unreal places them on the vehicle. The version 2 `.vmesh` files store indexed triangles, normals, UVs, layer/finish names and material parameters. The exterior is generated by `Tools/Art/skyline_body.py`. `Tools/Art/traffic.py` makes the hatchback, saloon, estate and van of the road traffic, and `Tools/Art/cathedral.py` the cathedral in town. With the environment variable `PREVIEW` set to a folder these two and `airliner.py` only render previews there. The mirror shells, seating and glass frusta are generated together by `Tools/Art/skyline_mirrors.py`. The R34 wheel and caliper source is `Tools/Art/skyline_wheels.py`. Wheel PBR surfaces use `M_WheelPBR` and mapped tangent-space normals. The R34 cabin source is `Tools/Art/skyline_cabin.py`; its textures are imported by `skyline_assets.py` or the full cockpit asset import. The material graphs are generated by `materials.py`, `trim.py`, `mirror.py` and `cockpit_assets.py` in `Tools/Art` using Unreal's Python plugin; display/decal surfaces resolve to `M_Screen` and `M_Decal` plus textures under `Content/Vehicles/Textures`.

Run rendered vehicle tests one at a time to limit GPU memory use. The car and exterior airframe shapes remain approximations. Cabin panels, rubber and upholstery use local procedural grain. Weathering, external airframe panel shapes and accurate exterior reflections still need work.

## Demo video

The game can film itself. `?Film` on the start options takes over the camera, drives the car or flies the guided circuit, and records each shot at 60 frames per second with cinematic quality. The game clock moves one sixtieth of a second for every frame however long it takes to draw, so a slow graphics card only makes the recording slower. The sound comes from the game's own generators, asked for exactly one frame at a time.

| Scene | Start options | Contents |
|---|---|---|
| `studio` | `?Track?Film` | The parked R34 outside and inside |
| `city` | `?Drive?Film` | Helsinki streets and the motorway |
| `weather` | `?Drive?Film` | Clear, shower and fog |
| `race` | `?Track?Film` | One lap against slightly slowed rivals |
| `crash` | `?Drive?Film` | A brick wall at about 80 km/h |
| `fly` | `?Fly?Depart?Film` | Take-off, circuit and landing |

```
UnrealEditor-Cmd.exe SimulationGame.uproject "/Engine/Maps/Entry?Track?Film" -game -RenderOffscreen -ForceRes -ResX=2880 -ResY=1620 -nosound -Film=race
python Tools/Film/cut.py --ffmpeg path/to/ffmpeg.exe
```

Frames drawn at 2880 x 1620 have cleaner edges once `cut.py` scales them to 1920 x 1080; the instruments are enlarged to match. A GTX 1060 3GB records a little over one such frame per second. Frames and sound go to `Saved/Film/<scene>/<shot>`; `cut.py` adds titles and dissolves and writes `Saved/Film/demo.mp4`. `-FilmStills` keeps two frames a second for checking the camera, and `-FilmShots=grid,chase` records only those shots (add `-FilmAlone` for a race shot without the grid). The shots are in `Source/SimulationGame/FilmScenes.cpp`. `-Film=inspect -FilmStills` with `?Drive` takes stills of the cathedral, the traffic cars and tyre smoke; it is not part of the film.

## Windows build

Use [Unreal Engine 5.9](https://dev.epicgames.com/documentation/en-us/unreal-engine/install-unreal-engine) and the [Visual Studio 2022 C++ toolchain and Windows SDK](https://dev.epicgames.com/documentation/en-us/unreal-engine/setting-up-visual-studio-development-environment-for-cplusplus-projects-in-unreal-engine?application_version=5.9). Include the .NET Framework 4.8 SDK under Individual components in Visual Studio Installer. The first build also needs Git, Python with pip and internet access. Tools/PrepareFlight.ps1 fetches pinned JSBSim and CMake versions under Intermediate and builds the native DLLs and local aircraft files under Binaries/Win64. Subsequent play works offline.

Run `./Build.ps1 -Play` from PowerShell in this directory to compile and launch. Omit `-Play` to build only. The script checks your user profile, the Unreal registry entry and Program Files. For a custom installation, pass `-EngineRoot 'D:\Epic Games\UE_5.9'`.

## Walking and interaction checks

Run `./Build.ps1 -Test` to build and run the standalone Unreal test without graphics. It checks vehicle entry range, running, Shift walking, crouching, jumping and landing after exit, the garage and light switches, interaction distance, walking through the opening, closing from inside and collision against the closed door. See `Saved/Logs/GarageTest.log` for the results.

1. Confirm the player starts on the driveway facing the R34. Walk around it toward the garage. Check diagonal speed and collisions against the walls and closed door.
2. Aim at the blue switch on the left jamb. Press **E** to open the door. Hold E to check that it only toggles once. Press again mid-travel to reverse it.
3. Walk through. Try to close the door from the threshold. It should reopen while the player obstructs it. Move clear and close it from inside.
4. Use the amber switch to turn the light on and off. Check the prompt matches its state.
5. Back away beyond 2.25 metres or aim at a wall. The prompt should disappear and E should have no effect.

## Standalone door test

Run in a Visual Studio x64 developer prompt from the repository root.

```bat
if not exist Intermediate mkdir Intermediate
cl /std:c++17 /EHsc /W4 /WX Tests\GarageStateTest.cpp /FoIntermediate\GarageStateTest.obj /FeIntermediate\GarageStateTest.exe
Intermediate\GarageStateTest.exe
```
