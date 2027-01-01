Lynx
====

Lynx is a simple 3D FPS with zombies :)
If zombies won't convince you, there are some other features:

- Multiplayer with robust smooth network latency interpolation
- Network compression (delta compression and PPM range coder)
- Multiplatform support (Windows, Mac OS X, Linux)
- OpenGL 3.3 (core profile)
- Per-pixel lighting
- Shadow mapping (dynamic)
- Light mapping (precalculated)
- Normal mapping
- MD5 mesh support
- KD-tree compiler for collision detection on complex geometry
- Blender as a map editor
- Dedicated server mode
- Did I mention zombies?

![Zombies in the fog, seen over an MP5](screenshots/horde.jpg)
![Shooting with the MP5 in the rain](screenshots/mp5.jpg)

Controls
========

- W, A, S, D: move, space: jump, mouse: look
- Left mouse button: fire, right mouse button: aim over
  the sights (hold it), or zoom with the sniper rifle. This is more precise, but you
  are a bit slower. Not with the double shotgun, the
  rocket and the grenade launcher
- R: reload, L: flashlight (only in levels with lamps)
- F: throw a flare, if you have found one. It burns for 8 seconds, and zombies are afraid
  of the light: they run away and wait outside. Nobody who sees it attacks you
- G: throw a Molotov cocktail (the floor burns for 7 seconds, zombies catch fire). You
  have two of them, and can find more in the pause
- E: hold it next to a dead player to bring them back. You need a defibrillator for
  that, and 1.5 seconds without a zombie
- Tab: scoreboard with the best multikill of the game, Esc: menu, F1: show or hide the list of the keys
- F12: save a screenshot in the folder *screenshots*. The name has the position and the view
  direction, so it is also good for errors in a level
- 1: pistol, 2: MP5, 3: shotgun, 4: double shotgun, 5: rocket launcher,
  6: sniper rifle (goes through up to 10 zombies), 7: K98 (up to 4), 8: grenade launcher. You start
  with pistol and MP5, the others are somewhere in the level. The two rifles have a faint bullet trail. The double
  shotgun kills up to four zombies in a row, but only at a short distance
- The pistol is ready at once, aims on its own while you shoot, and is loaded again
  after 10 seconds in the holster. The left Ctrl key takes the pistol, and the
  weapon before it if you press it again
- Mouse wheel: next and previous weapon
- The grenade launcher has three shots. The grenades explode at the first zombie, or
  two seconds after the shot. Keep away, they hurt you, too
- Bullets go through thin walls and lose damage there: K98 up to 45 cm, sniper rifle
  70 cm, MP5 20 cm, pistol 15 cm, shotguns 10 cm
- A shot in the leg makes a zombie slow
- The key next to the 1 (^ or ~): console

The name and the health of the other players are above their heads. A red mark around
the crosshair shows where you were hit from.

*Settings* in the menu changes the keys, mouse, volume, field of view, player
name, fullscreen mode, VSync and the amount of blood (normal, reduced or none). They are saved in *game/settings.cfg*, which has priority over
*game/game.cfg*.

Dead players stay on the floor for 20 seconds, everybody can see their name and the time
that is left, also through walls. A player who is revived has half of the health and all
weapons, and nothing hurts them for 2 seconds. Everybody else is back after the
wave, with the first two weapons and half of the health. The end of a wave does not heal
anybody, you have to find medkits. The game is over if nobody is alive any more. You can carry one flare
and one defibrillator. If you die, they are next to you, so somebody else can use them. The
symbols next to a name show who has something.

Type *help* in the console for a list of the commands. The name of a setting
from *game/game.cfg* shows its value, *volume 50* changes it until the game
ends. The cheats only work if the host of the game allows them with
*sv_cheats 1*: *iddqd* (god mode) and *idkfa* (all weapons and ammo). The host
can also change the gravity then: *sv_gravity 25* is a quarter of the normal
one (100).

Commands for the console:

- *connect <address>*, *connect <address>:<port>*, *reconnect*, *disconnect*
- *name <name>*, also in the menu
- *say <text>*: chat, or press T
- *kill*: give up, if you are stuck
- *help*: all commands

The menu remembers the last server and its password (as plain text in
*game/settings.cfg*).

