# Weapons and arms of the player

Four steps, everything runs in Blender (made with 5.3) without a window:

    export PBR=~/scans MH=~/makehuman OUT=/tmp/weapons GAME=game/baselynx/model
    blender -b --factory-startup -P tools/weapons/arms.py             # gloves, sleeves
    blender -b --factory-startup -P tools/weapons/models.py -- k98    # weapon and textures
    blender -b --factory-startup -P tools/weapons/animate.py -- k98   # writes the MD5 files
    blender -b --factory-startup -P tools/weapons/preview.py -- /tmp/k98 k98 idle:0 reload:1.5

Without a weapon, `models.py` and `animate.py` make all eight: pistol,
mp5, shotgun, double, sniper, k98, launcher, grenadelauncher. `FAST=1` bakes small textures for a test. The
first run on an Nvidia card takes longer, because Blender compiles its shaders.

- `arms.py`: the hand of the MakeHuman base mesh gets a glove (cloth,
  leather with seams, rubber on the knuckles), the sleeve is a cloth simulation. All weapons share
  the texture `model/arms/arms.jpg`.
- `models.py`: shapes in meters, and `SURFACES`, the table of the materials.
  `finish(eyes=...)` gives the parts near to the camera more pixels of the texture. Pistol, MP5 and
  K98 have 3072 x 3072 pixels, the others 2048.
- `pbrbake.py`: projects the scans on the model, adds worn edges and dirt.
- `photo.py`: makes a seamless material from a clean spot of a photo. The slide, frame and
  magazine of the pistol are made with it (`PhotoSlide`, `PhotoFrame`, `PhotoMagazine`), from
  photos of a replica. The photos are not in the repository.
- `animate.py`: grips and movements. `grasp()` puts a hand at a part of the
  weapon and closes the fingers until they touch it. The animations are lists
  of keys (time, position, rotation), the arms follow by themselves. The output
  shows how far the wrists are bent: never more than 50 degrees, the elbow gives
  way instead (`WRIST`).

The times have to match `src/Weapon.cpp` and the sounds: the magazine is in
450 ms before the end of the reload. The pistol has two lists and two reload
animations: `reload` and `reloadempty` (`g_reload_pistol_empty`), where the slide is open until the
thumb releases it. `fireempty` is the last shot. Shape and movement were made after photos and a
video of a replica. The MP5 has its own list of
sounds (`g_reload_mp5`): handle, magazine out, magazine in, HK slap. The reload of the shotgun is one shell,
the engine repeats it. Changes between animations are blended by the engine.

`items.py` makes the box with ammo, the medkit, the grenade of the grenade launcher, the Molotov cocktail,
the rocket and the empty cases (`model/ammo`, `medkit`, `grenade`, `molotov`, `rocket`, `casing`, `riflecasing`, `shellcasing`), it needs
the same variables.

## Origin

- Hand: MakeHuman base mesh, CC0 (makehumancommunity.org): `base.obj`,
  `default.mhskel`, `default_weights.mhw`
- Scans: ambientCG.com, CC0, 1K PNG (Wood026: 4K, Metal046B, Plastic012A, Rubber004 and
  Scratches003: 2K): Metal046B Metal038 Metal061B Metal048C
  Wood026 Plastic012A Leather031 Fabric030 Fabric061 Fabric077 Rubber004 Scratches003.
  Unpack to `<PBR>/<name>/{Color,Roughness,Displacement}.png`
- Shapes of the weapons, skeleton and animations: made for Lynx. Nothing is
  taken from Action Quake 2 or Doom 3 any more.
