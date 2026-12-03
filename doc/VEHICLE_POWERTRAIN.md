# Road vehicle powertrains and engine sound interfaces

Road vehicles now use engine RPM, a torque curve, wheel diameter and an installable
transmission. While controlling a vehicle, `-` shifts a manual transmission down
and `=` shifts it up. Downshifting from first selects neutral; upshifting selects
first again. Downshifts that mechanically over-rev an engine warn the driver and
can damage it; a manual gearbox does not electronically refuse the shift.
AT and DCT shift automatically. AMT defaults to automatic; the `^` vehicle-controls
menu offers **AMT shift mode**, with automatic and manual choices. Manual AMT uses
the same `-` / `=` gear controls, retains assisted clutch engagement and displays
`AMT-M`; automatic mode displays `AMT-A`. The choice persists in saves and is
validated/synchronized for multiplayer. Installing a replacement gearbox resets
AMT to automatic. Autodriving retains automatic gear selection.
CVT changes ratio continuously. The existing
reverse-driving controls select the reverse reduction. Clutch operation is assisted.
The driving speed display includes the current transmission, gear and engine RPM.

Trying to pull away in a tall forward gear can stall a manual combustion engine.
Risk depends on the engaged reduction, wheel-coupled RPM below idle, and available
acceleration (including engine torque, condition, vehicle/train mass and traction).
First gear, neutral, reversing, automatic driving and electric-assisted launches
keep their assisted-clutch behavior. A stall cancels cruise demand and requires an
engine restart; a driver message explains how to recover. High sustained RPM warns
the driver periodically, and actual mechanical overspeed damages the engine even
while coasting. The fuel limiter still protects ordinary powered acceleration.
These probabilities and damage rates are gameplay approximations.

The minus key and keypad minus are separate downshift bindings. A narrow migration
repairs the malformed two-key sequences saved from the original default without
replacing other custom bindings.

## Engine data

These optional `vehicle_part` engine fields supplement `power`, `rated_rpm`,
`peak_torque_nm` and `peak_torque_rpm`:

| Field | Meaning |
| --- | --- |
| `idle_rpm` | Positive idle RPM; default 750. |
| `redline_rpm` | Limiter RPM. Zero derives 112% of rated RPM, at least idle + 1000. |
| `continuous_rpm` | Sustained RPM threshold. Zero derives 90% of redline. |
| `typical_acceleration` | Optional benchmark object below; `null` clears an inherited reference. |

```json
"typical_acceleration": {
  "mass_kg": 1496,
  "zero_to_100_kmh_seconds": 5.3,
  "transmission": "Japanese 6-speed MT"
}
```

Mass and time must be positive, time must be finite, and transmission must be
nonempty. `vehicle` and `source` are optional strings for backward compatibility
with authored JSON/Lua references; core engine JSON omits both. The 21 road-engine
reference configurations and sources are listed below, including regional
calibrations, approximate masses and estimates. The Civic Si entry is a road tester
estimate and the Supra entry interpolates between two measured MPH results. These
references do not apply an acceleration multiplier or override vehicle mass.

Actual acceleration uses the installed engine's condition-adjusted power, a
piecewise torque curve anchored at idle/peak torque/rated power/redline, current
ratio, final drive, transmission efficiency, wheel radius, available grip and total
vehicle/train mass. Existing air resistance, rolling resistance, terrain traction
and grade mechanics still act on the vehicle. Removing a gearbox cuts drive;
legacy vehicles with no gearbox entry retain a virtual six-speed automatic for
save/mod compatibility. An installed broken gearbox cannot use that fallback.

Safe speed combines sustained available power, drag and continuous RPM in the best usable gear.
Normal operation up to the RPM limiter no longer causes the old frequent random
road-engine durability damage just because road speed exceeds a power-derived
threshold. Powered acceleration is limited by the engaged gear's redline speed.
Sustained near-full-load RPM above the continuous threshold can cause rare wear;
mechanical overspeed remains hazardous. Wear probabilities are gameplay tuning,
not measured manufacturer reliability statistics. Aircraft, boats, turbines and
unrated mechanisms retain their existing drive models.

## Transmission parts

An installable part uses `TRANSMISSION`, location `transmission`, and this object:

```json
"transmission": {
  "type": "MT",
  "ratios": [ 3.794, 2.324, 1.624, 1.271, 1.0, 0.794 ],
  "final_drive": 3.692,
  "reverse_ratio": 3.446,
  "efficiency": 0.94,
  "shift_seconds": 0.4
}
```

Types are `MT`, `AT`, `DCT`, `AMT`, `CVT`. Forward ratios must be positive, finite,
strictly descending and contain 1–18 entries. Final drive and reverse ratio must
be positive and finite, efficiency is `(0, 1]`, and shift duration is `[0, 1]`
seconds. CVT additionally accepts positive `cvt_min_ratio` and `cvt_max_ratio`, with
max at least min; it uses this continuous range rather than discrete forward gears.
Only one transmission may be installed on a vehicle; install it on an engine mount.