If the connection is lost, the game tries to connect again. Points, weapons and
health are still there, if you are back within five minutes.

Multiplayer server: *sv_password* is the password to join. The players enter it
in the menu, or with *password <password>* before they connect. With *sv_adminpassword* and
*admin <password>* a player can use *kick <name>*, *map <level>*, *restart* and
change the *sv_* settings. The player who hosts a game is always the admin. The
passwords are not encrypted on the way, so don't use an important one. The port
is UDP 9999. Everybody can send something to it: the server limits the connections
without a login, the messages of a client and the lines in the log.

The zombies are coming in waves. The settings are in *game/game.cfg*:

- *sv_waves*: 1 = waves, 0 = always the same number of zombies
- *sv_zombies*: size of the first wave (or the constant number)
- *volumetricfog*: 0 = off, 1 = fast, 2 = best
- *antialiasing*: 0 = off, 2 or 4 samples. If the game is slow: *Graphics* in the
  settings menu (low, medium, high) changes *volumetricfog*, *antialiasing* and
  *ambientocclusion* at once. Then the values in *settings.cfg* count, not the ones here
- *groundfog*: 1 = wisps of fog on the street (needs *volumetricfog*), 0 = off
- *fogflow*: 1 = explosions, rockets, fire and everybody who walks through the ground
  fog move it, 0 = off
- *litter*: 1 = old paper and leaves on the streets, the wind, explosions, the double
  shotgun and everybody who walks through them move them, 0 = off
- *rain*: 1 = a shower now and then, at the same time for all players (needs *hdr* and
  the right time on your computer), 2 = always rain, 0 = off. A Molotov cocktail burns
  shorter in the rain, this depends on the setting of the server
- *texturecompression*: 1 = the textures need only a quarter of the memory of the graphics
  card, 0 = off. The game has to be started again
- *ambientocclusion*, *pbr*, *dynamiclights*: 1 = on, 0 = off
- *sv_maxzombies*: max. number of zombies in the level at the same time
- *sv_ammoboxes*: boxes with ammo, plus two for every other player. Every box is for one
  weapon, with its own color and pictogram. Both shotguns share
  the same shells. There is always one for the MP5, the others are for weapons
  that somebody has. Rockets and grenades are rare. They only appear in the pause between two waves, where nobody is. You
  take only what you can carry, the rest stays in the box as long as another player can use
  it. 0 = none, then the end of a wave refills the ammo
- *sv_molotovs*: Molotov cocktails to find, plus one for every other player
- *sv_healthpacks*: medkits (+50 health), plus one for every other player. They
  appear like the ammo. 0 = none, then the end of a wave heals everybody
- *sv_waveheal*: health for everybody at the end of a wave. 0 = search for medkits, 100 = all of it
- *sv_weapons*: weapons to find in the pause, plus one for every other player. Only those that
  somebody doesn't have yet, and you can't take a weapon twice
- *sv_flares*: flares to find in the pause
- *sv_defibs*: defibrillators to find, in the first and in every second pause, only with
  two or more players
- *sv_revive*: 20 = so many seconds are left to revive a dead player, 0 = off
- *sv_zombiesizes*: 1 = small and tall zombies. Tall ones have more health
- *sv_bodies*: number of dead zombies that stay until the pause
- *sv_friendlyfire*: damage for your teammates, 0.0 = none, 0.2 = 20 %, 1.0 = everything.
  Your own grenades always hurt you. With *sv_waves 0* and *sv_zombies 0* everybody is an
  enemy, and gets the full damage
- *sv_friendlyfire_reflect*: 1 = this damage hurts the shooter instead of the teammate.
  Both are in the menu, too (*Host a Multiplayer Game*)
- *vsync*: 1 = no torn picture, 0 = the mouse reacts a bit faster (up to 100 frames per
  second)
- *weaponbob*: 1 = the weapon moves with your steps, and the view shakes after a hit, 0 = off
- *volume*: 0 to 100, the default is 80. Headphones are best to hear where
  something comes from
- *showfps*: 1 = frames per second in the upper right corner, the slowest frame since
  the start of the level and of the last 10 seconds, and the used and free memory of
  the graphics card (of all programs, depends on the driver)
