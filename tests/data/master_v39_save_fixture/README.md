# Master v39 Savegame Compatibility Fixture

## Provenance

- **Origin commit**: `de0b06dcd97091d4fe25acf75970e994322506d6` (`test(save): add authentic master v39 save fixture and strict compat test`)
- **World ID**: `d132883521fadad62abb9255741c486b` (`world_identity.json`)
- **Timestamp**: `20261211065851683134648` (`world_timestamp.json`)
- **Active mods**: `["ccb"]` (`mods.json`)

This directory is an authentic baseline Cataclysm-Cleanwater-Bomb savegame fixture frozen at master savegame version 39 so compatibility regressions during the native Lua Hook migration are caught deterministically.

## Schema & Format Versions

- **Savegame format version (`savegame_version`)**: `39`
  - Verified in `src/domains/savegame/savegame.cpp` (`const int savegame_version = 39;`)
  - Stored as `"savegame_loading_version": 39` in `#TWFzdGVyQ29tcGF0UnVubmVy.sav`
- **Character component serialization schema (`CHARACTER_COMPONENT_SCHEMA_VERSION`)**: `32`
  - Verified in `src/domains/savegame/character_component_codec.h` (`CHARACTER_COMPONENT_SCHEMA_VERSION = 32U`)
- **Lua platform save state (`version`)**: `1`
  - World sidecar: `lua_platform_world.json` (`scope = "world"`, `mods.ccb`)
  - Character sidecar: `#TWFzdGVyQ29tcGF0UnVubmVy.lua_platform.json` (`scope = "character"`, `mods.ccb`)

## Contents

- World metadata and global state: `master.gsav`, `dimension_data.gsav`, `mods.json`, `world_identity.json`, `world_timestamp.json`, `worldoptions.json`, `external_options.json`, `uistate.json`, `zones.json`, `lua_platform_world.json`
- Overmap and submap chunks: `o.0.0`, `o.-1.-1`, `maps/`
- Avatar save and sidecars (`#TWFzdGVyQ29tcGF0UnVubmVy.*`): `.sav`, `.lua_platform.json`, `.ano.json`, `.apu.json`, `.log`, `.pt`, `.seen.0.0`, `.seen.-1.-1`, `_diary.json`, `.zones.json`

## Validation Instructions

Run the strict Catch2 savegame compatibility test (copies the fixture to a temporary test directory before loading and saving; do **not** modify fixture payloads in place):

```bash
./out/build/dev-tests/cata_test-tiles "[master_savegame_compat][save]"
```

- Test definition: `TEST_CASE("master_savegame_v39_and_component_codec_v32_compatibility", "[master_savegame_compat][save]")` in `tests/master_savegame_compat_test.cpp`.
- Ensure the `v39` savegame header, `component_codec` v32 payloads, and Lua platform sidecars load cleanly without unrequested warning popups or schema drift.
