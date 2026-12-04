<!-- CCB-DOC-MOVED-START -->
> [!IMPORTANT] **Migration in progress / 迁移中**
>
> Stable document ID / 稳定文档 ID: `json.vehicle-prototypes`
> 中文: https://crimsoncrossbunker.github.io/CCB-Docs/reference/json/vehicle-prototypes/
> English: https://crimsoncrossbunker.github.io/CCB-Docs/en/reference/json/vehicle-prototypes/
> Migration start date / 开始迁移日期: `2026-08-02`
> Source commit referenced by the last migration record / 上次迁移记录参考 commit: `0378ca2b84303cf614c617c9d9eaa50138cd21ff`
> CCB-Docs is still a work in progress; the links above are migration targets.
> CCB-Docs 仍在整理中；上方链接为迁移目标。
> Updates to this in-repository body are optional for now, and no comprehensive revision is currently planned. Developers may update it as needed. Some content has not been checked against the current CCB implementation; consult the relevant source code when using or updating it. Documentation may be updated alongside new or changed features. The retained body will serve as a reference for later documentation migration and reorganization, which may rewrite or omit the original text.
> 本仓库正文暂不列入必须更新项，暂不安排全面整理，是否更新由开发者按实际需要决定。部分内容尚未按当前 CCB 实现核实，使用和更新时应检查相关源码。新增或改动功能时，可同步更新相关文档。保留正文将作为后续文档迁移与整理的参考来源，后续整理不保证原文保留。
<!-- CCB-DOC-MOVED-END -->
<!-- START doctoc generated TOC please keep comment here to allow auto update -->
<!-- DON'T EDIT THIS SECTION, INSTEAD RE-RUN doctoc TO UPDATE -->
*Contents*