- *netgraph*: 1 = state of the connection: ping, lost packets, traffic, size of
  the snapshots (red: lost, yellow: late), interpolation and lag compensation, and the
  position and view direction of the player. 2 = also speed, objects, and how much of the
  level is drawn
- *puddles*: 1 = water on the floor with reflections (needs *hdr*), 0 = off
- *dust*: 1 = dust in the air, visible in the light of the lamps (needs *hdr*), 0 = off
- *lampflicker*: 1 = some of the lamps are broken and flicker now and then (needs
  *dynamiclights*), 0 = off
- *heathaze*: 1 = the hot air above a fire and the shock wave of an explosion distort the
  image behind them (needs *hdr*), 0 = off
- *movingsky*: 1 = the clouds are moving, 0 = off
- *lightning*: 1 = lightning far away in the clouds. During a shower, some of them are near:
  they light up the street for a moment, with thunder (needs *hdr*). 0 = off, no flashes at all
- *zombieeyes*: 1 = the eyes of the zombies glow a little in the dark, but not if you
  are close, 0 = off
- *grime*: 1 = cracks, stains, old blood and posters on the walls and floors, 0 = off
- *embers*: 1 = the floor and the bodies still glow for a while after a fire, 0 = off
- *hotbarrel*: 1 = the barrel of your weapon smokes after some shots, and glows after
  one or two magazines (MP5, shotguns, rifles), 0 = off
- *filmlook*: 1 = cold shadows, warm lights, dark corners and film grain, and less
  color if you are badly hurt (needs *hdr*), 0 = off
- *blood*: 2 = normal, 1 = reduced, 0 = none. Every player has the own setting

The sounds are made by *tools/sounds.py* from free recordings (CC0), see
*game/baselynx/sound/sources.txt*. The sources of everything else are in
*sources.txt*.

Dependencies
============

