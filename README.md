# Chicago Street Racer

Open-world street racing game, Downtown Chicago to Chicago Heights.
Prototype 0.3: top-down driving, on-foot character, start menu, personal Mod Tools,
Mod Menu (cheat codes), GTA-style cameras, map, generated audio, Xbox/PlayStation
controller support (DS3/DS4 via DS4Windows = XInput, no extra setup).

## Start menu
START DRIVING, MOD MENU, MOD TOOLS ON/OFF, QUIT.

## Controls (GTA V layout, auto-detected)
| Action | Keyboard | PS3 (DS3) | PS4 / PS5 (DS4/DualSense) | Xbox |
|---|---|---|---|---|
| Gas / Brake | W / S | R2 / L2 | R2 / L2 | RT / LT |
| Steer | A / D | Left stick | Left stick | Left stick |
| Handbrake (drift) | Space | X | X | A |
| Pause / Map | Esc | Start | Options / Touchpad = Map | Start / View = Map |
| Map | Esc (pause) | Start | Touchpad | View |
| Mod Tools (tap) | Tab | Select (tap) | Share (tap) | Back (tap) |
| Mod Menu (hold 3s) | Tab hold 3s | Select hold 3s | Share hold 3s | Back hold 3s |
| Camera | C | Circle | Square | X |
| Enter / Exit car | E | Triangle | Triangle | Y |
| Fire (on foot) | Space / F / mouse | Square | R2 | RT |
| Swap weapon | Q | — | — | LB |
| Sprint (on foot) | Shift | — | — | A |
| Menu nav | Arrows + Enter | D-pad + X | D-pad + X | D-pad + A |
| Menu tabs | Q / E | L1 / R1 | L1 / R1 | LB / RB |

DS4Windows notes: run DS4Windows in the background and the game sees your DS3/DS4
as a standard XInput pad. Enable "Hide DS4 Controller" (HidHide) or the game can
see the pad twice and double-fire inputs. DS3 needs the DsHidMini driver with
DualShock 3 support enabled in DS4Windows settings.

## On foot
Press E (Triangle/Y) near the car to get in, press it again while driving to get
out. Walk with WASD / left stick, sprint with Shift. Aim with the mouse or right
stick, fire with Space/F/mouse or R2/RT. Q swaps pistol / shotgun (shotgun shells
refill when you get back in the car). Barrels around the city are shootable.
The car is the Batmobile: gloss black, rear fins, red LED side slats, gold emblem.

## Cameras (C / X / Square)
FAR, NEAR, HOOD, CINE (slow orbiting). On-foot and in-car cameras are remembered
separately, GTA V style (independent camera modes).

## Map
Pause (Esc / Start / Options) opens on the MAP tab; Touchpad on PS4/PS5 opens it
directly. Move the cursor with WASD / left stick, press A/X to set a waypoint —
a gold arrow and distance show on the drive HUD. Real Loop street order:
Dearborn, State, Wabash, Michigan, Columbus.

## Mod Menu (cheat codes, Midnight Club style)
On the Start menu, or hold Select/Share/Back (or Tab) for 3+ seconds anywhere
while driving. A quick tap of the same button still opens Mod Tools.
GOD MODE, MAX POWER, UNLIMITED AMMO, BATMOBILE PAINT, SPAWN CAR TO ME, RESET CHEATS.

## Mod Tools (personal)
Turn them on or off in the start menu. Tabs: Performance Trainer, Wheels (rim size, width, tire profile),
Lights (headlight, taillight, underglow color and brightness), Glass and interior colors, Paint.
Hold Space in the Mod Tools to preview brake lights. SAVE CAR / LOAD CAR keep your settings in `car_default.cfg`.
Build with `-DMOD_TOOLS=OFF` to disable them in a release build.

## Audio (generated, no sound files)
Menu move/select/back beeps, engine tone that rises with speed and throttle and
follows your Performance Trainer power, tire screech when drifting, crash thud
when you hit a building, HUD chimes on save/load. No music — car audio only.

## City
Wide downtown Chicago street blocks (76px streets) with building collision, lane
dashes, and a spawn plaza. The car and the player both collide with buildings;
GOD MODE drives through them.

## Build on Windows 7/8
1. Install a C++ compiler that supports your Windows version (MinGW-w64 or Visual Studio 2019) and CMake.
2. Download the SDL2 development libraries (2.0.18 or newer) from libsdl.org.
3. In this folder:
       mkdir build && cd build
       cmake -G "MinGW Makefiles" -DSDL2_DIR=<path to SDL2>/lib/cmake/SDL2 ..
       mingw32-make
4. Copy SDL2.dll next to racer.exe and run it.

## Build on Linux (test build)
       sudo apt-get install libsdl2-dev
       mkdir build && cd build && cmake .. && make && ./racer

## Roadmap
1. [x] Car driving on a flat map, controller support (PC)
2. [x] Start menu, Mod Tools, live car preview
3. [x] Audio (generated SDL2), on-foot character, enter/exit, weapons, cameras, map, Mod Menu
4. [ ] PS3 build (PSL1GHT)
5. [ ] Chicago blocks generated from OpenStreetMap data (credit: OpenStreetMap contributors)
6. [ ] One-click car import (see docs/DESIGN.md)
7. [ ] Opponent AI, traffic, races, route south to Chicago Heights
8. [ ] Pedestrians and extras
