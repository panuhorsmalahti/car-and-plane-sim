# Graphics and feel: improvement tasks

Candidates from the technology checklist, checked against the code on 28 December 2026. Most useful first, also within each group. Techniques the project already has, or that do not suit it, are left out. Nothing here has been started.

## Priority 1: biggest visible gain

- [x] **Night, dawn and dusk:** move the sun by time of day, with matching sky, moonlight, stars and exposure.
- [x] **Vehicle lights:** working head, tail, brake and indicator lamps on the Skyline, rivals and traffic, with beam patterns (IES or light functions).
- [x] **Airport and street lights:** emissive runway, taxiway, apron and road lamps that light their surroundings at night.
- [x] **Static meshes for vehicles:** replace procedural meshes, so that vehicles get Nanite, distance fields and Lumen lighting.
- [x] **Rain in the world:** replace the rain drawn on the HUD with lit particles, splashes and ripples in puddles.
- [x] **Drops on glass:** refracting, running drops on windscreens, with working Skyline wipers.
- [x] **Tyre spray and dust:** water mist on wet roads, dust and grass off the road, for every vehicle.
- [x] **Wet surfaces everywhere:** rain also darkens and glosses car paint, concrete, roofs, bark and grass.
- [x] **Tree wind:** trunks, branches and leaves sway with the simulated wind (only the grass moves now).
- [x] **Vehicle reflections:** reflect surroundings beyond the screen without Lumen, using reflection captures or a capture around the car.

## Priority 2: clear improvement

- [x] **Hardware ray tracing option:** ray-traced reflections, shadows and global illumination for cards that support it (the option and the start-up are in; still to be seen and tuned on such a card).
- [x] **Lumen tuning:** check noise, leaks and cost in the cabin, flight deck, garage and hangar, then offer it below Cinematic.
- [x] **Cloud shadows:** let drifting cloud shade cross the ground, matched to the sky.
- [x] **Clouds you can fly through:** join the photographed sky and the volumetric layer without a visible switch at height.
- [x] **Water:** waves, foam, shoreline and depth-based colour for the lakes and the sea.
- [x] **Road wear decals:** cracks, patches, oil stains, rubbered-in racing line, worn paint and manholes.
- [x] **Dirt and wear on vehicles:** dirt, brake dust and fine scratches that build up with driving, and streaks on the 737.
- [x] **Terrain blending:** soft, broken edges where asphalt, gravel, soil and grass meet.
- [x] **Ground cover:** bushes, tall grass, flowers, stones and forest floor, placed by simple biome rules.
- [x] **Roadside and airport props:** signs, fences, barriers, bins, ground vehicles, stands and trackside clutter.
- [x] **Building detail:** modular facades with real depth, bevelled edges, balconies, roof equipment and entrances.
- [x] **Heat shimmer:** behind the jet engines, over exhausts and above hot tarmac.
- [x] **Volumetric fog and light shafts:** low sun through trees, and lamp beams in mist and rain.
- [x] **Better smoke and fire:** smoke, sparks and flames that are lit, soft at surfaces and carried by the wind.
- [x] **Camera feel:** speed-dependent field of view, lag, look into corners, and shake from road, kerbs, crashes and touchdown (adjustable).
- [x] **Controller rumble:** tyre slip, kerbs, gear shifts, crashes and touchdown.
- [x] **Trees:** real branches, twigs and needles in place of the blocky crowns.
- [x] **Car reflections:** remove the streaks across the flat panels.

## Priority 3: worthwhile detail

