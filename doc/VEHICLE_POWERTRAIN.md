# Road vehicle powertrains and engine sound interfaces

Road vehicles now use engine RPM, a torque curve, wheel diameter and an installable
transmission. While controlling a vehicle, `-` shifts a manual transmission down
and `=` shifts it up. Downshifting from first selects neutral; upshifting selects
first again. Downshifts that mechanically over-rev an engine warn the driver and
can damage it; a manual gearbox does not electronically refuse the shift.
AT, DCT and AMT shift automatically. CVT changes ratio continuously. The existing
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

Safe speed combines sustained available power, drag and top-ratio continuous RPM.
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
