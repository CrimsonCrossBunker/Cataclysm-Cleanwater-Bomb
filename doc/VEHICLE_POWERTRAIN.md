# Road vehicle powertrains and engine sound interfaces

Road vehicles now use engine RPM, a torque curve, wheel diameter and an installable
transmission. While controlling a vehicle, `-` shifts a manual transmission down
and `=` shifts it up. Downshifting from first selects neutral; upshifting selects
first again. A downshift that would mechanically over-rev an engine is refused.
AT, DCT and AMT shift automatically. CVT changes ratio continuously. The existing
reverse-driving controls select the reverse reduction. Clutch operation is assisted.
The driving speed display includes the current transmission, gear and engine RPM.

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
  "vehicle": "370Z Coupe 6MT",
  "transmission": "Japanese 6-speed MT",
  "source": "https://www.nissan.co.za/content/dam/Nissan/za/brochures/370Z.pdf"
}
```

Mass and time must be positive; time must be finite, and vehicle, transmission and
source must be nonempty. The 21 road-engine references identify the tested or
published vehicle configuration. Regional calibrations, approximate masses and
estimates are identified in `vehicle`; in particular, the Civic Si entry is a road
tester estimate and the Supra entry interpolates between two measured MPH results.
They are not silently relabelled manufacturer 0–100 km/h measurements. They do not
apply an acceleration multiplier or override vehicle mass. Benchmark names remain
data provenance; the in-game engine names retain displacement and configuration.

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

- [Nissan 370Z specifications](https://www.nissan.co.za/content/dam/Nissan/za/brochures/370Z.pdf): RPM limit and manual/automatic reductions.
- [BMW M340i specifications](https://www.press.bmwgroup.com/portugal/article/attachment/T0302059PT/440563): 275 kW/500 N·m engine, mass, acceleration and eight-speed ratios.
- [Lexus RC F specifications](https://media.lexus.co.uk/wp-content/uploads/sites/3/pdf/230707M-RC-F-Press-Pack.pdf): five-litre V8 reference.
- [Corvette Stingray specifications](https://media.chevrolet.com/content/dam/Media/documents/INTL/chevrolet/2019/vehicles/corvette-stingray/Tech-Data-Chevrolet-Corvette-Stingray.pdf): V8 benchmark and eight-speed ratios.
- [Audiokinetic vehicle-audio discussion](https://www.audiokinetic.com/en/blog/engine-sound-modeling-from-sampling-to-granular-synthesis-in-wwise/): RPM/load sample layering as an authoring reference.

Every road-engine benchmark carries its own source URL. References and simulation
results may differ with tyres, mass, drivetrain, fuel, altitude and launch procedure.