The content supplies 33 representative Japanese, German, American and Italian
gearsets, including 3/4/5/6/7-speed manuals, 3/4/5/6/7/8/9/10-speed automatics,
dual-clutch gearboxes, automated manuals and CVTs. Names omit real gearbox model
numbers. Different production calibrations are approximated by these families;
multi-final-drive gearsets are represented by effective ratios. Both item and part
IDs `transmission_<region>_<type><speeds>` have `looks_like: alternator_car` as an
interim tileset fallback. Artists may provide sprites for each stable item ID and
the corresponding `vp_transmission_...` vehicle-part tile ID using normal tileset
rules; no new renderer-specific naming convention is required.

## Lua Platform v1

Use the existing `require("ccb")` content transaction and
`content.VehiclePart(options)` builder. It accepts the same `typical_acceleration`
and `transmission` objects, plus displacement, rated/idle/redline/continuous RPM,
peak torque and peak-torque RPM. Unlike JSON `null`, Lua omission inherits an
existing reference; a supplied transmission object replaces inherited gearbox data.
The types are declared as `VehiclePartAccelerationReference` and
`VehiclePartTransmissionOptions` in `ccb_platform_v1.d.lua`.

`services.vehicles.parts` returns detached part snapshots with an optional `engine`
table containing these metadata and live `rpm`, including `typical_acceleration`,
and an optional `transmission` table with ratios and losses. Vehicle motion snapshots
add `transmission_gear` (`0` neutral), `transmission_type`, and `engine_load` (`0..1`).
Native pointers are not exposed. Existing generation-safe handles and capabilities
continue to govern queries and edits. Manual shift intents are revalidated against
the actual operator on the multiplayer host; gear, load and shift time synchronize
back to clients and survive vehicle save/load.

## Soundpack authoring

New sound IDs are `vehicle_engine_internal` and `vehicle_engine_external`. Use
variants `<engine_part_id>/<state>/<band>` and ordinary `sound_effect` JSON files.
Suggested layout relative to the soundpack directory:

```text
vehicle/engine/engine_v6_37_road/idle/low.ogg
vehicle/engine/engine_v6_37_road/cruise/mid.ogg
vehicle/engine/engine_v6_37_road/acceleration/high.ogg
vehicle/engine/engine_v6_37_road/overrun/mid.ogg
vehicle/engine/engine_v6_37_road/limiter/high.ogg
vehicle/engine/engine_v6_37_road/shift/shift.ogg
vehicle/engine/engine_v6_37_road/start/start.ogg
vehicle/engine/engine_v6_37_road/stop/stop.ogg
```

```json
{
  "type": "sound_effect",
  "id": "vehicle_engine_external",
  "variant": "engine_v6_37_road/acceleration/mid",
  "volume": 100,
  "files": [ "vehicle/engine/engine_v6_37_road/acceleration/mid.ogg" ]
}
```

Register all three bands (`low`, `mid`, `high`) for a loop state. Their nominal RPMs
are idle, halfway from idle to redline, and redline. Adjacent bands crossfade with
equal-power gains and pitch follows actual RPM without restarting a loop on every
speed update. Load selects `idle`, `cruise`, `acceleration`, `overrun`, or `limiter`.
An unbanded `<engine_id>/<state>` variant is also supported at its original pitch.
Generic `combustion`, `electric`, `muscle` and `wind` identities can replace an engine
ID. Directories are a convention, not automatically scanned: list files in the
soundpack's existing JSON manifest/loading structure.

For a shift transient, register the internal unbanded `<engine_id>/shift` variant.
Start and stop use external `<engine_id>/start` and `<engine_id>/stop`. If absent,
the original `vehicle/gear_shift`, `engine_start`, `engine_stop`, and
`engine_working_internal`/`engine_working_external` engine-ID/family fallbacks still
play. Legacy loop selection checks the engine part ID, its `looks_like` ID, then its
fuel family before allowing the soundpack's `default` variant. Legacy combustion
and electric loops change playback rate continuously from 1x at idle to 2x at
redline, including the RPM drop after an upshift. Engines without rated-RPM metadata
retain the original speed/safe-speed pitch mapping. Both cabin and exterior loops
follow this behavior; muscle and wind loops retain their original pitch. Legacy
packs do not need separate low/mid/high recordings or new files.

This is RPM/load-driven layered sample playback; it does not implement a
proprietary granular-synthesis engine or supply recordings from another game.

## Cabin interactions

Shots from a seated occupant trace actual cabin window footprints, including glass
sharing the shooter's rounded map tile and diagonal vehicles. Closed glass takes
projectile damage and absorbs energy according to its material reduction; rolled
down windows, broken windows and glass on open doors are skipped. Roof-mounted
turret exclusions are retained. Monsters that can open doors cannot unlock vehicle
locks, and opening linked panels no longer unlocks other locked doors implicitly.

## Primary reference examples

