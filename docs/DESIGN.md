# Design notes

## One-click car import
- Import button reads OBJ / glTF / FBX using the Assimp library and converts the model into the game's own format under `cars/<name>/`.
- Part naming convention so the Mod Tools can edit any car: `body`, `wheel_FL/FR/RL/RR`, `rim_*`, `headlight_L/R`, `taillight_L/R`, `glass_*`, `interior`.
  Unnamed parts are mapped by hand once and the mapping is saved next to the model.
- Only import models you have the rights to use: your own, or free models whose license allows it (check CC0 / CC-BY terms and credit authors).
  Models ripped from commercial games (for example GTA) are copyrighted, so the importer is not built around them.

## Opponent AI (Midnight Club LA / Crew style)
1. Racing lines built from the road graph (OpenStreetMap data), smoothed into splines.
2. Driver states: follow line, overtake, block, recover when stuck, avoid traffic.
3. Optional rubber-banding with a difficulty setting: trailing drivers get a small boost, leaders a small penalty.
4. Per-driver skill (brake points, aggression, mistakes) so races feel different.
Start with hand-written logic; machine learning can be added later if it is needed.

## Handling feel
- The Performance Trainer values (power, top speed, grip, drift, brakes, steering) are the tuning knobs.
- Save presets such as Arcade, Street and Drift as `.cfg` files and tune them by feel.

## Prototype 0.3 (2026-11-29)
Top-down 2D, single main.cpp. New in 0.3: generated SDL2 audio (menu beeps, engine
tone tied to speed/throttle/power, drift screech, crash thud, save/load chimes, zero
music); on-foot character (walk/sprint, mouse or right-stick aim, pistol infinite /
shotgun 24 shells, shootable barrels); enter/exit car (E / Triangle / Y, 150px range);
GTA cameras (FAR/NEAR/HOOD/CINE, separate foot and car memory); pause map with
waypoint (Esc / Start / Options, Touchpad on PS4/PS5); Mod Menu cheats (hold
Select/Share/Back or Tab 3s, quick tap still opens Mod Tools); wide Loop blocks
(240px, 76px streets) with building collision; Batmobile hero car (fins, red LED
side slats, gold emblem). Renderer falls back to software if no accelerated driver.
Verified headless 2026-11-29: clean build (g++ -Wall -Wextra, zero warnings),
CMake build, full input walkthrough under Xvfb (menu, drive, exit, re-enter, fire,
map, controls, mod menu, tuner, camera). Gamepad mapping follows the standard
Gamepad API / SDL_GameController layout; not tested on real pad hardware here.

## Concept cars
- Multi-view concept sheets (front, side, rear, top) are good references for modeling in Blender or for image-to-3D tools; expect manual cleanup.
- Remove third-party emblems and names (for example bat logos) from anything you publish.