- [x] **Asphalt relief:** parallax or Nanite displacement for stones, joints and cracks seen up close.
- [x] **Detail normal maps:** fine grain on seats, dashboards, tyres and concrete that holds up at zoom.
- [x] **Anisotropic metal:** brushed console trim, brake discs, wheel faces and engine lips.
- [x] **Paint finish:** metallic flake and slight orange peel under the existing clear coat.
- [x] **Cloth sheen:** seat fabric, sheepskin and carpet that catch light at grazing angles.
- [x] **Specular anti-aliasing:** calm shimmer on fine trim, mesh grilles and distant glass.
- [x] **Cabin shadow artefacts:** smooth shadow edges on the seats, and no ragged light along the Skyline's door armrests (that one was a fold in the model).
- [x] **Cabin occlusion:** baked occlusion and bent normals for the car cabin and flight deck, to ground small parts without Lumen.
- [x] **Area lights indoors:** rect lights with real units and colour temperatures in the garage and hangars.
- [x] **Physical exposure:** real light units and exposure values, with eye adaptation between cabin, tunnel, day and night.
- [x] **Colour grading:** compare the current curve with AgX or ACES, and grade each weather and time of day.
- [x] **Grass interaction:** blades bend under wheels, feet and jet blast.
- [x] **Pedestrians:** skinned characters with walk blending and foot placement in place of simple figures.
- [x] **Flexible 737 wings:** wing bend with lift and small shakes in turbulence.
- [x] **Crash debris:** more fractured glass, plastic and trim, with dust at the point of impact.
- [x] **Photo mode:** free camera with aperture, focal length, depth of field and lens effects (depth of field in replays too).

## A living, real world

- [x] **Real terrain and scenery:** measured heights, coast, lakes, roads, buildings and forests of Greater Helsinki around the airport.
- [x] **Living traffic:** cars choose their way and overtake; air traffic control, and aircraft that keep apart.
- [x] **Handling calibration:** R34 and 737 tuned to published figures, with road bumps and suspension compliance.
- [x] **Weather and seasons:** puddles in low spots, weather that differs by area, and winter with snow and ice.
- [x] **Deeper 737 systems:** electrical system, start-up sequence, and working versions of switches that are still decoration.

## Next phase: a game to play

- [x] **Racing depth:** qualifying, lap times and a ghost car, pit stops, tyre choice, car setup, and drivers of different skill.
- [x] **Flying somewhere:** Tampere-Pirkkala as a second real airport (without the city of Tampere), a route in the flight computer, and instrument approaches.
- [x] **Wheel, pedals and yoke:** controller setup in the settings, with force feedback from the tyre model.
- [ ] **Career and saving:** saved progress, wear and repairs that carry over, and licences and missions for car and plane.
- [ ] **Cockpit performance:** bring the flight deck within its frame budget without a visible loss.

## Audio

- [x] **Road, wind and rain:** rolling noise by speed and surface, wind rush, and rain on the roof and glass.
- [x] **Spatial mix:** stereo placement and HRTF for vehicles and world sounds.
- [x] **Reverb and occlusion:** garage, hangar, cabin and open air each sound different, and walls muffle what is behind them.
- [x] **Ambient soundscape:** birds, leaves, lake, city and airport, changing with place and weather.
- [x] **Footsteps and doors:** footsteps by surface, car and aircraft doors, gear lever and handbrake.
- [x] **Dynamic mixing:** warnings and crashes briefly lower other sounds.

## Performance, to pay for the above

- [x] **Frame budget:** set a target per quality level, and profile each scene on the GPU before and after every task.
- [x] **PSO precaching:** compile shaders during loading, to avoid stutter the first time an effect appears.
- [x] **Upscaler options:** Intel XeSS beside temporal super resolution, on any make of card, with frame generation where supported.
- [ ] **DLSS and FSR:** add them once NVIDIA and AMD release plugins for Unreal 5.9. On 29 December 2026 there was a beta for a 5.9 preview and nothing newer than 5.8.
- [x] **Dynamic resolution:** optional, off by default, to hold a chosen frame rate.
- [x] **Distant scenery:** distant forest is merged into groves. City blocks stay as they are: leaving them out beyond 600 m saved 0.1 ms.
- [x] **World streaming:** forests load by region around and ahead of the player, over the whole map.
