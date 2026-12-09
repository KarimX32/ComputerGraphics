# Deep Current

An open-world survival story written in C++20 with OpenGL 4.3: no engine, only our own renderer.

You spend five days in the coastal town of Port Calder hunting treasure, fishing, hunting and earning your pilot's licence. Then a flight with your friend Sam ends in a storm crash. You survive on an unknown island, find Sam, repair the plane, and fly home.

## How to play (no install needed)
1. Download or clone this repository. Keep the whole `SecondGame` folder, because the game loads its models and textures from `SecondGame/assets` and `SecondGame/shaders`.
2. Open **`SecondGame/build/Release`**.
3. Double-click **`DeepCurrent.exe`**.

You don't need Visual Studio to play: the exe runs on Windows 10/11 with any graphics card that supports OpenGL 4.3 (about 2014 or newer). Saves go to `%APPDATA%\DeepCurrent`.

## Build and run (Windows)
1. Install **Visual Studio 2022** (or the Build Tools) with *Desktop development with C++*.
2. Double-click **`build.bat`**. It configures and builds the Release exe with CMake, then starts the game.

All libraries are in `external/`, so the build works offline.

## Controls
| Key | Action |
|---|---|
| WASD / Shift / Space | Move / run / jump (Space also swims up) |
| Mouse | Look; LMB uses the equipped tool (dig, shoot, strike, cast) |
| RMB | Aim (rifle, bow, speargun) |
| E | Interact: pick up, open, enter or exit vehicles, talk, shops |
| Tab | Phone: messages, map, bank, quests, delivery |
| I | Inventory: a picture card for every item, with Eat / Drink / Equip / Wear / Drop buttons |
| C | Crafting notebook (on the island) |
| Q / H | Switch tool / holster |
| F | Flashlight |
| V | First / third person |
| M | Big map: drag to pan, wheel to zoom, left-click to drop your own pin (a gold light pillar marks it in the world), right-click to remove it |
| F9 | Skip the current story step (for testing and grading) |
| F1 | Graphics showcase panel: feature toggles and explanations |
| F12 | Screenshot |

**Truck and boat:** W/S drive, A/D steer, Space brakes, E exit.

**Plane:** Shift/Ctrl throttle, W/S pitch, A/D roll, Q/C rudder, Space brakes.

## How to play
- The **objective card** (top left) always says what to do next: where to go, what to buy and for how much, and the keys to press. Its chips show whether you need the truck, the boat trailer, the boat or nothing, plus the distance and direction.
- Press **M** for the big map. The purple pin is the objective. Click anywhere to drop your own gold pin, then drive to it: both pins show on the minimap, on the compass and as light pillars in the world.
- Shops are walk-in: go inside and press **E** at the counter to talk to the shopkeeper.
- In shops, items your objective needs are marked in gold ("Needed for your objective").
- **Cooking:** at the home stove, cooking is instant. At a campfire, put one raw item on the fire and take it off while the bar is in the green zone; if you leave it too long, it burns. Raw meat and fish can make you sick.

## Story
The main menu has **Chapter Select**, so you can start any chapter directly.

| # | Chapter | What you learn |
|---|---|---|
| 0 | Prologue: the dream | Diving, suspense, the shark |
| 1 | Day 1: Treasure | Phone, shops, truck and trailer, metal detecting, digging, trash, diving, pawn shop |
| 2 | Day 2: Fish | Fish orders, spearfishing, rod fishing (protected species), sharks, selling |
| 3 | Day 3: The wreck | Boat dive on the wreck, relics, a high-value order |
| 4 | Day 4: Hunt | Gun shop, deer and boar hunting, skinning, cooking |
| 5 | Day 5: Wings | Buying the plane, takeoff, ring course, landing |
| 6 | Day 6: Departure | Packing list, Sam, takeoff, the storm and the crash |
| 7–12 | Island days 1–6 | Washed up, food, the interior and clues, salvage and raft, finding Sam, repairing the plane and taking off |
| 13 | Epilogue | The flight home, the hangar, Uncle Ray, credits |

## Graphics techniques
- Deferred PBR renderer (Cook-Torrance GGX) with image-based lighting from a dynamic sky probe
- Cascaded shadow maps with PCF; many dynamic point and spot lights (headlights, fires, lamps)
- Gerstner-wave ocean with Fresnel, foam and subsurface colour; the same waves drive boat and raft buoyancy
- Underwater: caustics, depth fog with per-wavelength absorption, particles, a breath meter
- Physically based atmosphere, a day/night cycle and weather (rain, storms)
- Terrain with splat and triplanar texturing; instanced, wind-animated vegetation with impostors
- GPU-skinned characters and animals (Microsoft Rocketbox), with procedural quadruped gaits
- Item icons rendered by the engine itself: every item's 3D mesh is drawn offscreen into a 2048x2048 icon atlas (4x MSAA renderbuffer, resolved and downsampled, studio lighting in `shaders/icon.glsl`) and used in the inventory, shop, storage and cooking menus
- Walk-in shops: every store has a lit interior (point lights, emissive light panels, coloured accent glows) with a shopkeeper (skinned Rocketbox avatar who turns to face you and waves) and displays stocked with the game's own item meshes: fish on ice, rifles on wall racks, scuba tanks, rods, treasure under glass, aquarium tanks with swimming fish
- A living harbour and sea: moored boats bob on the same Gerstner waves the ocean shader uses, boats sail loops offshore with foam wakes, spray and navigation lights, and a tall ship lies at anchor
- An active airfield: parked Cessnas, a windsock that swings with the wind, a rotating tower beacon at night, and a Cessna flying touch-and-go circuits (spline path, banking into turns, spinning propeller, strobes, landing light, engine sound)
- Additive billboard light pillars mark the objective and the player's map pin in the world, fading with distance
- Post-processing: HDR, bloom, ACES tone mapping, auto exposure, vignette, the blink/blackout effect
- Assets baked offline to compact formats with mesh simplification and LODs (`tools/`)
- Vehicles from real models (Toyota Hilux, outboard boat, boat trailer, Cessna 172) split into parts: wheels that roll and steer, body roll and dive, an outboard that swings with the steering, a spinning propeller; parked vehicles are solid
- Real palm trees and parked town cars from Sketchfab, baked by `tools/baker.cpp` into LODs and impostors
- Town life (`src/game/townlife.cpp`): traffic that follows the street grid with curved turns, car following and traffic lights; pedestrians on the sidewalks; a police patrol with a flashing light bar and siren that chases you for speeding, running a red light, ramming cars, or after a 911 call when you hit someone or fire a gun in town (escape it, or stop and pay a fine)
- Island dangers and ambient life (`src/game/critters.cpp`): procedural snakes (a follow-the-leader body chain, coiling, rattling and striking; venom makes you sick), mosquito swarms at dusk and in the swamps (a campfire keeps them away), butterflies, fireflies, gulls and glowing eyes at night, all drawn as animated GPU billboards
- Shop signs rendered into textures from the UI font at startup; a particle waterfall with mist
- Procedural audio (`src/core/audio.cpp`): every sound is synthesised from noise, filters and oscillators, with no audio files

## Assets
Every asset is free; see [CREDITS.md](CREDITS.md).