- [Vehicle prototypes](#vehicle-prototypes)
  - [Vehicle prototypes](#vehicle-prototypes-1)
    - [Part order](#part-order)
    - [Parts list](#parts-list)
    - [Extra options](#extra-options)
      - [Turrets](#turrets)
      - [Fuel tanks](#fuel-tanks)
      - [VEH_TOOLS parts](#veh_tools-parts)
    - [Part variants](#part-variants)
    - [Items list](#items-list)
    - [Zones list](#zones-list)
  - [Export vehicle prototypes using debug menu](#export-vehicle-prototypes-using-debug-menu)

<!-- END doctoc generated TOC please keep comment here to allow auto update -->

# Vehicle prototypes

Vehicle prototypes are used to spawn stock vehicles. After a vehicle has been spawned, it is saved in a different format.

`copy-from` may be used in a limited form to copy fields from a "parent" definition; first the copy-from data is applied and then the parts, items and zones fields are appended on top of the `copy-from` data.

## Vehicle prototypes

```jsonc
"type": "vehicle",
"id": "sample_vehicle",                    // Unique ID. Must be one continuous word,
                                           // use underscores if necessary.
"name": "Sample Vehicle",                  // In-game name displayed
"blueprint": [                             // Preview of vehicle - ignored by the code,
    "o#o",                                 // so use only as documentation
    "o#o"
],
"parts": [                                 // Parts list
    { "x": 0, "y": 0, "parts": [ "frame" ] },   // Part definition, positive x direction is up,
    { "x": 0, "y": 0, "parts": [ "seat" ] },    // positive y is to the right
    { "x": 0, "y": 0, "parts": [ "controls" ] }, // See vehicle_parts.json for part ids
    { "x": 1, "y": 1, "parts": [ "veh_tools_workshop", "tools": [ "welder" ] ] },  // spawn attached tools
    { "x": 0, "y": 1, "parts": [ "frame", "seat" ] },
    { "x": 0, "y": 1, "parts": [ { "part": "tank", "fuel": "gasoline" }, "battery_car" ] },
    { "x": 0, "y": 1, "parts": [ "stereo" ] }, // order matters - see below
    { "x": 1, "y": 0, "parts": [ "frame#cover", "wheel_mount_medium", "wheel" ] },
    { "x": 1, "y": 1, "parts": [ "frame#cross", "wheel_mount_medium", "wheel" ] },
    { "x": -1, "y": 0, "parts": [ "frame#cover", "wheel_mount_medium", "wheel" ] },
    { "x": -1, "y": 1, "parts": [ "frame#cross", "wheel_mount_medium", "wheel" ] }
],
"items": [                                 // Item spawn list
    { "x": 0, "y": 0, "items": "helmet_army" },   // individual item
    { "x": 0, "y": 0, "item_groups": "army_uniform" }, // item or items from an item_group
    { "x": 0, "y": 1, "items": [ "matchbook", "2x4" ] }, // all items in the list spawn
    { "x": 0, "y": 0, "item_groups": [ "army_uniform", "rare_guns" ] } // all item_groups are processed
]
"zones": [
    { "x": -3, "y": 0, "type": "LOOT_AMMO" }
]
```

### Part order

.* Important! *.
Vehicle parts must be defined in the same order you would install them in the game: a wheel hub must be added prior to the wheel, but after the frame.  You also cannot break the normal rules of installation (you can't stack non-stackable part flags).

### Parts list
The part list contains an arbitrary number of lines. Each line is of the form:
{ "x": X, "y": Y, "parts": [ "PARTID1", { "part": "PARTID2", "fuel": "gasoline", ... }, "PARTID3"... ] }

The line defines parts at location X,Y. Strings, like "PARTID1" and "PARTID3", spawn parts with no extra options. PARTID2 is using object form, this way optional keys can be used to define extra options (see below for a list).

Several different lines can have the same X, Y co-ordinates and each one adds additional parts to that location.

### Extra options

#### Turrets

`ammo` - integer in range of [0-100], percent chance of turret spawning with ammo, 100 always spawns ammo.

`ammo_types` - an array of itype_id strings, random ammo type will be chosen to spawn

`ammo_qty` - an array of 2 integers, representing min and max amount of ammo to spawn

#### Fuel tanks

`fuel`, an itype_id string - for liquid tank parts, which liquid type to fill the tank with

#### VEH_TOOLS parts

`tools`, an array of itype_id strings - for VEH_TOOLS parts, which tool types should spawn attached

### Part variants
Some parts can have multiple variants; each variant can define the symbols and broken symbols, also each variant is a tileset sprite, if the tileset defines one for the variant.

If a part has variants, the specific variant can be specified in the vehicle prototype by appending the variant to the part id after a `#` symbol.  Thus, `"frame#cross"` is the `"cross"` variant of the `"frame"` part.

Variants perform a mini-lookup chain by slicing variant string until the next `_` from the right until a match is found.
For example the tileset lookups for `seat_leather#windshield_left` are as follows:

* `vp_seat_leather_windshield_left`

* `vp_seat_leather_windshield`

( At this point variant is completely gone and default tile is looked for: )

* `vp_seat_leather`

( If still no match is found then the `looks_like` field of `vp_seat_leather` is used and tileset looks for: )

* `vp_seat`

`default_tint_color` may be set on a `vehicle_part` definition to tint that part's tiles sprite when it has no instance paint color from vehicle palettes or player painting.  It accepts the same color strings as vehicle color palettes, including named colors and hex colors.  Instance paint color takes priority.

### Sub-tile (`grid_scale`) & Tileset Interface
Modern stock vehicles set `"grid_scale": 8` on the `"type": "vehicle"` prototype, placing part `(x, y)` mounts in `1/8`-tile sub-units (where `8` units = `1` full world tile) around the `(0, 0)` local origin.
* On `"type": "vehicle_part"`, `"sub_size": [ length, width ]` defines the unrotated footprint in `1/8`-tile units (`length` along local `+x` front-back, `width` along local `+y` left-right). Elongated parts swap `[x, y]` for `vertical`/`left`/`right`/`wheel_left`/`wheel_right`/`*_edge` variants, and non-boardable obstacle walls mounted on `[6, 1]`/`[1, 6]` `frame_narrow` sills clamp thickness to `<= 2`.
* `"VEHICLE_SHELL"` parts (in `data/json/vehicleparts/shells.json`) provide aerodynamic shell drag/armor without rendering a fallback `roof` block unless a tileset explicitly defines `vp_subtile_<id>` or `vp_<id>`.
* Openable engine covers (`hood`, `hdhood`, `xlhood` flagged `ENGINE_HOOD` + `OPENABLE`) inherit quarterpanel footprints, mounting rules, movement barriers, low-posture sight coverage, and closed fallback art. A working closed hood hides engine-bay components whose mount centers fall within its footprint on the same deck. Connected panels in one transverse row open together. Explicit `open` artwork is drawn when available; otherwise the raised cover sprite is omitted, exposing the bay. Trunk lids use existing vanilla `door_trunk`, `hddoor_trunk`, or `hatchback_trunk` parts.
* For sprite authoring conventions (`vp_subtile_<id>`, North-up `0°` facing, `fg`/`bg` continuous rotation, `"open"` hood/trunk sub-tiles, and `"subtile_scale": false` for pre-proportioned custom art), see [TILESET.md](../TILESET.md#sub-tile-vehicles-18-grid).

### Front luggage compartments

`frunk`, `hdfrunk`, and `xlfrunk` are front luggage compartments with integrated hinged lids. They inherit the corresponding `hood`, `hdhood`, and `xlhood` mounting, footprint, variants, quarterpanel barrier, opening, and lock behavior, and add the standard `CARGO`, `LOCKABLE_CARGO`, and `COVERED` flags. Capacity is 75 L per normal/heavy part and 50 L per lightweight part; a row of panels has that combined capacity. Do not install a separate `trunk` at the same mount: both occupy the center slot and provide cargo.

Use these parts at unoccupied front mounts on mid/rear-engine vehicles, retaining engine-bay hoods wherever an engine or drive unit is installed. The supercar body (including inherited variants), classic rear-engine compact, rear-engine microcars, electric sedan/SUV, and electric sports car provide examples. The front axle drive units on the latter electric vehicles retain their own hoods. Adjacent lid panels in one transverse row open together through the vehicle examine menu, including the normal ownership and paired-key lock checks. These parts use `ENGINE_HOOD` for lid geometry and operation; a cargo-bearing lid is excluded from its own engine-bay occlusion.

Body palettes include `frunk`. Dedicated `vp_subtile_<id>` and ordinary `vp_<id>` entries, variants, and `open`/`broken` artwork are documented in [TILESET.md](../TILESET.md#front-trunk-artwork). Existing saved vehicles retain their installed parts; spawn a new vehicle to see prototype changes.

### Road powertrain variants and placement

Engine items and parts in `items/vehicle/road_engines.json` and `vehicleparts/road_engines.json` use displacement, cylinder layout, and mechanical features in their display names. Vehicle variants in `vehicles/road_engine_variants.json` inherit an existing body and replace its engine with `replace_parts`. Diesel variants must inherit diesel fuel tanks as well; changing only the engine in a gasoline prototype leaves the wrong fuel onboard. Add the variants to the relevant entries in `vehicle_groups.json` so they can occur outside debug spawning.

The following additional archetypes have independent item/part IDs. Prefix a key with `engine_` and suffix it with `_road` for its part ID; suffix it with `_road_engine` for its item ID. Every part has `looks_like` pointing to its existing engine family, so dedicated graphics are optional.

| Key | Displayed engine | Rated output | Peak torque |
| --- | --- | --- | --- |
| `i4_23t` | 2.3 L turbo I4 | 231 kW at 5,500 rpm | 475 Nm at 3,000 rpm |
| `v6_35tt` | 3.5 L twin-turbo V6 | 298 kW at 6,000 rpm | 678 Nm at 3,100 rpm |
| `v8_46` | 4.6 L SOHC V8 | 186 kW at 5,000 rpm | 403 Nm at 4,000 rpm |
| `v8_62_ohv` | 6.2 L OHV V8 | 343 kW at 6,000 rpm | 630 Nm at 4,600 rpm |
| `v8_62sc` | 6.2 L supercharged OHV V8 | 485 kW at 6,400 rpm | 881 Nm at 3,600 rpm |
| `i4_20t` | 2.0 L turbo I4 | 180 kW at 5,000 rpm | 370 Nm at 1,600 rpm |
| `i4_20td` | 2.0 L turbo diesel I4 | 140 kW at 4,000 rpm | 400 Nm at 1,750 rpm |
| `i6_30t` | 3.0 L turbo I6 | 275 kW at 5,500 rpm | 500 Nm at 1,800 rpm |
| `i6_30td` | 3.0 L turbo diesel I6 | 195 kW at 4,000 rpm | 580 Nm at 1,750 rpm |
| `v8_40tt` | 4.0 L twin-turbo V8 | 338 kW at 6,000 rpm | 620 Nm at 1,800 rpm |
| `v12_60` | 6.0 L high-revving V12 | 485 kW at 7,800 rpm | 657 Nm at 5,500 rpm |
| `h4_16_air` | 1.6 L air-cooled H4 | 37 kW at 4,000 rpm | 103 Nm at 2,000 rpm |

Nominal output and torque references are the [2020 Mustang specifications](https://media.ford.com/content/dam/fordmedia/North%20America/US/product/2020/mustang/2020-Mustang-Tech_Specs.pdf), [2021 F-150 specifications](https://media.ford.com/content/dam/fordmedia/North%20America/US/product/2021/f150/pdfs/2021-F-150-Technical-Specs.pdf), [2011 Police Interceptor modifier guide](https://www.fordservicecontent.com/ford_content/catalog/motorcraft/2011PoliceInterceptorModifierGuide.pdf), [Chevrolet performance catalog](https://www.chevrolet.com/content/dam/chevrolet/na/us/english/index/performance/order-catalog/Chevrolet_Performance_Catalog.pdf), [Golf GTI drivetrain reference](https://www.volkswagen-newsroom.com/en/the-new-golf-gti-gtd-and-gte-5810/drivetrains-5816), [2019 3 Series Touring reference](https://www.press.bmwgroup.com/netherlands/article/detail/T0297106NL/prijzen-nieuwe-bmw-3-serie-touring?language=nl), [Cayenne GTS reference](https://newsroom.porsche.com/en/press-kits/the-new-cayenne-gts/cayenne-gts-since-2007.html), [Enzo manufacturer brochure](https://asset.moto.it/pricelist/auto/1e6b33b4f088ba89c0909cb1bb4107d1/brochure-enzo-1.pdf), and [classic air-cooled 1600 reference](https://www.volkswagen-newsroom.com/en/engine-versions-beetle-kaefer-12001200l-profile-19586). These sources explain the archetypes; their brand names are not used as engine display names. Item masses, footprints, fuel-consumption calibration, and the equipped generic vehicle variants' curb masses are gameplay estimates.

Place an engine relative to the cabin, axles, and the actual body centerline, and provide a supporting frame and an accessible cover. An inherited prototype's `parts` are appended to its parent's parts, so add only the new equipment at an inherited mount; adding another frame there creates a location conflict. The stock layouts use these conventions:

| Vehicle family | Powertrain placement |
| --- | --- |
| V12 supercar | Centered behind the cockpit and ahead of the rear axle, with its own middle engine-bay row |
| Classic Beetle, microcars, classic camper van | Centered rear engine bay; the air-cooled classics use the H4 archetype |
| Single/dual motor road EVs | Drive units centered at the corresponding axle, retaining symmetric pairs when already present |
| Transit/touring buses | Rear engine compartment; conventional school buses keep their front engine |
| Wheeled armored carriers | Front-right compartment beside and ahead of the driver |
| Cab-over heavy cargo truck | Central compartment under the cab, with the conflicting center passenger position removed |
| Diesel forklift, road roller | Behind the centered driving position and in the rear machine compartment, respectively |
| Kart | Right-rear engine beside the driver |
| Apache | Two separate lateral engine pods behind the cockpit, rather than two units in line down the fuselage |
| Locomotives | Existing propulsion sections distributed down the centerline; the current aggregate power and unit counts are retained |

The position changes use the existing vehicle propulsion model; they do not introduce per-axle differential or traction simulation. Boat origins can be asymmetric: determine the centerline from the hull before changing a valid stern outboard or a symmetric twin-engine installation.

`policecar_old` is an independent old-style patrol sedan with a front 4.6 L SOHC V8, a longer rear chassis/wheelbase, police body colors, emergency lights, and the usual police equipment spawns. It shares the existing police vehicle groups. These layout and equipment changes apply to newly spawned prototypes; saved vehicles retain their installed parts.

Installing a turret transfers the selected gun intact, including its gunmods, magazine, ammunition, and item state. Vehicle installation accepts clean, non-pseudo modified guns; ordinary crafting retains its existing component-stripping behavior.

### Items list
The items list contains an arbitrary number of lines. Each line is of the form:
    { "x": X, "y": Y, TYPE: DATA },
and describes the items that may spawn at that location.
TYPE and DATA may be one of:
```jsonc
"items": "itemid"                                   // single item of that type
"items": [ "itemid1", { "id": "itemid2", "variant": "foo" }, /* ... */ ]        // all the items in the array
"item_groups": "groupid"                            // one or more items in the group, depending on
                                                    // whether the group is a collection or distribution
"item_groups": [ "groupid1", "groupid2" /* ... */ ] // one or more items for each group
```
the optional keyword "chance" provides an X in 100 chance that a particular item definition will spawn.

Multiple lines of items may share the same X and Y values.

### Zones list
The zones list contains an arbitrary number of lines. Each line is of the form:
    { "x": X, "y": Y, "type": ZONE_ID }
where ZONE_ID is any valid zone id such as `LOOT_UNSORTED`.
These zones are only placed if the vehicle has a faction owner.

## Export vehicle prototypes using debug menu
There's an function in debug menu to generate a prototype from a vehicle. To use this, step on any vehicle in the game, then go to debug menu "Vehicle -> Export vehicle as prototype".
By using this, you can visually and interactively edit the vehicle in the game, then export the prototype as a json file. The file needs to be processed by the json formatter for readability.
Supported functionality: Exporting the parts, their variants, ammo of the turrets, fuel of the tanks, attached tools, loot zones bound to the vehicle, the blueprint ( the vehicle's appearance )and simple top-level items in the cargo space.
Note that support for exporting items is rather imperfect. Do not rely on this for complicated spawning of items.
Example of exported json ( after formatting ):
```jsonc
{
  "//1": "Although this vehicle can be readily spawned in game without further tweaking,",
  "//2": "this is auto-generated by program, so please check against it before proceeding.",
  "//3": "Only simple top-level items can be exported by this function. Do not rely on this for exporting comestibles, containers, etc.",
  "id": "/TO_BE_REPLACED/",
  "type": "vehicle",
  "name": "/TO_BE_REPLACED/",
  "blueprint": [
    "t&"
  ],
  "parts": [
    {
      "x": 0,
      "y": 0,
      "parts": [
        "frame#vertical_T_left",
        { "part": "tank_medium", "fuel": "diesel" },
        "diesel_engine_v6",
        "alternator_car",
        "turret_mount",
        { "part": "turret_m240", "ammo": 100, "ammo_types": "762_51", "ammo_qty": [ 500, 500 ] },
        "seat#swivel_chair_front"
      ]
    },
    {
      "x": 0,
      "y": 1,
      "parts": [ "frame#vertical_T_right", { "part": "veh_tools_workshop", "tools": [ "water_purifier", "pot", "pan" ] } ]
    }
  ],
  "items": [
    { "x": 0, "y": 0, "chance": 100, "items": [ "saw" ] }
  ],
  "zones": [
    { "x": 0, "y": 0, "type": "LOOT_GUNS" }
  ]
}

```
