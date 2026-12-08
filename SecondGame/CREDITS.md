# Credits

Deep Current uses only free assets. Every asset below keeps its original license.

## 3D vehicles and sea life
| Asset | Author / source | License |
|---|---|---|
| Cessna 172 (`assets/models/cessna`; split into `cessna_body` + spinning `cessna_prop`) | KOG_THORNS, https://sketchfab.com/3d-models/cessna172-d1b15841c29c43d0862667300bad55a4 | CC-BY 4.0 |
| Fishing boat (`assets/models/fishboat`) | Taken from the open-source game repo github.com/adityaagurav/OceanCleanup2 (`new assets/fishing_boat.glb`); the original author isn't stated there | Free model, credited to that source |
| Toyota Hilux 2022, the player's truck (`assets/models/hilux_body`, `hilux_wheel_l/r`; split into a sprung body and wheels that roll and steer, glass tinted) | "2022 Toyota Hilux" by BHP3D, https://sketchfab.com/3d-models/2022-toyota-hilux-82bd37c5065040098fb0b86e07fcb959 | CC-BY 4.0 |
| Motor boat (`assets/models/boat_hull` + `boat_motor`; the outboard swings with the steering) | "Motor Boat" by agt14032013, https://sketchfab.com/3d-models/motor-boat-2688906623324a46a79f7e9ef2c4bfdf | CC-BY 4.0 |
| Boat trailer (`assets/models/boat_trailer`, scaled to 7 m) | "Boat Trailer" by BoatUS Foundation, https://sketchfab.com/3d-models/boat-trailer-594ef36c27924dcaa677781c756fbc7c | CC-BY 4.0 |
| Palm trees (`assets/models/palmr/palmr_1` ... `palmr_30`) | "Realistic Palm Tree 2 Free" by Next Spring, https://sketchfab.com/3d-models/realistic-palm-tree-2-free-d05c8ffb6ec64a7184c4b673e21f7224 | CC-BY 4.0 |
| Coconut palm (`assets/models/palmr/palmr_coco`) | "Coconut Palm" by evolveduk, https://sketchfab.com/3d-models/coconut-palm-26e787f2ff2e4c0fb004c3b0210805a3 | CC-BY 4.0 |
| Town cars, parked and in traffic, and the police SUV (`assets/models/cars/car_0` ... `car_9`) | "Generic passenger car pack" by Comrade1280, https://sketchfab.com/3d-models/generic-passenger-car-pack-20f9af9b8a404d5cb022ac6fe87f21f5 | CC-BY 4.0 |
| Older stylised pickup, kept as a fallback (`assets/models/pickup`) | Ethereal Engine / ir-engine basic assets, github.com/ir-engine/ir-engine-assets-basic (`assets/cars/PickupTruck.glb`; split into body + wheels as `pickup_body`, `pickup_wheel_l/r`) | CPAL-1.0 (attribution) |
| Great white shark (`assets/models/shark`, swim/bite poses baked from its rig), reef fish (`fish_angel`, `fish_blueangel`, `fish_clown`, `fish_trigger`, `fish_tusk`), `coral_reef`, `coral_fan`, `kelp`, `urchin`, `stingray` | Ethereal Engine / ir-engine basic assets, github.com/ir-engine/ir-engine-assets-basic (`assets/ocean`, `assets/animals`) | CPAL-1.0 (attribution) |

We converted these with Blender 4.1 (re-scaled, centred, re-exported as glTF) and baked them with `tools/baker.cpp`.

## Characters and animals
- **Microsoft Rocketbox** avatar library (people, animals, animation clips): https://github.com/microsoft/Microsoft-Rocketbox (MIT)

## Models and textures
- **Poly Haven** (https://polyhaven.com), CC0. Every other model in `assets/models` (items such as the metal detector, rifle, pistol / flare gun, knives, ammo box, first-aid kit; furniture; rocks; plants), and every PBR texture in `assets/textures`:
  - Models: ammo_box, bananas, barrel_03, binder_notebook, digital_wrist_watch, fish_knife, long_life_food, medical_tape, metal_toolbox, plastic_bottle_gallon, pocket_watch, russian_food_cans_01, rusted_spade_01, service_pistol (as `pistol`, spare parts removed), stick_grenade, binoculars, bolt_action_rifle_7_62, boulder_01, can_rusted, cardboard_box_01, ceiling_fan, celandine_01, coast_land_rocks_02, coast_rocks_01, coast_rocks_02, concrete_road_barrier, covered_car, dandelion_01, dead_tree_trunk, dining_chair_02, dining_table, drawer_cabinet, dutch_ship_medium, electric_stove, exterior_aircon_unit, fern_02, fir_tree_c, fire_hydrant, food_apple_01, garden_gnome, grass_bermuda_01, grass_medium_01, grass_medium_02, hatchet, island_tree_01, island_tree_02, jacaranda_tree, lateral_sea_marker, lemon, life_jacket, lifebuoy, machete, medical_box, metal_detector, metal_jerrycan, metal_tool_chest, metal_trash_can, modern_coffee_table_01, modular_electricity_poles, modular_wooden_pier, moss_01, namaqualand_boulder_02, nettle_plant, ocean_buoy, old_bed_frame, old_tyre, outdoor_table_chair_set_01, periwinkle_plant, planter_box_01, plastic_crate_01, potted_plant_01, propane_tank, rock_07, rock_09, rock_moss_set_01, rock_moss_set_02, root_cluster_01, seadogs_compass, ship_pinnace, shrub_01, shrub_02, shrub_03, shrub_04, side_table_01, signal_flashlight, sofa_02, steel_frame_shelves_01, stone_01, stone_fire_pit, street_lamp_01, street_lamp_02, television_02, trashbag, treasure_chest, tree_small_02, tree_stump_01, utility_box_01, vintage_flashlight, wooden_barrels_01, wooden_bookshelf_worn, wooden_crate_01, wooden_ladder, wooden_picnic_table
  - Textures: asphalt_02, bark_brown_02, box_profile_metal_sheet, brown_mud_leaves_01, clay_roof_tiles_02, cliff_side, concrete_floor_02, coral_gravel, damp_beach_sand, forest_leaves_02, garage_floor, grey_roof_01, leafy_grass, long_white_tiles, painted_plaster_wall, red_brick_03, rocky_terrain_02, roof_slates_03, rusty_metal_02, sand_01, square_concrete_pavers, weathered_brown_planks, white_planks_clean, white_plaster_02, white_stucco_02, wood_floor, wood_floor_deck

## Fonts
- **Barlow** / **Barlow Condensed** by Jeremy Tribby, SIL Open Font License 1.1 (`assets/fonts/OFL-Barlow.txt`)
- **Font Awesome Free** (solid icons) by Fonticons, SIL Open Font License 1.1

## Libraries
GLFW (zlib), GLM (MIT), Dear ImGui (MIT), miniaudio (MIT-0 / public domain), cgltf (MIT), ufbx (MIT), stb_image / stb_image_write (MIT / public domain), meshoptimizer (MIT).

## Procedural content
The terrain, ocean, sky, town buildings, roads, the island, the trailer and the raft are generated in code.

## Sound

All sound (ocean, wind, rain, thunder, engines, footsteps, birds, music, effects) is synthesised in code at startup (`src/core/audio.cpp`) and played with miniaudio. No audio files are used.
