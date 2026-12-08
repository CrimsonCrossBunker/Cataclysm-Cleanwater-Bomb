<!-- CCB-DOC-MOVED-START -->
> [!IMPORTANT] **Migration in progress / 迁移中**
>
> Stable document ID / 稳定文档 ID: `tilesets`
> 中文: https://crimsoncrossbunker.github.io/CCB-Docs/resources/tilesets/
> English: https://crimsoncrossbunker.github.io/CCB-Docs/en/resources/tilesets/
> Migration start date / 开始迁移日期: `2026-08-02`
> Source commit referenced by the last migration record / 上次迁移记录参考 commit: `0378ca2b84303cf614c617c9d9eaa50138cd21ff`
> CCB-Docs is still a work in progress; the links above are migration targets.
> CCB-Docs 仍在整理中；上方链接为迁移目标。
> Updates to this in-repository body are optional for now, and no comprehensive revision is currently planned. Developers may update it as needed. Some content has not been checked against the current CCB implementation; consult the relevant source code when using or updating it. Documentation may be updated alongside new or changed features. The retained body will serve as a reference for later documentation migration and reorganization, which may rewrite or omit the original text.
> 本仓库正文暂不列入必须更新项，暂不安排全面整理，是否更新由开发者按实际需要决定。部分内容尚未按当前 CCB 实现核实，使用和更新时应检查相关源码。新增或改动功能时，可同步更新相关文档。保留正文将作为后续文档迁移与整理的参考来源，后续整理不保证原文保留。
<!-- CCB-DOC-MOVED-END -->
# TILESETS

<!-- START doctoc generated TOC please keep comment here to allow auto update -->
<!-- DON'T EDIT THIS SECTION, INSTEAD RE-RUN doctoc TO UPDATE -->
*Contents*

