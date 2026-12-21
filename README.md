# Helsinki Drive and Flight

Double-click **SimulationGame.exe** in this folder to play. Walk toward either front door of the blue R34 and press **Tab** when the entry prompt appears. Use **WASD** to walk, the **mouse** to look, **E** to operate the switch under the crosshair and **Alt+F4** to quit. Allow time for Unreal to load on the first launch.

This local launcher opens a 1280 × 720 game window using the installed Unreal Engine. Keep it alongside the project and its Binaries folder. Run `./Build.ps1` after cloning, moving the engine or changing C++ code. The executable and local engine path are generated and excluded from Git.

The game mode builds the garage and test area at runtime in the engine's Entry map. Press Play in the editor to see it. The Helsinki map and aircraft are planned for later phases in the [master plan](master-plan.md).

## Drive the Skyline

The parked R34 points down the access road toward the oval. Drive straight through the opening, slow down at the end of the road and turn right onto the marked straight. The garage, road and course share one world.

Stop and press **Tab** to get out. The driver tries the right door first, then the left. If both sides are blocked, move the car to a clear spot. The parking brake engages automatically while you walk around. Re-entering releases it and keeps the position, orientation, selected gear and camera view. The engine stays running. This state lasts until you quit or deliberately restart with **R**.

Start directly on the course with `.\SimulationGame.exe --drive` in PowerShell. The engine is running in first gear. Hold **W** to accelerate and tap **E** as the rev bar turns red. Brake before the right-hand bend. The three, two and one stripe boards mark 150, 100 and 50 metres to the turn.

| Key | Action |
|---|---|
| W / S | Throttle / brake |
| A / D | Steer left / right |
| Q / E | Shift down / up through R, N and gears 1–6 |
| Space | Hold the rear handbrake |
| C | Toggle chase and hood views |
| R | Reset the session and restart at the grid |
| Tab | Enter beside a door or exit while stopped |

For reverse, stop, tap **Q** from first to neutral, then tap **Q** again for R. Use **W** to back up. The clutch is assisted. The gearbox rejects shifts that would over-rev the engine or engage the opposite direction at speed.

### Physics and checks

The prototype uses the [Nissan GT-R V·spec II specifications](https://www.nissan-global.com/EN/HERITAGE_COLLECTION/280_skyline_gt-r_v-spec_ii.html) for dimensions, tire size, mass and engine peaks. The [six forward ratios and final drive](https://www.gtrusablog.com/2014/03/nissan-skyline-gt-r-transmissions-and.html) feed the Chaos transmission. Torque between reference points, rear-biased fixed AWD split, suspension, tire grip, brake torque and aerodynamics are approximations. The course uses a single dry surface, including its painted runoff. The simplified body and synthesized engine audio are placeholders.

Run `./Build.ps1 -TestDrive` for the headless driving test or `.\SimulationGame.exe --test-drive` for a rendered run. Check `Saved/Logs/DriveTest.log` or `Saved/Logs/LauncherTest.log` respectively for the test result and sampled speeds. Rendered checks also save the chase and hood views under `Saved/Screenshots/WindowsEditor/`.

## Windows build

Use [Unreal Engine 5.9](https://dev.epicgames.com/documentation/en-us/unreal-engine/install-unreal-engine) and the [Visual Studio 2022 C++ toolchain and Windows SDK](https://dev.epicgames.com/documentation/en-us/unreal-engine/setting-up-visual-studio-development-environment-for-cplusplus-projects-in-unreal-engine?application_version=5.9). Include the .NET Framework 4.8 SDK under Individual components in Visual Studio Installer. The engine association is provisional until JSBSim validation.

Run `./Build.ps1 -Play` from PowerShell in this directory to compile and launch. Omit `-Play` to build only. The script checks your user profile, the Unreal registry entry and Program Files. For a custom installation, pass `-EngineRoot 'D:\Epic Games\UE_5.9'`.

## Walking and interaction checks

Run `./Build.ps1 -Test` to build and run the standalone Unreal test without graphics. It checks vehicle entry range, walking controls after exit, the garage and light switches, interaction distance, walking through the opening, closing from inside and collision against the closed door. See `Saved/Logs/GarageTest.log` for the results.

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