- [Hyundai manual-transmission operating instructions](https://ownersmanual.hyundai.com/full_webhelp/US4/2025/en_GN/ide59d022920e.html): clutch engagement, high-gear stalling and mechanical overspeed from incorrect downshifts.

- [Nissan 370Z specifications](https://www.nissan.co.za/content/dam/Nissan/za/brochures/370Z.pdf): RPM limit and manual/automatic reductions.
- [BMW M340i specifications](https://www.press.bmwgroup.com/portugal/article/attachment/T0302059PT/440563): 275 kW/500 N·m engine, mass, acceleration and eight-speed ratios.
- [Lexus RC F specifications](https://media.lexus.co.uk/wp-content/uploads/sites/3/pdf/230707M-RC-F-Press-Pack.pdf): five-litre V8 reference.
- [Corvette Stingray specifications](https://media.chevrolet.com/content/dam/Media/documents/INTL/chevrolet/2019/vehicles/corvette-stingray/Tech-Data-Chevrolet-Corvette-Stingray.pdf): V8 benchmark and eight-speed ratios.
- [Audiokinetic vehicle-audio discussion](https://www.audiokinetic.com/en/blog/engine-sound-modeling-from-sampling-to-granular-synthesis-in-wwise/): RPM/load sample layering as an authoring reference.

Every road-engine benchmark carries its own source URL. References and simulation
results may differ with tyres, mass, drivetrain, fuel, altitude and launch procedure.

## Acceleration reference provenance

Model names and URLs are kept out of core engine JSON. These references describe
the calibration used for the numeric benchmark; estimates remain explicitly labeled.

| Engine part ID | Reference configuration | Mass (kg) | 0-100 km/h (s) | Provenance |
| --- | --- | --- | --- | --- |
| `engine_i4_15t_road` | 2022 Civic Si 6MT (road-test estimate, approximately seven seconds) | 1360 | 7.0 | [Source](https://www.guideautoweb.com/en/articles/65611/honda-civic-si-2022-une-puriste-technologique/) |
| `engine_h4_20t_road` | 2015 WRX Premium 6MT (rounded typical curb mass) | 1500 | 6.0 | [Source](https://www.youtube.com/watch?v=jUCplfrDKZA) |
| `engine_h4_24t_road` | 2023 Outback Touring XT (183 kW regional calibration) | 1770 | 7.2 | [Source](https://www.carexpert.com.au/car-videos/watch/rlIuNw6Y) |
| `engine_i4_25_road` | 2021 Camry 2.5 AT (200 PS regional calibration) | 1555 | 8.7 | [Source](https://itc.ua/articles/test-drajv-toyota-camry-2021/) |
| `engine_v6_25_road` | 2013 IS 250 | 1555 | 8.1 | [Source](https://media.lexus.co.uk/wp-content/uploads/sites/3/pdf/IS-Gen3-UK-Launch-pack-2013.pdf) |
| `engine_i6_30tt_road` | 1993 Supra Turbo (0-100 estimate interpolated from measured 4.6 s to 60 mph and 11.1 s to 100 mph) | 1579 | 4.95 | [Source](https://www.caranddriver.com/reviews/a15142755/toyota-supra-turbo-instrumented-test/) |
| `engine_v6_35_road` | 2018 Camry Grande V6 | 1620 | 6.4 | [Source](https://www.drivearabia.com/news/2018/03/26/comparo-2018-toyota-camry-grande-vs-honda-accord-2-0t-sport/) |
| `engine_v6_37_road` | 370Z Coupe 6MT | 1496 | 5.3 | [Source](https://www.nissan.co.za/content/dam/Nissan/za/brochures/370Z.pdf) |
| `engine_v8_50_road` | RC F (351 kW regional calibration) | 1830 | 4.5 | [Source](https://media.lexus.co.uk/wp-content/uploads/sites/3/pdf/230707M-RC-F-Press-Pack.pdf) |
| `engine_i4_23t_road` | 2018 Mustang EcoBoost Fastback (290 PS European calibration) | 1673 | 5.5 | [Source](https://media.ford.com/content/dam/fordmedia/Europe/documents/productReleases/Mustang/2018Ford_Mustang_Tech_Spec_EU.pdf) |
| `engine_v6_35tt_road` | 2024 F-150 Lariat LWB (four-wheel-drive auto test) | 2555 | 6.04 | [Source](https://www.carexpert.com.au/car-videos/watch/fr4TTPWR) |
| `engine_v8_46_road` | 2011 Crown Victoria LX (239 hp calibration) | 1867 | 8.7 | [Source](https://www.wailing-engine.com/2012/02/review-2011-ford-crown-victoria-lx.html) |
| `engine_v8_62_ohv_road` | 2019 Corvette Stingray Z51 | 1592 | 4.2 | [Source](https://media.chevrolet.com/content/dam/Media/documents/INTL/chevrolet/2019/vehicles/corvette-stingray/Tech-Data-Chevrolet-Corvette-Stingray.pdf) |
| `engine_v8_62sc_road` | 2019 Corvette Z06 Coupe (standard chassis, no Z07 launch claim) | 1734 | 3.7 | [Source](https://media.chevrolet.com/content/dam/Media/documents/INTL/chevrolet/2019/vehicles/corvette-z06/Tech-Data-Chevrolet-Corvette-Z06.pdf) |
| `engine_i4_20t_road` | Golf VIII GTI (South African brochure tare mass) | 1463 | 6.4 | [Source](https://www.tavcorvw.co.za/files/2021/10/golf-8-online-brochure.pdf) |
| `engine_i4_20td_road` | 2019 320d Sedan (DIN curb mass) | 1455 | 6.8 | [Source](https://www.press.bmwgroup.com/deutschland/article/attachment/T0299453DE/437353) |
| `engine_i6_30t_road` | 2019 M340i xDrive Sedan (DIN curb mass) | 1670 | 4.4 | [Source](https://www.press.bmwgroup.com/portugal/article/attachment/T0302059PT/440563) |
| `engine_i6_30td_road` | 2019 330d Sedan (DIN curb mass) | 1590 | 5.5 | [Source](https://www.press.bmwgroup.com/greece/article/attachment/T0285690EL/416022) |
| `engine_v8_40tt_road` | 2020 Cayenne GTS (without Sport Plus) | 2145 | 4.8 | [Source](https://newsroom.porsche.com/dam/jcr%3Aa526deab-5048-473d-9f6f-719be709a0ec/2020.06.03_PORSCHE_Infografik_Cayenne_GTS_EN_v3.pdf) |
| `engine_v12_60_road` | Enzo Ferrari (kerb weight, not dry weight) | 1365 | 3.65 | [Source](https://asset.moto.it/pricelist/auto/1e6b33b4f088ba89c0909cb1bb4107d1/brochure-enzo-1.pdf) |
| `engine_h4_16_air_road` | 1971 1302 S (stock 50 PS calibration) | 870 | 19.5 | [Source](https://www.autoweek.nl/autotests/artikel/volkswagen-1302-s-1971-door-nostalgie-blijft-er-markt-voor-maar-was-toen-al-gedateerd/) |


## Physical drivelines, installation orientation and power accounting

Engine `power` is rated **engine/motor shaft output before gearbox and driveline
losses**. Keep manufacturer engine ratings in this field; do not pre-convert them
to wheel power. Net engine ratings already include the auxiliaries specified by
the rating procedure. Do not subtract an arbitrary second engine-output fraction.
The vehicle overview displays available shaft and wheel output separately.

For configured road vehicles:

```text
available shaft power = sum of the native condition/fuel-adjusted engine outputs
available wheel power = shaft power * gearbox efficiency * driveline efficiency
wheel force = RPM-dependent shaft torque * reduction / tyre radius
              * gearbox efficiency * driveline efficiency * shift engagement
```

The legacy multi-engine power haircut does not additionally apply to road
transmissions or physical drivelines. The differential contributes 0.97 efficiency;
a working propeller shaft contributes 0.98 and a working transfer case 0.97.
These are representative game constants, not measured losses for each production
car. AWD adds actual component mass and a small mechanical loss; it does not
multiply engine output. Maximum and sustained road-speed calculations consume the
same available wheel-power calculation. Gear/RPM limits, air/rolling resistance,
altitude, vehicle condition and installed accessories still matter. A benchmark
acceleration or real maximum speed does not override the physical calculation.
Matching a particular real car also requires its gearing, tyres, mass and aero.

`vehicle` JSON and Platform `content.Vehicle(options)` accept:

| Field | Values and behavior |
| --- | --- |
| `drive_layout` | `FWD`, `RWD`, `AWD`; expand into real installable driveline parts during prototype finalization. Empty disables inherited automatic configuration. |
| `engine_orientation` | `longitudinal`, `transverse`; applies to tagged engines. Empty preserves explicit part directions. |
| `gear_selector` | `floor`, `column`; places the selected shifter at the controls. Empty defaults to floor when configuring a driveline. |

Omitted fields inherit a copied prototype. Shorthand configuration only operates
on wheeled, powered land vehicles, after ordinary parts and replacements load.
The resulting physical parts are included before the target curb-mass ballast is
calculated. Exports contain the installed parts and their directions, not a second
automatic configuration instruction. Prototype configuration affects newly spawned
vehicles; it does not rebuild vehicles already in a save.

`axle_differential` includes both half-shafts. Install it on a frame on the same
fore-aft mount line as the axle's wheels, on the bottom deck. The nearest axle to
a power unit is local. A remote powered axle needs a `drive_shaft`; driving several
axles or taking remote drive from a transverse engine also needs `transfer_case`.
Separate local front/rear motors can drive their own axles without inventing a
propeller shaft. Removing or breaking the relevant parts removes that drive path.
Installing any physical driveline component records `DRIVELINE_REQUIRED` in the
existing saved vehicle tags: stripping all of them never restores implicit drive.
Old saves/mod vehicles without this tag keep their previous implicit wheel drive.

A floor `gear_shifter` or `gear_shifter_column` must be mounted at working controls.
Without an available selector, manual and automatic gear changes stop; the current
engaged gear remains. Older saved cars may need a selector installed. `-` and `=`
retain their existing manual shift bindings. Column mounting changes the component
and appearance, not the underlying shifting rules.

`SELECTABLE_ORIENTATION` opts a vehicle part into an installation choice:
longitudinal (0 degrees) or transverse (90 degrees), relative to the vehicle.
Rectangular `sub_size` footprints rotate with this choice; the existing part sizes
are retained. Live, remembered and workshop sprites use the same orientation.
Per-part prototype objects accept `direction` in finite `[0,360)` degrees; tagged
engines normally use 0/90. Save/load and prototype export preserve it. The native
multiplayer work validator accepts only the two installation choices for tagged
parts. Lua `VehiclePartPlacementOptions.direction` has the same angle convention.

Detached vehicle motion snapshots expose `drive_layout` (`FWD`, `RWD`, `AWD` or
`disconnected`), `shaft_power_watts`, `wheel_power_watts` and
`driveline_efficiency` (combined gearbox and driveline efficiency). These are
available-power values, not instantaneous throttle power; a disconnected required
driveline or missing/broken required gearbox has zero available wheel power.
Part snapshots expose `direction_degrees`; engine snapshots expose
`rated_shaft_power_watts`, the unchanged rated metadata before condition or losses.

Launch grip uses actual center of mass, wheelbase, driven axle loading and a
representative 0.55 m center-of-gravity height. Acceleration transfers load rearward:
FWD loses driven-axle grip, RWD gains it, AWD can use both axles. FWD shares front
traction with steering; RWD is more susceptible to rear slip while accelerating
through a low-grip turn. This is an approximation within the existing vehicle
handling model, not independent tyre slip/temperature/suspension simulation.

### Glazed tailgates, frunks and artist interfaces

`door_trunk_glass` and `hddoor_trunk_glass` inherit trunk-door footprints, opening,
locks and collision movement. SUVs, wagons and shooting brakes use them. They add
`WINDOW`/`WINDSHIELD` so the closed rear glass participates in projectile damage.
They are whole doors, not separately wound-down cabin windows. Frunks retain
hood-shaped geometry and cargo/locking behavior, but no longer inherit the
`ENGINE_HOOD` exception that prevented normal bump-opening.

Frunks use the existing `vehicle_open` and `vehicle_close` sound IDs. Sound packs
can override the `frunk`, `hdfrunk` and `xlfrunk` variants independently for each
event. Without an exact override, a reinforced frunk first tries `hddoor_trunk`;
the remaining fallback order is `door_trunk`, then `hatchback_trunk`. No new audio
files or directory naming convention are required.

| Stable item / part ID | Item fallback | Vehicle-part fallback |
| --- | --- | --- |
| `door_trunk_glass`, `hddoor_trunk_glass` | `glass_sheet` | `hatchback_trunk` |
| `gear_shifter`, `gear_shifter_column` | `vehicle_controls` | `controls` |
| `axle_differential` | `wheel_mount_medium` | `wheel_mount_medium` |
| `drive_shaft` | `muffler` | `muffler` |
| `transfer_case` | `alternator_car` | `alternator_car` |

Use ordinary item tile IDs and `vp_<part_id>` vehicle tiles. Glazed tailgates use
the standard open/broken subtile mechanism and inherited variants; artists can
supply closed/open/broken images for both IDs without changing code. No new file
naming rule is required. Engine tiles continue to use their existing IDs/variants
and rotate relative to the chassis; do not bake the vehicle heading into the art.

### Prototype research and approximations

Recognizable families guide configuration; a generic body is not claimed to be an
exact production model. Examples: transverse FWD mainstream compacts/hatchbacks
and minivans, longitudinal RWD front-engine sports cars and older large sedans,
longitudinal boxer AWD variants, and AWD off-road/military vehicles. Rear-engine
microcars retain rear drive; local front/rear electric motors retain their layout.
The manufacturer sources below support these layout choices; generic vehicles and
handling coefficients remain game approximations.

- [Honda Civic specifications](https://www.honda.ca/content/det/H/media_gallery_root/LIVE/2015/pdf/civic_sedan_specs_en.pdf).
- [Volkswagen Golf/GTI technical specifications, page 27](https://www.volkswagen.com.au/idhub/content/dam/onehub_pkw/importers/au/pdfs/showroom-brochures-live/golf/MY24_Golf_Full_Brochure.pdf).
- [Honda Odyssey specifications](https://hondanews.com/en-US/honda-automobiles/releases/2024-honda-odyssey-specs).
- [Ford Mustang technical specifications](https://www.fromtheroad.ford.com/content/dam/fordmediasite/us/en/library/2025/specs/2025_Mustang_Technical_Specs.pdf).
- [Nissan 370Z press kit](https://usa.nissannews.com/en-US/releases/us-2020-nissan-370z-coupe-press-kit).
- [Subaru Symmetrical AWD architecture](https://subaru-global.fellowroom.jp/technology/performance/drivetrain_awd.html).
- [Toyota 4Runner capability](https://pressroom.toyota.com/2024-toyota-4runner-rugged-capability/).
- [Ford Crown Victoria owner guide, column gearshift](https://www.fordservicecontent.com/Ford_Content/catalog/owner_guides/97croog1e.pdf).
- [CARB: rated net flywheel horsepower](https://ww2.arb.ca.gov/sites/default/files/classic/msprog/ordiesel/faq/determinehpfaq.pdf).

### North America sunken-helicopter mission

The Old Guard representative's deep-water wreck lookup on the North America atlas
is bounded to existing overmaps within 180 overmap tiles. It can reuse a wreck or
place the original deep wreck into suitable already-generated lake terrain. Mission
acceptance no longer synchronously generates surrounding atlas regions in search
of a rare sufficiently deep lake. If none is available, the mission fails promptly
with a message to explore a lake and retry; the representative charges nothing.
The change does not flatten terrain, create a fake lake, or convert the wreck into
a land/shallow-water mission. Other mission searches retain their existing rules.

### Suggested manual acceptance

1. Spawn a wagon/SUV: bump-open and close its glazed tailgate, check locks and
   rear-window projectile damage. Bump-open each frunk family and check cargo access.
2. Check a FWD compact, RWD sports car, AWD SUV and rear-engine microcar. Remove
   selectors and attempt manual/automatic shifts; reinstall floor/column variants.
3. Convert a front-engine RWD car to FWD/AWD by changing differentials and installing
   the shaft/transfer components required by the route. Break/remove each component;
   verify driven layout and traction change instead of regaining legacy implicit drive.
4. Install a tagged rectangular engine both ways; check actual footprint, workshop,
   rotated/remembered sprites, save/reload and host-validated installation.
5. Compare shaft and wheel power with each layout. Compare launch traction and corner
   behavior under matched tyres/mass, then acceleration and top speed with actual
   gearing/aero. Reference acceleration is metadata, not a forced result.
6. Accept the Old Guard sunken-helicopter mission with and without a suitable deep
   lake in generated atlas regions. Check responsiveness, success target and charge,
   or failure message/no charge followed by a successful retry after exploration.


## Tire geometry, compounds and factory fitments

Road-speed estimation and actual wheel force use the full tire circumference.
For example, `255/35 R19` means 255 mm nominal section width, sidewall height
35% of that width, and a 19-inch rim. Its overall diameter is 0.6611 m, not
0.4826 m. Legacy generic automotive wheels now have representative tire profiles;
bicycles, rail wheels and other unprofiled wheels keep their existing inch diameter.
Saved standard automotive wheels pick up corrected circumference from their part
definition; old vehicles are not otherwise rebuilt or repaired.

A wheel `vehicle_part` accepts this optional object:

```json
"tire": {
  "width_mm": 255,
  "aspect_ratio": 35,
  "rim_diameter_in": 19,
  "type": "performance",
  "rolling_coefficient": 0.013,
  "dry_grip": 1.12,
  "wet_grip": 0.80,
  "offroad_grip": 0.38,
  "ice_grip": 0.06
}
```

The three dimensions are required: width 100–600 mm, aspect ratio 15–100 percent,
and rim diameter 10–30 integer inches. The formula is
`rim_diameter_in * 0.0254 + 2 * width_mm * aspect_ratio / 100000` metres.
The rolling coefficient must be finite in `(0, 0.1]`; each grip coefficient must be
finite in `(0, 2]`. Compound labels are `all_season`, `summer`, `performance`,
`semi_slick`, `slick`, `winter`, `all_terrain`, `mud_terrain`. These coefficients
are authored gameplay approximations, not measurements for a branded tire.
Omitting `tire` inherits it; JSON `null` clears it and restores legacy geometry.

Launch grip, steering/handling and braking use the installed tires and current surface. Exposed rain
uses wet grip; diggable/loose terrain uses off-road grip; thin/thick ice uses ice
grip. Other hard surfaces use dry grip. Existing terrain traction penalties remain.
The model does not simulate pressure distributions, compound temperature, wear
heat cycles, hydroplaning or individual suspension travel. Nominal width controls
wheel footprint/contact-area data and the full circumference via sidewall height;
width alone does not grant a linear grip multiplier. Existing wheel faults still
modify rolling resistance. Explicit tire coefficients replace the old nominal
wheel rolling factor while retaining its fault multiplier.

Maximum and sustained road-speed estimates search the usable forward gears with
the same RPM-dependent wheel-force calculation used while driving, bounded by
available shaft power, gearbox/driveline efficiency, tire circumference and RPM.
An overdrive ratio cannot provide peak engine power at every road speed. A full
load automatic chooses the gear with more wheel force, with hysteresis, instead
of staying in an economical overdrive that cannot overcome drag. Low-load shifts
retain the economical RPM strategy. Steady aerodynamic/rolling demand contributes
to engine load even when road speed matches the cruise target; CVTs and engine
sound/load state therefore do not drop to idle demand at high-speed equilibrium. Engine-off overview estimates no longer rely
on live running-engine RPM. Manual gears remain under player control.

Metric length and width now use each part's effective rotated footprint, matching
the physical/rendering geometry. The previous raw-size envelope could count a
fore-aft halfboard as excess width and inflate frontal area. Power ratings remain
engine-shaft ratings; neither tire fitment nor a benchmark applies a speed boost.

Vehicle JSON adds `front_tire` and `rear_tire`, each a wheel-part ID applied to
factory wheels during finalization. The forward half of the wheelbase uses the
front fitment; the rear half uses the rear fitment. Omission inherits, and empty
strings keep authored wheel parts. Finalization preserves the authored parts for
later inheritance/patching; export writes actual fitted wheel IDs. Fitment occurs
before driveline hardware and curb-mass ballast. Existing vehicles keep their
installed wheel IDs; new stock fitments apply to newly spawned vehicles.

The content supplies 62 complete wheel/tire assemblies, from 14- to 22-inch rims,
and eight compounds. Stable item and part IDs follow
`wheel_<width>_<aspect>r<rim>_<type>`. Both use `looks_like: wheel`; artists can
provide each item tile and `vp_<part_id>` without renderer changes. Loose-wheel
item dimensions are rounded overall inches for compatibility; part tire metadata
retains the precise rolling diameter. Tire widths and wheel masses remain data.

133 powered passenger-car, SUV, van and pickup definitions receive front/rear
fitments. Recognizable examples include the V8 sports sedan's staggered
255/35 R19 front and 275/35 R19 rear wheels, 225/40 R18 performance hatchback
wheels, the 3.7-litre sports coupe's 225/50 R18 front and 245/45 R18 rear wheels,
and the twin-turbo 3.0-litre coupe's 235/45 R17 front and 255/40 R17 rear wheels.
Generic bodies use representative contemporary sizing; optional production
packages are not claimed to describe every trim. The V8 sports sedan curb mass
is aligned with its 1830 kg reference instead of the smaller generic sedan.

Commercial garages (all three small layouts and the combined fuel/repair site)
and both car-dealer layouts have dedicated sheet-metal display racks stocked
from `automotive_tires_stock`. Street tires are common; slick, semi-slick and mud
variants are rarer. Stock appears in newly generated maps, without modifying
existing save locations or blocking their shop entrances.

Platform v1 `content.VehiclePart` accepts matching metadata as `wheel.tire` via
`VehiclePartWheelOptions` and `VehiclePartTireOptions`; supplying a wheel object
replaces inherited wheel-slot data. Tire dimensions are required in a supplied
tire table. `content.Vehicle` accepts the same `front_tire`/`rear_tire` IDs.
Detached part snapshots include `tire`, adding `overall_diameter_m` to the authored
metadata. Existing handles, capabilities and detached-copy rules remain in force.

Primary references for the geometry and example production fitments:

- [Bridgestone tire size and aspect ratio guide](https://www.bridgestoneamericas.com/en/company/safety/choosing-tires/determining-tire-size).
- [Tire Industry Association sidewall guide](https://www.tireindustry.org/resources/consumer-education/consumer-safety-overview/reading-a-tire-sidewall/).
- [Lexus GS F manufacturer information](https://pressroom.lexus.com/2016-lexus-gs-f-debut/).
- [Toyota Supra launch specification, wheels and tires](https://media.toyota.co.uk/wp-content/uploads/sites/5/pdf/Supra-Gen4-UK-launch-pack-1993.pdf).
- [Nissan 370Z brochure](https://www.nissan.co.za/content/dam/Nissan/za/brochures/370Z.pdf).
- [Volkswagen Golf/GTI specifications](https://www.volkswagen.com.au/idhub/content/dam/onehub_pkw/importers/au/pdfs/showroom-brochures-live/golf/MY24_Golf_Full_Brochure.pdf).
- [Ford Mustang wheel/tire specifications](https://www.fromtheroad.ford.com/content/dam/fordmediasite/us/en/library/2025/specs/2025_Mustang_Technical_Specs.pdf).

Manual acceptance should compare engine RPM and speed with both old generic and
new precisely sized wheels, manual/automatic/CVT gearboxes, and matched engine
condition/altitude. Check staggered factory wheels, fitment clearing/inheritance,
workshop installation, rain/loose-ground/ice traction and braking, and new shop
racks. Compare speeds with the same door, hood and luggage-lid state: open panels
increase drag. Static source/data review is not a measured top-speed result.

## Curb-mass calibration

Vehicle `curb_mass` targets the complete fueled prototype before occupants and
cargo. Installed components remain a lower bound; ballast fills a positive gap.
The workshop's mass display includes occupants and cargo. EU mass in running
order can include a 75 kg driver allowance, unlike curb/DIN mass.
Existing saved vehicles retain their saved ballast.

Road prototypes with `atlas_cabin_hvac` no longer also install the legacy
`integrated_cooler`. The latter emits local cold-air fields and waste heat,
which duplicated cabin cooling and added a second electronics-menu switch.
Their existing `curb_mass` targets remain in force: ballast is calculated after
the complete part list, so omitting the redundant 6 kg device increases the
available chassis ballast by the same amount when below the target. Inherited
engine/body variants receive that corrected part list too. Dedicated area
coolers on vehicles without cabin HVAC, including refrigerated cargo areas,
remain available. Existing saved vehicles retain their installed hardware.

## Small tubular frames

`xlframe_narrow` uses a 5-by-1 subtile footprint for bicycles and scooters.
`xlframe_small` and `foldxlframe_small` use 5-by-4 footprints for carts; the
five-subtile length preserves the original tandem/cart mounting intervals.
They retain the original frame items, installation requirements and directional
variants. Artists can supply `vp_xlframe_narrow`, `vp_xlframe_small` and
`vp_foldxlframe_small` with the usual variant suffixes; `looks_like` falls back to
the existing extra-light frame art. Structural sprites use their physical size
at eight subtiles per map tile, including remembered vehicle sprites. New
prototypes install these frames; existing installed frame IDs are preserved.

Oversized vehicle sprites retain their tileset offsets and transform around the
mount's ground-tile center. This keeps tall cart baskets and hand-truck plates
aligned with their wheels when scaled or turned, including diagonal headings.

Bare, unobstructed structural frames also provide standing positions on subtile
vehicles. Seats and aisles remain the preferred passenger anchors; removing a
seat leaves its frame usable for interior movement and boarding. Walls, windows
and engine hoods covering a frame prevent using it as a standing
position. Standing occupants retain their exact mount while the vehicle moves,
contribute to its mass and unboard when their support is removed. This applies
to existing saves without changing frame IDs or adding `BOARDABLE` to frames.

Subtile entry anchors belong to the requested map tile. Movement checks the
whole segment, including both endpoints and one subtile of clearance around
barriers. Closed doors still block when their mount is the passenger's current
anchor or their center lies behind the movement direction; open doors do not
cancel other walls on the same path. Door opening and lock checks remain in the
normal movement interaction.

Vehicle parts use location layers with semantic sublayers: interiors, hood/front
trunk covers, obstacle doors, quarterpanels/walls/windows, then lights. Both rear
quarterpanels therefore cover the luggage compartment and trunk door, headlights
cover hoods, and side doors cover seats for cardinal and diagonal headings. The
optional tileset `vehicle_z_order` overrides these defaults for the resolved
sprite and inherits into `additional_tiles` unless that state supplies its own.
All background pads in an effective layer draw before its foreground sprites.
Live and remembered vehicles share this drawing policy; roofs remain above
occupants. See `doc/TILESET.md` for the numeric layers and artwork lookup rules.

## Connected exhaust systems

New combustion-powered road prototypes receive flexible exhaust sections along
connected chassis mounts from each engine to the authored muffler/tailpipe
locations. A prototype without an outlet receives one at a rear chassis mount.
Front-, middle- and rear-mounted engines therefore use their actual positions.
Pure electric, pedal, aircraft and watercraft layouts are not given road exhausts.
An explicitly authored pipe layout is retained. Existing saved vehicles keep
their installed parts; installing a pipe enables the connected-exhaust model.

`exhaust_pipe` is a 75 cm, 900 g section; `exhaust_pipe_short` is a 50 cm, 600 g
section. `muffler_motorcycle` is a 2.5 kg silencer/tailpipe assembly used instead of
the full-size car muffler on single-track two-wheel prototypes. These masses are
game approximations. New hardware is installed before curb-mass ballast is
calculated, so its mass is included in the target rather than added twice.
All three items have crafting recipes and can be recovered from vehicles.

The `EXHAUST_PIPE` flag identifies flexible sections. Working sections connect
on the same deck when their mount separation fits their combined reach; a working
section must share the engine mount and the muffler mount. Broken, removed, fake
or carried parts do not complete a route. The installation orientation controls
the physical/rendered footprint; flex joints allow bends between nearby mounts.

A disconnected silencer no longer reduces that engine's noise. Exhaust vents
at the reachable pipe end, or at the engine when its first section is missing,
instead of being moved magically beyond the body. The driver receives a periodic
repair warning. Fumes use the existing smoke-field exposure mechanics, without a
separate CO concentration or hot-pipe fire simulation; missing pipes do not apply
an arbitrary engine-power penalty. Older saves without pipes retain legacy
exhaust routing, and cooler heat venting retains its existing muffler behavior.

Artists can provide `vp_exhaust_pipe`, `vp_exhaust_pipe_short` and
`vp_muffler_motorcycle`, including standard broken-state variants. The current
fallbacks are the existing pipe item and muffler vehicle art. Exhaust pipe and
muffler sprites use their physical 1/8-tile size; pipes support
longitudinal/transverse installation.

The exhaust-fume hazard follows the [CDC's vehicle exhaust guidance](https://www.cdc.gov/carbon-monoxide/about/index.html).
Noise and hot-exhaust placement are also described in the [Texas vehicle inspection manual](https://www.dps.texas.gov/internetforms/Forms/VI-87.pdf).
