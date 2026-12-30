PBR materials
=============

Every folder contains three files:
- color.jpg
- normal.jpg (OpenGL, y is pointing up)
- orm.jpg (red: ambient occlusion, green: roughness, blue: metalness)

The files have to be baseline JPEGs (not progressive). The level file
"materials.txt" says where a material is used.

The name also says what happens when a bullet hits it: "metal", "Rust", "_vent" and
"_grate" are metal (sparks), "planks" and "_crate" are wood (splinters), everything
else is stone (dust).

All materials are published under the CC0 license (public domain):
- Tiles141, Bricks108A (brighter), Rust004 (darker): https://ambientcg.com
- marble_01, damaged_plaster, red_brick_03, asphalt_02, cracked_concrete_wall,
  dirty_concrete, concrete_block_wall, concrete_pavement, brown_planks_03,
  metal_plate, metal_plate_02: https://polyhaven.com
- city_sky/sky.jpg: made by tools/sky.py from "Kloppenheim 07 (Pure Sky)",
  https://polyhaven.com/a/kloppenheim_07_puresky
- the other city_*: made of the materials above