- [Terminology](#terminology)
      - [Tileset](#tileset)
      - [Sprite](#sprite)
      - [Root name](#root-name)
      - [Tile](#tile)
      - [Tilesheet](#tilesheet)
      - [`tile_config.json` file](#tile_configjson-file)
      - [`tileset.txt` file](#tilesettxt-file)
      - [Tile entry](#tile-entry)
      - [Compositing Tileset](#compositing-tileset)
      - [`compose.py` script](#composepy-script)
      - [Tilesheet directory](#tilesheet-directory)
      - [`tile_info.json` file](#tile_infojson-file)
- [JSON Schema](#json-schema)
  - [Tile entry](#tile-entry-1)
    - [Hardcoded IDs](#hardcoded-ids)
    - [Complex IDs](#complex-ids)
    - [Optional gendered variants](#optional-gendered-variants)
    - [Optional seasonal variants](#optional-seasonal-variants)
    - [Optional transparent variant](#optional-transparent-variant)
    - [Item/Mutation variant sprite variants](#itemmutation-variant-sprite-variants)
    - [Rotations](#rotations)
    - [Random variations](#random-variations)
    - [Multitile](#multitile)
    - [Connecting terrain and furniture - `connect_groups` and `connects_to`](#connecting-terrain-and-furniture---connect_groups-and-connects_to)
    - [Auto-rotating terrain and furniture - `rotates_to`](#auto-rotating-terrain-and-furniture---rotates_to)
      - [Windows and doors](#windows-and-doors)
      - [Unconnected `rotates_to`](#unconnected-rotates_to)
      - [Full `rotates_to` template](#full-rotates_to-template)
    - [Multiple tile entries in the same file](#multiple-tile-entries-in-the-same-file)
    - [Graffitis](#graffitis)
      - [Graffitis for specific texts](#graffitis-for-specific-texts)
  - [`tile_info.json`](#tile_infojson)
  - [Expansion tile entries](#expansion-tile-entries)
  - [layering.json](#layeringjson)
      - [Items](#items)
      - [Fields](#fields)
- [`compose.py`](#composepy)
  - [Usage](#usage)
- [pyvips](#pyvips)
  - [Windows](#windows)
    - [Python and pyvips](#python-and-pyvips)
    - [libvips](#libvips)
    - [Launching scripts](#launching-scripts)
  - [Linux](#linux)
  - [MacOS](#macos)
- [Including tilesets with the distribution](#including-tilesets-with-the-distribution)
- [Legacy tilesets](#legacy-tilesets)
  - [tilesheets](#tilesheets)
  - [`tile_config`](#tile_config)
  - [decompose.py](#decomposepy)

<!-- END doctoc generated TOC please keep comment here to allow auto update -->

>[!NOTE]
>If you are looking for specific tileset information or style guides, try the tileset repository:
> - [Main page](https://github.com/I-am-Erk/CDDA-Tilesets)
> - [Tilesets documentation](https://github.com/I-am-Erk/CDDA-Tilesets/tree/master/doc)
> - [Rendered documentation](https://i-am-erk.github.io/CDDA-Tilesets/)

## Terminology

##### Tileset
A package of images for the game.

##### Sprite
A single image that represents either an individual game entity or a common background

##### Root name
File name without an extension.

##### Tile
A unit square in the game world with certain coordinates, where entities can exist and on which sprites are drawn. Sometimes used (incorrectly) in place of "sprite".

##### Tilesheet
A collection of sprites with identical sizes and offsets composited into one image file that the game will read.

##### `tile_config.json` file
Machine-readable description mapping the contents of tilesheets to game entities.

##### `tileset.txt` file
A collection of tileset metadata.

##### Tile entry
JSON configuration object that describes which sprites are used for which game entities and how.

##### Compositing Tileset
A tileset that is stored as directories of individual sprites and tile entries.

##### `compose.py` script
Converts a compositing tileset into package suitable for the game: a set of tilesheets and the `tile_config.json`.

##### Tilesheet directory
Compositing tileset subdirectory containing sprites and tile entries.

##### `tile_info.json` file

Describes tilesheet directories for `compose.py`

## JSON Schema

### Tile entry
```jsonc
{                                           // The simplest version
    "id": "mon_cat",                        // a game entity ID
    "fg": "mon_cat_black",                  // a sprite root name that will be put on foreground
    "bg": "shadow_bg_1"                     // another sprite root name that will be the background; can be empty for no background
}
```

Sprites can be referenced across tilesheet directories, but they must be stored in a tilesheet directory with their size and offset.

`id` can be an array of multiple game entity IDs sharing the same sprite configuration, like `"id": ["vp_door", "vp_hddoor"]`.  `id` game values that are used as-is include terrain, furniture, items (except corpses), monsters, fields, traps.

#### Hardcoded IDs

The special ID `unknown` provides a sprite that is displayed when an entity has no other sprite. Other hardcoded IDs also exist, and most of them are referenced in [`src/cata_tiles.cpp`](/src/cata_tiles.cpp). A full list of hardcoded IDs _may_ be present in [`tools/json_tools/generate_overlay_ids.py`](/tools/json_tools/generate_overlay_ids.py) stored as `CPP_IDS` but it's updated manually and may lag behind. Other IDs may be found below.

Running trail animations (game.cpp):
`run_nw` Player running towards north-west.
`run_n`
`run_ne`
`run_w`
`run_e`
`run_sw`
`run_s`
`run_se`

Bashing animations (handle_action.cpp):
`bash_complete` Bash results in destruction of target.
`bash_effective` Bash effective but target not yet destroyed.
`bash_ineffective` Bash not effective.

Shadows (cata_tiles.cpp):
`shadow` Drawn when creature present in tiles above.

#### Complex IDs

Special prefixes that are used include:

`overlay_effect_` for effects.

`overlay_mutation_` and `overlay_mutation_active_` for both mutations and bionics.

`overlay_worn_` and `overlay_wielded_` for items being worn or wielded by characters.

`corpse_` for corpses.

`overlay_` for movement modes.

`vp_` for vehicle parts (see also [`symbols` and `standard_symbols` JSON keys](JSON/JSON_INFO.md#symbols-and-variants) that are used as suffixes).  For `grid_scale > 1` sub-tile vehicles, an optional `vp_subtile_` override prefix is also checked before `vp_` (see [Sub-tile Vehicles (1/8-Grid)](#sub-tile-vehicles-18-grid)).

`explosion_` for spell explosion effects.  Multitile is required; only supports "center", "edge" and "corner".

Special suffixes that are used include:

`_intx` for fields with a specific intensity level where x is the intensity level. Intensity counts from 1 and there are usually three levels so: `_int1` `_int2` `_int3`

#### Optional gendered variants

Are defined by adding `_female` or `_male` part to the `overlay_` part of a prefix before other parts: `overlay_female_` or `overlay_male_`, `overlay_female_worn_`, `overlay_male_worn_`.

#### Optional seasonal variants

Are defined by adding `_season_spring`, `_season_summer`, `_season_autumn`, or `_season_winter` suffix to any tile entry `id`. For example `"id": "mon_wolf_season_winter"`.

#### Optional transparent variant

Defined by adding `_transparent` suffix to any tile entry `id`. For example `"id": "t_wall_transparent"`. The transparent version is used to prevent occlusion by high tiles, especially in ISO tilesets.

#### Item/Mutation variant sprite variants

Are defined by adding `_var_variant_id`, where `variant_id` is replaced by the id of the variant you want to sprite.

e.g. for an item with the id `item1`, with variants `orange` and `pear`, to specify a tile for the item, simply use `item1`. For the variants, use `item1_var_orange` and `item1_var_pear`.

#### Rotations

You can add `"rotates": true` to allow sprites to be rotated by the game automatically. Alternatively, `fg` and `bg` can be an array of 2 or 4 pre-rotated variants, like `"fg": ["mon_dog_left", "mon_dog_right"]` or `"bg": ["t_wall_n", "t_wall_e", "t_wall_s", "t_wall_w"]`.

#### Random variations

`fg` and `bg` can also be an array of objects of weighted, randomly chosen options, any of which can also be an array of rotations:
```jsonc
    "fg": [
        { "weight": 50, "sprite": "t_dirt_brown"},       // appears approximately 50 times in 53 tiles
        { "weight": 1, "sprite": "t_dirt_black_specks"}, // appears 1 time in 53 tiles
        { "weight": 1, "sprite": "t_dirt_specks_gray"},
        { "weight": 1, "sprite": "t_patchy_grass"}       // file names are arbitrary, but see `--use-all` option
    ],
```

#### Multitile

`"multitile": true` signifies that there is an `additional_tiles` object (redundant? [probably](https://github.com/CleverRaven/Cataclysm-DDA/issues/46253)) with one or more objects that define sprites for game entities associated with this tile, such as broken versions of an item, or wall connections.  Each object in the array has an `id` field, as above, and an `fg` field, which can be a single [root name](#root-name), an array of root names, or an array of objects as above. `"rotates": true` is implied with it and can be omitted.

#### Connecting terrain and furniture - `connect_groups` and `connects_to`

For terrain or furniture that is intended to auto-connect using multitiles, set the properties `connect_groups` and `connects_to` in the object definition (not in the tileset!) to an appropriate group:

```jsonc
{
    "type": "terrain",
    "id": "t_brick_wall",
    ...
    "connect_groups": "WALL",
    "connects_to": "WALL",
    ...
}
```

For both properties, arrays of multiple groups are possible.

`connect_groups` adds the type to one or more groups, while `connects_to` makes the type connect to the given group(s).

Connections are only set up from types that have a `connects_to` group to types that have the same group in `connect_groups`.

For details, see JSON_INFO.md, sections [`connect_groups`](./JSON/JSON_INFO.md#connect_groups) and [`connects_to`](./JSON/JSON_INFO.md#connects_to).

Wall work out of the box without modifying terrain definitions, as the required group `WALL` is implied by the flags `WALL` and `CONNECT_WITH_WALL` for `connect_groups` as well as `connects_to` (i.e. symmetric relation).

For available connect groups, see [JSON_INFO.md, section Connection groups](./JSON/JSON_INFO.md#connection-groups).

For the full multitile, the 16 sprite variants of this template are required:

<img width="264" src="./img/autotile_ortho_template.svg" />

In JSON, the multitile would be defined like this:

```jsonc
{
    ...
    "multitile": true,
    "additional_tiles": [
        {
            "id": "center",
            "fg": "t_wall_w_center"
        },
        {
            "id": "corner",
            "fg": [
                "t_wall_w_corner_nw", "t_wall_w_corner_sw",
                "t_wall_w_corner_se", "t_wall_w_corner_ne"
            ]
        },
        {
            "id": "t_connection",
            "fg": [
                "t_wall_w_t_connection_n", "t_wall_w_t_connection_w",
                "t_wall_w_t_connection_s", "t_wall_w_t_connection_e"
            ]
        },
        {
            "id": "edge",
            "fg": [ "t_wall_w_edge_ns", "t_wall_w_edge_ew" ]
        },
        {
            "id": "end_piece",
            "fg": [
                "t_wall_w_end_piece_n", "t_wall_w_end_piece_w",
                "t_wall_w_end_piece_s", "t_wall_w_end_piece_e"
            ]
        },
        {
            "id": "unconnected",
            "fg": [
                "t_wall_w_unconnected", "t_wall_w_unconnected"
            ]
        }
    ]
}
```

#### Auto-rotating terrain and furniture - `rotates_to`

Terrain and furniture can auto-rotate depending on other surrounding terrain or furniture using `rotates_to`.
For details, see JSON_INFO.md, sections [`connect_groups`](./JSON/JSON_INFO.md#connect_groups) and [`rotates_to`](./JSON/JSON_INFO.md#rotates_to).
Usage examples for terrain are doors and windows that look differently, seen from inside and outside (e.g. curtain).
An example for furniture are street lights that orient towards the pavement.

The mechanism works like to `connects_to`, and can be combined with it.
It also makes use of the same [Connection group](./JSON/JSON_INFO.md#connection-groups), given by property `connect_groups`.
Currently, however, auto-rotation is implemented only for `edge` and `end_piece` tiles (doors, windows, furniture) and `unconnected` tiles (e.g. street lights).

For the active/rotating type, `rotates_to` specifies a [Connection group](./JSON/JSON_INFO.md#connection-groups) the terrain should rotate towards (or rather, depend on).
For the passive/target type, `connect_groups` is used to add it to a connection group.

Terrain can only use terrain to rotate towards, while furniture can use both, terrain and furniture.

Presumably, either `edge` and `end_piece`, or `unconnected` will be used for a certain type, but rarely both at the same time. Therefore we give an example for windows using `edge` and `end_piece`, and for street lights using `unconnected`.

##### Windows and doors

Windows and doors (and probably other types) can render differently, depending on where inside and outside is.
These elements are normally only represented by `edge` in multitile terms. In case of a wall next to the window not being visible, it will be `end_piece`.
For each of the two basic `edge` and `end_piece` directions (north-south, east-west), 2 or 4 sprite variants are required. Further, one `unconnected` variant is required as fallback.

<img width="200" src="./img/autotile_edge_rotation.svg" />

*(Green stands for `rotates_to` present, e.g. inside)*

The full multitile would be defined like this:

```jsonc
{
  "id": [ "t_window", "t_window_domestic" ],
  "fg": "w_undefined",
  "multitile": true,
  "additional_tiles": [
    {
      "id": "edge",
      "fg": [
        "w_NS_W", "w_EW_S",
        "w_NS_E", "w_EW_N",
        "w_NS_BOTH", "w_EW_BOTH",
        "w_NS_NONE", "w_EW_NONE"
      ]
    },
    {
      "id": "end_piece",
      "fg": [
        "w_NS_W", "w_EW_S",
        "w_NS_E", "w_EW_N",
        "w_NS_BOTH", "w_EW_BOTH",
        "w_NS_NONE", "w_EW_NONE"
      ]
    },
    {
      "id": "unconnected",
      "fg": [
        "w_undefined",
        "w_undefined"
      ]
    }
  ]
}
```

> Note that the same sprites are used here for `edge` and `end_piece`.

The order of sprites ensures that the multitile also works with only the first 4 instead of all 8 sprites. It also makes it compatible with tilesets that don't use the `rotates_to` feature.

##### Unconnected `rotates_to`

For unconnected tiles, `rotates_to` requires either 4 or 16 sprites.
To create these sprites, the normal multitile template can be used with `slice_multitile.py`.
The generated JSON needs to be re-arranged like this (names as generated by the script):

```jsonc
{
  "id": "f_street_light",
  "fg": "f_street_light_unconnected",
  "multitile": true,
  "additional_tiles": [
    {
      "id": "unconnected",
      "fg": [
        "f_street_light_end_piece_n",
        "f_street_light_end_piece_e",
        "f_street_light_end_piece_s",
        "f_street_light_end_piece_w",
        "f_street_light_corner_ne",
        "f_street_light_corner_se",
        "f_street_light_corner_sw",
        "f_street_light_corner_nw",
        "f_street_light_t_connection_n",
        "f_street_light_t_connection_e",
        "f_street_light_t_connection_s",
        "f_street_light_t_connection_w",
        "f_street_light_center",
        "f_street_light_edge_ew",
        "f_street_light_edge_ns",
        "f_street_light_unconnected"
      ]
    }
  ]
}
```

A minimal version using only the 4 cardinal directions can be achieved with only 4 sprites:

```jsonc
{
  ...
  "additional_tiles": [
    {
      "id": "unconnected",
      "fg": [
        "f_street_light_end_piece_n",
        "f_street_light_end_piece_e",
        "f_street_light_end_piece_s",
        "f_street_light_end_piece_w"
      ]
    }
  ]
}
```

> Note: When drawing using the template, keep in mind that neighbours to rotate towards are where connections are.
> The directions at the end of each generated file name are ***not*** the directions to rotate to!
> Rather, they are the opposite.

##### Full `rotates_to` template

For terrain and furniture that connects as well as rotates, `slice_multitile.py` can be used on a 5x5 autotile template like this:

<img width="352" src="./img/autotile_full_rotation.svg" />

As for normal autotiles, the script also generates the requires JSON file. See there for the order of rotated elements.

#### Multiple tile entries in the same file

Each JSON file can have either a single object or an array of one or more objects:
```jsonc
[
    { "id": "mon_zombie", "fg": "mon_zombie", "bg": "mon_zombie_bg" },
    { "id": "corpse_mon_zombie", "fg": "mon_zombie_corpse", "bg": "mon_zombie_bg" },
    { "id": "overlay_wielded_corpse_mon_zombie", "fg": "wielded_mon_zombie_corpse" }
]
```

#### Graffitis

For graffitis, rotation can be used to distinguish between wall and floor drawings:

```jsonc
{
  "id": "graffiti",
  "fg": [ "graffiti_wall", "graffiti_floor" ],
}
```

Weighted variations are also possible, and can be combined with rotation:

```jsonc
{
  "id": "graffiti",
  "fg": [
    { "weight": 1, "sprite": [ "graffiti_01_wall", "graffiti_01_floor" ] },
    { "weight": 1, "sprite": [ "graffiti_02_wall", "graffiti_02_floor" ] },
  ],
}
```

Variant selection is based on the graffiti's text, so the same text will always result in the same variant shown.

##### Graffitis for specific texts

It is possible to create graffitis for specifix texts.

The game looks up graffiti sprites by the pattern `graffiti_THE_GRAFFITI_TEXT`. If no such sprite is found, `graffiti` is used.

To create the sprite id, the graffiti's text is:
* truncated to 32 characters
* converted to capital letters
* all punctuation is removed
* special characters are removed
* spaces are replaced by underscores

So, e.g. all these texts would result in lookup for `graffiti_NO_FUTURE`: "no future", "No Future!!!", "no_future".
"Escape Pods & Vehicle Bay" becomes `graffiti_ESCAPE_PODS__VEHICLE_BAY`

### `tile_info.json`
```jsonc
[
  {                         // default sprite size
    "width": 32,
    "height": 32,
    "pixelscale": 1         //  Optional. Sets a multiplier for resizing a tileset. Defaults to 1.
  }, {
    "tiles.png": {}         // Each tilesheet directory must have a corresponding object
  }, {                      // with a single key, which will become the tilesheet output filename.
    "expan.png": {}         // Empty object means the default sprite size and no offsets.
  }, {
    "tree.png": {
      "sprite_width": 64,   // Overriding values example
      "sprite_height": 80,
      "sprite_offset_x": -16,
      "sprite_offset_y": -48,
      "pixelscale": 2,      // Optional. Sets a multiplier for resizing tiles. Multiplied/on top of by tileset pixelscale. Defaults to 1.
      "sprites_across": 4   // Change the sheet width, default is 16. Reducing empty space in the end helps a bit with CDDA memory consumption
    }
  }, {
    "fillerhoder.png": {    // Unknown keys like `source` will be ignored by `compose.py` and can be used as comments.
      "source": "https://github.com/CleverRaven/Cataclysm-DDA/tree/b2d1f9f6cf6fae9c5076d29f9779e0ca6c03c222/gfx/HoderTileset",
      "filler": true,
      "exclude": [          // all subdirectories of this sheet directory mentioned here will not be visited
        "dir_that_will_be_ignored",
        "subdir/with/any/depth"
      ]
    }
  }, {
    "fallback.png": {
      "fallback": true
    }
  }
]
```

Tilesheet directory names are expected to use the following format: `pngs_{tilesheet_root_name}_{sprite_width}x{sprite_height}` - such as `pngs_tiles_32x32`, `pngs_expan_32x32`, `pngs_tree_64x80`, etc. To improve performance, keep the number of tilesheets to a minimum.

`"filler": true` means the tilesheet is a filler; tile entries within it will be used only if IDs in them were not mentioned in any preceding tile entry.  Sprites within a filler directory will be ignored if another one with the same name was already encountered.  A filler tilesheet is useful when upgrading the art in a tileset: old, low-quality art can be placed on filler tilesheet and will be automatically replaced as better images are added to the non-filler tilesheets.

`"fallback": true` means the tilesheet is a fallback; it will be treated as a source of fallback ASCII character sprites.  `compose.py` will also append the fallback tilesheet to the end of the tileset, and will add a "fallback.png" to `tile_config.json` if there is no `fallback` entry in `tile_info.json`.

### Expansion tile entries

A tilesheet can be an expansion from a mod.  Each expansion tilesheet is a single `id` value, where the `"rotates": false"`, and `"fg": 0` keys are set.  Expansion tile entry JSONs are the only tile entry JSONs that may use an integer value for `fg`, and that value must be 0.  Expansion tile entry JSONs must be located at the top layer of each tilesheet directory.

### layering.json

An optional file called `layering.json` can be provided. This file defines "layer contexts" (referred to in JSON as "layer variants"), or entries for drawing items/fields differently based on furniture/terrain they're placed on. A default `layering.json` is provided with the repository.

```jsonc
{
"variants": [
  {
    "context": "f_desk",
    "item_variants": [
      {
        "item": "laptop",
        "sprite": [{"id": "desk_laptop", "weight": 1}],
        "layer": 90,
        "offset_x": 16,
        "offset_y": -48
      },
      {
        "item": "pen",
        "sprite": [{"id": "desk_pen_1", "weight": 2}, {"id": "desk_pen_2", "weight": 2}],
        "layer": 100
      }
    ],
    "field_variants": [
      {
        "field": "fd_fire",
        "sprite": [{"id": "desk_fd_fire", "weight": 1}],
        "offset_x": 16,
        "offset_y": -48
      }
    ]
  }
]
}
```

In this example, we provide the context tile `f_desk` and multiple items that will display differently while placed on it -- a pen using `desk_pen_1` or `desk_pen_2`, and a laptop using `desk_laptop`. `fd_fire`, a field, will use the sprite `desk_fd_fire` on `f_desk`.

`"context": "f_desk"` the furniture or terrain that this should apply to. `"context"` can also be exactly one JSON flag placed in an array, which will display the given sprite for any furniture/terrain that has that flag. 

`"append_variants"`: an additional suffix automatically appended to sprite names from the item name, e.g. "_postup" for sprites of items posted on walls. The suffix must begin with an underscore '\_'. The expected sprite name format (see Hardcoded IDs above for sprite name formats) for using `"append_variants"` is:

"item name" + "append_variants"

Example: `american_flag_hoisted` or `national_flag_var_indian_flag_postup`

Example usage of flag `context` and `append_variants`:
```jsonc
{
  "variants": [
    {
      "context": [ "WALL" ],
	  "append_variants": "_postup",
      "item_variants": [
        { "item": "american_flag", "layer": 90,
```
##### Items

`"item_variants":` the definitions for what items will have contextual sprites. Note: has nothing to do with item variants, this is really item_(layer)_variants.

`"item": "laptop"` the item id. (only supported in item_variants)

`"layer": 100` this defines the order the sprites will draw in. 1 drawing first 100 drawing last (so 100 ends up on top). This only works for items, Fields are instead drawn in the order they are stacked on the tile.

`"sprite": [{"id": "desk_pen_1", "weight": 2}, {"id": "desk_pen_2", "weight": 2}]` an array of the possible sprites that can display. Multiple sprites can be provided with specific weights and will be selected at random for each item. If not provided, defaults to item name.

`"offset_x": 16`, `"offset_y": -48` optional sprite offset. Defaults to 0 if not provided.

##### Fields

`"field_variants":` the definitions for what fields will have a variant sprite.

`"field": "fd_fire"` the field id. (only supported in field_variants)

`"sprite": [{"id": "desk_fd_fire", "weight": 1}]` an array of the possible sprites that can display. Multiple sprites can be provided with specific weights and will be selected at random based on map position.

`"offset_x": 16`, `"offset_y": -48` optional sprite offset. Defaults to 0 if not provided.

## `compose.py`

[`tools/gfx_tools/compose.py`](/tools/gfx_tools/compose.py)

### Usage

`compose.py [-h] [--use-all] [--obsolete-fillers] [--palette] [--palette-copies] source_dir [output_dir]`

`source_dir` - the compositing tileset directory.

`output_dir` will be set to the `source_dir` unless provided separately. Expected to have `tileset.txt` and `fallback.png`.

`--use-all`: instead of warning about unused sprites, will treat their [root name](#root-name) as the `id` value to use them as `fg` for. In other words, just naming your sprite `overlay_wielded_spear_survivor.png` will imply this tile entry **unless** any tile entry already references `overlay_wielded_spear_survivor` in a `fg` or `bg` value:
```jsonc
{
    "id": "overlay_wielded_spear_survivor",
    "fg": "overlay_wielded_spear_survivor"
}
```

`--obsolete-fillers`: print which fillers were skipped and are thus ready to be removed.

`--palette`: Quantize all tilesheets to 8bpp colormaps. May severely reduce quality as there is only 256 possible colors but reduces file size.

`--palette-copies`: Output copies of tilesheet files quantized to 8bpp palette with `.png8` extension. Intended for external detection if conversion was lossless.

Requires `pyvips` module, see below.

## pyvips

### Windows

#### Python and pyvips
 * Install Python with the latest **installer** https://www.python.org/downloads/windows/ (do not uncheck setting up the `py` shortcut unless you know what you are doing, check 'add Python to PATH'.)

Installation of pyvips can be skipped if you are planning to use `updtset.cmd` - see below. Otherwise:
 * Open Console (Window key + `R` key, type `cmd` and hit `Enter`)
 * Install pyvips with these commands:
```
py -m pip install --upgrade pip
py -m pip install --user pyvips
```

#### libvips
 * Extract the latest libvips distribution to a folder (get the `vips-dev-w64-web-#.#.#.zip` NOT the `vips-dev-w64-all-#.#.#.zip`) https://libvips.github.io/libvips/install.html
 * Press start menu and search for "`environment variables`".
 * Alternatively go to `Control Panel > System > Advanced System Settings > Environment Variables`
 * In the `User variables` section, select `Path` and click `Edit`.
 * Select an empty line and press `New`
 * Copy and paste the path to the extracted `vips-dev-#.##\bin` folder, it should look something like `C:\Users\username\Downloads\vips-dev-8.10\bin`
 * If you have the Console open, close it so the changes take effect.

#### Launching scripts
Navigate on Console to a directory with the script you want to launch.
Prefix the script filename with `py `, like this: `py compose.py --use-all --obsolete-fillers pathToYourTileset pathToYourOutputFolder`
Alternatively you can copy `updtset.cmd` from `CDDA-Tilesets\tools` to your Desktop, right click on it, select `Edit`, change four variables on the top part. Then you can just doubleclick on it and get Tileset updated.

It is recommended to bind a key to the `update tileset` action, so you do not need to restart the game after composing the tileset. E.g. `F12` is usually unused.

### Linux
_TODO, please ask if you need it or send suggestions if you want to help_

### MacOS
_TODO, please ask if you need it or send suggestions if you want to help_


## Including tilesets with the distribution

In order to be included in the distribution of the game, a tileset must meet the following criteria:

- Licensing: ALL ART must be distributed under a CC-BY-SA 3.0 license or compatible.  Any exceptions cannot be tolerated.  If an art item's license is unclear it cannot be included.
- Crediting: Appropriate crediting as requested by artists must be met.  You probably don't need to be told this, adding a credits.txt costs you nothing.
- Maintenance: A tileset must have had at least one PR updating its art since the previous stable release to be included in subsequent stable releases.  While a formal maintainer isn't required for a tileset, it's much more likely that sets will not be marked obsolete if they have someone to speak up for them.
- Imagery: in general we do not have rules about imagery and content in tilesets, but we may request changes or refuse admission if a set includes overt hate imagery (swastikas for example).


## Legacy tilesets

Prior to October 2019, when `compose.py` was made, sprite indices in `tile_config.json` had to be calculated by hand. Following is a description for them.

### tilesheets
Each tilesheet contains 1 or more sprites with the same width and height.  Each tilesheet contains one or more rows of exactly 16 sprites.  Sprite index 0 is special and the first sprite of the first tilesheet in a tileset should be blank.  Indices run sequentially through each sheet and continue incrementing for each new sheet without resetting, so index 32 is the first sprite in the third row of the first sheet.  If the first sheet has 320 sprites in it, index 352 would be the first sprite of the third row of the second sheet.

### `tile_config`
Each legacy tileset has a `tile_config.json` describing how to map the contents of a sprite sheet to various tile identifiers, different orientations, etc. The ordering of the overlays used for displaying mutations can be controlled as well. The ordering can be used to override the default ordering provided in `mutation_ordering.json`. Example:

```jsonc
  {                                             // whole file is a single object
    "tile_info": [                              // tile_info is mandatory
      {
        "height": 32,
        "width": 32,
        "iso" : true,                             //  Optional. Indicates an isometric tileset. Defaults to false.
        "pixelscale" : 2                          //  Optional. Sets a multiplier for resizing a tileset. Defaults to 1.
      }
    ],
    "tiles-new": [                              // tiles-new is an array of sprite sheets
      {                                           //   alternately, just one "tiles" array
        "file": "tiles.png",                      // file containing sprites in a grid
        "tiles": [                                // array with one entry per tile
          {
            "id": "10mm",                         // ID is how the game maps things to sprites
            "fg": 1,                              //   lack of prefix mostly indicates items
            "bg": 632,                            // fg and bg can be sprite indexes in the image
            "rotates": false
          },
          {
            "id": "t_wall",                       // "t_" indicates terrain
            "fg": [2918, 2919, 2918, 2919],       // 2 or 4 sprite numbers indicates pre-rotated
            "bg": 633,
            "rotates": true,
            "multitile": true,
            "additional_tiles": [                 // connected/combined versions of sprite
              {                                   //   or variations, see below
                "id": "center",
                "fg": [2919, 2918, 2919, 2918]
              },
              {
                "id": "corner",
                "fg": [2924, 2922, 2922, 2923]
              },
              {
                "id": "end_piece",
                "fg": [2918, 2919, 2918, 2919]
              },
              {
                "id": "t_connection",
                "fg": [2919, 2918, 2919, 2918]
              },
              {
                "id": "unconnected",
                "fg": 2235
              }
            ]
          },
          {
            "id": "vp_atomic_lamp",               // "vp_" vehicle part
            "fg": 3019,
            "bg": 632,
            "rotates": false,
            "multitile": true,
            "additional_tiles": [
              {
                "id": "broken",                   // variant sprite
                "fg": 3021
              }
            ]
          },
          {
            "id": "t_dirt",
            "rotates": false,
            "fg": [
              { "weight":50, "sprite":640},       // weighted random variants
              { "weight":1, "sprite":3620},
              { "weight":1, "sprite":3621},
              { "weight":1, "sprite":3622}
            ]
          },
          {
            "id": [
              "overlay_mutation_GOURMAND",        // character overlay for mutation
              "overlay_mutation_male_GOURMAND",   // overlay for specified gender
              "overlay_mutation_active_GOURMAND"  // overlay for activated mutation
            ],
            "fg": 4040
          }
        ]
      },
      {                                           // second entry in tiles-new
        "file": "moretiles.png",                  // another sprite sheet
        "tiles": [
          {
            "id": ["xxx","yyy"],                  // define two ids at once
            "fg": 1,
            "bg": 234
          }
        ]
      }d
    ],
    "overlay_ordering": [
      {
        "id" : "WINGS_BAT",                         // mutation name, in a string or array of strings
        "order" : 1000                              // range from 0 - 9999, 9999 being the topmost layer
      },
      {
        "id" : [ "PLANTSKIN", "BARK" ],             // mutation name, in a string or array of strings
        "order" : 3500                              // order is applied to all items in the array
      },
      {
        "id" : "bio_armor_torso",                   // Overlay order of bionics is controlled in the same way
        "order" : 500
      }
    ]
  }
```

### Sub-tile Vehicles (1/8-Grid)

Vehicles with `"grid_scale": 8` place parts in 1/8-tile local units (a full world tile is `8 x 8` units) and render every part with continuous rigid-body rotation and sub-tile offsets.

#### 1. Sprite Lookup Priority
When rendering a part `<id>` with variant `<variant>` on a sub-tile vehicle, 2D tilesets check IDs in this order:
1. Dedicated sub-tile override for the current part:
   `vp_subtile_<id>_<variant>` -> right-to-left `_` variant truncation -> `vp_subtile_<id>`
2. Standard vehicle-part artwork for the current part:
   `vp_<id>_<variant>` -> right-to-left `_` variant truncation -> `vp_<id>`
3. Repeat steps 1 and 2 along the part's `looks_like` chain, preserving the variant. If no vehicle-part entry exists, the standard lookup can still use bare `looks_like` IDs and furniture artwork.
4. For `open` and `broken`, search the same chain for an entry with the requested state in `additional_tiles` (`"multitile": true`). A closed-only override does not hide inherited state artwork. If no `open` artwork exists, omit the open panel instead of drawing its closed appearance. Broken parts without state artwork keep the normal fallback.

Use `vp_subtile_<id>` when you want to keep classic `1x1` (`vp_<id>`) artwork unchanged while providing dedicated sub-tile sprites. Parts flagged `VEHICLE_SHELL` (e.g. `shell_sedan`, `shell_commercial`) are skipped unless the tileset explicitly defines `vp_subtile_<id>` or `vp_<id>` without relying on `looks_like`.

#### 2. Canonical Orientation & Layer Rotation
* All vehicle-part sprites at index `0` (and single-sprite entries) must be drawn facing **North (`0°` / Up)** in top-down 2D tilesets: local vehicle `+x` (front) points Up, local `+y` (right side) points Right.
* Multi-sprite rotation arrays follow `[N, E, S, W]` (4 sprites) or `[N/S, E/W]` (2 sprites). During rendering, the engine selects the nearest cardinal sprite and rotates it by the residual continuous angle (`exact_angle_deg`).
* Both `fg` and single-sprite `bg` layers rotate with the vehicle chassis on sub-tile vehicles, so any `bg` pad/underlay must match the North-up silhouette of `fg` (oversized `1x1` square `bg` fills will poke out underneath angled seats or consoles).

#### 3. Footprint Scaling & `"subtile_scale"`
Each part has a `sub_size` `[length, width]` in 1/8-tile units (resolved at runtime via `vehicle::effective_sub_size`, clamping non-boardable perimeter walls on `[6, 1]`/`[1, 6]` `frame_narrow` sills to `2` sub-units thick). The renderer positions each sprite at `world_offset - precalc` around its sub-tile pivot (`offset_x * tile_width`, `offset_y * tile_height`).

By default, legacy `1x1` sprites (`"subtile_scale": true`) are automatically scaled around their pivot using `effective_sub_size`:
* `dim >= 6`: `clamp(dim / 6.0, 0.95, 1.5)`
* `dim == 5`: `0.85`
* `dim <= 4`: `clamp(dim / 6.5, 0.35, 0.85)` (parts at `engine_block` are capped at `0.72`)
* For 2/4-sprite pre-rotated arrays, E/W indices automatically swap `scale_x` and `scale_y`.

If your tileset already draws a sprite pre-proportioned inside its tile canvas for 1/8-grid vehicles (e.g. a narrow door `vp_door_subtile`, narrow sill `vp_frame_narrow`, or custom `vp_subtile_*` sprite), set `"subtile_scale": false` on that tile entry (and/or its `additional_tiles`) so the engine keeps `1:1` sprite proportions while still applying exact sub-tile position, continuous rotation, z-ordering, and paint tinting:
```jsonc
{
  "id": "vp_subtile_seat",
  "fg": "subtile_seat_north",
  "rotates": true,
  "subtile_scale": false
}
```

#### 4. Z-Order, Occlusion & Tinting
* Parts with `location->z_order < 0` (`on_ground`, etc.) are skipped on the vehicle sprite pass.
* Parts render in ascending `(vehicle_z_order, screen_y)` order. The default is ten times the existing location layer, plus a small semantic offset: cargo, seats and other interior parts `+0`, engine hoods/front trunks `+1`, obstacle doors `+2`, quarterpanels/solid boards/windows `+3`, lights `+4`. Lights use at least the `center` location layer before adding their offset. With the stock locations, these are `70`, `71`, `72`, `73`, and `74`; structural frames remain `50` and wheels `60`. This makes both rear quarterpanels cover the luggage well and trunk door, headlights cover hoods, and side doors cover seats independently of the vehicle heading.
* A vehicle sprite entry can set the optional integer `"vehicle_z_order"` to replace that default. Higher values draw later. It applies to the resolved sprite, including dedicated `vp_subtile_*` IDs, standard `vp_*` IDs, variants, and `looks_like` fallback artwork. An `additional_tiles` state inherits its parent value unless it supplies its own. Sorting resolves this metadata from the active tileset for both live and remembered vehicles; the override is not stored in the save.
* Within each effective layer, all `bg` pads draw before any `fg` sprites. Existing `fg`/`bg`, `height_3d`, sprite offsets, scaling, and character `overlay_ordering` keep their existing meanings. Roofs still use their separate pass above occupants; changing a sprite's order does not change roof visibility or gameplay collision.
* Engine blocks and alternators remain hidden beneath non-openable body boards at their mount. A closed, working engine hood also hides engines, alternators, batteries, tanks, reactors, security devices, and cargo whose mount centers fall inside its footprint on the same deck. Opening or breaking the hood exposes those components.
* **Trunk lids & Engine hoods (`door_trunk`, `hddoor_trunk`, `hatchback_trunk`, `hood`, `hdhood`, `xlhood`)**:
  * **Trunk lids** already exist in vanilla (`vp_door_trunk`, `vp_hddoor_trunk`, `vp_hatchback_trunk`) and support `"multitile": true` with an `"open"` sub-tile in `additional_tiles`.
  * **Engine hoods** (`vp_hood`, `vp_hdhood`, `vp_xlhood`, or sub-tile overrides `vp_subtile_hood` / `vp_subtile_hdhood` / `vp_subtile_xlhood`, with variant lookup e.g. `_horizontal_front` / `_cover`) fall back via `looks_like` (`halfboard` / `hdhalfboard` / `xlhalfboard`) when closed. When opened (`open`), if a tileset defines an `"open"` sub-tile on `vp_subtile_<id>` or `vp_<id>`, that open-hood sprite renders over the exposed `engine_block` and `ALTERNATOR`; otherwise the closed fallback sprite is omitted while open so the engine compartment underneath is cleanly visible.
* Parts with `z_order >= on_roof` (such as roofs and roof-mounted racks/rotors) are hidden when the player is boarded inside the vehicle.
* `default_tint_color` and instance vehicle paint tint are applied automatically when `VEHICLE_PART_COLOR` is enabled.

For example, a tileset can define `vp_subtile_halfboard` / `vp_halfboard` at
`"vehicle_z_order": 73`, `vp_subtile_door_subtile` / `vp_door_subtile` at `72`,
and `vp_subtile_headlight` / `vp_headlight` at `74`. Their directional variants
and `open`/`broken` states use the same lookup rules as the artwork. These
values are defaults, not enforced limits: a pack may supply another integer
to match its own sprite composition.

#### Engine Hood Artwork

| Part ID | Dedicated sub-tile ID | Standard ID | Closed fallback | Base footprint `[length, width]` |
| --- | --- | --- | --- | --- |
| `hood` | `vp_subtile_hood` | `vp_hood` | `halfboard` | `[5, 5]` |
| `hdhood` | `vp_subtile_hdhood` | `vp_hdhood` | `hdhalfboard` | `[5, 5]` |
| `xlhood` | `vp_subtile_xlhood` | `vp_xlhood` | `xlhalfboard` | `[4, 4]` |

Hoods inherit the corresponding quarterpanel's footprint, mounting requirements, `OBSTACLE` and `HALF_BOARD` flags, variants, and closed `looks_like` artwork. They use the same footprint orientation, narrow-sill thickness adjustment, and sprite scaling described above. Draw them as quarterpanel-sized pieces at their own mounting pivots, rather than one enlarged sprite spanning the whole engine bay. Front-engine road vehicle templates replace the old front quarterpanels with matching hood panels, preserving their coordinates and variants. Connected hood panels in the same transverse mounting row open and close together through one vehicle-examine action. The underlying quarterpanel barrier remains in place when the cover is raised: it blocks movement and provides the same low-posture sight coverage as the quarterpanel, while the exposed engine-bay components become visible.

Provide the closed appearance in the main tile entry and the `open` and `broken` appearances in `additional_tiles`. For example, a compositing tileset can define the following entry.

```jsonc
{
  "id": "vp_subtile_hood",
  "fg": "hood_closed_north",
  "rotates": true,
  "multitile": true,
  "subtile_scale": true,
  "additional_tiles": [
    { "id": "open", "fg": "hood_open_north", "subtile_scale": true },
    { "id": "broken", "fg": "hood_broken_north", "subtile_scale": true }
  ]
}
```

Variant IDs such as `vp_subtile_hood_horizontal_front` and `vp_hood_cover` follow the same rules. For an open or broken hood, the renderer searches variant entries, progressively shorter variant names, and the base entry for that state. It searches the dedicated sub-tile family first, followed by the standard family, then repeats along the part's `looks_like` chain. An open hood with no `open` artwork in that chain exposes the engine bay with the cover omitted. A broken hood can use the existing damaged fallback artwork.

Keep the open sprite's center at the mounting pivot. Its visible lid can extend toward the hinge through transparent canvas padding, while the bay area stays transparent so the exposed components remain visible. Both states receive the part's paint tint and continuous chassis rotation. Body palettes match `hood`, `frunk`, and `shell_` IDs. Manual area painting colors eligible parts individually and spends paint per part. Parts flagged `NO_PAINT` retain their own colors.

#### Front Trunk Artwork

Front trunks combine the cargo compartment and its lid in one installable part. They reuse hood footprints, variants, orientation, sill adjustment, grouped opening, and continuous rotation. Their cargo and locks use the existing trunk machinery. Closing an intact lid suppresses its cargo highlight; the lid itself stays visible.

| Part ID | Dedicated sub-tile ID | Standard ID | `looks_like` | Base footprint `[length, width]` | Capacity per part |
| --- | --- | --- | --- | --- | --- |
| `frunk` | `vp_subtile_frunk` | `vp_frunk` | `hood` | `[5, 5]` | 75 L |
| `hdfrunk` | `vp_subtile_hdfrunk` | `vp_hdfrunk` | `hdhood` | `[5, 5]` | 75 L |
| `xlfrunk` | `vp_subtile_xlfrunk` | `vp_xlfrunk` | `xlhood` | `[4, 4]` | 50 L |

Use the hood example above with `"id": "vp_subtile_frunk"` (or the other IDs) and front-luggage-lid artwork. Define `open` and `broken` in `additional_tiles`; variant IDs such as `vp_subtile_xlfrunk_cover_left` work too. Closed artwork falls back to the matching hood. Open/broken states also fall back through the hood's artwork chain, so a tileset can add front trunk graphics independently without duplicating all hood sprites. Keep raised lids centered on their own hinges and leave the exposed luggage well transparent. These entries receive body paint and are captured with their state and geometry in map memory.

#### Fitted Windshield and Tailgate Artwork

The following part IDs provide 5/8- and 7/8-tile panel widths. Each has dedicated `vp_subtile_<part_id>` and standard `vp_<part_id>` hooks, with the variant and state lookup described above. Existing packs can reuse the original family's artwork through `looks_like`; new artwork is optional.

| Part IDs | `looks_like` family | Footprints `[length, width]` |
| --- | --- | --- |
| `windshield_5`, `windshield_7` | `windshield` | `[2, 5]`, `[2, 7]` |
| `reinforced_windshield_5`, `reinforced_windshield_7` | `reinforced_windshield` | `[2, 5]`, `[2, 7]` |
| `door_trunk_5`, `door_trunk_7` | `door_trunk` | `[3, 5]`, `[3, 7]` |
| `hddoor_trunk_5`, `hddoor_trunk_7` | `hddoor_trunk` | `[3, 5]`, `[3, 7]` |
| `hatchback_trunk_5`, `hatchback_trunk_7` | `hatchback_trunk` | `[4, 5]`, `[4, 7]` |
| `door_shutter_5`, `door_shutter_7` | `door_shutter` | `[2, 5]`, `[2, 7]` |
| `door_trunk_glass_5`, `door_trunk_glass_7` | `door_trunk_glass` | `[3, 5]`, `[3, 7]` |
| `hddoor_trunk_glass_5`, `hddoor_trunk_glass_7` | `hddoor_trunk_glass` | `[3, 5]`, `[3, 7]` |

For example, `door_trunk_7` can use `vp_subtile_door_trunk_7_horizontal_front` or `vp_door_trunk_7_horizontal_front`. Without either override, it can reuse `vp_subtile_door_trunk_horizontal_front` or `vp_door_trunk_horizontal_front`, progressively shorter variants, and the base family entries. Glazed tailgates first try their own glazed family before its inherited hatchback artwork.

```jsonc
{
  "id": "vp_subtile_door_trunk_7",
  "fg": "wide_tailgate_closed_north",
  "rotates": true,
  "multitile": true,
  "subtile_scale": true,
  "additional_tiles": [
    { "id": "open", "fg": "wide_tailgate_open_north" },
    { "id": "broken", "fg": "wide_tailgate_broken_north" }
  ]
}
```

Tailgates and shutters use `open` and `broken`; windshields use `broken`. Keep directional variants such as `cover_left`, `cover_right`, `horizontal_front` and `horizontal_rear` consistent with the original family. Use North-up art around each panel's own mounting pivot. Leave the open luggage well transparent, and set `subtile_scale: false` on artwork already proportioned for its footprint. Automatic scaling otherwise uses the fitted part's effective dimensions, even when borrowing an original family's sprite.

The fitted parts retain the existing rotation, background/foreground passes, roof visibility, paint tinting and semantic layer offsets. `vehicle_z_order` and `subtile_scale` come from the selected artwork and state, including inherited artwork, in both live rendering and map memory. These texture hooks do not change saved vehicle mounts or collision geometry.

#### Body Shell Artwork

Body shells already expose dedicated `vp_subtile_<part_id>` and standard `vp_<part_id>` hooks. The dedicated family takes priority. Shells render only when one of these IDs is explicitly present; their inherited `looks_like: roof` does not draw a generic roof over the cabin. The same renderer is used for visible vehicles and their map-memory snapshots.

| Part ID | Dedicated ID | Standard ID | Base footprint `[length, width]` |
| --- | --- | --- | --- |
| `shell_motorcycle_fairing` | `vp_subtile_shell_motorcycle_fairing` | `vp_shell_motorcycle_fairing` | `[14, 5]` |
| `shell_micro` | `vp_subtile_shell_micro` | `vp_shell_micro` | `[22, 12]` |
| `shell_compact` | `vp_subtile_shell_compact` | `vp_shell_compact` | `[30, 13]` |
| `shell_sedan` | `vp_subtile_shell_sedan` | `vp_shell_sedan` | `[36, 15]` |
| `shell_aerodynamic` | `vp_subtile_shell_aerodynamic` | `vp_shell_aerodynamic` | `[36, 15]` |
| `shell_suv` | `vp_subtile_shell_suv` | `vp_shell_suv` | `[40, 16]` |
| `shell_commercial` | `vp_subtile_shell_commercial` | `vp_shell_commercial` | `[48, 18]` |
| `shell_long_body` | `vp_subtile_shell_long_body` | `vp_shell_long_body` | `[72, 19]` |
| `shell_armored_hull` | `vp_subtile_shell_armored_hull` | `vp_shell_armored_hull` | `[46, 18]` |

Draw shell artwork North-up around the shell's mounting pivot. Use transparent cabin/window openings to preserve the visibility of occupants, seats, and the independently rendered hood panels. A shell is an outer-body overlay; keep engine-bay lid artwork in the hood entries so opening a hood can reveal the components underneath. For a shell pre-drawn to its full vehicle dimensions, set `"subtile_scale": false`; otherwise it uses the ordinary per-axis scaling and its `1.5` cap. Shells receive the normal continuous vehicle rotation and body paint tint. Define damaged artwork with the usual `broken` entry in `additional_tiles`.

```jsonc
{
  "id": "vp_subtile_shell_sedan",
  "fg": "sedan_shell_north",
  "rotates": true,
  "multitile": true,
  "subtile_scale": false,
  "additional_tiles": [
    { "id": "broken", "fg": "sedan_shell_broken_north", "subtile_scale": false }
  ]
}
```

### decompose.py

[`tools/gfx_tools/decompose.py`](/tools/gfx_tools/decompose.py)

This is a Python script that will convert a legacy tileset into a compositing tileset.  It reads the `tile_config.json` and assigns semi-arbitrary file names to each sprite index.  Then it changes all sprite index references to file names, breaks up `tile_config.json` into many small tile entry JSON files with arbitrary file names, and writes each sprite into a separate file.

It requires the `pyvips` module to perform the image processing.

It takes a single mandatory argument, which is the path to the tileset directory.  For example:
`python3 tools/gfx_tools/decompose.py gfx/ChestHole16Tileset` will convert the legacy ChestHole16 tileset to a compositing tileset.

decompose.py creates a sufficient directory hierarchy and file names for a tileset to be compositing, but it is machine-generated and will be badly organized.  New compositing tilesets should use more sensible file names and a better organization.

It shouldn't be necessary to run decompose.py very often.  Legacy tilesets should only need to be converted to composite tilesets one time.


## Item and creature color grading

Item and monster definitions accept an optional `color_grading_mask` object to
recolor their sprites and scale sprite alpha in the 2D and experimental 3D
renderers. Grading runs on the source sprite before scene lighting, night
vision, and map-memory shaders.

```json
"color_grading_mask": {
  "color": "#64A0EB",
  "intensity": 0.35,
  "opacity": 0.8
}
```

| Member | Default | Meaning |
| --- | --- | --- |
| `color` | Omitted | Opaque hex or named RGB color, or a three-channel `0..255` integer array such as `[100, 160, 235]`. Uses the vehicle-paint HSV recoloring pass to preserve source shading. Omitting `color` leaves RGB unchanged and applies only `opacity`. |
| `intensity` | `1.0` | Finite number in `0..1` that blends the source RGB toward the recolored RGB (`0` keeps the source RGB). |
| `opacity` | `1.0` | Finite number in `0..1` multiplied into each source pixel's alpha (`0` makes the sprite fully transparent). |

Unknown members, out-of-range numbers, alpha-bearing colors, random `!` color
selectors, and console color names such as `c_blue` fail validation; specify
transparency via `opacity`. Each layer of a multi-layer sprite is graded
separately rather than pre-composited before alpha scaling. In the experimental
3D renderer, sprites with `opacity < 1` draw back-to-front in a color-only
translucent pass, leaving the composite target's relation-outline and
structural-LOD alpha tags untouched. When an item has no tile sprite, the 3D
ASCII glyph fallback applies the same mask to its console glyph color and
opacity.

With `copy-from`, omitting `color_grading_mask` inherits the parent mask, `{}`
sets an identity mask, `null` clears any inherited mask, and a new object
replaces the inherited mask as a whole:

- Items keep their own mask on the ground and when worn or wielded; equipment
  without an explicit mask inherits its wearer's mask unless given `{}` to opt
  out.
- Mutation and bionic overlays inherit the creature's mask, whereas status
  effect and movement-mode icons stay ungraded (including during frozen-monster
  fallback).
- When a creature copies another creature's appearance, the copying creature
  keeps its own mask while copied equipment retains any masks defined on those
  items.
- Characters have no JSON type mask and receive masks only as runtime instance
  overrides.

Lua definitions built with `ccb.content.Item` and `ccb.content.Monster` accept
the same mask as a table. For example, inside a content registration callback:

```lua
local ccb = require("ccb")
ccb.content.add(ccb.content.Item {
    id = "example_blue_rock",
    copy_from = "rock",
    name = "blue rock",
    color_grading_mask = { color = "#64A0EB", intensity = 0.35, opacity = 0.8 },
})
```

An item with `copy_from` inherits the parent mask if the option is omitted or
`nil`. A supplied table replaces the whole mask; use `{}` for an identity mask.
Monster registration and override use complete definitions, so omission
leaves the type without a mask.

For live instances, `ccb.services.items` and `ccb.services.creatures` provide
`get_color_grading_mask(handle)` and `set_color_grading_mask(handle, mask)`,
returning a `GameResult` with a detached table copy of the effective mask or
`nil` (also exposed on item and creature snapshots when present). Setters accept
the same fields as JSON; `nil` clears the instance override back to the type
default, and `{}` sets an identity override. Instance overrides persist across
save/load and prevent items with different overrides from stacking together.

## Terrain and furniture color grading

Terrain and furniture definitions accept `color_grading_mask` for type-level
recoloring in the 2D and experimental 3D renderers:

```json
"color_grading_mask": { "color": "#64A0EB", "intensity": 0.35 }
```

`color` and `intensity` use the same validation and HSV recoloring as
[item and creature masks](#item-and-creature-color-grading). `opacity` must be
omitted or `1`; other values fail validation. The mask applies to the type's
foreground and background sprites before lighting, night vision, and memory
filtering, including when a sprite comes from `looks_like` or a subtile.
Map-memory rendering uses the remembered type's mask. The 3D renderer also
grades its untextured fallback colors and structural LOD materials.

JSON `copy-from` follows the same mask inheritance rules: omission inherits,
`null` clears the inherited mask, `{}` sets an identity mask, and an object
replaces the whole mask. Opening, closing, or otherwise transforming a map tile
selects the new type's mask.

Lua definitions use the same option on `ccb.content.Furniture` and
`ccb.content.Terrain`. For example, inside a content registration callback:

```lua
local ccb = require("ccb")
local chair = ccb.content.Furniture {
    id = "example_blue_chair",
    name = "blue chair",
    color = "blue",
    symbol = "#",
    move_cost_mod = 2,
    color_grading_mask = { color = "#64A0EB", intensity = 0.35 },
}
ccb.content.add(chair)
```

`Terrain` takes the same mask option. Because Lua registration and override
replace the complete type definition, an omitted or `nil` mask leaves that
definition ungraded, and `{}` sets an explicit identity mask.

## Frozen monster variants

A weather-frozen flesh zombie requests the `frozen` tile variant, such as
`mon_zombie_var_frozen` for `mon_zombie` or `rid_<monster_id>_var_frozen` when
mounted:

```json
{ "id": "mon_zombie_var_frozen", "fg": 1234 }
```

Replace `1234` with a sprite index from your tileset. Standard variant lookup
and `looks_like` fallback apply: when no dedicated `_var_frozen` tile resolves,
the renderer reuses the normal monster sprite and applies a `#64A0EB` color
grading mask at `0.35` intensity after any explicit creature or equipment-overlay
mask. A resolved `_var_frozen` tile uses its own artwork without that fallback
tint. Living-animal hibernation and cold torpor do not request the `frozen`
variant.
