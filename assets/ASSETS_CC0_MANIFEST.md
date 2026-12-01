# CC0 Asset Inventory (Phase 6 Downloads)

All newly downloaded 3D models, PBR materials, HDRI skyboxes, and studio/field audio are strictly verified **CC0-1.0 / Public Domain** and organized by category:

## 3D Characters (`assets/models/characters/`)
- `Striker.glb` — Rigged 17-animation Arctic Breacher operator mesh (PBR texture-baked from Quaternius ToonShooter base)

## 3D Weapons & Attachments (`assets/models/weapons/`)
### Firearms (`assets/models/weapons/firearms/`)
- `br_scar_west.glb` — MK17 Battle Carbine (`Rifle_Battle_West.glb`, Flat Guns West CC0, `+X` aligned)
- `shotgun_auto.glb` — AA-12 Auto Breacher (`Shotgun_Auto_West.glb`, Flat Guns West CC0, `+X` aligned)
- `sniper_amr50.glb` — M107 .50 BMG Anti-Materiel (`Sniper_Material_West.glb`, Flat Guns West CC0, `+X` aligned)
- `launcher_at4.glb` — AT4-R Anti-Armor Launcher (Kenney CC0, `+X` aligned)

### Melee (`assets/models/weapons/melee/`)
- `katana.glb` — Takahashi Katana (`antique_katana_01`, Poly Haven CC0, `-90 deg Y` oriented)
- `hatchet.glb` — Breacher Hatchet (`hatchet`, Poly Haven CC0, `-90 deg Y` oriented)

### Attachments (`assets/models/weapons/attachments/`)
- `laser_module.glb` — Tactical Laser Module (Quaternius CC0)
- `bipod_mount.glb` — Deployable Bipod Mount (Quaternius CC0)

## 3D World & Arena Props (`assets/models/props/`)
### Industrial (`assets/models/props/industrial/`)
- `aircon_unit.glb` — Exterior HVAC / air conditioning unit (Poly Haven CC0)
- `fire_extinguisher.glb` — Fire extinguisher cylinder (Poly Haven CC0)
- `flood_lights.glb` — Portable dual site flood lights (Poly Haven CC0)
- `generator.glb` — Portable diesel generator (Poly Haven CC0)
- `propane_tank.glb` — Pressurized propane cylinder (Poly Haven CC0)
- `security_camera.glb` — Wall-mounted CCTV security camera (Poly Haven CC0)

### Tactical (`assets/models/props/tactical/`)
- `field_radio.glb` — Field radio transceiver (Poly Haven CC0)
- `military_crate_wood.glb` — Stenciled wooden military crate (Poly Haven CC0)

### Environment (`assets/models/props/environment/`)
- `fir_tree.glb` — Boreal/Arctic conifer tree (Poly Haven CC0)

## Biome HDRI Environments (`assets/textures/env/`)
- `snow_field_1k.hdr` — Arctic overcast snow field (Poly Haven CC0)
- `docklands_02_1k.hdr` — Maritime overcast cargo docklands (Poly Haven CC0)
- `industrial_sunset_02_1k.hdr` — Industrial golden-hour skyline (Poly Haven CC0)
- `rooftop_night_1k.hdr` — Cool night urban compound (Poly Haven CC0)
- `derelict_highway_noon_1k.hdr` — Arid desert noon expanse (Poly Haven CC0)

## PBR Surface Material Sets (`assets/textures/pbr/`)
Each set provides `diff_512.jpg`, `nor_gl_512.png`, and `arm_512.jpg` (Poly Haven CC0):
- `snow_03/`
- `asphalt_snow/`
- `anti_slip_concrete/`
- `rusty_metal_grid/`
- `worn_corrugated_iron/`

## Studio & Field Audio (`assets/audio/`)
44.1 kHz 16-bit mono normalized WAVs processed from FreeFirearmsSFXLibrary (CC0-1.0), Deases/GunLib CC0-1.0 tracks, Fantozzi's Footsteps (CC0), 80 CC0 RPG SFX, 50 CC0 Sci-Fi SFX, and RPG Sound Pack (documented in `assets/audio/LICENSE_CC0.txt`), including `shot_launcher.wav` and `reload_launcher.wav`.

## Phase 10 Real CC0 Content & Asset Pipeline Expansion (Zero Procedural Assets)

Installed cleanly via `tools/asset_pipeline/fetch_phase10_assets.py`:

