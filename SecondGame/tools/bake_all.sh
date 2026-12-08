#!/bin/bash
# Bakes downloaded source assets (Poly Haven glTF) into assets/models/<name>/.
# usage: tools/bake_all.sh <rawdir>      (rawdir holds one folder per Poly Haven asset id)
RAW=$1
B=./build/Release/AssetBaker.exe
bake() { # name maxtris [opts...]
  local n=$1; shift; local t=$1; shift
  [ -f $RAW/$n/$n.gltf ] || { echo "skip $n"; return; }
  [ -n "$ONLY" ] && [[ " $ONLY " != *" $n "* ]] && return
  rm -rf assets/models/$n
  $B model $RAW/$n/$n.gltf assets/models/$n $n --maxtris $t "$@" | grep -E "^\[|LOD|source|!!"
}
# trees: thin the millions of leaf cards, enlarge survivors
for t in island_tree_01 island_tree_02; do bake $t 12000 --leafkeep 0.04 --leafscale 3.8 --lod1 0.18; done
bake tree_small_02 12000 --leafkeep 0.035 --leafscale 3.8 --lod1 0.18
bake jacaranda_tree 12000 --leafkeep 0.025 --leafscale 4.0 --lod1 0.18
fir() { [ -f $RAW/fir_tree_01/fir_tree_01.gltf ] && $B model $RAW/fir_tree_01/fir_tree_01.gltf assets/models/fir_tree_$1 fir_tree_$1 --node fir_tree_01_$1 --maxtris 8000 --leafkeep $2 --leafscale $3 --lod1 0.2 --center --ground | grep LOD; }
fir c 0.05 2.6  # variants a/b are too sparse at a usable triangle budget  # the source holds three trees side by side
# shrubs / ground cover
# multi-variant sources are split into one centred model per node (shared textures)
for t in shrub_01 shrub_04; do bake $t 6000 --leafkeep 0.5 --leafscale 1.4 --lod1 0.3; done
for t in shrub_02 shrub_03; do bake $t 6000 --split --leafkeep 0.5 --leafscale 1.4 --lod1 0.3; done
for t in fern_02 nettle_plant periwinkle_plant celandine_01 dandelion_01 moss_01; do bake $t 4000 --split --leafkeep 1 --lod1 0.3; done
for t in grass_medium_01 grass_medium_02 grass_bermuda_01; do bake $t 3000 --split --leafkeep 1 --lod1 0.3; done
# rocks + wood debris
for t in rock_moss_set_01 rock_moss_set_02; do bake $t 6000 --split --lod1 0.25; done
for t in boulder_01 rock_07 rock_09 namaqualand_boulder_02 stone_01 coast_rocks_01 coast_rocks_02 coast_land_rocks_02; do bake $t 6000 --lod1 0.25; done
for t in tree_stump_01 dead_tree_trunk root_cluster_01; do bake $t 6000 --lod1 0.3; done
# props (held items, world props, furniture)
for t in metal_detector treasure_chest bolt_action_rifle_7_62 hatchet machete life_jacket lifebuoy ocean_buoy lateral_sea_marker \
         metal_jerrycan vintage_flashlight trashbag metal_trash_can can_rusted wooden_crate_01 stone_fire_pit binoculars medical_box \
         fire_hydrant concrete_road_barrier wooden_picnic_table outdoor_table_chair_set_01 old_tyre propane_tank barrel_03 \
         wooden_barrels_01 plastic_crate_01 cardboard_box_01 sofa_02 dining_table dining_chair_02 old_bed_frame electric_stove \
         modern_coffee_table_01 television_02 wooden_bookshelf_worn potted_plant_01 ceiling_fan drawer_cabinet side_table_01 \
         steel_frame_shelves_01 metal_tool_chest food_apple_01 bananas lemon exterior_aircon_unit utility_box_01 planter_box_01 \
         garden_gnome wooden_ladder seadogs_compass signal_flashlight; do bake $t 12000 --lod1 0.3; done
for t in street_lamp_01 street_lamp_02 modular_electricity_poles covered_car modular_wooden_pier; do bake $t 15000 --lod1 0.3; done
for t in dutch_ship_medium ship_pinnace; do bake $t 60000 --lod1 0.3; done
