# Chicago Street Racer

Open-world street racing game, Downtown Chicago to Chicago Heights.
Prototype 0.3: 3D driving (OpenGL), start menu, personal Mod Tools with a live 3D car preview, Xbox/PlayStation controller support.

## Controls
Driving: W/S or RT/LT gas and brake-reverse, A/D or left stick steer, Space or A/Cross handbrake (drift),
C or Y switches camera (chase / far / hood), Tab or Back/Share opens Mod Tools, Esc or Start opens the menu.

Menus: Up/Down select, Left/Right change (hold Shift or X for bigger steps), Enter/A confirm, Esc/B back,
Q/E or LB/RB switch tabs.

## Mod Tools (personal)
Turn them on or off in the start menu. Tabs: Performance Trainer, Wheels (rim size, width, tire profile),
Lights (headlight, taillight, underglow color and brightness), Glass and interior colors, Paint.
Hold Space in the Mod Tools to preview brake lights. SAVE CAR / LOAD CAR keep your settings in `car_default.cfg`.
Build with `-DMOD_TOOLS=OFF` to disable them in a release build.

## Build on Windows 7/8
1. Install a C++ compiler that supports your Windows version (MinGW-w64 or Visual Studio 2019) and CMake.
2. Download the SDL2 development libraries (2.0.5 or newer) from libsdl.org. OpenGL comes with Windows and your graphics driver.
3. In this folder:
       mkdir build && cd build
       cmake -G "MinGW Makefiles" -DSDL2_DIR=<path to SDL2>/lib/cmake/SDL2 ..
       mingw32-make
4. Copy SDL2.dll next to racer.exe and run it.

## Roadmap
1. [x] Car driving on a flat map, controller support (PC)
1b. [x] 3D version: chase/hood camera, 3D car, placeholder city blocks with collision
2. [x] Start menu, Mod Tools, live car preview
3. [ ] PS3 build (PSL1GHT)
4. [ ] Chicago blocks generated from OpenStreetMap data (credit: OpenStreetMap contributors)
5. [ ] One-click car import (see docs/DESIGN.md)
6. [ ] Opponent AI, traffic, races, route south to Chicago Heights
7. [ ] Pedestrians and extras