### 1. Environment HDRIs (`assets/textures/env/`, Poly Haven CC0-1.0, 1K HDR)
- `concrete_tunnel_02_1k.hdr` (Underground Metro Bunker)
- `homecoming_center_rooftop_1k.hdr` (Skyline Helipad)
- `forest_grove_1k.hdr` (Bio-Containment Greenhouse)

### 2. Surface PBR Texture Sets (`assets/textures/pbr/`, Poly Haven CC0-1.0, 512px)
- `concrete_moss`, `dashed_anti_skid_tiles`, `box_profile_metal_sheet`, `concrete_panels`, `damaged_concrete_floor`, `fabric_pattern_05`, `fabric_pattern_07`

### 3. Weapons, Attachments, Gadgets, Props & Enemy Rigs (`assets/models/`, CC0-1.0)
- **Weapons (`assets/models/weapons/firearms/`)**: `crossbow_tactical.glb` & `crossbow_bolt.glb` (KayKit Character Pack Adventures 1.0), `launcher_m320.glb` (Kenney Weapon Pack)
- **Attachments (`assets/models/weapons/attachments/`)**: `muzzle_compensator.glb`, `optic_variable.glb` (Kenney Blaster Kit), `underbarrel_breacher.glb`, `laser_ir_peq.glb` (Quaternius Guns50 via shooter-asset-library)
- **Gadgets & Vehicles (`assets/models/props/`)**: `dropship_lander.glb` (KayKit Space Base Bits 1.0), `subway_car.glb` (Kenney Train Kit), `jammer_pod.glb` (Kenney Space Kit), `claymore_mine.glb`, `emp_canister.glb`, `trauma_station.glb`, `recon_drone.glb` (Quaternius Sci-Fi Essentials)
- **Photogrammetry Environment & Industrial Scans (`assets/models/props/`)**: `chainlink_fence.glb`, `fluorescent_light.glb`, `airduct_rect.glb`, `metal_rack.glb`, `hand_truck.glb`, `fern.glb`, `rock_moss.glb`, `shrub_hedge.glb`, `planter_box.glb`, `potted_plant.glb` (Poly Haven CC0-1.0)
- **Rigged Enemy Characters (`assets/models/characters/`)**: `Infected.glb` (Quaternius ToonShooter Enemy, 17 clips), `Juggernaut.glb` (Quaternius ToonShooter Orc, 7 clips)

### 4. Camo Overlays, Optical Reticles & VFX Sprites (`assets/textures/`, CC0-1.0)
- **Weapon Camo Textures (`assets/textures/camos/`)**: `camo_chevron.png`, `camo_digital.png`, `camo_hex.png`, `camo_obsidian.png`, `camo_tiger.png` (Kenney PatternPack), plus `camo_woodland_moss.png`, `camo_slate_weave.png`, `camo_crimson_weave.png` (Poly Haven diffuse maps)
- **Optical Reticle Sprites (`assets/textures/ui/`)**: `reticle_mildot.png`, `reticle_holo.png`, `reticle_acog.png`, `reticle_thermal.png`, `reticle_crossbow.png` (Kenney CrosshairPack)
- **VFX Particle Sprites (`assets/textures/vfx/`)**: `emp_arc.png`, `corrosive_bubble.png`, `snowflake.png`, `slash_arc.png` (Kenney Particle Pack)

### 5. Weapon, Gadget, Creature & Voiceover Audio (`assets/audio/`, CC0-1.0)
- **Combat & Gadget SFX**: `shot_50bmg.wav`, `shot_deagle.wav`, `shot_autoshotgun.wav`, `shot_crossbow.wav`, `melee_katana.wav`, `reload_sniper.wav`, `reload_pistol.wav`, `door_open.wav`, `door_close.wav`, `emp_pulse.wav`, `jammer_hum.wav`, `zombie_groan.wav`
- **Voiceover Announcer & Callouts (`assets/audio/vo/`)**: `vo_ready.wav`, `vo_go.wav`, `vo_final_round.wav`, `vo_mission_completed.wav`, `vo_mission_failed.wav`, `vo_objective_achieved.wav`, `vo_you_win.wav`, `vo_you_lose.wav`, `vo_sudden_death.wav`, `vo_reloading.wav`, `vo_frag_out.wav`, `vo_medic.wav`, `vo_target_down.wav`, `vo_cover_me.wav`, `vo_sniper.wav` (Kenney Voiceover Packs)
