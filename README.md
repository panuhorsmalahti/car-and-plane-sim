# Helsinki Drive and Flight

Double-click **SimulationGame.exe** in this folder to play. Use **WASD** to walk, the **mouse** to look, **E** to operate the switch under the crosshair and **Alt+F4** to exit. Allow time for Unreal to load on the first launch.

This local launcher opens a 1280 × 720 game window using the installed Unreal Engine. Keep it alongside the project and its Binaries folder. Run `./Build.ps1` after cloning, moving the engine or changing C++ code. The executable and local engine path are generated and excluded from Git.

The first prototype is a first-person garage test area. The game mode creates the scene at runtime in the engine's Entry map. Press Play in the editor to see it. The Helsinki map, car and aircraft are planned for later phases in the [master plan](master-plan.md).

## Windows build

Use [Unreal Engine 5.9](https://dev.epicgames.com/documentation/en-us/unreal-engine/install-unreal-engine) and the [Visual Studio 2022 C++ toolchain and Windows SDK](https://dev.epicgames.com/documentation/en-us/unreal-engine/setting-up-visual-studio-development-environment-for-cplusplus-projects-in-unreal-engine?application_version=5.9). Include the .NET Framework 4.8 SDK under Individual components in Visual Studio Installer. The engine association is provisional until JSBSim validation.

Run `./Build.ps1 -Play` from PowerShell in this directory to compile and launch. Omit `-Play` to build only. The script checks your user profile, the Unreal registry entry and Program Files. For a custom installation, pass `-EngineRoot 'D:\Epic Games\UE_5.9'`.

## Phase 1 play checks

Run `./Build.ps1 -Test` to build and run the standalone Unreal test without graphics. It checks spawn focus, the garage and light switches, interaction distance, walking through the opening, closing from inside and collision against the closed door. See `Saved/Logs/GarageTest.log` for the results.

1. Confirm the player starts on the driveway facing the garage. Use **WASD** and the **mouse**. Check diagonal speed and collisions against the walls and closed door.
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