- A C++17 compiler
- CMake 3.16 or newer: [https://cmake.org/](https://cmake.org/)
- SDL 3: [https://www.libsdl.org/](https://www.libsdl.org/)
- SDL_mixer 3: [https://github.com/libsdl-org/SDL_mixer](https://github.com/libsdl-org/SDL_mixer)
- GLEW: [https://glew.sourceforge.net/](https://glew.sourceforge.net/)
- A graphics card with OpenGL 3.3

SDL is used for the cross-platform low level access to audio, keyboard, mouse
and 3D hardware. SDL mixer is a cross-platform audio mixer library.
GLEW is the OpenGL Extension Wrangler Library and is used to access OpenGL
extensions. ENet (network) and stb_image (textures) are included.

Compile Lynx
============

Linux
-----

Arch Linux / CachyOS:

    sudo pacman -S git base-devel cmake sdl3 sdl3_mixer glew

Ubuntu 26.10 or newer:

    sudo apt install git g++ cmake libglew-dev libsdl3-dev libsdl3-mixer-dev

Older versions of Ubuntu don't have all the packages, see below. Then:

    git clone https://github.com/jnz/Lynx.git lynx
    cd lynx
    cmake -B build
    cmake --build build -j

The source code has comments for Doxygen. *doxygen* in the main folder writes the
documentation to *build/doc/html/index.html*.

### Ubuntu 26.04 and 24.04

Ubuntu 26.04 has no package for SDL_mixer 3, Ubuntu 24.04 has none for SDL 3
either. They have to be compiled once, before Lynx.

Only Ubuntu 26.04:

    sudo apt install git g++ cmake libglew-dev libsdl3-dev

Only Ubuntu 24.04:

    sudo apt install git g++ cmake pkg-config libglew-dev libasound2-dev \
        libpulse-dev libpipewire-0.3-dev libx11-dev libxext-dev libxrandr-dev \
        libxcursor-dev libxfixes-dev libxi-dev libxss-dev libxtst-dev \
        libxkbcommon-dev libwayland-dev libdecor-0-dev libegl-dev libgles-dev \
        libdrm-dev libgbm-dev libdbus-1-dev libudev-dev
    git clone --depth 1 -b release-3.4.22 https://github.com/libsdl-org/SDL.git
    cmake -S SDL -B SDL/build -DCMAKE_BUILD_TYPE=Release
    cmake --build SDL/build -j
    sudo cmake --install SDL/build

Both (Lynx only needs Ogg Vorbis, so all the other formats are off):

    git clone --depth 1 -b release-3.2.6 https://github.com/libsdl-org/SDL_mixer.git
    cmake -S SDL_mixer -B SDL_mixer/build -DCMAKE_BUILD_TYPE=Release \
        -DSDLMIXER_VENDORED=OFF -DSDLMIXER_FLAC=OFF -DSDLMIXER_MP3=OFF \
        -DSDLMIXER_MIDI=OFF -DSDLMIXER_MOD=OFF -DSDLMIXER_GME=OFF \
        -DSDLMIXER_OPUS=OFF -DSDLMIXER_WAVPACK=OFF \
        -DSDLMIXER_VORBIS_VORBISFILE=OFF
    cmake --build SDL_mixer/build -j
    sudo cmake --install SDL_mixer/build
    sudo ldconfig

Windows
-------

You need [Visual Studio](https://visualstudio.microsoft.com/) with the workload
*Desktop development with C++* (CMake is included) and
[Git](https://git-scm.com/). The libraries come from
[vcpkg](https://vcpkg.io/). Open the *x64 Native Tools Command Prompt* of Visual
Studio, and install them once:

    git clone https://github.com/microsoft/vcpkg.git C:\vcpkg
    C:\vcpkg\bootstrap-vcpkg.bat
    C:\vcpkg\vcpkg install sdl3 sdl3-mixer glew --triplet x64-windows

Then compile Lynx:

    set CMAKE_TOOLCHAIN_FILE=C:\vcpkg\scripts\buildsystems\vcpkg.cmake
    git clone https://github.com/jnz/Lynx.git lynx
    cd lynx
    cmake -B build
    cmake --build build --config Release

The programs and their .dll files are in *build\Release*. Start the game in the
*game* folder:

    cd game
    ..\build\Release\lynx3d.exe

The *set* line is only valid for this window. *tools/release.py* needs it, too. If
CMake doesn't find the libraries, delete the *build* folder and start again with
this line.

Result
------

This will create:

- *lynx3d* (game client and server)
- *lynx3dsv* (dedicated server)
- *kdcompile* (level compiler)

Run Lynx
========

The working directory has to be the *game* folder. It contains the config file
*game.cfg* and the *baselynx* folder, where all the resources are stored.

> cd game

> ../build/lynx3d

> ../build/lynx3dsv 9999 crossing/crossing.lbsp (dedicated server: port, level)

All the files of *baselynx* can also be in a single archive, as in Quake 3:

> python3 tools/pack.py

This creates *game/baselynx/pak0.pk3*, a zip file with another name. To give the
game to somebody, this file, *game.cfg* and the program are enough. Every .pk3
file in *baselynx* is loaded in alphabetical order, the last one counts. Normal
files in the folders have priority over all of them, so remove *pak0.pk3* or
keep it, it doesn't matter while you change something. Only files that git knows
are packed. *--level name* adds another level, *--all* adds everything.

A complete package for other people, with the programs, the libraries and a new
*pak0.pk3*, is made by

> python3 tools/release.py

It is in the folder *release* then. It works on Linux and Windows, always for the
system it runs on. Linux: *start.sh* starts the game. The other computer needs a
distribution that is about as new as this one.

> python3 tools/release.py --server

makes a package with only the dedicated server. It also contains the libraries of
OpenGL and X11, so it runs on a Linux server without a desktop. *start.sh [port]
[level]* starts it, on Windows *lynx3dsv.exe*. The settings are in *game.cfg*.

GitHub makes all of these packages, too (*.github/workflows/release.yml*). A tag
starts the build and the tests, the result is a draft in the releases:

    git tag v0.3
    git push origin v0.3

Tests
=====

> ctest --test-dir build --output-on-failure

This runs two programs without a window: *lynxtest* for the game and the network, and
*rendertest* for the menu, the renderer and the HUD. The second one takes one or two
minutes without a graphics card, and is skipped if there is no OpenGL 3.3. GitHub runs
them after every push.

Use *-DLYNX_SANITIZE=ON* to build with the address and undefined behavior
sanitizer (GCC and Clang).

Create a level in Lynx
======================

You need to have your geometry available as Wavefront .obj file with embedded
texture coordinates. Make sure the face normals are exported too.
The usemtl keyword in the .obj file points directly to the texture file. No .mtl
files are supported.
Then you need to convert this .obj file to a .lbsp file with the kdcompile
helper program.  kdcompile reads the .obj file and writes a Lynx compatible
.lbsp file.

> kdcompile mylevel.obj mylevel.lbsp

The name of the texture also says what a surface is good for:

- *detail_...*: you can see it, but it stops nobody. This is for small things like cables and
  window frames. They don't make the collision detection slower
- *clip...*: nobody can see it, but it stops players and bullets, e.g. a simple box around a
  car made of *detail_...* surfaces. The sound of a hit depends on its line in *materials.txt*
- *fence...*: the same, but bullets go through it, e.g. a railing
- everything else is a normal wall

Lightmaps
---------

A lightmap is optional. It is a picture (*lightmap.jpg*, in the folder of the
level) with the light on every surface, calculated in advance. If the level has
a *lights.txt* (see below), the lamps and their shadows are calculated while you
play, and the lightmap is only the indirect light. Without a lightmap, the
indirect light is the same everywhere.

Lynx doesn't calculate lightmaps on its own. The one of *urban* is
made by *tools/q2bsp2obj.py*, it takes the light that is stored in a Quake 2
level. *testlvl* has none, only a *lights.txt*.

*crossing* is made by the scripts in *tools/level*. Blender calculates its lightmap:

- *crossing.py* is the floor plan, and *kit.py* has the pieces: walls with windows, stairs,
  cars, lamps, plants
- *props.py* prepares the scanned models, *materials.py* calculates the other materials
- *build.py* starts kdcompile and Blender (*bake.py*), and writes all files of the level.
  Start it with *--help*. *--size 1024 --samples 16* is a preview that takes about a minute,
  *--nobake* keeps the light

For a lightmap from another program, kdcompile needs a second .obj file with the
name *lightmap.obj* in the current folder. It is the same geometry, but with the
texture coordinates of the lightmap. Both files need the same number of *vt*
lines in the same order, because the coordinates are matched by their index.
Many exporters merge equal coordinates, then kdcompile says *Lightmap does not
match level geometry*.

Materials and lamps
-------------------

Two optional files in the folder of the level:

*materials.txt* replaces textures with PBR materials from
*game/baselynx/material* (see the README.txt there). The last number is only
for lamps:

> texture material scale [brightness]

*lights.txt* contains the lamps with real shadows and the fog. The lightmap is
then only used as indirect light. A new level only needs this file, no lightmap:

> ambient 0.9
> fog density r g b
> groundfog height density (wisps on the street, height: of the street)
> light x y z radius r g b
> glass texture (this surface has no shadow, e.g. a window in the roof)

*ladders.txt* contains the ladders. Every line is a box and the direction from the
player to the ladder (1 0, -1 0, 0 1 or 0 -1 for x and z). A ladder that can be used
from both sides needs two lines:

> ladder minx miny minz maxx maxy maxz dirx dirz

Quake 2 levels
--------------

Surfaces with *sky* in the name of the texture are a window to the sky. If the
folder of the material has a *sky.jpg* (360° x 180° panorama), it is
shown there. *tools/sky.py* makes the night sky of the city.

*tools/q2bsp2obj.py* converts a Quake 2 level (.bsp) to the .obj, lightmap,
lights.txt and ladders.txt files. Start it without arguments to see how it works.

Weapons
-------

The scripts in *tools/weapons* build all weapons with Blender: arms, shapes, PBR textures and animations. See
*tools/weapons/HOWTO.md*. The hands (MakeHuman) and the scanned materials
(ambientCG) are CC0.

A weapon can have *idle*, *fire*, *reload* and *raise*. Only *idle* is necessary.
*reload* and *raise* are played as fast as the times in *src/Weapon.cpp* demand.

The figure of the players is made by *tools/player/figure.py* and
*tools/player/animate.py*, the zombies by the scripts in *tools/zombie*.

*tools/gibs.py* writes the pieces of the zombies, *tools/font.py* the font of the
game. The font is Oswald (SIL Open Font License).

License
=======

Lynx is free software under the GNU General Public License, version 3, see
*LICENSE*. This is not valid for the work of other people: libraries, levels,
scans, sounds and the font have their own licenses, see *sources.txt*. The level
*urban* belongs to its author, John "Gerbil!" Parish.


