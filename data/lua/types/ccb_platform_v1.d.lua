---@meta

-- LuaLS declarations for the CCB Lua-first Platform v1 bootstrap surface.
-- This is editor metadata. Do not require or copy it into runtime code.

---@class CcbPlatformResultError
---@field code string Stable fail-closed error code.
---@field message string Human-readable diagnostic.

---@class CcbResult
---@field ok boolean True only when `value` is present.
---@field value? any Detached value returned by the Platform operation.
---@field error? CcbPlatformResultError Present when the exact handle or value was rejected.

---@class GameId
---@field kind string Native typed-id kind.
---@field value string Stable string id.
---@field is_null fun(self: GameId): boolean
---@field is_valid fun(self: GameId): boolean
---@operator eq(GameId): boolean

---@class GameEnum
---@field kind string Native enum kind.
---@field name string Stable enum name.
---@field ordinal integer Native enum ordinal.
---@operator eq(GameEnum): boolean

---@class PointCoord
---@field origin string Coordinate origin tag.
---@field scale string Coordinate scale tag.
---@field type string Native coordinate type.
---@field x integer
---@field y integer
---@field xy fun(self: PointCoord): PointCoord
---@field add fun(self: PointCoord, other: PointCoord): PointCoord
---@field subtract fun(self: PointCoord, other: PointCoord): PointCoord
---@field scale_by fun(self: PointCoord, factor: integer): PointCoord
---@field compare fun(self: PointCoord, other: PointCoord): integer
---@field square_distance fun(self: PointCoord, other: PointCoord): integer
---Uses the game's square/trigonometric distance setting, retaining native float rounding and integer truncation; wide axes do not overflow native ints.
---@field game_distance fun(self: PointCoord, other: PointCoord): integer
---@field manhattan_distance fun(self: PointCoord, other: PointCoord): integer
---@field euclidean_distance fun(self: PointCoord, other: PointCoord): number
---@field project_to fun(self: PointCoord, scale: string): PointCoord
---@field project_remain fun(self: PointCoord, scale: string): PointCoord
---@field project_combine fun(self: PointCoord, remainder: PointCoord): PointCoord
---@field to fun(self: PointCoord, scale: string): PointCoord
---@operator add(PointCoord): PointCoord
---@operator sub(PointCoord): PointCoord
---@operator mul(integer): PointCoord
---@operator unm: PointCoord
---@operator eq(PointCoord): boolean

---@class TripointCoord: PointCoord
---@field game_distance fun(self: TripointCoord, other: TripointCoord): integer
---@field z integer
---@field xy fun(self: TripointCoord): PointCoord
---@field add fun(self: TripointCoord, other: TripointCoord): TripointCoord
---@field subtract fun(self: TripointCoord, other: TripointCoord): TripointCoord
---Reflects self around center (2 * center - self), retaining matching origin and scale.
---Uses wide intermediates; rejects mixed coordinate frames and out-of-range final axes.
---@field mirror_around fun(self: TripointCoord, center: TripointCoord): TripointCoord
---@field scale_by fun(self: TripointCoord, factor: integer): TripointCoord
---@field project_to fun(self: TripointCoord, scale: string): TripointCoord
---@field project_remain fun(self: TripointCoord, scale: string): TripointCoord
---@field project_combine fun(self: TripointCoord, remainder: TripointCoord): TripointCoord
---@field to fun(self: TripointCoord, scale: string): TripointCoord

---@class CcbCoordsApi
do
local CcbCoordsApi = {}

---@param x integer
---@param y integer
---@param z integer
---@return TripointCoord Absolute map-square coordinate.
function CcbCoordsApi.tripoint_abs_ms(x, y, z) end

---@param x integer
---@param y integer
---@param z integer
---@return TripointCoord Relative map-square offset.
function CcbCoordsApi.tripoint_rel_ms(x, y, z) end

---@param x integer
---@param y integer
---@param z integer
---@return TripointCoord Absolute overmap-terrain coordinate.
function CcbCoordsApi.tripoint_abs_omt(x, y, z) end

---@param x integer
---@param y integer
---@param z integer
---@return TripointCoord Relative overmap-terrain offset.
function CcbCoordsApi.tripoint_rel_omt(x, y, z) end

---@param value PointCoord|TripointCoord
---@param scale string Target coordinate scale.
---@return PointCoord|TripointCoord
function CcbCoordsApi.project_to(value, scale) end

---@class TimeDuration
---@field turns integer
---@field value integer
---@field display fun(self: TimeDuration): string
---@field compare fun(self: TimeDuration, other: TimeDuration): integer
---@field scale fun(self: TimeDuration, factor: number): TimeDuration
---@field divide fun(self: TimeDuration, divisor: number): TimeDuration
---@operator add(TimeDuration): TimeDuration
---@operator sub(TimeDuration): TimeDuration
---@operator mul(number): TimeDuration
---@operator div(number): TimeDuration
---@operator unm: TimeDuration
---@operator eq(TimeDuration): boolean

---@class TimePoint
---@field turn integer
---@field display fun(self: TimePoint): string
---@field compare fun(self: TimePoint, other: TimePoint): integer
---@field hour_of_day fun(self: TimePoint): integer
---@field minute_of_hour fun(self: TimePoint): integer
---@field second_of_minute fun(self: TimePoint): integer
---@field season fun(self: TimePoint): string
---@field moon_phase fun(self: TimePoint): string
---@field sunrise fun(self: TimePoint): TimePoint
---@field sunset fun(self: TimePoint): TimePoint
---@field is_dawn fun(self: TimePoint): boolean
---@field is_day fun(self: TimePoint): boolean
---@field is_dusk fun(self: TimePoint): boolean
---@field is_night fun(self: TimePoint): boolean
---@operator add(TimeDuration): TimePoint
---@operator sub(TimePoint|TimeDuration): TimeDuration|TimePoint
---@operator eq(TimePoint): boolean

---@class CcbTimeApi
local CcbTimeApi = {}

---@param value integer Whole units within the native signed-int turn range after conversion.
---@param unit string Supported native time unit.
---@return TimeDuration
function CcbTimeApi.duration(value, unit) end

---Convert fractional turns using native truncation toward zero; zero and negative values are preserved.
---Reject nonfinite values or a truncated result outside native signed-int bounds.
---@param turns number
---@return TimeDuration
function CcbTimeApi.duration_from_turns(turns) end

---@param turn integer Native signed-int turn.
---@return TimePoint
function CcbTimeApi.point(turn) end

---@return TimePoint Current native calendar time.
function CcbTimeApi.now() end

---@return TimePoint Native turn zero.
function CcbTimeApi.turn_zero() end

---@return TimePoint Native before-time-starts sentinel.
function CcbTimeApi.before_time_starts() end

---@return TimeDuration Native indefinitely-long duration, matching authored infinite durations.
function CcbTimeApi.infinite_duration() end

---@class UnitValue
---@field kind string Native unit kind.
---@field value number
---@field canonical_unit string
---@field is_integral boolean
---@field add fun(self: UnitValue, other: UnitValue): UnitValue
---@field subtract fun(self: UnitValue, other: UnitValue): UnitValue
---@field scale fun(self: UnitValue, factor: number): UnitValue
---@field compare fun(self: UnitValue, other: UnitValue): integer
---@operator add(UnitValue): UnitValue
---@operator sub(UnitValue): UnitValue
---@operator eq(UnitValue): boolean

---@class CcbCharacterNearbyOptions
---@field offset? integer
---@field limit? integer
---@field radius? integer

---@class CcbVehicleDefinitionQueryOptions
---@field offset? integer
---@field limit? integer
---@field query? string

---@class CcbVehiclePartPageOptions
---@field offset? integer
---@field limit? integer

---@class CcbVehicleStopOptions
---@field disable_cruise? boolean

---@class CcbVehicleValueOptions
---@field post_cataclysm? boolean

---@class CcbMissionQueryOptions
---@field offset? integer
---@field limit? integer
---@field status? string

---@class CcbMissionActiveOptions
---@field offset? integer Starting index from 0 through 1000000.
---@field limit? integer Page size from 1 through 256.

---@class CcbFactionQueryOptions
---@field offset? integer
---@field limit? integer
---@field query? string

---@class CcbFactionPolicyOptions
---@field consumes_food? boolean
---@field stealing? boolean

---@class CcbFactionRelationshipOptions
---@field kill_on_sight? boolean
---@field watch_your_back? boolean
---@field share_my_stuff? boolean
---@field guard_your_stuff? boolean
---@field lets_you_in? boolean

---@class CcbInventoryChoiceOptions
---@field title? string
---@field allow_cancel? boolean

---@class CcbInventoryGiveOptions
---@field birthday? TimePoint
---@field charges? integer

---@class CcbNpcQueryOptions
---@field offset? integer
---@field limit? integer
---@field query? string

---@class CcbCreatureNearbyOptions
---@field offset? integer
---@field limit? integer
---@field radius? integer

---@class GameHandle
---@field kind 'creature'|'item'|'vehicle'|'vehicle_part'|'camp'|'none' Broad native storage kind.
---@field subtype 'avatar'|'character'|'npc'|'monster'|'creature'|'item'|'vehicle'|'vehicle_part'|'camp' Diagnostic subtype hint; exact domain APIs validate the live subtype again.
---@field locator table<string, any> Bounded locator copied from native identity data.
---@field identity_generation integer Native identity generation; changes when the referenced object is replaced, relocated, unloaded, or retired.
---@field is_valid fun(self: GameHandle): boolean False after owner/runtime/world/entity invalidation.
---@field status fun(self: GameHandle): CcbResult Typed status with a fail-closed error when stale, dead, or destroyed.

---@class MapTileToken
---@field position TripointCoord Explicit absolute map-square position captured by this token.
---@field runtime_generation integer Lua Platform runtime generation bound at issuance.
---@field world_generation integer World generation bound at issuance.
---@field owner_generation integer Active map-token owner generation; changes on runtime/world/map reset.
---@field is_valid fun(self: MapTileToken): boolean False when the owner/runtime/world, z-level, bounds, or loaded bubble no longer match.

---@class OvermapTileToken
---@field position TripointCoord Explicit absolute overmap-terrain (`abs_omt`) position captured by this token.
---@field runtime_generation integer Lua Platform runtime generation bound at issuance.
---@field world_generation integer World generation bound at issuance.
---@field owner_generation integer Active overmap-token owner generation; changes when overmap token ownership is reset.
---@field is_valid fun(self: OvermapTileToken): boolean False after the owner/runtime/world or absolute OMT identity is invalidated.
---@field __tostring fun(self: OvermapTileToken): string Stable `OvermapTileToken<position:runtime:world:owner>` identity string.
---@operator eq(OvermapTileToken): boolean Equality compares the absolute OMT position and runtime/world/owner identity generations.

---@class CcbMapTileSnapshot
---@field position TripointCoord Explicit absolute map-square position.
---@field terrain GameId GameId<terrain> at the tile.
---@field terrain_name string Detached terrain name.
---@field furniture? GameId GameId<furniture>, absent when the tile has no furniture.
---@field furniture_name? string Detached furniture name.
---@field trap? GameId GameId<trap>, absent when the tile has no trap.
---@field trap_name? string Detached trap name.
---@field trap_benign? boolean Whether the detached trap is benign.
---@field fields table<string, any> Bounded detached field page.
---@field signage string Bounded detached signage text.
---@field signage_truncated boolean True when signage exceeded the requested bound.
---@field vehicle_part table<string, any> Detached vehicle-part snapshot; `present` is false when absent.
---@field item_count integer Number of items currently on the tile.
---@field revision integer Platform map mutation revision for compare-and-swap edits.

---@class CcbMapTileFieldChange
---@field id GameId GameId<field>.
---@field intensity? integer Bounded native field intensity.
---@field age? TimeDuration Bounded field age.
---@field hit_player? boolean Unsupported by services.map.edit; retained only for explicit rejection diagnostics.
---@field remove? boolean Remove this field instead of adding/updating it.

---@class CcbMapTileChanges
---@field terrain? GameId GameId<terrain> replacement.
---@field furniture? GameId|table<string, boolean|GameId> Replacement or `{ clear = true }`.
---@field furniture_clear? boolean Clear furniture when true.
---@field trap? GameId|table<string, boolean|GameId> Replacement or `{ clear = true }`.
---@field trap_clear? boolean Clear trap when true.
---@field field? CcbMapTileFieldChange|CcbMapTileFieldChange[] One field change or a dense array.
---@field fields? CcbMapTileFieldChange|CcbMapTileFieldChange[] Dense field changes.
---@field remove_field? GameId|GameId[] One field id or a dense array of field ids.

---@class CcbMapSnapshotOptions
---@field field_limit? integer Maximum detached fields returned, from 0 through 128.
---@field signage_limit? integer Maximum signage bytes returned, from 0 through 4096.

---@class CcbMapApi
local CcbMapApi = {}

---@param position TripointCoord Explicit absolute map-square coordinate; local/OMT/raw tables are rejected.
---@return CcbResult result `value` is a generation-bound MapTileToken.
function CcbMapApi.tile(position) end

---@param tile MapTileToken Exact token for a currently loaded map tile.
---@param options? CcbMapSnapshotOptions Bounded detached snapshot limits.
---@return CcbResult result `value` is a CcbMapTileSnapshot.
function CcbMapApi.snapshot(tile, options) end

---@param tile MapTileToken Exact token for a currently loaded map tile.
---@param expected_revision integer Platform map revision captured by a prior snapshot.
---@param changes CcbMapTileChanges Bounded tile-state changes; emit/event state is not accepted.
---@return CcbResult result `value` is the committed CcbMapTileSnapshot.
function CcbMapApi.edit(tile, expected_revision, changes) end

---@param tile MapTileToken Exact token for a currently loaded map tile.
---@param expected_revision integer Map revision captured by a prior snapshot.
---@param trap GameId GameId<trap> Native trap id to apply through `map::trap_set`.
---Calls the native setter even when the same trap id is already present; built-in terrain traps keep native no-op behavior.
---@return CcbResult result `value` is the resulting CcbMapTileSnapshot.
function CcbMapApi.trap_set(tile, expected_revision, trap) end

---@class CcbWorldPointsNearbyOptions
---@field min_radius? integer Nonnegative map-square radius; native maximum is 1000.
---@field max_radius? integer Nonnegative map-square radius; native maximum is 1000.
---@field offset? integer Nonnegative page offset; native maximum is 1,000,000.
---@field limit? integer Nonnegative page size; native maximum is 1024.

---@class CcbWorldNearbyPoint
---@field position TripointCoord Absolute map-square position.
---@field distance integer Chebyshev distance from the requested origin.

---@class CcbWorldNearbyPointsPage
---@field items CcbWorldNearbyPoint[] Dense one-based page of points.
---@field origin TripointCoord Absolute map-square origin.
---@field min_radius integer Effective minimum radius.
---@field max_radius integer Effective maximum radius.
---@field offset integer Effective page offset.
---@field limit integer Effective page size.
---@field total integer Total matching points before paging.
---@field returned integer Number of points in this page.
---@field has_more boolean Whether another page is available.

---@class CcbWorldLocationRevertResult
---@field position TripointCoord Absolute overmap-terrain position whose four submaps were snapshotted.
---@field when TimePoint Scheduled event time.
---@field key? string Constant event key; omitted when a provider is supplied.
---@field keys string[] Four event keys in submap x-then-y order.
---@field events integer Number of scheduled submap events; currently four.

---@class CcbWorldLocationCopyResult
---@field source TripointCoord Absolute overmap-terrain snapshot source.
---@field destination TripointCoord Absolute overmap-terrain copy destination.
---@field when TimePoint Scheduled event time.
---@field key? string Constant event key; omitted when a provider is supplied.
---@field keys string[] Four event keys in submap x-then-y order.
---@field events integer Number of scheduled submap events; currently four.

---@class CcbWorldApi
local CcbWorldApi = {}

---@param position TripointCoord Reality-bubble map-square or submap position.
---@return TripointCoord position Absolute position with the same scale.
function CcbWorldApi.to_absolute(position) end

---@param position TripointCoord Absolute map-square or submap position.
---@return TripointCoord position Reality-bubble position with the same scale.
function CcbWorldApi.to_bubble(position) end

---Remove the placed trap from the loaded map square through native trap removal.
---@param position TripointCoord Absolute map-square position.
function CcbWorldApi.remove_trap(position) end

---@class CcbWorldSpawnedItem
---@field handle GameHandle Generation-bound handle for the spawned map item.
---@field uid integer Native item instance uid.
---@field id GameId GameId<item> for the spawned item.
---@field name string Localized native item name.
---@field charges integer Native charge count reported for the spawned instance.

---@class CcbWorldSpawnItemResult
---@field id GameId GameId<item> requested for spawning.
---@field requested integer Requested charge count or instance count.
---@field added integer Charges or item instances added to the map.
---@field rejected integer Requested quantity not added.
---@field count_by_charges boolean Whether the item is counted by charges.
---@field instances integer Number of item handles returned.
---@field items CcbWorldSpawnedItem[] Dense one-based handles for added map items.

---@param position TripointCoord Explicit absolute map-square coordinate in the loaded map.
---@param id GameId GameId<item> identifying the item to create.
---@param quantity integer Positive quantity up to 1,000,000; non-charge items are limited to 100 instances per call.
---@param allow_overflow? boolean Allow native placement on nearby tiles when the requested tile cannot receive the item. Defaults to false.
---@param flags? GameId[] Dense GameId<json_flag> array applied to the item before placement and stacking.
--- Non-charge items receive native default ammo, and items with PRESERVE_SPAWN_LOC retain this position.
---@return CcbResult result `value` is a CcbWorldSpawnItemResult.
function CcbWorldApi.spawn_item(position, id, quantity, allow_overflow, flags) end

---@param origin TripointCoord Explicit absolute map-square coordinate.
---@param options? CcbWorldPointsNearbyOptions Bounded result page options.
---@return CcbWorldNearbyPointsPage
function CcbWorldApi.points_nearby(origin, options) end

---@class CcbWorldLocationSelector
---@field kind string Native selector kind: terrain, furniture, field, trap, monster, species, npc, or zone.
---@field id? GameId Optional id whose kind must match `kind`.

---@class CcbWorldFindLocationOptions
---@field min_radius? integer Nonnegative random-placement radius; native maximum is 1000.
---@field max_radius? integer Nonnegative random-placement radius; native maximum is 1000.
---@field target_min_radius? integer Nonnegative minimum selector distance; native maximum is 1000.
---@field target_max_radius? integer Nonnegative maximum selector distance; native maximum is 1000.
---@field distance_origin? TripointCoord Absolute map-square position used for the selector's minimum-distance exclusion; defaults to origin. Does not move the search area or random-placement anchor.
---@field outdoor_only? boolean Require an outdoor random-placement result.
---@field passable_only? boolean Require a passable random-placement result.
---@field allow_unloaded_candidates? boolean Allow random positions beyond the selected map's bounds. Defaults to false.

---@class CcbWorldFindLocationResult
---@field found boolean Whether a location was found.
---@field selector string Effective selector kind.
---@field distant_map boolean Whether the lookup loaded a detached map.
---@field origin TripointCoord Requested absolute map-square origin.
---@field reason? string Failure reason when found is false.
---@field anchor? TripointCoord Selected selector anchor before random placement.
---@field position? TripointCoord Final absolute map-square position; present when found is true.
---@field distance_from_origin? integer Chebyshev distance from the requested origin.

---@param origin TripointCoord Explicit absolute map-square origin.
---@param selector? CcbWorldLocationSelector Typed selector and optional matching GameId. Nil skips selector lookup while preserving native detached map loading.
---@param options? CcbWorldFindLocationOptions Bounded search and random-placement options.
---@return CcbWorldFindLocationResult
function CcbWorldApi.find_location(origin, selector, options) end

---@class CcbWorldTransformRadiusOptions
---@field delay? TimeDuration Non-negative delay up to 10000 days; zero applies immediately.
---@field key? string Optional timed-event key, at most 256 UTF-8 bytes.

---@class CcbWorldTransformRadiusResult
---@field position TripointCoord Explicit absolute map-square center supplied to the operation.
---@field radius integer Integer trig-distance radius from 0 through 60.
---@field transform GameId GameId<terrain_furniture_transform> used by the native transform.
---@field scheduled boolean Whether the operation was queued as a timed event.
---@field when? TimePoint Scheduled time when `scheduled` is true.
---@field key? string Timed-event key when `scheduled` is true.

---@param position TripointCoord Explicit absolute map-square center; actor selection is the caller's responsibility.
---@param radius integer Integer native radius from 0 through 60.
---@param transform GameId Valid GameId<terrain_furniture_transform>.
---@param options? CcbWorldTransformRadiusOptions Optional native delay and timed-event key.
--- Applies the registered native terrain/furniture transform across the radius. Weighted transform outcomes use the native RNG; the Platform call preserves that behavior.
---@return CcbResult result `value` is a CcbWorldTransformRadiusResult.
function CcbWorldApi.transform_radius(position, radius, transform, options) end

---@param position TripointCoord Explicit absolute overmap-terrain coordinate.
---@param delay TimeDuration Full native signed-int turn range, including zero and negative delays.
---@param key? string|fun():string Raw event key (nil means empty), or synchronous provider called once for each of four submaps.
--- Fixes the due time before loading/generating the OMT: current time plus delay plus one second, saturated at native time-point limits.
--- Takes each submap snapshot before calling its provider in x-then-y order; providers are never retained.
--- Native recovery restores terrain, furniture, traps, ground items, growth timestamps, finite liquid charges and cosmetics; pending snapshots persist in world data.
--- A failing or non-string provider can leave events already queued by earlier calls; this operation is not transactional.
---@return CcbResult result `value` is a CcbWorldLocationRevertResult.
function CcbWorldApi.schedule_location_revert(position, delay, key) end

---@param source TripointCoord Explicit absolute overmap-terrain snapshot source.
--- Its four submaps must already exist or be loadable; missing source submaps are not generated.
---@param destination TripointCoord Explicit absolute overmap-terrain copy destination.
---@param delay TimeDuration Any native signed-int turn delay, including zero, negative, and `INDEFINITELY_LONG_DURATION`.
--- Fixes due time before destination generation, including the native one-second offset and saturation at `time_point` limits.
---@param key? string|fun():string Raw key (nil means empty), or synchronous provider evaluated separately for each submap.
--- Generates the destination first; owns and relocates each source snapshot before calling its provider in x-then-y order.
--- Providers are never retained. Their errors or non-string results can leave earlier events queued; the operation is not transactional.
--- On success copies the translocator and invalidates the destination map cache after all four events are queued.
---@return CcbResult result `value` is a CcbWorldLocationCopyResult.
function CcbWorldApi.schedule_location_copy(source, destination, delay, key) end

---@class CcbWorldPlaceNameOverrideResult
---@field name string Queued display name, preserving all source bytes.
---@field when TimePoint Native due time for the queued override.
---@field key string Native event key.

---Queue a native place-name override. Translate authored text before calling if needed.
---@param name string Display text; empty, NUL and arbitrary-length strings are valid.
---@param duration TimeDuration Any native signed-int duration, including zero and negative values.
---Due time includes the native one-second offset and saturates only beyond the time_point range.
---@param key? string Native event key; empty, NUL and arbitrary-length strings are valid.
---@return CcbResult result `value` is a CcbWorldPlaceNameOverrideResult.
function CcbWorldApi.override_place_name(name, duration, key) end

---@class CcbWorldRescheduleEventsResult
---@field key string Native event key that was matched.
---@field matched integer Number of queued timed events with this exact key.
---@field when TimePoint Due time assigned to matching events, also returned when none matched.

---@param key string Exact native timed-event key; empty and arbitrary-length keys are valid.
---@param delay TimeDuration Any native signed-int turn delay, including zero, negative, and `INDEFINITELY_LONG_DURATION`.
--- Due time uses the native unoffset retime formula and saturates only beyond the `time_point` range.
---@return CcbResult result `value` is a CcbWorldRescheduleEventsResult.
function CcbWorldApi.reschedule_events(key, delay) end

---@class CcbOvermapTileSnapshot
---@field position TripointCoord Explicit absolute overmap-terrain (`abs_omt`) position.
---@field exists boolean Whether the overmap tile currently exists in the loaded buffer.
---@field epoch integer Current overmap mutation epoch.
---@field revision integer Compare-and-swap revision for this overmap tile.
---@field terrain? GameId GameId<overmap_terrain> at the tile; present when exists is true.
---@field terrain_type? string Native overmap-terrain type id; present when exists is true.
---@field name? string Full native terrain name; present when exists is true.
---@field visible_name? string Terrain name at the tile's current vision level; present when exists is true.
---@field mapgen_id? string Native mapgen id; present when exists is true.
---@field rotation? integer Native terrain rotation; present when exists is true.
---@field linear? boolean Whether the terrain is linear; present when exists is true.
---@field rotatable? boolean Whether the terrain is rotatable; present when exists is true.
---@field vision? GameEnum GameEnum<OmVisionLevel>; present when exists is true.
---@field seen? boolean Whether the tile has been seen; present when exists is true.
---@field explored? boolean Whether the tile has been explored; present when exists is true.
---@field note? string Bounded note text, or nil when no note exists.
---@field note_truncated? boolean Whether the returned note exceeded the native bound.
---@field note_dangerous? boolean Whether the tile note is marked dangerous.
---@field note_danger_radius? integer Native note-danger radius, or -1 when not dangerous.
---@field generated? boolean Whether the OMT has been map-generated; present when exists is true.
---@field has_extra? boolean Whether the tile has an overmap extra; present when exists is true.
---@field extra? string Overmap extra id, or nil when no extra exists.
---@field has_camp? boolean Whether a camp exists at this position; present when exists is true.
---@field has_vehicle? boolean Whether a vehicle exists at this position; present when exists is true.

---@class CcbOvermapNoteValueChange
---@field value string Note value; this shape is mutually exclusive with `clear`.

---@class CcbOvermapNoteClearChange
---@field clear true Clear the note; `clear` must be exactly true and is mutually exclusive with `value`.

---@alias CcbOvermapNoteChange CcbOvermapNoteValueChange|CcbOvermapNoteClearChange

---@class CcbOvermapNoteDangerChange
---@field dangerous boolean Whether the note is dangerous.
---@field radius integer Note-danger radius in the native 0..100 range.

---@class CcbOvermapTileChanges
---@field set_terrain? GameId GameId<overmap_terrain> replacement.
---@field set_seen? GameEnum GameEnum<OmVisionLevel> replacement.
---@field set_explored? boolean Replacement explored state.
---@field set_note? CcbOvermapNoteChange Exactly `{ value = string }` or `{ clear = true }`.
---@field set_note_danger? CcbOvermapNoteDangerChange Exactly `{ dangerous = boolean, radius = integer }`.

---@class CcbOvermapEditResult
---@field accepted boolean True when the edit was accepted.
---@field changed boolean Whether the edit changed native overmap state.
---@field position TripointCoord Explicit absolute overmap-terrain (`abs_omt`) position.
---@field epoch integer Current overmap mutation epoch after the edit.
---@field previous_revision integer Tile revision before the edit.
---@field revision integer Tile revision after the edit.
---@field snapshot CcbOvermapTileSnapshot Committed detached tile snapshot.

---@class CcbOvermapApi
local CcbOvermapApi = {}

---@param position TripointCoord Explicit absolute overmap-terrain (`abs_omt`) coordinate; local/map-square/raw tables are rejected.
---@return CcbResult result `value` is a generation-bound OvermapTileToken.
function CcbOvermapApi.tile_token(position) end

---@param token OvermapTileToken Exact token for the requested overmap tile.
---@return CcbResult result `value` is a CcbOvermapTileSnapshot.
function CcbOvermapApi.snapshot(token) end

---@param token OvermapTileToken Exact token for the requested overmap tile.
---@param expected_revision integer Tile revision captured by a prior snapshot.
---@param changes CcbOvermapTileChanges Bounded overmap-tile changes.
---@return CcbResult result `value` is a CcbOvermapEditResult.
function CcbOvermapApi.edit(token, expected_revision, changes) end

---@class CcbOvermapTargetSelector
---@field terrain string|GameId Static overmap terrain text or GameId<overmap_terrain>; the empty string skips searching.
---@field match? GameEnum GameEnum<OtMatchType>; defaults to the native mission target match type, `type`.

---@class CcbOvermapTargetOptions
---@field special? GameId Restrict matches to a registered GameId<overmap_special>; an already placed globally unique special uses the native global lookup.
---@field create_special? boolean Attempt native special placement when a search misses; defaults to false and requires special. Each attempt requires an active writable runtime callback; successful placement is followed by a closest-match search.
---@field random? boolean Use native random selection instead of closest selection; defaults to false.
---@field unseen_only? boolean Exclude locations already seen on the overmap. Defaults to false.
---@field fallback_to_origin? boolean Use the search origin on a miss. When false, a miss returns nil before applying an offset. Defaults to true.
---@field search_range? number Raw native search range; defaults to three OMAPX. Values truncate toward zero. Zero uses the native mode-specific default.
---@field min_distance? number Native minimum distance; defaults to zero. Values truncate toward zero.
---@field z? number Replace the search origin z before searching; native matching still considers every legal overmap z level. Values truncate toward zero.
---@field offset? TripointCoord Relative overmap-terrain offset applied after selection, including when no match returns the origin.

---@param origin TripointCoord Explicit absolute overmap-terrain (`abs_omt`) search origin.
---@param selector CcbOvermapTargetSelector|string|GameId Static terrain selector; string and GameId forms default to native match type `type`.
---@param options? CcbOvermapTargetOptions
---@return TripointCoord|nil Selected absolute OMT with `offset` applied. A miss uses the origin by default, or nil if fallback_to_origin is false. The retry may generate overmaps and needs an active runtime callback.
function CcbOvermapApi.find_target(origin, selector, options) end

---@class CcbOvermapRevealResult
---@field scanned integer Number of positions inspected inside the square radius.
---@field existing integer Number of existing overmap tiles found.
---@field changed integer Number of tiles whose vision level changed.
---@field radius integer Accepted radius in the native 0..30 range.
---@field vision GameEnum GameEnum<OmVisionLevel> set on existing tiles.
---@field existing_only boolean True; missing overmap tiles are not generated.

---@param center TripointCoord Explicit absolute overmap-terrain center.
---@param radius integer Nonnegative square reveal radius from 0 through 30.
---@return CcbResult result `value` is a CcbOvermapRevealResult.
function CcbOvermapApi.reveal(center, radius) end

---@param center TripointCoord Explicit absolute overmap-terrain center.
---@param radius integer Nonnegative native reveal radius, bounded to 0..36. Uses native CIRCLEDIST-aware geometry and may lazily create missing overmaps.
---@return boolean True when native overmap_buffer.reveal changes at least one tile's vision level.
function CcbOvermapApi.reveal_native(center, radius) end

---@param start_abs_omt TripointCoord Explicit absolute overmap-terrain route start; local, map-square, and raw coordinates are rejected.
---@param end_abs_omt TripointCoord Explicit absolute overmap-terrain route destination; native routing uses its x/y and stays on the start z-level.
---@param radius integer Per-path-node radius passed to native reveal (CIRCLEDIST-aware), bounded to 0..30.
---@param road_only boolean When true, reject terrain outside the connection guessed at the start; when false, penalize off-connection terrain and reject rivers.
---@return boolean True when native route search found a path, even if its tiles were already fully revealed; false when the source has no connection or no route was found. Search may lazily load or generate overmap terrain.
function CcbOvermapApi.reveal_route(start_abs_omt, end_abs_omt, radius, road_only) end

---@param position TripointCoord Explicit absolute overmap-terrain position.
---@param terrain_id string Native terrain text (1..256 UTF-8 bytes, without control characters) compared with `oter_no_dir_or_connections`; this query may lazily load or create/populate its overmap.
---@return boolean True when the normalized native terrain id equals `terrain_id`.
function CcbOvermapApi.matches_terrain(position, terrain_id) end

---@param position TripointCoord Explicit absolute overmap-terrain position.
---@param location_id string Native location text (1..256 UTF-8 bytes, without control characters), `FACTION_CAMP_ANY`, or `FACTION_CAMP_START`; this query may lazily load or create/populate its overmap.
---@return boolean Exact-tile location match used by native at-location conditions.
function CcbOvermapApi.matches_location(position, location_id) end

---@param origin TripointCoord Explicit absolute overmap-terrain origin.
---@param location_id string Native location text (1..256 UTF-8 bytes, without control characters), `FACTION_CAMP_ANY`, or `FACTION_CAMP_START`.
---@param radius integer Nonnegative square radius from 0 through 30.
---@return boolean Native `u_near_om_location` / `npc_near_om_location` result, preserving candidate order and origin mapgen-argument lookups.
function CcbOvermapApi.matches_location_near(origin, location_id, radius) end

---@param position TripointCoord Explicit absolute overmap-terrain (`abs_omt`) coordinate.
---@return boolean True when every monster group at this overmap tile is safe.
function CcbOvermapApi.is_safe(position) end

---@class CcbHandlesApi
local CcbHandlesApi = {}

---@return GameHandle
function CcbHandlesApi.avatar() end

---@class ModDefinitionOptions
---@field data_path? string Native and ordered content directory relative to the Mod root. The entry and its modules resolve from the Mod root.
---@field id? string Stable 1-256-byte Mod id without `#`; defaults to the root directory name when omitted.
---@field name? string|LocalizedText 1-512-byte display name; defaults to the resolved Mod id.
---@field version? string 1-128-byte author-defined Mod version.
---@field entry? string Root-relative entry path of at most 4096 bytes; defaults to main.lua. A Mod declaring static data files or world options can omit main.lua.
---@field load_with_data? boolean Execute the static entry in native Mod and companion order during world loading.
---@field ordered_data_files? boolean Load .data.lua static definition files among JSON files under the Mod's data directory and active companion directories. The regular entry keeps its usual phase.
---@field dependencies? string[] Dense one-based array of at most 256 unique stable Mod ids loaded before this Mod.
---@field authors? string[] Dense one-based array of unique author names.
---@field description? string|LocalizedText Player-facing Mod description of at most 4096 bytes.
---@field category? string Existing Mod-list category id.
---@field core? boolean Whether this is a core Mod.
---@field conflicts? string[] Stable Mod IDs incompatible with this Mod.
---@field maintainers? string[] Maintainer names.
---@field loading_images? string[] Loading image filenames relative to the Mod tree.
---@field disable_other_loading_screens? boolean Use this Mod's loading images in place of other loading screens.
---@field obsolete? boolean Keep the Mod available to existing saves only.
---@field world_options? table<string, boolean|number|string> World or external options applied after this Mod's JSON and before the next Mod. Later Mod and interaction overrides retain priority.
---@field interaction_world_options? table<string, table<string, boolean|number|string>> Options keyed by active companion Mod id; applied after the JSON for that companion in native interaction order.

---@class ModDefinition
---@field data_path string
---@field load_with_data boolean
---@field ordered_data_files boolean
---@field id string
---@field name string
---@field version string
---@field entry string
---@field dependencies string[]
---@field authors string[]
---@field description string
---@field category string
---@field core boolean
---@field conflicts string[]
---@field maintainers string[]
---@field loading_images string[]
---@field disable_other_loading_screens boolean
---@field obsolete boolean
---@field world_options table<string, boolean|number|string>
---@field interaction_world_options table<string, table<string, boolean|number|string>>
local ModDefinition = {}

---@class CcbPlatformBubbleMapSquarePayload
---@field coordinate_space 'bub_ms' Literal native space tag.
---@field x integer Bubble map-square x coordinate.
---@field y integer Bubble map-square y coordinate.
---@field z integer Bubble map-square z coordinate.

---@class CcbPlatformAbsoluteMapSquarePayload
---@field coordinate_space 'abs_ms' Literal native space tag.
---@field x integer Absolute map-square x coordinate.
---@field y integer Absolute map-square y coordinate.
---@field z integer Absolute map-square z coordinate.

---Immutable deferred translation value for native text fields declared to accept it.
---Each field declaration determines whether plural text is accepted. Plain strings retain that field's existing behavior.
---@class LocalizedText

---@class ItemChargedQualityOptions
---@field id string Existing native tool quality ID.
---@field level integer Signed native quality level.
---@field speed? number Positive native speed multiplier. Defaults to one.

---@class ItemMeleeAccuracyOptions
---@field grip? 'bad'|'none'|'solid'|'weapon' Defaults to weapon.
---@field length? 'hand'|'short'|'long' Defaults to hand.
---@field surface? 'point'|'line'|'any'|'every' Defaults to any.
---@field balance? 'clumsy'|'uneven'|'neutral'|'good' Defaults to neutral.

---@class ItemDefinitionOptions
---@field id string Stable item type id.
---@field abstract? boolean Register an inheritance template without creating an item that can spawn.
---@field copy_from? string Existing item id used as the patch base. A replacement may use its own id to copy the preceding native definition.
---@field name? string|LocalizedText Display name; defaults to id. Explicit plural text supplies counted names.
---@field description? string|LocalizedText Player-facing description; plural text is rejected.
---@field symbol? string Map symbol; defaults to `?`.
---@field color? string Native color id.
---@field color_grading_mask? CcbColorGradingMask Omit to inherit from `copy_from`; `{}` sets an identity mask.
---@field category? string Native item-category id.
---@field looks_like? string Tileset key used for presentation fallback; need not identify a registered item.
---@field ascii_picture? string Native ASCII art id for the item.
---@field snippet_category? string Snippet category from which the item draws descriptions.
---@field variant_kind? 'generic'|'gun'|'drug' Selects the category of the native item-variant option.
---@field melee_to_hit? integer Native melee accuracy modifier.
---@field melee_accuracy? ItemMeleeAccuracyOptions Compute to-hit from the native melee profile. Supply either melee_accuracy or melee_to_hit.
---@field electronic_size_kb? integer Native electronic file size in kilobytes.
---@field countdown_turns? integer Native countdown interval for a newly created item. Zero disables an inherited interval.
---@field stackable? boolean Whether identical items combine into a stack.
---@field stack_size? integer Positive number of units represented by the item's volume.
---@field light? integer Native light emission.
---@field max_worn? integer Native per-type wear limit.
---@field insulation? number Native item insulation factor.
---@field display_type? 'DEFAULT'|'BY_WEIGHT'|'BY_VOLUME'|'BY_LENGTH' Native presentation units.
---@field phase? 'null'|'solid'|'liquid'|'gas'|'plasma' Physical phase. Fresh liquids use the game's smart display default when no display type is specified.
---@field fall_damage_reduction? integer Native fall damage reduction when landing on this item.
---@field repair_like? string Item type used to resolve repair tools for this item.
---@field source_monster? string Native monster type used as the source of a corpse.
---@field capture_capacity? 'TINY'|'SMALL'|'MEDIUM'|'LARGE'|'HUGE' Maximum creature size for native capture actions, including vehicle carriers.
---@field field_emissions? string[] Replace the native field emission IDs used while this item processes.
---@field repair_materials? string[] Replace the native material IDs used to resolve compatible repair tools.
---@field expand_snippets? boolean Expand description snippet tags when the item is created.
---@field techniques? string[] Replace the item's martial technique list.
---@field remove_techniques? string[] Remove these existing martial techniques after applying replacements.
---@field weapon_categories? string[] Replace the item's weapon categories.
---@field replace_qualities? boolean Clear inherited tool qualities before applying staged qualities.
---@field charged_qualities? ItemChargedQualityOptions[] Replace tool qualities that require power. An empty array clears the inherited list.
---@field remove_qualities? string[] Remove these existing tool qualities after applying staged qualities and adjustments.
---@field replace_pockets? boolean Clear inherited pockets before applying staged pockets.
---@field minimum_skills? table<string, integer> Replace native skill requirements by skill ID.
---@field throwing_recovery_chance? integer Native recovery probability after a throw, from 0 to 100.
---@field default_container? string Default package item id; `null` explicitly disables inherited packaging.
---@field mass_grams? integer Non-negative mass in grams.
---@field mass_milligrams? integer Non-negative native signed-64-bit mass in milligrams; cannot be combined with mass_grams in one constructor.
---@field volume_ml? integer Non-negative volume in milliliters.
---@field longest_side_mm? integer Longest side in millimeters. Omit to inherit; -1 derives length from volume.
---@field price_cents? integer Non-negative pre-Cataclysm price in cents.
---@field price_postapoc_cents? integer Non-negative post-Cataclysm price in cents.
---@field magazine_capacity? integer Positive legacy magazine capacity, independent of per-ammo pocket restrictions.

---@class ItemDefinition
---@field id string
local ItemDefinition = {}

---@param grams integer
---@return ItemDefinition self
function ItemDefinition:mass_grams(grams) end

---@param milligrams integer Non-negative native signed-64-bit mass. Replaces any previously staged gram mass.
---@return ItemDefinition self
function ItemDefinition:mass_milligrams(milligrams) end

---@param milliliters integer
---@return ItemDefinition self
function ItemDefinition:volume_ml(milliliters) end

---@param cents integer
---@return ItemDefinition self
function ItemDefinition:price_cents(cents) end

---@param cents integer
---@return ItemDefinition self
function ItemDefinition:price_postapoc_cents(cents) end

---@param damage_type string
---@param amount number
---@return ItemDefinition self
function ItemDefinition:melee_damage(damage_type, amount) end

---Clear inherited and staged melee damage. Add replacement values with melee_damage.
---@return ItemDefinition self
function ItemDefinition:clear_melee_damage() end

---@class ItemDamageEntry
---@field type string Native damage type ID.
---@field amount? number Base damage, defaults to zero.
---@field armor_penetration? number Flat penetration, defaults to zero.
---@field armor_multiplier? number Armor multiplier, defaults to one.
---@field damage_multiplier? number Damage multiplier, defaults to one.
---@field constant_armor_multiplier? number Unconditional armor multiplier, defaults to one.
---@field constant_damage_multiplier? number Unconditional damage multiplier, defaults to one.

---Replace the native throwing damage profile. An empty list restores native default derivation.
---@param entries ItemDamageEntry[] Ordered damage entries. Native rules combine repeated types.
---@return ItemDefinition self
function ItemDefinition:throwing_damage(entries) end

---@class ItemThrowCorrection
---@field required_flags? string[][] Each inner list is a conjunction. A projectile can match any clause or an ammunition type below.
---@field allowed_ammo? string[] Native ammunition-type IDs.
---@field min_mass_milligrams? integer Minimum mass of a single projectile.
---@field max_mass_milligrams? integer Maximum mass of a single projectile.
---@field max_volume_ml? integer Maximum volume of a single projectile.
---@field max_length_mm? integer Maximum length of the projectile.
---@field full_bonus_skill? integer Throwing skill required for the full beneficial multiplier.
---@field damage_multiplier? number Defaults to one.
---@field range_multiplier? number Defaults to one.
---@field stamina_multiplier? number Defaults to one.
---@field dispersion_multiplier? number Defaults to one.
---@field speed_multiplier? number Defaults to one.
---@field weight_multiplier? number Defaults to one.

---Set a complete throwing correction for compatible projectiles while this item is wielded. Pass nil to clear an inherited profile.
---@param options? ItemThrowCorrection
---@return ItemDefinition self
function ItemDefinition:throw_correction(options) end

---@class ItemNumericAdjustment
---@field factor? number Positive multiplier. Choose this or offset.
---@field offset? integer Additive change in the field's native units.

---@class ItemMeasurementChanges
---@field mass_milligrams? ItemNumericAdjustment
---@field volume_ml? ItemNumericAdjustment
---@field longest_side_mm? ItemNumericAdjustment
---@field price_cents? ItemNumericAdjustment
---@field price_postapoc_cents? ItemNumericAdjustment
---@field melee_to_hit? ItemNumericAdjustment

---Adjust the inherited or explicitly set measurements before material substitutions. Scaled values truncate to native integer units.
---@param changes ItemMeasurementChanges
---@return ItemDefinition
function ItemDefinition:adjust_measurements(changes) end

---@class ItemMeleeDamageChanges
---@field factors? table<string, number> Multipliers keyed by damage type. Omitted types default to one.
---@field bonuses? table<string, number> Additive changes keyed by damage type. Omitted types default to zero.

---Apply damage multipliers and then bonuses using native melee rounding, after any explicit melee damage.
---@param changes ItemMeleeDamageChanges
---@return ItemDefinition
function ItemDefinition:adjust_melee_damage(changes) end

---@param ammo_type string
---@param capacity integer
---@return ItemDefinition self
function ItemDefinition:magazine_ammo(ammo_type, capacity) end

---@param capacity integer Positive legacy magazine capacity, independent of per-ammo pocket restrictions.
---@return ItemDefinition self
function ItemDefinition:magazine_capacity(capacity) end

---@param id string
---@param portions integer
---@return ItemDefinition self
function ItemDefinition:material(id, portions) end

---Substitute a material and adjust mass using the two material densities. Multiple substitutions apply in call order.
---@param original string
---@param replacement string
---@return ItemDefinition
function ItemDefinition:replace_material(original, replacement) end

---Append a possible native fault to the item.
---@param id string
---@param weight integer
---@return ItemDefinition
function ItemDefinition:fault(id, weight) end

---@class ItemFaultGroupOptions
---@field weight_override? integer Replace each fault weight. Defaults to -1, which uses the individual weights.
---@field weight_add? integer Add to each weight when no override is specified.
---@field weight_multiplier? number Scale individual weights when no override is specified.

---Append faults from a native fault group.
---@param id string
---@param options ItemFaultGroupOptions
---@return ItemDefinition
function ItemDefinition:fault_group(id, options) end

---@class ItemMountedChargeOptions
---@field max_steps integer Maximum charge distance in map tiles.
---@field damage_type? 'stab'|'cut'|'bash' Defaults to stab.
---@field multiplier_per_step? number Between 0 and 0.5, defaults to 0.10.
---@field max_multiplier? number Between 1 and 2, defaults to 1.5.

---Set the native mounted charge profile.
---@param options ItemMountedChargeOptions
---@return ItemDefinition
function ItemDefinition:mounted_charge(options) end

---Remove an inherited mounted charge profile.
---@return ItemDefinition
function ItemDefinition:clear_mounted_charge() end

---@param id string
---@param level integer
---@param speed? number Positive native quality speed multiplier. Defaults to one.
---@return ItemDefinition self
function ItemDefinition:quality(id, level, speed) end

---Adjust an existing quality level, preserving its native speed multiplier.
---@param id string Existing staged or inherited quality ID.
---@param level_offset integer Signed level adjustment in the native integer range.
---@return ItemDefinition self
function ItemDefinition:adjust_quality(id, level_offset) end

---@param id string
---@return ItemDefinition self
function ItemDefinition:flag(id) end

---Clear inherited and staged item flags. Add replacement flags with flag.
---@return ItemDefinition self
function ItemDefinition:clear_flags() end

---@class ItemVariantDefinitionOptions
---@field id string Stable native variant ID.
---@field name? string|LocalizedText Localized variant name. Defaults to the base item's name.
---@field description? string|LocalizedText Variant description. Defaults to the base item's description.
---@field symbol? string Map symbol override.
---@field color? string Native color override.
---@field ascii_picture? string Native ASCII art override.
---@field weight? integer Non-negative selection weight. Defaults to one.
---@field append? boolean Append the variant's description to the base description.
---@field expand_snippets? boolean Expand snippet tags on item creation.

---Replace the inherited variant list, preserving the order of the supplied entries.
---@param variants ItemVariantDefinitionOptions[]
---@return ItemDefinition self
function ItemDefinition:variants(variants) end

---@class ItemConditionalName
---@field kind "flag"|"vitamin"|"component"|"component_substring"|"variable"|"snippet"
---@field key string Flag, vitamin, component ID, component substring, variable key, or snippet category.
---@field value? string Exactly matched value. Required for variable and snippet rules.
---@field name string|LocalizedText Name applied on a match. Use %s to include the previously assembled name.

---Replace inherited conditional names. The native item name applies the supplied rules in order.
---@param rules ItemConditionalName[]
---@return ItemDefinition self
function ItemDefinition:conditional_names(rules) end

---@class ItemAmmunitionDefinitionOptions
---@field type string Native ammunition-type id, including a type staged by this Mod.
---@field count? integer Positive native signed-int default charges. Omission preserves an inherited slot; a new slot defaults to one.
---@field stack_size? integer Positive native signed-int charges represented by the volume. Omission preserves an inherited slot; native finalization derives a new slot's size from default charges.
---@field damage? ItemDamageEntry[] Replace the native ammunition damage entries.
---@field dispersion? integer Nonnegative native ammunition dispersion.
---@field loudness? integer Nonnegative native ammunition loudness. Omit for inherited or calculated loudness.
---@field recovery_chance? integer Nonnegative native recovery chance after firing.

---Create or update the native ammunition slot, preserving all unspecified inherited ballistics and effects.
---@param options ItemAmmunitionDefinitionOptions
---@return ItemDefinition self
function ItemDefinition:ammunition(options) end

---@class ComestibleDefinitionOptions
---@field type "FOOD"|"DRINK"|"MED"
---@field calories? integer Fixed kilocalories per serving; required for food/drink, defaults to zero for medicine.
---@field fun? integer Base enjoyment; defaults to zero.
---@field healthy? integer Health modifier; defaults to zero.
---@field quench? integer Thirst modifier; defaults to zero.
---@field spoils_in_turns? integer Non-negative shelf life; zero never spoils.
---@field freezing_point_celsius? number Finite native-float freezing point in degrees Celsius; defaults to zero. Negative values retain native behavior.
---@field charges? integer Default serving count; defaults to one for food/drink and zero for medicine. Zero uses the native default for the item type.
---@field stack_size? integer Servings represented by the volume; defaults to charges. Zero derives the size during native finalization.

---@param options ComestibleDefinitionOptions
---@return ItemDefinition self
function ItemDefinition:comestible(options) end

---@param vitamin_id string Existing or same-transaction vitamin id.
---@param amount integer Vitamin units per serving.
---@return ItemDefinition self
function ItemDefinition:vitamin(vitamin_id, amount) end

---@class BookProficiencyOptions
---@field id string Native proficiency id.
---@field time_factor? number Crafting time bonus in [0, 1). Defaults to 0.5.
---@field fail_factor? number Crafting failure bonus in [0, 1). Defaults to 0.5.
---@field include_prereqs? boolean Include prerequisites. Defaults to true.
---@field cap? number Portion of the proficiency learnable from this book, in (0, 1]. Defaults to 1.

---@class BookDefinitionOptions
---@field skill? string Existing or same-transaction skill id. Omit for a book with no skill training.
---@field martial_art? string Native martial art taught by a manual.
---@field required_level integer Minimum skill needed to understand the book.
---@field maximum_level integer Maximum skill level trained by the book.
---@field intelligence integer Minimum intelligence needed to read it.
---@field read_time_turns integer Non-negative native time per chapter. Zero is used for books without reading time.
---@field fun integer Reading enjoyment.
---@field chapters? integer Number of chapters; defaults to zero.
---@field scannable? boolean Whether the book supports scanning; defaults to false.
---@field generic? boolean Track chapters per item instance; defaults to false.
---@field proficiencies? BookProficiencyOptions[] Ordered proficiency bonuses granted by the book.

---@param options BookDefinitionOptions
---@return ItemDefinition self
function ItemDefinition:book(options) end

---@class ItemUseActionOptions
---@field id? string Explicit native action ID in this item's use menu. Defaults to the generated Mod and handler ID.
---@field ammo_scale? integer Non-negative multiplier for the engine's pre-activation ammo check.

---@param handler_id string
---@param label? string|LocalizedText Action menu label; content.text stays dynamically translated, plain strings remain literal, and omission defaults to handler_id.
---@param description? string|LocalizedText Action description shown in item info.
---@param options? ItemUseActionOptions
---@return ItemDefinition self
function ItemDefinition:on_use(handler_id, label, description, options) end

---@class ArmorDefinitionOptions
---@field warmth? integer Native signed-int warmth. Omission inherits; new armor defaults to zero.
---@field max_worn? integer Native signed-int per-type wear limit. Omission inherits or retains the engine default.

---Ensure the item has a native armor slot. Missing armor receives native defaults with no covered body parts; unspecified inherited armor data remains intact.
---@param options? ArmorDefinitionOptions
---@return ItemDefinition self
function ItemDefinition:armor(options) end

---@class ArmorPortionDefinitionOptions
---@field covers string[] Body-part IDs covered by this portion. An empty array covers none.
---@field sub_parts? string[] Explicit covered sub-body-part IDs. Omission retains native body-part expansion during finalization.
---@field encumbrance? integer Native signed-int encumbrance; defaults to zero.
---@field coverage? integer Native signed-int coverage; also supplies melee and ranged coverage. Vitals coverage retains the native zero default.
---@field materials? string[] Native material IDs at full material coverage.
---@field material_thickness? number Native average material thickness; defaults to zero.
---@field environmental_protection? integer Native environmental protection; defaults to zero.

---Append one native armor portion, ensuring an armor slot exists. Native finalization derives layers, sub-part aggregation and material properties.
---@param options ArmorPortionDefinitionOptions
---@return ItemDefinition self
function ItemDefinition:armor_portion(options) end

---@class ItemPocketOptions
---@field magazine_well_ml? integer Contents volume that does not enlarge an expanding pocket.
---@field moves? integer Item retrieval cost; defaults to 100 moves.
---@field rigid? boolean Contents do not expand the item's volume; defaults to false.
---@field watertight? boolean The pocket can contain liquids; defaults to false.
---@field airtight? boolean The pocket can contain gas; defaults to false.
---@field open_container? boolean The pocket spills when nested or tipped.
---@field transparent? boolean The contents are visible.
---@field fire_protection? boolean Protects contents from exploding in fire.
---@field holster? boolean The pocket holds at most one item; defaults to false.
---@field forbidden? boolean Internal pocket unavailable for ordinary item insertion; defaults to false.
---@field description? string|LocalizedText Pocket description displayed to the player.
---@field weight_multiplier? number Contents weight multiplier; defaults to one.
---@field volume_multiplier? number Contents volume multiplier; defaults to one.
---@field spoil_multiplier? number Contents spoilage multiplier; defaults to one.
---@field insulation? number Contents insulation multiplier; defaults to one.
---@field sealed_spoil_multiplier? number Makes the pocket sealable and sets the sealed spoilage multiplier.
---@field allowed_items? string[] When supplied, accepts these item IDs and uses the first as the default magazine.
---@field allowed_flags? string[] When supplied, accepts items with any listed flag.
---@field allowed_materials? string[] Accepts items with any listed base material, alongside the item and flag restrictions.
---@field default_magazine? string Item ID for native default magazine spawning when allowed_items is omitted.

---@class ItemSizedPocketOptions : ItemPocketOptions
---@field max_volume_ml? integer Native capacity in milliliters. Required by container_pocket.
---@field max_weight_milligrams? integer Native capacity in milligrams. Required by container_pocket.
---@field max_item_length_mm? integer Longest accepted item; defaults to the native volume-derived length.
---@field min_item_length_mm? integer Shortest accepted item.
---@field max_item_volume_ml? integer Maximum volume of an individual item.
---@field min_item_volume_ml? integer Minimum volume of an individual item.
---@field volume_encumber_modifier? number Encumbrance multiplier due to contents; defaults to one.

---@class ItemContainerPocketOptions : ItemSizedPocketOptions

---Append an ordinary native storage pocket. Existing pockets keep their order.
---@param options ItemContainerPocketOptions
---@return ItemDefinition self
function ItemDefinition:container_pocket(options) end

---@class ItemMagazinePocketOptions : ItemPocketOptions
---@field ammo_capacities table<string, integer> Positive native capacities by ammunition type.

---Append a native ammunition magazine pocket in call order.
---@param options ItemMagazinePocketOptions
---@return ItemDefinition self
function ItemDefinition:magazine_pocket(options) end

---@class ItemFileStoragePocketOptions : ItemSizedPocketOptions
---@field memory_kb integer Nonnegative electronic file capacity in kilobytes.

---Append a native electronic file storage pocket in call order.
---@param options ItemFileStoragePocketOptions
---@return ItemDefinition self
function ItemDefinition:file_storage_pocket(options) end

---Install the native furniture deployment action, including its target choice and placement checks.
---@param furniture_id string Native furniture id.
---@return ItemDefinition self
function ItemDefinition:deploy_furniture(furniture_id) end

---Install native appliance deployment using the given appliance base item.
---@param base_item string Item ID used by the native appliance deployment action.
---@return ItemDefinition self
function ItemDefinition:deploy_appliance(base_item) end

---@class ItemMapRevealOptions
---@field radius integer Native overmap terrain search radius.
---@field atlas_jurisdiction? string Native geographic atlas jurisdiction code.
---@field terrains? { id: string, match: 'EXACT'|'TYPE'|'SUBTYPE'|'PREFIX'|'CONTAINS'|nil }[] Ordered overmap terrain queries. Match defaults to CONTAINS.
---@field message? string|LocalizedText Message displayed after revealing.

---Install the native map use action with its ordinary vision and prior-use rules.
---@param options ItemMapRevealOptions
---@return ItemDefinition self
function ItemDefinition:reveal_map(options) end

---Attach a registered native item action that requires no per-item configuration.
---@param action string Native action ID.
---@return ItemDefinition self
function ItemDefinition:native_use(action) end

---Install the native capture and release action with a maximum creature size.
---@param max_size 'TINY'|'SMALL'|'MEDIUM'|'LARGE'|'HUGE'
---@return ItemDefinition self
function ItemDefinition:capture_creature(max_size) end

---@class ItemUsedUpTreatment
---@field id string Item produced or used as the charged tool's replacement.
---@field quantity? integer Number of items produced. Defaults to one.
---@field charges? integer Charges on a produced item. Defaults to one.
---@field flags? string[] Native flags applied to each produced or replacement item.

---@class ItemHealingOptions
---@field move_cost integer Native cost to apply the treatment.
---@field limb_power? number Base healing for limbs. Defaults to zero.
---@field head_power? number Base healing for the head. Defaults to 80 percent of limb power.
---@field torso_power? number Base healing for the torso. Defaults to 150 percent of limb power.
---@field limb_scaling? number Additional limb healing per skill level. Defaults to 25 percent of limb power.
---@field head_scaling? number Additional head healing per skill level. Defaults to the limb scaling ratio.
---@field torso_scaling? number Additional torso healing per skill level. Defaults to the limb scaling ratio.
---@field bandages_power? number Base bandaging intensity.
---@field bandages_scaling? number Bonus bandaging intensity per skill level. Defaults to 25 percent of base intensity.
---@field disinfectant_power? number Base disinfectant intensity.
---@field disinfectant_scaling? number Bonus disinfectant intensity per skill level. Defaults to 25 percent of base intensity.
---@field bleed? integer Bleeding intensity reduction.
---@field bite? number Chance to remove the bite effect.
---@field infect? number Chance to remove the infection effect.
---@field used_up_item? ItemUsedUpTreatment Treatment byproduct or tool replacement.

---Install native first-aid targeting, skill scaling and item consumption.
---@param options ItemHealingOptions
---@return ItemDefinition self
function ItemDefinition:heal(options) end

---@class ItemTransformationOptions
---@field target? string Fixed result item. Choose a target or a target group.
---@field target_group? string Native group from which to select the result.
---@field container? string Package for a fixed result.
---@field variant? string Native result variant. Defaults to '<any>'.
---@field sealed? boolean Whether to seal a package. Defaults to true.
---@field charges? integer Fixed result charges. Choose fixed or random charges.
---@field random_charges? integer[] Native random range endpoints. Supply at least two.
---@field ammo_type? string Ammunition placed in the unpackaged result.
---@field timer_turns? integer Native countdown to start on the result.

---@class ItemUseTransformationOptions
---@field result ItemTransformationOptions
---@field message? string|LocalizedText Message published after transformation.
---@field menu_text? string|LocalizedText Label for the native action.
---@field moves? integer Nonnegative move cost.
---@field need_empty? boolean Require empty pockets for activation.
---@field need_wielding? boolean Require the item to be wielded.
---@field need_worn? boolean Require the item to be worn.
---@field need_fire? integer Fire charges consumed before the item transforms.
---@field need_charges? integer Minimum remaining charges to allow activation.
---@field ammo_scale? integer Charge usage returned by the native action for tools, if the base item has no value for this action.
---@field chance? integer Activation chance in percent. Defaults to 100.
---@field sound_volume? integer Native sound volume when a transformation message is played.
---@field set_timer? boolean Ask the player for the countdown instead of specifying result.timer_turns.
---@field damage_failure_message? string|LocalizedText Message when damage prevents activation.
---@field need_charges_message? string|LocalizedText Message when the item lacks the required charges.
---@field need_fire_message? string|LocalizedText Message when the character lacks a source of fire.
---@field minimum_age_turns? integer Install the delayed action variant with this minimum age.
---@field not_ready_message? string|LocalizedText Required with a minimum age.

---Attach the native transformation action and its activation requirements.
---@param options ItemUseTransformationOptions
---@return ItemDefinition self
function ItemDefinition:transform_on_use(options) end

---Set a fixed native result for automatic deactivation, expiry and tool depletion.
---@param result ItemTransformationOptions
---@return ItemDefinition self
function ItemDefinition:transform_into(result) end

---@class ItemSpellUseOptions
---@field spell string Native spell id.
---@field level integer Cast at this spell level.
---@field no_fail? boolean Skip the spell failure roll.
---@field need_worn? boolean Require the item to be worn.
---@field need_wielding? boolean Require the item to be wielded.
---@field mundane? boolean Use the native mundane action presentation.

---Attach the native spell activation action.
---@param options ItemSpellUseOptions
---@return ItemDefinition self
function ItemDefinition:cast_spell(options) end

---Cast a spell through the native expiry action when the active countdown ends.
---@param options ItemSpellUseOptions
---@return ItemDefinition self
function ItemDefinition:cast_spell_on_expiry(options) end

---Attach the native linkage action that assembles and loads the selected ammunition belt.
---@param belt string Resulting belt item id.
---@return ItemDefinition self
function ItemDefinition:assemble_ammo_belt(belt) end

---@class ItemActivationEffectOptions
---@field id string Native effect type id.
---@field duration_turns? integer Effect duration in turns; defaults to zero.
---@field intensity? integer Native effect intensity; defaults to zero.
---@field permanent? boolean Whether the effect is permanent.

---@class ItemActivationDamageOverTimeOptions
---@field damage_type string Native damage type id.
---@field duration_turns? integer Duration in turns; defaults to zero.
---@field amount? number Damage (or healing when negative) amount per turn; defaults to zero.
---@field bodyparts string[] Target body part ids.

---@class ItemActivationEffectsOptions
---@field message? string|LocalizedText Message displayed after activation.
---@field move_cost? integer Cost in moves; defaults to 100.
---@field effects ItemActivationEffectOptions[] Ordered native effects applied to the activator.
---@field damage_over_time? ItemActivationDamageOverTimeOptions[] Optional damage-over-time entries applied on activation.

---Activate an item through the native drug action, including tolerance modifiers and charge consumption.
---@param options ItemActivationEffectsOptions
---@return ItemDefinition self
function ItemDefinition:activate_effects(options) end

---Accumulate an ammunition type and positive native signed-int capacity into one appended rigid ammunition-storage pocket. This leaves the item's native magazine subtype unchanged.
---@param ammo_type string Existing or same-transaction ammunition-type ID.
---@param capacity integer Positive native signed-int capacity.
---@return ItemDefinition self
function ItemDefinition:ammo_pocket(ammo_type, capacity) end

---Install the native spell-learning action with the supplied spell menu order.
---@param spells string[] Native spell IDs.
---@return ItemDefinition self
function ItemDefinition:teach_spells(spells) end

---Install the native martial-arts learning action. The book supplies the style.
---@return ItemDefinition self
function ItemDefinition:martial_arts_manual() end

---Remove inherited activation actions and reset staged callbacks, transformations, messages, treatment, spell use, cable linking, capture, deployment, fire starting, trap placement, instrument activation, belt assembly, native_use, reveal_map, deploy_appliance, teach_spells and martial_arts_manual.
---Call on_use afterwards to install a replacement action. Consumption hooks are independent.
---@return ItemDefinition self
function ItemDefinition:clear_use_actions() end

---@class ItemUseMessageOptions
---@field message? string|LocalizedText Message shown on use, with optional %s for the item name.
---@field menu_text? string|LocalizedText Label in the item use menu.

---Install the native message action, which displays text without consuming charges.
---@param options ItemUseMessageOptions
---@return ItemDefinition self
function ItemDefinition:message_on_use(options) end

---@class ItemCableLinkOptions
---@field cable_length? integer Native cable length in tiles. Defaults to -1, which uses the item type's maximum charges.
---@field charge_milliwatts? integer Native cable power rate in milliwatts.
---@field efficiency? number Native charging efficiency. Defaults to 0.85.
---@field move_cost? integer Cost to attach the cable. Defaults to five moves.
---@field menu_text? string|LocalizedText Label for connecting or managing cables.
---@field targets? ('no_link'|'needs_reeling'|'ups'|'solarpack'|'vehicle_port'|'vehicle_battery'|'bio_cable'|'vehicle_tow'|'automatic')[] Native endpoint kinds. Defaults to no_link and vehicle_port.
---@field can_extend? string[] Native cable types or flags accepted as extensions.
---@field ammo_scale? integer Return this native charge scale when the base item has no value for the cable action.

---Install the native cable action and its endpoint selection.
---@param options ItemCableLinkOptions
---@return ItemDefinition self
function ItemDefinition:link_cable(options) end

---@class ItemMonsterDeploymentOptions
---@field monster string Native monster type deployed by the item.
---@field place_randomly? boolean Select an available adjacent tile randomly.
---@field is_pet? boolean Mark a friendly deployed monster as a pet.
---@field moves? integer Deployment cost in moves. Defaults to 100.
---@field difficulty? integer Native programming difficulty. Defaults to zero.
---@field need_charges? integer Minimum charges needed for deployment.
---@field skills? string[] Skills used by the native programming check.
---@field friendly_message? string|LocalizedText Message shown after successful programming.
---@field hostile_message? string|LocalizedText Message shown after failed programming.

---Install the native item deployment action with its normal placement and programming checks.
---@param options ItemMonsterDeploymentOptions
---@return ItemDefinition self
function ItemDefinition:deploy_monster(options) end

---@class ItemFirestarterOptions
---@field moves? integer Move cost with good fuel. Defaults to 100.
---@field moves_slow? integer Move cost with mediocre fuel. Defaults to 1000.
---@field need_sunlight? boolean Require enough sunlight for native fire starting.
---@field qualities_needed? table<string, integer> Native tool quality requirements by ID.

---Install the native fire-starting action and its targeting flow.
---@param options ItemFirestarterOptions
---@return ItemDefinition self
function ItemDefinition:firestarter(options) end

---@class ItemTrapPlacementVariant
---@field trap string Native trap ID placed on the selected tile.
---@field moves? integer Base placement move cost. Defaults to 100.
---@field practice? integer Trap-setting practice awarded. Defaults to zero.
---@field message? string|LocalizedText Placement message, with optional terrain name substitution.

---@class ItemTrapPlacementOptions : ItemTrapPlacementVariant
---@field allow_underwater? boolean Permit placement while underwater.
---@field allow_under_player? boolean Permit placement on the character's tile.
---@field needs_solid_neighbor? boolean Require solid terrain on opposite sides of the trap.
---@field needs_neighbor_terrain? string Require the named native terrain nearby.
---@field outer_layer_trap? string Native trap ID for the outer layer of a multi-tile trap.
---@field bury_question? string|LocalizedText Native burial prompt. Supply together with buried.
---@field buried? ItemTrapPlacementVariant Alternate trap and placement properties when buried.

---Install the native trap placement action with its ordinary restrictions.
---@param options ItemTrapPlacementOptions
---@return ItemDefinition self
function ItemDefinition:place_trap(options) end

---Append one named Lua callback to the item's native active-processing actions.
---The callback has the same item/character/position payload as on_use; character is nil for an uncarried item.
---It runs only when native processing ticks the active item, including on the map.
---Return nil or zero for ordinary ticking; a positive native return retains the engine's charge/destruction policy.
---@param handler_id string Registered handler id.
---@return ItemDefinition self
function ItemDefinition:on_tick(handler_id) end

---Remove inherited and staged active-processing actions. Activation, expiry and consumption actions are independent.
---@return ItemDefinition self
function ItemDefinition:clear_tick_actions() end

---Install a parameterless native action for active item processing.
---@param action string Registered native action ID.
---@return ItemDefinition self
function ItemDefinition:native_on_tick(action) end

---Set a single parameterless native action to run when the active countdown expires.
---@param action string Registered native action ID.
---@return ItemDefinition self
function ItemDefinition:native_on_expiry(action) end

---Use the native transform action during active item processing.
---@param options ItemUseTransformationOptions Native transform options without an interactive timer or minimum age.
---@return ItemDefinition self
function ItemDefinition:transform_on_tick(options) end

---@class ItemTickSoundOptions
---@field volume? integer Native sound volume, defaults to zero.
---@field kind? string Native sound category, defaults to alarm.
---@field message? string|LocalizedText Text published with the sound.
---@field sound_id? string Audio asset ID, defaults to misc.
---@field sound_variant? string Audio asset variant, defaults to default.

---Emit a native sound while this item is active.
---@param options ItemTickSoundOptions
---@return ItemDefinition self
function ItemDefinition:sound_on_tick(options) end

---@class ItemTickMusicOptions
---@field volume integer Native music volume.
---@field fun integer Base morale effect.
---@field fun_bonus? integer Morale scaling by perception.
---@field speed_penalty? integer Speed penalty while playing. Defaults to ten.
---@field description_interval_turns integer Positive native description interval.
---@field player_descriptions? (string|LocalizedText)[] Performer messages for the player.
---@field npc_descriptions? (string|LocalizedText)[] Performer messages for NPCs.

---Play music through native active-item processing.
---@param options ItemTickMusicOptions
---@return ItemDefinition self
function ItemDefinition:music_on_tick(options) end

---Install the native action that starts or stops playing the instrument.
---@return ItemDefinition self
function ItemDefinition:play_instrument() end

---@class ToolDefinitionOptions
---@field ammo_types? string[] Native ammunition types accepted by the tool. Omission inherits; an empty array clears them.
---@field charges_per_use? integer Non-negative native signed-int charge requirement for activation. Omission inherits; the use handler's return value controls actual consumption.
---@field max_charges? integer Non-negative native maximum charge count.
---@field initial_charges? integer Non-negative native starting charge count for newly created tools.
---@field charge_factor? integer Positive multiplier used for component and charge accounting.
---@field turns_per_charge? integer Non-negative native turns per charge while active.
---@field power_milliwatts? integer Non-negative power draw in milliwatts.
---@field crafting_subtype? string Item type treated as equivalent for tool requirements.
---@field revert_message? string|LocalizedText Message displayed on the native tool reversion path.

---Ensure the native tool slot exists; unspecified settings remain inherited or use native defaults for a new tool.
---@param options? ToolDefinitionOptions
---@return ItemDefinition self
function ItemDefinition:tool(options) end

---@class MagazineWellDefinitionOptions : ItemSizedPocketOptions
---@field flags? string[] Alternative to allowed_flags for magazine wells.

---Append one native magazine-well pocket. Existing pockets remain in their original order.
---@param options MagazineWellDefinitionOptions
---@return ItemDefinition self
function ItemDefinition:magazine_well(options) end

---Append a passive native enchantment, preserving item-instance behavior and inherited passives.
---@param enchantment_id string Existing or same-transaction enchantment id.
---@return ItemDefinition self
function ItemDefinition:passive_enchantment(enchantment_id) end

---@param handler_id string
---@param label? string
---@return ItemDefinition self
function ItemDefinition:on_consume(handler_id, label) end

---@class RecipePracticeOptions
---@field min_difficulty integer Minimum challenge level.
---@field max_difficulty? integer Maximum challenge level; defaults to one below the native maximum.
---@field skill_limit? integer Maximum primary skill that can be reached by practicing; defaults to the native maximum.

---@class RecipeCharacterResources
---@field mana? integer Non-negative native mana cost per craft.
---@field stamina? integer Non-negative native stamina cost per craft.

---@class RecipeDefinitionOptions
---@field id string Stable recipe id.
---@field obsolete? boolean Retire the recipe while keeping its ID and result for native lookup.
---@field result_multiplier? integer Positive native signed-int multiplier for the produced results; defaults to one.
---@field result? string Stable result item id. Omit for a named recipe with a completion handler and no item output.
---@field scripted_output? boolean The completion handler supplies results. Use normal craft completion messages and memorization even with no primary item.
---@field name? string|LocalizedText Display name. Required when the recipe has no item output.
---@field description? string|LocalizedText Recipe description.
---@field flags? string[] Native recipe flags.
---@field category? string Native crafting category id. Can be absent for disassembly recipes.
---@field subcategory? string Native crafting subcategory id. Can be absent for disassembly recipes.
---@field skill? string Primary skill id.
---@field difficulty? integer Difficulty from zero through the native maximum skill level.
---@field duration_moves? integer Non-negative base duration in moves.
---@field autolearn? boolean Whether the recipe is automatically learnable.
---@field never_learn? boolean Prevent the recipe from appearing in learned character recipes.
---@field reversible? boolean Whether the recipe supplies disassembly data.
---@field disassembly_moves? integer Explicit disassembly duration in moves. A positive value makes the recipe reversible.
---@field variant? string Item variant of the crafted result.
---@field contained? boolean Wrap the result in its default container.
---@field container? string Use this item as the result container.
---@field container_variant? string Item variant of the result container.
---@field sealed? boolean Seal the result container; defaults to true.
---@field practice? boolean|RecipePracticeOptions Native practice progression when supplied as options. The boolean form retains its existing scripted-recipe behavior.
---@field character_resources? RecipeCharacterResources Resources charged through native crafting progress.
---@field uncraft? boolean Whether this is a disassembly recipe staged into the
---native uncraft dictionary.
---@field activity_level? number Positive native exertion multiplier.
---@field morale_bonus? integer Signed native morale modifier.
---@field morale_duration_turns? integer Non-negative duration of the recipe morale modifier in turns.

---@class RecipeComponentAlternative
---@field id string Item type id.
---@field count? integer Positive count; defaults to one.
---@field requirement? boolean Treat `id` as a native Requirement id (`LIST` semantics).
---@field recoverable? boolean Whether disassembly can recover this component; defaults to true.

---@class RecipeDefinition
---@field id string
local RecipeDefinition = {}

---@param moves integer Non-negative base duration in moves.
---@return RecipeDefinition self
function RecipeDefinition:duration_moves(moves) end

---@param charges integer Positive number of result charges/servings.
---@return RecipeDefinition self
function RecipeDefinition:result_charges(charges) end

---@param id string
---@param count integer
---@param requirement? boolean Treat `id` as a native Requirement id.
---@param recoverable? boolean Whether disassembly can recover this component; defaults to true.
---@return RecipeDefinition self
function RecipeDefinition:component(id, count, requirement, recoverable) end

---@param choices RecipeComponentAlternative[] Dense one-based array with at most 128 entries.
---@return RecipeDefinition self
function RecipeDefinition:component_any(choices) end

---@param id string
---@param count integer Positive number of tool instances; tools are not consumed.
---@param requirement? boolean Treat `id` as a native Requirement id.
---@return RecipeDefinition self
function RecipeDefinition:tool(id, count, requirement) end

---@param id string
---@param charges integer Positive charges consumed by crafting.
---@param requirement? boolean Treat `id` as a native Requirement id.
---@return RecipeDefinition self
function RecipeDefinition:tool_charges(id, charges, requirement) end

---@class RecipeToolAlternative
---@field id string Item type id.
---@field count? integer Positive non-consuming instance count; defaults to one.
---@field charges? integer Positive charge count consumed instead of `count`.
---@field requirement? boolean Treat `id` as a native Requirement id (`LIST` semantics).

---@param choices RecipeToolAlternative[] Dense one-based array with at most 128 entries.
---@return RecipeDefinition self
function RecipeDefinition:tool_any(choices) end

---@param id string Native tool quality id.
---@param level integer Positive native signed-int required quality level.
---@param count integer Positive native signed-int number of tools providing the quality.
---@return RecipeDefinition self
function RecipeDefinition:quality(id, level, count) end

---@param choices RequirementQualityAlternative[] Dense one-based array of interchangeable qualities.
---@return RecipeDefinition self
function RecipeDefinition:quality_any(choices) end

---@param skill_id string Native skill required to learn the crafting recipe through disassembly.
---@param level integer Minimum skill level.
---@return RecipeDefinition self
function RecipeDefinition:learn_by_disassembly(skill_id, level) end

---@param id string
---@param level integer
---@return RecipeDefinition self
function RecipeDefinition:requires_skill(id, level) end

---Require the crafter to meet a native primary-stat minimum to start crafting.
---@param name "strength"|"dexterity"|"intelligence"|"perception"
---@param minimum integer Native non-negative stat value. Zero clears the requirement.
---@return RecipeDefinition self
function RecipeDefinition:requires_stat(name, minimum) end

---@param requirement_id string Native Requirement id.
---@param multiplier integer Positive multiplier.
---@return RecipeDefinition self
function RecipeDefinition:requirement(requirement_id, multiplier) end

---@class RecipeProficiencyOptions
---@field required? boolean Whether crafting is forbidden without this proficiency.
---@field time_multiplier? number Native time multiplier when missing.
---@field skill_penalty? number Native skill penalty when missing.
---@field learning_time_multiplier? number Native multiplier for proficiency learning time.
---@field max_experience_turns? integer Native cap on proficiency experience in turns.

---@param proficiency_id string Existing proficiency id.
---@param options? RecipeProficiencyOptions
---@return RecipeDefinition self
function RecipeDefinition:proficiency(proficiency_id, options) end

---@class RecipeBookOptions
---@field name? string|LocalizedText Alternate recipe name shown in this book.
---@field hidden? boolean Hide the recipe from the book's listed recipes.

---@param item_id string Existing book item id.
---@param skill_level? integer Required primary skill level. Omit to use the native book and recipe levels.
---@param options? RecipeBookOptions
---@return RecipeDefinition self
function RecipeDefinition:book(item_id, skill_level, options) end

---@param skill_id string Native skill required for automatic learning.
---@param level integer Minimum skill level.
---@return RecipeDefinition self
function RecipeDefinition:learn_automatically(skill_id, level) end

---@param maximum_percent number Maximum crafting time discount in percent.
---@param at_batch integer Batch size at which the discount curve reaches its target.
---@return RecipeDefinition self
function RecipeDefinition:batch_discount(maximum_percent, at_batch) end

---@param setup_moves integer Work in moves shared across a batch.
---@param max_batch? integer Maximum number of units that share one setup.
---@return RecipeDefinition self
function RecipeDefinition:batch_setup(setup_moves, max_batch) end

---@class RecipeStepBatchDiscount
---@field discount_percent number Maximum crafting time discount in percent.
---@field at_batch integer Positive batch size at which the discount curve reaches its target.

---@class RecipeStepBatchSetup
---@field setup_moves integer Work in moves shared across a batch.
---@field max_batch? integer Maximum number of units that share one setup.

---@class RecipeStepRequirement
---@field id string Native requirement ID.
---@field multiplier? integer Positive requirement multiplier; defaults to one.

---@class RecipeStepProficiency: RecipeProficiencyOptions
---@field id string Native proficiency ID.

---@class RecipeStepOptions
---@field name string|LocalizedText Player-facing label for this stage.
---@field duration_moves integer Positive duration before batch discounts.
---@field activity_level number Positive native exertion multiplier.
---@field attention? "none"|"unattended" Whether the craft can progress while the crafter leaves.
---@field max_time_turns? integer Unattended deadline, strictly longer than the stage duration.
---@field grace_period_turns? integer Grace period after the deadline, which must be set.
---@field unattended_message? string|LocalizedText Message displayed when leaving the craft unattended.
---@field batch? RecipeStepBatchDiscount|RecipeStepBatchSetup Batch savings for this stage.
---@field tools? RecipeToolAlternative[][] Each group contains interchangeable tools.
---@field qualities? RequirementQualityAlternative[][] Each group contains interchangeable tool qualities.
---@field requirements? RecipeStepRequirement[] Ordered external requirements for this stage.
---@field proficiencies? RecipeStepProficiency[] Required or helpful proficiencies for this stage.

---Append one native crafting stage. Root components and shared requirements remain on the recipe.
---The native crafter derives the total duration and exertion from the stages.
---@param options RecipeStepOptions
---@return RecipeDefinition self
function RecipeDefinition:step(options) end

---@class CampBlueprintToken
---@field id string Native camp capability or upgrade ID.
---@field amount? integer Positive contribution or required amount; defaults to one.

---@class CampBlueprintNeeds
---@field duration_moves? integer Explicit build duration added to the root recipe duration.
---@field skills? table<string, integer> Explicit skill levels merged with the root requirements.
---@field components? RecipeComponentAlternative[][] Ordered groups of interchangeable components.
---@field tools? RecipeToolAlternative[][] Ordered groups of interchangeable tools.
---@field qualities? RequirementQualityAlternative[][] Ordered groups of interchangeable tool qualities.

---@class CampBlueprintOptions
---@field update string Native update-mapgen ID applied by camp construction.
---@field name? string|LocalizedText Name of the upgrade.
---@field resources? string[] Item IDs available after completion.
---@field provides? CampBlueprintToken[] Capabilities added by the upgrade.
---@field requires? CampBlueprintToken[] Capabilities required before starting the upgrade.
---@field excludes? CampBlueprintToken[] Capabilities that prevent this upgrade.
---@field parameter_labels? table<string, table<string, string|LocalizedText>> Labels by mapgen parameter and parameter value.
---@field needs? CampBlueprintNeeds Explicit build requirements. Omit to allow native calculation.
---@field check_needs? boolean Use native mapgen requirement calculation or validation; defaults to true.

---Attach a native camp construction blueprint to a recipe. The result token is automatically provided and excluded.
---@param options CampBlueprintOptions
---@return RecipeDefinition self
function RecipeDefinition:camp_blueprint(options) end

---@param item_id string Item produced alongside the result.
---@param count integer Positive byproduct count per craft.
---@return RecipeDefinition self
function RecipeDefinition:byproduct(item_id, count) end

---@param item_group_id string Native item group to roll for each crafted unit.
---@return RecipeDefinition self
function RecipeDefinition:byproducts_from_group(item_group_id) end

---@param flag_id string Native item flag to remove from the crafted result.
---@return RecipeDefinition self
function RecipeDefinition:remove_result_flag(flag_id) end

---@param handler_id string
---@return RecipeDefinition self
function RecipeDefinition:on_complete(handler_id) end

---@class NestedRecipeCategoryDefinitionOptions
---@field id string Stable nested-category recipe id.
---@field name string|LocalizedText Player-facing nested category name; plural text is rejected.
---@field description? string|LocalizedText Player-facing category description; plural text is rejected.
---@field category string Native crafting category id.
---@field subcategory string Native crafting subcategory id.
---@field activity_level? number Positive exertion multiplier; defaults to no exercise.
---@field skill? string Native primary skill used until a member supplies its own; omitted means none.
---@field difficulty? integer Native difficulty before member difficulty is derived. Defaults to 0.

---@class NestedRecipeCategoryDefinition
---@field id string
local NestedRecipeCategoryDefinition = {}

---@param recipe_id string Native, same-transaction recipe, or nested-category id.
---@param optional? boolean Allow the member to be absent after loading the active Mods. Defaults to false.
---@return NestedRecipeCategoryDefinition self
function NestedRecipeCategoryDefinition:recipe(recipe_id, optional) end

---@param skill string Native skill id.
---@param level integer Minimum level used until a member supplies secondary requirements.
---@return NestedRecipeCategoryDefinition self
function NestedRecipeCategoryDefinition:requires_skill(skill, level) end

---@class RequirementDefinitionOptions
---@field id? string Stable reusable requirement id. Omit for an inline builder.
---@field name? string|LocalizedText Optional player-facing name; plural text is rejected.

---@class RequirementAlternative
---@field id string Item type id.
---@field count? integer Positive count; defaults to one.
---@field requirement? boolean Treat `id` as another native Requirement id (`LIST` semantics).

---@class RequirementQualityAlternative
---@field id string ToolQuality id.
---@field level? integer Positive quality level; defaults to one.
---@field count? integer Positive tool count; defaults to one.

---@class RequirementDefinition
---@field id string
local RequirementDefinition = {}

---@param item_id string
---@param count integer
---@param requirement? boolean Treat `item_id` as another native Requirement id.
---@return RequirementDefinition self
function RequirementDefinition:component(item_id, count, requirement) end

---@param choices RequirementAlternative[] Nonempty dense one-based array.
---@return RequirementDefinition self
function RequirementDefinition:component_any(choices) end

---@param item_id string
---@param count integer Positive non-consuming instance count.
---@param requirement? boolean Treat `item_id` as another native Requirement id.
---@return RequirementDefinition self
function RequirementDefinition:tool(item_id, count, requirement) end

---@param item_id string
---@param charges integer Positive charge count consumed.
---@param requirement? boolean Treat `item_id` as another native Requirement id.
---@return RequirementDefinition self
function RequirementDefinition:tool_charges(item_id, charges, requirement) end

---@param choices RecipeToolAlternative[] Nonempty dense one-based array.
---@return RequirementDefinition self
function RequirementDefinition:tool_any(choices) end

---@param quality_id string
---@param level integer
---@param count integer
---@return RequirementDefinition self
function RequirementDefinition:quality(quality_id, level, count) end

---@param choices RequirementQualityAlternative[] Nonempty dense one-based array.
---@return RequirementDefinition self
function RequirementDefinition:quality_any(choices) end

---@class RecipeGroupDefinitionOptions
---@field id string Stable recipe-group id.
---@field building_type? string Native camp/building group; defaults to `NONE`.

---@class RecipeGroupDefinition
---@field id string
local RecipeGroupDefinition = {}

---@param recipe_id string
---@param description string|LocalizedText Player-facing action description; plural text is rejected.
---@return RecipeGroupDefinition self
function RecipeGroupDefinition:recipe(recipe_id, description) end

---@param recipe_id string Recipe entry added earlier to this group.
---@param overmap_terrain string Overmap terrain matcher or `ANY`.
---@param match_type 'EXACT'|'TYPE'|'SUBTYPE'|'PREFIX'|'CONTAINS'
---@return RecipeGroupDefinition self
function RecipeGroupDefinition:terrain(recipe_id, overmap_terrain, match_type) end

---@param recipe_id string Recipe whose most recently added terrain receives the parameter.
---@param parameter string Mapgen parameter name.
---@param values string[] Dense accepted-value list.
---@return RecipeGroupDefinition self
function RecipeGroupDefinition:terrain_parameter(recipe_id, parameter, values) end

---@class ScentTypeDefinitionOptions
---@field id string Stable scent-type id.

---@class ScentTypeDefinition
---@field id string
local ScentTypeDefinition = {}

---@param species_id string Native monster-species id that can perceive this scent.
---@return ScentTypeDefinition self
function ScentTypeDefinition:receptive_species(species_id) end

---@class ButcheryRequirementDefinitionOptions
---@field id string Stable butchery-requirement id.

---@class ButcheryRequirementDefinition
---@field id string
local ButcheryRequirementDefinition = {}

---@param speed number Finite non-negative speed bonus for this row.
---@param size string Creature-size name: TINY, SMALL, MEDIUM, LARGE, or HUGE.
---@param butcher string Butcher-type name: BLEED, QUICK, FULL, FIELD_DRESS, SKIN, QUARTER, DISMEMBER, or DISSECT.
---@param requirement_id string Native requirement id the row resolves to.
---@return ButcheryRequirementDefinition self
function ButcheryRequirementDefinition:requirement(speed, size, butcher, requirement_id) end

---@class ItemActionDefinitionOptions
---@field id string Stable item-action id.
---@field name? string|LocalizedText Display name; defaults to the id. Plural text is rejected.

---@class ItemActionDefinition
---@field id string
local ItemActionDefinition = {}

---@class ScenarioDefinitionOptions
---Calendar defaults match native JSON scenarios without explicit dates, using SEASON_LENGTH.
---Game start is at 08:00; the cataclysm begins five calendar days earlier at 00:00.
---@field id string Stable scenario id.
---@field inherits? string Existing scenario, or a scenario registered earlier in this transaction. Omitted fields inherit. Legacy startup behavior requires an explicit on_start replacement.
---@field name? string|LocalizedText Scenario display name; also used for female characters unless female_name is supplied. Defaults to id for fresh definitions.
---@field female_name? string|LocalizedText Female-character display name, including its own translation context.
---@field description? string|LocalizedText Scenario description; also used for female characters unless female_description is supplied.
---@field female_description? string|LocalizedText Female-character scenario description.
---@field start_name? string|LocalizedText Start-location display name.
---@field points? integer Character-creation point cost; defaults to 0.
---@field blacklist? boolean Professions are a blacklist instead of a whitelist.
---@field extra_professions? boolean Professions add to the default set.
---@field whitelist_hobbies? boolean Use the hobby list as a whitelist. False excludes the listed hobbies. Omitted values inherit or default to true.
---@field reveal_locale? boolean Whether the start locale is revealed; defaults to true.
---@field hard_requirement? boolean Whether the unlock requirement applies with metaprogression disabled.
---@field distance_initial_visibility? integer Initial overmap visibility distance.
---@field map_extra? string Native map-extra id applied at game start; empty string clears an inherited value.
---@field requirement? string Unlock achievement id; empty string clears an inherited requirement.
---@field on_start? string Registered character-start handler; empty string removes an inherited handler.
---@field locations? string[] Starting-location ids. Arrays replace inherited lists, including an explicit empty array; a scenario must retain at least one location.
---@field professions? string[] Profession ids replacing the inherited list.
---@field hobbies? string[] Hobby ids replacing the inherited list. An explicit empty array clears the list.
---@field allowed_traits? string[] Selectable trait ids replacing the inherited set.
---@field forced_traits? string[] Forced trait ids replacing the inherited set.
---@field forbidden_traits? string[] Forbidden trait ids replacing the inherited set.
---@field flags? string[] Native scenario flags replacing the inherited set.

---@class ScenarioDefinition
---@field id string
---List methods append to the authored replacement list. Calling one starts a replacement even when inheriting a scenario.
local ScenarioDefinition = {}

---@param location_id string Native start-location id.
---@return ScenarioDefinition self
function ScenarioDefinition:location(location_id) end

---@param profession_id string Native profession id.
---@return ScenarioDefinition self
function ScenarioDefinition:profession(profession_id) end

---@param trait_id string Native trait id allowed for this scenario.
---@return ScenarioDefinition self
function ScenarioDefinition:allowed_trait(trait_id) end

---@param trait_id string Native trait id forced by this scenario.
---@return ScenarioDefinition self
function ScenarioDefinition:forced_trait(trait_id) end

---@param trait_id string Native trait id forbidden by this scenario.
---@return ScenarioDefinition self
function ScenarioDefinition:forbidden_trait(trait_id) end

---@param name string Scenario flag name.
---@return ScenarioDefinition self
function ScenarioDefinition:flag(name) end

---@param achievement_id string Native achievement id required to unlock the scenario.
---@return ScenarioDefinition self
function ScenarioDefinition:requirement(achievement_id) end

---@param handler_id string
---@return ScenarioDefinition self
function ScenarioDefinition:on_start(handler_id) end

---@class VehicleColorPaletteDefinitionOptions
---@field id string Stable vehicle color palette id.

---@class VehicleColorPaletteDefinition
---@field id string
local VehicleColorPaletteDefinition = {}

---@param fuzzy_ids string[] Dense array of fuzzy part-id prefixes mapped to this color group.
---@param colors table[] Dense array of { color_name, positive_weight } pairs for this group.
---@return VehicleColorPaletteDefinition self
function VehicleColorPaletteDefinition:group(fuzzy_ids, colors) end

---@class MonsterGroupDefinitionOptions
---@field id string Stable monster-group id.
---@field default_monster? string Native monster id used when no entry rolls.
---@field is_animal? boolean Marks the group as animal-only for missions.
---@field is_safe? boolean Sets the native safe-group flag.
---@field load_mode? 'append'|'replace' Use with content.add to place a group layer at this Mod's load position. Append creates the group if needed. Replace starts with an empty group.

---@class MonsterGroupSpawnAmmo
---@field id string Native ammo id used by the spawning monster.
---@field minimum integer Minimum initial quantity.
---@field maximum? integer Maximum initial quantity. Defaults to minimum.

---@class MonsterGroupSpawnOptions
---@field starts? TimeDuration Time after the cataclysm when the entry becomes available. The Mod's monster-evolution multiplier applies.
---@field ends? TimeDuration Time after the cataclysm when the entry stops spawning. Zero keeps it available indefinitely.
---@field event? 'none'|'new_year'|'easter'|'independence_day'|'halloween'|'thanksgiving'|'christmas'
---@field conditions? string[] Native season and time-of-day conditions.
---@field ammo? MonsterGroupSpawnAmmo[] Initial ammo ranges.
---@field resolve_after_finalization? boolean Validate this entry after native finalization for generated monster IDs.

---@class MonsterGroupDefinition
---@field id string
local MonsterGroupDefinition = {}

---@param monster_id string Native monster id for this entry.
---@param weight integer Non-negative spawn weight.
---@param cost_multiplier integer Non-negative spawn cost multiplier.
---@param pack_minimum integer Minimum pack size (0..pack_maximum).
---@param pack_maximum integer Maximum pack size.
---@param options? MonsterGroupSpawnOptions
---@return MonsterGroupDefinition self
function MonsterGroupDefinition:monster(monster_id, weight, cost_multiplier, pack_minimum, pack_maximum, options) end

---@param group_id string Native monster-group id referenced by this entry.
---@param weight integer Non-negative spawn weight.
---@param cost_multiplier integer Non-negative spawn cost multiplier.
---@param pack_minimum integer Minimum pack size (0..pack_maximum).
---@param pack_maximum integer Maximum pack size.
---@param options? MonsterGroupSpawnOptions
---@return MonsterGroupDefinition self
function MonsterGroupDefinition:group(group_id, weight, cost_multiplier, pack_minimum, pack_maximum, options) end

---@class OvermapConnectionDefinitionOptions
---@field id string Stable overmap-connection id.

---@class OvermapConnectionDefinition
---@field id string
local OvermapConnectionDefinition = {}

---@param terrain string Native oter-type terrain id for this subtype.
---@param basic_cost integer Non-negative base pathing cost.
---@param locations string[] Dense array of overmap-location ids allowed for this subtype.
---@param orthogonal boolean Whether the subtype only connects orthogonally.
---@param perpendicular_crossing boolean Whether the subtype supports perpendicular crossings.
---@return OvermapConnectionDefinition self
function OvermapConnectionDefinition:subtype(terrain, basic_cost, locations, orthogonal, perpendicular_crossing) end

---@class SpeedDescriptionDefinitionOptions
---@field id string Stable speed-description id.

---@class SpeedDescriptionDefinition
---@field id string
local SpeedDescriptionDefinition = {}

---@param threshold number Finite non-negative relative-speed threshold.
---@param descriptions string[] Dense non-empty list of alternative player-facing descriptions.
---@return SpeedDescriptionDefinition self
function SpeedDescriptionDefinition:value(threshold, descriptions) end

---@class HarvestDropTypeDefinitionOptions
---@field id string Stable harvest-drop type id.
---@field field_dress_success? string Snippet category for successful field dressing.
---@field field_dress_failure? string Snippet category for failed field dressing.
---@field butcher_success? string Snippet category for successful butchery.
---@field butcher_failure? string Snippet category for failed butchery.
---@field dissect_success? string Snippet category for successful dissection.
---@field dissect_failure? string Snippet category for failed dissection.
---@field item_group? boolean Whether the harvested drop is an item-group id.
---@field dissect_only? boolean Whether the drop is available only through dissection.

---@class HarvestDropTypeDefinition
---@field id string
local HarvestDropTypeDefinition = {}

---@param skill_id string Native skill used by harvest rolls; the implicit default is `survival` when none are added.
---@return HarvestDropTypeDefinition self
function HarvestDropTypeDefinition:skill(skill_id) end

---@class HarvestDefinitionOptions
---@field id string Stable harvest-list id referenced by monsters or other native content.
---@field message? string Player-facing message used when this harvest is available.
---@field leftovers? string Native item id left after butchery; defaults to `ruined_chunks`.
---@field butchery_requirements? string Native butchery-requirements id; defaults to `default`.

---@class HarvestDropOptions
---@field output string Unique native item id, or native item-group id when `category` names an item-group harvest-drop type.
---@field category? string Harvest-drop type id; omission means a normal item drop.
---@field base_minimum? number Finite base minimum quantity; defaults to 1.
---@field base_maximum? number Finite base maximum quantity no lower than the minimum.
---@field skill_minimum? number Finite minimum quantity gained per harvest-skill level; defaults to 0.
---@field skill_maximum? number Finite maximum quantity gained per harvest-skill level no lower than the minimum.
---@field maximum? integer Positive native maximum quantity; defaults to 1000.
---@field mass_ratio? number Finite share of corpse mass from 0 through 1; defaults to 0.

---@class HarvestDefinition
---@field id string
local HarvestDefinition = {}

---@param options HarvestDropOptions
---@return HarvestDefinition self
function HarvestDefinition:drop(options) end

---@param output string Output id staged earlier on this harvest definition.
---@param flag_id string Existing or same-transaction native item flag id.
---@return HarvestDefinition self
function HarvestDefinition:item_flag(output, flag_id) end

---@param output string Output id staged earlier on this harvest definition.
---@param fault_id string Existing native item-fault id.
---@return HarvestDefinition self
function HarvestDefinition:item_fault(output, fault_id) end

---@class BehaviorDefinitionOptions
---@field id string Stable native behavior-node id.
---@field strategy? string Native traversal strategy for a branch node, such as `sequential`, `fallback`, or `utility`.
---@field goal? string Goal selected by a leaf node; a definition must provide either this field or one or more child() calls, never both.

---@class BehaviorPolicyPayload
---@field behavior_id string Behavior node currently being evaluated.
---@field argument string Author-supplied policy argument.
---@field subject_kind 'avatar'|'npc'|'monster'|'creature'|'none'
---@field subject GameHandle|nil Generation-safe handle for the native AI subject.

---@class BehaviorDefinition
---@field id string
local BehaviorDefinition = {}

---@param behavior_id string Existing or same-transaction child behavior id.
---@return BehaviorDefinition self
function BehaviorDefinition:child(behavior_id) end

---@param handler_id string Named callback receiving BehaviorPolicyPayload and returning one boolean.
---@param argument? string Bounded opaque argument passed to the callback.
---@param inverted? boolean Invert the callback result before traversal.
---@return BehaviorDefinition self
function BehaviorDefinition:when(handler_id, argument, inverted) end

---@param predicate_id string Registered native behavior predicate.
---@param argument? string Bounded native predicate argument.
---@param inverted? boolean Invert the predicate result before traversal.
---@return BehaviorDefinition self
function BehaviorDefinition:when_native(predicate_id, argument, inverted) end

---@param handler_id string Named callback receiving BehaviorPolicyPayload and returning one finite native-range number.
---@param argument? string Bounded opaque argument passed to the callback.
---@return BehaviorDefinition self
function BehaviorDefinition:score(handler_id, argument) end

---@param predicate_id string Registered native behavior score predicate.
---@param argument? string Bounded native predicate argument.
---@return BehaviorDefinition self
function BehaviorDefinition:score_native(predicate_id, argument) end

---@class MonsterAttackDefinitionOptions
---@field id string Stable native monster-attack id.
---@field cooldown? number Finite non-negative default cooldown; defaults to one turn.
---@field policy? string Named Lua handler returning one boolean.

---@class MonsterAttackPolicyPayload
---@field attack_id string Native attack id being invoked.
---@field attacker GameHandle Generation-safe attacking monster handle.
---@field target GameHandle|nil Generation-safe current target when one exists.
---@field attacker_size integer Native size category.
---@field target_size? integer Native size category when a target is present.

---@class MonsterAttackResultPayload
---@field monster_type_id string Native monster type id.
---@field attack_id string Native attack id.
---@field attacker GameHandle Generation-safe attacking monster.
---@field target GameHandle|nil Generation-safe target.
---@field total_damage integer Native damage after armor and blocks.

---@class MonsterMeleeAttackDamage
---@field type string Native damage type id.
---@field amount? number Non-negative maximum damage before multipliers.
---@field armor_penetration? number Non-negative flat armor penetration.
---@field armor_multiplier? number Non-negative multiplier applied to armor. Defaults to one.

---@class MonsterMeleeAttackOptions
---@field move_cost? integer Non-negative cost in moves. Defaults to 100.
---@field minimum_hit_size? integer Minimum body-part hit size. Defaults to -1 for unrestricted.
---@field dodgeable? boolean Defaults to true, including uncanny dodge.
---@field blockable? boolean Defaults to true.
---@field damage? MonsterMeleeAttackDamage[] Native maximum damage. Omit for the engine's default.
---@field avatar_hit? string|LocalizedText Message for a damaging hit against the avatar.
---@field avatar_miss? string|LocalizedText Message when the avatar dodges.
---@field avatar_no_damage? string|LocalizedText Message for a hit without damage against the avatar.
---@field npc_hit? string|LocalizedText Message for a damaging hit against a non-player character.
---@field npc_miss? string|LocalizedText Message when a non-player character dodges.
---@field npc_no_damage? string|LocalizedText Message for a hit without damage against a non-player character.

---@class MonsterAttackDefinition
---@field id string
local MonsterAttackDefinition = {}

---@param handler_id string Named handler receiving MonsterAttackPolicyPayload and returning one boolean.
---@return MonsterAttackDefinition self
function MonsterAttackDefinition:policy(handler_id) end

---Configure a native melee attack with engine targeting and damage resolution.
---@param options MonsterMeleeAttackOptions
---@return MonsterAttackDefinition self
function MonsterAttackDefinition:melee(options) end

---Register a named callback for a resolved native melee hit, including hits that dealt zero damage.
---@param handler_id string Handler receiving MonsterAttackResultPayload.
---@return MonsterAttackDefinition self
function MonsterAttackDefinition:on_hit(handler_id) end

---@class EffectTypeDefinitionOptions
---@field id string Stable native effect-type id.
---@field name? string|LocalizedText First intensity name; additional intensities use name().
---@field speed_name? string|LocalizedText Effect label for speed descriptions.
---@field description? string|LocalizedText First intensity description; additional intensities use description().
---@field remove_message? string|LocalizedText Player-facing removal message.
---@field apply_message? string|LocalizedText Player-facing application message.
---@field rating? 'neutral'|'good'|'bad'|'mixed' Message rating; defaults to neutral.
---@field death_message? string|LocalizedText Player-facing death message.
---@field death_event? string Native event with only a character field. When supplied, sent on avatar death from this effect.
---@field harmful_cough? boolean Whether coughing causes damage.
---@field apply_memorial_log? string Memorial text recorded when applied.
---@field remove_memorial_log? string Memorial text recorded when removed.
---@field blood_analysis_description? string|LocalizedText Player-facing blood-analysis description.
---@field maximum_intensity? integer Positive native maximum intensity; defaults to one.
---@field maximum_effective_intensity? integer Cap used by native effect calculations. Zero leaves effective intensity uncapped.
---@field maximum_duration_turns? integer Non-negative maximum duration.
---@field intensity_duration_turns? integer Non-negative duration represented by one intensity.
---@field duration_add_percent? integer Duration stacking percentage; defaults to 100.
---@field intensity_add_value? integer Intensity added when stacking.
---@field intensity_decay_step? integer Decay step, where -1 is the native default.
---@field intensity_decay_tick? integer Non-negative turns per intensity-decay tick.
---@field intensity_decay_removes? boolean Whether decay removes the effect.
---@field main_parts_only? boolean Whether body-part application targets only main parts.
---@field pain_sizing? boolean Scale pain by the affected Creature's native body size.
---@field hurt_sizing? boolean Scale direct damage by the affected Creature's native body size.
---@field painkiller_addiction_reduces? boolean Reduce pain relief using the native addiction adjustment.
---@field show_in_info? boolean Whether the effect appears in item/character information.
---@field show_intensity? boolean Whether UI displays intensity; defaults to true.
---@field part_descriptions? boolean Whether descriptions vary by body part.

---@class EffectTypeDefinition
---@field id string
local EffectTypeDefinition = {}

---@param text string|LocalizedText
---@return EffectTypeDefinition self
function EffectTypeDefinition:name(text) end
---@param text string|LocalizedText
---@return EffectTypeDefinition self
function EffectTypeDefinition:description(text) end
---@param text string|LocalizedText
---@return EffectTypeDefinition self
function EffectTypeDefinition:reduced_description(text) end
---Append an application message starting at intensity one. This series takes precedence over the single constructor message.
---@param text string|LocalizedText
---@param rating 'neutral'|'good'|'bad'|'mixed'
---@return EffectTypeDefinition self
function EffectTypeDefinition:apply_message(text, rating) end
---Append the message for falling to this intensity, starting at intensity one.
---@param text string|LocalizedText
---@param rating 'neutral'|'good'|'bad'|'mixed'
---@return EffectTypeDefinition self
function EffectTypeDefinition:decay_message(text, rating) end
---Append a weighted reason for a melee miss.
---@param text string|LocalizedText
---@param weight integer Nonnegative native weight.
---@return EffectTypeDefinition self
function EffectTypeDefinition:miss_message(text, weight) end
---@param id string
---@return EffectTypeDefinition self
function EffectTypeDefinition:flag(id) end
---@param id string
---@return EffectTypeDefinition self
function EffectTypeDefinition:immune_character_flag(id) end
---@param id string
---@return EffectTypeDefinition self
function EffectTypeDefinition:immune_bodypart_flag(id) end
---@param id string
---@return EffectTypeDefinition self
function EffectTypeDefinition:resist_trait(id) end
---@param id string Existing or same-transaction EffectType id.
---@return EffectTypeDefinition self
function EffectTypeDefinition:resist_effect(id) end
---Use resistance values when the target has this effect. An absent effect does not grant resistance.
---@param id string Native effect id, including an id supplied by another enabled Mod.
---@return EffectTypeDefinition self
function EffectTypeDefinition:resist_optional_effect(id) end
---Append an effect to remove during native processing, in authored order.
---@param id string Existing or same-transaction EffectType id.
---@return EffectTypeDefinition self
function EffectTypeDefinition:removes_effect(id) end
---Append an effect to remove when it exists, including when another enabled Mod supplies it.
---@param id string Native effect id. An absent effect has no removal action.
---@return EffectTypeDefinition self
function EffectTypeDefinition:removes_optional_effect(id) end
---@param id string Existing or same-transaction EffectType id.
---@return EffectTypeDefinition self
function EffectTypeDefinition:blocks_effect(id) end
---Suppress the effect if it is supplied by an enabled Mod.
---@param id string Native effect id.
---@return EffectTypeDefinition self
function EffectTypeDefinition:blocks_optional_effect(id) end

---Append an enchantment in authored order; repeated references remain repeated.
---@param id string Existing or same-transaction Enchantment id.
---@return EffectTypeDefinition self
function EffectTypeDefinition:enchantment(id) end

---@class EffectDeathChanceOptions
---@field numerator integer Non-positive values disable the roll at this intensity.
---@field denominator integer Positive native probability denominator.
---@field resisted_numerator? integer Numerator for the next entry in the resisted series.
---@field resisted_denominator? integer Positive denominator. Supply both resisted fields together.

---@param options EffectDeathChanceOptions Appends to the normal series and optionally the separate resisted series. Higher intensities repeat the last entry. With an empty resisted series, resistance skips the roll.
---@return EffectTypeDefinition self
function EffectTypeDefinition:death_chance(options) end

---Append a monster-only death chance starting at intensity one. Higher intensities repeat the last entry.
---A resisted effect or a Character skips the roll. Use a separate effect for general death chances.
---@param numerator integer Native chance numerator.
---@param denominator integer Positive native probability denominator.
---@return EffectTypeDefinition self
function EffectTypeDefinition:monster_death_chance(numerator, denominator) end

---@class EffectModifierOptions
---@field base? number Value at intensity one; defaults to zero.
---@field per_intensity? number Added for each intensity beyond one; defaults to zero.
---@field resisted_base? number Base while resisted; defaults to zero.
---@field resisted_per_intensity? number Scaling while resisted; defaults to zero.

---@param kind 'pain'|'cough'|'hurt'|'strength'|'dexterity'|'perception'|'intelligence'|'speed'|'health'|'health_modifier'|'sleepiness'|'painkiller'|'radiation'|'vomiting'|'healing'|'healing_head'|'healing_torso'|'dodge'|'hit'|'bash'|'cut'|'stamina'|'stimulant'|'perspiration'|'hunger'|'thirst'|'focus'|'sensitivity'|'blood_pressure'|'heart_rate'|'respiratory_rate'|'sleep'|'size'
---@param action 'amount'|'minimum'|'maximum'|'minimum_value'|'maximum_value'|'chance_numerator'|'chance_denominator'|'tick' Stats and healing accept amount only. Cough and vomiting accept chance and tick. Value bounds follow the native modifier kind.
---@param options EffectModifierOptions Finite native modifier values; setting the same kind/action replaces its previous value.
---@return EffectTypeDefinition self
function EffectTypeDefinition:modifier(kind, action, options) end

---@class EffectVitaminRate
---@field minimum integer Inclusive native turn-rate lower endpoint.
---@field maximum integer Inclusive native turn-rate upper endpoint.

---@class EffectVitaminOptions
---Each series starts at intensity one and repeats its last element at higher intensities.
---Omitted resisted series inherit the corresponding normal one. An empty series disables that part.
---@field rates? EffectVitaminRate[] Signed vitamin changes per tick.
---@field tick_turns? integer[] Positive turn periods at which to apply each rate.
---@field absorption? number[] Vitamin absorption multipliers.
---@field resisted_rates? EffectVitaminRate[]
---@field resisted_tick_turns? integer[]
---@field resisted_absorption? number[]

---Append one native vitamin modifier. Multiple modifiers for the same vitamin run in authored order.
---@param vitamin_id string Existing or same-transaction Vitamin id.
---@param options EffectVitaminOptions
---@return EffectTypeDefinition self
function EffectTypeDefinition:vitamin(vitamin_id, options) end

---@class EffectLimbScoreOptions
---@field multiplier? number Native multiplier at intensity one. Defaults to 1.
---@field per_intensity? number Added to the multiplier for each intensity above one. Defaults to 0.
---@field resisted_multiplier? number Defaults to multiplier.
---@field resisted_per_intensity? number Defaults to per_intensity.

---Append a native limb score modifier. The effect flags select local or global application.
---@param score_id string Existing or same-transaction LimbScore id.
---@param options EffectLimbScoreOptions
---@return EffectTypeDefinition self
function EffectTypeDefinition:limb_score(score_id, options) end

---Scale the duration of a matching effect applied by native hit processing.
---@param effect_id string Existing or same-transaction EffectType id.
---@param multiplier number Finite native multiplier. Multiple active sources multiply together.
---@param same_body_part? boolean Require the source effect to be on the affected body part. Defaults to false.
---@return EffectTypeDefinition self
function EffectTypeDefinition:on_hit_effect_duration(effect_id, multiplier, same_body_part) end

---@class WeakpointDefinitionOptions
---@field id string Unique weakpoint id within its set.
---@field name? string|LocalizedText Player-facing weakpoint name.
---@field coverage? number Finite non-negative selection weight; defaults to 100.
---@field good? boolean Whether hitting the point is beneficial to the attacker.
---@field head? boolean Whether this is a head weakpoint.

---@class WeakpointEffectOptions
---@field effect string Existing or same-transaction EffectType id.
---@field chance? number Chance from zero through 100.
---@field permanent? boolean Whether the applied effect is permanent.
---@field duration_min_turns? integer Non-negative minimum duration.
---@field duration_max_turns? integer Maximum duration no lower than the minimum.
---@field intensity_min? integer Positive minimum intensity.
---@field intensity_max? integer Maximum intensity no lower than the minimum.
---@field damage_required_min? number Minimum damage percentage from zero through 100.
---@field damage_required_max? number Maximum damage percentage no lower than the minimum.
---@field message? string|LocalizedText Player-facing application message.

---@class WeakpointSetDefinitionOptions
---@field id string Stable native weakpoint-set id.

---@class WeakpointSetDefinition
---@field id string
local WeakpointSetDefinition = {}

---@param options WeakpointDefinitionOptions
---@return WeakpointSetDefinition self
function WeakpointSetDefinition:weakpoint(options) end
---@param weakpoint_id string
---@param damage_type string
---@param value number
---@return WeakpointSetDefinition self
function WeakpointSetDefinition:armor_multiplier(weakpoint_id, damage_type, value) end
---@param weakpoint_id string
---@param damage_type string
---@param value number
---@return WeakpointSetDefinition self
function WeakpointSetDefinition:armor_penalty(weakpoint_id, damage_type, value) end
---@param weakpoint_id string
---@param damage_type string
---@param value number
---@return WeakpointSetDefinition self
function WeakpointSetDefinition:damage_multiplier(weakpoint_id, damage_type, value) end
---@param weakpoint_id string
---@param damage_type string
---@param value number
---@return WeakpointSetDefinition self
function WeakpointSetDefinition:critical_multiplier(weakpoint_id, damage_type, value) end
---@param weakpoint_id string
---@param options WeakpointEffectOptions
---@return WeakpointSetDefinition self
function WeakpointSetDefinition:effect(weakpoint_id, options) end

---@class FieldIntensityOptions
---@field name string|LocalizedText Player-facing intensity name.
---@field symbol? string Exactly one display-cell glyph.
---@field color? string Native color name.
---@field dangerous? boolean
---@field transparent? boolean
---@field move_cost? integer
---@field upgrade_chance? integer Chance from zero through 100.
---@field upgrade_duration_turns? integer Non-negative upgrade duration.
---@field light_emitted? number Finite non-negative light.
---@field local_light_override? number Finite local override.
---@field translucency? number Finite non-negative translucency.
---@field concentration? integer Non-negative concentration.
---@field convection_temperature_modifier? integer
---@field scent_neutralization? integer

---@class FieldEffectOptions
---@field effect string Existing or same-transaction EffectType id.
---@field duration_min_turns? integer Non-negative minimum duration.
---@field duration_max_turns? integer Maximum duration no lower than the minimum.
---@field intensity? integer Positive effect intensity.
---@field body_part? string Existing or same-transaction BodyPart id.
---@field environmental? boolean
---@field message? string|LocalizedText
---@field npc_message? string|LocalizedText

---@class FieldTypeDefinitionOptions
---@field id string Stable native field-type id.
---@field underwater_age_speedup_turns? integer
---@field outdoor_age_speedup_turns? integer
---@field decay_amount_factor? integer
---@field percent_spread? integer Chance from zero through 100.
---@field gas_absorption_turns? integer Non-negative absorption duration.
---@field priority? integer
---@field half_life_turns? integer Non-negative half life.
---@field phase? 'null'|'solid'|'liquid'|'gas'|'plasma'
---@field description_affix? 'in'|'covered_in'|'on'|'under'|'illuminated_by'
---@field wandering_field? string Existing or same-transaction FieldType id.
---@field looks_like? string Tileset fallback id.
---@field splattering? boolean
---@field has_fire? boolean
---@field has_acid? boolean
---@field has_electricity? boolean
---@field has_fume? boolean
---@field moppable? boolean
---@field accelerated_decay? boolean
---@field display_items? boolean
---@field display_field? boolean
---@field linear_half_life? boolean
---@field indestructible? boolean
---@field mopsafe? boolean
---@field decrease_intensity_on_contact? boolean

---@class FieldTypeDefinition
---@field id string
local FieldTypeDefinition = {}
---@param options FieldIntensityOptions
---@return FieldTypeDefinition self
function FieldTypeDefinition:intensity(options) end
---@param one_based_intensity integer
---@param options FieldEffectOptions
---@return FieldTypeDefinition self
function FieldTypeDefinition:effect(one_based_intensity, options) end
---@param monster_id string Existing or same-transaction Monster id.
---@return FieldTypeDefinition self
function FieldTypeDefinition:immune_monster(monster_id) end
---@param monster_id string Existing or same-transaction Monster id.
---@return FieldTypeDefinition self
function FieldTypeDefinition:block_monster(monster_id) end

---@class ItemGroupDefinitionOptions
---@field id string Stable native item-group id.
---@field kind? 'distribution'|'collection'
---@field with_ammo? integer Chance from zero through 100.
---@field with_magazine? integer Chance from zero through 100.
---@field container? string Item containing the group's output.
---@field container_variant? string Variant of the group's container item.
---@field overflow? 'none'|'spill'|'discard' Native overflow behavior for a group with a container.
---@field sealed? boolean Whether the group's container is sealed. Defaults to true.

---@class ItemGroupDefinition
---@field id string
local ItemGroupDefinition = {}
---@param item_id string Existing or same-transaction Item id.
---@param probability? integer Positive distribution weight or collection percentage.
---@param variant? string Native item variant id.
---@return ItemGroupDefinition self
function ItemGroupDefinition:item(item_id, probability, variant) end
---@param group_id string Existing or same-transaction ItemGroup id.
---@param probability? integer Positive distribution weight or collection percentage.
---@return ItemGroupDefinition self
function ItemGroupDefinition:group(group_id, probability) end

---@class ItemGroupContentsEntry
---@field item? string Contents item ID. Choose one of item or group.
---@field group? string Contents item group ID.

---@class ItemGroupArtifactOptions
---@field preset string Registered native relic procgen ID.
---@field power_level integer Desired generated power level.
---@field max_attributes integer Maximum number of generated attributes.
---@field max_negative_power? integer Native negative power limit. Defaults to zero.
---@field resonant? boolean Whether generation can use resonance. Defaults to false.

---@alias ItemGroupHoliday 'none'|'new_year'|'easter'|'independence_day'|'halloween'|'thanksgiving'|'christmas'

---@class ItemGroupEntryOptions
---@field item? string Native item ID. Choose one of item, group, collection or distribution.
---@field group? string Native item group ID.
---@field collection? ItemGroupEntryOptions[] Inline pool that rolls each child independently.
---@field distribution? ItemGroupEntryOptions[] Inline pool that selects one weighted child.
---@field probability? integer Positive distribution weight or collection percentage.
---@field count? integer[] Native pair of signed count endpoints. The native RNG handles reversed bounds and maximized spawning uses the second endpoint.
---@field charges? integer[] Native pair of charge endpoints for each generated item. An endpoint of -1 uses native default or capacity logic.
---@field variant? string Native item variant id.
---@field container? string Per-item container override; `null` disables the item's default package.
---@field container_group? string Use a spawned item from this group as the container. Mutually exclusive with container.
---@field ammo? ItemGroupContentsEntry Native ammunition item or group to use when loading the generated item.
---@field wrapper? string Container for all items generated by this entry, including counted solid items.
---@field wrapper_variant? string Variant of the entry's wrapper item.
---@field sealed? boolean Whether the item modifier seals its loaded pockets. Defaults to true.
---@field active? boolean Override the generated item's active state.
---@field event? ItemGroupHoliday Limit the entry or inline pool to a native holiday.
---@field components? string[] Items recorded as components of the generated item.
---@field flags? string[] Item flags to apply in native modifier order.
---@field variables? table<string, boolean|number|string|NullValue|TripointCoord|any[]> Native item variable values copied during registration.
---@field artifact? ItemGroupArtifactOptions Generate a relic for each resulting item.
---@field damage? integer[] Two-element inclusive interval in native damage levels, for item or group entries.
---@field dirt? integer[] Two-element inclusive gun dirt interval, for item or group entries.
---@field contents? ItemGroupContentsEntry[] Ordered item and group references for items generated by this entry.

---@param options ItemGroupEntryOptions
---@return ItemGroupDefinition self
function ItemGroupDefinition:entry(options) end

---@class SubBodyPartDefinitionOptions
---@field id string Stable native sub-body-part id.
---@field name string|LocalizedText Player-facing singular name.
---@field plural_name? string|LocalizedText Pair/plural name; defaults to name.
---@field parent string Existing or same-transaction BodyPart id.
---@field opposite? string Existing or same-transaction SubBodyPart id; defaults to self.
---@field side? 'left'|'right'|'both'
---@field secondary? boolean
---@field maximum_coverage? integer Positive percentage no greater than 100.
---@field similar_body_part? string Existing or same-transaction SubBodyPart id used for armor coverage.
---@field locations_under? string[] Lower locations in order; defaults to this part.

---@class SubBodyPartDefinition
---@field id string
---@field name fun(self:SubBodyPartDefinition, text:string|LocalizedText):SubBodyPartDefinition
---@field plural_name fun(self:SubBodyPartDefinition, text:string|LocalizedText):SubBodyPartDefinition
local SubBodyPartDefinition = {}
---@param sub_body_part_id string Existing or same-transaction lower location.
---@return SubBodyPartDefinition self
function SubBodyPartDefinition:location_under(sub_body_part_id) end
---@param damage_type string
---@param amount number
---@return SubBodyPartDefinition self
function SubBodyPartDefinition:unarmed_damage(damage_type, amount) end

---@class WoundDefinitionOptions
---@field id string Stable native wound-type id.
---@field name? string|LocalizedText Counted name; defaults to id.
---@field plural_name? string Player-facing plural name; defaults to name.
---@field description string|LocalizedText Non-empty player-facing description.
---@field pain_min? integer Minimum pain rolled when the wound is created; defaults to zero.
---@field pain_max? integer Maximum pain no lower than pain_min; defaults to zero.
---@field healing_min_turns? integer Positive minimum healing duration in turns; defaults to one.
---@field healing_max_turns? integer Maximum healing duration no shorter than healing_min_turns; defaults to one.
---@field damage_min? integer Non-negative minimum incoming damage used by natural wound candidate selection.
---@field damage_max? integer Maximum incoming damage no lower than damage_min, used by natural candidate selection.
---@field weight? integer Positive relative natural-selection weight; defaults to one.
---@field per_part_limit? integer Non-negative per-body-part instance limit; zero is unlimited.
---@field required_body_part_flag? string Existing or same-transaction JsonFlag required when natural damage selection tests a body part.
---@field forbidden_body_part_flag? string Existing or same-transaction JsonFlag forbidden when natural damage selection tests a body part.

---@class WoundDefinition
---@field id string
---@field name fun(self:WoundDefinition, text:string|LocalizedText):WoundDefinition
---@field plural_name fun(self:WoundDefinition, text:string):WoundDefinition
---@field description fun(self:WoundDefinition, text:string|LocalizedText):WoundDefinition
local WoundDefinition = {}
---@param id string Existing or same-transaction DamageType id; each id may be added once and at least one is required.
---@return WoundDefinition self
function WoundDefinition:damage_type(id) end
---@param id string Existing or same-transaction LimbScore id.
---@param penalty number Finite penalty from zero through one.
---@return WoundDefinition self
function WoundDefinition:limb_score(id, penalty) end
---@param id string Existing or same-transaction non-self Wound id.
---@param chance integer Progression chance from zero through 100.
---@return WoundDefinition self
function WoundDefinition:progression(id, chance) end
---Require this body-part type during natural damage-selection candidate filtering.
---@param kind 'head'|'torso'|'sensor'|'mouth'|'arm'|'hand'|'leg'|'foot'|'wing'|'tail'|'other'
---@return WoundDefinition self
function WoundDefinition:require_body_part_type(kind) end
---Forbid this body-part type during natural damage-selection candidate filtering.
---@param kind 'head'|'torso'|'sensor'|'mouth'|'arm'|'hand'|'leg'|'foot'|'wing'|'tail'|'other'
---@return WoundDefinition self
function WoundDefinition:forbid_body_part_type(kind) end

---@class BodyPartHealthScaling
---@field strength? number HP per point of strength; defaults to three.
---@field dexterity? number
---@field intelligence? number
---@field perception? number
---@field health? number

---@class BodyPartHitEffect
---@field id string Effect to apply when hit.
---@field global? boolean Apply to the character instead of the struck part.
---@field damage_type? string Required damage type; omitted means any.
---@field damage_threshold? integer Minimum damage threshold; defaults to one.
---@field scale_increment? number Damage per scaling step; defaults to one.
---@field chance? integer Base trigger chance in percent; defaults to 100.
---@field chance_scaling? number Chance per scaling step.
---@field intensity? integer Base effect intensity; defaults to one.
---@field intensity_scaling? number Intensity per scaling step.
---@field max_intensity? integer Maximum resulting intensity.
---@field duration? integer Base effect duration in turns; defaults to one.
---@field duration_scaling? number Turns per scaling step.
---@field max_duration? integer Maximum resulting duration in turns.

---@class BodyPartDefinitionOptions
---@field id string Stable native body-part id.
---@field name string|LocalizedText Player-facing singular name.
---@field plural_name? string|LocalizedText Pair/plural name.
---@field accusative? string|LocalizedText Accusative singular name.
---@field plural_accusative? string|LocalizedText Accusative pair/plural name.
---@field heading? string|LocalizedText UI heading.
---@field plural_heading? string|LocalizedText UI pair/plural heading.
---@field encumbrance_text? string|LocalizedText Encumbrance UI label.
---@field hp_bar_text? string|LocalizedText HP-bar UI label.
---@field main_part? string Existing or same-transaction main BodyPart; defaults to self.
---@field connected_to? string Existing or same-transaction connected BodyPart.
---@field opposite? string Existing or same-transaction opposite BodyPart; defaults to self.
---@field side? 'left'|'right'|'both'
---@field hit_size? number Finite positive targeting size.
---@field hit_difficulty? number Finite non-negative targeting difficulty.
---@field base_health? integer Positive base HP.
---@field drench_capacity? integer Non-negative wetness capacity.
---@field limb? boolean
---@field vital? boolean
---@field smash_message? string|LocalizedText
---@field health_scaling? BodyPartHealthScaling
---@field legacy_id? string Native slot for standard parts; omit for modded limbs.
---@field similar_body_part? string Part whose armor coverage applies to this part.
---@field winded_effect? string
---@field no_power_effect? string
---@field heal_bonus? integer
---@field mend_rate? number
---@field drench_increment? integer
---@field drying_rate? number
---@field wet_morale? integer
---@field ugliness? integer
---@field ugliness_mandatory? integer
---@field environmental_protection? integer
---@field fire_warmth_c? number Temperature difference in degrees Celsius.
---@field minimum_temperature_c? number Intrinsic temperature adjustment in degrees Celsius.
---@field maximum_temperature_c? number Temperature adjustment in degrees Celsius when not overheated.
---@field smash_efficiency? number
---@field pain_multiplier? number
---@field hot_morale? number
---@field cold_morale? number
---@field feels_discomfort? boolean
---@field squeamish_penalty? integer
---@field bionic_slots? integer
---@field encumbrance_threshold? integer
---@field encumbrance_limit? integer
---@field health_limit? integer
---@field technique_encumbrance_limit? integer
---@field bmi_encumbrance_threshold? integer
---@field bmi_encumbrance_scalar? number
---@field power_efficiency? integer Millijoules per stamina point.

---@class BodyPartDefinition
---@field id string
---@field name fun(self:BodyPartDefinition, text:string|LocalizedText):BodyPartDefinition
---@field plural_name fun(self:BodyPartDefinition, text:string|LocalizedText):BodyPartDefinition
---@field accusative fun(self:BodyPartDefinition, text:string|LocalizedText):BodyPartDefinition
---@field plural_accusative fun(self:BodyPartDefinition, text:string|LocalizedText):BodyPartDefinition
---@field heading fun(self:BodyPartDefinition, text:string|LocalizedText):BodyPartDefinition
---@field plural_heading fun(self:BodyPartDefinition, text:string|LocalizedText):BodyPartDefinition
---@field encumbrance_text fun(self:BodyPartDefinition, text:string|LocalizedText):BodyPartDefinition
---@field hp_bar_text fun(self:BodyPartDefinition, text:string|LocalizedText):BodyPartDefinition
local BodyPartDefinition = {}
---@param id string Existing or same-transaction SubBodyPart id.
---@return BodyPartDefinition self
function BodyPartDefinition:sub_part(id) end
---@param kind 'head'|'torso'|'sensor'|'mouth'|'arm'|'hand'|'leg'|'foot'|'wing'|'tail'|'other'
---@param weight? number Finite non-negative weight.
---@return BodyPartDefinition self
function BodyPartDefinition:limb_type(kind, weight) end
---@param damage_type string
---@param amount number
---@return BodyPartDefinition self
function BodyPartDefinition:armor(damage_type, amount) end
---@param damage_type string
---@param amount number
---@param armor_penetration? number
---@return BodyPartDefinition self
function BodyPartDefinition:unarmed_damage(damage_type, amount, armor_penetration) end
---@param id string Conditional character flag.
---@return BodyPartDefinition self
function BodyPartDefinition:conditional_flag(id) end
---@param id string Limb-specific attack technique.
---@return BodyPartDefinition self
function BodyPartDefinition:technique(id) end
---@param weight_mg integer Load threshold in milligrams.
---@param encumbrance integer Encumbrance at this weight.
---@return BodyPartDefinition self
function BodyPartDefinition:weight_encumbrance(weight_mg, encumbrance) end
---@param definition BodyPartHitEffect
---@return BodyPartDefinition self
function BodyPartDefinition:hit_effect(definition) end
---@param flag_id string Existing or same-transaction JsonFlag id.
---@return BodyPartDefinition self
function BodyPartDefinition:flag(flag_id) end
---@param limb_score_id string Existing or same-transaction LimbScore id.
---@param score number
---@param maximum? number
---@return BodyPartDefinition self
function BodyPartDefinition:limb_score(limb_score_id, score, maximum) end
---@param quality_id string Existing or same-transaction ToolQuality id.
---@param level integer
---@param disable_fraction? number Fraction from zero through one.
---@return BodyPartDefinition self
function BodyPartDefinition:quality(quality_id, level, disable_fraction) end

---@class WoundFixDefinitionOptions
---@field id string Stable native wound-fix id.
---@field name? string|LocalizedText Player-facing action name; defaults to id.
---@field description string|LocalizedText Non-empty player-facing treatment description.
---@field success_message? string|LocalizedText Player-facing successful-treatment message.
---@field duration_turns? integer Non-negative base duration whose move cost fits the native integer range.
---@field health_delta? integer Signed body-part HP change applied by the treatment.

---@class WoundFixDefinition
---@field id string
---@field name fun(self:WoundFixDefinition, text:string|LocalizedText):WoundFixDefinition
---@field description fun(self:WoundFixDefinition, text:string|LocalizedText):WoundFixDefinition
---@field success_message fun(self:WoundFixDefinition, text:string|LocalizedText):WoundFixDefinition
local WoundFixDefinition = {}
---@param id string Existing or same-transaction Skill id.
---@param level integer Required level from zero through the native skill maximum.
---@return WoundFixDefinition self
function WoundFixDefinition:skill(id, level) end
---@param id string Existing or same-transaction Proficiency id.
---@param multiplier number Positive finite treatment-time multiplier that remains positive as a native float.
---@param mandatory boolean Whether the proficiency is required to perform the treatment.
---@return WoundFixDefinition self
function WoundFixDefinition:proficiency(id, multiplier, mandatory) end
---@param id string Existing or same-transaction Wound id removed by the treatment; at least one removal is required.
---@return WoundFixDefinition self
function WoundFixDefinition:removes(id) end
---@param id string Existing or same-transaction Wound id added by the treatment.
---@return WoundFixDefinition self
function WoundFixDefinition:adds(id) end
---@param id string Existing or same-transaction Requirement id.
---@param count integer Positive native requirement multiplier; multiplied and subsequently consolidated component/tool counts must fit signed native integers.
---@return WoundFixDefinition self
function WoundFixDefinition:requires(id, count) end

---@class AnatomyDefinitionOptions
---@field id string Stable native anatomy id.
---@class AnatomyDefinition
---@field id string
local AnatomyDefinition = {}
---@param body_part_id string Existing or same-transaction BodyPart id.
---@return AnatomyDefinition self
function AnatomyDefinition:part(body_part_id) end

---@class BodyGraphPartOptions
---@field body_parts? string[] Dense list of existing or same-transaction BodyPart ids.
---@field sub_body_parts? string[] Dense list of existing or same-transaction SubBodyPart ids.
---@field nested_graph? string Existing or same-transaction BodyGraph id.
---@field selected_color? string Native color name.
---@field display_symbol? string Exactly one display-cell glyph.
---@class BodyGraphDefinitionOptions
---@field id string Stable native body-graph id.
---@field parent_body_part? string Existing or same-transaction BodyPart id.
---@field mirror? string Existing or same-transaction BodyGraph id; mirrored graphs omit rows.
---@field label_fill? string
---@field fill_symbol? string Exactly one display-cell glyph.
---@field fill_color? string Native color name.
---@class BodyGraphDefinition
---@field id string
local BodyGraphDefinition = {}
---@param row string One through 40 display cells; all rows use one width.
---@param fill_row? string Optional fill row of the same width; supply it for every row or none.
---@return BodyGraphDefinition self
function BodyGraphDefinition:row(row, fill_row) end
---@param symbol string Unique one-cell graph symbol.
---@param options BodyGraphPartOptions
---@return BodyGraphDefinition self
function BodyGraphDefinition:part(symbol, options) end

---@class MonsterDefenseDefinitionOptions
---@field id string Native defense id.
---@field chance integer Trigger probability from zero through 100.

---@class MonsterDefinitionOptions
---@field id string Stable native monster id.
---@field copy_from? string Concrete monster or native abstract to inherit before data finalization.
---@field name? string|LocalizedText Counted name. Omit to keep the inherited name.
---@field defense? MonsterDefenseDefinitionOptions Native reaction when the monster is struck.
---@field plural_name? string Player-facing plural name.
---@field description? string|LocalizedText Player-facing description.
---@field symbol? string Exactly one display-cell glyph.
---@field color? string Native color name.
---@field color_grading_mask? CcbColorGradingMask Default sprite mask for instances of this monster type.
---@field looks_like? string Tileset fallback id.
---@field body_type? string Native visual body-type tag.
---@field default_faction? string Existing or same-transaction MonsterFaction id. Omit to inherit the parent's faction.
---@field harvest? string Existing or same-transaction Harvest id; defaults to `human`.
---@field dissect? string Existing or same-transaction Harvest id.
---@field decay? string Existing or same-transaction Harvest id.
---@field speed_description? string Existing or same-transaction SpeedDescription id.
---@field death_drops? string Existing or same-transaction ItemGroup id.
---@field death_corpse_type? 'NORMAL'|'SPLATTER'|'BROKEN'|'NO_CORPSE' Native corpse disposition; defaults to NORMAL.
---@field death_message? string|LocalizedText Death message with the native monster-name `%s` substitution.
---@field volume_ml? integer Positive native volume.
---@field weight_grams? integer Positive native mass.
---@field phase? 'null'|'solid'|'liquid'|'gas'|'plasma'
---@field difficulty_adjustment? integer
---@field hp? integer Positive base HP before world scaling.
---@field speed? integer Non-negative base speed before world scaling.
---@field aggression? integer Value from -100 through 100.
---@field morale? integer
---@field tracking_distance? integer At least three tiles.
---@field attack_cost? integer Non-negative move cost.
---@field grab_strength? integer Native non-negative grab intensity; defaults to one.
---@field melee_skill? integer Non-negative melee skill.
---@field melee_dice? integer Non-negative bonus bash dice.
---@field melee_sides? integer Non-negative sides per bonus die.
---@field melee_armor_penetration? integer
---@field dodge? integer Non-negative dodge skill.
---@field vision_day? integer Non-negative daylight vision.
---@field vision_night? integer Non-negative dark vision.
---@field regenerates? integer HP regenerated per turn.
---@field bleed_rate? integer Non-negative percentage.
---@field status_chance_multiplier? number Finite value from zero through five.
---@field luminance? number Finite non-negative light emission.
---@field regenerates_in_dark? boolean
---@field regenerates_morale? boolean
---@field aggressive_to_characters? boolean

---@class MonsterDefinition
---@field id string
---@field name fun(self:MonsterDefinition, text:string|LocalizedText):MonsterDefinition
---@field plural_name fun(self:MonsterDefinition, text:string):MonsterDefinition
---@field description fun(self:MonsterDefinition, text:string|LocalizedText):MonsterDefinition
local MonsterDefinition = {}
---@param material_id string Existing or same-transaction Material id.
---@param portions? integer Positive material portions.
---@return MonsterDefinition self
function MonsterDefinition:material(material_id, portions) end
---@param species_id string Existing or same-transaction Species id.
---@return MonsterDefinition self
function MonsterDefinition:species(species_id) end
---@param category string
---@return MonsterDefinition self
function MonsterDefinition:category(category) end
---@param flag_id string Existing or same-transaction MonsterFlag id; `GEN_DORMANT` is not transaction-safe.
---@return MonsterDefinition self
function MonsterDefinition:flag(flag_id) end
---@param damage_type string
---@param amount number
---@return MonsterDefinition self
function MonsterDefinition:armor(damage_type, amount) end
---@param damage_type string
---@param amount number
---@param armor_penetration? number
---@return MonsterDefinition self
function MonsterDefinition:melee_damage(damage_type, amount, armor_penetration) end
---@param attack_id string Existing or same-transaction MonsterAttack id.
---@param cooldown? number Optional finite non-negative cooldown override.
---@return MonsterDefinition self
function MonsterDefinition:attack(attack_id, cooldown) end
---@param handler_id string
---@return MonsterDefinition self
function MonsterDefinition:on_attack(handler_id) end
---@param set_id string Existing or same-transaction WeakpointSet id.
---@return MonsterDefinition self
function MonsterDefinition:weakpoint_set(set_id) end

---@class MonsterWeakpointFamilyOptions
---@field id? string Unique family id; defaults to the proficiency id. Reusing an id replaces it at the end of the native family order.
---@field bonus? number Native finite float modifier when the attacker has the proficiency; omitted uses the proficiency default.
---@field penalty? number Native finite float modifier when the attacker lacks the proficiency; omitted uses the proficiency default.

---@param proficiency string Existing or same-transaction Proficiency id.
---@param options? MonsterWeakpointFamilyOptions
---@return MonsterDefinition self
function MonsterDefinition:weakpoint_family(proficiency, options) end
---@param emission_id string Existing or same-transaction Emission id.
---@param interval_turns integer Positive interval.
---@return MonsterDefinition self
function MonsterDefinition:emission(emission_id, interval_turns) end
---@param item_id string Existing or same-transaction Item id.
---@param amount integer Positive starting quantity.
---@return MonsterDefinition self
function MonsterDefinition:starting_ammo(item_id, amount) end
---@param scent_id string Existing or same-transaction ScentType id.
---@return MonsterDefinition self
function MonsterDefinition:track_scent(scent_id) end
---@param scent_id string Existing or same-transaction ScentType id.
---@return MonsterDefinition self
function MonsterDefinition:ignore_scent(scent_id) end
---@param effect_id string Existing or same-transaction EffectType id.
---@param amount integer Native regeneration modifier.
---@return MonsterDefinition self
function MonsterDefinition:regeneration_modifier(effect_id, amount) end
---@param behavior_id string Existing or same-transaction Behavior id.
---@return MonsterDefinition self
function MonsterDefinition:goal(behavior_id) end
---@param trigger 'STALK'|'PLAYER_WEAK'|'PLAYER_CLOSE'|'HOSTILE_SEEN'|'HURT'|'FIRE'|'FRIEND_DIED'|'FRIEND_ATTACKED'|'SOUND'|'PLAYER_NEAR_BABY'|'MATING_SEASON'|'BRIGHT_LIGHT'
---@return MonsterDefinition self
function MonsterDefinition:anger_trigger(trigger) end
---@param trigger 'STALK'|'PLAYER_WEAK'|'PLAYER_CLOSE'|'HOSTILE_SEEN'|'HURT'|'FIRE'|'FRIEND_DIED'|'FRIEND_ATTACKED'|'SOUND'|'PLAYER_NEAR_BABY'|'MATING_SEASON'|'BRIGHT_LIGHT'
---@return MonsterDefinition self
function MonsterDefinition:fear_trigger(trigger) end
---@param trigger 'STALK'|'PLAYER_WEAK'|'PLAYER_CLOSE'|'HOSTILE_SEEN'|'HURT'|'FIRE'|'FRIEND_DIED'|'FRIEND_ATTACKED'|'SOUND'|'PLAYER_NEAR_BABY'|'MATING_SEASON'|'BRIGHT_LIGHT'
---@return MonsterDefinition self
function MonsterDefinition:placate_trigger(trigger) end
---@param handler_id string Handler receiving a CcbMonsterDefinitionDeathPayload.
---@return MonsterDefinition self
function MonsterDefinition:on_death(handler_id) end

---@class MoraleTypeDefinitionOptions
---@field id string Stable morale-type id.
---@field text string|LocalizedText Player-facing description; may contain one `%s` item-name placeholder.
---@field permanent? boolean Whether morale instances of this type are permanent.

---@class MoraleTypeDefinition
---@field id string
---@field text fun(self:MoraleTypeDefinition, text:string|LocalizedText):MoraleTypeDefinition
local MoraleTypeDefinition = {}

---@class DiseaseTypeDefinitionOptions
---@field id string Stable disease-type id.
---@field symptoms string Native effect id applied as symptoms.
---@field minimum_duration_turns? integer Positive minimum duration in game turns.
---@field maximum_duration_turns? integer Positive maximum duration no shorter than the minimum.
---@field minimum_intensity? integer Positive minimum symptom intensity.
---@field maximum_intensity? integer Positive maximum symptom intensity no lower than the minimum.
---@field health_threshold? integer Health above which the character is immune.

---@class DiseaseTypeDefinition
---@field id string
local DiseaseTypeDefinition = {}

---@param body_part_id string Native body-part id affected by the disease.
---@return DiseaseTypeDefinition self
function DiseaseTypeDefinition:affected_body_part(body_part_id) end

---@class MonsterFlagDefinitionOptions
---@field id string Stable monster-flag id.

---@class MonsterFlagDefinition
---@field id string
local MonsterFlagDefinition = {}

---@class SpeciesDefinitionOptions
---@field id string Stable monster-species id.
---@field description? string|LocalizedText Player-facing species description.
---@field footsteps? string|LocalizedText Player-facing footstep description; defaults to `footsteps.`.
---@field bleeds? string Native field-type id produced by bleeding; defaults to `fd_null`.

---@class SpeciesDefinition
---@field id string
---@field description fun(self:SpeciesDefinition, text:string|LocalizedText):SpeciesDefinition
---@field footsteps fun(self:SpeciesDefinition, text:string|LocalizedText):SpeciesDefinition
local SpeciesDefinition = {}

---@param flag_id string Native MonsterFlag id inherited by every monster in the species.
---@return SpeciesDefinition self
function SpeciesDefinition:flag(flag_id) end

---@param trigger 'STALK'|'PLAYER_WEAK'|'PLAYER_CLOSE'|'HOSTILE_SEEN'|'HURT'|'FIRE'|'FRIEND_DIED'|'FRIEND_ATTACKED'|'SOUND'|'PLAYER_NEAR_BABY'|'MATING_SEASON'|'BRIGHT_LIGHT'
---@return SpeciesDefinition self
function SpeciesDefinition:anger(trigger) end

---@param trigger 'STALK'|'PLAYER_WEAK'|'PLAYER_CLOSE'|'HOSTILE_SEEN'|'HURT'|'FIRE'|'FRIEND_DIED'|'FRIEND_ATTACKED'|'SOUND'|'PLAYER_NEAR_BABY'|'MATING_SEASON'|'BRIGHT_LIGHT'
---@return SpeciesDefinition self
function SpeciesDefinition:fear(trigger) end

---@param trigger 'STALK'|'PLAYER_WEAK'|'PLAYER_CLOSE'|'HOSTILE_SEEN'|'HURT'|'FIRE'|'FRIEND_DIED'|'FRIEND_ATTACKED'|'SOUND'|'PLAYER_NEAR_BABY'|'MATING_SEASON'|'BRIGHT_LIGHT'
---@return SpeciesDefinition self
function SpeciesDefinition:placate(trigger) end

---@class EmissionDefinitionOptions
---@field id string Stable field-emission id.
---@field field string Native field-type id used by the static fallback profile.
---@field intensity? integer Positive fallback intensity no greater than the field type's maximum; defaults to one.
---@field quantity? integer Positive fallback field quantity; defaults to one.
---@field chance? integer Fallback emission chance from one through 100; defaults to 100.

---@class EmissionProfile
---@field field string Native field-type id; `fd_null` is not accepted.
---@field intensity integer Positive intensity no greater than the selected field type's maximum.
---@field quantity integer Non-negative field quantity; zero suppresses propagation.
---@field chance integer Emission chance from zero through 100; zero suppresses this emission.

---@class EmissionProfilePayload
---@field emission_id string
---@field position CcbPlatformBubbleMapSquarePayload Detached bubble map-square position of this emission.
---@field fallback EmissionProfile Immutable static fallback authored on the definition.

---@class EmissionDefinition
---@field id string
local EmissionDefinition = {}

---@param handler_id string Named handler receiving EmissionProfilePayload and returning one complete EmissionProfile table or nil for the fallback.
---@return EmissionDefinition self
function EmissionDefinition:profile(handler_id) end

---@class MonsterFactionDefinitionOptions
---@field id string Stable monster-faction id.
---@field base? string Native MonsterFaction id inherited when no direct relation exists; defaults to the sentinel root.

---@class MonsterFactionDefinition
---@field id string
end
do
local MonsterFactionDefinition = {}

---@param kind 'by_mood'|'neutral'|'friendly'|'hate' Direct relation kind.
---@param target string Native MonsterFaction id receiving the relation.
---@return MonsterFactionDefinition self
function MonsterFactionDefinition:attitude(kind, target) end

---@class MutationTypeDefinitionOptions
---@field id string Stable mutation-type grouping id.

---@class MutationTypeDefinition
---@field id string
local MutationTypeDefinition = {}

---@class ConnectGroupDefinitionOptions
---@field id string Stable terrain/furniture connection-group id.

---@class ConnectGroupDefinition
---@field id string
local ConnectGroupDefinition = {}

---@class MutationCategoryDefinitionOptions
---@field id string Stable mutation-category id.
---@field name? string|LocalizedText Player-facing category name; defaults to id.
---@field threshold_mutation? string Native Mutation id granted at the threshold.
---@field mutagen_message string|LocalizedText Player-facing message after consuming category mutagen.
---@field memorial_message? string Memorial text after crossing the threshold.
---@field vitamin? string Native Vitamin id used as category mutagen; defaults to `null`.
---@field threshold_minimum? integer Non-negative vitamin amount required for a threshold attempt.
---@field base_removal_chance? integer Starting-trait removal chance from zero through 100.
---@field base_removal_cost_multiplier? number Finite non-negative vitamin-cost multiplier.
---@field work_in_progress? boolean Marks an intentionally unfinished content category.
---@field skip_consistency_test? boolean Skips category consistency review for dummy-only categories.

---@class MutationCategoryDefinition
---@field id string
---@field name fun(self:MutationCategoryDefinition, text:string|LocalizedText):MutationCategoryDefinition
---@field mutagen_message fun(self:MutationCategoryDefinition, text:string|LocalizedText):MutationCategoryDefinition
local MutationCategoryDefinition = {}

---@class ConstructionCategoryDefinitionOptions
---@field id string Stable construction-category id.
---@field name? string|LocalizedText Player-facing category name; defaults to id.

---@class ConstructionCategoryDefinition
---@field id string
local ConstructionCategoryDefinition = {}

---@class ConstructionGroupDefinitionOptions
---@field id string Stable construction-group id.
---@field name? string|LocalizedText Player-facing group name; defaults to id.

---@class ConstructionGroupDefinition
---@field id string
local ConstructionGroupDefinition = {}

---@class VehiclePartLocationDefinitionOptions
---@field id string Stable vehicle-part location id.
---@field name? string Player-facing location name; defaults to id.
---@field description? string Player-facing location description.
---@field z_order? integer Rendering order; higher locations render above lower locations.
---@field list_order? integer Vehicle-interaction display order; lower locations appear first.

---@class VehiclePartLocationDefinition
---@field id string
local VehiclePartLocationDefinition = {}

---@class MoodFaceDefinitionOptions
---@field id string Stable mood-face table id.

---@class MoodFaceDefinition
---@field id string
local MoodFaceDefinition = {}

---@param score integer Morale threshold, within the native integer range.
---@param face string Player-facing face markup used at or above the threshold.
---@return MoodFaceDefinition self
function MoodFaceDefinition:value(score, face) end

---@class DamageInfoOrderDefinitionOptions
---@field id string DamageType id whose presentation this definition controls.
---@field display? 'none'|'basic'|'detailed' Overall item-info detail level.
---@field verb? string|LocalizedText Player-facing damage verb; defaults to the damage-type name.

---@class DamageInfoOrderDefinition
---@field id string
local DamageInfoOrderDefinition = {}

---@param section 'bionic'|'protection'|'pet_protection'|'melee'|'ablative'
---@param order integer Sort order for this presentation section.
---@param show_type boolean Whether the damage type appears in this section.
---@return DamageInfoOrderDefinition self
function DamageInfoOrderDefinition:section(section, order, show_type) end

---@class VehiclePartCategoryDefinitionOptions
---@field id string Stable vehicle-part category id.
---@field name? string|LocalizedText Player-facing category name; defaults to id.
---@field short_name? string|LocalizedText Compact player-facing label; defaults to name.
---@field priority? integer UI tab order.

---@class VehiclePartCategoryDefinition
---@field id string
local VehiclePartCategoryDefinition = {}

---@class NamedColorDefinitionOptions
---@field name string Stable player-facing color name.
---@field red? integer Red channel from 0 through 255.
---@field green? integer Green channel from 0 through 255.
---@field blue? integer Blue channel from 0 through 255.
---@field alpha? integer Alpha channel from 0 through 255; defaults to 255.

---@class NamedColorDefinition
---@field name string
local NamedColorDefinition = {}

---@class RotatableSymbolDefinitionOptions
---@field symbols string[] Dense array of two or four distinct, single-codepoint glyphs in clockwise order.

---@class RotatableSymbolDefinition
---@field key string First glyph, used as the stable transaction identity.
local RotatableSymbolDefinition = {}

---@class AsciiArtDefinitionOptions
---@field id string Stable ASCII-art id.

---@class AsciiArtDefinition
---@field id string
local AsciiArtDefinition = {}

---@param text string One display line, at most 41 terminal cells after color tags are removed.
---@return AsciiArtDefinition self
function AsciiArtDefinition:line(text) end

---@class LimbScoreDefinitionOptions
---@field id string Stable limb-score id.
---@field name? string Player-facing score name; defaults to id.
---@field affected_by_wounds? boolean Whether wounds reduce this score.
---@field affected_by_encumbrance? boolean Whether encumbrance reduces this score.

---@class LimbScoreDefinition
---@field id string
local LimbScoreDefinition = {}

---@class HitRangeDefinitionOptions
---@field even_good integer[] Dense global dispersion table indexed by range.

---@class HitRangeDefinition
---@field id 'global' Singleton identity; use `content.replace`.
local HitRangeDefinition = {}

---@class BashDamageProfileDefinitionOptions
---@field id string Stable bash-damage profile id.

---@class BashDamageProfileDefinition
---@field id string
local BashDamageProfileDefinition = {}

---@param damage_type_id string Native DamageType id.
---@param multiplier number Finite non-negative susceptibility multiplier.
---@return BashDamageProfileDefinition self
function BashDamageProfileDefinition:factor(damage_type_id, multiplier) end

---@class ClothingModDefinitionOptions
---@field id string Stable clothing-modification id.
---@field flag string Item flag applied by the modification.
---@field material_item string Item consumed to apply the modification.
---@field apply_prompt string Player-facing action prompt.
---@field remove_prompt string Player-facing removal prompt.
---@field restricted? boolean Whether the modification is restricted to compatible armor.

---@class ClothingModifierOptions
---@field stat 'acid'|'fire'|'bash'|'cut'|'bullet'|'encumbrance'|'warmth'
---@field amount number Finite modifier amount.
---@field scale? ('thickness'|'coverage')[] Optional composable scaling dimensions.
---@field round_up? boolean Whether the scaled result rounds upward.

---@class ClothingModDefinition
---@field id string
local ClothingModDefinition = {}

---@param options ClothingModifierOptions
---@return ClothingModDefinition self
function ClothingModDefinition:modifier(options) end

---@class OvermapLandUseCodeDefinitionOptions
---@field id string Stable overmap land-use id.
---@field code? integer External numeric classification code; defaults to zero.
---@field name? string Player-facing name; defaults to id.
---@field description? string Detailed player-facing definition.
---@field symbol string Exactly one Unicode codepoint.
---@field color? string Native color name; defaults to black.

---@class OvermapLandUseCodeDefinition
---@field id string
local OvermapLandUseCodeDefinition = {}

---@class OvermapVisionDefinitionOptions
---@field id string Stable overmap-vision profile id.

---@class OvermapVisionAppearanceOptions
---@field name string Player-facing description at this detail level.
---@field symbol string Exactly one Unicode codepoint.
---@field color? string Native color name; defaults to black.
---@field looks_like? string Optional overmap-terrain tileset fallback id.

---@class OvermapVisionDefinition
---@field id string
local OvermapVisionDefinition = {}

---@param options OvermapVisionAppearanceOptions
---@return OvermapVisionDefinition self
function OvermapVisionDefinition:appearance(options) end

---@return OvermapVisionDefinition self
function OvermapVisionDefinition:blend_adjacent() end

---@class OvermapLocationDefinitionOptions
---@field id string Stable overmap-location predicate id.
---@field terrains? string[] Native terrain-type IDs accepted by this location.
---@field flags? string[] Native terrain flags accepted by this location.

---@class OvermapLocationDefinition
---@field id string
local OvermapLocationDefinition = {}

---@param terrain_type_id string Native overmap terrain-type id accepted by this location.
---@return OvermapLocationDefinition self
function OvermapLocationDefinition:terrain(terrain_type_id) end

---@param flag string Native overmap-terrain flag accepted by this location.
---@return OvermapLocationDefinition self
function OvermapLocationDefinition:terrain_flag(flag) end

---@class ProfessionGroupDefinitionOptions
---@field id string Stable profession-group id.

---@class ProfessionGroupDefinition
---@field id string
local ProfessionGroupDefinition = {}

---@param profession_id string Native profession id included once in this group.
---@return ProfessionGroupDefinition self
function ProfessionGroupDefinition:profession(profession_id) end

---@class MapExtraCollectionDefinitionOptions
---@field id string Stable map-extra collection id.
---@field chance? integer Non-negative collection selection chance; defaults to zero.

---@class MapExtraCollectionDefinition
---@field id string
local MapExtraCollectionDefinition = {}

---@param map_extra_id string Native map-extra id.
---@param weight integer Positive selection weight.
---@return MapExtraCollectionDefinition self
function MapExtraCollectionDefinition:extra(map_extra_id, weight) end

---@class VehicleGroupDefinitionOptions
---@field id string Stable vehicle-group id.

---@class VehicleGroupDefinition
---@field id string
local VehicleGroupDefinition = {}

---@param vehicle_id string Native vehicle prototype id.
---@param weight integer Positive selection weight.
---@return VehicleGroupDefinition self
function VehicleGroupDefinition:vehicle(vehicle_id, weight) end

---@class FaultGroupDefinitionOptions
---@field id string Stable fault-group id.

---@class FaultGroupDefinition
---@field id string
local FaultGroupDefinition = {}

---@param fault_id string Native fault id.
---@param weight integer Positive selection weight.
---@return FaultGroupDefinition self
function FaultGroupDefinition:fault(fault_id, weight) end

---@class ExplosionLightDefinitionOptions
---@field id string Stable explosion-light recipe id.

---@class ExplosionLightWaveOptions
---@field travel? number Non-negative normalized wave travel time.
---@field gap? number Non-negative normalized gap between color fronts.
---@field rise? number Non-negative alpha rise duration.
---@field fade? number Non-negative alpha fade duration.
---@field blend? number Non-negative color-blend duration.
---@field spread_jitter? number Non-negative wavefront position variation.
---@field color_jitter? number Non-negative per-tile color variation.
---@field flicker? number Non-negative per-frame brightness variation.
---@field easing? 'linear'|'ease_in'|'ease_out'|'smoothstep'

---@class ExplosionLightDurationOptions
---@field base_ms? number Non-negative base animation duration.
---@field per_tile_ms? number Non-negative duration added per blast-radius tile.
---@field minimum_ms? number Positive lower duration bound.
---@field maximum_ms? number Duration upper bound no smaller than minimum_ms.

---@class ExplosionLightShockwaveOptions
---@field enabled? boolean Defaults to true.
---@field strength? number Non-negative peak refraction strength.
---@field speed? number Positive expansion-speed multiplier.
---@field thickness? number Non-negative radial half-width.

---@class ExplosionLightDefinition
---@field id string
local ExplosionLightDefinition = {}

---@param red integer Color component from zero through 255.
---@param green integer Color component from zero through 255.
---@param blue integer Color component from zero through 255.
---@param alpha integer Translucent opacity from zero through 255.
---@return ExplosionLightDefinition self
function ExplosionLightDefinition:stop(red, green, blue, alpha) end

---@param options ExplosionLightWaveOptions
---@return ExplosionLightDefinition self
function ExplosionLightDefinition:waves(options) end

---@param options ExplosionLightDurationOptions
---@return ExplosionLightDefinition self
function ExplosionLightDefinition:duration(options) end

---@param magnitude number Non-negative peak screen displacement.
---@param duration_ms number Non-negative shake duration.
---@return ExplosionLightDefinition self
function ExplosionLightDefinition:screen_shake(magnitude, duration_ms) end

---@param options ExplosionLightShockwaveOptions
---@return ExplosionLightDefinition self
function ExplosionLightDefinition:shockwave(options) end

---@class AmmoEffectDefinitionOptions
---@field id string Stable ammunition-effect id.
---@field trigger_chance? integer Percentage chance, from zero through 100, that the recipe runs on impact.

---@class AmmoFieldBurstOptions
---@field field string Native field-type id.
---@field intensity_min? integer Non-negative minimum field intensity; defaults to one.
---@field intensity_max? integer Maximum field intensity no smaller than intensity_min.
---@field radius? integer Non-negative horizontal radius.
---@field height? integer Non-negative vertical radius.
---@field chance? integer Per-tile percentage chance from zero through 100.
---@field footprint? integer Non-negative AI area-size hint.
---@field passable_only? boolean Only place the field on passable tiles.

---@class AmmoTrailOptions
---@field field string Native field-type id.
---@field intensity_min? integer Non-negative minimum field intensity; defaults to one.
---@field intensity_max? integer Maximum field intensity no smaller than intensity_min.
---@field chance? integer Per-tile percentage chance from zero through 100.

---@class AmmoOnHitOptions
---@field effect string Native character-effect id.
---@field duration_turns? integer Positive duration in game turns.
---@field intensity? integer Positive effect intensity.
---@field touch_skin? boolean Require the projectile to touch skin.

---@class AmmoAreaEffectOptions
---@field effect string Native character-effect id.
---@field duration_turns? integer Positive duration in game turns.
---@field intensity_min? integer Positive minimum effect intensity.
---@field intensity_max? integer Maximum intensity no smaller than intensity_min.
---@field chance? integer Percentage chance from zero through 100.
---@field radius? integer Non-negative horizontal radius.
---@field hits_min? integer Positive minimum number of affected body parts.
---@field hits_max? integer Maximum number of affected body parts no smaller than hits_min.
---@field all_body_parts? boolean Apply to every body part instead of choosing hits.

---@class AmmoExplosionOptions
---@field power number Non-negative blast power.
---@field distance_factor? number Blast retention factor from zero through one.
---@field max_noise? integer Non-negative native sound cap.
---@field fire? boolean Whether the blast ignites its area.
---@field light? string Native ExplosionLight id.

---@class AmmoShrapnelOptions
---@field casing_mass? integer Non-negative casing mass.
---@field fragment_mass? number Positive mass of one fragment.
---@field recovery? integer Recoverable-fragment percentage from zero through 100.
---@field drop? string Native item id dropped by recovered fragments.

---@class AmmoSpellOptions
---@field level? integer Non-negative spell level.
---@field self? boolean Cast on the projectile source rather than the impact position.

---@class AmmoImpactPolicyPayload
---@field ammo_effect_id string
---@field dealt_damage integer
---@field source GameHandle|nil Generation-checked source creature when present.
---@field target GameHandle|nil Generation-checked target creature when present.
---@field position CcbPlatformBubbleMapSquarePayload Detached impact position.
---@field absolute_position TripointCoord Impact position as an absolute map-square coordinate.

---@class AmmoEffectDefinition
---@field id string
local AmmoEffectDefinition = {}

---@param options AmmoFieldBurstOptions
---@return AmmoEffectDefinition self
function AmmoEffectDefinition:field_burst(options) end

---@param options AmmoTrailOptions
---@return AmmoEffectDefinition self
function AmmoEffectDefinition:trail(options) end

---@param options AmmoOnHitOptions
---@return AmmoEffectDefinition self
function AmmoEffectDefinition:on_hit(options) end

---@param options AmmoAreaEffectOptions
---@return AmmoEffectDefinition self
function AmmoEffectDefinition:area_effect(options) end

---@param options AmmoExplosionOptions
---@return AmmoEffectDefinition self
function AmmoEffectDefinition:explosion(options) end

---@param options AmmoShrapnelOptions Must follow explosion().
---@return AmmoEffectDefinition self
function AmmoEffectDefinition:shrapnel(options) end

---@return AmmoEffectDefinition self
function AmmoEffectDefinition:flashbang() end

---@return AmmoEffectDefinition self
function AmmoEffectDefinition:emp() end

---@return AmmoEffectDefinition self
function AmmoEffectDefinition:foamcrete() end

---@param spell_id string Native spell id.
---@param options? AmmoSpellOptions
---@return AmmoEffectDefinition self
function AmmoEffectDefinition:spell(spell_id, options) end

---@param enabled? boolean Defaults to true.
---@return AmmoEffectDefinition self
function AmmoEffectDefinition:cast_spells_on_miss(enabled) end

---@param handler_id string Named callback registered with ccb.runtime.handler.
---@return AmmoEffectDefinition self
function AmmoEffectDefinition:impact_policy(handler_id) end

---@class AddictionTypeDefinitionOptions
---@field id string Stable addiction-type id.
---@field name string Player-facing withdrawal name.
---@field type_name string Noun phrase completing “became addicted to …”.
---@field description string Player-facing effects description.
---@field craving_morale? string Native morale-type id used for cravings.
---@field sated_turns? integer Default sated duration in turns.
---@field satisfying_effects? string[] Effect type ids that satisfy cravings.

---@class AddictionTickPolicyPayload
---@field addiction_type_id string
---@field intensity integer
---@field sated_turns integer
---@field character GameHandle Generation-checked addicted character.

---@class AddictionTypeDefinition
---@field id string
local AddictionTypeDefinition = {}

---@param handler_id string Named callback registered with ccb.runtime.handler; it must return whether the tick produced an observable effect.
---@return AddictionTypeDefinition self
function AddictionTypeDefinition:tick_policy(handler_id) end

---@class CharacterModifierDefinitionOptions
---@field id string Stable character-modifier id.
---@field description string Player-facing explanation of the modifier.
---@field operation? 'add'|'multiply'|'none' How consumers display and combine the returned value; defaults to multiply.

---@class CharacterModifierPayload
---@field modifier_id string
---@field skill_id string Empty when the consumer did not provide a skill.
---@field character GameHandle Generation-checked character being evaluated.

---@class CharacterModifierDefinition
---@field id string
local CharacterModifierDefinition = {}

---@param handler_id string Named callback registered with ccb.runtime.handler; it must return one finite native-range number.
---@return CharacterModifierDefinition self
function CharacterModifierDefinition:evaluate_with(handler_id) end

---@class StartLocationDefinitionOptions
---@field id string Stable start-location id.
---@field name string|LocalizedText Player-facing location name. Plain strings remain literal; content.text retains native translation.

---@class StartLocationTerrainOptions
---@field match? 'exact'|'type'|'subtype'|'prefix'|'contains' Native overmap-terrain matching mode; defaults to type.
---@field parameters? table<string, string> Mapgen parameter values applied after selection.

---@class StartLocationDefinition
---@field id string
local StartLocationDefinition = {}

---@param terrain_id string Native overmap terrain or type selector.
---@param options? StartLocationTerrainOptions
---@return StartLocationDefinition self
function StartLocationDefinition:terrain(terrain_id, options) end

---@param flag_id string Native start-placement flag.
---@return StartLocationDefinition self
function StartLocationDefinition:flag(flag_id) end

---@param minimum integer Non-negative minimum city size.
---@param maximum integer Maximum city size no smaller than minimum.
---@return StartLocationDefinition self
function StartLocationDefinition:city_size(minimum, maximum) end

---@param minimum integer Non-negative minimum distance from a city edge.
---@param maximum integer Maximum distance no smaller than minimum.
---@return StartLocationDefinition self
function StartLocationDefinition:city_distance(minimum, maximum) end

---@param minimum integer Minimum native overmap z level.
---@param maximum integer Maximum native overmap z level.
---@return StartLocationDefinition self
function StartLocationDefinition:z_levels(minimum, maximum) end

---@class ClimbingAidDefinitionOptions
---@field id string Stable climbing-aid id.
---@field slip_chance_modifier? integer Signed modifier applied to native slip chance.

---@class ClimbingAidAvailabilityOptions
---@field category 'special'|'terrain_or_furniture'|'vehicle'|'item'|'character'|'trait'
---@field flag string Native capability, item, trait, vehicle, terrain, or furniture selector.
---@field uses? integer Non-negative item charges consumed when category is item.
---@field range? integer Non-negative terrain/furniture detection radius.

---@class ClimbingAidDescentOptions
---@field max_height? integer Maximum supported descent height; -1 disables descent.
---@field easy_climb_back_up? integer Non-negative height that remains easy to climb back.
---@field allow_remaining_height? boolean Whether the aid may cover only part of a taller fall.
---@field menu_text string|LocalizedText Player-facing menu entry.
---@field unavailable_text? string|LocalizedText Required when deploy() is used.
---@field hotkey? string Zero or one byte; required when deploy() is used.
---@field confirm_text string|LocalizedText Confirmation prompt.
---@field before_message? string|LocalizedText Message shown before descent.
---@field after_message? string|LocalizedText Message shown after descent.

---@class ClimbingAidCostOptions
---@field pain? integer Non-negative pain cost.
---@field damage? integer Non-negative damage cost.
---@field kilocalories? integer Non-negative energy cost.
---@field thirst? integer Non-negative thirst cost.

---@class ClimbingAidDefinition
---@field id string
local ClimbingAidDefinition = {}

---@param options ClimbingAidAvailabilityOptions
---@return ClimbingAidDefinition self
function ClimbingAidDefinition:available_when(options) end

---@param options ClimbingAidDescentOptions
---@return ClimbingAidDefinition self
function ClimbingAidDefinition:descent(options) end

---@param options ClimbingAidCostOptions
---@return ClimbingAidDefinition self
function ClimbingAidDefinition:cost(options) end

---@param furniture_id string Native furniture id deployed below the climber.
---@return ClimbingAidDefinition self
function ClimbingAidDefinition:deploy(furniture_id) end

---@class WeatherTypeDefinitionOptions
---@field id string Stable weather-type id.
---@field name string|LocalizedText Player-facing weather name.
---@field color? string Native text color; defaults to white.
---@field map_color? string Native overmap color; defaults to white.
---@field symbol? string Exactly one Unicode codepoint used by text displays.
---@field sun_symbol? string Exactly one Unicode codepoint used for the sun display.
---@field ranged_penalty? integer Signed native ranged-attack penalty.
---@field sight_penalty? number Non-negative per-tile visibility penalty.
---@field light_modifier? integer Signed ambient-light modifier.
---@field temperature_delta_kelvin? number Signed temperature delta in kelvins.
---@field light_multiplier? number Non-negative ambient-light multiplier.
---@field sun_multiplier? number Non-negative solar-radiation multiplier.
---@field sound_attenuation? integer Signed native sound attenuation.
---@field dangerous? boolean Whether entering this weather may interrupt activities.
---@field precipitation? 'none'|'very_light'|'light'|'heavy'
---@field rains? boolean Whether precipitation falls as rain.
---@field tiles_animation? string Tiles animation id; an empty string disables it.
---@field sound_category? 'silent'|'drizzle'|'rainy'|'rainstorm'|'thunder'|'flurries'|'snowstorm'|'snow'|'portal_storm'|'clear'|'sunny'|'cloudy'
---@field priority? integer Higher matching priorities replace lower ones.

---@class WeatherAnimationOptions
---@field factor number Non-negative animation density factor.
---@field color string Native animation color.
---@field symbol string Exactly one Unicode codepoint.

---@class WeatherTintOptions
---@field red integer Red component from zero to 255.
---@field green integer Green component from zero to 255.
---@field blue integer Blue component from zero to 255.
---@field strength? number Tint strength from zero to one; defaults to one.

---@class WeatherPassiveEffectOptions
---@field effect string Native character-effect id.
---@field minimum_duration_turns? integer Positive minimum duration in game turns.
---@field maximum_duration_turns? integer Maximum duration no shorter than the minimum.
---@field intensity? integer Positive effect intensity.
---@field body_part? string Native body-part id; empty applies the effect without a body part.
---@field environmental? boolean Whether environmental immunity applies; defaults to true.
---@field immune_in_vehicle? boolean Suppress the effect in any vehicle.
---@field immune_inside_vehicle? boolean Suppress the effect inside a vehicle.
---@field immune_outside_vehicle? boolean Suppress the effect on exposed vehicle occupants.
---@field chance_in_vehicle? integer Percentage chance from zero through 100.
---@field chance_inside_vehicle? integer Percentage chance from zero through 100.
---@field chance_outside_vehicle? integer Percentage chance from zero through 100.
---@field message? string|LocalizedText Player-facing application message.
---@field npc_message? string|LocalizedText NPC-facing application message.
---@field environmental_resistance? table<string, integer> Native body-part type to environmental protection threshold.

---@class WeatherConditionPayload
---@field daylight boolean Current game daylight, including dawn and dusk; matches native is_day.
---@field dimension string Current dimension id.
---@field climate_match? boolean Native station precipitation selection for this type; present only during climate-controlled selection.
---@field weather_type_id string
---@field temperature_kelvin number
---@field temperature_celsius number Native conversion of the sampled temperature, retaining native float rounding.
---@field humidity number
---@field pressure number
---@field windpower number
---@field wind_description string
---@field wind_direction integer
---@field turn integer
---@field location CcbPlatformAbsoluteMapSquarePayload Detached absolute map-square sample location.

---@class WeatherDebugActionsOptions
---@field enter_handler? string Named callback invoked before forcing this weather from the debug menu.
---@field leave_handler? string Named callback invoked before leaving this weather from the debug menu.

---@class WeatherDebugActionPayload
---@field weather_type_id string
---@field phase 'enter'|'leave'
---@field character GameHandle Character using the debug menu.

---@class WeatherTypeDefinition
---@field id string
local WeatherTypeDefinition = {}

---@param minimum_turns integer Positive minimum duration in game turns.
---@param maximum_turns integer Maximum duration no shorter than the minimum.
---@return WeatherTypeDefinition self
function WeatherTypeDefinition:duration(minimum_turns, maximum_turns) end

---@param options WeatherAnimationOptions
---@return WeatherTypeDefinition self
function WeatherTypeDefinition:animation(options) end

---@param options WeatherTintOptions
---@return WeatherTypeDefinition self
function WeatherTypeDefinition:tint(options) end

---@param weather_id string Native or same-transaction prerequisite weather id.
---@return WeatherTypeDefinition self
function WeatherTypeDefinition:requires(weather_id) end

---@param options WeatherPassiveEffectOptions
---@return WeatherTypeDefinition self
function WeatherTypeDefinition:passive_effect(options) end

---Without a condition callback the weather is unconditional.
---@param handler_id string Named callback registered with ccb.runtime.handler; it must return one boolean.
---@return WeatherTypeDefinition self
function WeatherTypeDefinition:condition(handler_id) end

---Runs only for explicit selections in the debug weather menu, in leave-then-enter order.
---Normal weather changes do not invoke these actions. Callback errors are reported without falling through to legacy actions.
---@param options WeatherDebugActionsOptions
---@return WeatherTypeDefinition self
function WeatherTypeDefinition:debug_actions(options) end

---@class ScoreDefinitionOptions
---@field id string Stable score id.
---@field statistic string Native event-statistic id whose value is displayed.
---@field description? string|LocalizedText Optional format string receiving the statistic value; plural text is rejected.

---@class ScoreDefinition
---@field id string
local ScoreDefinition = {}

---@class OverlayOrderDefinition
---@field id string Always `global`; overlay ordering is an engine-wide singleton.
local OverlayOrderDefinition = {}

---@param mutation_id string Stable mutation or overlay id.
---@param order integer Signed native display order; lower values render first.
---@return OverlayOrderDefinition self
function OverlayOrderDefinition:mutation(mutation_id, order) end

---@class ZoneTypeDefinitionOptions
---@field id string Stable native zone-type id.
---@field name string|LocalizedText Player-facing zone name; plural text is rejected.
---@field description? string|LocalizedText Player-facing explanation shown by zone UIs; plural text is rejected.
---@field display_field string Native field type used to display marked tiles.
---@field can_be_personal? boolean Whether a character may own a personal instance.
---@field hidden? boolean Whether ordinary zone-type selection hides this definition.

---@class ZoneTypeDefinition
---@field id string
local ZoneTypeDefinition = {}

---@class SpeechPoolDefinitionOptions
---@field id string Stable speaker or speech-pool label.

---@class SpeechPoolDefinition
---@field id string
local SpeechPoolDefinition = {}

---@param sound string|LocalizedText Player-facing speech text or sound description; plural text is rejected.
---@param volume integer Signed native sound volume.
---@return SpeechPoolDefinition self
function SpeechPoolDefinition:line(sound, volume) end

---@class EndScreenDefinitionOptions
---@field id string Stable end-screen id.
---@field picture string Native ASCII-art id.
---@field priority? integer Higher priorities are considered first.
---@field last_words_label? string Optional label for the final text input.

---@class EndScreenConditionPayload
---@field end_screen_id string
---@field character GameHandle Generation-checked character handle.
---@field alive boolean Whether the character is alive at end-screen evaluation.
---@field traits table<string, boolean> Set of trait/mutation ids currently present on the character.
---@field effects table<string, boolean> Set of active effect type ids currently present on the character.
---@field items table<string, boolean> Set of carried item type ids with positive count/charges.

---@class EndScreenDefinition
---@field id string
local EndScreenDefinition = {}

---@param column integer Text column in the ASCII-art layout.
---@param row integer Text row in the ASCII-art layout.
---@param text string Player-facing information template.
---@return EndScreenDefinition self
function EndScreenDefinition:info(column, row, text) end

---@param handler_id string Named callback registered with ccb.runtime.handler; it must return one boolean.
---@return EndScreenDefinition self
function EndScreenDefinition:condition(handler_id) end

---@class ActivityTypeDefinitionOptions
---@field id string Stable native activity id.
---@field verb string|LocalizedText Player-facing progressive verb used by activity UI; plural text is rejected.
---@field rooted? boolean Whether the character is rooted while the activity runs.
---@field interruptable? boolean Whether gameplay may interrupt the activity; defaults to true.
---@field interruptable_with_keyboard? boolean Whether keyboard input may interrupt it; defaults to true.
---@field based_on? 'time'|'speed'|'neither' Progress model; defaults to `speed`.
---@field can_resume? boolean Whether compatible activities can resume this one; defaults to true.
---@field multi_activity? boolean Whether it participates in multi-activity workflows.
---@field fetch_items_to_zone? boolean Whether native fetching may supply the activity; defaults to true.
---@field refuel_fires? boolean Whether native fire-refuelling support is enabled.
---@field auto_needs? boolean Whether native auto-eat/drink support is enabled.
---@field mute_npc_completion? boolean Suppress the NPC activity completion message. Defaults to false.
---@field activity_level? number Positive finite native exertion multiplier; defaults to 1.

---@class ActivityPolicyPayload
---@field activity_type_id string
---@field phase 'do_turn'|'completion'
---@field character GameHandle Generation-checked character handle.
---@field moves_total integer
---@field moves_left integer
---@field index integer Deprecated native activity state exposed only as a bounded snapshot.
---@field position integer Deprecated native activity state exposed only as a bounded snapshot.
---@field name string Deprecated native activity state exposed only as a bounded snapshot.

---@class ActivityPolicyResult
---@field cancel? boolean Cancel the current activity without entering native completion.
---@field moves_total? integer Replace the non-negative total move budget.
---@field moves_left? integer Replace the remaining move budget; a positive completion result extends the activity.
---@field index? integer Replace the bounded legacy activity index.
---@field position? integer Replace the bounded legacy activity position.
---@field name? string Replace the bounded legacy activity name.

---@class ActivityTypeDefinition
---@field id string
local ActivityTypeDefinition = {}

---@param distraction 'noise'|'pain'|'attacked'|'hostile_spotted_far'|'hostile_spotted_near'|'talked_to'|'asthma'|'motion_alarm'|'weather_change'|'portal_storm_popup'|'eoc'|'dangerous_field'|'hunger'|'thirst'|'temperature'|'mutation'|'oxygen'|'withdrawal'|'craft_step_complete'
---@return ActivityTypeDefinition self
function ActivityTypeDefinition:ignore(distraction) end

---@param handler_id string Named callback registered with ccb.runtime.handler; it may return nil or ActivityPolicyResult.
---@return ActivityTypeDefinition self
function ActivityTypeDefinition:on_turn(handler_id) end

---@param handler_id string Named callback registered with ccb.runtime.handler; it may return nil or ActivityPolicyResult.
---@return ActivityTypeDefinition self
function ActivityTypeDefinition:on_finish(handler_id) end

---@class HelpTopicDefinitionOptions
---@field id string Stable Lua-first help-topic id.
---@field title string|LocalizedText Player-facing topic title; plural text is rejected.
---@field order? integer Optional global display order; omitted topics append in deterministic Mod load order.

---@class HelpTopicDefinition
---@field id string
local HelpTopicDefinition = {}

---@param text string|LocalizedText Player-facing paragraph; native help tokens remain available and plural text is rejected.
---@return HelpTopicDefinition self
function HelpTopicDefinition:paragraph(text) end

---@class SnippetCategoryDefinitionOptions
---@field id string Stable category/tag, including angle brackets when used by recursive expansion.

---@class SnippetEntryOptions
---@field id string Stable snippet id.
---@field text string|LocalizedText Player-facing snippet text; plural text is rejected.
---@field name? string|LocalizedText Optional player-facing short name; plural text is rejected.
---@field weight? integer Positive selection weight; defaults to 1.
---@field on_examine? string Named callback registered with ccb.runtime.handler; no EOC is stored.

---@class SnippetExaminePayload
---@field snippet_id string
---@field category_id string
---@field item_type_id string Stable type id of the item whose description exposed the snippet.
---@field character GameHandle Generation-checked character handle.

---@class SnippetCategoryDefinition
---@field id string
local SnippetCategoryDefinition = {}

---@param text string|LocalizedText Player-facing anonymous snippet text. An explicit empty string participates in selection; plural text is rejected.
---@param weight? integer Positive selection weight; defaults to 1.
---@return SnippetCategoryDefinition self
function SnippetCategoryDefinition:text(text, weight) end

---@param options SnippetEntryOptions
---@return SnippetCategoryDefinition self
function SnippetCategoryDefinition:entry(options) end

---@class PlaylistDefinitionOptions
---@field id string Stable playlist id; standard native contexts include `title`, `mp3`, `instrument`, and `sound`.
---@field shuffle? boolean Randomize track order per playlist cycle.

---@class PlaylistDefinition
---@field id string
local PlaylistDefinition = {}

---@param relative_file string Track path relative to the active soundpack; absolute and parent-traversing paths are rejected.
---@param volume? integer Native volume from 0 through 128; defaults to 100.
---@return PlaylistDefinition self
function PlaylistDefinition:track(relative_file, volume) end

---@class SoundEffectDefinitionOptions
---@field id string Stable ambient sound id.
---@field variant? string Sound variant id; defaults to `default`.
---@field season? string Season filter id; empty means every season.
---@field is_indoors? boolean Indoor filter; omitted means both indoor and outdoor.
---@field is_night? boolean Night filter; omitted means both day and night.
---@field volume? integer Native volume from 0 through 128; defaults to 100.

---@class SoundEffectDefinition
---@field id string
end
do
local SoundEffectDefinition = {}

---@param relative_file string Sound file relative to the active soundpack; absolute and parent-traversing paths are rejected.
---@return SoundEffectDefinition self
function SoundEffectDefinition:file(relative_file) end

---@class SoundEffectPreloadDefinitionOptions
---@field id string Stable ambient sound id to preload.
---@field variant? string Sound variant id; defaults to `default`.
---@field season? string Season filter id; empty means every season.
---@field is_indoors? boolean Indoor filter; omitted means both indoor and outdoor.
---@field is_night? boolean Night filter; omitted means both day and night.

---@class AttackVectorDefinitionOptions
---@field id string Stable attack-vector id.
---@field weapon? boolean Whether this vector represents the wielded weapon.
---@field strict_limbs? boolean Disable automatic substitution of anatomically similar parts.
---@field armor_bonus? boolean Include worn unarmed-weapon damage; defaults to true.
---@field encumbrance_limit? integer Maximum eligible limb encumbrance; defaults to 100.
---@field health_percent_limit? integer Minimum eligible limb health percentage from zero through 100.

---@class AttackVectorDefinition
---@field id string
local AttackVectorDefinition = {}

---@param body_part_id string Native BodyPart id eligible to deliver the attack.
---@return AttackVectorDefinition self
function AttackVectorDefinition:limb(body_part_id) end

---@param sub_body_part_id string Native SubBodyPart id used as the contact surface.
---@return AttackVectorDefinition self
function AttackVectorDefinition:contact(sub_body_part_id) end

---@param kind 'head'|'torso'|'sensor'|'mouth'|'arm'|'hand'|'leg'|'foot'|'wing'|'tail'|'other'
---@param count integer Positive required number of healthy limbs of this anatomical kind.
---@return AttackVectorDefinition self
function AttackVectorDefinition:requires_limb(kind, count) end

---@param flag_id string Native character/body-part flag required on an eligible limb.
---@return AttackVectorDefinition self
function AttackVectorDefinition:requires_flag(flag_id) end

---@param flag_id string Native character/body-part flag forbidden on an eligible limb.
---@return AttackVectorDefinition self
function AttackVectorDefinition:forbids_flag(flag_id) end

---@class TechniqueDefinitionOptions
---@field id string Stable technique id.
---@field name string|LocalizedText Player-facing technique name; plural text is rejected.
---@field description? string|LocalizedText Technique description; plural text is rejected.
---@field avatar_message? string|LocalizedText Message shown to the avatar on use; plural text is rejected.
---@field npc_message? string|LocalizedText Message shown to NPC observers on use; plural text is rejected.
---@field crit_tec? boolean Automatic critical-only technique; incompatible with manual_activation.
---@field crit_ok? boolean Usable on critical hits.
---@field wall_adjacent? boolean Only works near a wall.
---@field reach_tec? boolean Only usable during reach attacks.
---@field reach_ok? boolean Usable during reach attacks.
---@field needs_ammo? boolean Only works while the weapon is loaded.
---@field defensive? boolean Defensive technique.
---@field disarms? boolean Disarms the target.
---@field take_weapon? boolean Disarms and equips the weapon when hands are free.
---@field side_switch? boolean Moves the target behind the user.
---@field dummy? boolean Placeholder technique.
---@field dodge_counter? boolean Counter activated on a dodge.
---@field block_counter? boolean Counter activated on a block.
---@field miss_recovery? boolean Halves the move cost of a miss.
---@field grab_break? boolean Allows grab breaks.
---@field weighting? integer Non-negative usage frequency weight; defaults to 1.
---@field repeat_min? integer Minimum repeats; defaults to 1.
---@field repeat_max? integer Maximum repeats; defaults to 1.
---@field down_dur? integer Non-negative knockdown duration.
---@field stun_dur? integer Non-negative stun duration.
---@field knockback_dist? integer Non-negative knockback distance.
---@field knockback_spread? number Non-negative knockback randomness.
---@field knockback_follow? boolean Follow a knocked-back target.
---@field aoe? string Native area-of-effect shape id; empty means single target.
---@field unarmed_allowed? boolean Whether unarmed characters may use it.
---@field melee_allowed? boolean Whether armed characters may use it.
---@field strictly_unarmed? boolean Ignore force-unarmed styles.
---@field manual_activation? boolean Restrict activation to the active technique menu. Offensive non-counter, non-critical-only techniques are selectable by default.
---@field active_when? string Named Lua handler that decides whether the technique is available.
---@field cooldown_seconds? number Base manual-activation cooldown, 0..86400 game seconds; defaults to zero and rounds up to whole seconds.
---@field cooldown_duration? string Named handler receiving CcbTechniqueCooldownPayload; called only for an attempted execution, never to draw UI. Invalid results fall back to the base cooldown.
---@field charge_damage? string Named mounted-charge damage handler receiving CcbMountedChargeDamagePayload and returning one finite multiplier. Native code clamps it to 1..max_multiplier; unavailable or invalid callbacks use the native speed-based formula.

---@field cooldown_turns? integer Game-turn cooldown from zero through one day; defaults to zero. cooldown_seconds takes effect when this value is zero. A positive value requires manual_activation.
---@field grapple_action? 'hold'|'drag'|'throw' Requires manual activation, strictly_unarmed, no reach, and positive grapple parameters.
---@field grapple_power? integer Positive grappling leverage percentage; defaults to 100.
---@field grapple_stamina? integer Positive base stamina requirement.
---@field grapple_cooldown_turns? integer Positive shared action cooldown in game turns.
---@field grapple_plan? string Registered handler receiving CcbTechniqueGrapplePayload and returning CcbTechniqueGrapplePlan. Errors reject execution without native fallback.
---@field position_plan? string Registered CcbTechniquePositionPayload -> CcbTechniquePositionPlan handler. Requires manual activation; incompatible with grapple_plan, on_apply and creature-only effects. Targets clear visible adjacent positions, not creatures or vehicles.

---@class CcbMountedChargeDamagePayload
---@field technique_id string Stable native technique id.
---@field character GameHandle Exact rider handle; no borrowed native pointers.
---@field weapon_id string Wielded weapon type id.
---@field completed_steps integer Completed charge movement steps before contact.
---@field mount_speed number Current mount speed including animal walk/trot modifiers, not terrain or movement-cost penalties.
---@field running boolean Whether the rider selected the running movement mode.
---@field damage_type string Weapon charge damage type; only this component is scaled.
---@field multiplier_per_step number Weapon charge bonus per reference-speed step. The core policy caps run-up at five steps and scales its bonus by mount_speed / 300.
---@field max_multiplier number Weapon charge damage multiplier ceiling.

---@class CcbTechniquePositionPayload
---@field technique_id string Stable technique id.
---@field phase 'target'|'execute' Selection preview or final execution; callbacks should be pure and must tolerate repeated previews.
---@field strength integer Current attacker strength.
---@field melee_skill number Current Melee level.
---@field unarmed_skill number Current Unarmed Combat level.
---@field armed boolean Whether a weapon is wielded.
---@field weapon_bash number Wielded weapon bash damage, or zero.
---@field terrain string Selected terrain id.
---@field furniture string Selected furniture id.
---@field window boolean Native window flag.
---@field door boolean Native door flag.
---@field bashable boolean Whether terrain or furniture is bashable.
---@field passable boolean Whether the selected terrain/furniture tile is passable.
---@field bash_strength integer Native bash strength threshold.
---@field bash_resistance integer Native bash resistance.

---@class CcbTechniquePositionPlan
---@field allowed boolean False rejects without native costs; remaining fields are required only when true.
---@field stamina_cost? integer Total stamina cost in [0, 1000000].
---@field move_cost? integer Total move cost in [1, 1000000].
---@field bash_power? integer Normal terrain-bash power in [0, 1000000]; zero performs an empty-space action without damage or combat experience. Never forces terrain destruction.

---@class CcbTechniqueGrapplePayload
---@field technique_id string Stable technique id.
---@field strength integer Current attacker strength.
---@field unarmed_skill number Current attacker Unarmed Combat level.
---@field size_difference integer Target size category minus attacker size category.
---@field target_weight_kg number Current target weight in kilograms.
---@field power integer Configured grappling leverage percentage.
---@field base_stamina integer Configured base stamina requirement.

---@class CcbTechniqueGrapplePlan
---@field allowed boolean False rejects the action; other fields are required only when true.
---@field stamina_cost? integer Nonnegative total stamina cost, at most INT_MAX.
---@field move_cost? integer Positive move cost, at most INT_MAX.
---@field duration_turns? integer Positive hold or knockdown duration, at most INT_MAX. Dragging does not refresh the hold.
---@field damage? number Finite nonnegative bash damage before native armor, at most FLT_MAX; only applied by throws.

---@class CcbTechniqueConditionPayload
---@field technique_id string Stable native technique id.
---@field phase 'menu'|'start'|'continue'|'target' Native activation phase. Target eligibility is checked during manual selection/execution and automatic candidate evaluation.
---@field target? CcbTechniqueTargetSnapshot Present only when a creature target is being checked.
---@field character GameHandle Exact Character being evaluated.
---@field weapon_id string Wielded item id, or an empty string when unarmed.
---@field moves integer Current native move points.
---@field stamina integer Current native stamina.
---@field mounted boolean Whether the Character is mounted.
---@field mount_kind 'none'|'animal'|'mech' Native mount category.
---@field activity_active boolean Whether a native activity is active.
---@field activity_id string Current native activity id, or an empty string when inactive.
---@field grabbed boolean Whether the avatar is grabbing terrain, furniture, or a vehicle.
---@field auto_moving boolean Whether automatic movement is active.
---@field hauling boolean Whether hauling is active.
---@field in_vehicle boolean Native cached passenger state.
---@field controlling_vehicle boolean Whether native vehicle control is active.
---@field crouching boolean Whether the current movement mode is crouching.
---@field prone boolean Whether the current movement mode is prone.
---@field in_shell boolean Whether an active shell mutation encloses the Character.
---@field phase_movement boolean Whether phase movement is active.
---@field can_attack boolean False when a native CANNOT_ATTACK flag is present.
---@field can_move boolean False when a native CANNOT_MOVE flag is present.
---@class CcbTechniqueTargetSnapshot
---@field creature GameHandle Exact selected creature, not a borrowed native pointer.
---@field kind 'avatar'|'npc'|'monster' Native creature category.
---@field hostile boolean Whether the target is hostile to the acting Character. This does not restrict manual targeting.
---@field alive boolean Whether the selected creature is alive.
---@field downed boolean Whether the selected creature is downed or on the ground.
---@field flying boolean Whether the monster is currently flying.
---@field bodytype string Monster body type, or human for Characters.
---@field armed boolean Whether the creature currently has a weapon.
---@field adjacent boolean Native adjacency on the same z-level.
---@field weight_kg number Current target weight in kilograms.
---@field size_difference integer Target size category minus actor size category.
---@field gripped boolean Whether any martial grappling grip is present.
---@field own_grip boolean Whether the acting Character owns the grip.

---@class TechniqueDefinition
---@field id string
local TechniqueDefinition = {}

---@param flag_id string Native technique flag id.
---@return TechniqueDefinition self
function TechniqueDefinition:flag(flag_id) end

---@param attack_vector_id string Native attack-vector id.
---@return TechniqueDefinition self
function TechniqueDefinition:attack_vector(attack_vector_id) end

---@param style_id string Existing or locally staged martial-art style. Appends this technique without replacing style buffs or requirements; rolls back with the content transaction.
---@return TechniqueDefinition self
function TechniqueDefinition:style(style_id) end

---@param category_id string Native weapon category; multiple categories are alternatives.
---@return TechniqueDefinition self
function TechniqueDefinition:weapon_category(category_id) end

---@param damage_type string Native damage type id.
---@param multiplier number Finite value in (0, 10]; replaces the previous multiplier for this damage type.
---@return TechniqueDefinition self
function TechniqueDefinition:damage_multiplier(damage_type, multiplier) end

---@param multiplier number Finite value in (0, 10].
---@return TechniqueDefinition self
function TechniqueDefinition:move_cost_multiplier(multiplier) end

---@param bonus number Finite accuracy adjustment in [-20, 20].
---@return TechniqueDefinition self
function TechniqueDefinition:accuracy_bonus(bonus) end

---@param skill_id string Native skill id.
---@param level integer Non-negative minimum skill level.
---@return TechniqueDefinition self
function TechniqueDefinition:requires_skill(skill_id, level) end
---@param handler_id string Named Lua handler that receives a CcbTechniqueConditionPayload and returns one boolean.
---@return TechniqueDefinition self
function TechniqueDefinition:active_when(handler_id) end

---@param handler_id string
---@return TechniqueDefinition
function TechniqueDefinition:cooldown_duration(handler_id) end
---@param handler_id string Named handler receiving CcbMountedChargeDamagePayload and returning one finite number. Invoked before the native mounted-charge melee attack, only after movement with positive mount speed. Other attacks do not invoke it.
---@return TechniqueDefinition self
function TechniqueDefinition:charge_damage(handler_id) end
---@param handler_id string Named handler receiving CcbTechniqueApplicationContext.
---@return TechniqueDefinition self
function TechniqueDefinition:on_apply(handler_id) end

---@class MartialArtDefinitionOptions
---@field id string Stable martial-art style id.
---@field name string|LocalizedText Player-facing style name; plural text is rejected.
---@field description? string|LocalizedText Style description; plural text is rejected.
---@field initiate_avatar? string|LocalizedText Message shown when the avatar starts the style; plural text is rejected.
---@field initiate_npc? string|LocalizedText Message shown when an NPC starts the style; plural text is rejected.
---@field priority? integer Style selection priority; defaults to 0.
---@field primary_skill? string Primary skill id; empty means unarmed.
---@field learn_difficulty? integer Non-negative learning difficulty.
---@field teachable? boolean Whether the style is teachable; defaults to true.
---@field arm_block? integer Arm-block effectiveness from zero through 100.
---@field leg_block? integer Leg-block effectiveness from zero through 100.
---@field arm_block_with_bio_armor_arms? boolean Arm blocking works with bionic arms.
---@field leg_block_with_bio_armor_legs? boolean Leg blocking works with bionic legs.
---@field strictly_unarmed? boolean Punch daggers and similar only.
---@field strictly_melee? boolean A melee weapon is required.
---@field allow_all_weapons? boolean Any weapon or unarmed works.
---@field force_unarmed? boolean Never use weapons with this style.
---@field prevent_weapon_blocking? boolean Weapon blocking is disabled.

---@class MartialArtDefinition
---@field id string
local MartialArtDefinition = {}

---@param skill_id string Native skill id.
---@param level integer Non-negative skill level at which the style is auto-learned.
---@return MartialArtDefinition self
function MartialArtDefinition:autolearn(skill_id, level) end

---@param technique_id string Native technique id available to the style.
---@return MartialArtDefinition self
function MartialArtDefinition:technique(technique_id) end

---@param item_id string Native item id usable as a style weapon.
---@return MartialArtDefinition self
function MartialArtDefinition:weapon(item_id) end

---@param category_id string Native weapon-category id usable with the style.
---@return MartialArtDefinition self
function MartialArtDefinition:weapon_category(category_id) end
---@param phase CcbMartialArtPhase
---@param handler_id string Named handler receiving CcbMartialArtPhaseContext.
---@return MartialArtDefinition self
function MartialArtDefinition:on(phase, handler_id) end

---@alias CcbMartialArtPhase
---| "static" | "move" | "pause" | "hit" | "attack" | "dodge"
---| "block" | "gethit" | "miss" | "crit" | "kill"

---@class CcbMartialArtPhaseContext
---@field martial_art_id string Stable style ID.
---@field phase CcbMartialArtPhase
---@field character GameHandle Character performing the action.

---@class TrapDefinitionOptions
---@field id string Stable trap id.
---@field name string|LocalizedText Player-facing trap name. Use an explicit empty string for an unnamed trap.
---@field color string Native color name.
---@field symbol string Single map symbol character.
---@field visibility? integer Native signed spotting difficulty; smaller is easier. Negative native values are preserved.
---@field avoidance? integer Non-negative dodge difficulty.
---@field difficulty? integer Disarm difficulty from zero through 99; zero means always disarmable.
---@field action string Native trap action id, such as `spike` or `none`.
---@field spell? string Spell ID used by the native `spell` action.
---@field memorial_male? string|LocalizedText Memorial message for male victims; must pair with memorial_female.
---@field memorial_female? string|LocalizedText Memorial message for female victims; must pair with memorial_male.
---@field trigger_message_u? string|LocalizedText Message shown when the avatar triggers the trap.
---@field trigger_message_npc? string|LocalizedText Message shown when an NPC triggers the trap.
---@field trap_radius? integer Non-negative trigger radius.
---@field benign? boolean Non-dangerous trap without safety queries.
---@field always_invisible? boolean Never visible without special search.
---@field funnel_radius? integer Non-negative funnel collection radius.
---@field comfort? integer Non-negative sleeping comfort.
---@field trigger_weight_grams? integer Minimum thrown weight in grams that triggers the trap; defaults to 500.
---@field sound_threshold_min? integer Non-negative minimum triggering volume.
---@field sound_threshold_max? integer Non-negative maximum triggering volume.

---@class TrapDefinition
---@field id string
local TrapDefinition = {}

---CONSUME_ON_TRIGGER removes the trap after a handled Lua trigger or a successful native action.
---@param flag_id string Native trap flag id.
---@return TrapDefinition self
function TrapDefinition:flag(flag_id) end

---@param item_id string Native item id dropped by disassembly.
---@param quantity? integer Positive quantity; defaults to 1.
---@param charges? integer Positive charges; defaults to 1.
---@return TrapDefinition self
function TrapDefinition:drop(item_id, quantity, charges) end

---@class CcbTrapTriggerContext
---@field trap_id string Native triggered trap id.
---@field position {coordinate_space:'abs_ms',x:integer,y:integer,z:integer} Copied absolute map-square coordinates; use services.coords.tripoint_abs_ms to construct a coordinate value for world services.
---@field creature? GameHandle Exact triggering creature; absent for item/environment triggers.
---@field trigger_kind 'creature'|'item'|'environment'

---@param handler_id string Named handler receiving CcbTrapTriggerContext. Return true to continue with the native action, or false/nil to mark the trigger as handled.
---@return TrapDefinition self
function TrapDefinition:on_trigger(handler_id) end

---@class ConstructionDefinitionOptions
---@field id string Stable construction id.
---@field group string Native construction-group id.
---@field category? string Native construction-category id.
---@field pre_note? string Note shown alongside the requirements.
---@field post_terrain? string Terrain or furniture id created on success.
---@field byproducts? string Item group spawned on success.
---@field requirements? RequirementDefinition Unnamed builder copied as the construction's inline requirements.
---@field duration_moves? integer Non-negative base duration in moves.
---@field activity_level? number Non-negative native exertion multiplier; defaults to 1.

---@class ConstructionDefinition
---@field id string
local ConstructionDefinition = {}

---@param skill_id string Native skill id.
---@param level integer Non-negative minimum skill level.
---@return ConstructionDefinition self
function ConstructionDefinition:requires_skill(skill_id, level) end

---@param requirement_id string Native requirement id consumed by the construction.
---@param multiplier integer Positive requirement multiplier.
---@return ConstructionDefinition self
function ConstructionDefinition:using_requirement(requirement_id, multiplier) end

---@param name string Built-in construction placement check, such as "check_empty".
---@return ConstructionDefinition self
function ConstructionDefinition:precheck(name) end

---@param terrain_id string Terrain or furniture id required before the construction.
---@return ConstructionDefinition self
function ConstructionDefinition:pre_terrain(terrain_id) end

---@param flag_id string Native flag required before the construction.
---@param force_terrain? boolean Whether the flag forces the terrain check.
---@return ConstructionDefinition self
function ConstructionDefinition:pre_flag(flag_id, force_terrain) end

---@param flag_id string Native flag applied after the construction.
---@return ConstructionDefinition self
function ConstructionDefinition:post_flag(flag_id) end

---@class TileBashOptions
---@field minimum_strength? integer Native minimum bash strength; defaults to -1.
---@field maximum_strength? integer Native maximum bash strength; defaults to -1.
---@field sound? string|LocalizedText Sound on success.
---@field failure_sound? string|LocalizedText Sound on failure.
---@field drops? string Existing or same-transaction item group id; defaults to EMPTY_GROUP.
---@field result? string Tile of the same kind placed on success. Furniture defaults to f_null.

---@class TerrainBashOptions: TileBashOptions
---@field result string Terrain placed on success.
---@field result_from_above? string Terrain placed when bashed from above; defaults to result.

---@class TerrainShootOptions
---@field chance_to_hit? integer Percentage chance to be hit; defaults to 100.
---@field reduce_damage integer[] Inclusive minimum and maximum projectile reduction.
---@field reduce_damage_laser integer[] Inclusive minimum and maximum laser reduction.
---@field destroy_damage integer[] Inclusive damage thresholds for destroying the terrain.
---@field no_laser_destroy? boolean Whether a laser is prevented from destroying the terrain.

---@class CcbMapColorGradingMask
---@field color? string|integer[] Opaque hex/named RGB color or dense three-channel RGB array (0..255); random selectors and console color names are rejected.
---@field intensity? number Finite 0..1 recoloring strength; defaults to 1. Terrain and furniture do not support sprite opacity changes.

---@class FurnitureDefinitionOptions
---@field id string Stable furniture id.
---@field name string|LocalizedText Player-facing furniture name.
---@field description? string|LocalizedText Furniture description.
---@field color string Native color name.
---@field color_grading_mask? CcbMapColorGradingMask Type-level sprite recoloring; omitted or nil means no grading in this complete definition.
---@field symbol string Single map symbol character.
---@field looks_like? string Native tileset fallback furniture id.
---@field coverage? integer Native signed-int concealment coverage.
---@field move_cost_mod? integer Native signed-int move cost modifier; negative values make the furniture impassable.
---@field required_str? integer Native movement strength requirement; -1 prevents moving the furniture.
---@field light_emitted? integer Non-negative light emitted.
---@field comfort? integer Non-negative sleeping comfort.
---@field max_volume_ml? integer Non-negative native signed-int tile storage volume in milliliters; omission uses the game's DEFAULT_TILE_VOLUME.
---@field mass_grams? integer Non-negative furniture mass in grams.
---@field keg_capacity_ml? integer Non-negative keg storage volume in milliliters.
---@field transparent? boolean Whether sight passes through.
---@field open? string Furniture id to transform into when opened.
---@field close? string Furniture id to transform into when closed.
---@field lockpick_result? string Furniture id to transform into when lockpicked.
---@field crafting_pseudo_item? string Item id used for in-place crafting.
---@field deployed_item? string Item id that deploys this furniture.
---@field builtin_examine? string Native examine action, such as deployed_furniture.
---@field surgery_skill_multiplier? number Positive native surgery skill multiplier for autodocs.
---@field bash? TileBashOptions
---@field deconstruct_drops? string Item group recovered by deconstructing the furniture.

---@class FurnitureDefinition
---@field id string
local FurnitureDefinition = {}

---@param flag_id string Native furniture flag id.
---@return FurnitureDefinition self
function FurnitureDefinition:flag(flag_id) end
---@param handler_id string
---@return FurnitureDefinition self
function FurnitureDefinition:on_examine(handler_id) end

---@class TerrainDefinitionOptions
---@field id string Stable terrain id.
---@field copy_from? string Concrete terrain or native abstract to inherit. An earlier Lua terrain may also be inherited.
---@field name? string|LocalizedText Player-facing terrain name. Required without copy_from.
---@field description? string|LocalizedText Terrain description.
---@field color? string Native color name. Required without copy_from.
---@field color_grading_mask? CcbMapColorGradingMask Type-level sprite recoloring; omitted or nil means no grading in this complete definition.
---@field symbol? string Single map symbol character. Required without copy_from.
---@field looks_like? string Native tileset fallback id; defaults to the parent id when inherited.
---@field move_cost? integer Non-negative move cost modifier.
---@field coverage? integer Native signed-int concealment coverage.
---@field light_emitted? integer Non-negative light emitted.
---@field light_color? integer[] Three RGB channels from 0 through 255.
---@field comfort? integer Non-negative sleeping comfort.
---@field max_volume_ml? integer Non-negative tile storage volume in milliliters. Fresh terrain defaults to DEFAULT_TILE_VOLUME.
---@field heat_radiation? integer Non-negative heat radiated.
---@field transparent? boolean Whether sight passes through.
---@field connect_groups? string[] Replaces inherited groups that other terrain can connect to.
---@field connects_to? string[] Replaces inherited target groups this terrain connects to.
---@field bash? TerrainBashOptions Replaces the inherited bash behavior.
---@field shoot? TerrainShootOptions Replaces the inherited projectile resistance.
---@field open? string Terrain id to transform into when opened.
---@field close? string Terrain id to transform into when closed.
---@field transforms_into? string Terrain id to transform into.
---@field roof? string Terrain id acting as this terrain's roof.
---@field lockpick_result? string Terrain id to transform into when lockpicked.
---@field trap? string Native trap id embedded in this terrain.

---@class TerrainDefinition
---@field id string
local TerrainDefinition = {}

---@param flag_id string Native terrain flag id.
---@return TerrainDefinition self
function TerrainDefinition:flag(flag_id) end
---@param handler_id string
---@return TerrainDefinition self
function TerrainDefinition:on_examine(handler_id) end

---@class GateDefinitionOptions
---@field id string Stable gate id; the matching terrain acts as the winch.
---@field door string Terrain id acting as the gate door.
---@field floor string Terrain id acting as the gate floor.
---@field pull_message? string Message shown when the gate is pulled.
---@field open_message? string Message shown when the gate opens.
---@field close_message? string Message shown when the gate closes.
---@field fail_message? string Message shown when the gate fails.
---@field moves? integer Non-negative operation cost in moves.
---@field bashing_damage? integer Non-negative damage dealt by the closing gate.

---@class GateDefinition
---@field id string
local GateDefinition = {}

---@param terrain_id string Terrain id usable as a gate wall section.
---@return GateDefinition self
function GateDefinition:wall(terrain_id) end

---@class FaultDefinitionOptions
---@field id string Stable fault id.
---@field fault_type string Fault type id grouping faults by item prefix.
---@field name string Player-facing fault name.
---@field description? string Fault description.
---@field item_prefix? string Prefix added to the affected item name.
---@field item_suffix? string Suffix added to the affected item name.
---@field message? string Message shown when the fault is discovered.
---@field color? string Native color name.
---@field price_modifier? number Item price multiplier; defaults to 1.
---@field degradation_mod? integer Temporary degradation added by the fault.
---@field instant_damage? integer Damage applied when the fault appears.
---@field contact_area_mod? number Contact-area multiplier.
---@field rolling_resistance_mod? number Rolling-resistance multiplier.
---@field vehicle_move_penalty_mod? integer Vehicle move penalty.
---@field encumbrance_mod_flat? integer Flat encumbrance modifier.
---@field encumbrance_mod_mult? number Encumbrance multiplier.
---@field affected_by_degradation? boolean Whether degradation affects the fault.

---@class FaultDefinition
---@field id string
local FaultDefinition = {}

---@param flag_id string Native fault flag id.
---@return FaultDefinition self
function FaultDefinition:flag(flag_id) end

---@param fault_id string Fault id blocked by this fault.
---@return FaultDefinition self
function FaultDefinition:block_fault(fault_id) end

---@param fix_id string Fault-fix id usable on this fault.
---@return FaultDefinition self
function FaultDefinition:fix(fix_id) end

---@class FaultFixDefinitionOptions
---@field id string Stable fault-fix id.
---@field name string Player-facing fix name.
---@field success_msg? string Message shown on a successful fix.
---@field time_seconds? integer Non-negative fix duration in seconds.
---@field mod_damage? integer Damage modifier applied by the fix.
---@field mod_degradation? integer Degradation modifier applied by the fix.

---@class FaultFixDefinition
---@field id string
local FaultFixDefinition = {}

---@param skill_id string Native skill id.
---@param level integer Non-negative minimum skill level.
---@return FaultFixDefinition self
function FaultFixDefinition:requires_skill(skill_id, level) end

---@param fault_id string Fault id removed by the fix.
---@return FaultFixDefinition self
function FaultFixDefinition:removes_fault(fault_id) end

---@param fault_id string Fault id added by the fix.
---@return FaultFixDefinition self
function FaultFixDefinition:adds_fault(fault_id) end

---@class DreamDefinitionOptions
---@field category string Mutation category that triggers the dream.
---@field strength? integer Non-negative category strength required.

---@class DreamDefinition
local DreamDefinition = {}

---@param text string Dream message text.
---@return DreamDefinition self
function DreamDefinition:message(text) end

---@class AchievementDefinitionOptions
---@field id string Stable achievement id.
---@field name string Player-facing achievement name.
---@field description? string Achievement description.
---@field is_conduct? boolean Whether this is a conduct tracked by the legacy conduct UI.

---@class AchievementDefinition
---@field id string
local AchievementDefinition = {}

---@param achievement_id string Achievement id hidden while this one is visible.
---@return AchievementDefinition self
function AchievementDefinition:hidden_by(achievement_id) end

---@class ConductDefinitionOptions
---@field id string Stable conduct id.
---@field name string Player-facing conduct name.
---@field description? string Conduct description.

---@class BlacklistDefinitionOptions
---@field kind 'item'|'trait'|'monster'|'scenario'|'profession'|'charge_removal'|'temperature_removal' Native blacklist target kind.
---@field whitelist? boolean Whether entries are whitelisted instead.
---@field exclusive? boolean Only for monster whitelists. A populated exclusive whitelist blocks monsters not matched by an entry, category, or species.

---@class BlacklistDefinition
local BlacklistDefinition = {}

---@param entry_id string Native id added to the blacklist or whitelist.
---@return BlacklistDefinition self
function BlacklistDefinition:entry(entry_id) end

---Add a native category to a monster blacklist or whitelist.
---@param category_id string
---@return BlacklistDefinition self
function BlacklistDefinition:category(category_id) end

---Add a native species to a monster blacklist or whitelist.
---@param species_id string
---@return BlacklistDefinition self
function BlacklistDefinition:species(species_id) end

---@class MapExtraDefinitionOptions
---@field id string Stable map-extra id.
---@field name string|LocalizedText Player-facing map-extra name.
---@field description? string|LocalizedText Map-extra description.
---@field generator_id? string ID in the selected native generator registry.
---@field generator_method? 'null'|'map_extra_function'|'mapgen'|'update_mapgen' Defaults to `null`.
---@field autonote_visibility? 'none'|'always'|'vague'|'outlines'|'details'|'full'|'same_tile' Defaults to `none`.
---@field z_levels? integer[] Inclusive minimum and maximum z levels. Defaults to all levels.
---@field symbol? string Single map symbol character.
---@field color? string Native color name.

---@class MapExtraDefinition
---@field id string
local MapExtraDefinition = {}

---@param flag_id string Native map-extra flag id.
---@return MapExtraDefinition self
function MapExtraDefinition:flag(flag_id) end

---@class WeatherGeneratorDefinitionOptions
---@field id string Stable weather-generator id.
---@field inherits? string Existing generator or an earlier generator in this transaction. Omitted fields retain the parent value.
---@field climate_station? string Regional climate station id; an empty string disables station-based climate.
---@field base_temperature? number Base temperature.
---@field base_humidity? number Base humidity.
---@field base_pressure? number Base pressure.
---@field base_wind? number Base wind speed.
---@field base_wind_distrib_peaks? integer Non-negative wind distribution peaks.
---@field base_wind_season_variation? integer Signed native seasonal wind variation divisor.
---@field summer_temp_manual_mod? integer Summer temperature modifier.
---@field spring_temp_manual_mod? integer Spring temperature modifier.
---@field autumn_temp_manual_mod? integer Autumn temperature modifier.
---@field winter_temp_manual_mod? integer Winter temperature modifier.
---@field spring_humidity_manual_mod? integer Spring humidity modifier.
---@field summer_humidity_manual_mod? integer Summer humidity modifier.
---@field autumn_humidity_manual_mod? integer Autumn humidity modifier.
---@field winter_humidity_manual_mod? integer Winter humidity modifier.

---@class WeatherGeneratorDefinition
---@field id string
local WeatherGeneratorDefinition = {}

---@param weather_id string Weather type id excluded from this generator.
---@return WeatherGeneratorDefinition self
function WeatherGeneratorDefinition:blacklisted_weather(weather_id) end

---@param weather_id string Weather type id forced into this generator.
---@return WeatherGeneratorDefinition self
function WeatherGeneratorDefinition:whitelisted_weather(weather_id) end

---Replace the inherited blacklist with an empty list; subsequent blacklisted_weather calls append.
---@return WeatherGeneratorDefinition self
function WeatherGeneratorDefinition:clear_blacklist() end

---Replace the inherited whitelist with an empty list; subsequent whitelisted_weather calls append.
---@return WeatherGeneratorDefinition self
function WeatherGeneratorDefinition:clear_whitelist() end

---@class MigrationDefinitionOptions
---@field kind 'bionic'|'effect'|'field_type'|'furniture'|'oter'|'overmap_special'|'proficiency'|'terrain'|'trap'|'var'|'vehicle_part' Native migration target kind.
---@field from string Legacy id being migrated.
---@field to? string New id; empty means removed.

---@class MigrationDefinition
local MigrationDefinition = {}

---@class ItemMigrationContentOptions
---@field id string Item id inserted into the migrated item.
---@field count integer Nonnegative item count or count-by-charges quantity.

---@class ItemMigrationDefinitionOptions
---@field from string|string[] Legacy item id or dense array of ids.
---@field to string Replacement item id.
---@field from_variant? string Apply only when the old item has this variant.
---@field variant? string Variant assigned on the resulting item.
---@field flags? string[] Item flags added on migration.
---@field charges? integer Positive charges replace the saved charge count; zero preserves it.
---@field contents? ItemMigrationContentOptions[] Items inserted in the declared order.
---@field sealed? boolean Seal migrated contents; defaults to true.
---@field reset_item_vars? boolean Reset instance variables to the replacement item's defaults.

---@class ItemMigrationDefinition
local ItemMigrationDefinition = {}

---@class TraitGroupDefinitionOptions
---@field id string Stable trait-group id.

---@class TraitGroupDefinition
---@field id string
end
local TraitGroupDefinition = {}

---@class MonsterAdjustmentDefinitionOptions
---@field species string Native species id adjusted by this entry.
---@field stat? string Stat name adjusted (speed, hp, armor...).
---@field stat_adjust? number Stat multiplier; defaults to 1.
---@field flag? string Monster flag toggled by this entry.
---@field flag_val? boolean Flag value; defaults to false.
---@field special? string Special attack adjusted by this entry.

---@class MonsterAdjustmentDefinition
do
local MonsterAdjustmentDefinition = {}

---@param trait_id string Native trait id weighted by this group.
---@param weight integer Positive weight.
---@param variant? string Native mutation variant id.
---@return TraitGroupDefinition self
function TraitGroupDefinition:trait(trait_id, weight, variant) end

---@param group_id string Existing trait-group id.
---@param weight integer Positive weight.
---@return TraitGroupDefinition self
function TraitGroupDefinition:group(group_id, weight) end

---@class ShopkeeperEntryOptions
---@field item? string Item id matched by this entry.
---@field category? string Item-category id matched by this entry.
---@field item_group? string Item-group id matched by this entry.
---@field message? string Message shown when the entry matches.

---@class ShopkeeperDefinitionOptions
---@field id string Stable shopkeeper rule id.
---@field message? string|LocalizedText Override message shown when entries match.
---@field default_rate? integer Default consumption rate.
---@field junk_threshold_cents? integer Minimum item value in cents before a shopkeeper treats it as junk; defaults to 1.
---@field predicate? string Named boolean handler for a dynamic whitelist; receives a detached ShopkeeperWhitelistPayload.

---@class ShopkeeperWhitelistPayload
---@field item table Detached item fields: id, category_id, comestible, food, medication, base_enjoyment, fresh, going_bad, and rotten.
---@field shopkeeper table Detached NPC fields: name, class_id, and faction_id.

---@class ShopkeeperDefinition
---@field id string
local ShopkeeperDefinition = {}

---@param item string Item id matched by this entry.
---@param category string Item-category id matched by this entry.
---@param item_group string Item-group id matched by this entry.
---@param message string|LocalizedText Message shown when the entry matches.
---@param rate? integer Optional consumption rate override for ShopkeeperConsumptionRates entries.
---@return ShopkeeperDefinition self
function ShopkeeperDefinition:entry(item, category, item_group, message, rate) end

---@class MagicTypeDefinitionOptions
---@field id string Stable magic-system id.
---@field energy? 'hp'|'mana'|'stamina'|'bionic'|'vitamin'|'none' Native resource consumed by spells; defaults to none.
---@field vitamin? string Required native Vitamin id when energy is vitamin.
---@field energy_color? string Native color name used for the resource display; defaults to cyan.
---@field cannot_cast_message? string Message shown when a casting restriction is active.
---@field max_book_level? integer Maximum level learnable from books; omitted means no type-level override.
---@field failure_cost_fraction? number Non-negative default fraction of the successful spell cost paid on failure.
---@field failure_experience_fraction? number Non-negative default fraction of casting experience awarded on failure.

---@class MagicTypeDefinition
---@field id string
local MagicTypeDefinition = {}

---@param flag_id string Character flag that prevents casting spells of this type.
---@return MagicTypeDefinition self
function MagicTypeDefinition:cannot_cast_when(flag_id) end

---@param level_for_experience_handler string Named handler receiving `{ magic_type_id, spell_id, phase, input, experience, caster }` and returning a non-negative level.
---@param experience_for_level_handler string Named handler receiving `{ magic_type_id, spell_id, phase, input, level, caster }` and returning non-negative required experience.
---@return MagicTypeDefinition self
function MagicTypeDefinition:progression(level_for_experience_handler, experience_for_level_handler) end

---@param handler_id string Named handler returning non-negative casting experience from `{ magic_type_id, spell_id, phase, caster }`.
---@return MagicTypeDefinition self
function MagicTypeDefinition:casting_experience(handler_id) end

---@param handler_id string Named handler returning a failure chance from zero through one.
---@return MagicTypeDefinition self
function MagicTypeDefinition:failure_chance(handler_id) end

---@param handler_id string Named handler returning a non-negative failed-cast cost fraction.
---@return MagicTypeDefinition self
function MagicTypeDefinition:failure_cost(handler_id) end

---@param handler_id string Named handler returning a non-negative failed-cast experience fraction.
---@return MagicTypeDefinition self
function MagicTypeDefinition:failure_experience(handler_id) end

---@param handler_id string Named side-effect handler receiving `{ magic_type_id, spell_id, caster }` after a cast fails.
---@return MagicTypeDefinition self
function MagicTypeDefinition:on_failure(handler_id) end

---@class MovementModeDefinitionOptions
---@field id string Stable movement-mode id.
---@field name? string|LocalizedText Player-facing mode name; defaults to id. Plural text is rejected.
---@field kind? 'prone'|'crouching'|'walking'|'running' Native posture/movement category.
---@field character_symbol string Exactly one Unicode codepoint used in character state.
---@field panel_symbol string Exactly one Unicode codepoint used by the movement panel.
---@field panel_color? string Native panel color; defaults to white.
---@field symbol_color? string Native character-symbol color; defaults to white.
---@field exertion? number Non-negative metabolic activity level; defaults to 1.
---@field riding_exertion? number Non-negative metabolic level while riding; defaults to zero.
---@field stamina_multiplier? number Non-negative stamina cost multiplier; defaults to one.
---@field sound_multiplier? number Non-negative movement sound multiplier; defaults to one.
---@field speed_multiplier? number Positive movement-speed multiplier; defaults to one.
---@field mech_power_kilojoules? integer Non-negative mech energy cost; defaults to two.
---@field swim_speed_modifier? integer Native swim-speed adjustment; defaults to zero.
---@field stop_hauling? boolean Whether entering the mode stops hauling.

---@class MovementModeMessageOptions
---@field prepare string|LocalizedText Message shown while preparing to change mode; plural text is rejected.
---@field success string|LocalizedText Message shown after a successful change; plural text is rejected.
---@field failure? string|LocalizedText Message shown after a failed change; plural text is rejected.

---@class MovementModeDefinition
---@field id string
local MovementModeDefinition = {}

---@param steed 'none'|'animal'|'mech'
---@param options MovementModeMessageOptions
---@return MovementModeDefinition self
function MovementModeDefinition:messages(steed, options) end

---@class RegionSettingsRavineDefinitionOptions
---@field id string Stable region settings ravine id.
---@field num_ravines? integer Number of ravines; defaults to 0.
---@field ravine_range? integer Ravine range; defaults to 45.
---@field ravine_width? integer Ravine width; defaults to 1.
---@field ravine_depth? integer Ravine depth; defaults to -3.

---@class RegionSettingsRavineDefinition
---@field id string
local RegionSettingsRavineDefinition = {}

---@param count integer
---@return RegionSettingsRavineDefinition self
function RegionSettingsRavineDefinition:num_ravines(count) end

---@param range integer
---@return RegionSettingsRavineDefinition self
function RegionSettingsRavineDefinition:ravine_range(range) end

---@param width integer
---@return RegionSettingsRavineDefinition self
function RegionSettingsRavineDefinition:ravine_width(width) end

---@param depth integer
---@return RegionSettingsRavineDefinition self
function RegionSettingsRavineDefinition:ravine_depth(depth) end

---@class RegionSettingsLakeAliasOptions
---@field om_terrain string Overmap terrain id or prefix.
---@field alias string Alias overmap terrain id.
---@field om_terrain_match_type? 'exact'|'type'|'subtype'|'prefix'|'contains' Match type; defaults to exact. Legacy uppercase spellings are also accepted.

---@class RegionSettingsLakeDefinitionOptions
---@field id string Stable region settings lake id.
---@field noise_threshold_lake? number Lake noise threshold; defaults to 0.25.
---@field lake_size_min? integer Minimum lake size; defaults to 20.
---@field lake_depth? integer Lake depth; defaults to -5.
---@field invert_lakes? boolean Whether to invert lakes; defaults to false.
---@field surface? string Surface terrain id; defaults to "lake_surface".
---@field surface_ter? string Surface terrain id; alias for surface.
---@field shore? string Shore terrain id; defaults to "lake_shore".
---@field shore_ter? string Shore terrain id; alias for shore.
---@field interior? string Interior terrain id; defaults to "lake_water_cube".
---@field interior_ter? string Interior terrain id; alias for interior.
---@field bed? string Bed terrain id; defaults to "lake_bed".
---@field bed_ter? string Bed terrain id; alias for bed.
---@field shore_extendable_overmap_terrain? string[] Overmap terrains allowed for shore extension.
---@field shore_extendable_overmap_terrain_aliases? RegionSettingsLakeAliasOptions[] Overmap terrain aliases.

---@class RegionSettingsLakeDefinition
---@field id string
local RegionSettingsLakeDefinition = {}

---@param threshold number
---@return RegionSettingsLakeDefinition self
function RegionSettingsLakeDefinition:noise_threshold_lake(threshold) end

---@param size integer
---@return RegionSettingsLakeDefinition self
function RegionSettingsLakeDefinition:lake_size_min(size) end

---@param depth integer
---@return RegionSettingsLakeDefinition self
function RegionSettingsLakeDefinition:lake_depth(depth) end

---@param invert boolean
---@return RegionSettingsLakeDefinition self
function RegionSettingsLakeDefinition:invert_lakes(invert) end

---@param terrain string
---@return RegionSettingsLakeDefinition self
function RegionSettingsLakeDefinition:surface_ter(terrain) end

---@param terrain string
---@return RegionSettingsLakeDefinition self
function RegionSettingsLakeDefinition:shore_ter(terrain) end

---@param terrain string
---@return RegionSettingsLakeDefinition self
function RegionSettingsLakeDefinition:interior_ter(terrain) end

---@param terrain string
---@return RegionSettingsLakeDefinition self
function RegionSettingsLakeDefinition:bed_ter(terrain) end

---@param terrain string
---@return RegionSettingsLakeDefinition self
function RegionSettingsLakeDefinition:shore_extendable_terrain(terrain) end

---@param options_or_terrain RegionSettingsLakeAliasOptions|string Alias options, or the source overmap terrain for the positional form.
---@param alias? string Required alias terrain when using the positional form.
---@param match_type? 'exact'|'type'|'subtype'|'prefix'|'contains' Optional positional match type; legacy uppercase spellings are accepted.
---@return RegionSettingsLakeDefinition self
function RegionSettingsLakeDefinition:shore_extendable_alias(options_or_terrain, alias, match_type) end

---@class RegionSettingsOceanDefinitionOptions
---@field id string Stable region settings ocean id.
---@field noise_threshold_ocean? number Ocean noise threshold; defaults to 0.25.
---@field ocean_size_min? integer Minimum ocean size; defaults to 100.
---@field ocean_depth? integer Ocean depth; defaults to -9.
---@field ocean_start_north? integer Distance to north edge; optional.
---@field ocean_start_east? integer Distance to east edge; optional.
---@field ocean_start_west? integer Distance to west edge; optional.
---@field ocean_start_south? integer Distance to south edge; optional.
---@field sandy_beach_width? integer Sandy beach width; defaults to 2.

---@class RegionSettingsOceanDefinition
---@field id string
local RegionSettingsOceanDefinition = {}

---@param threshold number
---@return RegionSettingsOceanDefinition self
function RegionSettingsOceanDefinition:noise_threshold_ocean(threshold) end

---@param size integer
---@return RegionSettingsOceanDefinition self
function RegionSettingsOceanDefinition:ocean_size_min(size) end

---@param depth integer
---@return RegionSettingsOceanDefinition self
function RegionSettingsOceanDefinition:ocean_depth(depth) end

---@param distance integer|nil Pass nil to clear the optional distance.
---@return RegionSettingsOceanDefinition self
function RegionSettingsOceanDefinition:ocean_start_north(distance) end

---@param distance integer|nil Pass nil to clear the optional distance.
---@return RegionSettingsOceanDefinition self
function RegionSettingsOceanDefinition:ocean_start_east(distance) end

---@param distance integer|nil Pass nil to clear the optional distance.
---@return RegionSettingsOceanDefinition self
function RegionSettingsOceanDefinition:ocean_start_west(distance) end

---@param distance integer|nil Pass nil to clear the optional distance.
---@return RegionSettingsOceanDefinition self
function RegionSettingsOceanDefinition:ocean_start_south(distance) end

---@param width integer
---@return RegionSettingsOceanDefinition self
function RegionSettingsOceanDefinition:sandy_beach_width(width) end

---@class RegionSettingsForestDefinitionOptions
---@field id string Stable region settings forest id.
---@field noise_threshold_forest? number Forest noise threshold; defaults to 0.25.
---@field noise_threshold_forest_thick? number Thick forest noise threshold; defaults to 0.3.
---@field noise_threshold_swamp_adjacent_water? number Swamp adjacent water noise threshold; defaults to 0.3.
---@field noise_threshold_swamp_isolated? number Isolated swamp noise threshold; defaults to 0.6.
---@field river_floodplain_buffer_distance_min? integer Minimum floodplain buffer distance; defaults to 3.
---@field river_floodplain_buffer_distance_max? integer Maximum floodplain buffer distance; defaults to 15.
---@field forest_threshold_limit? number Forest threshold limit (max_forest); defaults to 0.395.
---@field max_forest? number Forest threshold limit; alias for forest_threshold_limit.
---@field forest_threshold_increase? number[] Forest threshold increase array of 4 floats; defaults to {0, 0, 0, 0}.

---@class RegionSettingsForestDefinition
---@field id string
local RegionSettingsForestDefinition = {}

---@param threshold number
---@return RegionSettingsForestDefinition self
function RegionSettingsForestDefinition:noise_threshold_forest(threshold) end

---@param threshold number
---@return RegionSettingsForestDefinition self
function RegionSettingsForestDefinition:noise_threshold_forest_thick(threshold) end

---@param threshold number
---@return RegionSettingsForestDefinition self
function RegionSettingsForestDefinition:noise_threshold_swamp_adjacent_water(threshold) end

---@param threshold number
---@return RegionSettingsForestDefinition self
function RegionSettingsForestDefinition:noise_threshold_swamp_isolated(threshold) end

---@param distance integer
---@return RegionSettingsForestDefinition self
function RegionSettingsForestDefinition:river_floodplain_buffer_distance_min(distance) end

---@param distance integer
---@return RegionSettingsForestDefinition self
function RegionSettingsForestDefinition:river_floodplain_buffer_distance_max(distance) end

---@param limit number
---@return RegionSettingsForestDefinition self
function RegionSettingsForestDefinition:forest_threshold_limit(limit) end

---@param increase number[]
---@return RegionSettingsForestDefinition self
function RegionSettingsForestDefinition:forest_threshold_increase(increase) end

---@class RegionSettingsRiverDefinitionOptions
---@field id string Stable region settings river id.
---@field river_scale? integer River scale; defaults to 1.
---@field river_frequency? number River frequency; defaults to 1.5.
---@field river_branch_chance? number River branch chance; defaults to 64.0.
---@field river_branch_remerge_chance? number River branch remerge chance; defaults to 4.0.
---@field river_branch_scale_decrease? number River branch scale decrease; defaults to 1.0.

---@class RegionSettingsRiverDefinition
---@field id string
local RegionSettingsRiverDefinition = {}

---@param scale integer
---@return RegionSettingsRiverDefinition self
function RegionSettingsRiverDefinition:river_scale(scale) end

---@param frequency number
---@return RegionSettingsRiverDefinition self
function RegionSettingsRiverDefinition:river_frequency(frequency) end

---@param chance number
---@return RegionSettingsRiverDefinition self
function RegionSettingsRiverDefinition:river_branch_chance(chance) end

---@param chance number
---@return RegionSettingsRiverDefinition self
function RegionSettingsRiverDefinition:river_branch_remerge_chance(chance) end

---@param decrease number
---@return RegionSettingsRiverDefinition self
function RegionSettingsRiverDefinition:river_branch_scale_decrease(decrease) end

---@class RegionSettingsForestMapgenDefinitionOptions
---@field id string Stable region settings forest mapgen id.
---@field biomes? string[] Forest biome mapgen ids; defaults to {}.

---@class RegionSettingsForestMapgenDefinition
---@field id string
local RegionSettingsForestMapgenDefinition = {}

---@param biome_id string
---@return RegionSettingsForestMapgenDefinition self
function RegionSettingsForestMapgenDefinition:biome(biome_id) end

---@param biomes string[]
---@return RegionSettingsForestMapgenDefinition self
function RegionSettingsForestMapgenDefinition:biomes(biomes) end

---@class RegionSettingsMapExtrasDefinitionOptions
---@field id string Stable region settings map extras id.
---@field extras? string[] Map extra collection ids; defaults to {}.

---@class RegionSettingsMapExtrasDefinition
---@field id string
local RegionSettingsMapExtrasDefinition = {}

---@param extra_id string
---@return RegionSettingsMapExtrasDefinition self
function RegionSettingsMapExtrasDefinition:extra(extra_id) end

---@param extras string[]
---@return RegionSettingsMapExtrasDefinition self
function RegionSettingsMapExtrasDefinition:extras(extras) end

---@class RegionSettingsTerrainFurnitureDefinitionOptions
---@field id string Stable region settings terrain furniture id.
---@field ter_furn? string[] Region terrain furniture ids; defaults to {}.

---@class RegionSettingsTerrainFurnitureDefinition
---@field id string
local RegionSettingsTerrainFurnitureDefinition = {}

---@param tf_id string
---@return RegionSettingsTerrainFurnitureDefinition self
function RegionSettingsTerrainFurnitureDefinition:terrain_furniture(tf_id) end

---@param ter_furn string[]
---@return RegionSettingsTerrainFurnitureDefinition self
function RegionSettingsTerrainFurnitureDefinition:ter_furn(ter_furn) end

---@alias PlatformWeightedEntry string|[string, integer]

---@class RegionSettingsForestTrailDefinitionOptions
---@field id string Stable region settings forest trail id.
---@field chance? integer Forest trail chance; defaults to 1.
---@field border_point_chance? integer Border point chance; defaults to 2.
---@field minimum_forest_size? integer Minimum forest size; defaults to 50.
---@field random_point_min? integer Random point min; defaults to 4.
---@field random_point_max? integer Random point max; defaults to 50.
---@field random_point_size_scalar? integer Random point size scalar; defaults to 100.
---@field trailhead_chance? integer Trailhead chance; defaults to 1.
---@field trailhead_road_distance? integer Trailhead road distance; defaults to 6.
---@field trailheads? PlatformWeightedEntry[] Trailheads; duplicate ids replace the prior weight.

---@class RegionSettingsForestTrailDefinition
---@field id string
local RegionSettingsForestTrailDefinition = {}

---@param value integer
---@return RegionSettingsForestTrailDefinition self
function RegionSettingsForestTrailDefinition:chance(value) end

---@param value integer
---@return RegionSettingsForestTrailDefinition self
function RegionSettingsForestTrailDefinition:border_point_chance(value) end

---@param value integer
---@return RegionSettingsForestTrailDefinition self
function RegionSettingsForestTrailDefinition:minimum_forest_size(value) end

---@param value integer
---@return RegionSettingsForestTrailDefinition self
function RegionSettingsForestTrailDefinition:random_point_min(value) end

---@param value integer
---@return RegionSettingsForestTrailDefinition self
function RegionSettingsForestTrailDefinition:random_point_max(value) end

---@param value integer
---@return RegionSettingsForestTrailDefinition self
function RegionSettingsForestTrailDefinition:random_point_size_scalar(value) end

---@param value integer
---@return RegionSettingsForestTrailDefinition self
function RegionSettingsForestTrailDefinition:trailhead_chance(value) end

---@param value integer
---@return RegionSettingsForestTrailDefinition self
function RegionSettingsForestTrailDefinition:trailhead_road_distance(value) end

---@param special_id string Overmap special id.
---@param weight integer Positive weight.
---@return RegionSettingsForestTrailDefinition self
function RegionSettingsForestTrailDefinition:trailhead(special_id, weight) end

---@param special_id string Overmap special id.
---@param weight integer Positive weight.
---@return RegionSettingsForestTrailDefinition self
function RegionSettingsForestTrailDefinition:add_trailhead(special_id, weight) end

---@class RegionSettingsHighwayDefinitionOptions
---@field id string Stable region settings highway id.
---@field width_of_segments? integer Width of segments; defaults to 2.
---@field straightness_chance? number Straightness chance; defaults to 0.6.
---@field reserved_terrain_id? string Reserved terrain id.
---@field reserved_terrain_water_id? string Reserved terrain water id.
---@field segment_flat_special? string Segment flat special.
---@field segment_ramp_special? string Segment ramp special.
---@field segment_road_bridge_special? string Segment road bridge special.
---@field segment_bridge_special? string Segment bridge special.
---@field segment_bridge_supports_special? string Segment bridge supports special.
---@field segment_overpass_special? string Segment overpass special.
---@field clockwise_slant_special? string Clockwise slant special.
---@field counterclockwise_slant_special? string Counterclockwise slant special.
---@field fallback_onramp_special? string Fallback onramp special.
---@field fallback_bend_special? string Fallback bend special.
---@field fallback_three_way_intersection_special? string Fallback three way intersection special.
---@field fallback_four_way_intersection_special? string Fallback four way intersection special.
---@field fallback_supports? string Fallback supports.
---@field four_way_intersections? PlatformWeightedEntry[] Four way intersections; duplicate ids replace weights.
---@field three_way_intersections? PlatformWeightedEntry[] Three way intersections; duplicate ids replace weights.
---@field bends? PlatformWeightedEntry[] Bends; duplicate ids replace weights.
---@field road_connections? PlatformWeightedEntry[] Road connections; duplicate ids replace weights.
---@field interchanges? PlatformWeightedEntry[] Interchanges; duplicate ids replace weights.

---@class RegionSettingsHighwayDefinition
---@field id string
local RegionSettingsHighwayDefinition = {}

---@param value integer
---@return RegionSettingsHighwayDefinition self
function RegionSettingsHighwayDefinition:width_of_segments(value) end

---@param value number
---@return RegionSettingsHighwayDefinition self
function RegionSettingsHighwayDefinition:straightness_chance(value) end

---@param value string
---@return RegionSettingsHighwayDefinition self
function RegionSettingsHighwayDefinition:reserved_terrain_id(value) end

---@param value string
---@return RegionSettingsHighwayDefinition self
function RegionSettingsHighwayDefinition:reserved_terrain_water_id(value) end

---@param value string
---@return RegionSettingsHighwayDefinition self
function RegionSettingsHighwayDefinition:segment_flat_special(value) end

---@param value string
---@return RegionSettingsHighwayDefinition self
function RegionSettingsHighwayDefinition:segment_ramp_special(value) end

---@param value string
---@return RegionSettingsHighwayDefinition self
function RegionSettingsHighwayDefinition:segment_road_bridge_special(value) end

---@param value string
---@return RegionSettingsHighwayDefinition self
function RegionSettingsHighwayDefinition:segment_bridge_special(value) end

---@param value string
---@return RegionSettingsHighwayDefinition self
function RegionSettingsHighwayDefinition:segment_bridge_supports_special(value) end

---@param value string
---@return RegionSettingsHighwayDefinition self
function RegionSettingsHighwayDefinition:segment_overpass_special(value) end

---@param value string
---@return RegionSettingsHighwayDefinition self
function RegionSettingsHighwayDefinition:clockwise_slant_special(value) end

---@param value string
---@return RegionSettingsHighwayDefinition self
function RegionSettingsHighwayDefinition:counterclockwise_slant_special(value) end

---@param value string
---@return RegionSettingsHighwayDefinition self
function RegionSettingsHighwayDefinition:fallback_onramp_special(value) end

---@param value string
---@return RegionSettingsHighwayDefinition self
function RegionSettingsHighwayDefinition:fallback_bend_special(value) end

---@param value string
---@return RegionSettingsHighwayDefinition self
function RegionSettingsHighwayDefinition:fallback_three_way_intersection_special(value) end

---@param value string
---@return RegionSettingsHighwayDefinition self
function RegionSettingsHighwayDefinition:fallback_four_way_intersection_special(value) end

---@param value string
---@return RegionSettingsHighwayDefinition self
function RegionSettingsHighwayDefinition:fallback_supports(value) end

---@param special_id string Overmap special id.
---@param weight integer Positive weight.
---@return RegionSettingsHighwayDefinition self
function RegionSettingsHighwayDefinition:four_way_intersection(special_id, weight) end

---@param special_id string Overmap special id.
---@param weight integer Positive weight.
---@return RegionSettingsHighwayDefinition self
function RegionSettingsHighwayDefinition:three_way_intersection(special_id, weight) end

---@param special_id string Overmap special id.
---@param weight integer Positive weight.
---@return RegionSettingsHighwayDefinition self
function RegionSettingsHighwayDefinition:bend(special_id, weight) end

---@param special_id string Overmap special id.
---@param weight integer Positive weight.
---@return RegionSettingsHighwayDefinition self
function RegionSettingsHighwayDefinition:road_connection(special_id, weight) end

---@param special_id string Overmap special id.
---@param weight integer Positive weight.
---@return RegionSettingsHighwayDefinition self
function RegionSettingsHighwayDefinition:interchange(special_id, weight) end

---@class RegionSettingsFeatureFlagOptions
---@field blacklist? string[] Replace the inherited blacklist.
---@field whitelist? string[] Replace the inherited whitelist.
---@field add_blacklist? string[] Add flags to the inherited blacklist.
---@field add_whitelist? string[] Add flags to the inherited whitelist.

---@class RegionSettingsConnectionOptions
---@field trail_connection? string Overmap connection id used for trails.
---@field sewer_connection? string Overmap connection id used for sewers.
---@field subway_connection? string Overmap connection id used for subways.
---@field rail_connection? string Overmap connection id used for rails.
---@field intra_city_road_connection? string Overmap connection id used within cities.
---@field inter_city_road_connection? string Overmap connection id used between cities.

---@class RegionSettingsDefinitionOptions
---@field id string Stable region settings id.
---@field extends? string Snapshot an earlier native region before applying these fields.
---@field default_oter? string[] Exactly 21 overmap terrain ids ordered from highest z-level to lowest.
---@field default_groundcover? PlatformWeightedEntry[] Weighted terrain ids.
---@field cities? string Region settings city id. Required when there is no parent.
---@field forest_composition? string Region settings forest mapgen id.
---@field forest_trails? string|false Region settings forest trail id. Use false to disable the inherited setting.
---@field weather? string Weather generator id.
---@field forests? string|false Region settings forest id. Use false to disable the inherited setting.
---@field rivers? string|false Region settings river id. Use false to disable the inherited setting.
---@field lakes? string|false Region settings lake id. Use false to disable the inherited setting.
---@field ocean? string|false Region settings ocean id. Use false to disable the inherited setting.
---@field highways? string|false Region settings highway id. Use false to disable the inherited setting.
---@field ravines? string|false Region settings ravine id. Use false to disable the inherited setting.
---@field map_extras? string Region settings map extras id.
---@field terrain_furniture? string Region settings terrain furniture id.
---@field feature_flag_settings? RegionSettingsFeatureFlagOptions
---@field connections? RegionSettingsConnectionOptions
---@field place_swamps? boolean Whether swamp placement is enabled; defaults to true.
---@field place_roads? boolean Whether road placement is enabled; defaults to true.
---@field place_railroads? boolean Whether railroad placement is enabled; defaults to false.
---@field place_railroads_before_roads? boolean Whether railroads are placed before roads; defaults to false.
---@field place_specials? boolean Whether overmap special placement is enabled; defaults to true.
---@field neighbor_connections? boolean Whether connections may continue into neighboring overmaps; defaults to true.
---@field max_urbanity? number Maximum urbanity; defaults to 8.
---@field npc_spawn_time? number Native NPC spawn time; defaults to 4.
---@field urbanity_increase? number[] Exactly four north/east/south/west increases.

---@class RegionSettingsDefinition
---@field id string
local RegionSettingsDefinition = {}

---@param values string[] Exactly 21 overmap terrain ids ordered from highest z-level to lowest.
---@return RegionSettingsDefinition self
function RegionSettingsDefinition:default_oter(values) end

---@param values PlatformWeightedEntry[]
---@return RegionSettingsDefinition self
function RegionSettingsDefinition:default_groundcover(values) end

---@param terrain_id string
---@param weight integer
---@return RegionSettingsDefinition self
function RegionSettingsDefinition:groundcover(terrain_id, weight) end

---@param flag string
---@return RegionSettingsDefinition self
function RegionSettingsDefinition:feature_blacklisted(flag) end

---@param flag string
---@return RegionSettingsDefinition self
function RegionSettingsDefinition:feature_whitelisted(flag) end

---@param value string
---@return RegionSettingsDefinition self
function RegionSettingsDefinition:cities(value) end

---@param value string
---@return RegionSettingsDefinition self
function RegionSettingsDefinition:forest_composition(value) end

---@param value string|false Use false to disable the inherited setting.
---@return RegionSettingsDefinition self
function RegionSettingsDefinition:forest_trails(value) end

---@param value string
---@return RegionSettingsDefinition self
function RegionSettingsDefinition:weather(value) end

---@param value string|false Use false to disable the inherited setting.
---@return RegionSettingsDefinition self
function RegionSettingsDefinition:forests(value) end

---@param value string|false Use false to disable the inherited setting.
---@return RegionSettingsDefinition self
function RegionSettingsDefinition:rivers(value) end

---@param value string|false Use false to disable the inherited setting.
---@return RegionSettingsDefinition self
function RegionSettingsDefinition:lakes(value) end

---@param value string|false Use false to disable the inherited setting.
---@return RegionSettingsDefinition self
function RegionSettingsDefinition:ocean(value) end

---@param value string|false Use false to disable the inherited setting.
---@return RegionSettingsDefinition self
function RegionSettingsDefinition:highways(value) end

---@param value string|false Use false to disable the inherited setting.
---@return RegionSettingsDefinition self
function RegionSettingsDefinition:ravines(value) end

---@param value string
---@return RegionSettingsDefinition self
function RegionSettingsDefinition:map_extras(value) end

---@param value string
---@return RegionSettingsDefinition self
function RegionSettingsDefinition:terrain_furniture(value) end

---@param value string
---@return RegionSettingsDefinition self
function RegionSettingsDefinition:trail_connection(value) end

---@param value string
---@return RegionSettingsDefinition self
function RegionSettingsDefinition:sewer_connection(value) end

---@param value string
---@return RegionSettingsDefinition self
function RegionSettingsDefinition:subway_connection(value) end

---@param value string
---@return RegionSettingsDefinition self
function RegionSettingsDefinition:rail_connection(value) end

---@param value string
---@return RegionSettingsDefinition self
function RegionSettingsDefinition:intra_city_road_connection(value) end

---@param value string
---@return RegionSettingsDefinition self
function RegionSettingsDefinition:inter_city_road_connection(value) end

---@param value boolean
---@return RegionSettingsDefinition self
function RegionSettingsDefinition:place_swamps(value) end

---@param value boolean
---@return RegionSettingsDefinition self
function RegionSettingsDefinition:place_roads(value) end

---@param value boolean
---@return RegionSettingsDefinition self
function RegionSettingsDefinition:place_railroads(value) end

---@param value boolean
---@return RegionSettingsDefinition self
function RegionSettingsDefinition:place_railroads_before_roads(value) end

---@param value boolean
---@return RegionSettingsDefinition self
function RegionSettingsDefinition:place_specials(value) end

---@param value boolean
---@return RegionSettingsDefinition self
function RegionSettingsDefinition:neighbor_connections(value) end

---@param value number
---@return RegionSettingsDefinition self
function RegionSettingsDefinition:max_urbanity(value) end

---@param values number[] Exactly four north/east/south/west increases.
---@return RegionSettingsDefinition self
function RegionSettingsDefinition:urbanity_increase(values) end

---@alias OptionSliderValueType "int"|"float"|"bool"|"string"

---@class OptionSliderOption
---@field option string Engine option id.
---@field type OptionSliderValueType Native option value type.
---@field value integer|number|boolean|string Typed option value.

---@class OptionSliderLevel
---@field level integer Dense zero-based level number.
---@field name string Display name.
---@field description? string Optional display description.
---@field options? OptionSliderOption[] Options applied by this level.

---@class OptionSliderDefinitionOptions
---@field id string Stable option slider id.
---@field name string Display name.
---@field context? string Option-page context.
---@field default_level? integer Default level; defaults to zero.
---@field levels OptionSliderLevel[] One or more densely numbered levels.

---@class OptionSliderDefinition
---@field id string
local OptionSliderDefinition = {}

---@param value string
---@return OptionSliderDefinition self
function OptionSliderDefinition:name(value) end

---@param value string
---@return OptionSliderDefinition self
function OptionSliderDefinition:context(value) end

---@param value integer
---@return OptionSliderDefinition self
function OptionSliderDefinition:default_level(value) end

---@param values OptionSliderLevel[]
---@return OptionSliderDefinition self
function OptionSliderDefinition:levels(values) end

---@param value OptionSliderLevel Adds or replaces the matching numeric level.
---@return OptionSliderDefinition self
function OptionSliderDefinition:level(value) end

---@class DimensionRegionLayoutDefinitionOptions
---@field id string Stable dimension region-layout id.
---@field generation_mode? "UNIFORM" The currently supported native generation mode.
---@field uniform_region string Region-settings id used by every generated overmap.

---@class DimensionRegionLayoutDefinition
---@field id string
local DimensionRegionLayoutDefinition = {}

---@param value "UNIFORM"
---@return DimensionRegionLayoutDefinition self
function DimensionRegionLayoutDefinition:generation_mode(value) end

---@param value string Region-settings id.
---@return DimensionRegionLayoutDefinition self
function DimensionRegionLayoutDefinition:uniform_region(value) end

---@class DimensionDefinitionOptions
---@field id string Stable dimension id.
---@field region_layout string Dimension region-layout id.

---@class DimensionDefinition
---@field id string
local DimensionDefinition = {}

---@param value string Dimension region-layout id.
---@return DimensionDefinition self
function DimensionDefinition:region_layout(value) end

---@class OmtPlaceholderDefinitionOptions
---@field id string Stable overmap terrain placeholder id.
---@field grid string[] Exactly 24 strings of 24 binary cells (`0` or `1`).

---@class OmtPlaceholderDefinition
---@field id string
local OmtPlaceholderDefinition = {}

---@param values string[] Exactly 24 strings of 24 binary cells (`0` or `1`).
---@return OmtPlaceholderDefinition self
function OmtPlaceholderDefinition:grid(values) end

---@class RegionTerrainFurnitureDefinitionOptions
---@field id string Stable region terrain furniture id.
---@field ter_id? string Target terrain id.
---@field furn_id? string Target furniture id.
---@field replace_with_terrain? PlatformWeightedEntry[] Replacement terrains; duplicate ids replace weights.
---@field replace_with_furniture? PlatformWeightedEntry[] Replacement furniture; duplicate ids replace weights.

---@class RegionTerrainFurnitureDefinition
---@field id string
local RegionTerrainFurnitureDefinition = {}

---@param value string
---@return RegionTerrainFurnitureDefinition self
function RegionTerrainFurnitureDefinition:ter_id(value) end

---@param value string
---@return RegionTerrainFurnitureDefinition self
function RegionTerrainFurnitureDefinition:furn_id(value) end

---@param terrain_id string Terrain id.
---@param weight integer Positive weight.
---@return RegionTerrainFurnitureDefinition self
function RegionTerrainFurnitureDefinition:replace_terrain(terrain_id, weight) end

---@param terrain_id string Terrain id.
---@param weight integer Positive weight.
---@return RegionTerrainFurnitureDefinition self
function RegionTerrainFurnitureDefinition:replace_with_terrain(terrain_id, weight) end

---@param furniture_id string Furniture id.
---@param weight integer Positive weight.
---@return RegionTerrainFurnitureDefinition self
function RegionTerrainFurnitureDefinition:replace_furniture(furniture_id, weight) end

---@param furniture_id string Furniture id.
---@param weight integer Positive weight.
---@return RegionTerrainFurnitureDefinition self
function RegionTerrainFurnitureDefinition:replace_with_furniture(furniture_id, weight) end

---@class ForestBiomeComponentDefinitionOptions
---@field id string Stable forest biome component id.
---@field chance? integer Feature chance; defaults to 0.
---@field sequence? integer Feature sequence; defaults to 0.
---@field types? PlatformWeightedEntry[] Component types; duplicate ids replace weights.

---@class ForestBiomeComponentDefinition
---@field id string
local ForestBiomeComponentDefinition = {}

---@param value integer
---@return ForestBiomeComponentDefinition self
function ForestBiomeComponentDefinition:chance(value) end

---@param value integer
---@return ForestBiomeComponentDefinition self
function ForestBiomeComponentDefinition:sequence(value) end

---@param ter_furn_id string Terrain, furniture, or region terrain furniture id.
---@param weight integer Positive weight.
---@return ForestBiomeComponentDefinition self
function ForestBiomeComponentDefinition:type(ter_furn_id, weight) end

---@param ter_furn_id string Terrain, furniture, or region terrain furniture id.
---@param weight integer Positive weight.
---@return ForestBiomeComponentDefinition self
function ForestBiomeComponentDefinition:add_type(ter_furn_id, weight) end

---@class CityDefinitionOptions
---@field id string Stable city id.
---@field database_id integer Native city database id.
---@field name? string City name; defaults to empty.
---@field population? integer Population; defaults to 0.
---@field size? integer Size; defaults to -1.
---@field pos_om integer[]|{x: integer, y: integer} Overmap coordinate [x, y].
---@field pos integer[]|{x: integer, y: integer} Overmap-terrain coordinate [x, y].

---@class CityDefinition
---@field id string
local CityDefinition = {}

---@param value integer
---@return CityDefinition self
function CityDefinition:database_id(value) end

---@param value string
---@return CityDefinition self
function CityDefinition:name(value) end

---@param value integer Non-negative population.
---@return CityDefinition self
function CityDefinition:population(value) end

---@param value integer Size >= -1.
---@return CityDefinition self
function CityDefinition:size(value) end

---@param x integer|integer[]|{x: integer, y: integer}
---@param y? integer
---@return CityDefinition self
function CityDefinition:pos_om(x, y) end

---@param x integer|integer[]|{x: integer, y: integer}
---@param y? integer
---@return CityDefinition self
function CityDefinition:pos(x, y) end

---@class FactionMissionDefinitionOptions
---@field id string Stable faction mission id.
---@field name string|LocalizedText Name; plural text is rejected.
---@field desc string|LocalizedText Description; plural text is rejected.
---@field description? string|LocalizedText Description alias; plural text is rejected.
---@field skill? string Required skill id.
---@field difficulty? string Difficulty enum name.
---@field risk? string Risk enum name.
---@field activity? string Activity level name.
---@field time? string|LocalizedText Time estimate description; plural text is rejected.
---@field positions? integer Number of positions (0-65535).
---@field items_label? string|LocalizedText Items label; plural text is rejected.
---@field items_possibilities? (string|LocalizedText)[] Items possibilities; plural text is rejected.
---@field effects? (string|LocalizedText)[] Mission effects descriptions; plural text is rejected.
---@field footer? string|LocalizedText Footer text; plural text is rejected.

---@class FactionMissionDefinition
---@field id string
local FactionMissionDefinition = {}

---@param value string|LocalizedText
---@return FactionMissionDefinition self
function FactionMissionDefinition:name(value) end

---@param value string|LocalizedText
---@return FactionMissionDefinition self
function FactionMissionDefinition:desc(value) end

---@param value string|LocalizedText
---@return FactionMissionDefinition self
function FactionMissionDefinition:description(value) end

---@param value string
---@return FactionMissionDefinition self
function FactionMissionDefinition:skill(value) end

---@param value string
---@return FactionMissionDefinition self
function FactionMissionDefinition:difficulty(value) end

---@param value string
---@return FactionMissionDefinition self
function FactionMissionDefinition:risk(value) end

---@param value string
---@return FactionMissionDefinition self
function FactionMissionDefinition:activity(value) end

---@param value string|LocalizedText
---@return FactionMissionDefinition self
function FactionMissionDefinition:time(value) end

---@param value integer
---@return FactionMissionDefinition self
function FactionMissionDefinition:positions(value) end

---@param value string|LocalizedText
---@return FactionMissionDefinition self
function FactionMissionDefinition:items_label(value) end

---@param value string|LocalizedText
---@return FactionMissionDefinition self
function FactionMissionDefinition:items_possibility(value) end

---@param value string|LocalizedText
---@return FactionMissionDefinition self
function FactionMissionDefinition:add_items_possibility(value) end

---@param table (string|LocalizedText)[]
---@return FactionMissionDefinition self
function FactionMissionDefinition:items_possibilities(table) end

---@param value string|LocalizedText
---@return FactionMissionDefinition self
function FactionMissionDefinition:effect(value) end

---@param value string|LocalizedText
---@return FactionMissionDefinition self
function FactionMissionDefinition:add_effect(value) end

---@param table (string|LocalizedText)[]
---@return FactionMissionDefinition self
function FactionMissionDefinition:effects(table) end

---@param value string|LocalizedText
---@return FactionMissionDefinition self
function FactionMissionDefinition:footer(value) end

---@class RegionSettingsCityDefinitionOptions
---@field id string Stable region settings city id.
---@field extends? string Snapshot an earlier native city profile before applying these fields.
---@field is_megacity? boolean
---@field city_size? integer Native city-size bound. Required when there is no parent.
---@field city_spacing? integer
---@field shop_radius? integer
---@field shop_sigma? integer
---@field park_radius? integer
---@field park_sigma? integer
---@field name_snippet? string
---@field houses? PlatformWeightedEntry[] Replace the inherited building pool.
---@field add_houses? PlatformWeightedEntry[] Add or reweight buildings in the inherited pool.
---@field shops? PlatformWeightedEntry[] Replace the inherited building pool.
---@field add_shops? PlatformWeightedEntry[] Add or reweight buildings in the inherited pool.
---@field parks? PlatformWeightedEntry[] Replace the inherited building pool.
---@field add_parks? PlatformWeightedEntry[] Add or reweight buildings in the inherited pool.

---@class RegionSettingsCityDefinition
---@field id string
local RegionSettingsCityDefinition = {}

---@param value boolean
---@return RegionSettingsCityDefinition self
function RegionSettingsCityDefinition:is_megacity(value) end

---@param value integer
---@return RegionSettingsCityDefinition self
function RegionSettingsCityDefinition:city_size(value) end

---@param value integer
---@return RegionSettingsCityDefinition self
function RegionSettingsCityDefinition:city_spacing(value) end

---@param value integer
---@return RegionSettingsCityDefinition self
function RegionSettingsCityDefinition:shop_radius(value) end

---@param value integer
---@return RegionSettingsCityDefinition self
function RegionSettingsCityDefinition:shop_sigma(value) end

---@param value integer
---@return RegionSettingsCityDefinition self
function RegionSettingsCityDefinition:park_radius(value) end

---@param value integer
---@return RegionSettingsCityDefinition self
function RegionSettingsCityDefinition:park_sigma(value) end

---@param value string
---@return RegionSettingsCityDefinition self
function RegionSettingsCityDefinition:name_snippet(value) end

---@param special_id string
---@param weight integer
---@return RegionSettingsCityDefinition self
function RegionSettingsCityDefinition:house(special_id, weight) end

---@param special_id string
---@param weight integer
---@return RegionSettingsCityDefinition self
function RegionSettingsCityDefinition:add_house(special_id, weight) end

---@param table PlatformWeightedEntry[]
---@return RegionSettingsCityDefinition self
function RegionSettingsCityDefinition:houses(table) end

---@param special_id string
---@param weight integer
---@return RegionSettingsCityDefinition self
function RegionSettingsCityDefinition:shop(special_id, weight) end

---@param special_id string
---@param weight integer
---@return RegionSettingsCityDefinition self
function RegionSettingsCityDefinition:add_shop(special_id, weight) end

---@param table PlatformWeightedEntry[]
---@return RegionSettingsCityDefinition self
function RegionSettingsCityDefinition:shops(table) end

---@param special_id string
---@param weight integer
---@return RegionSettingsCityDefinition self
function RegionSettingsCityDefinition:park(special_id, weight) end

---@param special_id string
---@param weight integer
---@return RegionSettingsCityDefinition self
function RegionSettingsCityDefinition:add_park(special_id, weight) end

---@param table PlatformWeightedEntry[]
---@return RegionSettingsCityDefinition self
function RegionSettingsCityDefinition:parks(table) end

---@class ForestBiomeMapgenDefinitionOptions
---@field id string Stable forest biome mapgen id.
---@field sparseness_adjacency_factor? integer
---@field item_group? string
---@field item_group_chance? integer
---@field item_spawn_iterations? integer
---@field terrains? string[]
---@field components? string[]
---@field groundcover? PlatformWeightedEntry[]
---@field terrain_furniture? table<string, {chance: integer, furniture: PlatformWeightedEntry[]}>

---@class ForestBiomeMapgenDefinition
---@field id string
local ForestBiomeMapgenDefinition = {}

---@param value integer
---@return ForestBiomeMapgenDefinition self
function ForestBiomeMapgenDefinition:sparseness_adjacency_factor(value) end

---@param value string
---@return ForestBiomeMapgenDefinition self
function ForestBiomeMapgenDefinition:item_group(value) end

---@param value integer
---@return ForestBiomeMapgenDefinition self
function ForestBiomeMapgenDefinition:item_group_chance(value) end

---@param value integer
---@return ForestBiomeMapgenDefinition self
function ForestBiomeMapgenDefinition:item_spawn_iterations(value) end

---@param value string
---@return ForestBiomeMapgenDefinition self
function ForestBiomeMapgenDefinition:terrain(value) end

---@param value string
---@return ForestBiomeMapgenDefinition self
function ForestBiomeMapgenDefinition:add_terrain(value) end

---@param table string[]
---@return ForestBiomeMapgenDefinition self
function ForestBiomeMapgenDefinition:terrains(table) end

---@param value string
---@return ForestBiomeMapgenDefinition self
function ForestBiomeMapgenDefinition:component(value) end

---@param value string
---@return ForestBiomeMapgenDefinition self
function ForestBiomeMapgenDefinition:add_component(value) end

---@param table string[]
---@return ForestBiomeMapgenDefinition self
function ForestBiomeMapgenDefinition:components(table) end

---@param ter_id string|PlatformWeightedEntry[]
---@param weight? integer
---@return ForestBiomeMapgenDefinition self
function ForestBiomeMapgenDefinition:groundcover(ter_id, weight) end

---@param ter_id string
---@param weight integer
---@return ForestBiomeMapgenDefinition self
function ForestBiomeMapgenDefinition:add_groundcover(ter_id, weight) end

---@param ter_id string|table<string, {chance: integer, furniture: PlatformWeightedEntry[]}>
---@param chance? integer
---@param furniture_table? PlatformWeightedEntry[]
---@return ForestBiomeMapgenDefinition self
function ForestBiomeMapgenDefinition:terrain_furniture(ter_id, chance, furniture_table) end

---@param ter_id string
---@param chance integer
---@param furniture_table PlatformWeightedEntry[]
---@return ForestBiomeMapgenDefinition self
function ForestBiomeMapgenDefinition:add_terrain_furniture(ter_id, chance, furniture_table) end

---@class ToolQualityDefinitionOptions
---@field id string Stable tool-quality id.
---@field name? string|LocalizedText Display name; defaults to id. Plural text is rejected.

---@class ToolQualityDefinition
---@field id string
local ToolQualityDefinition = {}

---@param level integer Non-negative quality level.
---@param text string Player-facing usage description.
---@return ToolQualityDefinition self
function ToolQualityDefinition:usage(level, text) end

---@class SkillDisplayDefinitionOptions
---@field id string Stable skill display-category id.
---@field label? string|LocalizedText Player-facing category label; defaults to id. Plural text is rejected.

---@class SkillDisplayDefinition
---@field id string
local SkillDisplayDefinition = {}

---@class SkillDefinitionOptions
---@field id string Stable skill id.
---@field name? string|LocalizedText Display name; defaults to id. Plural text is rejected.
---@field description string|LocalizedText Player-facing description; plural text is rejected.
---@field display_category? string SkillDisplay id; defaults to `none`.
---@field sort_rank? integer Native display ordering rank.
---@field teachable? boolean Whether NPCs may teach the skill.
---@field obsolete? boolean Whether the skill is retained only for compatibility.
---@field consumes_focus? boolean Whether training consumes focus.

---@class SkillDefinition
---@field id string
local SkillDefinition = {}

---@param tag string Native skill tag such as `combat_skill` or `contextual_skill`.
---@return SkillDefinition self
function SkillDefinition:tag(tag) end

---@param practice_id string Companion-practice category.
---@param weight integer Native weighting value.
---@return SkillDefinition self
function SkillDefinition:companion_practice(practice_id, weight) end

---@param level integer Level from zero through the native skill maximum.
---@param theory string|LocalizedText Theory-level description; plural text is rejected.
---@param practice? string|LocalizedText Practical-level description; plural text is rejected. Omitted means theory-only,
--- matching the legacy independent theory/practice maps.
---@return SkillDefinition self
function SkillDefinition:level_description(level, theory, practice) end

---@param level integer Level from zero through the native skill maximum.
---@param practice string|LocalizedText Practical-level description for a practice-only level; plural text is rejected.
---@return SkillDefinition self
function SkillDefinition:level_description_practice(level, practice) end

---@param trait_id string Trait that must be present.
---@return SkillDefinition self
function SkillDefinition:requires_all_trait(trait_id) end

---@param trait_id string One alternative trait that permits use.
---@return SkillDefinition self
function SkillDefinition:requires_any_trait(trait_id) end

---@param minimum integer Non-negative absolute minimum attack time.
---@param base integer Base attack time, no lower than minimum.
---@param reduction_per_level integer Non-negative reduction per level.
---@return SkillDefinition self
function SkillDefinition:attack_time(minimum, base, reduction_per_level) end

---@param combat integer
---@param survival integer
---@param industry integer
---@return SkillDefinition self
function SkillDefinition:companion_rank_factors(combat, survival, industry) end

---@class VitaminDefinitionOptions
---@field id string Stable vitamin id.
---@field name? string|LocalizedText Display name; defaults to id. Plural text is rejected.
---@field kind? 'vitamin'|'toxin'|'drug'|'counter'
---@field deficiency? string Effect id used for deficiency.
---@field excess? string Effect id used for excess.
---@field minimum? integer Lower native accumulation bound.
---@field maximum? integer Upper native accumulation bound.
---@field rate_turns? integer Native interval in turns. Positive consumes a unit, negative generates one, zero leaves it unchanged.

---@class VitaminDefinition
---@field id string
local VitaminDefinition = {}

---@param micrograms integer Positive mass per unit.
---@return VitaminDefinition self
function VitaminDefinition:weight_micrograms(micrograms) end

---@param start integer
---@param finish integer
---@return VitaminDefinition self
function VitaminDefinition:deficiency_range(start, finish) end

---@param start integer
---@param finish integer
---@return VitaminDefinition self
function VitaminDefinition:excess_range(start, finish) end

---@param vitamin_id string
---@param rate integer Signed native proportion added to the other vitamin during consumption.
---@return VitaminDefinition self
function VitaminDefinition:decays_into(vitamin_id, rate) end

---@param flag string
---@return VitaminDefinition self
function VitaminDefinition:flag(flag) end

---@class JsonFlagDefinitionOptions
---@field id string Stable flag id.
---@field info? string|LocalizedText Informative UI text; plural text is rejected.
---@field restriction? string|LocalizedText Restriction phrase; plural text is rejected.
---@field name? string|LocalizedText Player-facing name; plural text is rejected.
---@field item_prefix? string|LocalizedText Item-name prefix; plural text is rejected.
---@field item_suffix? string|LocalizedText Item-name suffix; plural text is rejected.
---@field requires_flag? string Required companion flag id.
---@field taste_modifier? integer Comestible fun modifier.
---@field inherit? boolean Whether attached items pass the flag to their base item.
---@field craft_inherit? boolean Whether components pass the flag to a crafted item.

---@class JsonFlagDefinition
---@field id string
local JsonFlagDefinition = {}

---@param flag_id string
---@return JsonFlagDefinition self
function JsonFlagDefinition:conflicts_with(flag_id) end

---@class DamageTypeDefinitionOptions
---@field id string Stable damage-type id.
---@field name? string|LocalizedText Display name; defaults to id. Plural text is rejected.
---@field skill? string Associated Skill id.
---@field magic_color? string Native color name.
---@field bash_conversion_factor? number Non-negative conversion factor.
---@field melee_crit_dmg_mult? number Base critical damage multiplier.
---@field melee_crit_dmg_mult_per_skill? number Critical damage multiplier gained per skill level; requires a valid skill.
---@field melee_crit_armor_mult? number Armor multiplier applied on critical hits at full crit_mod; 1.0 disables it.
---@field melee_crit_armor_penetration? number Extra armor penetration applied on critical hits.
---@field melee_only? boolean
---@field physical? boolean
---@field monster_difficulty? boolean
---@field no_resist? boolean
---@field edged? boolean
---@field environmental? boolean
---@field material_required? boolean

---@class DamageTypeDefinition
---@field id string
local DamageTypeDefinition = {}

---@param damage_type_id string
---@param factor number
---@return DamageTypeDefinition self
function DamageTypeDefinition:derived(damage_type_id, factor) end

---@param flag string
---@return DamageTypeDefinition self
function DamageTypeDefinition:immune_character_flag(flag) end

---@param flag string
---@return DamageTypeDefinition self
function DamageTypeDefinition:immune_monster_flag(flag) end

---@class PlatformDamageTypePayload
---@field damage_type_id string
---@field phase 'on_hit'|'on_damage'
---@field source GameHandle|nil Generation-safe source creature handle.
---@field target GameHandle|nil Generation-safe target creature handle.
---@field body_part string Empty for `on_hit`.
---@field total_damage number Premitigation damage for `on_damage`.
---@field damage_taken number Applied damage for `on_damage`.

---@param handler_id string Named handler receiving PlatformDamageTypePayload.
---@return DamageTypeDefinition self
function DamageTypeDefinition:on_hit(handler_id) end

---@param handler_id string Named handler receiving PlatformDamageTypePayload.
---@return DamageTypeDefinition self
function DamageTypeDefinition:on_damage(handler_id) end

---@class MaterialDefinitionOptions
---@field id string Stable material id.
---@field copy_from? string Native material or abstract to inherit. Omitted options retain the parent's values.
---@field name? string|LocalizedText Display name. Fresh definitions default to the id. Plural text is rejected.
---@field salvaged_into? string Item id produced by salvage.
---@field repaired_with? string|string[] One repair item id or a dense array of repair item ids; repair accepts any one of them.
---@field repaired_with_name? string|LocalizedText Display name that overrides the automatic enumeration of the repaired_with items.
---@field bash_damage_verb? string|LocalizedText Bash damage verb; plural text is rejected.
---@field cut_damage_verb? string|LocalizedText Cut damage verb; plural text is rejected.
---@field chip_resistance? integer Non-negative native resistance.
---@field breathability? integer Native breathability rank from zero through five.
---@field repair_difficulty? integer Native skill difficulty.
---@field wind_resistance? integer Percentage from zero through 100.
---@field density? number Positive relative density.
---@field sheet_thickness? number Non-negative sheet thickness.
---@field specific_heat_liquid? number
---@field specific_heat_solid? number
---@field latent_heat? number
---@field freezing_point? number Celsius.
---@field rotting? boolean
---@field soft? boolean
---@field uncomfortable? boolean
---@field conductive? boolean

---@class MaterialDefinition
---@field id string
local MaterialDefinition = {}

---@param damage_type_id string
---@param amount number
---@return MaterialDefinition self
function MaterialDefinition:resistance(damage_type_id, amount) end

---@param vitamin_id string
---@param amount number
---@return MaterialDefinition self
function MaterialDefinition:vitamin(vitamin_id, amount) end

---@param level integer One-based damage adjective level.
---@param text string|LocalizedText Damage adjective; plural text is rejected.
---@return MaterialDefinition self
function MaterialDefinition:damage_adjective(level, text) end

---@param intensity integer One-based fire intensity.
---@param immune boolean
---@param volume_ml_per_turn integer
---@param fuel number
---@param smoke number
---@param burned number
---@return MaterialDefinition self
function MaterialDefinition:burn(intensity, immune, volume_ml_per_turn, fuel, smoke, burned) end

---@param item_id string
---@param efficiency number
---@return MaterialDefinition self
function MaterialDefinition:burn_product(item_id, efficiency) end

---@param energy_kilojoules integer
---@param pump_terrain? string
---@param perpetual? boolean
---@return MaterialDefinition self
function MaterialDefinition:fuel(energy_kilojoules, pump_terrain, perpetual) end

---@param chance_hot integer
---@param chance_cold integer
---@param factor number
---@param fiery boolean
---@param size_factor number
---@return MaterialDefinition self
function MaterialDefinition:fuel_explosion(chance_hot, chance_cold, factor, fiery, size_factor) end

---@class AmmunitionTypeDefinitionOptions
---@field id string Stable ammunition-family id.
---@field name? string|LocalizedText Display name; defaults to id. Plural text is rejected.
---@field default_item? string Default ammunition item id.

---@class AmmunitionTypeDefinition
---@field id string
local AmmunitionTypeDefinition = {}

---@class ItemCategoryDefinitionOptions
---@field id string Stable inventory category id.
---@field header? string|LocalizedText Inventory header; defaults to id. Plural text is rejected.
---@field noun? string|LocalizedText Noun used in descriptive text; defaults to header. Plural text is rejected.
---@field sort_rank? integer Lower ranks sort first.
---@field spawn_rate? number Non-negative item spawn multiplier.
---@field zone? string Default zone id.

---@class ItemCategoryDefinition
---@field id string
local ItemCategoryDefinition = {}

---@param zone_id string
---@param flags string[] Dense list of item flags; may be empty when `filthy` is true.
---@param filthy? boolean Whether the rule matches filthy items.
---@return ItemCategoryDefinition self
function ItemCategoryDefinition:priority_zone(zone_id, flags, filthy) end

---@class RecipeCategoryDefinitionOptions
---@field id string Stable `CC_` crafting category id.
---@field hidden? boolean
---@field practice? boolean
---@field building? boolean
---@field wildcard? boolean

---@class RecipeCategoryDefinition
---@field id string
local RecipeCategoryDefinition = {}

---@param id string `CSC_ALL` or a subcategory id matching this category.
---@return RecipeCategoryDefinition self
function RecipeCategoryDefinition:subcategory(id) end

---@class ProficiencyCategoryDefinitionOptions
---@field id string Stable proficiency category id.
---@field name? string|LocalizedText Display name; defaults to id. Plural text is rejected.
---@field description string|LocalizedText Player-facing description; plural text is rejected.

---@class ProficiencyCategoryDefinition
---@field id string
local ProficiencyCategoryDefinition = {}

---@class ProficiencyDefinitionOptions
---@field id string Stable proficiency id.
---@field name? string|LocalizedText Display name; defaults to id. Plural text is rejected.
---@field description string|LocalizedText Player-facing description; plural text is rejected.
---@field category string ProficiencyCategory id.
---@field time_to_learn_turns? integer Positive training time in game turns.
---@field time_multiplier? number Non-negative default crafting time multiplier.
---@field skill_penalty? number Non-negative default crafting skill penalty.
---@field weakpoint_bonus? number
---@field weakpoint_penalty? number
---@field can_learn? boolean
---@field ignore_focus? boolean
---@field teachable? boolean

---@class ProficiencyDefinition
---@field id string
local ProficiencyDefinition = {}

---@param proficiency_id string
---@return ProficiencyDefinition self
function ProficiencyDefinition:requires(proficiency_id) end

---@param category string Native bonus category.
---@param attribute 'strength'|'dexterity'|'intelligence'|'perception'|'stamina'
---@param value number
---@return ProficiencyDefinition self
function ProficiencyDefinition:bonus(category, attribute, value) end

---@class WeaponCategoryDefinitionOptions
---@field id string Stable weapon category id.
---@field name? string|LocalizedText Display name; defaults to id. Plural text is rejected.

---@class WeaponCategoryDefinition
---@field id string
local WeaponCategoryDefinition = {}

---@param proficiency_id string
---@return WeaponCategoryDefinition self
function WeaponCategoryDefinition:proficiency(proficiency_id) end

---@alias CcbPlatformMessageType
---| 'neutral'
---| 'good'
---| 'bad'
---| 'mixed'
---| 'warning'
---| 'info'
---| 'debug'
---| 'headshot'
---| 'critical'
---| 'grazing'
---Non-copyable borrowed callback context. Every member becomes stale after the
---item-use handler returns or fails; saving the userdata does not extend its lease.
---The native bridge invokes the handler synchronously with the actual using
---Character when present, and with the exact item instance at its native
---location. If native code invokes the action without a Character and the native
---map context is available, the handler still runs with `character` and
---`player_name` set to nil; no avatar is substituted. Without that map context,
---the action fails closed before the Lua callback.
---@class ItemUseContext
---@field player_name? string Name of the actual using Character; nil when native code supplies no Character.
---@field item_id string
---@field character? GameHandle Runtime-owner- and generation-safe handle for the actual using Character (alpha), or nil when native code supplies no Character; NPCs are preserved.
---@field item GameHandle Runtime-owner- and generation-safe handle for this exact used item instance (beta), retaining its native location hint.
---@field position TripointCoord Reality-bubble map-square (`bub`/`ms`) position of use.
---@field item_position TripointCoord Current absolute map-square position of the exact item.
---@field damage_level integer The used item's native discrete damage level.
---@field charges integer
local ItemUseContext = {}

---@param text string
---@param type? CcbPlatformMessageType Optional native severity; defaults to neutral.
---The message uses the actual using Character's add_msg_if_player path; with no
---native Character, the call is a no-op before severity parsing.
function ItemUseContext:message(text, type) end

---Check whether the acting Character wields this exact item, showing the native activation message if needed.
---@return boolean
function ItemUseContext:require_wielded() end

---Expand native snippet and dialogue tags with the actual using Character, the item and an id context value.
---@param text string Native text to expand.
---@return string
function ItemUseContext:expand_text(text) end

---Convert the exact used item with its callback carrier and invalidate its prior item handles.
---@param target GameId GameId<item>
---@param active? boolean Defaults to false. Temperature-tracked items remain active.
function ItemUseContext:transform(target, active) end

---@class FactionDefinitionOptions
---@field id string Stable faction id.
---@field name? string|LocalizedText Player-facing name; defaults to id. The native faction display uses context-free translation.
---@field description? string|LocalizedText Player-facing description; plural text is rejected.
---@field likes? integer Initial player like score.
---@field respects? integer Initial player respect score.
---@field trusts? integer Initial player trust score.
---@field known? boolean Whether the player initially knows the faction.
---@field size? integer Initial member count.
---@field power? integer Initial power score.
---@field wealth? integer Initial wealth score.
---@field food_calories? integer Initial food energy in kilocalories.
---@field food_vitamins? table<string, integer> Initial native vitamin units keyed by vitamin id.
---@field consumes_food? boolean Whether faction members consume the shared supply.
---@field lone_wolf? boolean Whether the faction is a lone-wolf faction.
---@field limited_area? boolean Whether area claims are limited.
---@field currency? string Existing item id used as faction currency.
---@field monster_faction? string Existing monster-faction id; defaults to human.
---@field relations? table<string, string[]> Relation flags keyed by target faction id.
---@field price_rules? NpcPriceRuleOptions[] Faction trading rules; rule messages are singular text.

---@class FactionDefinition
---@field id string
local FactionDefinition = {}

---@class NpcDistribution
---@field constant? integer Constant value.
---@field rng? integer[] Two-element inclusive random interval.
---@field dice? integer[] Two-element dice count and sides.
---@field add? integer Constant added to the selected distribution.
---@field one_in? integer Yield one with the given positive denominator, otherwise zero.
---@field sum? (number|NpcDistribution)[] Sum the ordered child rolls.
---@field mul? (number|NpcDistribution)[] Multiply the ordered child rolls.

---@class NpcShopGroupOptions
---@field id string Existing item-group id.
---@field trust? integer Minimum trust.
---@field strict? boolean Native strict matching flag.
---@field rigid? boolean Native rigid restock flag.
---@field refusal? string|LocalizedText Refusal message; plural text is rejected.
---@field condition_handler? string Registered predicate receiving CcbNpcShopConditionContext.

---@class NpcPriceRuleOptions
---@field item? string Item id matched by this rule.
---@field group? string Item-group id matched by this rule.
---@field category? string Item-category id matched by this rule.
---@field markup? number Sale markup; defaults to one.
---@field premium? number Purchase premium; defaults to one.
---@field fixed_adjustment? number Optional fixed adjustment.
---@field price? integer Optional fixed price in cents.
---@field message? string|LocalizedText Player-facing price-rule message; plural text is rejected.
---@field condition_handler? string Registered predicate receiving CcbNpcShopConditionContext.

---@class NpcClassDefinitionOptions
---@field id string Stable NPC-class id.
---@field name? string|LocalizedText Player-facing class name; defaults to id. Plural text is rejected.
---@field job_description? string|LocalizedText Player-facing job description; plural text is rejected.
---@field common? boolean Whether random NPC generation may select the class.
---@field sells_belongings? boolean Whether the NPC sells personal belongings.
---@field worn? string Existing starting worn item-group id.
---@field carry? string Existing starting carried item-group id.
---@field weapon? string Existing starting weapon item-group id.
---@field traits? string Existing or same-transaction trait-group id.
---@field consumption_rates? string Existing shopkeeper-consumption-rates id.
---@field whitelist? string Existing or same-transaction shopkeeper whitelist id.
---@field strength? NpcDistribution
---@field dexterity? NpcDistribution
---@field intelligence? NpcDistribution
---@field perception? NpcDistribution
---@field skills? table<string, number|NpcDistribution> Base skill distributions keyed by skill id.
---@field bonus_skills? table<string, number|NpcDistribution> Bonus skill distributions keyed by skill id.
---@field shop_groups? NpcShopGroupOptions[]
---@field price_rules? NpcPriceRuleOptions[]

---@class NpcClassDefinition
---@field id string
end
do
local NpcClassDefinition = {}

---@class NpcDefinitionOptions
---@field id string Stable NPC-template id.
---@field unique_name? string|LocalizedText Fixed personal name; plural text is rejected.
---@field suffix? string|LocalizedText Display-name suffix; plural text is rejected.
---@field temporary_suffix? string|LocalizedText Temporary display-name suffix; plural text is rejected.
---@field gender? 'male'|'female'|'random'
---@field class string Existing or same-transaction NPC-class id.
---@field faction? string Existing or same-transaction faction id.
---@field attitude? integer Native NPC-attitude value.
---@field mission? string Native NPC-mission enum name.
---@field chat? string Initial dialogue topic id.
---@field stole_item_chat? string Stolen-item dialogue topic id.
---@field snippets? table<string, string|LocalizedText> Snippet slot ids mapped to singular player-facing text.
---@field personality? {aggression: integer, bravery: integer, collector: integer, altruism: integer} Generated personality overrides.
---@field age? integer Fixed generated age.
---@field height? integer Fixed generated height in centimeters.
---@field on_death? string Registered handler receiving CcbNpcDeathContext.

---@class NpcDefinition
---@field id string
local NpcDefinition = {}

---@class OvermapTerrainDefinitionOptions
---@field id string Stable overmap-terrain type id.
---@field name? string|LocalizedText Player-facing name; defaults to id. Plural text is rejected.
---@field symbol? string Single display symbol.
---@field color? string Native color id.
---@field see_cost? string Native overmap see-cost enum name.
---@field travel_cost? string Native overmap travel-cost enum name.
---@field on_entry? string Platform handler invoked on entering this terrain.
---@field on_exit? string Platform handler invoked on leaving this terrain.
---@field default_map_data? string Native map-data-summary id; defaults to `full_omt`.
---@field vision_levels? string Native overmap-vision id; defaults to `default`.
---@field monster_density? integer Native monster density.
---@field flags? string[] Native overmap-terrain flags.

---@class OvermapTerrainDefinition
---@field id string
local OvermapTerrainDefinition = {}

---@class OvermapSpecialTerrainOptions
---@field point integer[] Three-element relative overmap-terrain coordinate.
---@field terrain? string Concrete overmap-terrain id; empty marks a location-only footprint tile.
---@field locations? string[] Allowed overmap-location ids for this tile.
---@field camp? string Native camp owner id.
---@field camp_name? string|LocalizedText Player-facing camp name; plural text is rejected.
---@field flags? string[] Native special-terrain flags.

---@class MutableOvermapSpecialTerrainOptions
---@field terrain? string Concrete overmap-terrain id.
---@field overmap? string Alias for terrain.
---@field locations? string[] Allowed overmap-location ids.
---@field camp? string Native camp owner id.
---@field camp_name? string|LocalizedText Player-facing camp name; plural text is rejected.
---@field [string] any Other accepted mutable-overmap descriptor fields.

---@class OvermapSpecialConnectionOptions
---@field point integer[] Three-element relative overmap-terrain coordinate.
---@field from? integer[] Optional three-element source coordinate.
---@field terrain? string Overmap-terrain type connected at this point.
---@field connection? string Existing overmap-connection id.
---@field existing? boolean Whether the connection must already exist.

---@class OvermapSpecialDefinitionOptions
---@field id string Stable overmap-special id.
---@field condition_handler? string Optional Platform placement-condition handler.
---@field on_place? string Platform handler invoked when the special is placed.
---@field terrains? OvermapSpecialTerrainOptions[]
---@field mutable_overmaps? table<string, MutableOvermapSpecialTerrainOptions> Mutable terrain descriptors keyed by overmap id.
---@field overmaps? table<string, MutableOvermapSpecialTerrainOptions> Alias for mutable_overmaps.
---@field connections? OvermapSpecialConnectionOptions[]
---@field locations? string[] Default overmap-location ids.
---@field flags? string[] Native overmap-special flags.
---@field city_size? integer[] Two-element inclusive city-size interval.
---@field city_distance? integer[] Two-element inclusive city-distance interval.
---@field occurrences? integer[] Two-element inclusive occurrence interval.
---@field priority? integer Placement priority.
---@field rotate? boolean Whether the special may rotate.

---@class OvermapSpecialDefinition
---@field id string
local OvermapSpecialDefinition = {}

---@class VehiclePartVariantOptions
---@field id? string Native variant id; empty is the default variant.
---@field label? string Player-facing variant label.
---@field symbols? string Native eight-direction symbol sequence.
---@field broken_symbols? string Native eight-direction broken symbol sequence.

---@class VehiclePartRequirementReference
---@field id string Existing Requirement id.
---@field multiplier? integer Positive multiplier; defaults to one.

---@class VehiclePartRequirementOptions
---@field id? string Single existing Requirement id.
---@field multiplier? integer Positive multiplier for id.
---@field using? VehiclePartRequirementReference[] Ordered existing Requirement references.
---@field time_minutes? integer Native work time in minutes.
---@field skills? table<string, integer> Required levels keyed by skill id.

---@class VehiclePartControlOptions
---@field air_proficiencies? string[] Existing air-control proficiency ids.
---@field land_proficiencies? string[] Existing land-control proficiency ids.

---@class VehiclePartCollectionPatch
---@field extend_categories? string[] Add only categories absent from the inherited set.
---@field delete_categories? string[] Remove only categories present in the inherited set.
---@field extend_flags? string[] Add only flags absent from the inherited set.
---@field delete_flags? string[] Remove only flags present in the inherited set.
---@field extend_emissions? string[] Add only emissions absent from the inherited set.
---@field delete_emissions? string[] Remove only emissions present in the inherited set.
---@field extend_exhaust? string[] Add only exhaust emissions absent from the inherited set.
---@field delete_exhaust? string[] Remove only exhaust emissions present in the inherited set.

---@class VehiclePartFuelEconomyOptions
---@field mass_kg integer Positive reference vehicle mass in kilograms.
---@field litres_per_100km number Positive combined city/highway fuel consumption at the reference mass.

---@class VehiclePartAccelerationReference
---@field mass_kg integer Positive curb mass of the reference vehicle, excluding occupants.
---@field zero_to_100_kmh_seconds number Published or measured 0-100 km/h time; reference only, never an acceleration override.
---@field vehicle? string Optional reference vehicle and calibration; core data omits model names.
---@field transmission string Reference gearbox configuration.
---@field source? string Optional provenance; core reference sources are documented separately.

---@class VehiclePartTransmissionOptions
---@field type? 'MT'|'AT'|'DCT'|'AMT'|'CVT' Defaults to AT; only MT takes manual shift input.
---@field ratios? number[] Positive strictly descending forward ratios, at most 18; defaults to legacy six-speed ratios.
---@field final_drive? number Positive final drive reduction.
---@field reverse_ratio? number Positive reverse gear reduction.
---@field efficiency? number Mechanical efficiency in (0, 1].
---@field shift_seconds? number Torque interruption duration in [0, 1] seconds.
---@field cvt_min_ratio? number Positive minimum continuously variable reduction.
---@field cvt_max_ratio? number Maximum continuously variable reduction, at least cvt_min_ratio.

---@class VehiclePartTireOptions
---@field width_mm integer Nominal section width, 100..600 mm.
---@field aspect_ratio integer Sidewall height as a percentage of section width, 15..100.
---@field rim_diameter_in integer Rim diameter, 10..30 inches.
---@field type? 'all_season'|'summer'|'performance'|'semi_slick'|'slick'|'winter'|'all_terrain'|'mud_terrain'
---@field rolling_coefficient? number Positive reference road rolling coefficient, at most 0.1.
---@field dry_grip? number Positive dry-road friction coefficient, at most 2.
---@field wet_grip? number Positive exposed wet-road friction coefficient, at most 2.
---@field offroad_grip? number Positive loose-ground friction coefficient, at most 2.
---@field ice_grip? number Positive ice friction coefficient, at most 2.

---@class VehiclePartWheelOptions
---@field rolling_resistance? number Nonnegative rolling-resistance multiplier.
---@field contact_area? integer Positive native wheel contact area.
---@field offroad_rating? number Native off-road rating.
---@field terrain_modifiers? table<string, integer[]> Native terrain flag to override/penalty pair.
---@field tire? VehiclePartTireOptions Exact tire dimensions and compound behavior; omission retains legacy wheel geometry for this wheel definition.

---@class VehiclePartShellOptions
---@field drag_coeff? number Aerodynamic drag coefficient clamped to [0.12, 1.50].
---@field frontal_height_m? number Body shell profile height in meters clamped to [0.5, 5.0].
---@field crumple_absorption? number Energy absorption factor clamped to [0, 0.85].
---@field hardness? integer Shell hardness rating clamped to [1, 120].

---@class VehiclePartDefinitionOptions
---@field id string Stable vehicle-part id.
---@field copy_from? string Existing vehicle-part id used as the patch base.
---@field name? string|LocalizedText Player-facing name; plural text is rejected.
---@field description? string|LocalizedText Player-facing description; plural text is rejected.
---@field item? string Existing or same-transaction base item id.
---@field location? string Existing vehicle-part-location id.
---@field looks_like? string Existing vehicle-part id used for presentation.
---@field color? string Native color id.
---@field broken_color? string Native broken color id.
---@field fuel_type? string Existing fuel item id.
---@field wheel? VehiclePartWheelOptions Optional wheel slot; replaces inherited wheel data.
---@field durability? integer Positive durability.
---@field hardness? integer Structural/material impact hardness rating.
---@field sub_size? [integer, integer] Physical footprint [length, width] in 0.125-tile units.
---@field size_ml? integer Cargo size in milliliters.
---@field damage_modifier? integer Native damage modifier.
---@field power_watts? integer Mechanical power in watts.
---@field epower_watts? integer Electrical power in watts.
---@field energy_consumption_watts? integer Fuel-energy consumption in watts.
---@field typical_fuel_economy? VehiclePartFuelEconomyOptions Reference consumption for a liquid-fuel road engine.
---@field typical_acceleration? VehiclePartAccelerationReference Detached real-world benchmark; never drives physics.
---@field transmission? VehiclePartTransmissionOptions Installable transmission metadata replacing the inherited gearbox.
---@field shell? VehiclePartShellOptions Optional aerodynamic/impact shell parameters; also sets VEHICLE_SHELL.
---@field displacement_ml? integer Engine displacement in millilitres.
---@field rated_rpm? integer Engine speed at rated power.
---@field idle_rpm? integer Positive idle RPM; defaults to 750.
---@field redline_rpm? integer RPM limiter threshold; zero derives a legacy default.
---@field continuous_rpm? integer Sustained engine RPM; zero derives 90% of redline.
---@field peak_torque_nm? integer Peak torque in newton metres.
---@field peak_torque_rpm? integer Engine speed at peak torque.
---@field altitude_compensation_m? integer Altitude compensation ceiling in meters.
---@field fuel_model_turbine? boolean Use Brayton-cycle turbine fuel curve.
---@field max_flight_altitude_m? integer Operating altitude ceiling in meters MSL for rotor or balloon parts.
---@field balloon_height? number Per-part balloon lift in kilograms.
---@field backfire_threshold? number Engine backfire threshold.
---@field backfire_frequency? integer Engine backfire frequency.
---@field damaged_power_factor? number Damaged engine power factor.
---@field noise_factor? integer Engine noise factor.
---@field m2c? integer Engine mechanical-to-combustion factor.
---@field categories? string[] Vehicle-part category ids replacing inherited categories.
---@field flags? string[] Vehicle-part flags replacing inherited flags.
---@field variants? VehiclePartVariantOptions[] Variants replacing inherited variants.
---@field fuel_options? string[] Engine fuel item ids replacing inherited options.
---@field engine_exclusions? string[] Engine exclusion flags replacing inherited exclusions.
---@field variant_bases? VehiclePartVariantOptions[] Ordered inherited variant bases.
---@field on_activate? string Platform handler invoked when the part activates.
---@field damage_reduction? table<string, number> Damage reduction keyed by damage-type id.
---@field breaks_into? string Existing or same-transaction item-group id.
---@field install? VehiclePartRequirementOptions
---@field removal? VehiclePartRequirementOptions
---@field repair? VehiclePartRequirementOptions
---@field control? VehiclePartControlOptions
---@field patch? VehiclePartCollectionPatch Typed extend/delete operations; requires copy_from.

---@class VehiclePartDefinition
---@field id string
local VehiclePartDefinition = {}

---@class VehiclePartPlacementOptions
---@field x integer Mount x coordinate.
---@field y integer Mount y coordinate.
---@field part string Vehicle-part id resolved after global finalization, including native auto-generated turrets.
---@field variant? string Vehicle-part variant id.
---@field direction? number Part-relative orientation in degrees [0,360); selectable engines use 0 or 90.
---@field with_ammo? integer Ammo fill percentage.
---@field ammo_types? string[] Allowed ammo item ids.
---@field ammo_quantity? integer[] Two-element ammo quantity interval.
---@field fuel? string Initial fuel item id.
---@field tools? string[] Initial tool item ids.

---@class VehicleItemPlacementOptions
---@field x integer Mount x coordinate.
---@field y integer Mount y coordinate.
---@field chance? integer Spawn chance from zero through 100.
---@field with_ammo? integer Ammo fill percentage.
---@field with_magazine? integer Magazine chance percentage.
---@field items? string[] Concrete item ids.
---@field groups? string[] Item-group ids.

---@class VehicleZonePlacementOptions
---@field x integer Mount x coordinate.
---@field y integer Mount y coordinate.
---@field type string Existing zone-type id.
---@field name? string Zone name.
---@field filter? string Zone item filter.

---@class VehicleDefinitionOptions
---@field id string Stable vehicle prototype id.
---@field copy_from? string Existing or same-transaction vehicle id used as the patch base.
---@field name? string|LocalizedText Player-facing vehicle name; plural text is rejected. Omitted names inherit from copy_from or default to id.
---@field grid_scale? integer Sub-tile grid resolution (1..8).
---@field curb_mass_grams? integer Target curb mass in grams for chassis ballast calibration.
---@field color_palette? string Existing vehicle-color-palette id.
---@field drive_layout? "FWD"|"RWD"|"AWD"|"" Populate physical driveline components; empty clears an inherited profile.
---@field engine_orientation? "longitudinal"|"transverse"|"" Prototype engine orientation; empty preserves explicit part directions.
---@field gear_selector? "floor"|"column"|"" Populate a selector at the controls; empty uses floor.
---@field front_tire? string Factory front-axle wheel-part id; omission inherits, empty keeps the authored wheel.
---@field rear_tire? string Factory rear-axle wheel-part id; omission inherits, empty keeps the authored wheel.
---@field parts VehiclePartPlacementOptions[]
---@field items? VehicleItemPlacementOptions[]
---@field zones? VehicleZonePlacementOptions[]
---@field patch? VehicleDefinitionPatch Typed extend/delete operations; requires copy_from.

---@class VehicleDefinitionPatch
---@field extend_parts? VehiclePartPlacementOptions[] Add placements absent from the inherited vehicle.
---@field delete_parts? VehiclePartPlacementOptions[] Remove exact placements from the inherited vehicle.

---@class VehicleDefinition
---@field id string
local VehicleDefinition = {}

---@class BionicDefinition
---@field activation_spell fun(self:BionicDefinition, options:CcbFakeSpellOptions):BionicDefinition
---@field armor any
---@field auto_deactivate any
---@field available_upgrade any
---@field cancel_mutation any
---@field conflict_mutation any
---@field enchantment any
---@field encumbers any
---@field environment_protection any
---@field flag any
---@field fuel any
---@field give_mutation_when_removed any
---@field id any
---@field include_bionic any
---@field installable_weapon_flag any
---@field learn_spell any
---@field martial_art any
---@field occupies any
---@field passive_item any
---@field proficiency any
---@field replace_bodypart any
---@field toggled_item any
local BionicDefinition = {}
---@class ComputerAccessContext
---@field access_denied string
---@field alerts integer
---@field character GameHandle Exact Character handle; concrete Avatar/NPC subtypes are preserved.
---@field mission_id integer
---@field name string
---@field position TripointCoord
---@field security integer
local ComputerAccessContext = {}
---@param text string
function ComputerAccessContext:message(text) end
---@param key string
---@return any Detached snapshot; nested empty slots use services.types.null; top-level empty or missing values return nil.
function ComputerAccessContext:get_value(key) end
---@param key string
---@return boolean
function ComputerAccessContext:remove_value(key) end
---@param key string
---@param value any Nil deletes the key; services.types.null stores an explicit empty value, including inside arrays.
function ComputerAccessContext:set_value(key, value) end
---@class CcbEnchantmentNumericInputs: CcbEnchantmentCharacterContext
---@field stats? { strength: integer, dexterity: integer, intelligence: integer, perception: integer } Detached current stats of the native speaker, when present.
---@field skills? table<string, integer> Detached effective skill levels requested via load_skills, truncated as in native dialogue.
---@field spell_levels? table<string, integer> Detached effective levels requested via load_spell_levels, with -1 for an unknown spell.

---@class CcbEnchantmentValueModifierOptions
---@field add? number
---@field multiply? number
---@field add_handler? string Named callback returning a finite additive modifier.
---@field multiply_handler? string Named callback returning a finite multiplicative modifier.
---@field load_skills? string[] Enables numeric evaluation during save reconstruction. Use an empty array for stats only. Before world_ready the callback uses detached stats and skills and world services are unavailable.
---@field load_spell_levels? string[] Enables numeric evaluation during save reconstruction with detached stats and the requested spell levels.

---@class EnchantmentDefinition
---@field active_when any
---@field bodypart_change any
---@field custom any
---@field effect any
---@field encumbrance any
---@field every fun(self:EnchantmentDefinition, turns:integer, options:CcbFakeSpellOptions):EnchantmentDefinition
---@field hit_me fun(self:EnchantmentDefinition, options:CcbFakeSpellOptions):EnchantmentDefinition
---@field hit_you fun(self:EnchantmentDefinition, options:CcbFakeSpellOptions):EnchantmentDefinition
---@field id any
---@field incoming_damage any
---@field limb_score any
---@field max_hp any
---@field melee_damage any
---@field mutation any
---@field post_armor_damage any
---@field skill any
---@field value fun(self:EnchantmentDefinition, value:string, options:CcbEnchantmentValueModifierOptions):EnchantmentDefinition
---@field vision fun(self:EnchantmentDefinition, options:CcbEnchantmentVisionOptions):EnchantmentDefinition
local EnchantmentDefinition = {}
---@class EventStatisticDefinition
---@field id any
local EventStatisticDefinition = {}
---@class EventTransformationDefinition
---@field derive any
---@field drop any
---@field id any
---@field where_any any
---@field where_equals any
---@field where_gt any
---@field where_gte any
---@field where_lt any
---@field where_lte any
---@field where_statistic any
local EventTransformationDefinition = {}
---@class MathFunctionDefinition
---@field arguments any
---@field id any
---@field returns any
local MathFunctionDefinition = {}
---@class MissionPhasePayload
---@field mission MissionToken Exact live mission instance.
---@field mission_type GameId GameId<mission_type>.
---@field phase 'start'|'success'|'failure'
---@field character GameHandle Exact Character supplied by the native mission phase.
---@field giver? GameHandle NPC that issued this mission, when present at this phase.

---@class MissionDefinition
---@field complete_when any
---@field deadline any
---@field dialogue any
---@field dynamic_deadline any
---@field id any
---@field origin any
---@field place_when any
local MissionDefinition = {}

---Declare reward metadata for the mission UI and queries. The completion handler grants the item.
---@param value number Quantity, or the default quantity when the variable is absent.
---@param item string Native reward item id.
---@param quantity_variable? string Exact world variable key used as the reward count.
---@return MissionDefinition self
function MissionDefinition:reward(value, item, quantity_variable) end

---@param handler_id string Registered handler receiving MissionPhasePayload when the mission starts.
---@return MissionDefinition self
function MissionDefinition:start_with(handler_id) end

---@param handler_id string Registered handler receiving MissionPhasePayload when the mission succeeds.
---@return MissionDefinition self
function MissionDefinition:finish_with(handler_id) end

---@param handler_id string Registered handler receiving MissionPhasePayload when the mission fails.
---@return MissionDefinition self
function MissionDefinition:fail_with(handler_id) end
---@class MutationDefinition
---@field name fun(self:MutationDefinition, text:string|LocalizedText):MutationDefinition
---@field description fun(self:MutationDefinition, text:string|LocalizedText):MutationDefinition
---@field activation_message fun(self:MutationDefinition, text:string|LocalizedText):MutationDefinition
---@field armor any
---@field attack fun(self:MutationDefinition, options:CcbMutationAttackOptions):MutationDefinition
---@field comfort fun(self:MutationDefinition, options:CcbMutationComfortOptions):MutationDefinition
---@field decimal_value any
---@field id any
---@field integer_value any
---@field personality any
---@field reflex fun(self:MutationDefinition, options:CcbMutationReflexOptions|CcbMutationReflexCondition[]):MutationDefinition
---@field relationship any
---@field transform fun(self:MutationDefinition, options:CcbMutationTransformOptions):MutationDefinition
---@field variant fun(self:MutationDefinition, options:CcbMutationVariantOptions):MutationDefinition
---@field vitamin_absorption any
---@field wet_protection any
local MutationDefinition = {}
---@class PlantLifecycleDefinition
---@field id any
---@field on any
local PlantLifecycleDefinition = {}
---@class PostProcessGeneratorDefinition
---@field id any
---@field stage any
local PostProcessGeneratorDefinition = {}
---@class ProfessionDefinition
---@field addiction any
---@field cbm any
---@field flag any
---@field forbid_trait any
---@field hobby any
---@field id any
---@field items any
---@field martial_art any
---@field martial_art_choice any
---@field mission any
---@field on_start any
---@field pet any
---@field proficiency any
---@field recipe any
---@field requirement any
---@field skill any
---@field spell any
---@field trait any
local ProfessionDefinition = {}
---@class ProfessionItemBonusDefinition
---@field id any
---@field when any
local ProfessionItemBonusDefinition = {}
---@class ProfessionItemSubstitutionDefinition
---@field id any
---@field when any
local ProfessionItemSubstitutionDefinition = {}
---@class RelicProcgenDefinition
---@field activated_spell any
---@field charge any
---@field id any
---@field item any
---@field on_hit_me any
---@field on_hit_you any
---@field passive_add any
---@field passive_multiplier any
---@field type any
local RelicProcgenDefinition = {}
---@class SpellDefinition
---@field bodypart any
---@field caster_when fun(self:SpellDefinition, handler:string, failure_message:string|LocalizedText):SpellDefinition
---@field dynamic_stat any
---@field extra_spell fun(self:SpellDefinition, options:CcbFakeSpellOptions):SpellDefinition
---@field flag any
---@field id any
---@field ignore_species any
---@field learn_spell any
---@field lua_effect any
---@field lua_impact fun(self:SpellDefinition, handler:string):SpellDefinition Run the handler for each tile accepted by the native spell area. The payload includes the live caster, the bubble position and an optional target_creature.
---@field stat any
---@field stat_range any
---@field target any
---@field target_monster any
---@field target_species any
---@field target_when fun(self:SpellDefinition, handler:string, failure_message:string|LocalizedText):SpellDefinition
local SpellDefinition = {}
---@class TerrainTransformRuleOptions
---@field inputs? string[] Native input ids for the selected rule kind.
---@field flags? string[] Input terrain/furniture/trap flags; unavailable for field rules.
---@field results CcbLuaValue[] Dense native weighted results, such as { { "f_null", 1 } }.
---@field optional_ids? string[] Input or result IDs allowed to be unresolved at load. The transform uses normal native ID resolution when applied.
---@field message? string|LocalizedText Plain strings remain literal; content.text is translated when the transform runs. Plural messages are rejected.
---@field message_good? boolean Defaults to true.

---@class TerrainTransformDefinition
---@field field fun(self:TerrainTransformDefinition, rule:TerrainTransformRuleOptions):TerrainTransformDefinition
---@field furniture fun(self:TerrainTransformDefinition, rule:TerrainTransformRuleOptions):TerrainTransformDefinition
---@field id any
---@field terrain fun(self:TerrainTransformDefinition, rule:TerrainTransformRuleOptions):TerrainTransformDefinition
---@field trap fun(self:TerrainTransformDefinition, rule:TerrainTransformRuleOptions):TerrainTransformDefinition
local TerrainTransformDefinition = {}
---@class VehiclePlacementDefinition
---@field id any
---@field location any
local VehiclePlacementDefinition = {}
---@class VehicleSpawnDefinition
---@field builtin any
---@field id any
---@field vehicle any
local VehicleSpawnDefinition = {}
---@class WidgetClauseDefinitionOptions
---@field id? string Clause id passed to the condition handler.
---@field text? string|LocalizedText Text displayed when this clause is selected.
---@field symbol? string
---@field sym? string Alias of symbol.
---@field color? string Native color id.
---@field value? integer Native threshold.
---@field condition? string Named handler receiving avatar, widget, clause, and bodypart. Returns a boolean.
---@field condition_handler? string Alias of condition.
---@field parse_tags? boolean
---@field widgets? string[] Child widget ids.

---@class WidgetDefinitionOptions
---@field id string Stable widget id.
---@field label? string|LocalizedText Player-facing label; plural text is rejected.
---@field clauses? WidgetClauseDefinitionOptions[]
---@field default_clause? WidgetClauseDefinitionOptions
---@field description? string Native widget description.
---@field [string] any Other accepted native widget options.

---@class WidgetDefinition
---@field bodypart any
---@field break_at any
---@field child any
---@field clause fun(self:WidgetDefinition, options:WidgetClauseDefinitionOptions):WidgetDefinition
---@field color any
---@field custom_value any
---@field default_clause fun(self:WidgetDefinition, options:WidgetClauseDefinitionOptions):WidgetDefinition
---@field flag any
---@field id string
local WidgetDefinition = {}
---@class BionicDefinitionOptions
---@field id string
---@field name string|LocalizedText
---@field description string|LocalizedText
---@field cant_remove_reason? string|LocalizedText
---@field activation_spell? CcbFakeSpellOptions
---@field [string] any

---@param options BionicDefinitionOptions
---@return BionicDefinition
function CcbPlatformContent.Bionic(options) end

---@class CcbEnchantmentEnvironmentInputs
---@field furniture? boolean Request the actor's local furniture ID.
---@field faction_camp? boolean Test for a native camp at the actor's overmap XY position, including legacy camp terrain.
---@field moon_phase? boolean Request the native lunar phase.
---@field turns_since_midnight? boolean Request elapsed native turns since midnight.
---@field temperature_fahrenheit? boolean Request weather temperature converted through the native Kelvin-to-Fahrenheit path.
---@field season? boolean Request the current season ID.
---@field weather? boolean Request the current weather type ID.
---@field dimension? boolean Request the current world dimension ID.
---@field position_z? boolean Request the actor's world z level.
---@field daylight? boolean Request whether the current game time is outside night hours.
---@field outside? boolean Request whether the actor is outdoors.
---@field terrain? boolean Request the actor's local terrain ID.
---@field terrain_flags? string[] Flags to test on the actor's local terrain only.
---@field fields? string[] Field IDs to test on the actor's tile.
---@field divable? boolean Request whether the actor's tile has swimmable deep water.
---@field overmap_terrain? boolean Request the actor's overmap terrain ID without direction or connections.
---@field nearby_overmap_terrain? table<string, integer> Overmap terrain IDs without direction or connections, mapped to a nonnegative radius in overmap tiles.
---@field temperature_kelvin? boolean Request current global weather temperature, in kelvin.

---@class CcbEnchantmentEnvironmentSnapshot
---@field furniture? string
---@field faction_camp? boolean Queried lazily at the actor's captured overmap position.
---@field moon_phase? integer Native lunar phase from 0 (new moon) through 7 (waning crescent).
---@field turns_since_midnight? integer
---@field temperature_fahrenheit? number
---@field season? "spring"|"summer"|"autumn"|"winter"
---@field weather? string
---@field dimension? string
---@field position_z? integer
---@field daylight? boolean
---@field outside? boolean
---@field terrain? string
---@field terrain_flags? table<string, boolean>
---@field fields? table<string, boolean>
---@field divable? boolean
---@field overmap_terrain? string Read from the actor's captured overmap position on access.
---@field nearby_overmap_terrain? table<string, boolean> Each requested search runs on access, including the actor's tile.
---@field temperature_kelvin? number

---@class CcbEnchantmentMonsterCountQuery
---@field radius? integer Maximum distance from the actor in map tiles. Defaults to 1000.
---@field attitude? "hostile"|"friendly"|"both" Defaults to native non-friendly monsters.
---@field species? string[] Restrict the count to monsters in any listed species.
---@field types? string[] Restrict the count to any listed monster type ID; intersects the species selection.

---@class CcbEnchantmentCharacterCountQuery
---@field radius? integer Native signed maximum distance from a character speaker in map tiles; defaults to 1000.
---@field attitude? "any"|"allies"|"not_allies"|"hostile" Defaults to any. The speaker is excluded by character ID.
---@field allow_hallucinations? boolean Defaults to false. A non-character speaker only applies this filter.

---@class CcbEnchantmentCalorieQuery
---@field day? integer Nonnegative days ago; defaults to zero (today).
---@field kind? "total"|"spent"|"gained"|"ingested" Defaults to total.

---@class CcbEnchantmentCharacterInputs
---@field character_strings? string[] String variables saved on the speaker, using keys without a scope prefix.
---@field mana? boolean Request current native mana.
---@field active_traits? string[] Traits whose powered mutation state is requested; false on non-character speakers.
---@field wielded_damage? string[] Damage type IDs whose native wielded-item melee damage is requested; zero without a weapon.
---@field body_part_armor? table<string, string[]> Body part IDs mapped to damage types whose native worn armor resistance is requested.
---@field attack_speed? boolean Request the native attack cost for the character's currently used weapon.
---@field global_variable_defaults? table<string, number> Finite fallbacks for absent world variables. Present values, including zero, retain their value.
---@field calorie_history? table<string, CcbEnchantmentCalorieQuery> Native calorie diary reads keyed by name. Non-avatar speakers return zero.
---@field species? string[] Native species membership to query on the speaker.
---@field wielded_skills? string[] Skills tested against the speaker's wielded weapon.
---@field wielded_categories? string[] Weapon categories tested against the speaker's wielded weapon.
---@field wielded_ammunition? string[] Ammunition types tested against the speaker's wielded weapon.
---@field encumbrance? string[] Body part IDs whose native encumbrance is requested.
---@field identity? boolean Request whether the speaker is an avatar, NPC, character or monster.
---@field stat_bonuses? boolean Request native strength, dexterity, intelligence and perception bonuses.
---@field artifact_resonance? boolean Request the speaker's native artifact resonance.
---@field body_part_effect_intensities? table<string, string[]> Body parts mapped to effects whose intensity is requested.
---@field nearby_characters? table<string, CcbEnchantmentCharacterCountQuery> Counts keyed by name.
---@field hit_points? string[] Body part IDs, or ALL, ALL_MAJOR and ALL_MINOR for native current-HP totals.
---@field max_hit_points? string[] Body part IDs whose maximum HP is requested.
---@field known_proficiencies? string[] Proficiencies whose learned state is requested.
---@field calorie_reserves? boolean Request a character's stored and healthy calories. Unsupported speakers raise an error on access.
---@field base_stats? boolean Request native maximum strength, dexterity, intelligence and perception.
---@field climate_heat? boolean Request native warmth compensation used by thermal speed calculations.
---@field category_counts? string[] Mutation categories whose currently held traits are counted with native ALL semantics.
---@field skills? string[] Current native skill levels requested for any enchantment callback.
---@field physiology? boolean Request hunger, thirst, sleepiness, focus, perceived pain and body size.
---@field fine_detail_vision? boolean Request the native integer fine-detail vision modifier.
---@field stats? boolean Request the speaker's current strength, dexterity, intelligence and perception.
---@field vitamins? string[] Stored vitamin levels on a character, or effective vitamin amounts on a food item.
---@field effects? string[] Whole-body effect IDs queried on the condition's speaker.
---@field traits? string[] Trait IDs queried on the condition's speaker.
---@field worn_items? string[] Worn item type IDs queried on the condition's speaker.
---@field worn_flags? string[] Flags queried on the condition's worn items.
---@field wielded_flags? string[] Flags queried on the speaker's wielded item.
---@field effect_intensities? string[] Whole-body effects whose intensity is requested.
---@field character_variables? string[] Numeric variables saved on the speaker, using keys without a scope prefix.
---@field global_variables? string[] Numeric variables saved in the world.
---@field character_flags? string[] Character flags queried on the speaker.
---@field proficiency_percentages? string[] Proficiency IDs whose practice percentage is requested.
---@field spell_levels? string[] Spell IDs whose current effective level is requested.
---@field spell_school_levels? string[] School IDs whose highest effective spell level is requested.
---@field spell_school_level_sums? string[] School IDs whose nonnegative effective spell levels are summed.
---@field move_mode? boolean Request the speaker's movement mode ID.
---@field armed? boolean Request whether the speaker has a weapon.
---@field pain? boolean Request raw pain before painkiller reduction.
---@field morale? boolean Request current morale.
---@field max_mana? boolean Request current maximum mana.
---@field radiation? boolean Request current radiation.
---@field kill_xp? boolean Request current experience from kills.
---@field environment? CcbEnchantmentEnvironmentInputs
---@field body_part_effects? table<string, string[]> Body part IDs mapped to the effect IDs to test on each part.
---@field spell_school_counts? string[] School IDs whose number of known spells is requested.
---@field nearby_monsters? table<string, CcbEnchantmentMonsterCountQuery> Counts keyed by name.

---@class CcbEnchantmentCharacterSnapshot
---@field character_strings? table<string, string> Missing keys read as empty strings. Legacy conversions and type errors surface on access.
---@field mana? integer
---@field active_traits? table<string, boolean>
---@field wielded_damage? table<string, integer>
---@field body_part_armor? table<string, table<string, number>>
---@field attack_speed? integer Native move points.
---@field calorie_history? table<string, integer>
---@field species? table<string, boolean>
---@field wielded_skills? table<string, boolean>
---@field wielded_categories? table<string, boolean>
---@field wielded_ammunition? table<string, boolean>
---@field encumbrance? table<string, integer>
---@field identity? { avatar: boolean, npc: boolean, character: boolean, monster: boolean }
---@field stat_bonuses? { strength: integer, dexterity: integer, intelligence: integer, perception: integer }
---@field artifact_resonance? integer
---@field body_part_effect_intensities? table<string, table<string, integer>> Missing effects have intensity -1.
---@field nearby_characters? table<string, integer>
---@field hit_points? table<string, integer>
---@field max_hit_points? table<string, integer>
---@field known_proficiencies? table<string, boolean>
---@field calorie_reserves? { stored: integer, healthy: integer } Values in kcal, before percentage conversion.
---@field base_stats? { strength: integer, dexterity: integer, intelligence: integer, perception: integer }
---@field climate_heat? integer
---@field category_counts? table<string, integer>
---@field skills? table<string, integer>
---@field physiology? CcbEnchantmentPhysiologySnapshot
---@field fine_detail_vision? integer
---@field stats? { strength: integer, dexterity: integer, intelligence: integer, perception: integer }
---@field vitamins? table<string, integer> Requested vitamin amounts. Reading an unsupported speaker raises an error.
---@field effects table<string, boolean>
---@field traits table<string, boolean>
---@field worn_items table<string, boolean>
---@field worn_flags table<string, boolean>
---@field wielded_flags table<string, boolean>
---@field effect_intensities table<string, integer> Missing effects have intensity -1.
---@field character_variables table<string, number> Requested missing keys read as zero. Type errors surface on access.
---@field global_variables table<string, number> Requested missing keys read as zero. Type errors surface on access.
---@field character_flags table<string, boolean>
---@field proficiency_percentages table<string, number> Practice percentages are on the 0–100 scale.
---@field spell_levels table<string, integer> Unknown spells have level -1.
---@field spell_school_levels table<string, integer> Level -1 when the speaker lacks the school trait or knows no spells in it.
---@field spell_school_level_sums table<string, integer> Schools with no known spells have sum 0.
---@field move_mode? string
---@field armed? boolean
---@field pain? integer
---@field morale? integer
---@field max_mana? integer
---@field radiation? integer
---@field kill_xp? integer
---@field environment? CcbEnchantmentEnvironmentSnapshot
---@field body_part_effects? table<string, table<string, boolean>>
---@field spell_school_counts table<string, integer>
---@field nearby_monsters? table<string, integer>

---@class CcbEnchantmentPhysiologySnapshot
---@field hunger integer
---@field thirst integer
---@field sleepiness integer
---@field focus integer
---@field perceived_pain integer Pain after painkiller reduction.
---@field body_size integer Native creature size value.

---@class CcbEnchantmentCharacterContext
---@field character_inputs? CcbEnchantmentCharacterSnapshot Detached inputs requested by the definition.
---@field speaker? GameHandle Available only after world_ready.

---@class EnchantmentDefinitionOptions
---@field item_instance? boolean Store constant modifiers in each relic item instance. Numeric and distance handlers are rejected; activation and vision predicates stay linked across saves.
---@field id string
---@field name? string|LocalizedText
---@field description? string|LocalizedText
---@field load_character_inputs? CcbEnchantmentCharacterInputs Detached inputs available to activation, modifier and vision callbacks during save reconstruction.
---@field native_modifier_order? boolean Invoke modifier handlers in the engine’s normal stat and damage slot order.
---@field [string] any

---@class CcbEnchantmentVisionDescription
---@field text string|LocalizedText
---@field target_inputs? CcbEnchantmentVisionTargetInputs Optional inputs specific to this description.
---@field [string] any

---@class CcbFakeSpellOptions
---@field id? string
---@field spell? string
---@field trigger_message? string|LocalizedText
---@field npc_trigger_message? string|LocalizedText
---@field [string] any

---@class CcbEnchantmentVisionTargetInputs
---@field divable? boolean Test whether the target's tile has swimmable deep water, using native map semantics.
---@field body_part_effects? table<string, string[]> Body part IDs mapped to effect IDs to test on the target.
---@field species? string[]
---@field flags? string[] Target creature or character flags to test.
---@field traits? string[]
---@field effects? string[] Whole-body effects to test.
---@field line_of_sight? boolean Request map line of sight from the observer, independent of light.
---@field warm? boolean Request whether the target radiates heat.
---@field size? boolean Request native size from 1 (tiny) to 5 (huge).
---@field npc? boolean Request whether the target is an NPC.
---@field character? boolean Request whether the target is a character.
---@field hostile? boolean Request whether the target considers the player an enemy.
---@field anger? boolean Request target anger.
---@field spell_count? boolean Request the target's count of known spells.

---@class CcbEnchantmentVisionTargetSnapshot
---@field divable? boolean
---@field body_part_effects? table<string, table<string, boolean>>
---@field species? table<string, boolean>
---@field flags? table<string, boolean>
---@field traits? table<string, boolean>
---@field effects? table<string, boolean>
---@field line_of_sight? boolean
---@field warm? boolean
---@field size? integer
---@field npc? boolean
---@field character? boolean
---@field hostile? boolean
---@field anger? integer
---@field spell_count? integer

---@class CcbEnchantmentVisionContext: CcbEnchantmentCharacterContext
---@field target_inputs? CcbEnchantmentVisionTargetSnapshot Requested facts for the detection and description handlers.
---@field interlocutor? GameHandle Available only after world_ready.

---@class CcbEnchantmentVisionOptions
---@field distance? number Detection range in map tiles.
---@field distance_handler? string Registered handler whose numeric result sets the range.
---@field condition_handler? string Registered handler deciding whether the vision detects the target.
---@field target_inputs? CcbEnchantmentVisionTargetInputs Inputs for the condition and description handlers.
---@field descriptions? CcbEnchantmentVisionDescription[]
---@field [string] any

---@param options EnchantmentDefinitionOptions
---@return EnchantmentDefinition
function CcbPlatformContent.Enchantment(options) end

---Add or replace an enchantment in active Mod load order.
---@param definition EnchantmentDefinition
function CcbPlatformContent.upsert_enchantment(definition) end
---@param options CcbLuaValue
---@return any
function CcbPlatformContent.EventStatistic(options) end
---@param options CcbLuaValue
---@return any
function CcbPlatformContent.EventTransformation(options) end
---@param options CcbLuaValue
---@return any
function CcbPlatformContent.MathFunction(options) end

---@class MissionDefinitionOptions
---@field id string
---@field name string|LocalizedText
---@field description? string|LocalizedText
---@field goal? string Native mission goal enum.
---@field difficulty? integer Native mission difficulty.
---@field value? integer Mission reward value.
---@field origins? string[] Native mission origin enums.
---@field item? string Item required by find-item goals.
---@field item_count? integer Required item count; defaults to one.
---@field [string] any

---@param options MissionDefinitionOptions
---@return MissionDefinition
function CcbPlatformContent.Mission(options) end

---@class MutationActivationPayload
---@field character GameHandle Exact Character performing the mutation action.
---@field mutation GameId Native mutation ID.

---@class MutationDefinitionOptions
---@field on_activate? string Registered handler called after native activation costs with a MutationActivationPayload. Requires active=true.
---@field on_deactivate? string Registered handler called after native deactivation and enchantment updates with a MutationActivationPayload, including repeated native deactivation. Requires active=true.
---@field activation_stays_on? boolean Keep the mutation powered after on_activate. Defaults to false.
---@field id string
---@field name string|LocalizedText
---@field description string|LocalizedText
---@field activation_message? string|LocalizedText
---@field spawn_item_message? string|LocalizedText
---@field ranged_mutation_message? string|LocalizedText
---@field [string] any

---@class CcbMutationVariantOptions
---@field id string
---@field name string|LocalizedText
---@field description string|LocalizedText
---@field [string] any

---@class CcbMutationTransformOptions
---@field target string
---@field message? string|LocalizedText
---@field msg_transform? string|LocalizedText
---@field [string] any

---@class CcbMutationAttackOptions
---@field player_message? string|LocalizedText
---@field attack_text_u? string|LocalizedText
---@field npc_message? string|LocalizedText
---@field attack_text_npc? string|LocalizedText
---@field [string] any

---@class CcbMutationReflexCondition
---@field message_on? string|LocalizedText
---@field msg_on? string|LocalizedText
---@field message_off? string|LocalizedText
---@field msg_off? string|LocalizedText
---@field [string] any

---@class CcbMutationComfortOptions
---@field try_message? string|LocalizedText
---@field hint_message? string|LocalizedText
---@field sleep_message? string|LocalizedText
---@field [string] any

---@class CcbMutationReflexOptions
---@field conditions CcbMutationReflexCondition[]

---@param options MutationDefinitionOptions
---@return MutationDefinition
function CcbPlatformContent.Mutation(options) end
---@param options CcbLuaValue
---@return any
function CcbPlatformContent.PlantLifecycle(options) end
---@param options CcbLuaValue
---@return any
function CcbPlatformContent.PostProcessGenerator(options) end

---@class ProfessionDefinitionOptions
---@field id string
---@field name? string|LocalizedText
---@field name_male? string|LocalizedText
---@field name_female? string|LocalizedText
---@field description? string|LocalizedText
---@field description_male? string|LocalizedText
---@field description_female? string|LocalizedText
---@field [string] any

---@param options ProfessionDefinitionOptions
---@return ProfessionDefinition
function CcbPlatformContent.Profession(options) end

---@class ProfessionPatchOptions
---@field name_male? string|LocalizedText
---@field name_female? string|LocalizedText
---@field remove_flags? string[]

---Update the requested fields of the existing profession.
---@param id string
---@param options ProfessionPatchOptions
function CcbPlatformContent.patch_profession(id, options) end

---@param options CcbLuaValue
---@return any
function CcbPlatformContent.ProfessionItemBonus(options) end
---@param options CcbLuaValue
---@return any
function CcbPlatformContent.ProfessionItemSubstitution(options) end
---@param options CcbLuaValue
---@return any
function CcbPlatformContent.RelicProcgen(options) end
---@class SpellDefinitionOptions
---@field id string
---@field name string|LocalizedText
---@field description string|LocalizedText
---@field skill? string Native casting skill. Defaults to spellcraft, which is accepted in worlds without that skill.
---@field message? string|LocalizedText Casting message. An explicit empty string suppresses it.
---@field sound_description? string|LocalizedText
---@field caster_condition_fail_message? string|LocalizedText
---@field target_condition_fail_message? string|LocalizedText
---@field [string] any

---@param options SpellDefinitionOptions
---@return SpellDefinition
function CcbPlatformContent.Spell(options) end
---@param options CcbLuaValue
---@return any
function CcbPlatformContent.TerrainTransform(options) end
---@param options CcbLuaValue
---@return any
function CcbPlatformContent.VehiclePlacement(options) end
---@param options CcbLuaValue
---@return any
function CcbPlatformContent.VehicleSpawn(options) end
---@param options WidgetDefinitionOptions
---@return WidgetDefinition
function CcbPlatformContent.Widget(options) end

---Append widgets to a sidebar at the owning Mod's load position.
---@param id string
---@param children string[]
function CcbPlatformContent.extend_sidebar(id, children) end

---@param id string
---@return any
function CcbPlatformContent.edit_bionic(id) end
---@param id string
---@return any
function CcbPlatformContent.edit_enchantment(id) end
---@param id string
---@return any
function CcbPlatformContent.edit_event_statistic(id) end
---@param id string
---@return any
function CcbPlatformContent.edit_event_transformation(id) end
---@param id string
---@return any
function CcbPlatformContent.edit_math_function(id) end
---@param id string
---@return any
function CcbPlatformContent.edit_mission(id) end
---@param id string
---@return any
function CcbPlatformContent.edit_mutation(id) end
---@param id string
---@return any
function CcbPlatformContent.edit_post_process_generator(id) end
---@param id string
---@return any
function CcbPlatformContent.edit_profession(id) end
---@param id string
---@return any
function CcbPlatformContent.edit_profession_item_bonus(id) end
---@param id string
---@return any
function CcbPlatformContent.edit_profession_item_substitution(id) end
---@param id string
---@return any
function CcbPlatformContent.edit_relic_procgen(id) end
---@param id string
---@return any
function CcbPlatformContent.edit_spell(id) end
---@param id string
---@return any
function CcbPlatformContent.edit_terrain_transform(id) end
---@param id string
---@return any
function CcbPlatformContent.edit_vehicle_placement(id) end
---@param id string
---@return any
function CcbPlatformContent.edit_vehicle_spawn(id) end
---@param id string
---@return any
function CcbPlatformContent.edit_widget(id) end
---@param dimension string
---@return any
function CcbPlatformEnvironmentQueries.clear_saved_dimension(dimension) end
---@class CcbGameplayOptionSnapshot
---@field id string
---@field type string Native option type, such as string_select, string_input, bool, int, or float.
---@field value string Native serialized value; not the localized display text.
---@field display_value string Localized value shown to players.
---@field default_value string Native default description.
---@field name string Localized menu text.
---@field description string Localized tooltip.
---@field page string Native options page.
---@field hidden boolean
---@field prerequisite_satisfied boolean

---@class CcbPlatformGameplayOptionsApi
local CcbPlatformGameplayOptionsApi = {}
---@param id string Existing or unknown bounded native option name.
---@return CcbGameplayOptionSnapshot? Nil when the option is unknown.
function CcbPlatformGameplayOptionsApi.get(id) end
---@param id string Raw native option name passed through without validation.
---@return string Native string slot; unknown names and non-string types retain native diagnostics.
function CcbPlatformGameplayOptionsApi.get_string(id) end
---@param id string Raw native option name.
---@return number Native numeric value, including integer and boolean conversions. Unknown or incompatible options use native diagnostics and defaults.
function CcbPlatformGameplayOptionsApi.get_number(id) end
---@param id string
---@return boolean
function CcbPlatformGameplayOptionsApi.has(id) end
---@param id string
---@return string? Native serialized value, or nil for an unknown option.
function CcbPlatformGameplayOptionsApi.value(id) end
---@class CcbPlatformLoreApi
local CcbPlatformLoreApi = {}
---@return any
function CcbPlatformLoreApi.known_snippets() end
---@param id string
---@return any
function CcbPlatformLoreApi.knows_snippet(id) end
---@param id string Existing identified snippet ID or the native "null" sentinel.
---@return boolean True if the avatar had not recorded the ID.
function CcbPlatformLoreApi.remember_snippet(id) end
---@class CcbPlatformNativeEventsApi
local CcbPlatformNativeEventsApi = {}
---@param type_name string Registered native event type name, 1..128 bytes.
---@param requested_args? any[] Dense 1-based values; at most 64 entries. Use services.types.null for an explicit empty value.
---Strings pass through byte-for-byte; other values use native diag_value serialization:
---finite numbers, booleans (1/0), absolute map-square TripointCoord, and dense arrays
---bounded to 512 nodes, 8 nested levels and 8192 bytes per nested string.
---The entry count must match the registered event's native field count.
---@return boolean True after dispatch, false when the native event arity does not match.
function CcbPlatformNativeEventsApi.emit(type_name, requested_args) end
---@class CcbPlatformMessagesApi
local CcbPlatformMessagesApi = {}
---@param message string
---@param type? CcbPlatformMessageType One of the native message severity names; defaults to neutral.
---@return boolean
function CcbPlatformMessagesApi.add(message, type) end
---@param message string
---@param type? CcbPlatformMessageType
---@return any
function CcbPlatformMessagesApi.add_from_outdoors(message, type) end
---@param message string
---@param type? CcbPlatformMessageType
---@return any
function CcbPlatformMessagesApi.add_if_audible(message, type) end

---@alias CcbPlatformSoundCategory
---| 'background'
---| 'weather'
---| 'sensory'
---| 'music'
---| 'movement'
---| 'speech'
---| 'electronic_speech'
---| 'activity'
---| 'destructive_activity'
---| 'alarm'
---| 'combat'
---| 'alert'
---| 'order'
---@class CcbPlatformSoundApi
local CcbPlatformSoundApi = {}
---@param id string Native sound-effect id, 1..128 bytes.
---@param variant string Native variant id, 1..128 bytes.
---@param volume? integer Playback volume, 0..128; omission uses 80.
---Below-surface playback uses the Platform positive-depth probability gate.
---The audio-only random direction uses this Platform runtime's RNG and does not preserve the native RNG sequence.
---@return boolean Whether playback passed the service gates; this does not confirm backend audio output.
function CcbPlatformSoundApi.play_from_outdoors(id, variant, volume) end
---@param id string Native sound-effect id, 1..128 bytes.
---@param variant string Native variant id, 1..128 bytes.
---@param volume? integer Playback volume, 0..128; omission uses 80.
---@param native_direction? boolean Draw the playback direction from the shared native RNG when true. Defaults to the Mod's RNG.
---@return boolean Whether playback passed the player's hearing gate; this does not confirm backend audio output.
function CcbPlatformSoundApi.play_if_audible(id, variant, volume, native_direction) end
---@param position TripointCoord Loaded absolute map-square position.
---@param volume integer Native gameplay sound volume, 0..1000.
---@param category CcbPlatformSoundCategory Native gameplay sound category.
---@param description string Already localized caption; non-NUL and at most 4096 bytes.
---Talker tags are not interpolated by this service.
---@param ambient? boolean Whether the sound is ambient; defaults to false.
---@param id? string Optional native sound-effect id, 1..128 bytes.
---@param variant? string Optional native variant id, 1..128 bytes.
---@return nil
function CcbPlatformSoundApi.emit(position, volume, category, description, ambient, id, variant) end
---@class CcbPlatformSnippetsApi
local CcbPlatformSnippetsApi = {}
---@param text string
---@return any
function CcbPlatformSnippetsApi.expand(text) end
---@param id string
---@return any
function CcbPlatformSnippetsApi.get(id) end
---@param id string
---@return any
function CcbPlatformSnippetsApi.has(id) end
---@param category string
---@return any
function CcbPlatformSnippetsApi.has_category(category) end
---@param category string
---@return any
function CcbPlatformSnippetsApi.random(category) end
---Select and recursively expand a category with the game's shared native RNG.
---Available only in live runtime callbacks. Dialogue tags are left for text.expand_for.
---@param category string Native category id, without extra byte limits.
---@return string|nil Localized expanded text; nil for a missing or empty category.
function CcbPlatformSnippetsApi.native_random(category) end

---Select an identified snippet using the shared native RNG during a live runtime callback.
---@param category string Native snippet category.
---@return string Identified snippet ID, or the native "null" sentinel when none can be selected.
function CcbPlatformSnippetsApi.native_random_id(category) end

---Recursively expand native snippet tags with the shared native RNG during a live runtime callback.
---@param text string Input text. Dialogue tags are left for the appropriate context to expand.
---@return string
function CcbPlatformSnippetsApi.native_expand(text) end
---@param category string
---@return any
function CcbPlatformSnippetsApi.random_named(category) end
---@class CcbPlatformTextApi
local CcbPlatformTextApi = {}
---@param text string Raw native text to expand through snippet and dialogue tags; empty, long and embedded-NUL strings are preserved without an extra byte limit.
---@param speaker_handle? GameHandle Exact native dialogue alpha/speaker; nil requires fallback_to_avatar=true.
---@param interlocutor_handle? GameHandle Exact native dialogue beta/interlocutor; nil means no beta.
---@param item_id? string Raw native item ID for item tags; omitted or empty means the native null ID. Registration and diagnostics remain with the native parser.
---@param context? table<string,any> Copied dialogue variables: raw string keys; strings, numbers, booleans as native 1/0, NullValue, absolute map-square TripointCoord, and dense arrays. Arrays may share children but cannot contain cycles. No extra text/tree byte, node or depth quota is imposed; input is not mutated.
---@param fallback_to_avatar? boolean Default false; true expands tags for missing participants through the current avatar while keeping them absent in the copied dialogue. Present invalid handles still fail and are never replaced by the avatar.
---@return CcbResult result `value` is expanded text; snippets and dialogue tags use the native text parser once with the shared native RNG.
function CcbPlatformTextApi.expand_for(text, speaker_handle, interlocutor_handle, item_id, context, fallback_to_avatar) end
---@class CcbPlatformTilesetApi
local CcbPlatformTilesetApi = {}
---@return any
function CcbPlatformTilesetApi.limits() end
---Tiles and subtiles in `descriptor` accept optional `subtile_scale? boolean` alongside `rotates`, `multitile`, `animated`, `height_3d`, `fg`, `bg`, `additional_tiles`.
---@param descriptor table
---@return any
function CcbPlatformTilesetApi.register(descriptor) end
---@class CcbPlatformContent
---@field widget_conditions StaticWidgetConditions Only available while loading ordered data.
---@field dialogue_predicates StaticDialoguePredicates Only available while loading ordered data.
---@field dialogue_actions StaticDialogueActions Only available while loading ordered data.
end
local CcbPlatformContent = {}

---Check a selected Mod by its stable ID, including data-only Mods. Available during entry loading.
---A script reload uses the same selection as the loaded world.
---@param mod_id string
---@return boolean
function CcbPlatformContent.is_mod_active(mod_id) end

---Mark static content text for deferred translation, including after language changes.
---@param text string Nonempty source text without NUL.
---@param context? string Translation context without NUL.
---@return LocalizedText
function CcbPlatformContent.text(text, context) end

---Mark singular/plural static content text. Translation is deferred until native display.
---@param singular string Nonempty source text without NUL.
---@param plural string Nonempty plural source text without NUL.
---@param context? string Translation context without NUL.
---@return LocalizedText
function CcbPlatformContent.plural_text(singular, plural, context) end

---Create a native translation value whose source forms are omitted from catalog extraction.
---@param singular string
---@param plural? string
---@param context? string
---@return LocalizedText
function CcbPlatformContent.text_without_extraction(singular, plural, context) end

---@class ExternalOptionDefinitionOptions
---@field id string
---@field kind "bool"|"int"|"float"|"string"|"string_input"
---@field value boolean|number|string

---Set the initial value and native type of an external option during ordered data loading.
---@param options ExternalOptionDefinitionOptions
function CcbPlatformContent.define_external_option(options) end

---@class NativeCharacterModifierOptions
---@field id string
---@field description string|LocalizedText
---@field operation 'add'|'multiply'|'none'
---@field builtin? string Native calculation to use in place of limb scores.
---@field scores? string|(string|{id:string,weight:number})[] Limb scores evaluated by the native modifier.
---@field combine? 'add'|'multiply' How to combine limb scores. Defaults to multiply.
---@field limb_type? string
---@field override_encumbrance? boolean
---@field override_wounds? boolean
---@field min? number|'max_move_cost'
---@field max? number|'max_move_cost'
---@field numerator? number
---@field denominator? number
---@field subtract? number

---@param options NativeCharacterModifierOptions
function CcbPlatformContent.define_character_modifier(options) end

---@class OrderedAmmunitionTypeOptions
---@field id string
---@field name? string|LocalizedText
---@field default_item string

---@param options OrderedAmmunitionTypeOptions
function CcbPlatformContent.define_ammunition_type(options) end

---@class OrderedVehiclePartLocationOptions
---@field id string
---@field name string|LocalizedText
---@field description? string|LocalizedText
---@field z_order? integer
---@field list_order? integer

---@param options OrderedVehiclePartLocationOptions
function CcbPlatformContent.define_vehicle_part_location(options) end

---@class OrderedMapExtraGenerator
---@field method "null"|"mapgen"|"update_mapgen"|"map_extra_function"
---@field id string

---@class OrderedMapExtraOptions
---@field id string
---@field copy_from? string
---@field name? string|LocalizedText
---@field description? string|LocalizedText
---@field generator? OrderedMapExtraGenerator
---@field symbol? string
---@field color? string
---@field visibility? string
---@field z_levels? [integer, integer]
---@field flags? string[]
---@field add_flags? string[]

---@param options OrderedMapExtraOptions
function CcbPlatformContent.define_map_extra(options) end

---@alias RegionWeightedId string|{id:string,weight:integer}
---@alias ForestBiomeWeight RegionWeightedId

---@class OrderedRegionSettingsRiver
---@field id string
---@field copy_from? string Parent id; a matching id overrides the previous definition.
---@field river_scale? integer
---@field river_frequency? number
---@field river_branch_chance? number
---@field river_branch_remerge_chance? number
---@field river_branch_scale_decrease? number

---@param options OrderedRegionSettingsRiver
function CcbPlatformContent.define_region_settings_river(options) end

---@class OrderedRegionSettingsLake
---@field id string
---@field copy_from? string Parent id; a matching id overrides the previous definition.
---@field noise_threshold_lake? number
---@field lake_size_min? integer
---@field lake_depth? integer
---@field shore_terrains? string[]
---@field shore_aliases? {terrain:string,match:string,alias:string}[]

---@param options OrderedRegionSettingsLake
function CcbPlatformContent.define_region_settings_lake(options) end

---@class OrderedRegionSettingsOcean
---@field id string
---@field copy_from? string Parent id; a matching id overrides the previous definition.
---@field noise_threshold_ocean? number
---@field ocean_size_min? integer
---@field ocean_depth? integer
---@field sandy_beach_width? integer
---@field ocean_start_north? integer|false Pass false to clear the inherited boundary.
---@field ocean_start_east? integer|false Pass false to clear the inherited boundary.
---@field ocean_start_west? integer|false Pass false to clear the inherited boundary.
---@field ocean_start_south? integer|false Pass false to clear the inherited boundary.

---@param options OrderedRegionSettingsOcean
function CcbPlatformContent.define_region_settings_ocean(options) end

---@class OrderedRegionSettingsRavine
---@field id string
---@field copy_from? string Parent id; a matching id overrides the previous definition.
---@field num_ravines? integer
---@field ravine_width? integer
---@field ravine_range? integer
---@field ravine_depth? integer
---@field bottom_terrain? string

---@param options OrderedRegionSettingsRavine
function CcbPlatformContent.define_region_settings_ravine(options) end

---@class OrderedRegionSettingsForest
---@field id string
---@field copy_from? string Parent id; a matching id overrides the previous definition.
---@field noise_threshold_forest? number
---@field noise_threshold_forest_thick? number
---@field noise_threshold_swamp_adjacent_water? number
---@field noise_threshold_swamp_isolated? number
---@field forest_threshold_limit? number
---@field river_floodplain_buffer_distance_min? integer
---@field river_floodplain_buffer_distance_max? integer
---@field forest_threshold_increase? [number,number,number,number] North, east, south and west.

---@param options OrderedRegionSettingsForest
function CcbPlatformContent.define_region_settings_forest(options) end

---@class OrderedRegionSettingsForestTrail
---@field id string
---@field copy_from? string Parent id; a matching id overrides the previous definition.
---@field chance? integer
---@field border_point_chance? integer
---@field minimum_forest_size? integer
---@field random_point_min? integer
---@field random_point_max? integer
---@field random_point_size_scalar? integer
---@field trailhead_chance? integer
---@field trailhead_road_distance? integer
---@field trailheads? RegionWeightedId[]

---@param options OrderedRegionSettingsForestTrail
function CcbPlatformContent.define_region_settings_forest_trail(options) end

---@class OrderedRegionSettingsForestMapgen
---@field id string
---@field copy_from? string Parent id; a matching id overrides the previous definition.
---@field biomes? string[]
---@field add_biomes? string[]

---@param options OrderedRegionSettingsForestMapgen
function CcbPlatformContent.define_region_settings_forest_mapgen(options) end

---@class OrderedRegionSettingsTerrainFurniture
---@field id string
---@field copy_from? string Parent id; a matching id overrides the previous definition.
---@field replacements? string[]

---@param options OrderedRegionSettingsTerrainFurniture
function CcbPlatformContent.define_region_settings_terrain_furniture(options) end

---@class OrderedRegionTerrainFurniture
---@field id string
---@field copy_from? string Parent id; a matching id overrides the previous definition.
---@field terrain? string
---@field furniture? string
---@field terrain_choices? RegionWeightedId[]
---@field furniture_choices? RegionWeightedId[]
---@field add_terrain_choices? RegionWeightedId[]
---@field add_furniture_choices? RegionWeightedId[]

---@param options OrderedRegionTerrainFurniture
function CcbPlatformContent.define_region_terrain_furniture(options) end

---@class OrderedRegionSettingsMapExtras
---@field id string
---@field copy_from? string Parent id; a matching id overrides the previous definition.
---@field extras? string[]
---@field add_extras? string[]
---@field remove_extras? string[]

---@param options OrderedRegionSettingsMapExtras
function CcbPlatformContent.define_region_settings_map_extras(options) end


---@class OrderedMagicType
---@field id? string Set id or abstract.
---@field abstract? string
---@field copy_from? string Parent magic type or abstract id.
---@field get_level_formula? string Native one-argument experience-to-level formula, paired with exp_for_level_formula.
---@field exp_for_level_formula? string Native one-argument level-to-experience formula.
---@field casting_xp_formula? string Native zero-argument casting experience formula.
---@field failure_chance_formula? string Native zero-argument casting failure formula.
---@field energy_source? string|StaticSpellEnergy
---@field cannot_cast_flags? string|string[] Native blocking Character flags, added to inherited flags.
---@field cannot_cast_message? string|LocalizedText
---@field max_book_level? integer
---@field failure_cost_fraction? number Fraction of the casting cost paid on failure. Defaults to 0.
---@field failure_experience_fraction? number Fraction of casting experience gained on failure. Defaults to 0.2.
---@field on_failure? string Handler for a new magic type. Children inherit it with its defining Mod.

---@param options OrderedMagicType
function CcbPlatformContent.define_magic_type(options) end

---@class StaticForestBiomeComponent
---@field id string
---@field copy_from? string Parent component; an existing id may override itself.
---@field chance? integer Native one-in placement chance.
---@field sequence? integer Native component sequence value.
---@field types? ForestBiomeWeight[] Terrain and furniture choices in native weighted-list order.

---@param options StaticForestBiomeComponent
function CcbPlatformContent.define_forest_biome_component(options) end

---@class StaticForestBiomeMapgen
---@field id string
---@field copy_from? string Parent biome, including a previous definition of this id.
---@field terrains? string[] Replace the overmap terrain set.
---@field extend_terrains? string[] Extend the inherited set using native factory order.
---@field components? string[]
---@field sparseness_adjacency_factor? integer
---@field item_group? string
---@field item_group_chance? integer
---@field item_spawn_iterations? integer
---@field groundcover? ForestBiomeWeight[] Weighted terrain IDs.
---@field terrain_furniture? table<string,{chance:integer,furniture:ForestBiomeWeight[]}> Furniture choices by terrain ID.

---@param options StaticForestBiomeMapgen
function CcbPlatformContent.define_forest_biome_mapgen(options) end

---@class WeightedMapExtra
---@field extra string
---@field weight integer

---@class OrderedMapExtraCollectionOptions
---@field id string
---@field copy_from? string
---@field chance? integer
---@field extras? WeightedMapExtra[]
---@field add_extras? WeightedMapExtra[]

---@param options OrderedMapExtraCollectionOptions
function CcbPlatformContent.define_map_extra_collection(options) end

---@class TraitMigrationOptions
---@field id string Old trait ID in a save.
---@field trait? string Replacement trait.
---@field variant? string Variant of the replacement trait.
---@field proficiency? string Proficiency replacing the old trait.
---@field remove? boolean Remove the trait with no replacement.

---@param options TraitMigrationOptions
function CcbPlatformContent.define_trait_migration(options) end

---@class CampMigrationOptions
---@field terrain string Legacy overmap terrain that should have a camp.
---@field name string|LocalizedText Camp name without a context or plural.
---@field faction string Owner of the migrated camp.

---@param options CampMigrationOptions
function CcbPlatformContent.define_camp_migration(options) end

---@class ModMigrationDefinitionOptions
---@field id string Old Mod ID in a saved world.
---@field replace_with? string Successor Mod ID.
---@field removal_reason? string|LocalizedText Shown on removal when there is no successor.

---@param options ModMigrationDefinitionOptions
function CcbPlatformContent.define_mod_migration(options) end

---Monthly normals are low °C, high °C, precipitation mm, wet days and the rain system.
---@alias ClimateMonthlyNormal [number, number, number, number, "frontal"|"monsoon"|"convective"|"trade_wind"]

---@class ClimateStationOptions
---@field id string
---@field name string Station name as published by the data source.
---@field source_station string
---@field latitude number Degrees north.
---@field longitude number Degrees east.
---@field elevation_m? number Station reference elevation in meters.
---@field months ClimateMonthlyNormal[] Twelve entries, starting in January.

---@param options ClimateStationOptions
function CcbPlatformContent.define_climate_station(options) end

---@class StaticAsciiArtOptions
---@field id string
---@field lines string[] Ordered rows with spacing and color tags preserved.

---Define ASCII art in file order during ordered data loading.
---@param options StaticAsciiArtOptions
function CcbPlatformContent.define_ascii_art(options) end

---@class StaticOvermapTile
---@field point [integer, integer, integer]
---@field terrain? string Overmap terrain ID.
---@field camp? string
---@field camp_name? string
---@field locations? string[]
---@field flags? string[]

---@class StaticOvermapConnection
---@field point [integer, integer, integer]
---@field from? [integer, integer, integer]
---@field terrain? string
---@field connection? string
---@field existing? boolean

---@class StaticOvermapSpawns
---@field group string Monster group ID.
---@field population [integer, integer]
---@field radius [integer, integer]

---@class StaticCityBuildingOptions
---@field id string
---@field tiles StaticOvermapTile[]
---@field locations? string[]
---@field flags? string[]
---@field rotate? boolean
---@field city_sizes? [integer, integer]
---@field connections? StaticOvermapConnection[]
---@field spawns? StaticOvermapSpawns

---@class StaticFixedOvermapSpecialOptions : StaticCityBuildingOptions
---@field occurrences [integer, integer]
---@field city_distance? [integer, integer]
---@field priority? integer

---Define a city building in file order during ordered data loading.
---@param options StaticCityBuildingOptions
function CcbPlatformContent.define_city_building(options) end

---Define a fixed-layout overmap special in file order during ordered data loading.
---@param options StaticFixedOvermapSpecialOptions
function CcbPlatformContent.define_fixed_overmap_special(options) end

---@class StaticMutableOvermapJoinOptions
---@field id string
---@field opposite? string
---@field into_locations? string[]

---@class StaticMutableTerrainJoinOptions
---@field id string
---@field type? string
---@field alternatives? string[]

---@class StaticMutableOvermapTileOptions
---@field overmap string
---@field locations? string[]
---@field camp? string
---@field camp_name? string
---@field north? string|StaticMutableTerrainJoinOptions
---@field south? string|StaticMutableTerrainJoinOptions
---@field east? string|StaticMutableTerrainJoinOptions
---@field west? string|StaticMutableTerrainJoinOptions
---@field above? string|StaticMutableTerrainJoinOptions
---@field below? string|StaticMutableTerrainJoinOptions
---@field connections? table<string, StaticOvermapConnection>

---@class StaticMutableOvermapChunkPiece
---@field overmap string
---@field pos [integer, integer, integer]
---@field rot? string

---@class StaticMutableOvermapPhaseMaxDistribution
---@field poisson? number
---@field binomial? [integer, number]
---@field bounds? [integer, integer]

---@class StaticMutableOvermapPlacementRule
---@field name? string
---@field overmap? string
---@field chunk? StaticMutableOvermapChunkPiece[]
---@field weight? integer
---@field max? integer|[integer, integer]|StaticMutableOvermapPhaseMaxDistribution

---@class StaticMutableLocationCheck
---@field point [integer, integer, integer]
---@field locations string[]

---@class StaticMutableLocationAreaCheck
---@field from [integer, integer, integer]
---@field to [integer, integer, integer]
---@field locations? string[]
---@field type? string[]

---@class StaticMutableOvermapSpecialOptions
---@field id string
---@field copy_from? string
---@field root? string
---@field locations? string[]
---@field flags? string[]
---@field occurrences? [integer, integer]
---@field city_sizes? [integer, integer]
---@field city_distance? [integer, integer]
---@field priority? integer
---@field spawns? StaticOvermapSpawns
---@field check_for_locations? StaticMutableLocationCheck[]
---@field check_for_locations_area? StaticMutableLocationAreaCheck[]
---@field joins? (string|StaticMutableOvermapJoinOptions)[]
---@field overmaps? table<string, StaticMutableOvermapTileOptions>
---@field phases? StaticMutableOvermapPlacementRule[][]

---Define a mutable overmap special in file order during ordered data loading.
---@param options StaticMutableOvermapSpecialOptions
function CcbPlatformContent.define_mutable_overmap_special(options) end

---@class StaticPetSlotOptions
---@field id string
---@field name string|LocalizedText
---@field description string|LocalizedText
---@field required_flags? string[]
---@field forbidden_flags? string[]
---@field min_creature_volume? string
---@field max_creature_volume? string
---@field creature_size_range? [string, string]
---@field bodytypes? string[]
---@field min_storage? string
---@field pet_armor? boolean
---@field mount_only? boolean
---@field passive_effects? string[]
---@field mount_threshold_delta? integer
---@field melee_hit_multiplier? number
---@field melee_damage_multiplier? number
---@field fear_multiplier? number
---@field spook_multiplier? number
---@field mounted_move_cost_multiplier? number
---@field sub_slots? string[]

---Define a pet equipment slot in file order during ordered data loading.
---@param options StaticPetSlotOptions
function CcbPlatformContent.define_pet_slot(options) end

---@class StaticRidingConfigOptions
---@field saddled_mount_difficulty? integer
---@field unsaddled_mount_difficulty? integer
---@field mount_skill_weight? number
---@field mount_dexterity_weight? number
---@field legacy_survival_conversion_cap? integer
---@field legacy_survival_conversion_ratio? number
---@field move_practice_chance? integer
---@field move_practice? integer
---@field melee_practice? integer
---@field ranged_practice? integer
---@field mount_refusal_distance? integer
---@field mount_refusal_base_chance? number
---@field tamed_mount_fear_multiplier? number
---@field animal_walk_speed_multiplier? number
---@field animal_trot_speed_multiplier? number
---@field spook_skill_reduction? number
---@field balance_skill_reduction? number
---@field melee_fall_base_chance? number
---@field melee_fall_damage_scale? number
---@field mounted_move_cost_penalty? number
---@field move_cost_skill_reduction? number
---@field minimum_move_cost_multiplier? number
---@field mounted_melee_hit_penalty? number
---@field melee_hit_skill_reduction? number
---@field mounted_melee_proficiency_hit_bonus? number
---@field mounted_melee_proficiency_damage_bonus? number
---@field mounted_ranged_dispersion_penalty? integer
---@field ranged_dispersion_skill_reduction? integer
---@field mounted_ranged_proficiency_bonus? integer
---@field proficiency_practice_seconds? integer
---@field mounted_combat_proficiency? string
---@field mounted_ranged_proficiency? string
---@field mounted_bashing_proficiency? string
---@field mounted_cutting_proficiency? string
---@field mounted_piercing_proficiency? string

---Configure mounted riding balance and proficiency parameters during ordered data loading.
---@param options StaticRidingConfigOptions
function CcbPlatformContent.define_riding_config(options) end

---@class StaticTerFurnMigrationOptions
---@field from_ter? string
---@field from_furn? string
---@field to_ter? string
---@field to_furn? string

---Define a terrain or furniture migration mapping during ordered data loading.
---@param options StaticTerFurnMigrationOptions
function CcbPlatformContent.define_ter_furn_migration(options) end

---@class StaticRecipeCategoryOptions
---@field id string
---@field copy_from? string
---@field is_hidden? boolean
---@field is_practice? boolean
---@field is_building? boolean
---@field is_wildcard? boolean
---@field subcategories? string[]
---@field extend_subcategories? string[]
---@field delete_subcategories? string[]

---Define or extend a crafting recipe category during ordered data loading.
---@param options StaticRecipeCategoryOptions
function CcbPlatformContent.define_recipe_category(options) end

---@class StaticAddictionTypeOptions
---@field id string
---@field copy_from? string
---@field name? string|LocalizedText
---@field type_name? string|LocalizedText
---@field description? string|LocalizedText
---@field sated? string|integer
---@field satisfying_effects? string[]
---@field craving_morale? string
---@field builtin? string

---Define a static addiction type during ordered data loading.
---@param options StaticAddictionTypeOptions
function CcbPlatformContent.define_addiction_type(options) end

---@class StaticWeakpointAttackValues
---@field all? number
---@field melee? number
---@field broad? number
---@field point? number
---@field bash? number
---@field cut? number
---@field stab? number
---@field ranged? number

---@class StaticWeakpointHit
---@field target GameHandle
---@field target_position TripointCoord Absolute map-square position at the time of the hit.
---@field add_target_effect fun(effect:GameId, duration:TimeDuration, permanent?:boolean) Applies during this callback, including on lethal hits.
---@field source? GameHandle
---@field set_id string
---@field weakpoint_id string
---@field weapon_id? string
---@field attack_type 'none'|'melee_bash'|'melee_cut'|'melee_stab'|'projectile'
---@field total_damage integer
---@field accuracy number
---@field is_thrown boolean
---@field is_critical boolean
---@field weakpoint_skill number

---@class StaticWeakpointEffectFields
---@field effect? string
---@field chance? number
---@field permanent? boolean
---@field duration? string|integer|[string|integer, string|integer]
---@field intensity? integer|[integer, integer]
---@field damage_percent? number|[number, number] Damage as a percentage of the target's maximum HP.
---@field death_chance? integer|[integer, integer]
---@field message? string|LocalizedText

---@class StaticWeakpointEffect : StaticWeakpointEffectFields
---@field on_hit? string Registered handler receiving StaticWeakpointHit after the effect passes its chance and damage checks.

---@class StaticWeakpointFields
---@field id string An empty ID defines the fallback hit.
---@field name? string|LocalizedText
---@field coverage? number
---@field good? boolean
---@field head? boolean
---@field armor_multiplier? table<string, number>
---@field armor_penalty? table<string, number>
---@field damage_multiplier? table<string, number>
---@field critical_multiplier? table<string, number>
---@field attack_coverage? StaticWeakpointAttackValues
---@field difficulty? StaticWeakpointAttackValues

---@class StaticMonsterWeakpoint : StaticWeakpointFields
---@field target_effect? string Requires that the struck creature has this whole-body effect.
---@field effects? StaticWeakpointEffectFields[]

---@class StaticWeakpoint : StaticWeakpointFields
---@field when? StaticDialoguePredicate The attacker is the speaker and the target is the interlocutor.
---@field effects? StaticWeakpointEffect[]

---@class StaticWeakpointSetOptions
---@field id string
---@field points StaticWeakpoint[]

---Define a weakpoint set at its position during ordered data loading.
---@param options StaticWeakpointSetOptions
function CcbPlatformContent.define_weakpoint_set(options) end

---@class StaticMonsterFactionRelations
---@field by_mood? string|string[]
---@field neutral? string|string[]
---@field friendly? string|string[]
---@field hate? string|string[]

---@class StaticMonsterFactionOptions : StaticMonsterFactionRelations
---@field id string
---@field base? string Faction consulted when a direct attitude is absent.
---@field copy_from? string Faction whose definition supplies inherited properties.
---@field extend? StaticMonsterFactionRelations
---@field delete? StaticMonsterFactionRelations

---Define a monster faction in file order during ordered data loading.
---@param options StaticMonsterFactionOptions
function CcbPlatformContent.define_monster_faction(options) end

---@class StaticMutationTypeOptions
---@field id string

---Define a mutation type in file order during ordered data loading.
---@param options StaticMutationTypeOptions
function CcbPlatformContent.define_mutation_type(options) end

---@class StaticTraitGroupEntry
---@field trait? string
---@field group? string
---@field collection? StaticTraitGroupEntry[]
---@field distribution? StaticTraitGroupEntry[]
---@field variant? string Variant ID for a trait.
---@field weight? integer Defaults to 100. Chance in a collection, weight in a distribution.

---@class StaticTraitGroupOptions
---@field id string
---@field kind "collection"|"distribution"
---@field entries StaticTraitGroupEntry[]

---Append a trait group definition in file order during ordered data loading.
---@param options StaticTraitGroupOptions
function CcbPlatformContent.define_trait_group(options) end

---@class StaticFaultDamageModifier
---@field damage_type string
---@field add? integer
---@field multiply? number

---@class StaticFaultOptions
---@field id string
---@field copy_from? string
---@field name? string|LocalizedText Required unless inherited.
---@field description? string|LocalizedText Required unless inherited.
---@field item_prefix? string|LocalizedText
---@field item_suffix? string|LocalizedText
---@field message? string|LocalizedText
---@field fault_type? string
---@field severity? "none"|"minor"|"major"|"critical"
---@field color? string
---@field flags? string[]
---@field blocks? string[]
---@field price_modifier? number
---@field degradation_mod? integer
---@field instant_damage? integer
---@field affected_by_degradation? boolean
---@field encumbrance_add? integer
---@field encumbrance_mult? number
---@field contact_area_mod? number
---@field rolling_resistance_mod? number
---@field vehicle_move_penalty_mod? integer
---@field melee_damage? StaticFaultDamageModifier[]
---@field armor? StaticFaultDamageModifier[]

---Define a fault at its position during ordered data loading.
---@param options StaticFaultOptions
function CcbPlatformContent.define_fault(options) end

---@class StaticFaultFixRequirementRef
---@field id string
---@field count integer

---@class StaticFaultFixInlineRequirement
---@field components? StaticConstructionRequirement[][]
---@field tools? (string|StaticConstructionRequirement)[][]
---@field qualities? (StaticConstructionQuality|StaticConstructionQuality[])[]

---@class StaticFaultFixOptions
---@field id string
---@field copy_from? string
---@field name? string|LocalizedText Required unless inherited.
---@field success_message? string|LocalizedText
---@field duration? string
---@field removes? string[]
---@field adds? string[]
---@field skills? table<string, integer>
---@field mod_damage? integer
---@field mod_degradation? integer
---@field set_variables? table<string, string|number|boolean>
---@field multiply_variables? table<string, number>
---@field proficiency_time_factors? table<string, number>
---@field flag_time_factors? table<string, number>
---@field requirements? (StaticFaultFixRequirementRef|StaticFaultFixInlineRequirement)[]

---Define a repair at its position during ordered data loading.
---@param options StaticFaultFixOptions
function CcbPlatformContent.define_fault_fix(options) end

---@class StaticVehicleGroupEntry
---@field id string Vehicle prototype ID.
---@field weight integer Relative spawn weight.

---@class StaticVehicleGroupOptions
---@field id string
---@field vehicles StaticVehicleGroupEntry[]

---Append weighted vehicle entries in file order during ordered data loading.
---@param options StaticVehicleGroupOptions
function CcbPlatformContent.define_vehicle_group(options) end

---@alias WidgetReading "activity_level"|"bmi_permil"|"body_temp"|"body_temp_delta"|"bodypart_health"|"fine_detail_vision_mod"|"health"|"instant_thirst"|"mana_max"|"moon_phase"|"pain"|"power_max"|"power_percentage"|"sleepiness"|"bodypart_effect_intensity"|"effect_intensity"|"item_radiation"|"spell_level"|"vitamin"|"character_variable"|"global_variable"
---@alias WidgetState "controlling_vehicle"|"has_bionics"|"oxygen_not_full"|"movement_mode"|"safe_mode_trigger"|"terrain_type"|"visible_monsters"|"wielded_flag"|"worn_flag"
---@class StaticWidgetConditions
---@field compare fun(reading:WidgetReading, operator:"=="|"!="|">"|">="|"<"|"<=", threshold:number, argument?:string):StaticDialoguePredicate Item radiation takes a flag, vitamins, spells and effects take an ID, and variables take a key. Body-part readings use the displayed body part.
---@field test fun(state:WidgetState, argument?:string):StaticDialoguePredicate Direction, movement, equipment and terrain checks take their direction, ID or flag.

---@class StaticWidgetClause
---@field when? StaticDialoguePredicate|string Native predicate or registered widget condition callback.
---@field id? string
---@field text? string|LocalizedText
---@field symbol? string
---@field color? string
---@field value? integer
---@field parse_tags? boolean
---@field widgets? string|string[]

---@class StaticWidgetChildren
---@field widgets? string|string[] Child widget IDs to append or remove.

---@class StaticWidgetOptions
---@field id string
---@field copy_from? string
---@field style? string
---@field arrange? string
---@field symbols? string
---@field fill? string
---@field body_graph? string
---@field direction? string
---@field text_align? string
---@field label_align? string
---@field separator? string
---@field variable? string Built-in widget variable.
---@field custom_handler? string Registered handler returning value, minimum, maximum and optional normal_minimum/normal_maximum. Use INT_MIN and INT_MAX together for a range without a normal band.
---@field bodypart? string
---@field bodyparts? string[]
---@field width? integer
---@field height? integer
---@field padding? integer
---@field pad_labels? boolean
---@field flags? string[]
---@field colors? string[]
---@field breaks? integer[] Thresholds between adjacent colors.
---@field widgets? string|string[]
---@field label? string|LocalizedText
---@field text? string|LocalizedText
---@field description? string|LocalizedText Native source description.
---@field clauses? StaticWidgetClause[]
---@field default_clause? StaticWidgetClause
---@field extend? StaticWidgetChildren
---@field delete? StaticWidgetChildren

---Define a widget with display variables and conditional clauses in ordered data.
---@param options StaticWidgetOptions
function CcbPlatformContent.define_widget(options) end

---@class StaticHarvestDrop
---@field output string
---@field category? string
---@field base_quantity? [number, number]
---@field skill_quantity? [number, number]
---@field maximum? integer
---@field mass_ratio? number
---@field flags? string[]
---@field faults? string[]

---@class StaticHarvestChanges
---@field drops StaticHarvestDrop[]

---@class StaticHarvestOptions
---@field id string
---@field copy_from? string
---@field leftovers? string
---@field butchery_requirements? string
---@field message? string|LocalizedText
---@field drops? StaticHarvestDrop[]
---@field extend? StaticHarvestChanges
---@field delete? StaticHarvestChanges

---Define or extend a harvest list in ordered data.
---@param options StaticHarvestOptions
function CcbPlatformContent.define_harvest(options) end

---@alias StaticConstructionRequirement [string, integer]|[string, integer, string]|[string, integer, string, string]

---@class StaticConstructionQuality
---@field id string
---@field level? integer
---@field amount? integer

---@class StaticConstructionByproduct
---@field item? string
---@field group? string
---@field count? integer|[integer, integer]
---@field charges? integer|[integer, integer]

---@class StaticConstructionPreFlag
---@field flag string
---@field force_terrain boolean

---@class StaticConstructionOptions
---@field id string
---@field group string
---@field duration? string Native time duration, including a unit.
---@field category? string
---@field skill? string
---@field difficulty? integer
---@field required_skills? [string, integer][]
---@field post_terrain? string
---@field activity_level? string
---@field turn_action? string Built-in action applied during construction.
---@field explain_failure? string Built-in placement failure explanation.
---@field on_display? boolean
---@field dark_craftable? boolean
---@field vehicle_start? boolean
---@field strict? boolean
---@field post_flags? string[]
---@field pre_terrain? string|string[]
---@field pre_checks? string|string[] Built-in placement conditions.
---@field completion_actions? string|string[] Built-in actions applied on completion.
---@field pre_note? string|LocalizedText
---@field pre_flags? string|string[]|StaticConstructionPreFlag
---@field using_requirements? string|StaticConstructionRequirement[]
---@field byproducts? string|StaticConstructionByproduct[]
---@field components? StaticConstructionRequirement[][] Alternative component choices for each requirement.
---@field tools? (string|StaticConstructionRequirement)[][] Alternative tool choices for each requirement.
---@field qualities? (StaticConstructionQuality|StaticConstructionQuality[])[]

---Define a construction and its inline requirements in ordered data.
---@param options StaticConstructionOptions
function CcbPlatformContent.define_construction(options) end

---@class StaticTileDrop
---@field item? string
---@field group? string
---@field contents_group? string
---@field variant? string
---@field chance? integer
---@field count? integer|[integer, integer]
---@field charges? integer|[integer, integer]
---@field damage? integer|[integer, integer]
---@field distribution? StaticTileDrop[]
---@field collection? StaticTileDrop[]

---@class StaticFieldImmunityResistance
---@field part string
---@field minimum integer

---@class StaticFieldImmunityWornFlag
---@field part string
---@field flag string

---@class StaticFieldImmunity
---@field flags? string[]
---@field resistances? StaticFieldImmunityResistance[]
---@field worn_flags? StaticFieldImmunityWornFlag[]
---@field any_worn_flags? StaticFieldImmunityWornFlag[]

---@class StaticFieldContactEffect
---@field effect string
---@field body_part? string
---@field message_type? string
---@field intensity? integer
---@field chance_in_vehicle? integer
---@field chance_inside_vehicle? integer
---@field chance_outside_vehicle? integer
---@field environmental? boolean
---@field immune_in_vehicle? boolean
---@field immune_inside_vehicle? boolean
---@field immune_outside_vehicle? boolean
---@field min_duration? integer|string
---@field max_duration? integer|string
---@field message? string|LocalizedText
---@field npc_message? string|LocalizedText
---@field immunity? StaticFieldImmunity

---@class StaticFieldLevel
---@field symbol? string
---@field color? string
---@field monster_spawn_group? string
---@field move_cost? integer
---@field extra_radiation_min? integer
---@field extra_radiation_max? integer
---@field radiation_hurt_damage_min? integer
---@field radiation_hurt_damage_max? integer
---@field intensity_upgrade_chance? integer
---@field monster_spawn_chance? integer
---@field monster_spawn_count? integer
---@field monster_spawn_radius? integer
---@field concentration? integer
---@field convection_temperature_mod? integer
---@field scent_neutralization? integer
---@field light_emitted? number
---@field light_override? number
---@field translucency? number
---@field transparent? boolean
---@field dangerous? boolean
---@field intensity_upgrade_duration? integer|string
---@field name? string|LocalizedText
---@field radiation_hurt_message? string|LocalizedText
---@field light_color? [integer, integer, integer] RGB components.
---@field effects? StaticFieldContactEffect[] Omit to inherit the previous level. An empty list clears effects.

---@class StaticFieldComplaint
---@field issue? string
---@field chance? integer
---@field duration? integer|string
---@field speech? string|LocalizedText

---@class StaticFieldFireReaction
---@field degrade_at? integer
---@field clear_at? integer
---@field interval? integer|string

---@class StaticFieldBash: StaticTileBash
---@field success_message? string|LocalizedText

---@class StaticFieldTypeOptions
---@field copy_from? string
---@field looks_like? string
---@field phase? string
---@field description_affix? string
---@field wandering_field? string
---@field legacy_enum_id? integer
---@field decay_amount_factor? integer
---@field percent_spread? integer
---@field apply_slime_factor? integer
---@field priority? integer
---@field splattering? boolean
---@field dirty_transparency_cache? boolean
---@field has_fire? boolean
---@field has_acid? boolean
---@field has_elec? boolean
---@field has_fume? boolean
---@field moppable? boolean
---@field linear_half_life? boolean
---@field indestructible? boolean
---@field accelerated_decay? boolean
---@field display_items? boolean
---@field display_field? boolean
---@field legacy_make_rubble? boolean
---@field mopsafe? boolean
---@field decrease_intensity_on_contact? boolean
---@field half_life? integer|string
---@field underwater_age_speedup? integer|string
---@field outdoor_age_speedup? integer|string
---@field gas_absorption_factor? integer|string
---@field immune_monsters? string[]
---@field blocked_monsters? string[]
---@field id string
---@field levels? StaticFieldLevel[]
---@field immunity? StaticFieldImmunity
---@field complaint? StaticFieldComplaint
---@field fire_reaction? StaticFieldFireReaction
---@field bash? StaticFieldBash

---Define a field at its position during ordered data loading.
---@param options StaticFieldTypeOptions
function CcbPlatformContent.define_field_type(options) end

---@class StaticTileBash
---@field minimum_strength? integer
---@field maximum_strength? integer
---@field minimum_strength_blocked? integer
---@field maximum_strength_blocked? integer
---@field minimum_strength_supported? integer
---@field maximum_strength_supported? integer
---@field explosive? integer
---@field volume? integer
---@field failure_volume? integer
---@field collapse_radius? integer
---@field destroy_only? boolean
---@field bash_below? boolean
---@field profile? string
---@field terrain? string
---@field terrain_from_above? string
---@field furniture? string
---@field sound? string|LocalizedText
---@field failure_sound? string|LocalizedText
---@field hit_field? [string, integer]
---@field destroyed_field? [string, integer]
---@field tent_centers? string[]
---@field drops? string|StaticTileDrop[] Named item group or ordered drop entries.

---@class StaticTilePractice
---@field id string
---@field minimum? integer
---@field maximum? integer
---@field multiplier? number

---@class StaticTileDeconstruct
---@field terrain? string
---@field furniture? string
---@field deconstruct_above? boolean
---@field drops? string|StaticTileDrop[] Named item group or ordered drop entries.
---@field practice? StaticTilePractice

---@class StaticTileShoot
---@field chance_to_hit? integer
---@field reduce_damage [integer, integer]
---@field reduce_damage_laser [integer, integer]
---@field destroy_damage [integer, integer]
---@field no_laser_destroy? boolean

---@class StaticTileLiquid
---@field item string
---@field dries_to? string
---@field minimum_temperature? number
---@field count? integer|[integer, integer]

---@class StaticTileSeasonalHarvest
---@field harvest string
---@field seasons string|string[]

---@class StaticTilePry
---@field difficulty? integer
---@field prying_level? integer
---@field prying_nails? boolean
---@field noisy? boolean
---@field alarm? boolean
---@field breakable? boolean
---@field failure? string|LocalizedText

---@class StaticTileToolDrop
---@field item string
---@field count? integer|[integer, integer]

---@class StaticTilePlant
---@field transform? string
---@field base? string
---@field growth_multiplier? number
---@field harvest_multiplier? number
---@field water_consumption_multiplier? number
---@field max_water_storage? integer
---@field soil_source? 'inherit'|'terrain'|'substrate'

---@class StaticTileWorkbench
---@field multiplier? number
---@field mass? string|integer
---@field volume? string|integer

---@class StaticTileGrowth
---@field transform? string
---@field growth_time string
---@field growth_multiplier? number
---@field fertilize_seasons? string|string[]

---@class StaticTileCropClimate
---@field base_c number
---@field optimum_c number
---@field min_c number
---@field max_c number
---@field degree_days number
---@field water_mm number
---@field water_peak? number
---@field growing_days integer
---@field vernalization_days? integer
---@field root_zone_water_mm? number
---@field harvest_yield_g_per_m2? number
---@field photoperiod_sensitivity? number

---@class StaticTileFruitClimate
---@field harvest string
---@field growth StaticTileCropClimate
---@field bearing_days integer

---@class StaticTileExtends
---@field flags? string[]
---@field connect_groups? string|string[]
---@field connects_to? string|string[]
---@field rotates_to? string|string[]

---@class StaticTileAppliance
---@field item string
---@field furniture? string
---@field terrain? string

---@class StaticTileCardReader
---@field flags string[]
---@field consume_card? boolean
---@field allow_hacking? boolean
---@field despawn_monsters? boolean
---@field query? boolean
---@field radius? integer
---@field omt_allowed_radius? integer
---@field mapgen_id? string
---@field query_message? string|LocalizedText
---@field success_message string|LocalizedText
---@field redundant_message string|LocalizedText
---@field terrain_changes? table<string, string>
---@field furniture_changes? table<string, string>

---@class CcbTileExamineContext
---@field target_kind "terrain"|"furniture"
---@field target_id string
---@field terrain_id string
---@field furniture_id string
---@field character GameHandle
---@field position {coordinate_space:"abs_ms",x:integer,y:integer,z:integer} Absolute map-square position being examined.

---@class StaticTrapDrop
---@field item string
---@field quantity? integer
---@field charges? integer

---@class StaticTrapVehicleItem
---@field id string
---@field chance? number

---@class StaticTrapVehicle
---@field explosion? boolean
---@field falling? boolean
---@field remove_trap? boolean
---@field set_trap? string
---@field chance? integer
---@field damage? integer
---@field shrapnel? integer
---@field sound_volume? integer
---@field sound? string|LocalizedText
---@field sound_type? string
---@field sound_variant? string
---@field spawn_items? (string|StaticTrapVehicleItem)[]

---@class StaticTrapOptions
---@field id string
---@field copy_from? string Native trap supplying inherited fields.
---@field name? string|LocalizedText
---@field color? string
---@field symbol? string
---@field action? string Native action used if a trigger handler returns true.
---@field map_regen? string Native mapgen update ID.
---@field visibility? integer
---@field avoidance? integer
---@field difficulty? integer
---@field comfort? integer
---@field floor_bedding_warmth? integer Legacy body-part warmth units.
---@field funnel_radius_mm? integer
---@field trigger_weight? string|integer Native mass threshold.
---@field avatar_message? string|LocalizedText
---@field npc_message? string|LocalizedText
---@field memorial_male? string|LocalizedText
---@field memorial_female? string|LocalizedText
---@field drops? (string|StaticTrapDrop)[]
---@field vehicle? StaticTrapVehicle
---@field trap_radius? integer
---@field always_invisible? boolean
---@field benign? boolean
---@field flags? string[]
---@field extend_flags? string[] Flags to add to inherited flags.
---@field trigger_handler? string Handler in the owning runtime, receiving CcbTrapTriggerContext.

---Define a trap at its ordered position during native content loading.
---@param options StaticTrapOptions
function CcbPlatformContent.define_trap(options) end

---Define an item action name at its ordered position during native content loading.
---@param options ItemActionDefinitionOptions
function CcbPlatformContent.define_item_action(options) end

---@class StaticProficiencyCategoryOptions
---@field id string
---@field name string|LocalizedText
---@field description string|LocalizedText

---Define a proficiency category at its ordered position during native content loading.
---@param options StaticProficiencyCategoryOptions
function CcbPlatformContent.define_proficiency_category(options) end

---@class StaticProficiencyBonus
---@field attribute "strength"|"dexterity"|"intelligence"|"perception"|"stamina"
---@field value number

---@class StaticProficiencyOptions: StaticProficiencyCategoryOptions
---@field category string
---@field can_learn boolean
---@field ignore_focus? boolean
---@field teachable? boolean
---@field time_to_learn? string Training duration with its unit, such as "30 m".
---@field time_multiplier? number
---@field skill_penalty? number
---@field weakpoint_bonus? number
---@field weakpoint_penalty? number
---@field requires? string[]
---@field bonuses? table<string, StaticProficiencyBonus[]>

---Define a proficiency at its ordered position during native content loading.
---@param options StaticProficiencyOptions
function CcbPlatformContent.define_proficiency(options) end

---@class StaticStartLocationTarget
---@field overmap_terrain string
---@field match? "exact"|"type"|"subtype"|"prefix"|"contains"
---@field parameters? table<string, string>

---@class StaticStartLocationOptions
---@field id string
---@field name? string|LocalizedText
---@field copy_from? string
---@field targets? (string|StaticStartLocationTarget)[]
---@field city_size? [integer, integer]
---@field city_distance? [integer, integer]
---@field z_levels? [integer, integer]
---@field flags? string[]
---@field extend_flags? string[]
---@field extend_targets? (string|StaticStartLocationTarget)[]

---Define a start location at its ordered position during native content loading.
---@param options StaticStartLocationOptions
function CcbPlatformContent.define_start_location(options) end

---@class StaticProfessionText
---@field male string
---@field female string

---@class StaticSpawnEntry
---@field item? string
---@field group? string
---@field variant? string
---@field probability? integer
---@field count? integer|[integer, integer]
---@field charges? integer|[integer, integer]
---@field damage? integer|[integer, integer]
---@field ammo_item? string
---@field container_item? string
---@field contents_items? string|string[]
---@field contents_groups? string|string[]
---@field entry_wrapper? string
---@field custom_flags? string[]

---@class StaticProfessionLegacyItem
---@field item string
---@field snippet string

---@class StaticProfessionLoadout
---@field legacy? (string|StaticProfessionLegacyItem)[] Legacy item IDs and snippet pairs. Exclusive with the other fields.
---@field entries? (string|StaticSpawnEntry)[]
---@field items? (string|StaticSpawnEntry)[] Item-only entries.
---@field ammo_chance? integer
---@field magazine_chance? integer

---@class StaticProfessionItems
---@field both? StaticProfessionLoadout
---@field male? StaticProfessionLoadout
---@field female? StaticProfessionLoadout

---@class StaticProfessionSkill
---@field id string
---@field level integer

---@class StaticProfessionAddiction
---@field id string
---@field intensity integer

---@class StaticProfessionPet
---@field monster string
---@field count integer

---@class StaticProfessionSpell
---@field id string
---@field level integer

---@class StaticProfessionOptions
---@field id string
---@field copy_from? string
---@field name? string|StaticProfessionText Uses the native gender-specific translation contexts.
---@field description? string|StaticProfessionText Uses the native gender-specific translation contexts.
---@field points? integer
---@field subtype? string
---@field npc_background? string
---@field allow_npc? boolean
---@field age_lower? integer
---@field age_upper? integer
---@field starting_cash? integer
---@field vehicle? string
---@field pets? StaticProfessionPet[]
---@field spells? StaticProfessionSpell[]
---@field items? StaticProfessionItems
---@field no_bonus? string
---@field requirements? string|string[]
---@field hard_requirement? boolean
---@field skills? StaticProfessionSkill[]
---@field extend_skills? StaticProfessionSkill[]
---@field addictions? StaticProfessionAddiction[]
---@field bionics? string[]
---@field proficiencies? string[]
---@field recipes? string[]
---@field traits? string[]
---@field forbidden_traits? string[]
---@field flags? string[]
---@field hobbies? string[]
---@field hobbies_whitelist? boolean
---@field martial_arts? string[]
---@field martial_art_choices? string[]
---@field martial_art_choice_count? integer
---@field missions? string[]

---Define a profession or hobby at its ordered position during native content loading.
---@param options StaticProfessionOptions
function CcbPlatformContent.define_profession(options) end

---@class StaticMissionTarget
---@field terrain? string Overmap terrain ID to locate.
---@field special? string
---@field match? string Native overmap terrain match type.
---@field replace_terrain? string
---@field reveal_radius? integer
---@field min_distance? integer
---@field search_range? integer
---@field z? integer
---@field random? boolean
---@field must_see? boolean
---@field cant_see? boolean
---@field global_position? string Global coordinate variable supplying the target position.

---@class StaticMissionMapUpdate
---@field terrain? string Reveal a terrain near the mission target (or owner if no target) and update that terrain.
---@field id? string Named mapgen update, in place of an inline layout.
---@field layout? StaticOvermapMapgenLayout Inline mapgen update using the active mission.

---@class StaticMissionItemReward
---@field preview? boolean Show this item in the native mission reward list. Defaults to true.
---@field item? string Item type to deliver, in place of group.
---@field group? string Spawn one native loot group, in place of item.
---@field count? integer Item count or charges, default one.
---@field container? string Optional container for an item reward.

---@class StaticMissionHandlerStep
---@field handler string Registered mission callback.

---@class StaticMissionPhase
---@field actions? (StaticDialogueNativeAction|StaticDialogueAction|StaticMissionItemReward|StaticMissionHandlerStep)[] Execute participant operations, callbacks and item grants in order. Supply either actions or native_actions.
---@field native_actions? StaticDialogueNativeAction[] Run built-in conversation operations on the original mission participants after before_rewards and before item delivery.
---@field before_rewards? string|string[] Registered mission callbacks invoked in order before item delivery.
---@field item_rewards? StaticMissionItemReward[] Grant in order before the phase callback. Use native item delivery, giver popups, and mission reward previews.
---@field map_updates? StaticMissionMapUpdate[] Apply in order after the handler and target assignment.
---@field handler? string|string[] Registered mission callbacks, invoked in order before target assignment. Each step rechecks the mission and its participants.
---@field target? StaticMissionTarget Exclusive with reveal_terrain.
---@field reveal_terrain? string|string[] Native reveal operation. A list chooses a terrain at random.

---@class StaticMissionOptions
---@field id? string
---@field abstract? string
---@field copy_from? string
---@field name? string|LocalizedText
---@field description? string|LocalizedText
---@field dialogue? table<'describe'|'offer'|'accepted'|'rejected'|'advice'|'inquire'|'success'|'success_lie'|'failure', string|LocalizedText>
---@field difficulty? integer
---@field value? integer
---@field goal? string Native mission goal enum.
---@field complete_when? string Registered predicate for MGOAL_CONDITION. Receives the speaker and interlocutor of the native goal check.
---@field origins? string[] Native mission origin enums.
---@field urgent? boolean
---@field generic_rewards? boolean
---@field invisible_on_complete? boolean
---@field item? string
---@field item_group? string
---@field item_count? integer
---@field required_container? string
---@field remove_container? boolean
---@field empty_container? string
---@field monster_type? string
---@field monster_species? string
---@field monster_kill_goal? integer
---@field destination? string
---@field followup? string
---@field deadline? string|string[] Fixed duration or a minimum/maximum duration pair.
---@field place? 'always'|'never'|'near_town'
---@field start? StaticMissionPhase|string Named native mission function, or Lua phase rules.
---@field finish? StaticMissionPhase|string
---@field failure? StaticMissionPhase|string

---Load a mission type at its position in native content order.
---@param options StaticMissionOptions
function CcbPlatformContent.define_mission(options) end

---@class StaticScenarioDate
---@field hour? integer
---@field day? integer
---@field season? 'spring'|'summer'|'autumn'|'winter'
---@field year? integer

---@class StaticScenarioLists
---@field professions? string[]
---@field hobbies? string[]
---@field traits? string[]
---@field forced_traits? string[]
---@field forbidden_traits? string[]
---@field locations? string[]
---@field flags? string[]
---@field missions? string[]

---@class StaticScenarioOptions: StaticScenarioLists
---@field id? string Stable scenario ID.
---@field abstract? string Abstract ID in place of id.
---@field copy_from? string Scenario to inherit, including Mod overrides of the same ID.
---@field name? string Native gender-specific scenario name contexts.
---@field description? string Native gender-specific scenario description contexts.
---@field start_name? string Localized starting location label.
---@field points? integer
---@field blacklist_professions? boolean
---@field add_professions? boolean
---@field whitelist_hobbies? boolean
---@field requirement? string Achievement ID.
---@field hard_requirement? boolean
---@field reveal_locale? boolean
---@field initial_visibility? integer
---@field map_extra? string
---@field vehicle? string
---@field origin_offset? {x: integer, y: integer}
---@field start_of_cataclysm? StaticScenarioDate
---@field start_of_game? StaticScenarioDate
---@field surround_groups? {group: string, expected_points: number}[]
---@field extend? StaticScenarioLists
---@field delete? StaticScenarioLists

---Load a scenario at its original position among core or Mod definitions.
---@param options StaticScenarioOptions
function CcbPlatformContent.define_scenario(options) end

---@class StaticVehiclePartWork
---@field duration? string Work time with its unit.
---@field using_requirements? string|[string, integer][] Existing requirements with their multipliers.
---@field skills? [string, integer][]
---@field qualities? StaticConstructionQuality[]
---@field components? StaticConstructionRequirement[][]

---@class StaticVehiclePartRequirements
---@field install? StaticVehiclePartWork
---@field removal? StaticVehiclePartWork
---@field repair? StaticVehiclePartWork

---@class StaticVehiclePartControlMode
---@field proficiencies? string[]
---@field skills? [string, integer][]

---@class StaticVehiclePartControls
---@field air? StaticVehiclePartControlMode
---@field land? StaticVehiclePartControlMode

---@class StaticVehiclePartCollections
---@field categories? string[]
---@field flags? string[]
---@field allowed_tools? string[]

---@class StaticVehiclePartScale
---@field durability? number
---@field damage_modifier? number
---@field size? number
---@field epower? number

---@class StaticVehiclePartTool
---@field id string
---@field hotkey? string

---@class StaticVehiclePartWheelModifier
---@field flag string
---@field move_override integer
---@field move_penalty integer

---@class StaticVehiclePartTerrainTransform
---@field pre_flags? string[]
---@field post_terrain? string
---@field post_furniture? string

---@class StaticVehiclePartOptions: StaticVehiclePartCollections
---@field id? string Stable part id. Set either id or abstract.
---@field abstract? string Part template inherited by other definitions.
---@field copy_from? string
---@field name? string|LocalizedText
---@field description? string|LocalizedText
---@field item? string
---@field location? string
---@field remove_as? string
---@field looks_like? string
---@field color? string
---@field broken_color? string
---@field default_tint_color? string
---@field fuel_type? string
---@field default_ammo? string
---@field size? string
---@field folded_volume? string
---@field cargo_passable_size? string
---@field folding_time? string
---@field unfolding_time? string
---@field power? string
---@field epower? string
---@field energy_consumption? string
---@field durability? integer
---@field damage_modifier? integer
---@field bonus? integer
---@field comfort? integer
---@field floor_bedding_warmth? integer|string
---@field light_color? [integer, integer, integer]
---@field noise_factor? integer
---@field backfire_threshold? number
---@field backfire_frequency? integer
---@field damaged_power_factor? number
---@field m2c? integer
---@field muscle_power_factor? integer
---@field engine_exclusions? string[]
---@field fuel_options? string[]
---@field contact_area? integer
---@field rolling_resistance? number
---@field wheel_offroad_rating? number
---@field wheel_terrain_modifiers? StaticVehiclePartWheelModifier[] Evaluated in declaration order.
---@field propeller_diameter? integer
---@field rotor_diameter? integer
---@field balloon_height? number
---@field ladder_length? integer
---@field emissions? string[]
---@field exhaust? string[]
---@field folding_tools? string[]
---@field unfolding_tools? string[]
---@field pseudo_tools? StaticVehiclePartTool[]
---@field extend? StaticVehiclePartCollections
---@field delete? StaticVehiclePartCollections
---@field proportional? StaticVehiclePartScale
---@field variants? VehiclePartVariantOptions[]
---@field variant_bases? VehiclePartVariantOptions[]
---@field requirements? StaticVehiclePartRequirements
---@field control? StaticVehiclePartControls
---@field qualities? [string, integer][]
---@field workbench? StaticTileWorkbench
---@field transform_terrain? StaticVehiclePartTerrainTransform
---@field damage_reduction? table<string, number>
---@field breaks_into? string|StaticSpawnEntry[]
---@field hardness? integer
---@field sub_size? [integer, integer]
---@field max_flight_altitude_m? integer
---@field displacement_ml? integer
---@field rated_rpm? integer
---@field idle_rpm? integer
---@field redline_rpm? integer
---@field continuous_rpm? integer
---@field peak_torque_nm? integer
---@field peak_torque_rpm? integer
---@field altitude_compensation_m? integer
---@field fuel_model_turbine? boolean
---@field typical_fuel_economy? VehiclePartFuelEconomyOptions
---@field typical_acceleration? VehiclePartAccelerationReference
---@field transmission? VehiclePartTransmissionOptions
---@field tire? VehiclePartTireOptions
---@field shell? VehiclePartShellOptions

---Define a vehicle part at its ordered position during native content loading.
---@param options StaticVehiclePartOptions
function CcbPlatformContent.define_vehicle_part(options) end

---@class StaticVehicleReplacePart
---@field from string
---@field to string

---@class StaticVehiclePartPlacement
---@field part string Part ID, optionally suffixed with #variant.
---@field direction? number Part-relative orientation in degrees [0,360).
---@field ammo_chance? integer Percent chance of loading ammo.
---@field ammo_types? string|string[]
---@field ammo_quantity? [integer, integer]
---@field fuel? string
---@field tools? string|string[]

---@class StaticVehicleMount
---@field x integer
---@field y integer
---@field z? integer Deck level.
---@field parts (string|StaticVehiclePartPlacement)[] In installation order.

---@class StaticVehicleSpawnItem
---@field id string
---@field variant? string

---@class StaticVehicleItemSpawn
---@field x integer
---@field y integer
---@field z? integer Deck level.
---@field chance integer
---@field ammo_chance? integer
---@field magazine_chance? integer
---@field items? string|(string|StaticVehicleSpawnItem)[]
---@field item_groups? string|string[]

---@class StaticVehicleZone
---@field type string
---@field x integer
---@field y integer
---@field z? integer Deck level.
---@field name? string
---@field filter? string

---@class StaticVehicleOptions
---@field id? string Stable prototype ID. Set either id or abstract.
---@field abstract? string Prototype template inherited by other definitions.
---@field copy_from? string
---@field name? string|LocalizedText
---@field grid_scale? integer
---@field curb_mass? string
---@field drive_layout? "FWD"|"RWD"|"AWD"
---@field engine_orientation? "longitudinal"|"transverse"
---@field gear_selector? "floor"|"column"
---@field front_tire? string
---@field rear_tire? string
---@field blueprint? (string|string[])[] Layout reference for authors.
---@field color_palette? string
---@field mounts? StaticVehicleMount[]
---@field replace_parts? StaticVehicleReplacePart[]
---@field item_spawns? StaticVehicleItemSpawn[]
---@field zones? StaticVehicleZone[]

---Define a vehicle prototype at its ordered position during native content loading.
---@param options StaticVehicleOptions
function CcbPlatformContent.define_vehicle(options) end

---@class StaticNpcPersonality
---@field aggression integer
---@field bravery integer
---@field collector integer
---@field altruism integer

---@class StaticNpcOptions
---@field id string Stable NPC-template ID.
---@field unique_name? string|LocalizedText
---@field suffix? string|LocalizedText
---@field temporary_suffix? string
---@field gender? "male"|"female" Omitting it allows random generation.
---@field class string
---@field faction? string
---@field attitude integer Native attitude enum value.
---@field mission? string Native mission enum name.
---@field chat string
---@field friend_chat? string
---@field friend_guard_chat? string
---@field farewell? string|LocalizedText
---@field missions_offered? string|string[]
---@field age? integer
---@field height? integer
---@field strength? integer
---@field dexterity? integer
---@field intelligence? integer
---@field perception? integer
---@field personality? StaticNpcPersonality
---@field on_death? string Registered handler receiving CcbNpcDeathContext.

---@class CcbNpcDeathContext
---@field npc_template_id string
---@field npc GameHandle
---@field killer? GameHandle
---@field position {coordinate_space:"abs_ms",x:integer,y:integer,z:integer}
---@field prevent_death fun() Restore vital HP through the native NPC death-prevention path.
---@field cast_spell fun(spell:GameId) Cast a level-zero fake spell at the dying NPC's position. Pass a GameId<spell>.

---Define an NPC template at its ordered position during native content loading.
---@param options StaticNpcOptions
function CcbPlatformContent.define_npc(options) end

---@class StaticNpcDistribution
---@field constant? number
---@field one_in? number
---@field dice? [integer, integer] Dice count and sides.
---@field rng? [integer, integer] Inclusive random interval.
---@field sum? StaticNpcDistribution[]
---@field mul? StaticNpcDistribution[]

---@class StaticNpcSkill
---@field skill string|string[]
---@field level? StaticNpcDistribution Starting level. Exclusive with bonus.
---@field bonus? number|StaticNpcDistribution

---@class StaticNpcBionic
---@field id string|string[]
---@field chance integer

---@class StaticNpcShopGroup
---@field id string Existing item-group ID.
---@field trust? integer
---@field strict? boolean
---@field rigid? boolean
---@field refusal? string|LocalizedText
---@field condition_handler? string Registered predicate receiving CcbNpcShopConditionContext.

---@class StaticNpcPriceRule
---@field item? string
---@field group? string
---@field category? string
---@field markup? number
---@field premium? number
---@field fixed_adjustment? number
---@field price? integer
---@field condition_handler? string Registered predicate receiving CcbNpcShopConditionContext.

---@class CcbNpcShopConditionContext
---@field avatar GameHandle The world's avatar.
---@field customer GameHandle The actual trade counterparty. Restocking uses the avatar.
---@field shopkeeper GameHandle The NPC whose policy is being evaluated.
---@field item? GameHandle Candidate item for a price rule.
---@field owner_id string NPC class or faction ID.
---@field policy_kind "npc_class_shop_group"|"npc_class_price_rule"|"faction_price_rule"
---@field selector_kind "item"|"group"|"category"|"all"
---@field selector_id string

---@class StaticNpcClassOptions
---@field id string Stable NPC-class ID.
---@field copy_from? string
---@field name? string|LocalizedText
---@field job_description? string|LocalizedText
---@field common? boolean
---@field spawn_weight? number
---@field sells_belongings? boolean
---@field strength? number|StaticNpcDistribution
---@field dexterity? number|StaticNpcDistribution
---@field intelligence? number|StaticNpcDistribution
---@field perception? number|StaticNpcDistribution
---@field aggression? number|StaticNpcDistribution
---@field bravery? number|StaticNpcDistribution
---@field collector? number|StaticNpcDistribution
---@field altruism? number|StaticNpcDistribution
---@field worn? string
---@field carry? string
---@field weapon? string
---@field bye_message? string
---@field restock_interval? string Duration with a unit.
---@field work_hours? [integer, integer]
---@field consumption_rates? string
---@field blacklist? string
---@field whitelist? string
---@field proficiencies? string[]
---@field traits? string|(StaticTraitGroupEntry|[string, integer])[]
---@field skills? StaticNpcSkill[]
---@field spells? StaticProfessionSpell[]
---@field bionics? StaticNpcBionic[]
---@field shop_groups? string|StaticNpcShopGroup[]
---@field price_rules? StaticNpcPriceRule[]

---Define an NPC class at its ordered position during native content loading.
---@param options StaticNpcClassOptions
function CcbPlatformContent.define_npc_class(options) end

---@class StaticMapTileOptions
---@field id? string Stable identifier. Provide either id or abstract.
---@field abstract? string Abstract definition available for inheritance.
---@field copy_from? string Parent ID loaded through the native registry.
---@field looks_like? string
---@field curtain_transform? string
---@field base_item? string
---@field lockpick_result? string
---@field open? string
---@field close? string
---@field max_volume? string|integer
---@field symbol? string|string[] One symbol, or the native array of seasonal symbols.
---@field color? string|string[] Use either color or background_color.
---@field background_color? string|string[]
---@field connect_groups? string|string[]
---@field connects_to? string|string[]
---@field rotates_to? string|string[]
---@field name? string|LocalizedText
---@field description? string|LocalizedText
---@field lockpick_message? string|LocalizedText
---@field coverage? integer
---@field comfort? integer
---@field floor_bedding_warmth? integer
---@field light_emitted? integer
---@field flags? string[]
---@field emissions? string[]
---@field light_color? [integer, integer, integer]
---@field bash? StaticTileBash
---@field deconstruct? StaticTileDeconstruct
---@field shoot? StaticTileShoot
---@field liquid_source? StaticTileLiquid
---@field harvest_by_season? StaticTileSeasonalHarvest[]
---@field plant? StaticTilePlant
---@field boltcut? StaticTileToolAction
---@field hacksaw? StaticTileToolAction
---@field oxytorch? StaticTileToolAction
---@field prying? StaticTileToolAction
---@field extend? StaticTileExtends
---@field delete? StaticTileExtends
---@field builtin_examine? string|string[] Native examine action names in order.
---@field examine_handler? string Named handler in the owning runtime, receiving CcbTileExamineContext.
---@field appliance_conversion? StaticTileAppliance Convert the tile to an appliance.
---@field card_reader? StaticTileCardReader Apply the native card reader interaction.
---@field mortar? StaticTileMortar Apply the native indirect mortar examine interaction.

---@class StaticTileMortar
---@field ammo string[] Accepted ammunition type IDs.
---@field range integer Maximum mortar range in map squares.
---@field flight_time? string|integer Projectile flight duration.
---@field condition_fail_msg? string|LocalizedText Failure message shown when condition_handler returns false.
---@field condition_handler? string Named handler receiving { character = GameHandle } and returning boolean.
---@field aim_duration? string|integer Fallback aiming duration.
---@field aim_duration_handler? string Named handler receiving { character = GameHandle } and returning aiming turns.
---@field aim_deviation? number Fallback aiming deviation.
---@field aim_deviation_handler? string Named handler receiving { character = GameHandle } and returning deviation multiplier.

---@class StaticTerrainOptions : StaticMapTileOptions
---@field transforms_into? string
---@field roof? string
---@field trap? string
---@field phase_method? string
---@field move_cost? integer
---@field heat_radiation? integer
---@field phase_targets? string[]
---@field allowed_template_ids? string[]
---@field phase_temperatures? (number|string)[] Phase thresholds in degrees Celsius.
---@field growth? StaticTileGrowth
---@field fruit_climate? StaticTileFruitClimate

---@class StaticFurnitureOptions : StaticMapTileOptions
---@field move_cost_mod? integer
---@field required_strength? integer
---@field fall_damage_reduction? integer
---@field bonus_fire_warmth_feet? integer
---@field mass? string|integer
---@field keg_capacity? string|integer
---@field crafting_pseudo_item? string
---@field deployed_item? string
---@field surgery_skill_multiplier? number
---@field workbench? StaticTileWorkbench

---@class StaticTileToolAction
---@field duration? string
---@field result? string
---@field message? string|LocalizedText
---@field sound? string|LocalizedText
---@field byproducts? StaticTileToolDrop[]
---@field prying? StaticTilePry

---Define native terrain in ordered data.
---@param options StaticTerrainOptions
function CcbPlatformContent.define_terrain(options) end

---Define native furniture in ordered data.
---@param options StaticFurnitureOptions
function CcbPlatformContent.define_furniture(options) end

---@param options ItemDefinitionOptions
---@return ItemDefinition
function CcbPlatformContent.Item(options) end

---@class StaticItemMaterial
---@field id string Native material ID.
---@field portions? number Relative material contribution. The native item factory truncates each weight to an integer.

---@class StaticArmorMaterial
---@field id string Native material ID.
---@field coverage? integer Percentage covered by this material.
---@field thickness? number Material thickness in millimeters.
---@field ignore_sheet_thickness? boolean

---@class StaticItemArmorPortion
---@field covers? string[] Native body parts.
---@field covers_all? boolean Cover all body parts.
---@field covers_except? string[]
---@field subparts? string[]
---@field subparts_except? string[]
---@field layers? string[]
---@field encumbrance_modifiers? string[]
---@field encumbrance? integer|[integer, integer]
---@field coverage? integer
---@field melee_coverage? integer
---@field ranged_coverage? integer
---@field vitals_coverage? integer
---@field environmental_protection? integer
---@field filtered_protection? integer
---@field rigid_only? boolean
---@field thickness? number
---@field volume_encumbrance? number
---@field breathability? string
---@field materials? (string|StaticArmorMaterial)[]

---@class StaticItemArmor
---@field portions? StaticItemArmorPortion[] Ordered coverage and material layers.
---@field thickness? number Default material thickness.
---@field warmth? integer
---@field environmental_protection? integer
---@field filtered_protection? integer
---@field sided? boolean
---@field power_armor? boolean
---@field broken_item? string
---@field damage_verb? string|LocalizedText
---@field covers? string[]
---@field valid_mods? string[]

---@class StaticItemVitamin
---@field id string Native vitamin or allergen ID.
---@field amount integer|string Native vitamin units or a mass with a unit.

---@class StaticItemRotSpawn
---@field monster? string Native monster type to spawn.
---@field group? string Native monster group to spawn from.
---@field chance? integer
---@field amount? [integer, integer]

---@class StaticItemAddiction
---@field id string Native addiction type.
---@field potential integer Exposure strength for this addiction.

---@class StaticItemContamination
---@field disease string
---@field probability number

---@class StaticItemPocketActivityNoise
---@field volume? integer
---@field chance? integer

---@class StaticItemPocketSealedData
---@field spoil_multiplier? number

---@class StaticItemComestible
---@field kind? 'FOOD'|'DRINK'|'MED'|'INVALID' Omit to inherit the native type.
---@field tool? string
---@field cooks_like? string
---@field eats_like? string
---@field smoking_result? string
---@field cooked_item? string
---@field cooking_energy? string Energy with a native unit.
---@field addiction? string
---@field addictions? (string|StaticItemAddiction)[] Ordered addictions. String entries use addiction_potential. Mutually exclusive with addiction.
---@field servings? integer
---@field calories? integer
---@field fun? integer
---@field quench? integer
---@field healthy? integer
---@field stimulation? integer
---@field sensitivity? integer
---@field sleepiness? integer
---@field parasites? integer
---@field addiction_potential? integer
---@field monotony_penalty? integer
---@field freezing_point? number
---@field shelf_life? integer|string Duration with a native unit or a legacy turn count.
---@field pet_food? string[]
---@field vitamins? StaticItemVitamin[]
---@field contamination? StaticItemContamination[]
---@field rot_spawn? StaticItemRotSpawn
---@field on_consume? string Named handler registered by this Mod. Receives the consumer and item before the native consumption path decrements charges.

---@class StaticItemPocket
---@field kind? string Native pocket type.
---@field id? string Stable pocket identifier used by firing requirements.
---@field capacity? string Volume with a native unit.
---@field mass_limit? string Mass with a native unit.
---@field max_item_length? string
---@field min_item_length? string
---@field min_item_volume? string
---@field max_item_volume? string
---@field magazine_well? string
---@field default_magazine? string
---@field memory_capacity? string Electronic storage capacity with a native unit.
---@field name? string|LocalizedText
---@field description? string|LocalizedText
---@field moves? integer
---@field ripoff? integer
---@field extra_encumbrance? integer
---@field volume_encumbrance? number
---@field weight_multiplier? number
---@field volume_multiplier? number
---@field spoil_multiplier? number
---@field holster? boolean
---@field ablative? boolean
---@field transparent? boolean
---@field rigid? boolean
---@field watertight? boolean
---@field airtight? boolean
---@field inherits_flags? boolean
---@field fire_protection? boolean
---@field open_container? boolean
---@field forbidden? boolean
---@field activity_noise? StaticItemPocketActivityNoise
---@field sealed_data? StaticItemPocketSealedData
---@field allowed_flags? string[]
---@field allowed_items? string[]
---@field allowed_materials? string[]
---@field allowed_speedloaders? string[]
---@field ammunition? table<string, integer> Capacity by ammunition type.

---@class StaticItemBarrelDamage
---@field length string Barrel length with a native unit.
---@field amount number

---@class StaticItemDamageUnit
---@field type string Native damage type ID.
---@field amount? number
---@field penetration? number
---@field damage_multiplier? number
---@field armor_multiplier? number
---@field constant_damage_multiplier? number
---@field constant_armor_multiplier? number
---@field barrels? StaticItemBarrelDamage[]

---@alias StaticItemDamage StaticItemDamageUnit|StaticItemDamageUnit[]

---@class StaticItemBarrelDispersion
---@field length string Barrel length with a native unit.
---@field dispersion integer

---@class StaticItemAmmunition
---@field type? string Native ammunition type. Omit to inherit.
---@field casing? string Item left as a casing.
---@field drop? string Item dropped by the projectile.
---@field drop_chance? number
---@field drop_active? boolean
---@field range? integer
---@field dispersion? integer
---@field recoil? integer
---@field recovery_chance? integer
---@field count? integer Default ammunition charges.
---@field loudness? integer
---@field projectile_count? integer
---@field shot_spread? integer
---@field range_multiplier? number
---@field critical_multiplier? number
---@field show_stats? boolean
---@field effects? string[]
---@field damage? StaticItemDamage
---@field shot_damage? StaticItemDamage
---@field barrel_dispersion? StaticItemBarrelDispersion[]

---@class StaticItemMagazine
---@field ammunition? string[] Accepted ammunition types.
---@field default_ammo? string Default ammunition item ID.
---@field linkage? string Link item ID for belts.
---@field capacity? integer
---@field count? integer Initial ammunition count.
---@field reload_time? integer
---@field jam_multiplier? number

---@class StaticItemGunMode
---@field id? string Native firing-mode ID. Omit id and label when defining a fixed burst.
---@field label? string|LocalizedText Menu label.
---@field quantity? integer Shots or strikes per use. Provide both quantity and rpm for a fixed burst.
---@field rpm? integer Firing rate in rounds per minute.
---@field flags? string[]

---@class StaticItemGunModLocation
---@field id string|LocalizedText Native gun modification location.
---@field count integer Number of available slots there.

---@class StaticItemFiringRequirement
---@field pocket string Pocket ID that provides the resource.
---@field count integer Charges consumed from this pocket.

---@class StaticItemGun
---@field skill? string|LocalizedText Native skill ID. Localized text uses the gun_type_type context.
---@field ammunition? string[]
---@field range? integer
---@field damage? StaticItemDamage
---@field dispersion? integer
---@field sight_dispersion? integer
---@field recoil? integer
---@field handling? integer
---@field durability? integer
---@field loudness? integer
---@field clip_size? integer
---@field reload_time? integer
---@field reload_noise? string|LocalizedText
---@field reload_noise_volume? integer
---@field barrel_volume? string
---@field barrel_length? string
---@field built_in_mods? string[]
---@field default_mods? string[]
---@field energy_drain? string
---@field blackpowder_tolerance? integer
---@field min_cycle_recoil? integer
---@field effects? string[]
---@field ammo_per_shot? integer
---@field heat_per_shot? number
---@field cooling? number
---@field overheat_threshold? number
---@field jam_multiplier? number
---@field mod_locations? StaticItemGunModLocation[]
---@field modes? StaticItemGunMode[]
---@field injuries? table<string, integer>
---@field firing_requirements? table<string, StaticItemFiringRequirement[]>

---@class StaticItemAdditions
---@field flags? string[]
---@field pet_food? string[]
---@field materials? string[]
---@field techniques? string[]
---@field weapon_categories? string[]
---@field qualities? StaticItemQuality[]
---@field vitamins? StaticItemVitamin[]
---@field contamination? StaticItemContamination[]
---@field rot_spawn? StaticItemRotSpawn
---@field variants? ItemVariantDefinitionOptions[]
---@field mod_locations? StaticItemGunModLocation[]
---@field projectile_effects? string[]
---@field firing_effects? string[]

---@class StaticItemRemovals
---@field flags? string|string[]
---@field materials? string[]
---@field qualities? string[]|StaticItemQuality[]
---@field vitamins? StaticItemVitamin[]
---@field projectile_effects? string[]
---@field firing_effects? string[]

---@class StaticItemScales
---@field mass? number
---@field volume? number
---@field length? number
---@field price? number
---@field survival_price? number
---@field warmth? number
---@field calories? number
---@field healthy? number
---@field encumbrance? number
---@field fun? number
---@field quench? number
---@field parasites? number
---@field dispersion? number
---@field sight_dispersion? number
---@field recoil? number
---@field range? number
---@field shot_spread? number
---@field loudness? number
---@field count? number
---@field reload_time? number
---@field damage? StaticItemDamage
---@field shot_damage? StaticItemDamage
---@field ranged_damage? StaticItemDamage
---@field melee_damage? table<string, number>

---@class StaticItemOffsets
---@field mass? string
---@field volume? string
---@field warmth? integer
---@field fun? integer
---@field quench? integer
---@field price? string
---@field survival_price? string
---@field barrel_volume? string
---@field range? integer
---@field dispersion? integer
---@field recoil? integer
---@field accuracy? integer
---@field damage? StaticItemDamage
---@field ranged_damage? StaticItemDamage
---@field melee_damage? table<string,number>
---@field qualities? StaticItemQuality[]

---@class StaticItemInheritance
---@field add? StaticItemAdditions
---@field remove? StaticItemRemovals
---@field scale? StaticItemScales
---@field offset? StaticItemOffsets

---@class StaticItemFault
---@field fault? string Native fault ID. Supply one of fault and group.
---@field group? string Native fault group ID.
---@field weight? number Weight for a single fault.
---@field weight_multiplier? number Scale the members of a fault group.
---@field weight_override? integer Override weights in a fault group.
---@field weight_add? integer Adjust weights in a fault group.

---@class StaticItemQuality
---@field id string Native tool quality ID.
---@field level integer
---@field speed? number Crafting speed multiplier for this quality.

---@class StaticItemFermentation
---@field duration? string|integer Native duration or turns.
---@field products? (string|{item:string, count:integer?, variant:string?})[] Result item IDs or counted variants.

---@class StaticItemPetEquipment
---@field slots? string[] Equipment slots. Required for a new pet equipment definition.
---@field passive_effects? string[]
---@field install_qualities? StaticItemQuality[]
---@field mount_threshold_delta? integer
---@field melee_hit_multiplier? number
---@field melee_damage_multiplier? number
---@field fear_multiplier? number
---@field spook_multiplier? number
---@field mounted_move_cost_multiplier? number

---@class StaticItemMemoryCard
---@field data_chance? integer
---@field recipes_chance? integer
---@field recipes_amount? integer
---@field recipes_level_min? integer
---@field recipes_level_max? integer
---@field recipes_categories? string[]

---@class StaticItemSnippetEntry
---@field id string
---@field text string|LocalizedText

---@class StaticItemOptions
---@field id string Stable item ID or abstract template ID.
---@field abstract? boolean Register an inheritance template.
---@field copy_from? string Item or abstract template to inherit.
---@field name? string|LocalizedText
---@field description? string|LocalizedText
---@field symbol? string
---@field color? string
---@field category? string
---@field looks_like? string
---@field ascii_picture? string
---@field variant_kind? 'generic'|'gun'|'drug'
---@field phase? 'null'|'solid'|'liquid'|'gas'|'plasma'
---@field display_type? 'DEFAULT'|'BY_WEIGHT'|'BY_VOLUME'|'BY_LENGTH'
---@field default_container? string
---@field repair_like? string
---@field mass? string Mass with a native unit.
---@field volume? string Volume with a native unit.
---@field length? string Length with a native unit.
---@field price? string Currency with a native unit.
---@field survival_price? string Post-Cataclysm currency with a native unit.
---@field integral_mass? string Installed mass with a native unit.
---@field integral_volume? string Installed volume with a native unit.
---@field integral_length? string Installed length with a native unit.
---@field snippet_category? string|StaticItemSnippetEntry[]
---@field revert_to? string
---@field e_port? string
---@field ememory_size? string
---@field transfer_rate? string
---@field nanofab_template_group? string
---@field template_requirements? string
---@field trait_group? string
---@field e_ports_banned? string[]
---@field max_energy_shield_hp? integer
---@field solar_efficiency? number
---@field transform_into? StaticItemTransformation Countdown transformation.
---@field stackable? boolean
---@field expand_snippets? boolean
---@field sealed_container? boolean
---@field explode_in_fire? boolean
---@field stack_size? integer
---@field light? integer
---@field max_worn? integer
---@field min_strength? integer
---@field fertilizer_quality? number
---@field flags? string[]
---@field techniques? string[]
---@field repair_materials? string[]
---@field emissions? string[]
---@field weapon_categories? string[]
---@field materials? (string|StaticItemMaterial)[]
---@field replace_materials? table<string,string>
---@field melee_damage? table<string,number>
---@field thrown_damage? StaticItemDamage
---@field mounted_charge? StaticOrderedMountedCharge|false False removes an inherited profile.
---@field throwing_recovery_chance? integer
---@field accuracy? integer|ItemMeleeAccuracyOptions
---@field pockets? StaticItemPocket[]
---@field variants? ItemVariantDefinitionOptions[]
---@field conditional_names? ItemConditionalName[]
---@field faults? StaticItemFault[]
---@field qualities? StaticItemQuality[]
---@field charged_qualities? StaticItemQuality[]
---@field properties? table<string,string>
---@field variables? table<string,string|number|boolean>
---@field memory_card? StaticItemMemoryCard
---@field minimum_skills? StaticOrderedCountedId[]
---@field inheritance? StaticItemInheritance
---@field armor? StaticItemArmor
---@field comestible? StaticItemComestible
---@field ammunition? StaticItemAmmunition
---@field magazine? StaticItemMagazine
---@field gun? StaticItemGun
---@field gunmod? StaticOrderedGunmod
---@field toolmod? StaticOrderedAttachment
---@field artifact? StaticOrderedArtifact
---@field tool? StaticOrderedTool
---@field pet_armor? StaticOrderedPetArmor
---@field pet_equipment? StaticItemPetEquipment
---@field engine? {displacement:integer?}
---@field brewing? StaticItemFermentation
---@field composting? StaticItemFermentation
---@field seed? StaticOrderedSeed
---@field milling? StaticOrderedMilling
---@field bionic? StaticOrderedBionicItem
---@field wheel? StaticOrderedWheel
---@field subtype_order? string[] List all configured subtype fields in native loading order when using multiple subtypes.
---@field blast? StaticItemBlast Special explosion profile of the item itself.
---@field use_actions? StaticOrderedItemAction[]
---@field tick_actions? StaticOrderedItemAction[]
---@field countdown_action? StaticOrderedItemAction
---@field drop_action? StaticOrderedItemAction
---@field countdown_interval? string Duration with a native unit.

---Register an item in the Mod's ordered data load, preserving native inheritance and finalization.
---@param options StaticItemOptions
function CcbPlatformContent.define_item(options) end

---@alias StaticDialogueParticipant 'speaker'|'interlocutor'

---A native predicate usable in ordered dialogue definitions.
---@class StaticDialoguePredicate

---@class StaticDialogueVariable
---@field scope 'speaker'|'interlocutor'|'global'|'conversation'|'indirect'
---@field key string Existing variable key, including when it was set by older content.

---@class StaticDialogueStringVariable : StaticDialogueVariable
---@field fallback? string String used when the variable is missing, defaulting to an empty string.

---@class StaticDialogueLocalizedVariable : StaticDialogueVariable
---@field fallback? string|LocalizedText Text to translate when the variable is missing.

---@alias StaticDialogueStringValue string|StaticDialogueStringVariable

---@alias StaticDialogueActorState 'male'|'female'|'available'|'following'|'friendly'|'hostile'
---| 'offers_skill_training'|'offers_style_training'|'offers_spell_training'
---| 'mission_complete'|'mission_incomplete'|'mission_failed'|'has_activity'|'has_weapon'|'outside'|'is_avatar'|'is_npc'|'is_character'

---@class StaticDialoguePredicates
do
local StaticDialoguePredicates = {}

---Evaluate a registered runtime predicate handler receiving a read-only dialogue context.
---@param id string
---@return StaticDialoguePredicate
function StaticDialoguePredicates.handler(id) end

---Evaluate these predicates in order until one fails.
---@param conditions StaticDialoguePredicate[]
---@return StaticDialoguePredicate
function StaticDialoguePredicates.all(conditions) end

---Evaluate these predicates in order until one succeeds.
---@param conditions StaticDialoguePredicate[]
---@return StaticDialoguePredicate
function StaticDialoguePredicates.any(conditions) end

---@param condition StaticDialoguePredicate
---@return StaticDialoguePredicate
function StaticDialoguePredicates.negate(condition) end

---True when at least two evaluated strings match.
---@param values StaticDialogueStringValue[]
---@return StaticDialoguePredicate
function StaticDialoguePredicates.any_equal(values) end

---@param role StaticDialogueParticipant
---@param id StaticDialogueStringValue
---@return StaticDialoguePredicate
function StaticDialoguePredicates.has_trait(role, id) end

---@param role StaticDialogueParticipant
---@param ids StaticDialogueStringValue[]
---@return StaticDialoguePredicate
function StaticDialoguePredicates.has_any_trait(role, ids) end

---@param role StaticDialogueParticipant
---@param id StaticDialogueStringValue
---@return StaticDialoguePredicate
function StaticDialoguePredicates.has_flag(role, id) end

---@param role StaticDialogueParticipant
---@param id StaticDialogueStringValue
---@return StaticDialoguePredicate
function StaticDialoguePredicates.wears(role, id) end

---True when the participant has at least one item or one charge.
---@param role StaticDialogueParticipant
---@param id StaticDialogueStringValue
---@return StaticDialoguePredicate
function StaticDialoguePredicates.has_item(role, id) end

---Charges and amounts use the native inventory rules for charge-counted items.
---@param role StaticDialogueParticipant
---@param id StaticDialogueStringValue
---@param count? number
---@param charges? number
---@return StaticDialoguePredicate
function StaticDialoguePredicates.has_inventory(role, id, count, charges) end

---@param role StaticDialogueParticipant
---@param id StaticDialogueStringValue
---@param intensity? number Minimum intensity, if supplied.
---@param body_part? StaticDialogueStringValue Defaults to the body part supplied by the conversation, if any.
---@return StaticDialoguePredicate
function StaticDialoguePredicates.has_effect(role, id, intensity, body_part) end

---True when the speaker owns an active mission of this type.
---@param id StaticDialogueStringValue
---@return StaticDialoguePredicate
function StaticDialoguePredicates.has_mission(id) end

---@param role StaticDialogueParticipant
---@param state StaticDialogueActorState
---@return StaticDialoguePredicate
function StaticDialoguePredicates.actor_state(role, state) end

---@param state 'daylight'|'has_speaker'|'radio'|'has_reason'|'mission_offers_generic_rewards'
---@return StaticDialoguePredicate
function StaticDialoguePredicates.conversation_state(state) end

---@param role StaticDialogueParticipant
---@param attribute 'strength'|'dexterity'|'intelligence'|'perception'
---@param minimum number
---@return StaticDialoguePredicate
function StaticDialoguePredicates.minimum_attribute(role, attribute, minimum) end

---Compare the number of assigned missions in the current conversation.
---@param minimum integer
---@param maximum? integer
---@return StaticDialoguePredicate
function StaticDialoguePredicates.assigned_missions(minimum, maximum) end

---@param role StaticDialogueParticipant
---@param minimum integer
---@param maximum? integer
---@return StaticDialoguePredicate
function StaticDialoguePredicates.available_missions(role, minimum, maximum) end

---@class StaticDialogueGenderedLine
---@field gendered string
---@field participants StaticDialogueParticipant[]

---@class StaticDialogueRandomLine
---@field choices StaticDialogueLine[] Choose one with the native dialogue RNG.

---@class StaticDialogueJoinedLine
---@field joined StaticDialogueLine[] Concatenate each line in order.

---@class StaticDialogueConditionalLine
---@field when StaticDialoguePredicate
---@field yes? StaticDialogueLine
---@field no? StaticDialogueLine

---@class StaticDialogueSpecialLine
---@field special 'hint'|'consume_reason'|'list_faction_camp_sites'

---@class StaticDialogueHandlerLine
---@field handler string Registered handler id returning a dialogue string.

---@alias StaticDialogueLine string|LocalizedText|StaticDialogueGenderedLine|StaticDialogueRandomLine|StaticDialogueJoinedLine|StaticDialogueConditionalLine|StaticDialogueSpecialLine|StaticDialogueHandlerLine

---Record literal gendered dialogue text for native translation at display time.
---@param text string
---@param participants StaticDialogueParticipant[]
---@return StaticDialogueGenderedLine
function CcbPlatformContent.gendered_line(text, participants) end

---@alias StaticDialogueNativeAction
---| 'assign_mission'|'mission_success'|'mission_failure'|'clear_mission'|'mission_reward'
---| 'start_trade'|'assign_guard'|'stop_guard'|'npc_die'|'wake_up'|'reveal_stats'|'end_conversation'
---| 'insult_combat'|'give_equipment'|'give_aid'|'give_all_aid'|'bionic_install'|'bionic_remove'
---| 'follow'|'follow_only'|'deny_follow'|'deny_lead'|'deny_equipment'|'deny_train'|'deny_personal_info'
---| 'hostile'|'flee'|'leave'|'stop_following'|'goto_location'|'stranger_neutral'|'start_mugging'
---| 'player_leaving'|'drop_weapon'|'drop_stolen_item'|'remove_stolen_status'
---| 'player_weapon_away'|'player_weapon_drop'|'lead_to_safety'|'start_training'
---| 'start_training_npc'|'start_training_seminar'|'npc_rules_menu'|'clear_overrides'|'npc_thankful'|'nothing'
---| 'dismount'|'find_mount'|'morale_chat_activity'|'drop_items_in_place'|'start_camp'|'basecamp_mission'
---| 'return_to_camp_duties'|'repair_bionic_limbs'|'bionic_install_allies'|'bionic_remove_allies'
---| 'sort_loot'|'do_chop_plank'|'do_vehicle_deconstruct'|'do_vehicle_repair'
---| 'select_vehicle_part_service'|'quote_vehicle_full_repair'|'start_vehicle_full_repair'
---| 'do_chop_trees'|'do_fishing'|'do_construction'|'do_mining'|'do_mopping'
---| 'do_read'|'do_eread'|'do_read_repeatedly'|'do_study'|'do_craft'
---| 'do_butcher'|'do_farming'|'assign_camp'|'abandon_camp'
---| 'buy_cow'|'buy_chicken'|'buy_horse'|'lesser_give_aid'|'lesser_give_all_aid'
---| 'barber_beard'|'barber_hair'|'buy_haircut'|'buy_shave'
---| 'revert_activity'|'copy_npc_rules'|'set_npc_pickup'|'pick_style'
---| 'do_disassembly'|'distribute_food_auto'
---| 'u_bulk_trade_accept'|'npc_bulk_trade_accept'|'u_bulk_donate'|'npc_bulk_donate'
---| 'lightning'|'u_vomit'|'npc_vomit'|'u_marlossify'|'npc_marlossify'
---| 'u_die'|'u_cancel_activity'|'npc_cancel_activity'|'u_prevent_death'|'npc_prevent_death'
---| 'next_weather'|'npc_gets_item'|'npc_gets_item_to_use'
---| 'u_ranged_attack'|'npc_ranged_attack'
---| 'open_dialogue'|'take_control'|'take_control_menu'
---| 'u_make_radio_representative'|'npc_make_radio_representative'
---| 'u_wants_to_talk'|'npc_wants_to_talk'

---A native effect usable in an ordered dialogue definition.
---@class StaticDialogueAction

---@class StaticDialogueEffectOptions
---@field turns? integer Duration in turns. Required if the effect is temporary.
---@field permanent? boolean Apply a permanent effect.
---@field body_part? StaticDialogueStringValue Defaults to the whole body.
---@field force? boolean Apply despite ordinary immunity rules.
---@field intensity? number Defaults to the native initial intensity.

---@class StaticDialogueMissionResult
---@field success? boolean Conclude the mission.
---@field step? integer Advance the mission to this step. Supply either step or success.

---@class StaticDialogueActions
local StaticDialogueActions = {}

---Run a registered runtime handler receiving a writable dialogue context.
---@param id string
---@return StaticDialogueAction
function StaticDialogueActions.handler(id) end

---Run a named native mapgen update at the speaker's terrain or the nearest matching terrain.
---Uses the participants' selected mission and refreshes the affected map cache.
---@param id StaticDialogueStringValue
---@param terrain? StaticDialogueStringValue
---@return StaticDialogueAction
function StaticDialogueActions.update_map(id, terrain) end

---Write the current game turn as a number in the selected variable.
---@param target StaticDialogueVariable
---@return StaticDialogueAction
function StaticDialogueActions.record_time(target) end

---Show a translated popup to the player speaker, offer activity interruption, and log the message.
---@param message string|LocalizedText|StaticDialogueLocalizedVariable
---@param severity? string Native message type, default neutral.
---@return StaticDialogueAction
function StaticDialogueActions.notify_player(message, severity) end

---Open a topic for the avatar speaker. An empty topic uses the current interlocutor.
---@param topic StaticDialogueStringValue
---@return StaticDialogueAction
function StaticDialogueActions.open_conversation(topic) end

---Set an actor variable and emit the native variable-change event. An array selects a value at random.
---@param role StaticDialogueParticipant
---@param key string
---@param value string|string[]
---@return StaticDialogueAction
function StaticDialogueActions.set_actor_value(role, key, value) end

---Write the current turn as a string in the actor variable.
---@param role StaticDialogueParticipant
---@param key string
---@return StaticDialogueAction
function StaticDialogueActions.record_turn(role, key) end

---@param role StaticDialogueParticipant
---@param key string
---@return StaticDialogueAction
function StaticDialogueActions.clear_actor_value(role, key) end

---Choose a value, resolve it at the time of the action, and write to the target variable.
---@param target StaticDialogueVariable
---@param values StaticDialogueStringValue[]
---@param expand_tags? boolean
---@return StaticDialogueAction
function StaticDialogueActions.set_string(target, values, expand_tags) end

---@param target StaticDialogueVariable
---@param values (string|LocalizedText|StaticDialogueLocalizedVariable)[]
---@param expand_tags? boolean
---@return StaticDialogueAction
function StaticDialogueActions.set_translated_string(target, values, expand_tags) end

---Assign a new mission of the specified type to the speaker.
---@param id StaticDialogueStringValue
---@param deadline? number Absolute turn measured from turn zero. Zero uses the mission's own deadline.
---@return StaticDialogueAction
function StaticDialogueActions.assign_mission(id, deadline) end

---@param id StaticDialogueStringValue
---@return StaticDialogueAction
function StaticDialogueActions.offer_mission(id) end

---@param id StaticDialogueStringValue
---@param result StaticDialogueMissionResult
---@return StaticDialogueAction
function StaticDialogueActions.finish_mission(id, result) end

---Change the interlocutor's opening topic for later conversations.
---@param topic StaticDialogueStringValue
---@return StaticDialogueAction
function StaticDialogueActions.set_first_topic(topic) end

---@param amount number
---@return StaticDialogueAction
function StaticDialogueActions.adjust_faction_trust(amount) end

---@param role StaticDialogueParticipant
---@param id StaticDialogueStringValue
---@param options StaticDialogueEffectOptions
---@return StaticDialogueAction
function StaticDialogueActions.add_effect(role, id, options) end

---@param role StaticDialogueParticipant
---@param ids StaticDialogueStringValue[]
---@param body_part? StaticDialogueStringValue A specific part, bp_null (default), or ALL.
---@return StaticDialogueAction
function StaticDialogueActions.remove_effects(role, ids, body_part) end

---@param role StaticDialogueParticipant
---@param id StaticDialogueStringValue
---@param variant? StaticDialogueStringValue
---@return StaticDialogueAction
function StaticDialogueActions.replace_mutation(role, id, variant) end

---Remove all matching items from this participant's inventory.
---@param role StaticDialogueParticipant
---@param id StaticDialogueStringValue
---@return StaticDialogueAction
function StaticDialogueActions.remove_items(role, id) end

---@param rule StaticDialogueStringValue
---@param enabled boolean
---@return StaticDialogueAction
function StaticDialogueActions.set_ally_rule(rule, enabled) end

---@class StaticDialoguePetOptions
---@field cost? integer
---@field count? integer
---@field pacified? boolean
---@field name? string|LocalizedText|StaticDialogueLocalizedVariable

---@param id StaticDialogueStringValue
---@param options StaticDialoguePetOptions
---@return StaticDialogueAction
function StaticDialogueActions.purchase_pet(id, options) end

---Transfer items or charges from the speaker to the interlocutor, including ownership and feedback.
---@param id StaticDialogueStringValue
---@param count? integer Default one.
---@param debt? integer Add this amount to the interlocutor's debt on success.
---@return StaticDialogueAction
function StaticDialogueActions.transfer_items(id, count, debt) end

---Offer free equipment from the interlocutor up to a fixed or modifier-computed allowance.
---@param allowance integer|StaticDialogueTrialModifier[]
---@return StaticDialogueAction
function StaticDialogueActions.give_equipment(allowance) end

---Run an action or list of actions conditionally based on a dialogue predicate.
---@param when StaticDialoguePredicate
---@param then_actions StaticDialogueAction|StaticDialogueAction[]
---@param else_actions? StaticDialogueAction|StaticDialogueAction[]
---@return StaticDialogueAction
function StaticDialogueActions.conditional(when, then_actions, else_actions) end

---@class StaticDialogueOpinion
---@field trust? integer
---@field fear? integer
---@field value? integer
---@field anger? integer
---@field owed? integer
---@field sold? integer

---@class StaticDialogueOutcome
---@field next_topic? string Native topic id.
---@field native_actions? StaticDialogueNativeAction[] Built-in conversation operations in execution order.
---@field actions? (StaticDialogueNativeAction|StaticDialogueAction)[] Ordered actions. Supply either actions or native_actions.
---@field opinion? StaticDialogueOpinion
---@field mission_opinion? StaticDialogueOpinion

---@class StaticDialogueTrialModifier
---@field score string Native dialogue trial score id.
---@field scale integer

---@class StaticDialogueTrial
---@field kind? 'none'|'lie'|'persuade'|'intimidate'|'skill_check'|'condition'
---@field difficulty? integer Required for an active trial.
---@field skill? string Required for a skill check.
---@field when? StaticDialoguePredicate Required when kind is 'condition'.
---@field modifiers? StaticDialogueTrialModifier[]

---@class StaticDialogueReply : StaticDialogueOutcome
---@field when? StaticDialoguePredicate Determine whether the reply is available.
---@field show_when? StaticDialoguePredicate Show the reply even if the availability rule fails.
---@field text? string|LocalizedText
---@field text_when? StaticDialoguePredicate Condition determining whether `text` or `false_text` is shown.
---@field false_text? string|LocalizedText Alternate text displayed when `text_when` evaluates to false.
---@field trial? StaticDialogueTrial
---@field success? StaticDialogueOutcome
---@field failure? StaticDialogueOutcome
---@field switch? boolean
---@field default? boolean
---@field show_always? boolean
---@field show_reason? string
---@field failure_topic? string
---@field failure_explanation? string|LocalizedText

---@class StaticDialogueRepeatReply
---@field reply StaticDialogueReply
---@field items? string[] Match items in inventory.
---@field categories? string[] Match items by category.
---@field interlocutor_inventory? boolean Use the interlocutor's inventory.
---@field include_containers? boolean Compare category against a container's contents.

---@class StaticDialogueEntryRule
---@field when? StaticDialoguePredicate Checked after reply generation.
---@field once? string Persist a once-per-speaker marker under the primary topic id.
---@field actions? (StaticDialogueNativeAction|StaticDialogueAction)[] Executed in order when the rule applies.
---@field opinion? StaticDialogueOpinion
---@field mission_opinion? StaticDialogueOpinion

---@class StaticDialogueTopicOptions
---@field id string|string[] Topic id or aliases.
---@field line? StaticDialogueLine
---@field replies? StaticDialogueReply[]
---@field repeat_replies? StaticDialogueRepeatReply[]
---@field on_enter? StaticDialogueEntryRule[] Topic entry rules executed in registration order.
---@field insert_before_standard_exits? boolean
---@field replace_native_replies? boolean

---Contribute dialogue in native Mod data order, appending to existing topics with the same id.
---@param options StaticDialogueTopicOptions
function CcbPlatformContent.define_dialogue_topic(options) end

---@class StaticMutationLinks
---@field categories? string[]
---@field prerequisites? string[]
---@field secondary_prerequisites? string[]
---@field threshold_requirements? string[]
---@field cancels? string[]
---@field replacements? string[]
---@field additions? string[]
---@field flags? string[]
---@field active_flags? string[]
---@field inactive_flags? string[]
---@field types? string[]

---@class StaticMutationVariant
---@field id string
---@field name string|LocalizedText
---@field description string|LocalizedText
---@field weight? integer
---@field append_description? boolean

---@class StaticMutationAppearance
---@field id string
---@field tile_category string

---@class StaticMutationItemAction
---@field item? string Item ID.
---@field message? string|LocalizedText

---@class StaticMutationTransform
---@field target? string Mutation ID.
---@field message? string|LocalizedText
---@field active? boolean
---@field safe? boolean
---@field moves? integer

---@class StaticMutationAttack
---@field player_message string|LocalizedText
---@field npc_message string|LocalizedText
---@field body_part? string
---@field chance integer One-in-N chance.
---@field native_effect? boolean Use the attack already defined for this mutation in the engine.
---@field required_mutations? string[]
---@field blocker_mutations? string[]
---@field base_damage? StaticItemDamage
---@field strength_damage? StaticItemDamage

---@class StaticMutationArmor
---@field parts? string[]
---@field part_types? string[]
---@field resistances table<string, number> Resistances keyed by damage type.

---@class StaticMutationWetProtection
---@field part string
---@field ignored? integer
---@field neutral? integer
---@field good? integer

---@class StaticMutationSocialModifiers
---@field lie? integer
---@field persuade? integer
---@field intimidate? integer

---@class StaticMutationPersonality
---@field min_aggression? integer
---@field max_aggression? integer
---@field min_bravery? integer
---@field max_bravery? integer
---@field min_collector? integer
---@field max_collector? integer
---@field min_altruism? integer
---@field max_altruism? integer

---@class StaticMutationComfortCondition
---@field kind 'terrain'|'furniture'|'trap'|'field'|'vehicle'|'character'|'trait'
---@field id? string
---@field flag? string
---@field intensity? integer Minimum field intensity for a field condition.
---@field active? boolean Match only active mutations in a trait condition.
---@field invert? boolean

---@class StaticMutationComfortMessage
---@field text string|LocalizedText
---@field rating? string Native message rating.

---@class StaticMutationComfort
---@field conditions StaticMutationComfortCondition[]
---@field any_condition? boolean Match any condition instead of requiring all of them.
---@field comfort? string Native comfort level.
---@field add_human_comfort? boolean
---@field use_better_comfort? boolean
---@field add_sleep_aids? boolean
---@field try_message? StaticMutationComfortMessage
---@field hint_message? StaticMutationComfortMessage
---@field sleep_message? StaticMutationComfortMessage

---@class StaticMutationOptions : StaticMutationLinks
---@field id string Stable mutation or abstract template ID.
---@field abstract? boolean Register an inheritance template.
---@field copy_from? string Existing or deferred mutation or template.
---@field name? string|LocalizedText
---@field description? string|LocalizedText
---@field scent_type? string
---@field points? integer
---@field vitamin_cost? integer
---@field visibility? integer
---@field ugliness? integer
---@field cost? integer
---@field scent_intensity? integer
---@field starting_trait? boolean
---@field chargen_allow_npc? boolean
---@field random_start_allowed? boolean
---@field mixed_effect? boolean
---@field active? boolean
---@field starts_active? boolean
---@field destroys_gear? boolean
---@field allow_soft_gear? boolean
---@field consumes_calories? boolean
---@field consumes_water? boolean
---@field consumes_rest? boolean
---@field consumes_mana? boolean
---@field consumes_stamina? boolean
---@field valid? boolean
---@field purifiable? boolean
---@field threshold? boolean
---@field strict_threshold_requirements? boolean
---@field profession? boolean
---@field debug? boolean
---@field player_display? boolean
---@field vanity? boolean
---@field dummy? boolean
---@field activation_setup_only? boolean
---@field on_activate? string Mod handler receiving MutationActivationPayload after native activation costs. Set activation_setup_only=true to keep the mutation powered after it runs.
---@field on_deactivate? string Mod handler receiving MutationActivationPayload after native deactivation and enchantment updates.
---@field on_process? string Mod handler receiving MutationActivationPayload at the native processing interval for powered and passive mutations.
---@field initial_martial_arts? string[]
---@field threshold_substitutes? string[]
---@field ignored_by? string[]
---@field empathize_with? string[]
---@field no_empathize_with? string[]
---@field can_only_eat? string[]
---@field can_only_heal_with? string[]
---@field can_heal_with? string[]
---@field allowed_categories? string[]
---@field enchantments? string[] Registered enchantment IDs.
---@field bionic_exclusions? string[]
---@field restricts_gear? string[]
---@field remove_rigid? string[]
---@field allowed_item_flags? string[]
---@field integrated_armor? string[]
---@field body_temperature? integer[] Exactly two temperature deltas in legacy body part temperature units.
---@field add? StaticMutationLinks
---@field remove? StaticMutationLinks
---@field monster_cameras? table<string, integer> Vision range by monster ID.
---@field spells_learned? table<string, integer> Initial level by spell ID.
---@field craft_skill_bonuses? table<string, integer>
---@field body_light? table<string, number>
---@field species_anger? table<string, integer>
---@field social_modifiers? StaticMutationSocialModifiers
---@field personality? StaticMutationPersonality
---@field provided_qualities? table<string, integer>
---@field variants? StaticMutationVariant[]
---@field appearance? StaticMutationAppearance
---@field vitamin_intervals? table<string, integer> Interval in turns by vitamin ID.
---@field vitamin_absorption? table<string, table<string, number>> Multiplier by material ID and vitamin ID.
---@field armor? StaticMutationArmor[]
---@field wet_protection? StaticMutationWetProtection[]
---@field encumbrance? table<string, integer>
---@field covered_encumbrance? table<string, integer>
---@field encumbrance_multipliers? table<string, number>
---@field bionic_slots? table<string, integer>
---@field activation_message? string|LocalizedText
---@field cooldown? integer|string Turns or a duration with units.
---@field spawn_item? StaticMutationItemAction
---@field ranged_mutation? StaticMutationItemAction
---@field transform? StaticMutationTransform
---@field attacks? StaticMutationAttack[]
---@field comfort? StaticMutationComfort[]

---Register a mutation during ordered Mod data loading, preserving native inheritance.
---@param options StaticMutationOptions
function CcbPlatformContent.define_mutation(options) end

---@class StaticMonsterAttackReference
---@field reference string Registered monster attack to copy.
---@field cooldown number|integer[] Turns, or inclusive integer bounds sampled each time the native attack needs its cooldown.

---@class StaticMonsterGrabSettings
---@field strength? integer
---@field pull_chance? integer
---@field drag_distance? integer
---@field drag_deviation? integer
---@field break_distance? integer
---@field move_cost_multiplier? number
---@field pull_weight_ratio? number
---@field exclusive? boolean
---@field respect_seatbelts? boolean
---@field effect? string

---@class StaticMonsterGunAttack
---@field weapon? string Native item ID of the gun.
---@field ammo? string
---@field skills? {id:string,level:integer}[] Native skill levels of the simulated gunner.
---@field ranges? {minimum:integer,maximum:integer,mode?:string}[] Native engagement bands with optional firing mode.
---@field strength? integer
---@field dexterity? integer
---@field intelligence? integer
---@field perception? integer
---@field max_ammo? integer
---@field targeting_cost? integer
---@field targeting_timeout? integer
---@field targeting_extension? integer
---@field targeting_volume? integer
---@field lock_player? boolean
---@field lock_npc? boolean
---@field lock_monster? boolean
---@field laser_lock? boolean
---@field target_moving_vehicles? boolean
---@field require_sunlight? boolean
---@field description? string|LocalizedText
---@field failure_message? string|LocalizedText
---@field empty_sound? string|LocalizedText
---@field targeting_sound? string|LocalizedText

---@class StaticMonsterAttackOverride
---@field id? string Native attack ID. Required when configuring a registered attack with no kind.
---@field kind? 'leap'|'spell'|'melee'|'bite'|'scripted'|'gun'|'polymorph_special' Native attack actor type.
---@field gun? StaticMonsterGunAttack
---@field form? string Native monster ID for a polymorph attack.
---@field keep_speed? boolean
---@field keep_hp? boolean
---@field keep_anger? boolean
---@field action? string Named handler required for scripted attacks. Return true to consume the attack.
---@field cooldown? number|integer[] Turns, or inclusive integer bounds sampled at each native cooldown evaluation. Required for an inline actor without inherited defaults.
---@field move_cost? integer
---@field accuracy? integer
---@field range? integer Melee range.
---@field minimum_hit_size? integer
---@field maximum_hit_size? integer
---@field throw_strength? integer
---@field infection_chance? integer
---@field minimum_damage_multiplier? number
---@field maximum_damage_multiplier? number
---@field minimum_range? number Minimum leap distance.
---@field maximum_range? number Maximum leap distance.
---@field minimum_target_distance? number
---@field maximum_target_distance? number
---@field allow_no_target? boolean
---@field prefer_leap? boolean
---@field random_leap? boolean
---@field ignore_destination_terrain? boolean
---@field ignore_destination_danger? boolean
---@field no_adjacent? boolean
---@field dodgeable? boolean
---@field uncanny_dodgeable? boolean
---@field blockable? boolean
---@field effects_require_damage? boolean
---@field effects_require_organic? boolean
---@field spread_damage? boolean
---@field attack_upper? boolean
---@field grab? boolean
---@field grab_settings? StaticMonsterGrabSettings
---@field body_part_types? (string|{id:string,weight:integer})[] Weighted native body part types in authored order.
---@field when? string Named predicate receiving MonsterAttackPolicyPayload, evaluated at the actor's native condition check.
---@field on_hit? string Named melee or bite callback receiving MonsterAttackResultPayload after native hit resolution.
---@field attack_count? integer|integer[]
---@field damage? StaticItemDamage
---@field spell? StaticMonsterSpellCast
---@field message? string|LocalizedText
---@field casting_message? string|LocalizedText
---@field avatar_hit? string|LocalizedText
---@field avatar_miss? string|LocalizedText
---@field avatar_no_damage? string|LocalizedText
---@field npc_hit? string|LocalizedText
---@field npc_miss? string|LocalizedText
---@field npc_no_damage? string|LocalizedText
---@field avatar_thrown? string|LocalizedText
---@field npc_thrown? string|LocalizedText
---@field effects? StaticMonsterAttackEffect[]
---@field self_effects? StaticMonsterAttackEffect[]
---@field self_effects_always? StaticMonsterAttackEffect[]
---@field self_effects_on_hit? StaticMonsterAttackEffect[]
---@field self_effects_on_damage? StaticMonsterAttackEffect[]

---Register a monster attack in file order so later monster definitions can clone and override it.
---@param options StaticMonsterAttackOverride
function CcbPlatformContent.define_monster_attack(options) end

---@alias StaticMonsterAttack StaticMonsterAttackReference|StaticMonsterAttackOverride

---@class StaticMonsterMoveSkills
---@field climb? integer
---@field swim? integer
---@field dig? integer

---@class StaticMonsterWeakpointFamily
---@field proficiency string
---@field id? string Defaults to the proficiency ID.
---@field bonus? number
---@field penalty? number

---@class StaticMonsterTraits
---@field flags? string[]
---@field species? string[]
---@field categories? string[]
---@field families? (string|StaticMonsterWeakpointFamily)[]
---@field weakpoint_sets? string[]
---@field anger_triggers? string[]
---@field fear_triggers? string[]
---@field placate_triggers? string[]
---@field move_skills? StaticMonsterMoveSkills

---@class StaticMonsterAdditions : StaticMonsterTraits
---@field weakpoints? StaticMonsterWeakpoint[]
---@field attacks? StaticMonsterAttack[]
---@field armor? table<string, number>

---@class StaticMonsterRemovals : StaticMonsterTraits
---@field attacks? string[]
---@field weakpoints? string[]

---@class StaticMonsterStatChanges
---@field speed? number
---@field hp? number
---@field morale? number
---@field melee_dice? number
---@field melee_sides? number
---@field melee_skill? number
---@field dodge? number
---@field attack_cost? number
---@field vision_day? number
---@field vision_night? number
---@field aggression? number
---@field regenerates? number
---@field armor? table<string, number> Changes by damage type.
---@field melee_damage? StaticItemDamage

---@class StaticMonsterScaling : StaticMonsterStatChanges
---@field mass? number
---@field volume? number

---@class StaticMonsterInheritance
---@field add? StaticMonsterAdditions
---@field remove? StaticMonsterRemovals
---@field scale? StaticMonsterScaling
---@field offset? StaticMonsterStatChanges Integer changes for the core statistics; damage and armor can be fractional.

---@class StaticMonsterUpgrade
---@field half_life? integer
---@field grow_at_age? integer
---@field spawn_range? integer
---@field monster? string
---@field monster_group? string
---@field multiple_spawns? boolean
---@field despawn_when_null? boolean

---@class StaticMonsterOffspring
---@field monster? string
---@field monster_group? string
---@field egg? string
---@field egg_group? string

---@class StaticMonsterReproduction
---@field count? integer
---@field interval? integer|string Days or a duration with units.
---@field offspring? StaticMonsterOffspring

---@class StaticMonsterBiosignature
---@field item? string
---@field interval? integer|string Days or a duration with units.

---@class StaticMonsterBlock
---@field chance? integer
---@field effectiveness? integer
---@field count? integer
---@field ranged? boolean

---@class StaticMonsterPathing
---@field max_distance? integer
---@field max_length? integer
---@field bash_strength? integer
---@field open_doors? boolean
---@field climb_stairs? boolean
---@field avoid_traps? boolean
---@field avoid_sharp? boolean
---@field avoid_dangerous_fields? boolean

---@class StaticMonsterPet
---@field food? string[]
---@field feed_message? string|LocalizedText
---@field pet_message? string|LocalizedText

---@class StaticMonsterSpellCast
---@field id string
---@field once_in? integer
---@field hit_self? boolean
---@field min_level? integer
---@field max_level? integer
---@field message? string|LocalizedText
---@field npc_message? string|LocalizedText

---@class StaticMonsterDeathOutcome
---@field on_death? string Registered handler receiving the monster, killer and death position before corpse creation.
---@field corpse? 'NORMAL'|'SPLATTER'|'BROKEN'|'NO_CORPSE'
---@field message? string|LocalizedText
---@field spell? StaticMonsterSpellCast

---@class StaticMonsterDeath
---@field drops? string|StaticMonsterDropGroup Item group ID or inline group.
---@field outcome? StaticMonsterDeathOutcome

---@class StaticMonsterReviveForm
---@field when? string Registered handler receiving {position?: {coordinate_space:"abs_ms",x:integer,y:integer,z:integer}, corpse_damage?: integer}.
---@field monster? string Replacement monster type id when this form matches. Provide exactly one of monster and monster_group.
---@field monster_group? string Replacement monster group id when this form matches. Provide exactly one of monster and monster_group.

---@class StaticMonsterDrop
---@field item? string Provide exactly one of item and group.
---@field group? string
---@field probability? integer
---@field count? integer|integer[]
---@field charges? integer|integer[]
---@field damage? integer|integer[]

---@class StaticMonsterWeightedDropGroup
---@field id string Item group ID.
---@field weight integer

---@class StaticMonsterDropGroup
---@field kind? 'collection'|'distribution' Defaults to distribution.
---@field entries? StaticMonsterDrop[] Native inline distribution; omit kind, items and groups when using entries.
---@field items? StaticMonsterDrop[]
---@field groups? (string|StaticMonsterWeightedDropGroup)[]

---@class StaticMonsterAttackEffect
---@field id string
---@field chance? number
---@field permanent? boolean
---@field affect_hit_body_part? boolean
---@field body_part? string
---@field message? string|LocalizedText
---@field duration? integer|integer[]
---@field intensity? integer|integer[]

---@class StaticMonsterEmission
---@field id string Emission ID.
---@field delay string Duration with units.

---@class StaticMonsterMountItems
---@field tied? string
---@field tack? string
---@field armor? string

---@class StaticMonsterShearing
---@field item string
---@field amount? integer
---@field volume_ratio? number

---@class StaticMonsterOptions : StaticMonsterTraits
---@field weakpoints? StaticMonsterWeakpoint[]
---@field id string Stable monster or abstract template ID.
---@field abstract? boolean Register an inheritance template.
---@field copy_from? string An existing or deferred monster or template.
---@field name? string|LocalizedText
---@field description? string|LocalizedText
---@field ascii_picture? string
---@field default_faction? string
---@field symbol? string
---@field looks_like? string
---@field body_type? string
---@field color? string
---@field volume? string Volume with units.
---@field mass? string Mass with units.
---@field phase? 'NULL'|'SOLID'|'LIQUID'|'GAS'|'PLASMA'
---@field harvest? string
---@field dissect? string
---@field decay? string
---@field speed_description? string
---@field revert_item? string
---@field broken_item? string
---@field mech_weapon? string
---@field mech_battery? string
---@field zombify_into? string
---@field fungalize_into? string
---@field burn_into? string
---@field difficulty_adjustment? integer
---@field hp? integer
---@field speed? integer
---@field aggression? integer
---@field morale? integer
---@field tracking_distance? integer
---@field attack_cost? integer
---@field melee_skill? integer
---@field melee_dice? integer
---@field melee_sides? integer
---@field melee_armor_penetration? integer
---@field grab_strength? integer
---@field dodge? integer
---@field bleed_rate? integer
---@field vision_day? integer
---@field vision_night? integer
---@field regenerates? integer
---@field mech_strength_bonus? integer
---@field melee_training_cap? integer
---@field absorb_ml_per_hp? integer
---@field split_move_cost? integer
---@field absorb_move_cost_min? integer
---@field absorb_move_cost_max? integer
---@field mountable_weight_ratio? number
---@field status_chance_multiplier? number
---@field luminance? number
---@field absorb_move_cost_per_ml? number
---@field regenerates_in_dark? boolean
---@field regenerates_morale? boolean
---@field aggressive_to_characters? boolean
---@field trap_avoids? string[]
---@field absorb_materials? string[]
---@field ignored_absorb_materials? string[]
---@field scents_tracked? string[]
---@field scents_ignored? string[]
---@field chat_topics? string[]
---@field mating_seasons? string[]
---@field materials? (string|StaticItemMaterial)[]
---@field armor? table<string, number>
---@field starting_ammo? table<string, integer>
---@field melee_damage? StaticItemDamage
---@field defense? MonsterDefenseDefinitionOptions
---@field block? StaticMonsterBlock
---@field pathing? StaticMonsterPathing
---@field pet? StaticMonsterPet
---@field mount_items? StaticMonsterMountItems
---@field shearing? StaticMonsterShearing[]
---@field attack_effects? StaticMonsterAttackEffect[]
---@field emissions? StaticMonsterEmission[]
---@field regeneration_modifiers? table<string, integer>
---@field upgrade? StaticMonsterUpgrade|false
---@field reproduction? StaticMonsterReproduction
---@field biosignature? StaticMonsterBiosignature
---@field attacks? StaticMonsterAttack[]
---@field death? StaticMonsterDeath
---@field revive_forms? StaticMonsterReviveForm[]
---@field inheritance? StaticMonsterInheritance

---Register a monster during ordered Mod data loading, using native inheritance and finalization.
---@param options StaticMonsterOptions
function CcbPlatformContent.define_monster(options) end

---@param options FactionDefinitionOptions
---@return FactionDefinition
function CcbPlatformContent.Faction(options) end

---@param options NpcClassDefinitionOptions
---@return NpcClassDefinition
function CcbPlatformContent.NpcClass(options) end

---@param options NpcDefinitionOptions
---@return NpcDefinition
function CcbPlatformContent.Npc(options) end

---@param options OvermapTerrainDefinitionOptions
---@return OvermapTerrainDefinition
function CcbPlatformContent.OvermapTerrain(options) end

---@class StaticOvermapTerrainListChanges
---@field flags? string[] Native overmap-terrain flags.
---@field post_process_generators? string[] Native post-processing generator IDs.

---@class StaticOvermapTerrainSpawns
---@field group? string Monster group ID.
---@field population? [integer, integer] Minimum and maximum group population.
---@field chance? integer Native static spawn chance.

---@alias StaticMapgenRange integer|[integer]|[integer, integer]

---@class StaticMapgenParameterRef
---@field parameter string Name of a native mapgen parameter.
---@field fallback? string Literal result if the parameter is unavailable.

---@class StaticMapgenValueChoice
---@field id string Literal result.
---@field weight integer Relative native selection weight.

---@class StaticMapgenDistribution
---@field weighted (string|StaticMapgenValueChoice)[] Ordered native selection pool.

---@class StaticMapgenSwitch
---@field select StaticMapgenValueSource Evaluate this value to select a case.
---@field cases table<string,string> Literal result for each possible value.

---@alias StaticMapgenValueSource StaticMapgenParameterRef|StaticMapgenDistribution|StaticMapgenSwitch
---@alias StaticMapgenValue string|StaticMapgenValueSource

---@class StaticMapgenParameter
---@field value_type 'palette'|'terrain'|'furniture'|'string'|'nested_mapgen'|'monster_group'|'boolean'
---@field scope? 'overmap_special'|'map_stack'|'map_tile'|'nested' Controls when the engine resolves and reuses the parameter. Defaults to overmap_special.
---@field default StaticMapgenValue Literal result or selector. Boolean literals use "true" and "false".

---@class StaticMapgenPlacementOptions
---@field repetitions? StaticMapgenRange Native placement repetitions.

---@class StaticMapgenPosition
---@field x StaticMapgenRange X offset in map squares.
---@field y StaticMapgenRange Y offset in map squares.
---@field z? StaticMapgenRange Z offset.

---@class StaticMapgenInlineItemGroupEntry
---@field item? string Item ID. Supply one of item, group, collection or distribution.
---@field group? string Existing item group ID.
---@field variant? string Variant ID for item entries.
---@field collection? StaticMapgenInlineItemGroupEntry[] Nested collection entries.
---@field distribution? StaticMapgenInlineItemGroupEntry[] Nested distribution entries.
---@field probability? integer Collection percentage or distribution weight.
---@field count? integer|[integer, integer] Fixed native count or its minimum and maximum.
---@field charges? integer|[integer, integer] Fixed native charges or their minimum and maximum.
---@field damage? integer|[integer, integer] Fixed native damage level or its minimum and maximum.

---@class StaticMapgenInlineItemGroup
---@field kind? 'collection'|'distribution' Defaults to collection.
---@field entries StaticMapgenInlineItemGroupEntry[] Entries in native roll order.

---@class StaticOvermapMapgenItemGroup: StaticMapgenPlacementOptions
---@field group string|StaticMapgenInlineItemGroup Item group ID or local inline group.
---@field chance? StaticMapgenRange Native placement chance.
---@field faction? string Owning faction ID.

---@class StaticMapgenItemGroupPlacement: StaticOvermapMapgenItemGroup, StaticMapgenPosition

---@class StaticMapgenItemSpawn: StaticMapgenPlacementOptions
---@field id StaticMapgenValue Item ID or selector returning an item ID.
---@field chance? StaticMapgenRange Native placement chance.
---@field amount? StaticMapgenRange Item quantity per spawn.
---@field variant? string Native item variant ID.
---@field faction? string Owning faction ID.
---@field flags? string[] Item flags to apply to spawned items.

---@class StaticMapgenItemPlacement: StaticMapgenItemSpawn, StaticMapgenPosition

---@class StaticMapgenLootPlacement: StaticMapgenPlacementOptions, StaticMapgenPosition
---@field id? string Item ID. Supply exactly one of id and group.
---@field group? string Item group ID. Supply exactly one of id and group.
---@field chance? integer Native placement chance.
---@field ammo? integer Native chance of loading ammo.
---@field magazine? integer Native chance of inserting a magazine.
---@field variant? string Native item variant ID when spawning an item directly.

---@class StaticMapgenMonsterGroup: StaticMapgenPlacementOptions
---@field group StaticMapgenValue Monster group ID or selector returning a group ID.
---@field chance? StaticMapgenRange Native one-in-N placement chance.
---@field density? number Override map monster density.

---@class StaticMapgenMonsterGroupPlacement: StaticMapgenMonsterGroup, StaticMapgenPosition

---@class StaticMapgenMonsterChoice
---@field id StaticMapgenValue Monster type ID or selector returning a monster ID.
---@field weight integer Relative selection weight.

---@class StaticMapgenMonsterAmmo
---@field id string Item ID of ammunition.
---@field quantity StaticMapgenRange Ammunition quantity.

---@class StaticMapgenPatrolPoint
---@field x StaticMapgenRange X offset in map squares.
---@field y StaticMapgenRange Y offset in map squares.

---@class StaticMapgenMonster: StaticMapgenPlacementOptions
---@field id? StaticMapgenValue Monster type ID or selector. Supply exactly one of id, group and choices.
---@field group? StaticMapgenValue Monster group ID or selector. Supply exactly one of id, group and choices.
---@field choices? (StaticMapgenValue|StaticMapgenMonsterChoice)[] Ordered alternatives.
---@field chance? StaticMapgenRange Native placement chance.
---@field pack_size? StaticMapgenRange Number of monsters per successful roll.
---@field one_or_none? boolean Cap the count at one pack. Defaults to true when pack_size and repetitions are both omitted.
---@field friendly? boolean Spawn friendly to the player character.
---@field target? boolean Mark the spawn as the active mapgen mission target.
---@field use_pack_size? boolean Allow the native monster group to use its pack size.
---@field name? string|LocalizedText Display name or snippet reference.
---@field random_name? 'random'|'female'|'male'|'snippet'|'' Native name selection.
---@field ammunition? StaticMapgenMonsterAmmo[] Native ammunition overrides.
---@field patrol? StaticMapgenPatrolPoint[] Patrol points in traversal order.

---@class StaticMapgenMonsterPlacement: StaticMapgenMonster, StaticMapgenPosition

---@class StaticMapgenVehicle: StaticMapgenPlacementOptions
---@field id string Vehicle group ID or single vehicle prototype ID.
---@field chance? integer Native placement chance.
---@field rotation? integer|integer[] Facing in degrees, or an ordered set of equally likely facings.
---@field fuel? integer Native initial fuel status.
---@field status? integer Native initial damage status.
---@field faction? string Owning faction ID.

---@class StaticMapgenVehiclePlacement: StaticMapgenVehicle, StaticMapgenPosition

---@class StaticMapgenField: StaticMapgenPlacementOptions
---@field id string Native field type ID.
---@field intensity? integer|integer[] Fixed intensity or equally likely choices.
---@field age_turns? integer Initial age in game turns.
---@field chance? integer Native success percentage.
---@field remove? boolean Remove the selected field instead of adding it.

---@class StaticMapgenFieldPlacement: StaticMapgenField, StaticMapgenPosition

---@class StaticMapgenNpc: StaticMapgenPlacementOptions
---@field id string Native NPC template ID.
---@field target? boolean Make the spawned NPC the active mapgen mission target.
---@field unique_id? string Only place this NPC once for the given world ID.
---@field traits? string|string[] Trait IDs applied to the new NPC in order.

---@class StaticMapgenNpcPlacement: StaticMapgenNpc, StaticMapgenPosition

---@class StaticMapgenInscription: StaticMapgenPlacementOptions
---@field text? string|LocalizedText Text with native tag substitution.
---@field snippet? string Choose text from this native snippet category if provided.

---@class StaticMapgenSign: StaticMapgenInscription
---@field furniture? string Furniture ID with the native SIGN flag. Defaults to f_sign.

---@class StaticMapgenSignPlacement: StaticMapgenSign, StaticMapgenPosition

---@class StaticMapgenGraffitiPlacement: StaticMapgenInscription, StaticMapgenPosition

---@class StaticMapgenZone: StaticMapgenPlacementOptions
---@field id string Native zone type ID.
---@field faction string Faction owning the zone.
---@field name? string Custom zone name.
---@field filter? string Native item filter for zones that support one.

---@class StaticMapgenZonePlacement: StaticMapgenZone, StaticMapgenPosition

---@class StaticMapgenToilet: StaticMapgenPlacementOptions
---@field water_charges? StaticMapgenRange Initial dirty-water charges. Zero uses the native default.

---@class StaticMapgenToiletPlacement: StaticMapgenToilet, StaticMapgenPosition

---@class StaticMapgenIdPlacement: StaticMapgenPlacementOptions, StaticMapgenPosition
---@field id string Native ID of the object or faction being placed.

---@class StaticMapgenComputerMenuOption
---@field label string|LocalizedText Menu label.
---@field action string Native computer action ID.
---@field security? integer Hacking difficulty for this menu option. Defaults to zero.

---@class StaticMapgenComputer: StaticMapgenPlacementOptions
---@field name? string|LocalizedText Name displayed on the console.
---@field access_denied? string|LocalizedText Override the default denial message.
---@field security? integer Hacking difficulty to enter the console.
---@field mission_target? boolean Associate the console with the mapgen mission.
---@field chat_topics? string[] Native dialogue topic IDs in menu order.
---@field dialogue_on_access? boolean Open a conversation with this terminal when used.
---@field access_handler? string Named runtime handler invoked when accessing this computer.
---@field menu? StaticMapgenComputerMenuOption[] Menu options in display order.
---@field failures? string[] Native computer failure action IDs in selection order.

---@class StaticMapgenComputerPlacement: StaticMapgenComputer, StaticMapgenPosition

---@class StaticMapgenVendingMachine: StaticMapgenPlacementOptions
---@field group? string Item group ID. Defaults to default_vending_machine.
---@field reinforced? boolean
---@field lootable? boolean
---@field powered? boolean
---@field networked? boolean

---@class StaticMapgenVendingPlacement: StaticMapgenVendingMachine, StaticMapgenPosition

---@class StaticMapgenLiquid: StaticMapgenPlacementOptions
---@field id string Liquid item ID.
---@field amount? StaticMapgenRange Quantity in the liquid's native units. Omitted or -1 uses the item's default.
---@field one_in? StaticMapgenRange Native one-in-N probability.

---@class StaticMapgenLiquidPlacement: StaticMapgenLiquid, StaticMapgenPosition

---@class StaticMapgenFuelPump: StaticMapgenPlacementOptions
---@field fuel? string Fuel item ID.
---@field amount? StaticMapgenRange Quantity in hundreds of charges. Zero uses a random native fill amount.

---@class StaticMapgenFuelPumpPlacement: StaticMapgenFuelPump, StaticMapgenPosition

---@class StaticMapgenSealedItem: StaticMapgenPlacementOptions
---@field furniture string Furniture enclosing the item or planted seed.
---@field regional_crop? boolean Resolve the sealed crop seed dynamically by North America farmland region.
---@field chance? StaticMapgenRange Native placement percentage scaled by item spawn rate.
---@field item? StaticMapgenItemSpawn Item placed inside the furniture.
---@field item_group? StaticOvermapMapgenItemGroup Item group placed inside the furniture. Specify at least one of item and item_group.

---@class StaticMapgenCorpse: StaticMapgenPlacementOptions
---@field group string Monster group from which to select a corpse.
---@field age_days? integer Corpse age in days.

---@class StaticMapgenCorpsePlacement: StaticMapgenCorpse, StaticMapgenPosition

---@class StaticMapgenRubble: StaticMapgenPlacementOptions
---@field furniture? string Rubble furniture ID.
---@field floor? string Terrain left under the rubble.
---@field with_debris? boolean Generate debris items.
---@field overwrite? boolean Overwrite the existing tile instead of bashing it.

---@class StaticMapgenRubblePlacement: StaticMapgenRubble, StaticMapgenPosition

---@class StaticMapgenTransform: StaticMapgenPlacementOptions
---@field id StaticMapgenValue Terrain and furniture transform ID or selector.

---@class StaticMapgenTransformPlacement: StaticMapgenTransform, StaticMapgenPosition

---@class StaticMapgenAreaPlacement: StaticMapgenPlacementOptions, StaticMapgenPosition

---@class StaticMapgenVehicleRemoval: StaticMapgenAreaPlacement
---@field prototypes? string[] Restrict removal to these prototype IDs. Omit or leave empty to remove all vehicles in the area.

---@class StaticMapgenNpcRemoval: StaticMapgenAreaPlacement
---@field id? string NPC template ID to match in the current overmap tile.
---@field unique_id? string Unique NPC ID to match in the current overmap tile.

---@class StaticMapgenPositionMarker: StaticMapgenAreaPlacement
---@field name string Save the absolute map square under this native mapgen variable name.

---@alias StaticMapgenTileOperation 'terrain'|'furniture'|'trap'|'remove_trap'|'remove_creatures'|'kill_creatures'|'remove_items'|'remove_fields'|'radiation'|'bash'|'burn'|'remember_position'

---@class StaticMapgenTileEdit: StaticMapgenPlacementOptions, StaticMapgenPosition
---@field shape 'point'|'line'|'rectangle'
---@field operation StaticMapgenTileOperation Bash, burn and remember_position apply to a point.
---@field end_x? StaticMapgenRange Required for line and rectangle.
---@field end_y? StaticMapgenRange Required for line and rectangle.
---@field id? string Terrain, furniture, trap or mapgen variable ID, as required by the operation.
---@field amount? StaticMapgenRange Radiation amount for the radiation operation.
---@field one_in? integer Native one-in-N probability. Defaults to one.

---@class StaticMapgenNestedChoice
---@field id StaticMapgenValue Nested mapgen ID or selector.
---@field weight number Native selection weight.

---@class StaticMapgenTerrainMatcher
---@field terrain string Overmap terrain selector.
---@field match? 'exact'|'type'|'subtype'|'prefix'|'contains' Defaults to contains.

---@class StaticMapgenNestedOptions
---@field id? StaticMapgenValue Single nested mapgen ID or selector.
---@field choices? (StaticMapgenValue|StaticMapgenNestedChoice)[] Ordered alternatives. Supply either id or choices if a successful condition should place a layout.
---@field otherwise? (StaticMapgenValue|StaticMapgenNestedChoice)[] Alternatives when the conditions fail.
---@field repetitions? StaticMapgenRange Number of placements.
---@field neighbors? table<string, string|(string|StaticMapgenTerrainMatcher)[]> Terrain selectors by direction.
---@field joins? table<string, string|string[]> Required native joins by direction.
---@field required_flags? table<string, string|string[]> Every listed direction must match one of its flags.
---@field any_flags? table<string, string|string[]> One flag from any listed direction must match.
---@field predecessors? (string|StaticMapgenTerrainMatcher)[] Alternatives among previous terrain IDs.
---@field levels? integer[] Allowed overmap z-levels.

---@class StaticMapgenNestedPlacement: StaticMapgenNestedOptions
---@field x StaticMapgenRange X offset in map squares.
---@field y StaticMapgenRange Y offset in map squares.
---@field z? StaticMapgenRange Z offset.

---@class StaticMapgenGlyphChoice
---@field id StaticMapgenValue Terrain, furniture, or trap ID or selector for the glyph.
---@field copies? integer Repetitions in the ordered native choice list. Defaults to one.

---@alias StaticMapgenGlyph StaticMapgenValue|StaticMapgenGlyphChoice[]

---@class StaticMapgenGlyphMapping
---@field terrain? StaticMapgenGlyph
---@field furniture? StaticMapgenGlyph
---@field traps? StaticMapgenGlyph
---@field item_spawns? StaticMapgenItemSpawn|StaticMapgenItemSpawn[]
---@field item_groups? StaticOvermapMapgenItemGroup|StaticOvermapMapgenItemGroup[]
---@field liquids? StaticMapgenLiquid|StaticMapgenLiquid[]
---@field fields? StaticMapgenField|StaticMapgenField[]
---@field npcs? StaticMapgenNpc|StaticMapgenNpc[]
---@field toilets? StaticMapgenToilet|StaticMapgenToilet[]

---@class StaticMapgenPaletteLayout
---@field parameters? table<string, StaticMapgenParameter> Named native parameters selected at their configured scope.
---@field palettes? StaticMapgenValue[] Palette IDs or selectors, in palette application order.
---@field terrain? table<string, StaticMapgenGlyph> Glyph to terrain ID or native choices.
---@field furniture? table<string, StaticMapgenGlyph> Glyph to furniture ID or native choices.
---@field traps? table<string, StaticMapgenGlyph> Glyph to trap ID or native choices.
---@field glyph_mappings? table<string, StaticMapgenGlyphMapping> Group related pieces by glyph. These pieces precede individual glyph tables of the same kind.
---@field item_groups? table<string, StaticOvermapMapgenItemGroup|StaticOvermapMapgenItemGroup[]> Item-group placements by glyph.
---@field item_spawns? table<string, StaticMapgenItemSpawn|StaticMapgenItemSpawn[]> Item placements by glyph.
---@field monster_glyphs? table<string, StaticMapgenMonster|StaticMapgenMonster[]> Monster placements by glyph.
---@field monster_group_glyphs? table<string, StaticMapgenMonsterGroup|StaticMapgenMonsterGroup[]> Monster-group placements by glyph.
---@field vehicle_glyphs? table<string, StaticMapgenVehicle|StaticMapgenVehicle[]> Vehicle placements by glyph.
---@field field_glyphs? table<string, StaticMapgenField|StaticMapgenField[]> Fields by glyph.
---@field npc_glyphs? table<string, StaticMapgenNpc|StaticMapgenNpc[]> NPC spawns by glyph.
---@field sign_glyphs? table<string, StaticMapgenSign|StaticMapgenSign[]> Signs by glyph.
---@field graffiti_glyphs? table<string, StaticMapgenInscription|StaticMapgenInscription[]> Graffiti by glyph.
---@field zone_glyphs? table<string, StaticMapgenZone|StaticMapgenZone[]> Zones by glyph.
---@field toilets? string[]|table<string, StaticMapgenToilet|StaticMapgenToilet[]> Default toilet glyphs or explicit placements by glyph.
---@field computer_glyphs? table<string, StaticMapgenComputer|StaticMapgenComputer[]> Computers by glyph.
---@field vending_glyphs? table<string, StaticMapgenVendingMachine|StaticMapgenVendingMachine[]> Vending machines by glyph.
---@field liquid_glyphs? table<string, StaticMapgenLiquid|StaticMapgenLiquid[]> Liquids by glyph.
---@field fuel_pump_glyphs? table<string, StaticMapgenFuelPump|StaticMapgenFuelPump[]> Fuel pumps by glyph.
---@field sealed_item_glyphs? table<string, StaticMapgenSealedItem|StaticMapgenSealedItem[]> Sealed furniture and its contents by glyph.
---@field corpse_glyphs? table<string, StaticMapgenCorpse|StaticMapgenCorpse[]> Corpses by glyph.
---@field rubble_glyphs? table<string, StaticMapgenRubble|StaticMapgenRubble[]> Rubble by glyph.
---@field transform_glyphs? table<string, StaticMapgenTransform|StaticMapgenTransform[]> Terrain and furniture transforms by glyph.
---@field clear_glyphs? table<string, StaticMapgenPlacementOptions|StaticMapgenPlacementOptions[]> Clear furniture, traps, vehicles, items, fields and graffiti from glyphs.
---@field nested_glyphs? table<string, StaticMapgenNestedOptions|StaticMapgenNestedOptions[]> Ordered nested placements keyed by map glyph.

---@class StaticOvermapMapgenLayout: StaticMapgenPaletteLayout
---@field fill_terrain? StaticMapgenValue Terrain ID or selector used for the base fill.
---@field rows? string[] Terrain layout rows in map order.
---@field size? {width: integer, height: integer} Native dimensions for a nested layout.
---@field erase_before_terrain? boolean Use native erase-before-terrain placement.
---@field flags? string[] Native mapgen placement flags.
---@field rotation? StaticMapgenRange Native quarter-turn rotations.
---@field predecessor_mapgen? string Fixed underlay terrain's mapgen ID.
---@field fallback_predecessor_mapgen? string Underlay terrain ID when the predecessor list is empty.
---@field item_placements? StaticMapgenItemPlacement[] Item placements by position.
---@field item_group_placements? StaticMapgenItemGroupPlacement[] Item-group placements by position.
---@field loot_placements? StaticMapgenLootPlacement[] Loot placements by position.
---@field monster_placements? StaticMapgenMonsterPlacement[] Monster placements by position.
---@field monster_group_placements? StaticMapgenMonsterGroupPlacement[] Monster-group placements by position.
---@field vehicle_placements? StaticMapgenVehiclePlacement[] Vehicle placements by position.
---@field field_placements? StaticMapgenFieldPlacement[] Field additions and removals by position.
---@field npc_placements? StaticMapgenNpcPlacement[] NPC spawns by position.
---@field sign_placements? StaticMapgenSignPlacement[] Signs by position.
---@field graffiti_placements? StaticMapgenGraffitiPlacement[] Graffiti by position.
---@field zone_placements? StaticMapgenZonePlacement[] Zones using x and y ranges as area bounds.
---@field faction_areas? StaticMapgenIdPlacement[] Item ownership by faction ID using x and y ranges as area bounds.
---@field terrain_placements? StaticMapgenIdPlacement[] Terrain placements by position.
---@field furniture_placements? StaticMapgenIdPlacement[] Furniture placements by position.
---@field trap_placements? StaticMapgenIdPlacement[] Trap placements by position.
---@field tile_edits? StaticMapgenTileEdit[] Tile edits submitted in order for the native mapgen phases.
---@field toilet_placements? StaticMapgenToiletPlacement[] Toilet placements by position.
---@field computer_placements? StaticMapgenComputerPlacement[] Computer placements by position.
---@field vending_placements? StaticMapgenVendingPlacement[] Vending machine placements by position.
---@field liquid_placements? StaticMapgenLiquidPlacement[] Liquid placements by position.
---@field fuel_pump_placements? StaticMapgenFuelPumpPlacement[] Fuel pump placements by position.
---@field corpse_placements? StaticMapgenCorpsePlacement[] Corpses by position.
---@field rubble_placements? StaticMapgenRubblePlacement[] Rubble placements by position.
---@field transform_placements? StaticMapgenTransformPlacement[] Apply terrain and furniture transforms in areas.
---@field vehicle_removals? StaticMapgenVehicleRemoval[] Remove vehicles in areas.
---@field npc_removals? StaticMapgenNpcRemoval[] Remove matching NPCs in the current overmap tile.
---@field clear_areas? StaticMapgenAreaPlacement[] Clear furniture, traps, vehicles, items, fields and graffiti from areas.
---@field position_markers? StaticMapgenPositionMarker[] Record absolute map positions.
---@field nested? StaticMapgenNestedPlacement[] Nested layouts in placement order.

---@class StaticMapgenPaletteOptions
---@field id string Stable native palette ID.
---@field layout StaticMapgenPaletteLayout Reusable palette entries keyed by glyph.
---@field extend? boolean Extend the existing palette in a Mod. Uses the native palette extension order.

---Register a palette during the Mod's ordered data load.
---@param options StaticMapgenPaletteOptions
function CcbPlatformContent.define_mapgen_palette(options) end

---@class StaticMapgenGlobalWeight
---@field global string Global diagnostic variable name controlling variant weight.
---@field fallback? number Default numeric weight when the global variable is unset.

---@class StaticMapgenDefinitionOptions
---@field kind 'overmap'|'nested'|'update' Selects the native mapgen registry.
---@field id string|string[]|string[][] Single ID, or for overmap mapgen a shared-generator list or a grid in row-major order.
---@field layout StaticOvermapMapgenLayout
---@field weight? integer|StaticMapgenGlobalWeight Native selection weight or global variable override for overmap and nested variants.

---Register mapgen during the Mod's ordered data load.
---@param options StaticMapgenDefinitionOptions
function CcbPlatformContent.define_mapgen(options) end

---@class StaticOvermapMapgen
---@field weight? integer Native selection weight. Defaults to 1000.
---@field builtin? string Builtin mapgen ID. Supply either builtin or layout.
---@field layout? StaticOvermapMapgenLayout

---@class StaticDirectionalOvermapMapgen
---@field straight? StaticOvermapMapgen[]
---@field curved? StaticOvermapMapgen[]
---@field end_cap? StaticOvermapMapgen[]
---@field tee? StaticOvermapMapgen[]
---@field four_way? StaticOvermapMapgen[]

---@class StaticOvermapTerrainOptions
---@field id? string|string[] Stable terrain type IDs in native loading order. Supply either id or abstract.
---@field abstract? string Inheritance template ID.
---@field copy_from? string Base terrain type or template ID.
---@field name? string|LocalizedText Singular terrain name.
---@field symbol? string Native overmap symbol.
---@field color? string Native overmap color.
---@field see_cost? string Native overmap see-cost enum name.
---@field vision_levels? string Native overmap-vision ID.
---@field uniform_terrain? string Fill terrain ID. Omission clears the inherited fill.
---@field extras? string Region map-extra category ID.
---@field travel_cost? string Native overmap travel-cost enum name.
---@field land_use_code? string Native overmap land-use code ID.
---@field connect_group? string Native river connection group.
---@field looks_like? string|string[] Terrain types used for appearance fallback.
---@field monster_density? integer Native monster density.
---@field flags? string[] Native overmap-terrain flags.
---@field post_process_generators? string[] Native post-processing generator IDs.
---@field extend? StaticOvermapTerrainListChanges Values to append to inherited lists.
---@field delete? StaticOvermapTerrainListChanges Values to remove from inherited lists.
---@field spawns? StaticOvermapTerrainSpawns Native static monster-group spawns.
---@field mapgen? StaticOvermapMapgen[] Variants registered in array order.
---@field directional_mapgen? StaticDirectionalOvermapMapgen Variant lists for linear terrains.
---@field on_entry? string Runtime handler ID owned by the defining Mod. An empty value clears an inherited entry handler.

---Define an overmap terrain or inheritance template at the Mod's native data load position.
---@param options StaticOvermapTerrainOptions
function CcbPlatformContent.define_overmap_terrain(options) end

---@class OvermapTerrainPatchOptions
---@field ids string[] Terrain type IDs to patch in array order.
---@field copy_from string Base terrain type inherited through native loading.
---@field name? string|LocalizedText Translatable source name.
---@field symbol? string Native overmap symbol.
---@field color? string Native overmap color.
---@field see_cost? string Native overmap see-cost enum name.
---@field vision_levels? string Native overmap-vision ID.
---@field uniform_terrain? string Fill terrain ID. An omitted field follows native overmap inheritance and clears the fill.

---Apply an inherited terrain patch at the Mod's native data load position.
---@param options OvermapTerrainPatchOptions
function CcbPlatformContent.patch_overmap_terrain(options) end

---@param options OvermapSpecialDefinitionOptions
---@return OvermapSpecialDefinition
function CcbPlatformContent.OvermapSpecial(options) end

---At bootstrap, append flags to a native special or one staged by this Mod.
---@param id string Existing overmap special ID.
---@param flags string[] Non-empty list of flags to append.
function CcbPlatformContent.extend_overmap_special_flags(id, flags) end

---@class NestedMapgenOptions
---@field id string Native nested mapgen ID. Existing IDs receive another weighted variant.
---@field size integer Side length in map squares, from 1 to 24.
---@field weight? integer Positive native variant weight. Defaults to 1000.
---@field build fun(layout: MapgenPatch) Populates the layout during content loading.

---@param options NestedMapgenOptions
function CcbPlatformContent.add_nested_mapgen(options) end

---@class UpdateMapgenOptions
---@field id string Native update mapgen ID. An existing ID receives another update in registration order.
---@field build fun(layout: MapgenPatch) Populates a one-OMT update during content loading.

---@param options UpdateMapgenOptions
function CcbPlatformContent.add_update_mapgen(options) end

---@param options VehiclePartDefinitionOptions
---@return VehiclePartDefinition
function CcbPlatformContent.VehiclePart(options) end

---@param options VehicleDefinitionOptions
---@return VehicleDefinition
function CcbPlatformContent.Vehicle(options) end

---@param options RecipeDefinitionOptions
---@return RecipeDefinition
function CcbPlatformContent.Recipe(options) end

---@param options NestedRecipeCategoryDefinitionOptions
---@return NestedRecipeCategoryDefinition
function CcbPlatformContent.NestedRecipeCategory(options) end

---@param options ToolQualityDefinitionOptions
---@return ToolQualityDefinition
function CcbPlatformContent.ToolQuality(options) end

---@param options SkillDisplayDefinitionOptions
---@return SkillDisplayDefinition
function CcbPlatformContent.SkillDisplay(options) end

---@param options SkillDefinitionOptions
---@return SkillDefinition
function CcbPlatformContent.Skill(options) end

---@param options VitaminDefinitionOptions
---@return VitaminDefinition
function CcbPlatformContent.Vitamin(options) end

---@param options JsonFlagDefinitionOptions
---@return JsonFlagDefinition
function CcbPlatformContent.JsonFlag(options) end

---@param options DamageTypeDefinitionOptions
---@return DamageTypeDefinition
function CcbPlatformContent.DamageType(options) end

---@param options MaterialDefinitionOptions
---@return MaterialDefinition
function CcbPlatformContent.Material(options) end

---@param options AmmunitionTypeDefinitionOptions
---@return AmmunitionTypeDefinition
function CcbPlatformContent.AmmunitionType(options) end

---@param options ItemCategoryDefinitionOptions
---@return ItemCategoryDefinition
function CcbPlatformContent.ItemCategory(options) end

---@param options RecipeCategoryDefinitionOptions
---@return RecipeCategoryDefinition
function CcbPlatformContent.RecipeCategory(options) end

---@param options ProficiencyCategoryDefinitionOptions
---@return ProficiencyCategoryDefinition
function CcbPlatformContent.ProficiencyCategory(options) end

---@param options ProficiencyDefinitionOptions
---@return ProficiencyDefinition
function CcbPlatformContent.Proficiency(options) end

---@param options WeaponCategoryDefinitionOptions
---@return WeaponCategoryDefinition
function CcbPlatformContent.WeaponCategory(options) end

---@param options RequirementDefinitionOptions
---@return RequirementDefinition
function CcbPlatformContent.Requirement(options) end

---@param options RecipeGroupDefinitionOptions
---@return RecipeGroupDefinition
function CcbPlatformContent.RecipeGroup(options) end

---@param options ScentTypeDefinitionOptions
---@return ScentTypeDefinition
function CcbPlatformContent.ScentType(options) end

---@param options ButcheryRequirementDefinitionOptions
---@return ButcheryRequirementDefinition
function CcbPlatformContent.ButcheryRequirement(options) end

---@param options ItemActionDefinitionOptions
---@return ItemActionDefinition
function CcbPlatformContent.ItemAction(options) end

---@param options ScenarioDefinitionOptions
---@return ScenarioDefinition
function CcbPlatformContent.Scenario(options) end

---@param options VehicleColorPaletteDefinitionOptions
---@return VehicleColorPaletteDefinition
function CcbPlatformContent.VehicleColorPalette(options) end

---@param options MonsterGroupDefinitionOptions
---@return MonsterGroupDefinition
function CcbPlatformContent.MonsterGroup(options) end

---Append entries to an existing group at the owning Mod's load position. An explicit default replaces the earlier default.
---@param definition MonsterGroupDefinition
function CcbPlatformContent.extend_monster_group(definition) end

---@param options OvermapConnectionDefinitionOptions
---@return OvermapConnectionDefinition
function CcbPlatformContent.OvermapConnection(options) end

---@param options SpeedDescriptionDefinitionOptions
---@return SpeedDescriptionDefinition
function CcbPlatformContent.SpeedDescription(options) end

---@param options HarvestDropTypeDefinitionOptions
---@return HarvestDropTypeDefinition
function CcbPlatformContent.HarvestDropType(options) end

---@param options HarvestDefinitionOptions
---@return HarvestDefinition
function CcbPlatformContent.Harvest(options) end

---@param options BehaviorDefinitionOptions
---@return BehaviorDefinition
function CcbPlatformContent.Behavior(options) end

---@param options MonsterAttackDefinitionOptions
---@return MonsterAttackDefinition
function CcbPlatformContent.MonsterAttack(options) end

---@param options EffectTypeDefinitionOptions
---@return EffectTypeDefinition
function CcbPlatformContent.EffectType(options) end

---Register an effect type that may also be defined by another Mod.
---The last registered definition in native Mod load order takes effect.
---@param definition EffectTypeDefinition
function CcbPlatformContent.upsert_effect_type(definition) end

---@param options WeakpointSetDefinitionOptions
---@return WeakpointSetDefinition
function CcbPlatformContent.WeakpointSet(options) end

---@param options FieldTypeDefinitionOptions
---@return FieldTypeDefinition
function CcbPlatformContent.FieldType(options) end

---@param options ItemGroupDefinitionOptions
---@return ItemGroupDefinition
function CcbPlatformContent.ItemGroup(options) end

---@param options SubBodyPartDefinitionOptions
---@return SubBodyPartDefinition
function CcbPlatformContent.SubBodyPart(options) end

---@param options WoundDefinitionOptions
---@return WoundDefinition
function CcbPlatformContent.Wound(options) end

---@param options BodyPartDefinitionOptions
---@return BodyPartDefinition
function CcbPlatformContent.BodyPart(options) end

---@param options WoundFixDefinitionOptions
---@return WoundFixDefinition
function CcbPlatformContent.WoundFix(options) end

---@param options AnatomyDefinitionOptions
---@return AnatomyDefinition
function CcbPlatformContent.Anatomy(options) end

---@param options BodyGraphDefinitionOptions
---@return BodyGraphDefinition
function CcbPlatformContent.BodyGraph(options) end

---@param options MonsterDefinitionOptions
---@return MonsterDefinition
function CcbPlatformContent.Monster(options) end

---@param options MoraleTypeDefinitionOptions
---@return MoraleTypeDefinition
function CcbPlatformContent.MoraleType(options) end

---@param options DiseaseTypeDefinitionOptions
---@return DiseaseTypeDefinition
function CcbPlatformContent.DiseaseType(options) end

---@param options MonsterFlagDefinitionOptions
---@return MonsterFlagDefinition
function CcbPlatformContent.MonsterFlag(options) end

---@param options SpeciesDefinitionOptions
---@return SpeciesDefinition
function CcbPlatformContent.Species(options) end

---@param options EmissionDefinitionOptions
---@return EmissionDefinition
function CcbPlatformContent.Emission(options) end

---Register an emission shared by optional Mods at this Mod's load position.
---@param definition EmissionDefinition
function CcbPlatformContent.upsert_emission(definition) end

---@param options MonsterFactionDefinitionOptions
---@return MonsterFactionDefinition
function CcbPlatformContent.MonsterFaction(options) end

---@param options MutationTypeDefinitionOptions
---@return MutationTypeDefinition
function CcbPlatformContent.MutationType(options) end

---@param options ConnectGroupDefinitionOptions
---@return ConnectGroupDefinition
function CcbPlatformContent.ConnectGroup(options) end

---@param options MutationCategoryDefinitionOptions
---@return MutationCategoryDefinition
function CcbPlatformContent.MutationCategory(options) end

---@param options ConstructionCategoryDefinitionOptions
---@return ConstructionCategoryDefinition
function CcbPlatformContent.ConstructionCategory(options) end

---@param options ConstructionGroupDefinitionOptions
---@return ConstructionGroupDefinition
function CcbPlatformContent.ConstructionGroup(options) end

---Register a construction group shared by optional Mods at this Mod's load position.
---@param definition ConstructionGroupDefinition
function CcbPlatformContent.upsert_construction_group(definition) end

---@param options VehiclePartLocationDefinitionOptions
---@return VehiclePartLocationDefinition
function CcbPlatformContent.VehiclePartLocation(options) end

---@param options MoodFaceDefinitionOptions
---@return MoodFaceDefinition
function CcbPlatformContent.MoodFace(options) end

---@param options DamageInfoOrderDefinitionOptions
---@return DamageInfoOrderDefinition
function CcbPlatformContent.DamageInfoOrder(options) end

---@param options VehiclePartCategoryDefinitionOptions
---@return VehiclePartCategoryDefinition
function CcbPlatformContent.VehiclePartCategory(options) end

---@param options NamedColorDefinitionOptions
---@return NamedColorDefinition
function CcbPlatformContent.NamedColor(options) end

---@param options RotatableSymbolDefinitionOptions
---@return RotatableSymbolDefinition
function CcbPlatformContent.RotatableSymbol(options) end

---@param options AsciiArtDefinitionOptions
---@return AsciiArtDefinition
function CcbPlatformContent.AsciiArt(options) end

---@param options LimbScoreDefinitionOptions
---@return LimbScoreDefinition
function CcbPlatformContent.LimbScore(options) end

---@param options HitRangeDefinitionOptions
---@return HitRangeDefinition
function CcbPlatformContent.HitRange(options) end

---@param options BashDamageProfileDefinitionOptions
---@return BashDamageProfileDefinition
function CcbPlatformContent.BashDamageProfile(options) end

---@param options ClothingModDefinitionOptions
---@return ClothingModDefinition
function CcbPlatformContent.ClothingMod(options) end

---@param options OvermapLandUseCodeDefinitionOptions
---@return OvermapLandUseCodeDefinition
function CcbPlatformContent.OvermapLandUseCode(options) end

---@param options OvermapVisionDefinitionOptions
---@return OvermapVisionDefinition
function CcbPlatformContent.OvermapVision(options) end

---@param options OvermapLocationDefinitionOptions
---@return OvermapLocationDefinition
function CcbPlatformContent.OvermapLocation(options) end

---@param options ProfessionGroupDefinitionOptions
---@return ProfessionGroupDefinition
function CcbPlatformContent.ProfessionGroup(options) end

---@param options MapExtraCollectionDefinitionOptions
---@return MapExtraCollectionDefinition
function CcbPlatformContent.MapExtraCollection(options) end

---@param options VehicleGroupDefinitionOptions
---@return VehicleGroupDefinition
function CcbPlatformContent.VehicleGroup(options) end

---@param options FaultGroupDefinitionOptions
---@return FaultGroupDefinition
function CcbPlatformContent.FaultGroup(options) end

---@param options ExplosionLightDefinitionOptions
---@return ExplosionLightDefinition
function CcbPlatformContent.ExplosionLight(options) end

---@param options AmmoEffectDefinitionOptions
---@return AmmoEffectDefinition
function CcbPlatformContent.AmmoEffect(options) end

---@param options AddictionTypeDefinitionOptions
---@return AddictionTypeDefinition
function CcbPlatformContent.AddictionType(options) end

---@param options CharacterModifierDefinitionOptions
---@return CharacterModifierDefinition
function CcbPlatformContent.CharacterModifier(options) end

---@param options StartLocationDefinitionOptions
---@return StartLocationDefinition
function CcbPlatformContent.StartLocation(options) end

---@param options ClimbingAidDefinitionOptions
---@return ClimbingAidDefinition
function CcbPlatformContent.ClimbingAid(options) end

---@param options WeatherTypeDefinitionOptions
---@return WeatherTypeDefinition
function CcbPlatformContent.WeatherType(options) end

---@param options ScoreDefinitionOptions
---@return ScoreDefinition
function CcbPlatformContent.Score(options) end

---@return OverlayOrderDefinition
function CcbPlatformContent.OverlayOrder() end

---@param options ZoneTypeDefinitionOptions
---@return ZoneTypeDefinition
function CcbPlatformContent.ZoneType(options) end

---@param options SpeechPoolDefinitionOptions
---@return SpeechPoolDefinition
function CcbPlatformContent.SpeechPool(options) end

---@param options EndScreenDefinitionOptions
---@return EndScreenDefinition
function CcbPlatformContent.EndScreen(options) end

---@param options ActivityTypeDefinitionOptions
---@return ActivityTypeDefinition
function CcbPlatformContent.ActivityType(options) end

---@param options HelpTopicDefinitionOptions
---@return HelpTopicDefinition
function CcbPlatformContent.HelpTopic(options) end

---@param options SnippetCategoryDefinitionOptions
---@return SnippetCategoryDefinition
function CcbPlatformContent.SnippetCategory(options) end

---@param options PlaylistDefinitionOptions
---@return PlaylistDefinition
function CcbPlatformContent.Playlist(options) end

---@param options SoundEffectDefinitionOptions
---@return SoundEffectDefinition
function CcbPlatformContent.SoundEffect(options) end

---@param options SoundEffectPreloadDefinitionOptions
---@return SoundEffectDefinition
function CcbPlatformContent.SoundEffectPreload(options) end

---@param options AttackVectorDefinitionOptions
---@return AttackVectorDefinition
function CcbPlatformContent.AttackVector(options) end

---@param options TechniqueDefinitionOptions
---@return TechniqueDefinition
function CcbPlatformContent.Technique(options) end

---@param options MartialArtDefinitionOptions
---@return MartialArtDefinition
function CcbPlatformContent.MartialArt(options) end

---@param options TrapDefinitionOptions
---@return TrapDefinition
function CcbPlatformContent.Trap(options) end

---@param options ConstructionDefinitionOptions
---@return ConstructionDefinition
function CcbPlatformContent.Construction(options) end

---@param options FurnitureDefinitionOptions
---@return FurnitureDefinition
function CcbPlatformContent.Furniture(options) end

---@param options TerrainDefinitionOptions
---@return TerrainDefinition
function CcbPlatformContent.Terrain(options) end

---@param options GateDefinitionOptions
---@return GateDefinition
function CcbPlatformContent.Gate(options) end

---@param options FaultDefinitionOptions
---@return FaultDefinition
function CcbPlatformContent.Fault(options) end

---@param options FaultFixDefinitionOptions
---@return FaultFixDefinition
function CcbPlatformContent.FaultFix(options) end

---@param options DreamDefinitionOptions
---@return DreamDefinition
function CcbPlatformContent.Dream(options) end

---@param options AchievementDefinitionOptions
---@return AchievementDefinition
function CcbPlatformContent.Achievement(options) end

---@param options ConductDefinitionOptions
---@return AchievementDefinition
function CcbPlatformContent.Conduct(options) end

---@param options BlacklistDefinitionOptions
---@return BlacklistDefinition
function CcbPlatformContent.Blacklist(options) end

---@param options MapExtraDefinitionOptions
---@return MapExtraDefinition
function CcbPlatformContent.MapExtra(options) end

---@param options WeatherGeneratorDefinitionOptions
---@return WeatherGeneratorDefinition
function CcbPlatformContent.WeatherGenerator(options) end

---@param options MigrationDefinitionOptions
---@return MigrationDefinition
function CcbPlatformContent.Migration(options) end

---@param options ItemMigrationDefinitionOptions
---@return ItemMigrationDefinition
function CcbPlatformContent.ItemMigration(options) end

---@param options TraitGroupDefinitionOptions
---@return TraitGroupDefinition
function CcbPlatformContent.TraitGroup(options) end

---@param options MonsterAdjustmentDefinitionOptions
---@return MonsterAdjustmentDefinition
function CcbPlatformContent.MonsterAdjustment(options) end

---@param options ShopkeeperDefinitionOptions
---@return ShopkeeperDefinition
function CcbPlatformContent.ShopkeeperBlacklist(options) end

---@param options ShopkeeperDefinitionOptions
---@return ShopkeeperDefinition
function CcbPlatformContent.ShopkeeperWhitelist(options) end

---@param options ShopkeeperDefinitionOptions
---@return ShopkeeperDefinition
function CcbPlatformContent.ShopkeeperConsumptionRates(options) end

---@param options MagicTypeDefinitionOptions
---@return MagicTypeDefinition
function CcbPlatformContent.MagicType(options) end

---@param options MovementModeDefinitionOptions
---@return MovementModeDefinition
function CcbPlatformContent.MovementMode(options) end

---@param options RegionSettingsRavineDefinitionOptions
---@return RegionSettingsRavineDefinition
function CcbPlatformContent.RegionSettingsRavine(options) end

---@param options RegionSettingsLakeDefinitionOptions
---@return RegionSettingsLakeDefinition
function CcbPlatformContent.RegionSettingsLake(options) end

---@param options RegionSettingsOceanDefinitionOptions
---@return RegionSettingsOceanDefinition
function CcbPlatformContent.RegionSettingsOcean(options) end

---@param options RegionSettingsForestDefinitionOptions
---@return RegionSettingsForestDefinition
function CcbPlatformContent.RegionSettingsForest(options) end

---@param options RegionSettingsRiverDefinitionOptions
---@return RegionSettingsRiverDefinition
function CcbPlatformContent.RegionSettingsRiver(options) end

---@param options RegionSettingsForestMapgenDefinitionOptions
---@return RegionSettingsForestMapgenDefinition
function CcbPlatformContent.RegionSettingsForestMapgen(options) end

---@param options RegionSettingsMapExtrasDefinitionOptions
---@return RegionSettingsMapExtrasDefinition
function CcbPlatformContent.RegionSettingsMapExtras(options) end

---@param options RegionSettingsTerrainFurnitureDefinitionOptions
---@return RegionSettingsTerrainFurnitureDefinition
function CcbPlatformContent.RegionSettingsTerrainFurniture(options) end

---@param options RegionSettingsForestTrailDefinitionOptions
---@return RegionSettingsForestTrailDefinition
function CcbPlatformContent.RegionSettingsForestTrail(options) end

---@param options RegionSettingsHighwayDefinitionOptions
---@return RegionSettingsHighwayDefinition
function CcbPlatformContent.RegionSettingsHighway(options) end

---@param options RegionSettingsDefinitionOptions
---@return RegionSettingsDefinition
function CcbPlatformContent.RegionSettings(options) end

---@param options OptionSliderDefinitionOptions
---@return OptionSliderDefinition
function CcbPlatformContent.OptionSlider(options) end

---@param options DimensionRegionLayoutDefinitionOptions
---@return DimensionRegionLayoutDefinition
function CcbPlatformContent.DimensionRegionLayout(options) end

---@param options DimensionDefinitionOptions
---@return DimensionDefinition
function CcbPlatformContent.Dimension(options) end

---@param options OmtPlaceholderDefinitionOptions
---@return OmtPlaceholderDefinition
function CcbPlatformContent.OmtPlaceholder(options) end

---@param options RegionTerrainFurnitureDefinitionOptions
---@return RegionTerrainFurnitureDefinition
function CcbPlatformContent.RegionTerrainFurniture(options) end

---@param options ForestBiomeComponentDefinitionOptions
---@return ForestBiomeComponentDefinition
function CcbPlatformContent.ForestBiomeComponent(options) end

---@param options CityDefinitionOptions
---@return CityDefinition
function CcbPlatformContent.City(options) end

---@param options CcbLuaValue
---@return any
function CcbPlatformContent.CityBuilding(options) end

---@param options FactionMissionDefinitionOptions
---@return FactionMissionDefinition
function CcbPlatformContent.FactionMission(options) end

---@param options RegionSettingsCityDefinitionOptions
---@return RegionSettingsCityDefinition
function CcbPlatformContent.RegionSettingsCity(options) end

---@param options ForestBiomeMapgenDefinitionOptions
---@return ForestBiomeMapgenDefinition
function CcbPlatformContent.ForestBiomeMapgen(options) end

---@alias PlatformContentDefinition FurnitureDefinition|MissionDefinition|MonsterAdjustmentDefinition|FactionDefinition|NpcClassDefinition|NpcDefinition|ShopkeeperDefinition|TraitGroupDefinition|OvermapTerrainDefinition|OvermapSpecialDefinition|VehiclePartDefinition|VehicleDefinition|ItemDefinition|RecipeDefinition|NestedRecipeCategoryDefinition|ToolQualityDefinition|SkillDisplayDefinition|SkillDefinition|VitaminDefinition|JsonFlagDefinition|DamageTypeDefinition|MaterialDefinition|AmmunitionTypeDefinition|ItemCategoryDefinition|RecipeCategoryDefinition|ProficiencyCategoryDefinition|ProficiencyDefinition|WeaponCategoryDefinition|RequirementDefinition|RecipeGroupDefinition|ScentTypeDefinition|SpeedDescriptionDefinition|HarvestDropTypeDefinition|HarvestDefinition|BehaviorDefinition|MonsterAttackDefinition|EffectTypeDefinition|WeakpointSetDefinition|FieldTypeDefinition|ItemGroupDefinition|SubBodyPartDefinition|WoundDefinition|BodyPartDefinition|WoundFixDefinition|AnatomyDefinition|BodyGraphDefinition|MonsterDefinition|MoraleTypeDefinition|DiseaseTypeDefinition|MonsterFlagDefinition|SpeciesDefinition|EmissionDefinition|MonsterFactionDefinition|MutationTypeDefinition|ConnectGroupDefinition|MutationCategoryDefinition|ConstructionDefinition|ConstructionCategoryDefinition|ConstructionGroupDefinition|VehiclePartLocationDefinition|MoodFaceDefinition|DamageInfoOrderDefinition|VehiclePartCategoryDefinition|NamedColorDefinition|RotatableSymbolDefinition|AsciiArtDefinition|LimbScoreDefinition|HitRangeDefinition|BashDamageProfileDefinition|ClothingModDefinition|OvermapLandUseCodeDefinition|OvermapVisionDefinition|OvermapLocationDefinition|ProfessionGroupDefinition|MapExtraCollectionDefinition|VehicleGroupDefinition|FaultGroupDefinition|ExplosionLightDefinition|AmmoEffectDefinition|AddictionTypeDefinition|CharacterModifierDefinition|StartLocationDefinition|ClimbingAidDefinition|WeatherTypeDefinition|ScoreDefinition|OverlayOrderDefinition|ZoneTypeDefinition|SpeechPoolDefinition|EndScreenDefinition|ActivityTypeDefinition|HelpTopicDefinition|SnippetCategoryDefinition|PlaylistDefinition|AttackVectorDefinition|MagicTypeDefinition|MovementModeDefinition|RegionSettingsRavineDefinition|RegionSettingsLakeDefinition|RegionSettingsOceanDefinition|RegionSettingsForestDefinition|RegionSettingsRiverDefinition|RegionSettingsForestMapgenDefinition|RegionSettingsMapExtrasDefinition|RegionSettingsTerrainFurnitureDefinition|RegionSettingsForestTrailDefinition|RegionSettingsHighwayDefinition|RegionSettingsDefinition|OptionSliderDefinition|DimensionRegionLayoutDefinition|DimensionDefinition|OmtPlaceholderDefinition|RegionTerrainFurnitureDefinition|ForestBiomeComponentDefinition|CityDefinition|FactionMissionDefinition|RegionSettingsCityDefinition|ForestBiomeMapgenDefinition|ScenarioDefinition|WeatherGeneratorDefinition|BlacklistDefinition|WidgetDefinition|ProfessionDefinition

---@param definition PlatformContentDefinition
function CcbPlatformContent.add(definition) end

---Scenario blacklists replace the earlier list at the owning Mod's load position.
---@param definition PlatformContentDefinition
function CcbPlatformContent.replace(definition) end
---@param definition PlatformContentDefinition Clone of a definition staged earlier by this Mod.
function CcbPlatformContent.edit(definition) end
---Registers a definition at this Mod's load position, adding it when absent or replacing an earlier definition when present.
---@param definition PlatformContentDefinition
function CcbPlatformContent.upsert(definition) end
---@param definition ItemGroupDefinition Entry-only patch for an existing group of the same kind; preserves prior entries and rolls back transactionally.
function CcbPlatformContent.extend_item_group(definition) end
---@param definition ItemGroupDefinition Complete group definition. Adds it when absent or replaces it at the owning Mod's load position when present.
function CcbPlatformContent.upsert_item_group(definition) end

---@param id string Item id staged earlier by this Mod in the current candidate.
---@return ItemDefinition
function CcbPlatformContent.edit_item(id) end

---Register a complete item or template at this Mod's load position, replacing the existing definition if present.
---@param definition ItemDefinition
function CcbPlatformContent.upsert_item(definition) end

---@param id string Recipe id staged earlier by this Mod in the current candidate.
---@return RecipeDefinition
function CcbPlatformContent.edit_recipe(id) end

---@param id string Nested recipe-category id staged earlier by this Mod.
---@return NestedRecipeCategoryDefinition
function CcbPlatformContent.edit_nested_recipe_category(id) end

---@param id string Tool-quality id staged earlier by this Mod.
---@return ToolQualityDefinition
function CcbPlatformContent.edit_tool_quality(id) end

---@param id string Skill display-category id staged earlier by this Mod.
---@return SkillDisplayDefinition
function CcbPlatformContent.edit_skill_display(id) end

---@param id string Skill id staged earlier by this Mod.
---@return SkillDefinition
function CcbPlatformContent.edit_skill(id) end

---@param id string Vitamin id staged earlier by this Mod.
---@return VitaminDefinition
function CcbPlatformContent.edit_vitamin(id) end

---@param id string JSON flag id staged earlier by this Mod.
---@return JsonFlagDefinition
function CcbPlatformContent.edit_json_flag(id) end

---Registers a shared flag, replacing an earlier Mod's definition if present.
---@param definition JsonFlagDefinition
function CcbPlatformContent.upsert_json_flag(definition) end

---@param id string Damage type id staged earlier by this Mod.
---@return DamageTypeDefinition
function CcbPlatformContent.edit_damage_type(id) end

---@param id string Material id staged earlier by this Mod.
---@return MaterialDefinition
function CcbPlatformContent.edit_material(id) end

---@param id string Ammunition-type id staged earlier by this Mod.
---@return AmmunitionTypeDefinition
function CcbPlatformContent.edit_ammunition_type(id) end

---Registers an ammunition type in Mod load order, preserving fields from later JSON overlays.
---@param definition AmmunitionTypeDefinition
function CcbPlatformContent.upsert_ammunition_type(definition) end

---Registers a disassembly definition even if another loaded Mod already defines the result.
---Nonempty inline requirements replace the matching groups from the previous definition.
---@param definition RecipeDefinition A recipe with `uncraft = true`.
function CcbPlatformContent.upsert_uncraft(definition) end

---Retire a recipe in normal Mod load order. Retains its ID and result for native lookup.
---@param id string Stable recipe ID.
---@param result string Result item ID associated with the retired recipe.
function CcbPlatformContent.retire_recipe(id, result) end

---@param id string Item-category id staged earlier by this Mod.
---@return ItemCategoryDefinition
function CcbPlatformContent.edit_item_category(id) end

---@param id string Recipe-category id staged earlier by this Mod.
---@return RecipeCategoryDefinition
function CcbPlatformContent.edit_recipe_category(id) end

---@param id string Proficiency-category id staged earlier by this Mod.
---@return ProficiencyCategoryDefinition
function CcbPlatformContent.edit_proficiency_category(id) end

---@param id string Proficiency id staged earlier by this Mod.
---@return ProficiencyDefinition
function CcbPlatformContent.edit_proficiency(id) end

---@param id string Weapon-category id staged earlier by this Mod.
---@return WeaponCategoryDefinition
function CcbPlatformContent.edit_weapon_category(id) end

---@param id string Reusable requirement id staged earlier by this Mod.
---@return RequirementDefinition
function CcbPlatformContent.edit_requirement(id) end

---Define or change a crafting requirement in Mod load order. Supplied component,
---tool and quality lists replace the corresponding groups. Omitted lists leave
---their groups intact. The optional second builder adds choices by group position
---and has no id or name.
---@param definition RequirementDefinition
---@param alternatives? RequirementDefinition
function CcbPlatformContent.merge_requirement(definition, alternatives) end

---@param id string Recipe-group id staged earlier by this Mod.
---@return RecipeGroupDefinition
function CcbPlatformContent.edit_recipe_group(id) end

---@param id string Scent-type id staged earlier by this Mod.
---@return ScentTypeDefinition
function CcbPlatformContent.edit_scent_type(id) end

---@param id string Speed-description id staged earlier by this Mod.
---@return SpeedDescriptionDefinition
function CcbPlatformContent.edit_speed_description(id) end

---@param id string Harvest-drop type id staged earlier by this Mod.
---@return HarvestDropTypeDefinition
function CcbPlatformContent.edit_harvest_drop_type(id) end

---@param id string Harvest-list id staged earlier by this Mod.
---@return HarvestDefinition
function CcbPlatformContent.edit_harvest(id) end

---@param id string Behavior id staged earlier by this Mod.
---@return BehaviorDefinition
function CcbPlatformContent.edit_behavior(id) end

---@param id string MonsterAttack id staged earlier by this Mod.
---@return MonsterAttackDefinition
function CcbPlatformContent.edit_monster_attack(id) end

---@param id string EffectType id staged earlier by this Mod.
---@return EffectTypeDefinition
function CcbPlatformContent.edit_effect_type(id) end

---@param id string WeakpointSet id staged earlier by this Mod.
---@return WeakpointSetDefinition
function CcbPlatformContent.edit_weakpoint_set(id) end

---@param id string FieldType id staged earlier by this Mod.
---@return FieldTypeDefinition
function CcbPlatformContent.edit_field_type(id) end

---@param id string ItemGroup id staged earlier by this Mod.
---@return ItemGroupDefinition
function CcbPlatformContent.edit_item_group(id) end

---@param id string SubBodyPart id staged earlier by this Mod.
---@return SubBodyPartDefinition
function CcbPlatformContent.edit_sub_body_part(id) end

---@param id string Wound id staged earlier by this Mod.
---@return WoundDefinition
function CcbPlatformContent.edit_wound(id) end

---@param id string BodyPart id staged earlier by this Mod.
---@return BodyPartDefinition
function CcbPlatformContent.edit_body_part(id) end

---@param id string Wound-fix id staged earlier by this Mod.
---@return WoundFixDefinition
function CcbPlatformContent.edit_wound_fix(id) end

---@param id string Anatomy id staged earlier by this Mod.
---@return AnatomyDefinition
function CcbPlatformContent.edit_anatomy(id) end

---@param id string BodyGraph id staged earlier by this Mod.
---@return BodyGraphDefinition
function CcbPlatformContent.edit_body_graph(id) end

---@param id string Monster id staged earlier by this Mod.
---@return MonsterDefinition
function CcbPlatformContent.edit_monster(id) end

---@param id string Morale-type id staged earlier by this Mod.
---@return MoraleTypeDefinition
function CcbPlatformContent.edit_morale_type(id) end

---@param id string Disease-type id staged earlier by this Mod.
---@return DiseaseTypeDefinition
function CcbPlatformContent.edit_disease_type(id) end

---@param id string Monster-flag id staged earlier by this Mod.
---@return MonsterFlagDefinition
function CcbPlatformContent.edit_monster_flag(id) end

---@param id string Species id staged earlier by this Mod.
---@return SpeciesDefinition
function CcbPlatformContent.edit_species(id) end

---@param id string Emission id staged earlier by this Mod.
---@return EmissionDefinition
function CcbPlatformContent.edit_emission(id) end

---@param id string Monster-faction id staged earlier by this Mod.
---@return MonsterFactionDefinition
function CcbPlatformContent.edit_monster_faction(id) end

---@param id string Mutation-type id staged earlier by this Mod.
---@return MutationTypeDefinition
function CcbPlatformContent.edit_mutation_type(id) end

---@param id string Connect-group id staged earlier by this Mod.
---@return ConnectGroupDefinition
function CcbPlatformContent.edit_connect_group(id) end

---@param id string Mutation-category id staged earlier by this Mod.
---@return MutationCategoryDefinition
function CcbPlatformContent.edit_mutation_category(id) end

---@param id string Construction-category id staged earlier by this Mod.
---@return ConstructionCategoryDefinition
function CcbPlatformContent.edit_construction_category(id) end

---@param id string Construction-group id staged earlier by this Mod.
---@return ConstructionGroupDefinition
function CcbPlatformContent.edit_construction_group(id) end

---@param id string Vehicle-part location id staged earlier by this Mod.
---@return VehiclePartLocationDefinition
function CcbPlatformContent.edit_vehicle_part_location(id) end

---@param id string Mood-face id staged earlier by this Mod.
---@return MoodFaceDefinition
function CcbPlatformContent.edit_mood_face(id) end

---@param id string Damage-info order id staged earlier by this Mod.
---@return DamageInfoOrderDefinition
function CcbPlatformContent.edit_damage_info_order(id) end

---@param id string Vehicle-part category id staged earlier by this Mod.
---@return VehiclePartCategoryDefinition
function CcbPlatformContent.edit_vehicle_part_category(id) end

---@param name string Named-color identity staged earlier by this Mod.
---@return NamedColorDefinition
function CcbPlatformContent.edit_named_color(name) end

---@param key string First glyph of a rotatable-symbol group staged earlier by this Mod.
---@return RotatableSymbolDefinition
function CcbPlatformContent.edit_rotatable_symbol(key) end

---@param id string ASCII-art id staged earlier by this Mod.
---@return AsciiArtDefinition
function CcbPlatformContent.edit_ascii_art(id) end

---@param id string Limb-score id staged earlier by this Mod.
---@return LimbScoreDefinition
function CcbPlatformContent.edit_limb_score(id) end

---@param id string Bash-damage profile id staged earlier by this Mod.
---@return BashDamageProfileDefinition
function CcbPlatformContent.edit_bash_damage_profile(id) end

---@param id string Clothing-modification id staged earlier by this Mod.
---@return ClothingModDefinition
function CcbPlatformContent.edit_clothing_mod(id) end

---@param id string Overmap land-use id staged earlier by this Mod.
---@return OvermapLandUseCodeDefinition
function CcbPlatformContent.edit_overmap_land_use_code(id) end

---@param id string Overmap-vision id staged earlier by this Mod.
---@return OvermapVisionDefinition
function CcbPlatformContent.edit_overmap_vision(id) end

---@param id string Overmap-location id staged earlier by this Mod.
---@return OvermapLocationDefinition
function CcbPlatformContent.edit_overmap_location(id) end

---@param id string Profession-group id staged earlier by this Mod.
---@return ProfessionGroupDefinition
function CcbPlatformContent.edit_profession_group(id) end

---@param id string Map-extra collection id staged earlier by this Mod.
---@return MapExtraCollectionDefinition
function CcbPlatformContent.edit_map_extra_collection(id) end

---@param id string Vehicle-group id staged earlier by this Mod.
---@return VehicleGroupDefinition
function CcbPlatformContent.edit_vehicle_group(id) end

---@param id string Fault-group id staged earlier by this Mod.
---@return FaultGroupDefinition
function CcbPlatformContent.edit_fault_group(id) end

---@param id string Explosion-light id staged earlier by this Mod.
---@return ExplosionLightDefinition
function CcbPlatformContent.edit_explosion_light(id) end

---@param id string Ammunition-effect id staged earlier by this Mod.
---@return AmmoEffectDefinition
function CcbPlatformContent.edit_ammo_effect(id) end

---@param id string Addiction-type id staged earlier by this Mod.
---@return AddictionTypeDefinition
function CcbPlatformContent.edit_addiction_type(id) end

---@param id string Character-modifier id staged earlier by this Mod.
---@return CharacterModifierDefinition
function CcbPlatformContent.edit_character_modifier(id) end

---@param id string Start-location id staged earlier by this Mod.
---@return StartLocationDefinition
function CcbPlatformContent.edit_start_location(id) end

---@param id string Climbing-aid id staged earlier by this Mod.
---@return ClimbingAidDefinition
function CcbPlatformContent.edit_climbing_aid(id) end

---@param id string Weather-type id staged earlier by this Mod.
---@return WeatherTypeDefinition
function CcbPlatformContent.edit_weather_type(id) end

---@param id string Score id staged earlier by this Mod.
---@return ScoreDefinition
function CcbPlatformContent.edit_score(id) end

---@return OverlayOrderDefinition Clone of the global overlay-order singleton staged earlier by this Mod.
function CcbPlatformContent.edit_overlay_order() end

---@param id string Zone-type id staged earlier by this Mod.
---@return ZoneTypeDefinition
function CcbPlatformContent.edit_zone_type(id) end

---@param id string Speech-pool id staged earlier by this Mod.
---@return SpeechPoolDefinition
function CcbPlatformContent.edit_speech_pool(id) end

---Appends lines in Mod load order, retaining repeated lines as separate entries.
---@param definition SpeechPoolDefinition
function CcbPlatformContent.append_speech_pool(definition) end

---@param id string End-screen id staged earlier by this Mod.
---@return EndScreenDefinition
function CcbPlatformContent.edit_end_screen(id) end

---@param id string Activity-type id staged earlier by this Mod.
---@return ActivityTypeDefinition
function CcbPlatformContent.edit_activity_type(id) end

---@param id string Help-topic id staged earlier by this Mod.
---@return HelpTopicDefinition
function CcbPlatformContent.edit_help_topic(id) end

---@param id string Snippet-category id staged earlier by this Mod.
---@return SnippetCategoryDefinition
function CcbPlatformContent.edit_snippet_category(id) end

---@param id string Playlist id staged earlier by this Mod.
---@return PlaylistDefinition
function CcbPlatformContent.edit_playlist(id) end

---@param id string Attack-vector id staged earlier by this Mod.
---@return AttackVectorDefinition
function CcbPlatformContent.edit_attack_vector(id) end

---@param id string Magic-type id staged earlier by this Mod.
---@return MagicTypeDefinition
function CcbPlatformContent.edit_magic_type(id) end

---@param id string Movement-mode id staged earlier by this Mod.
---@return MovementModeDefinition
function CcbPlatformContent.edit_movement_mode(id) end

---@param id string Region-settings-ravine id staged earlier by this Mod.
---@return RegionSettingsRavineDefinition
function CcbPlatformContent.edit_region_settings_ravine(id) end

---@param id string Region-settings-lake id staged earlier by this Mod.
---@return RegionSettingsLakeDefinition
function CcbPlatformContent.edit_region_settings_lake(id) end

---@param id string Region-settings-ocean id staged earlier by this Mod.
---@return RegionSettingsOceanDefinition
function CcbPlatformContent.edit_region_settings_ocean(id) end

---@param id string Region-settings-forest id staged earlier by this Mod.
---@return RegionSettingsForestDefinition
function CcbPlatformContent.edit_region_settings_forest(id) end

---@param id string Region-settings-river id staged earlier by this Mod.
---@return RegionSettingsRiverDefinition
function CcbPlatformContent.edit_region_settings_river(id) end

---@param id string Region-settings-forest-mapgen id staged earlier by this Mod.
---@return RegionSettingsForestMapgenDefinition
function CcbPlatformContent.edit_region_settings_forest_mapgen(id) end

---@param id string Region-settings-map-extras id staged earlier by this Mod.
---@return RegionSettingsMapExtrasDefinition
function CcbPlatformContent.edit_region_settings_map_extras(id) end

---@param id string Region-settings-terrain-furniture id staged earlier by this Mod.
---@return RegionSettingsTerrainFurnitureDefinition
function CcbPlatformContent.edit_region_settings_terrain_furniture(id) end

---@param id string Region-settings-forest-trail id staged earlier by this Mod.
---@return RegionSettingsForestTrailDefinition
function CcbPlatformContent.edit_region_settings_forest_trail(id) end

---@param id string Region-settings-highway id staged earlier by this Mod.
---@return RegionSettingsHighwayDefinition
function CcbPlatformContent.edit_region_settings_highway(id) end

---@param id string Region-settings id staged earlier by this Mod.
---@return RegionSettingsDefinition
function CcbPlatformContent.edit_region_settings(id) end

---@param id string Option-slider id staged earlier by this Mod.
---@return OptionSliderDefinition
function CcbPlatformContent.edit_option_slider(id) end

---@param id string Dimension-region-layout id staged earlier by this Mod.
---@return DimensionRegionLayoutDefinition
function CcbPlatformContent.edit_dimension_region_layout(id) end

---@param id string Dimension id staged earlier by this Mod.
---@return DimensionDefinition
function CcbPlatformContent.edit_dimension(id) end

---@param id string Overmap-terrain-placeholder id staged earlier by this Mod.
---@return OmtPlaceholderDefinition
function CcbPlatformContent.edit_omt_placeholder(id) end

---@param id string Region-terrain-furniture id staged earlier by this Mod.
---@return RegionTerrainFurnitureDefinition
function CcbPlatformContent.edit_region_terrain_furniture(id) end

---@param id string Forest-biome-component id staged earlier by this Mod.
---@return ForestBiomeComponentDefinition
function CcbPlatformContent.edit_forest_biome_component(id) end

---@param id string City id staged earlier by this Mod.
---@return CityDefinition
function CcbPlatformContent.edit_city(id) end

---@param id string Faction-mission id staged earlier by this Mod.
---@return FactionMissionDefinition
function CcbPlatformContent.edit_faction_mission(id) end

---@param id string Region-settings-city id staged earlier by this Mod.
---@return RegionSettingsCityDefinition
function CcbPlatformContent.edit_region_settings_city(id) end

---@param id string Forest-biome-mapgen id staged earlier by this Mod.
---@return ForestBiomeMapgenDefinition
function CcbPlatformContent.edit_forest_biome_mapgen(id) end

---@class CcbPlatformNativeEvent
---@field type string Native event type without the `game:` prefix.
---@field turn integer Absolute event turn.
---@field data table<string, boolean|integer|string>
---@field data_types table<string, string>
---Live handles keyed by semantic native event fields. Character-id fields use
---names such as `character`, `attacker`, `killer`, or `victim`. `item` exists
---only for character_wields_item, character_wears_item,
---character_takeoff_item, and character_armor_destroyed when the native event
---actually carries an item_location talker. Only semantic event-field names
---and detached snapshots are exposed; no positional/avatar fallback or
---compatibility aliases are added.
---@field actors table<string, CcbDialogueParticipant|CcbDetachedDialogueParticipant>
---@field participants { speaker?: CcbNativeEventCreature, interlocutor?: CcbNativeEventCreature }

---@class CcbPlatformBeforInstallsCbmData
---@field character integer Patient character id.
---@field installer integer Installer character id.
---@field bionic string Bionic id being considered for installation.
---@field autodoc boolean Whether this is an autodoc installation.

---@class CcbPlatformBeforInstallsCbmActors
---@field character GameHandle Patient Character.
---@field installer GameHandle Installer Character; may be the same as the patient.

---@class CcbPlatformBeforInstallsCbmEvent: CcbPlatformNativeEvent
---@field type 'befor_installs_cbm' Lua-only synchronous installation permission request.
---@field data CcbPlatformBeforInstallsCbmData
---@field actors CcbPlatformBeforInstallsCbmActors

---@class CcbPlatformCharacterGenderChangedData
---@field character integer Character id.
---@field old_male boolean Gender before the change.
---@field new_male boolean Gender after the change.

---@class CcbPlatformCharacterGenderChangedActors
---@field character GameHandle Character whose gender changed.

---@class CcbPlatformCharacterGenderChangedEvent: CcbPlatformNativeEvent
---@field type 'character_gender_changed'
---@field data CcbPlatformCharacterGenderChangedData
---@field actors CcbPlatformCharacterGenderChangedActors

---@class CcbNativeEventCreature
---@field kind 'avatar'|'npc'|'monster'|'creature'
---@field dead boolean Native death state captured for this event.
---@field position TripointCoord Absolute map-square position, including for a dead participant.
---@field species string[] Species IDs for a monster participant.

---@class CcbDetachedDialogueParticipant
---@field kind 'computer'|'zone'|'topic'|'talker'|'item' Detached participant kind.
---@field name string Bounded display name snapshot.
---@field position TripointCoord Bounded absolute map-square position snapshot.

---@alias CcbDialogueParticipant GameHandle|CcbDetachedDialogueParticipant

---@class CcbPlatformDialogueStartHook
---@field speaker CcbDialogueParticipant Actual dialogue speaker; no positional avatar fallback.
---@field interlocutor CcbDialogueParticipant The exact entity handle or detached non-entity snapshot.
---@field initial_topic string Initial dialogue topic id.
---@field by_radio? boolean Present and true only when the dialogue runs over radio contact.
---@field reason? string Present only when the dialogue was opened with a reason string.

---@class CcbPlatformDialogueOptionHook
---@field speaker CcbDialogueParticipant Actual dialogue speaker; no positional avatar fallback.
---@field interlocutor CcbDialogueParticipant The exact entity handle or detached non-entity snapshot.
---@field current_topic string Topic being left.
---@field selected_topic string Topic selected by the native dialogue response.
---@field by_radio? boolean Present and true only when the dialogue runs over radio contact.
---@field reason? string Present only when the dialogue was opened with a reason string.

---@class CcbPlatformDialogueEndHook
---@field speaker CcbDialogueParticipant Actual dialogue speaker; no positional avatar fallback.
---@field interlocutor CcbDialogueParticipant The exact entity handle or detached non-entity snapshot.
---@field last_topic string Last processed dialogue topic id.
---@field by_radio? boolean Present and true only when the dialogue runs over radio contact.
---@field reason? string Present only when the dialogue was opened with a reason string.

---@class CcbPlatformAvatarFatalHook
---@field hook 'on_avatar_fatal'
---@field character GameHandle Avatar at the synchronous fatal-damage boundary.
---@field killer? GameHandle Creature credited with the fatal damage, when still available.
---@field cancellable true Returning false prevents death by restoring each vital body part to at least one HP.
---A surviving Avatar's fatal-damage killer credit is cleared after the hook dispatch.
---@field results table Aggregate results from earlier handlers; `allowed` is false after a veto.

---@class CcbPlatformNpcFatalHook
---@field hook 'on_npc_fatal'
---@field character GameHandle NPC at the synchronous fatal-damage boundary.
---@field killer? GameHandle Creature credited with the fatal damage, when available.
---@field cancellable true Returning false prevents death by restoring each vital body part to at least one HP.
---@field results table Aggregate results from earlier handlers; `allowed` is false after a veto.

---@class CcbPlatformRuntime
end
local CcbPlatformRuntime = {}

---@param id string
---@param callback fun(...: any): any
---@param payload_version? integer
function CcbPlatformRuntime.handler(id, callback, payload_version) end

---Calls the last active Mod's named handler with copied numeric arguments.
---Available inside runtime callbacks, including detached save reconstruction.
---Provider lookup follows active Mod order on every call and follows hot reload.
---Errors, missing handlers and nonnumeric or nonfinite results raise an error.
---@param id string Handler registered with runtime.handler.
---@param ... number Finite numeric arguments.
---@return number value Exactly one finite numeric result.
function CcbPlatformRuntime.call_number(id, ...) end

---Call the last active Mod's named behavior with the exact live Character.
---The Character is rebound to the provider's runtime; no Lua userdata is shared between states.
---Provider lookup follows active Mod order and hot reload on every call. Handler errors propagate.
---Requires a live runtime callback; missing, stale or non-Character targets fail without selecting another actor.
---@param id string Handler registered with runtime.handler; receives one GameHandle.
---@param character GameHandle Exact live avatar or NPC owned by the calling runtime.
---@return nil Handler results are ignored.
function CcbPlatformRuntime.call_character(id, character) end

---Call the last active Mod's named behavior with an exact live Creature, or an explicit absent actor.
---Handles are rebound to the provider; missing, stale or non-Creature handles fail without selecting another actor.
---Nil clears the provider's implicit actor for this callback. Character-only services reject monster actors.
---Provider lookup follows active Mod order and hot reload. Requires a live runtime callback; errors propagate.
---@param id string Handler registered with runtime.handler; receives one GameHandle or nil.
---@param creature? GameHandle Exact live avatar, NPC or monster; nil preserves an absent actor.
---@return nil Handler results are ignored.
function CcbPlatformRuntime.call_creature(id, creature) end

---@class PlatformCallEocOptions
---@field u? GameHandle Primary actor passed as payload.u.
---@field npc? GameHandle Secondary actor passed as payload.npc.
---@field vars? table<string, boolean|number|string|TripointCoord|table> Flat variables shared across the call.

---Call the last active Mod's named behavior with { u, npc, vars } and return its boolean outcome (nil counts as true).
---@param id string Handler registered with runtime.handler.
---@param options? PlatformCallEocOptions
---@return boolean
function CcbPlatformRuntime.call_eoc(id, options) end

---Register one per-Character recurring policy. The effect handler runs only
---when the Character-local due turn is reached; the interval handler runs on
---initial enrollment and after every due effect and must return 1..31536000
---integral turns. Due state is stored on each Character and survives save/load.
---@param effect_handler string Registered handler receiving PlatformCharacterRecurringPayload.
---@param interval_handler string Registered handler receiving PlatformCharacterRecurringPayload and returning integer turns.
function CcbPlatformRuntime.character_recurring(effect_handler, interval_handler) end

---@class PlatformCharacterRecurringPayload
---@field character GameHandle Generation-safe Character handle.
---@field first_schedule boolean True while initializing this Character's first due turn.
---@field due_turn? integer Absolute due turn when an effect is running.
---@field overdue_turns integer Non-negative lateness at invocation.

---@class PlatformNativeEventParticipant
---@field kind 'avatar'|'npc'|'monster'|'creature'
---@field dead boolean Native death state at event dispatch, even when the live handle is already unusable.
---@field species string[] Complete native monster species; empty for other Creature kinds.

---@class PlatformNativeEventPayload
---@field data table<string,any> Copied native event fields.
---@field data_types table<string,string> Native type tags for data fields.
---@field actors table<string,any> Live generation-bound handles and typed talkers; dead handles remain unusable.
---@field participants table<string,PlatformNativeEventParticipant> Copied explicit Creature talkers under speaker/interlocutor; no inferred avatar participant.

---@class PlatformAvatarDeathPayload
---@field character_id integer Copied native avatar ID.
---@field position TripointCoord Copied absolute map-square position at final death.
---@field dimension string Copied dimension ID at final death.
---@field whole_body_effects table<string, integer> Whole-body effect IDs and their copied intensities at final death.

---Character lifecycle events supply the live actor in `payload.actors.character`.
---`character_ready` also sets `payload.new_character` and runs once per native
---initialization or load. Early load notifications are delivered at world readiness.
---`character_conditions_changed` runs after native trait or bionic changes.
---`avatar_death` receives PlatformAvatarDeathPayload after rescue hooks, before
---messages are disabled. It runs once before the death camera, with no live actor handle.
---`game:befor_installs_cbm` receives CcbPlatformBeforInstallsCbmEvent before
---installation costs or surgery. Returning false cancels the attempt; true, nil,
---or no return allows native checks to continue. The first false stops dispatch.
---Errors and invalid return types are logged and ignored. Other event returns
---are ignored. The permission is not rechecked during an ongoing operation.
---`game:character_gender_changed` receives CcbPlatformCharacterGenderChangedEvent
---synchronously after a net gender change. Handler returns cannot cancel the
---change or stop other observers. Construction, loading, character creation,
---and initial multiplayer snapshots do not notify. Later local replica changes
---notify locally; this subscription does not itself transmit network events.
---@param event_name string `world_ready`, `before_save`, `after_save`, `shutdown`, `character_ready`, `character_conditions_changed`, `avatar_death`, `game:befor_installs_cbm`, `game:character_gender_changed`, or `game:<event>`.
---@param handler_id string
function CcbPlatformRuntime.on(event_name, handler_id) end

---@class CcbNativeHookOptions
---@field priority? integer Native signed-int execution priority; defaults to zero. Higher priorities run first across Mods. Equal priorities retain Mod-load and subscription order.

---@param hook_name string Native synchronous hook name from the checked hook catalog.
---@param handler_id string Named Platform handler.
---@param options? CcbNativeHookOptions Optional ordering within this hook; handler payload versions are independent.
---Each dispatch snapshots its subscriber order; registrations made by callbacks begin on later dispatches.
function CcbPlatformRuntime.hook(hook_name, handler_id, options) end

---Render a low-level Lua-owned topic inside the native NPC dialogue window.
---The named handler receives CcbPlatformDialogueRenderHook for both phases.
---A topic id cannot also be registered with ccb.dialogue.register_topic.
---@param topic_id string Native dialogue topic id.
---@param handler_id string Named Platform handler returning a line or response array.
function CcbPlatformRuntime.dialogue_topic(topic_id, handler_id) end

---@class CcbPlatformDialogueResponse
---@field text string Player response displayed by the native dialogue window.
---@field topic? string Next native or Lua-owned topic; defaults to `TALK_NONE`.

---@class PlatformDialogueContext
do
local PlatformDialogueContext = {}

---@return boolean Whether this callback-scoped context can still be used.
function PlatformDialogueContext:valid() end

---@return integer Current dialogue session generation; stale contexts cannot be reused.
function PlatformDialogueContext:generation() end

---@return string Native dialogue topic currently being rendered or selected.
function PlatformDialogueContext:topic() end

---Read raw current-item ID text from this live dialogue frame, without ID validation.
---An activated EOC uses its own copied frame and does not inherit the source frame's current item.
---@return string
function PlatformDialogueContext:topic_item() end

---Sample a native technique for the live speaker against its Creature interlocutor.
---Available in read callbacks. Advances the shared native RNG without executing an attack;
---retains native tec_none/empty fallback text and requires this context to remain valid.
---@param critical boolean
---@param dodge_counter boolean
---@param block_counter boolean
---@param blacklist? (string|GameId)[] Raw technique IDs; duplicates/order preserved, typed entries use martial_art_technique kind.
---@return string technique Native ID text, including the no-selection fallback.
function PlatformDialogueContext:sample_technique(critical, dodge_counter, block_counter, blacklist) end

---@return boolean
function PlatformDialogueContext:has_speaker() end

---@return boolean
function PlatformDialogueContext:has_interlocutor() end

---Query the current native beta talker using the native safe-space check.
---Available only during the callback; returns false without beta and retains no actor
---reference.
---@return boolean
function PlatformDialogueContext:interlocutor_at_safe_space() end

---Return the native dialogue's assigned-mission list size, filtered for its alpha owner.
---This reads the live dialogue list and is available only during its callback session.
---@return integer
function PlatformDialogueContext:assigned_mission_count() end

---Clear the current native NPC interlocutor's selected mission using the
---native TALK `clear_mission` behavior, including its follow-up and selection
---ordering. Only available during a writable `on_action` callback; non-NPC
---interlocutors and missing/unassigned selections keep the native no-op behavior.
function PlatformDialogueContext:clear_selected_mission() end

---Apply the native TALK mission-success operation to the current NPC interlocutor's
---selected mission. This preserves native mission wrap-up, NPC opinion, and faction
---reputation changes. Only available during a writable `on_action` callback; a
---non-NPC interlocutor or missing selection keeps the native no-op behavior.
function PlatformDialogueContext:succeed_selected_mission() end

---Apply the native TALK mission-failure operation to the current NPC
---interlocutor's selected mission. This preserves its opinion penalty and
---native mission failure processing. Only available during a writable
---`on_action` callback; a non-NPC interlocutor or missing selection keeps
---the native no-op behavior.
function PlatformDialogueContext:fail_selected_mission() end

---Apply the native TALK end-conversation operation to the current NPC
---interlocutor, including its message and `TALK_DONE` first topic. Only
---available during a writable `on_action` callback; non-NPC interlocutors
---keep the native no-op behavior.
function PlatformDialogueContext:end_interlocutor_conversation() end

---Open the native trade window or queue it for the remote player. Only available during a writable response action.
function PlatformDialogueContext:start_trade() end

---Write the live speaker's native string variable and emit the native variable-changed event. Only available during a writable response action.
---@param key string Native key, with no added prefix.
---@param value string Saved native value.
function PlatformDialogueContext:set_speaker_variable_string(key, value) end

---Grant one native-default item to the current native dialogue alpha.
---Only available in a writable `on_action` callback. Preserves native
---i_add_or_drop behavior, default ammunition, one charge for charge-counted
---items, PRESERVE_SPAWN_LOC, and the beta-dependent native popup. This API
---accepts only a typed item ID; it does not model item groups or EOC selectors.
---@param item_type GameId GameId<item>
function PlatformDialogueContext:grant_item_to_speaker(item_type) end

---@class PlatformPurchasePetOptions
---@field cost? number Payment amount; defaults to 0 and follows native truncation to integer.
---@field count? number Number to place; defaults to 1 and follows native truncation to integer.
---@field pacified? boolean Whether each placed pet receives the native pacified effect.
---@field name? string Plain, already translated display name; omitted or empty uses native unnamed-pet feedback.

---Buy a pet through the native dialogue alpha and beta talkers. Native payment,
---placement, pet/pacified state, naming, and feedback are preserved. A false
---result means the native buyer rejected the purchase; partial placement still
---uses the native success result. Only available in writable `on_action`.
---@param monster_type GameId GameId<monster>
---@param options? PlatformPurchasePetOptions
---@return boolean native_result
function PlatformDialogueContext:purchase_pet(monster_type, options) end

---Query the current native dialogue interlocutor for an effect. With no
---explicit body-part parameter, this preserves TALK's implicit lookup using
---the current dialogue reason when it names a valid body part.
---@param effect_type GameId GameId<effect>
---@return boolean
function PlatformDialogueContext:has_interlocutor_effect(effect_type) end

---@return boolean
function PlatformDialogueContext:by_radio() end

---@return boolean
function PlatformDialogueContext:has_reason() end

---@return string
function PlatformDialogueContext:reason() end

---Offer a carried item to the current interlocutor from a writable `on_action` callback.
---Local offers return the native result immediately. A remote NPC offer queues
---selection and returns an empty string while pending. The final result is stored
---in the dialogue reason before the next topic. Non-NPC talkers use their native
---override; the base talker returns "Nope.".
---@param use_item boolean True asks the interlocutor to use, consume, or equip the offered item; false asks it to carry the item.
---@return string native_reason
function PlatformDialogueContext:offer_item_to_interlocutor(use_item) end

---@param kind string
---@param difficulty integer
---@param skill? string
---@return integer
function PlatformDialogueContext:trial_chance(kind, difficulty, skill) end

---@param kind string
---@param difficulty integer
---@param skill? string
---@return boolean
function PlatformDialogueContext:roll_trial(kind, difficulty, skill) end

---@param text string Raw native text; empty, long and embedded-NUL bytes are passed to the native parser without an extra byte limit.
---@param item_id? string Raw native item ID; omitted or empty means the native null ID. Native registration and diagnostic behavior is retained.
---Expands snippets and tags once against this live dialogue, including its context variables, using the shared native RNG. Requires a valid context; does not write dialogue variables.
---@return string
function PlatformDialogueContext:expand_text(text, item_id) end

---Translate a line with the live native participants' grammatical genders.
---Retains native dialogue catalog contexts; does not expand snippets or dialogue tags.
---@param text string Source text, including empty or embedded-NUL text.
---@param participants ('speaker'|'interlocutor')[] Participants whose genders affect the translation.
---@return string
function PlatformDialogueContext:gendered_text(text, participants) end

---@return CcbDialogueParticipant|nil
function PlatformDialogueContext:speaker() end

---@return CcbDialogueParticipant|nil
function PlatformDialogueContext:interlocutor() end

---@param key string
---@return boolean|number|string|NullValue|nil value
function PlatformDialogueContext:get(key) end

---Read this live frame's native string slot; missing is nil, present Null/type mismatch is empty.
---Preserves native type diagnostics without serializing arrays; usable only while this context is valid.
---@param key string Raw native variable key, including empty, NUL-containing and long text.
---@return string|nil value
function PlatformDialogueContext:get_string(key) end

---@param key string
---@return number|nil value
function PlatformDialogueContext:get_number(key) end

---Read the live native speaker's variable string slot, independently of its converted handle kind.
---Missing is nil; present Null is empty, and other type mismatches preserve native diagnostics.
---@param key string Raw native variable key, including empty, NUL-containing and long text.
---@return string|nil value
function PlatformDialogueContext:speaker_variable_string(key) end

---Read the live native interlocutor's variable string slot, independently of its converted handle kind.
---Missing is nil; present Null is empty, and other type mismatches preserve native diagnostics.
---@param key string Raw native variable key, including empty, NUL-containing and long text.
---@return string|nil value
function PlatformDialogueContext:interlocutor_variable_string(key) end

---@param key string
---@param value boolean|number|string|NullValue|nil
function PlatformDialogueContext:set(key, value) end

---@param key string
function PlatformDialogueContext:remove(key) end

---@param key string
---@param value boolean
function PlatformDialogueContext:set_conditional(key, value) end

---@param key string
---@return boolean
function PlatformDialogueContext:evaluate_conditional(key) end

---@class CcbPlatformDialogueDeferredTranslation
---@field context? string Optional GNU gettext context for the source text.

---@class CcbPlatformDialogueResponseDescriptor
---@field text string Player response displayed by the native dialogue window.
---@field text_translation? CcbPlatformDialogueDeferredTranslation Explicitly defer translation of `text`; an empty table means no context. Without this field, `text` stays literal.
---@field topic? string Next native or Lua-owned topic; defaults to `TALK_NONE`.
---@field condition? boolean|fun(context: PlatformDialogueContext): boolean Evaluated while generating the response; false hides it unless failure UI is configured.
---@field text_condition? boolean|fun(context: PlatformDialogueContext): boolean Evaluated during option-line creation after
---response generation and speaker effects; false displays `false_text`.
---@field false_text? string Alternate response text; requires `text_condition` and stays literal unless `false_text_translation` is provided.
---@field false_text_translation? CcbPlatformDialogueDeferredTranslation Explicitly defer translation of `false_text`; requires `false_text` and `text_condition`.
---@field success_consequence? 'none'|'hostile'|'helpless'|'action' Native success consequence applied by the response effect.
---@field switch? boolean Stop later switch responses after this response matches.
---@field default? boolean This switch response is the fallback when no earlier switch response matched.
---@field on_action? fun(context: PlatformDialogueContext, trial_success: boolean): nil Runs in the selected native success/failure effect stage before opinion and hostility checks; return values are ignored.
---@field success_opinion? table<string, integer> Native success opinion deltas (`trust`, `fear`, `value`, `anger`, `owed`, `sold`), applied after `on_action`.
---@field on_select? fun(context: PlatformDialogueContext): string|{ topic?: string }|nil Runs after the native response effect and may override its next topic.

---@alias CcbPlatformDialogueResponses CcbPlatformDialogueResponseDescriptor[]|fun(context: PlatformDialogueContext): CcbPlatformDialogueResponseDescriptor[]

---@class CcbPlatformDialogueTopicDescriptor
---@field id string Native dialogue topic id.
---The callback runs when the line is generated. Translate each source fragment with `ccb.services.translate` inside it, then compose the returned strings with Lua's `..` operator to preserve separate gettext keys and contexts.
---@field dynamic_line string|fun(context: PlatformDialogueContext): string
---@field dynamic_line_translation? CcbPlatformDialogueDeferredTranslation Explicitly defer translation of a static `dynamic_line`; without this field, static lines and callback results stay literal.
---@field responses CcbPlatformDialogueResponses
---@field on_enter? fun(context: PlatformDialogueContext): nil Writable callback run in the native speaker-effect stage after response generation. Store any once-only marker explicitly on the intended actor.
---@field speaker_effects? (fun(context: PlatformDialogueContext): nil)|(fun(context: PlatformDialogueContext): nil)[] Alternative function or ordered callback array for the same stage; takes precedence over on_enter.

---@class CcbPlatformDialogueExtensionDescriptor
---@field id string Native dialogue topic id to extend.
---@field insert_before_standard_exits? boolean Insert responses before the native standard exits.
---@field responses CcbPlatformDialogueResponses

---@class CcbPlatformDialogueLimits
---@field topics integer
---@field extensions integer
---@field responses_per_topic integer
---@field id_bytes integer
---@field text_bytes integer

---@class CcbPlatformDialogueApi
local CcbPlatformDialogueApi = {}

---@param descriptor CcbPlatformDialogueTopicDescriptor
---@return integer registration_id
function CcbPlatformDialogueApi.register_topic(descriptor) end

---@param descriptor CcbPlatformDialogueExtensionDescriptor
---@return integer registration_id
function CcbPlatformDialogueApi.extend_topic(descriptor) end

---@return CcbPlatformDialogueLimits
function CcbPlatformDialogueApi.limits() end

---@class CcbPlatformDialogueRenderHook
---@field speaker CcbDialogueParticipant Actual dialogue speaker; no positional avatar fallback.
---@field interlocutor CcbDialogueParticipant The exact entity handle or detached snapshot.
---@field has_speaker boolean Whether the native speaker exists.
---@field has_interlocutor boolean Whether the native interlocutor exists.
---@field by_radio boolean Whether the dialogue is using radio contact.
---@field reason string Dialogue reason, possibly empty.
---@field topic string Topic currently being rendered.
---@field phase 'line'|'responses' Return a string for `line`, or CcbPlatformDialogueResponse[] for `responses`.

---@class PlatformTaskMigration
---@field task_id integer
---@field handler_id string
---@field owner 'character'|'world'
---@field from_version integer
---@field to_version integer

---Supply migrations before tasks with different payload versions are processed.
---Missing handlers or failed
---payload migrations discard the affected persistent tasks, including on script reload.
---Detailed reasons go to debug.log; the message log summarizes discarded task counts.
---@param handler_id string
---@param from_version integer
---@param to_version integer
---@param callback fun(payload: table<string, boolean|integer|number|string|NullValue|TripointCoord|any[]>, migration: PlatformTaskMigration): table<string, boolean|integer|number|string|NullValue|TripointCoord|any[]>
function CcbPlatformRuntime.migrate_task_payload(handler_id, from_version, to_version, callback) end

---@class CcbPlatformStateKeyPage
---@field items string[] Copied keys in bytewise lexicographic order; values are not included.
---@field total integer Number of keys in this Mod and scope at snapshot time.
---@field matched integer Keys strictly after the cursor, including this page.
---@field returned integer Number of keys in items.
---@field limit integer Requested page limit.
---@field truncated boolean More keys matched than fit in this page.
---@field next_after? string Exclusive cursor for the next page; nil on the last page.

---@class CcbPlatformStateScope
local CcbPlatformStateScope = {}

---@param key string
---@param fallback? boolean|integer|number|string|NullValue|TripointCoord|any[]
---@return boolean|integer|number|string|NullValue|TripointCoord|any[]|nil
function CcbPlatformStateScope.get(key, fallback) end

---@param key string
---@param value boolean|integer|number|string|NullValue|TripointCoord|any[]|nil
function CcbPlatformStateScope.set(key, value) end

---Read-only discovery for this Mod's selected scope after world_ready.
---Each call observes current state; restart pagination if keys change between calls.
---@param after_key? string Exclusive bytewise cursor, not required to identify an existing key.
---@param requested_limit? integer 1..200; defaults to 20.
---@return CcbPlatformStateKeyPage
function CcbPlatformStateScope.keys(after_key, requested_limit) end

---@class CcbPlatformState
---@field character CcbPlatformStateScope
---@field world CcbPlatformStateScope

---@class PlatformTaskPayload
---@field id integer
---@field due_turn integer
---@field overdue_turns integer
---@field recurring boolean
---@field interval_turns integer
---@field next_due_turn? integer
---@field owner 'character'|'world'
---@field owner_mod_id string Exact owning Platform Mod id.
---@field actor? GameHandle Transient callback-only exact live Character, Item, Monster, or Vehicle handle; never persisted in the payload.
---@field actor_kind? 'character'|'item'|'monster'|'vehicle' Transient callback-only actor kind; nil when there is no actor.
---@field actor_character_id? integer Transient callback-only stable Character id; nil for an Item, Monster, Vehicle, or absent actor.
---@field actor_item_uid? integer Transient callback-only stable Item uid; nil for a Character, Monster, Vehicle, or absent actor.
---@field actor_monster_uid? integer Transient callback-only stable Monster uid; nil for a Character, Item, Vehicle, or absent actor.
---@field actor_vehicle_uid? integer Transient callback-only stable Vehicle uid; nil for a Character, Item, Monster, or absent actor.
---@field participants table<string, GameHandle> Transient callback-only exact live required participant handles keyed by role; never persisted in the payload.
---@field payload_version integer
---@field payload table<string, boolean|integer|number|string|NullValue|TripointCoord|any[]> Persistent scalar or dense-array payload; live GameHandle values are rejected and never stored.

---@class CcbPlatformTaskParticipantDescriptor
---@field kind 'character'|'item'|'monster'|'vehicle' Persisted participant identity kind.
---@field character_id? integer Stable Character id; nil unless kind is 'character'.
---@field item_uid? integer Stable Item uid; nil unless kind is 'item'.
---@field monster_uid? integer Stable Monster uid; nil unless kind is 'monster'.
---@field vehicle_uid? integer Stable Vehicle uid; nil unless kind is 'vehicle'.
---@field pending boolean True when this required participant is unavailable; the whole task retries after 3600 turns without invoking its handler or scheduling its next recurring cycle.

---Detached task data: later cancellation or scheduling does not change this snapshot.
---@class CcbPlatformTaskSnapshot
---@field id integer
---@field handler string
---@field due_turn integer
---@field remaining_turns integer
---@field overdue_turns integer
---@field recurring boolean
---@field interval_turns integer
---@field owner 'character'|'world'
---@field owner_mod_id string Exact owning Platform Mod id.
---@field actor_kind? 'character'|'item'|'monster'|'vehicle' Actor identity kind; nil when there is no actor.
---@field actor_character_id? integer Stable Character id; nil unless actor_kind is 'character'.
---@field actor_item_uid? integer Stable Item uid; nil unless actor_kind is 'item'.
---@field actor_item_pending boolean True when an Item actor is absent from the bounded loaded lookup; the task retries after 3600 turns without invoking its handler or scheduling its next recurring cycle.
---@field actor_monster_uid? integer Stable Monster uid; nil unless actor_kind is 'monster'.
---@field actor_monster_pending boolean True when a Monster actor is absent from the loaded creature lookup; the task retries after 3600 turns without invoking its handler or scheduling its next recurring cycle.
---@field actor_vehicle_uid? integer Stable Vehicle uid; nil unless actor_kind is 'vehicle'.
---@field actor_vehicle_pending boolean True when a Vehicle actor is absent from the loaded map lookup; the task retries after 3600 turns without invoking its handler or scheduling its next recurring cycle.
---@field participants table<string, CcbPlatformTaskParticipantDescriptor> Required participant descriptors keyed by validated role name; if any participant is pending, the whole task retries after 3600 turns without invoking its handler or scheduling its next recurring cycle.
---@field payload_version integer
---@field handler_available boolean
---@field payload_current boolean
---@field payload table<string, boolean|integer|number|string|NullValue|TripointCoord|any[]>

---@class CcbPlatformTaskPage
---@field items CcbPlatformTaskSnapshot[]
---@field total integer
---@field returned integer
---@field limit integer
---@field truncated boolean

---@class CcbPlatformTasks
end
local CcbPlatformTasks = {}

---@param turns integer Non-negative delay in game turns.
---@param handler_id string
---@param payload? table<string, boolean|integer|number|string|NullValue|TripointCoord|any[]> Persistent scalar or dense-array payload; live GameHandle values are rejected and never stored.
---@param payload_version? integer
---@param scope? 'character'|'world'
---@param actor? GameHandle Exact live Character, Item, Monster, or Vehicle handle; only the stable actor identity is persisted and the live handle is callback-transient.
---@param participants? table<string, GameHandle> Optional required participant handles keyed by unique role names; at most 4 participants. Role names must match ASCII `[A-Za-z_][A-Za-z0-9_]{0,31}`.
---@return integer task_id
function CcbPlatformTasks.after(turns, handler_id, payload, payload_version, scope, actor, participants) end

---Schedule a saved callback on the Character's own turn. The callback receives
---the exact Character and its original absolute due turn.
---A callback queued during a turn pass for the current or a past turn runs on the next pass, including nested queue dispatch.
---@param character GameHandle Exact live Character.
---@param turns integer Signed delay in turns whose absolute due turn fits the game calendar. Past due turns are retained without clamping.
---@param handler_id string Registered handler with payload fields `character` and `due_turn`.
---@param data? table<string,boolean|number|string|NullValue|TripointCoord|any[]> Copied saved callback data, returned as payload.data. Each value uses the saved-value bridge's 512-node, eight-level array and 8192-byte string bounds. Boolean and integer types, explicit NullValue slots and absolute map-square coordinates are preserved; live handles and functions are rejected.
function CcbPlatformTasks.after_character_turn(character, turns, handler_id, data) end

---Inspect this Mod's saved queue on the exact Character, including tasks restored from a save.
---Does not search other characters or the shared avatar queue; it does not enqueue or consume a task.
---@param character GameHandle Exact live Character.
---@param handler_id string Named handler whose queued entries are queried.
---@return boolean queued
function CcbPlatformTasks.has_character_turn(character, handler_id) end

---Append a saved callback to the shared avatar-turn queue, after local character tasks.
---Each call adds an independent entry; an already-due callback runs on the next queue pass.
---The callback receives the current avatar as character and the original absolute due_turn.
---@param turns integer Signed delay in turns, within the game calendar.
---@param handler_id string Registered named handler.
function CcbPlatformTasks.after_avatar_turn(turns, handler_id) end

---Keep one saved callback per Mod and handler on the avatar turn, after their local tasks.
---An existing callback keeps its deadline. An already-due callback runs on the next global queue pass.
---@param turns integer Signed delay in turns, within the game calendar.
---@param handler_id string Registered handler receiving the current avatar as character and the absolute due_turn.
function CcbPlatformTasks.ensure_avatar_turn(turns, handler_id) end

---Check whether this Mod already has the named callback on the avatar turn queue.
---@param handler_id string
---@return boolean
function CcbPlatformTasks.has_avatar_turn(handler_id) end

---Cancels a pending task, including one due this turn whose callback has not started.
---@param task_id integer
---@return boolean cancelled
function CcbPlatformTasks.cancel(task_id) end

---@class PlatformChoice
---@field position? Tripoint Loaded abs_ms map marker. Supply for every entry or none.
---@field id string Stable value returned to Lua when selected.
---@field label string Player-facing label.
---@field description? string Optional longer explanation.
---@field enabled? boolean Whether the choice can be selected; defaults to true.

---@class PlatformTextInputOptions
---@field initial? string Initial editable value.
---@field description? string Help text displayed with the input.
---@field width? integer Input width from zero through 240 cells; zero uses the native default.
---@field max_length? integer Maximum Unicode characters, from one through 32768.
---@field only_digits? boolean Reject non-digit input.

---@class PlatformCanvasOptions
---@field title? string Nonempty title, at most 256 bytes.
---@field width? integer Logical pixel width, 1..2048; default 960.
---@field height? integer Logical pixel height, 1..2048; default 720.
---@field allow_quit? boolean Allow the native close control and QUIT action; default true. Otherwise the callback must provide a close button.
---@field music? string Existing audio file relative to the owning Mod. Canonical paths must remain inside that Mod; temporary music is restored on exit.

---@class PlatformCanvasContext
---@field width integer Logical pixel width (not the scaled window width); read-only.
---@field height integer Logical pixel height; read-only.
---@field elapsed_ms integer Monotonic real milliseconds since opening; read-only.
---@field delta_ms integer Real milliseconds since the previous frame, capped at 250; read-only.
do
local PlatformCanvasContext = {}

---Every method and property rejects use after its frame callback returns.
---@return boolean open
function PlatformCanvasContext:is_open() end

function PlatformCanvasContext:close() end

---Primitives share a 4096-operation limit per frame and are clipped to the canvas. Coordinates are finite, within +/-8192; sizes within 0..8192. Colors use finite 0..1 RGBA.
---@param x number
---@param y number
---@param width number
---@param height number
---@param r number
---@param g number
---@param b number
---@param a number
function PlatformCanvasContext:rect(x, y, width, height, r, g, b, a) end

---@param x number
---@param y number
---@param value string Text up to 4096 bytes; no NUL.
---@param r number
---@param g number
---@param b number
---@param a number
function PlatformCanvasContext:text(x, y, value, r, g, b, a) end

---@param id string Registered tileset tile id, at most 256 bytes.
---@param x number
---@param y number
---@param width number
---@param height number
---@return boolean drawn False when the tile or texture is unavailable.
function PlatformCanvasContext:sprite(id, x, y, width, height) end

---@param id string Stable nonempty button id up to 96 bytes; unique within the frame.
---@param label string Label up to 512 bytes.
---@param x number
---@param y number
---@param width number Positive width.
---@param height number Positive height.
---@param request_focus? boolean Request keyboard focus; default false.
---@return boolean clicked
function PlatformCanvasContext:button(id, label, x, y, width, height, request_focus) end

---@class CcbPlatformPresentation
end
local CcbPlatformPresentation = {}

---Runtime callbacks in a ready world only. Uses native ImGui/tileset rendering, fits logical pixels to the display, and does not advance game turns. Nested canvases are rejected. Callback errors close the window, invalidate the frame and propagate; music is restored on every exit.
---@param options PlatformCanvasOptions
---@param draw fun(context: PlatformCanvasContext) Frame-local drawing and interaction callback; do not retain the context.
---@return boolean available False without a graphical renderer; the callback is never invoked in that case.
function CcbPlatformPresentation.canvas(options, draw) end

---Play an existing Mod-relative audio asset from a runtime callback. Canonical paths must stay inside the owning Mod. No-op without sound support.
---@param file string Relative audio path, at most 1024 bytes.
---@param volume? integer Native volume 0..128, default 100.
function CcbPlatformPresentation.play_sound(file, volume) end

---@param message string
function CcbPlatformPresentation.notice(message) end

---@param question string
---@return boolean confirmed
function CcbPlatformPresentation.confirm(question) end

---@param prompt string
---@param entries PlatformChoice[] Dense one-based array, including an empty menu; holes and non-integer keys are rejected. Limited only by native signed-int menu indexing, not a fixed script entry quota.
---@return string|nil selected_id
function CcbPlatformPresentation.choose(prompt, entries) end

---@param prompt string
---@param options? PlatformTextInputOptions
---@return string|nil text
function CcbPlatformPresentation.input_text(prompt, options) end

---@class CcbTargetingApi
do
local CcbTargetingApi = {}

---@param message string Prompt text, at most 1024 UTF-8 bytes; may be empty.
---@param center? TripointCoord Optional absolute map-square center inside the active map.
---@param allow_vertical? boolean Whether the map picker may change z-level; defaults to false.
---@return TripointCoord|nil selected Absolute map-square selection, or nil when cancelled.
function CcbTargetingApi.choose_map_square(message, center, allow_vertical) end

---@param message string Prompt text, at most 1024 UTF-8 bytes; may be empty.
---@param range integer Targeting range from 0 through 1000.
---@return TripointCoord|nil selected Absolute map-square selection, or nil when cancelled.
function CcbTargetingApi.choose_visible_map_square(message, range) end

---@param center TripointCoord Absolute map-square center inside the active map.
---@param message string Prompt text, at most 1024 UTF-8 bytes; may be empty.
---@param failure_message string Failure text, at most 1024 UTF-8 bytes; may be empty.
---@param candidates? TripointCoord[] Dense candidate positions, each within one map square of center. Omit to allow all squares in the native adjacent selection area.
---@param allow_vertical? boolean Whether the picker may change z-level; defaults to false.
---@param allow_autoselect? boolean Whether to auto-select one valid candidate; defaults to true.
---@return TripointCoord|nil selected Absolute map-square selection, or nil on failure/cancel.
function CcbTargetingApi.choose_adjacent_where_at(center, message, failure_message, candidates, allow_vertical, allow_autoselect) end

---@class CcbPlatformInteractionApi
local CcbPlatformInteractionApi = {}

---@class CcbPlatformInteractionChoice
---@field id string Unique Lua result ID; empty, long and embedded-NUL strings are allowed.
---@field label string Native menu text; empty, long and embedded-NUL strings are preserved.
---@field description? string Native menu description; no additional byte-length limit.
---@field enabled? boolean
---@field hotkey? string Exactly one native char byte. Omission uses native automatic assignment; space and NUL disable the hotkey. Other bytes retain native key-mode behavior.

---@class CcbPlatformInteractionChoiceOptions
---@field title? string Defaults to 'Select an option.'; supplied empty, long and embedded-NUL text is preserved.
---@field allow_cancel? boolean
---@field highlight_disabled? boolean
---@field show_descriptions? boolean Explicitly show or hide the native description pane, even when every description is empty. Defaults to whether any description is nonempty.

---@class CcbPlatformInteractionChoiceResult
---@field accepted boolean
---@field cancelled boolean
---@field index? integer One-based selected index.
---@field id? string Selected entry id.

---@param message string
---@return boolean confirmed
function CcbPlatformInteractionApi.confirm(message) end

---@class PlatformInteractionTextInputOptions
---@field default? string Raw initial editable value; defaults to empty. No extra byte or NUL restriction is imposed.
---@field description? string|fun():string Raw help text or a provider evaluated after the popup label.
---@field identifier? string|fun():string Raw history identifier or a provider evaluated after help text.
---@field width? integer Native signed-int width; defaults to 40. The native popup handles layout.
---@field width_text? string Add this raw text's byte length to width using the native popup's integer conversion; defaults to empty. It need not equal the displayed label.

---@class PlatformInteractionTextInputResult
---@field accepted boolean
---@field cancelled boolean
---@field value string Entered text when accepted; default text when cancelled.

---@param title string|fun():string Raw label or a provider evaluated once after popup construction. Empty, long and embedded-NUL strings pass through to native UI without an extra limit.
---@param options? PlatformInteractionTextInputOptions
---Requires an active writable callback. Providers run synchronously in label/help/identifier order and are not retained. Input length uses the native popup default, without an additional Platform quota.
---@return PlatformInteractionTextInputResult result
function CcbPlatformInteractionApi.input_text(title, options) end

---@class PlatformInteractionNumberInputResult
---@field accepted boolean
---@field cancelled boolean
---@field value integer Entered number when accepted, or the supplied default when cancelled.

---@param description string
---@param default_value integer
---@return PlatformInteractionNumberInputResult result
function CcbPlatformInteractionApi.input_number(description, default_value) end

---In headless engine tests, required menus select the first enabled entry and optional menus cancel.
---@param entries CcbPlatformInteractionChoice[] Nonempty dense array, limited only by native int row indices.
---@param options? CcbPlatformInteractionChoiceOptions
---@return CcbPlatformInteractionChoiceResult
function CcbPlatformInteractionApi.choose(entries, options) end

---Callback-scoped mapgen transaction context. A callback transaction failure
---automatically rolls back its mapgen mutations. Ordinary `services` write
---operations are prohibited from mapgen callbacks; use this context's
---transactional operations instead.
---@class ScriptMapgenContext
local ScriptMapgenContext = {}

---@return boolean
function ScriptMapgenContext:valid() end

---@return integer
function ScriptMapgenContext:operations_used() end

---@return integer
function ScriptMapgenContext:operations_remaining() end

---@return GameId
function ScriptMapgenContext:id() end

---@return GameId
function ScriptMapgenContext:north() end

---@return GameId
function ScriptMapgenContext:east() end

---@return GameId
function ScriptMapgenContext:south() end

---@return GameId
function ScriptMapgenContext:west() end

---@return GameId
function ScriptMapgenContext:neast() end

---@return GameId
function ScriptMapgenContext:seast() end

---@return GameId
function ScriptMapgenContext:swest() end

---@return GameId
function ScriptMapgenContext:nwest() end

---@return GameId
function ScriptMapgenContext:above() end

---@return GameId
function ScriptMapgenContext:below() end

---@param index integer
---@return GameId
function ScriptMapgenContext:get_nesw(index) end

---@return integer
function ScriptMapgenContext:zlevel() end

---@param index integer
---@return integer
function ScriptMapgenContext:get_direction(index) end

---@param index integer
---@param value integer
function ScriptMapgenContext:set_dir(index, value) end

---@return integer
function ScriptMapgenContext:get_rotation() end

---@return string
function ScriptMapgenContext:get_rot_suffix() end

---@param minimum integer
---@param maximum integer
---@return integer
function ScriptMapgenContext:random_int(minimum, maximum) end

---@param numerator integer
---@param denominator integer
---@return boolean
function ScriptMapgenContext:random_chance(numerator, denominator) end

---@param x integer
---@param y integer
---@return GameId
function ScriptMapgenContext:terrain_at(x, y) end

---@param x integer
---@param y integer
---@return GameId|nil
function ScriptMapgenContext:furniture_at(x, y) end

---@param x integer
---@param y integer
---@return GameId|nil
function ScriptMapgenContext:trap_at(x, y) end

---@param x integer
---@param y integer
---@param id GameId
---@return boolean
function ScriptMapgenContext:set_terrain(x, y, id) end

---@param x integer
---@param y integer
---@param id GameId|nil
---@return boolean
function ScriptMapgenContext:set_furniture(x, y, id) end

---@param x integer
---@param y integer
---@param id GameId|nil
---@return boolean
function ScriptMapgenContext:set_trap(x, y, id) end

---@param x integer
---@param y integer
---@param id string
---@return boolean
function ScriptMapgenContext:set_terrain_id(x, y, id) end

---@param x integer
---@param y integer
---@param id string
---@return boolean
function ScriptMapgenContext:set_furniture_id(x, y, id) end

---@param x integer
---@param y integer
---@param id string
---@return boolean
function ScriptMapgenContext:set_trap_id(x, y, id) end

---@param terrain_id string
function ScriptMapgenContext:reset(terrain_id) end

---Assign ownership to ground items and their contents within the current OMT.
---Does not change vehicles, vehicle cargo, NPCs, furniture or terrain.
---Uses the submap transaction, so callback failure restores prior ownership.
---Consumes one operation per tile and per top-level item, reserved before any change.
---@param x1 integer Local start x, 0..23.
---@param y1 integer Local start y, 0..23.
---@param x2 integer Local end x, x1..23.
---@param y2 integer Local end y, y1..23.
---@param faction string Existing non-empty faction ID.
function ScriptMapgenContext:set_item_faction(x1, y1, x2, y2, faction) end

---@param x integer
---@param y integer
---@param item_id string
---@param quantity integer
---@param charges integer
---@param faction_id string
function ScriptMapgenContext:place_item(x, y, item_id, quantity, charges, faction_id) end

---@param x1 integer
---@param y1 integer
---@param x2 integer
---@param y2 integer
---@param group_id string
---@param chance integer
---@param faction_id string
function ScriptMapgenContext:place_item_group(x1, y1, x2, y2, group_id, chance, faction_id) end

---@param x integer
---@param y integer
---@param item_id string
---@param charges integer
function ScriptMapgenContext:place_liquid(x, y, item_id, charges) end

---@param x integer
---@param y integer
---@param charges integer
function ScriptMapgenContext:place_toilet(x, y, charges) end

---@param x integer
---@param y integer
---@param field_id string
---@param intensity integer
---@param age_turns integer
---@return boolean
function ScriptMapgenContext:add_field(x, y, field_id, intensity, age_turns) end

---@param x integer
---@param y integer
---@param field_id string
---@return boolean
function ScriptMapgenContext:remove_field(x, y, field_id) end

---@param x integer
---@param y integer
---@param item_group_id string
---@param reinforced boolean
---@param lootable boolean
---@param powered boolean
---@param networked boolean
function ScriptMapgenContext:place_vending_machine(x, y, item_group_id, reinforced, lootable, powered, networked) end

---@param x integer
---@param y integer
---@param charges integer
---@param fuel_id string
function ScriptMapgenContext:place_gas_pump(x, y, charges, fuel_id) end

---@param x1 integer
---@param y1 integer
---@param x2 integer
---@param y2 integer
---@param group_id string
---@param chance integer
---@param density number
---@param individual boolean
---@param friendly boolean
---@param name string
---@param mission_target boolean
function ScriptMapgenContext:place_monster_group(x1, y1, x2, y2, group_id, chance, density, individual, friendly, name, mission_target) end

---@param x integer
---@param y integer
---@param monster_id string
---@param count integer
---@param friendly boolean
---@param name string
---@param mission_target boolean
function ScriptMapgenContext:place_monster(x, y, monster_id, count, friendly, name, mission_target) end

---@param x integer
---@param y integer
---@param monster_id string
---@param age_days integer
function ScriptMapgenContext:place_corpse(x, y, monster_id, age_days) end

---@param x integer
---@param y integer
---@param group_id string
---@param age_days integer
function ScriptMapgenContext:place_corpse_from_group(x, y, group_id, age_days) end

---@param x integer
---@param y integer
---@param furniture_id string
---@param items boolean
---@param floor_terrain_id string
---@param overwrite boolean
function ScriptMapgenContext:make_rubble(x, y, furniture_id, items, floor_terrain_id, overwrite) end

---@param x integer
---@param y integer
---@param name string
---@param security integer
---@param access_denied string
---@param mission_target boolean
---@return boolean
function ScriptMapgenContext:place_computer(x, y, name, security, access_denied, mission_target) end

---@param x integer
---@param y integer
---@param name string
---@param action string
---@param security integer
function ScriptMapgenContext:add_computer_option(x, y, name, action, security) end

---@param x integer
---@param y integer
---@param failure string
function ScriptMapgenContext:add_computer_failure(x, y, failure) end

---@param x integer
---@param y integer
---@param eoc_id string
function ScriptMapgenContext:add_computer_eoc(x, y, eoc_id) end

---@param x integer
---@param y integer
---@param handler_id string
function ScriptMapgenContext:set_computer_access_handler(x, y, handler_id) end

---@param x integer
---@param y integer
---@param topic_id string
function ScriptMapgenContext:add_computer_chat_topic(x, y, topic_id) end

---@param x integer
---@param y integer
---@param furniture_id string
---@param item_id string
---@param quantity integer
---@param charges integer
---@param item_group_name string
---@param item_group_chance integer
---@param faction_id string
function ScriptMapgenContext:place_sealed_item(x, y, furniture_id, item_id, quantity, charges, item_group_name, item_group_chance, faction_id) end

---@param x integer
---@param y integer
---@param text string
---@param furniture_id string
function ScriptMapgenContext:place_sign(x, y, text, furniture_id) end

---@param x integer
---@param y integer
---@param text string
function ScriptMapgenContext:set_graffiti(x, y, text) end

---@param name string
---@param x integer
---@param y integer
function ScriptMapgenContext:queue_point(name, x, y) end

---Stage a native static NPC; published only after this map callback commits.
---At most 128 NPC requests per context. Existing unique IDs are skipped at publication.
---Callback failure discards all requests; this method does not return a live NPC handle.
---Native publication errors are logged without rolling back the already committed map.
---@param x integer Local x, 0..23.
---@param y integer Local y, 0..23.
---@param template_id string Existing NPC template ID.
---@param unique_id string Empty, or a unique ID of at most 256 non-NUL bytes.
function ScriptMapgenContext:queue_npc(x, y, template_id, unique_id) end

---Stage a global zone; published before queued NPCs, only after the map callback commits.
---At most 128 zone requests per context; no vehicle binding or personal zones.
---Native publication errors are logged without rolling back the already committed map.
---@param x1 integer Local start x, 0..23.
---@param y1 integer Local start y, 0..23.
---@param x2 integer Local end x, x1..23.
---@param y2 integer Local end y, y1..23.
---@param zone_type string Existing zone type ID.
---@param faction string Existing faction ID.
---@param name string At most 4096 non-NUL bytes.
---@param filter string Empty, or at most 4096 non-NUL bytes for a custom loot zone.
function ScriptMapgenContext:queue_zone(x1, y1, x2, y2, zone_type, faction, name, filter) end

function ScriptMapgenContext:fill_groundcover() end

---@class CcbPlatformMapgenRegistrationOptions
---@field terrain_ids? string[] Concrete directional overmap-terrain ids to match.
---@field z_min? integer Minimum generated z level.
---@field z_max? integer Maximum generated z level.

---@class MapgenUpdateToken
---@field id GameId GameId<update_mapgen> Typed identity of the registered update-mapgen definition.
---@field runtime_generation integer Lua Platform runtime generation bound at issuance.
---@field world_generation integer World generation bound at issuance.
---@field owner_is_current fun(self: MapgenUpdateToken): boolean False when the issuing runtime owner is no longer live.
---@field is_valid fun(self: MapgenUpdateToken): boolean False when the owner, runtime, world, or registered update-mapgen identity is stale.

---@class MapgenTransactionFootprint
---@field min_submap_x integer Inclusive minimum submap x offset relative to the target OMT.
---@field max_submap_x integer Inclusive maximum submap x offset relative to the target OMT.
---@field min_submap_y integer Inclusive minimum submap y offset relative to the target OMT.
---@field max_submap_y integer Inclusive maximum submap y offset relative to the target OMT.
---@field min_z integer Inclusive minimum z-level in the transactional footprint.
---@field max_z integer Inclusive maximum z-level in the transactional footprint.
---@field complete_omt_z_stack boolean True when the footprint covers the complete target OMT z-stack.

---@class MapgenTransactionResult
---@field state 'committed' Committed native transaction state; this value is published only after commit.
---@field code 'committed' Stable native transaction success code.
---@field message '' Empty native transaction diagnostic on success.
---@field footprint MapgenTransactionFootprint Exact valid transactional footprint committed by native mapgen.
---@field target OvermapTileToken Exact target token supplied to the transaction.
---@field update MapgenUpdateToken Exact update token supplied to the transaction.

---@class CcbMapgenTransactionError: CcbPlatformResultError
---@field state 'rejected'|'rolled_back'|'rollback_failed' Native terminal transaction failure state.
---@field code string Stable native transaction failure code.
---@field message string Native transaction diagnostic for the failed transaction.
---@field footprint? MapgenTransactionFootprint Exact footprint when native preflight established one; omitted when no valid footprint exists.
---@field target OvermapTileToken Exact target token supplied to the transaction.
---@field update MapgenUpdateToken Exact update token supplied to the transaction.

---@class CcbMapgenTransactionResult: CcbResult
---@field value? MapgenTransactionResult Present only when the transaction commits with `state = 'committed'`.
---@field error? CcbMapgenTransactionError Present for rejected, rolled-back, or rollback-failed transactions.

---@class CcbMapgenApplyOptions
---Transforms are intentionally unavailable and fail closed until external NPC, zone,
---and vehicle state can participate in the transaction.
---@field cancel_on_collision? true Omitted or `{}` uses transactional collision cancellation; when supplied, this must be true.

---@alias MapgenPatchRange integer|integer[]

---@class MapgenPatchMonsterOptions
---@field repetitions? MapgenPatchRange Native repeat count or inclusive range. Defaults to one.
---@field pack_size? MapgenPatchRange Native pack size or inclusive range. Defaults to one.
---@field mission_target? boolean Bind spawned creatures to the active mission passed to run_update.
---@field name? string|LocalizedText Creature name.

---@class MapgenPatchNpcOptions
---@field repetitions? MapgenPatchRange Defaults to one.
---@field mission_target? boolean Bind the last spawned NPC as the mission target.
---@field unique_id? string Native unique NPC id. Skips placement if the id already exists.

---@class MapgenPatch
local MapgenPatch = {}

---@alias MapgenPatchChoices (string|{ [1]: string, [2]: integer })[] Positive integer weights; plain IDs have weight one.

---Apply local coordinates in the OMT's fixed orientation.
function MapgenPatch:keep_orientation() end

---Keep existing furniture, traps and items when placing terrain.
function MapgenPatch:preserve_tile_contents() end

---Erase furniture, traps and items on squares where this patch places terrain.
function MapgenPatch:erase_before_terrain() end

---@param x MapgenPatchRange OMT-local x coordinate or inclusive range.
---@param y MapgenPatchRange OMT-local y coordinate or inclusive range.
---@param id string|MapgenPatchChoices Native terrain ID or weighted choices.
function MapgenPatch:terrain(x, y, id) end

---@param x MapgenPatchRange OMT-local x coordinate or inclusive range.
---@param y MapgenPatchRange OMT-local y coordinate or inclusive range.
---@param id string|MapgenPatchChoices Native furniture ID or weighted choices.
function MapgenPatch:furniture(x, y, id) end

---@param group string Native monster-group ID. Uses native single-monster mapgen selection and density rules.
---@param x MapgenPatchRange
---@param y MapgenPatchRange
---@param options? MapgenPatchMonsterOptions
function MapgenPatch:spawn_group(group, x, y, options) end

---@class MapgenPatchMonsterSpawnOptions
---@field chance? MapgenPatchRange Native spawn chance from 1 to 100, before spawn-density scaling.
---@field repetitions? MapgenPatchRange Native placement count. Omitting it caps the placement at one monster.

---@param monster string Native monster type ID.
---@param x MapgenPatchRange
---@param y MapgenPatchRange
---@param options? MapgenPatchMonsterSpawnOptions
function MapgenPatch:spawn_monster(monster, x, y, options) end

---@param template string Native NPC template ID.
---@param x MapgenPatchRange
---@param y MapgenPatchRange
---@param options? MapgenPatchNpcOptions
function MapgenPatch:spawn_npc(template, x, y, options) end

---Remove live NPCs in the updated OMT matching both identities.
---@param template string Native NPC template ID.
---@param unique_id string Native unique NPC id.
function MapgenPatch:remove_npc(template, unique_id) end

---Clear items in an inclusive local rectangle. Uses native mapgen collision checks.
---@param x1 integer
---@param y1 integer
---@param x2 integer
---@param y2 integer
function MapgenPatch:clear_items(x1, y1, x2, y2) end

---Assign native faction ownership to items and vehicles in an inclusive local rectangle.
---@param faction string Native faction ID.
---@param x MapgenPatchRange
---@param y MapgenPatchRange
function MapgenPatch:set_faction_owner(faction, x, y) end

---@class MapgenPatchItemGroupOptions
---@field chance? MapgenPatchRange Native item-group placement chance, from 1 to 100. Defaults to 100.
---@field repetitions? MapgenPatchRange Placement repetitions. Defaults to one.

---Sample a native item group within this inclusive local rectangle.
---@param group string Native item group ID.
---@param x MapgenPatchRange
---@param y MapgenPatchRange
---@param options? MapgenPatchItemGroupOptions
function MapgenPatch:place_item_group(group, x, y, options) end

---Choose a registered nested mapgen before sampling its native variants.
---@param id string|MapgenPatchChoices Native nested IDs; `null` skips placement.
---@param x MapgenPatchRange
---@param y MapgenPatchRange
---@param z? integer Z-level offset. Defaults to zero.
function MapgenPatch:stamp_named(id, x, y, z) end

---@class MapgenPatchStampOptions
---@field z? integer Z-level offset. Defaults to zero.
---@field chance? integer Placement chance from 1 to 100 percent. Defaults to 100.

---Place a snapshot of another patch in the native nested placement phase.
---@param layout MapgenPatch
---@param x MapgenPatchRange
---@param y MapgenPatchRange
---@param options? MapgenPatchStampOptions
function MapgenPatch:stamp(layout, x, y, options) end

---@class CcbMapgenRunOptions
---@field mission? MissionToken Exact active mission used by mission-target mapgen placements.
---@field mission_source? GameHandle Use this Character's current dialogue mission for placements. Mutually exclusive with mission.
---@field cancel_on_collision? boolean Native collision cancellation, enabled by default.

---@class CcbMapgenApi
end
local CcbMapgenApi = {}

---Create an OMT-local map patch for immediate application after world_ready.
---@return MapgenPatch
function CcbMapgenApi.patch() end

---@param id GameId GameId<update_mapgen> Existing registered update-mapgen definition.
---@return CcbResult result `value` is a value-only MapgenUpdateToken.
function CcbMapgenApi.update_token(id) end

---@param target OvermapTileToken Exact target absolute OMT token.
---@param update MapgenUpdateToken Exact value-only update-mapgen token.
---@param options? CcbMapgenApplyOptions Optional strict transactional mapgen options.
---@return CcbMapgenTransactionResult result `ok=true` only when `value.state` is `'committed'`; `rejected`, `rolled_back`, and `rollback_failed` are reported in `error`.
function CcbMapgenApi.apply(target, update, options) end

---Run one registered update or Lua patch through the native immediate mapgen path at an explicit OMT.
---Unlike `apply`, this operation does not use transactional preflight or rollback;
---external NPC, vehicle, and zone effects may be published even when the native
---runner reports failure. The native result is reported in `value`, while
---token/argument errors use the CcbResult error.
---@param target OvermapTileToken Exact target absolute OMT token.
---@param update MapgenUpdateToken|MapgenPatch Registered update or Lua-authored map patch.
---@param options? CcbMapgenRunOptions Native immediate-update options.
---@return CcbResult result `value` is the native runner's success boolean.
function CcbMapgenApi.run_update(target, update, options) end

---Queue one registered update through the native UPDATE_MAPGEN timed-event path.
---The delay must be positive. Native processing occurs one second after the
---requested delay, matching the EOC update_mapgen delayed branch. The selected
---mission is nil when the event runs. The optional key identifies the event.
---@param target OvermapTileToken Exact target absolute OMT token.
---@param update MapgenUpdateToken Exact value-only update-mapgen token.
---@param delay TimeDuration Positive delay from the current game turn.
---@param key? string Native timed-event key.
---@return CcbResult result `value` is the scheduled TimePoint.
function CcbMapgenApi.schedule_update(target, update, delay, key) end

---Register a primary OMT generator invoked before native missing-mapgen fallback.
---@param handler_id string Registered Platform handler receiving `{ context = ScriptMapgenContext }`.
---@param options? CcbPlatformMapgenRegistrationOptions
function CcbMapgenApi.on_generate(handler_id, options) end

---Register a generator invoked after the primary native or Platform mapgen finishes.
---@param handler_id string Registered Platform handler receiving `{ context = ScriptMapgenContext }`.
---@param options? CcbPlatformMapgenRegistrationOptions
function CcbMapgenApi.on_postprocess(handler_id, options) end

---@class CcbCampResourceEntry
---@field id GameId GameId<item> fake resource id; it is unique within this camp.
---@field ammo_id? GameId GameId<item> Native charge id when the resource has one.
---@field available integer Current available native charges.
---@field consumed integer Native consumption bookkeeping value.

---@class CcbCampResourceChange
---@field id GameId GameId<item> Existing camp resource fake id; vector indexes are not accepted.
---@field delta integer Positive adds and negative consumes; the whole batch is preflighted.

---@class CcbCampFoodSnapshot
---@field kcal integer Current owner-faction food supply in kilocalories.
---@field consumes_food boolean Whether the owner has a finite consumable food supply.

---@class CcbCampResourcePage
---@field camp GameHandle Exact camp handle used for the snapshot.
---@field resources CcbCampResourceEntry[] Semantically unique camp resources.
---@field food CcbCampFoodSnapshot Real food supply of the camp owner faction.
---@field total integer Number of unique resource keys.
---@field offset integer Explicit resource-page offset.
---@field limit integer Effective bounded page limit.
---@field returned integer Number of entries in this page.
---@field complete boolean True when the unique resource list was exhausted.
---@field truncated boolean True when the page limit capped the list.

---@class CcbCampResourcesApi
do
local CcbCampResourcesApi = {}

---@param camp GameHandle Exact live camp handle.
---@param manager GameHandle Exact live avatar or NPC Character authorized for the camp.
---@param options? table<string, integer> Bounded `offset` and `limit`.
---@return CcbResult result `value` is a CcbCampResourcePage.
function CcbCampResourcesApi.snapshot(camp, manager, options) end

---@param camp GameHandle Exact live camp handle.
---@param manager GameHandle Exact live avatar or NPC Character authorized for the camp.
---@param changes CcbCampResourceChange[] Dense typed resource changes; all are checked before commit.
---@return CcbResult result
function CcbCampResourcesApi.adjust(camp, manager, changes) end

---@param camp GameHandle Exact live camp handle.
---@param manager GameHandle Exact live avatar or NPC Character authorized for the camp.
---@param resource_id GameId GameId<item> existing camp resource fake id.
---@param amount integer Positive bounded native quantity.
---@return CcbResult result
function CcbCampResourcesApi.add(camp, manager, resource_id, amount) end

---@param camp GameHandle Exact live camp handle.
---@param manager GameHandle Exact live avatar or NPC Character authorized for the camp.
---@param resource_id GameId GameId<item> existing camp resource fake id.
---@param amount integer Positive bounded native quantity.
---@return CcbResult result
function CcbCampResourcesApi.consume(camp, manager, resource_id, amount) end

---@class CcbCampFoodMutation
---@field camp GameHandle Exact camp handle used for the mutation.
---@field before_kcal integer Food supply before the operation.
---@field after_kcal integer Food supply after the operation.
---@field amount_kcal integer Applied bounded quantity.
---@field added boolean True for an add operation.
---@field consumed boolean True for a consume operation.
---@field changed boolean Whether the native calorie value changed.

---@class CcbCampFoodApi
local CcbCampFoodApi = {}

---@param camp GameHandle Exact live camp handle.
---@param manager GameHandle Exact live avatar or NPC Character authorized for the camp.
---@param kcal integer Positive bounded calorie quantity.
---@return CcbResult result `value` is a CcbCampFoodMutation.
function CcbCampFoodApi.add(camp, manager, kcal) end

---@param camp GameHandle Exact live camp handle.
---@param manager GameHandle Exact live avatar or NPC Character authorized for the camp.
---@param kcal integer Positive bounded calorie quantity.
---@return CcbResult result `value` is a CcbCampFoodMutation.
function CcbCampFoodApi.consume(camp, manager, kcal) end

---@class CampExpansionToken
---@field expansion_id integer Stable Platform expansion identity; never reused.
---@field identity_generation integer Retired when the expansion is removed, replaced, or its camp owner changes.
---@field runtime_generation integer Runtime generation bound at issuance.
---@field world_generation integer World generation bound at issuance.
---@field camp_stable_id integer Stable owning camp identity.
---@field camp_identity_generation integer Owning camp generation bound at issuance.
---@field owner_faction string Stable faction id snapshot; owner changes stale the token.
---@field is_valid fun(self: CampExpansionToken): boolean False after expansion/camp/owner/runtime/world retirement.

---@alias CcbCampTaskKind 'worker_reservation'|'resource_work'|'recipe_work'|'upgrade_work'

---@alias CcbCampTaskState 'pending'|'running'|'refund_pending'|'completed_unclaimed'|'completed'|'cancelled'

---@class CcbCampResourceWorkChange
---@field id GameId GameId<item> Existing camp resource fake id.
---@field amount integer Positive bounded amount; duplicate keys are rejected.

---@class CcbCampResourceWorkDescriptor
---@field resource_inputs? CcbCampResourceWorkChange[] Explicit resource inputs reserved at start.
---@field resource_outputs? CcbCampResourceWorkChange[] Explicit resource outputs applied at completion.
---@field food_input_kcal? integer Optional owner-faction food input reserved at start.
---@field food_output_kcal? integer Optional owner-faction food output applied at completion.
---@field duration_turns integer Positive bounded task duration; persisted with the task.

---@class CcbCampRecipeHolder
---@field kind 'character' Exact holder kind accepted by recipe_work and upgrade_work.
---@field character GameHandle Exact avatar or NPC Character handle owning the slot.
---@field slot 'inventory'|'worn'|'wielded' Explicit Character slot; no current-item fallback.

---@class CcbCampRecipeWorkDescriptor
---@field recipe_id GameId GameId<recipe> concrete craftable recipe.
---@field batch integer Positive bounded recipe batch.
---@field duration_turns integer Positive bounded duration matching the authoritative recipe.
---@field source_holders CcbCampRecipeHolder[] Dense explicit source-holder descriptors.
---@field destination_holder CcbCampRecipeHolder Explicit Character inventory holder for outputs.

---@class CcbCampUpgradeMapgenArgument
---@field type 'int'|'bool'|'string' Detached primitive mapgen argument type.
---@field value integer|boolean|string Detached primitive mapgen argument value.

---@alias CcbCampUpgradeMapgenArguments table<string, CcbCampUpgradeMapgenArgument>

---@class CcbCampUpgradeCoreTarget
---@field kind 'camp_core' Exact camp-core target discriminator.
---@field generation integer Exact camp-core upgrade generation captured before start.
---@field position TripointCoord Exact absolute overmap-terrain target position.
---@field terrain string Exact currently authoritative target terrain.
---@field mapgen_args CcbCampUpgradeMapgenArguments Authoritative blueprint mapgen arguments.

---@class CcbCampUpgradeExpansionTarget
---@field kind 'expansion' Exact expansion target discriminator.
---@field expansion CampExpansionToken Exact expansion token; no current/nearest lookup is performed.
---@field position TripointCoord Exact absolute overmap-terrain target position.
---@field terrain string Exact currently authoritative target terrain.
---@field mapgen_args CcbCampUpgradeMapgenArguments Authoritative blueprint mapgen arguments.

---@alias CcbCampUpgradeTarget CcbCampUpgradeCoreTarget|CcbCampUpgradeExpansionTarget

---@class CcbCampUpgradeWorkDescriptor
---@field upgrade_id GameId GameId<recipe> concrete blueprint result recipe.
---@field blueprint_id string Exact update-mapgen blueprint id matching the recipe.
---@field target CcbCampUpgradeTarget Exact camp-core or ExpansionToken target.
---@field duration_turns integer Positive bounded duration matching the authoritative blueprint requirement.
---@field source_holders CcbCampRecipeHolder[] Dense explicit source-holder descriptors.
---@field destination_holder CcbCampRecipeHolder Explicit Character inventory destination for retained/refunded values.

---@class CcbCampRecipeWorkSnapshot
---@field recipe_id GameId GameId<recipe> recorded concrete recipe id.
---@field batch integer Persisted recipe batch.
---@field duration_turns integer Persisted authoritative duration.
---@field source_holders CcbCampRecipeHolderSnapshot[] Detached source-holder identities.
---@field destination_holder CcbCampRecipeHolderSnapshot Detached output-holder identity.

---@class CcbCampUpgradeCoreTargetSnapshot
---@field kind 'camp_core'
---@field generation integer Exact camp-core generation recorded in the task.
---@field position TripointCoord Exact absolute overmap-terrain target position.
---@field terrain string Exact expected pre-upgrade terrain.
---@field mapgen_args CcbCampUpgradeMapgenArguments Detached authoritative blueprint arguments.

---@class CcbCampUpgradeExpansionTargetSnapshot
---@field kind 'expansion'
---@field expansion_id integer Stable expansion identity recorded in the task.
---@field expansion_generation integer Expansion identity generation recorded in the task.
---@field position TripointCoord Exact absolute overmap-terrain target position.
---@field terrain string Exact expected pre-upgrade terrain.
---@field mapgen_args CcbCampUpgradeMapgenArguments Detached authoritative blueprint arguments.

---@alias CcbCampUpgradeTargetSnapshot CcbCampUpgradeCoreTargetSnapshot|CcbCampUpgradeExpansionTargetSnapshot

---@class CcbCampUpgradeWorkSnapshot
---@field upgrade_id GameId GameId<recipe> recorded blueprint result recipe.
---@field blueprint_id string Recorded update-mapgen blueprint id.
---@field target CcbCampUpgradeTargetSnapshot Detached exact target identity.
---@field duration_turns integer Persisted authoritative duration.
---@field source_holders CcbCampRecipeHolderSnapshot[] Detached source-holder identities.
---@field destination_holder CcbCampRecipeHolderSnapshot Detached refund/output-holder identity.

---@class CcbCampRecipeItemRequest
---@field item GameHandle Exact generation-safe Item handle to escrow.
---@field source_holder CcbCampRecipeHolder Exact holder containing `item` at start.
---@field quantity integer Exact whole-item or charge quantity.
---@field tool boolean True only for a complete owning tool Item; tools remain escrowed until claim.

---@class CcbCampRecipeHolderSnapshot
---@field kind 'character'
---@field character_id integer Stable Character id recorded in the task descriptor.
---@field identity_generation integer Character identity generation recorded at binding time.
---@field slot 'inventory'|'worn'|'wielded'

---@class CcbCampRecipeEscrowItemSnapshot
---@field uid integer Stable Item UID; display-only and never a lookup key.
---@field identity_generation integer Item identity generation captured at staging.
---@field charges integer Exact detached charge count.
---@field tool boolean Whether this value is retained as a non-consumable tool.
---@field valid boolean Whether the serialized detached value passed snapshot decoding.
---@field item? table<string, any> Bounded detached Item snapshot when valid.
---@field error? string Diagnostic when the detached value is invalid.
---@field source_holder CcbCampRecipeHolderSnapshot Original explicit holder identity.

---@class CcbCampRecipeEscrowPage
---@field items CcbCampRecipeEscrowItemSnapshot[] Dense bounded detached recipe/upgrade escrow values.
---@field total integer Number of values in the task-owned escrow.
---@field returned integer Number of values returned in this page.
---@field limit integer Fixed bounded escrow page limit.
---@field complete boolean Always true for the bounded task escrow snapshot.
---@field truncated boolean Always false when the escrow bound is respected.

---@class CcbCampTaskReservation
---@field resources CcbCampResourceWorkChange[] Detached resource input liability currently held by the task.
---@field food_kcal integer Detached owner-faction food liability currently held by the task.
---@field active boolean True only while a reservation is held by a running task.
---@field discarded boolean True when a terminal lifecycle boundary could not safely refund the liability.

---@class CampTaskToken
---@field task_id integer Stable persisted Platform task id.
---@field identity_generation integer Task generation; terminal transitions retire the previous token.
---@field runtime_generation integer Lua runtime generation bound to this token.
---@field world_generation integer World generation bound to this token.
---@field camp_stable_id integer Persisted camp identity bound to this token.
---@field camp_identity_generation integer Camp identity generation bound to this token.
---@field manager_stable_id integer Explicit manager Character identity.
---@field worker_stable_id integer Explicit worker NPC identity.
---@field manager_identity_generation integer Persisted manager identity generation, or zero for the avatar.
---@field worker_identity_generation integer Persisted worker identity generation.
---@field is_valid fun(self: CampTaskToken): boolean False after runtime/world/camp/actor/task retirement.

---@class CcbCampTaskSnapshot
---@field task_id integer Stable persisted Platform task id.
---@field identity_generation integer Current task generation.
---@field camp GameHandle Exact camp handle.
---@field owner? GameId GameId<faction> owner recorded at task creation.
---@field manager GameHandle Exact manager handle recorded by the task.
---@field worker GameHandle Exact worker NPC handle recorded by the task.
---@field kind CcbCampTaskKind Registered Platform task kind.
---@field parameter_schema string Internal schema tag; no raw JSON or legacy object is accepted.
---@field resource_work? CcbCampResourceWorkDescriptor Typed descriptor for the resource_work kind.
---@field recipe_work? CcbCampRecipeWorkSnapshot Detached descriptor snapshot for the recipe_work kind.
---@field upgrade_work? CcbCampUpgradeWorkSnapshot Detached descriptor snapshot for the upgrade_work kind.
---@field recipe_escrow? CcbCampRecipeEscrowPage Detached task-owned recipe/upgrade Item escrow; present while running, refund_pending, or completed_unclaimed; no ItemHandle is exposed here.
---@field recipe_commit_marker integer Non-zero after one committed authoritative settlement; zero before settlement/refund.
---@field upgrade_commit_marker integer Non-zero after one committed upgrade mapgen/metadata settlement; zero before settlement/refund.
---@field upgrade_applying_marker integer Non-zero only while an upgrade mapgen transaction is in flight; unknown recovery states are never replayed.
---@field recipe_recovery_required boolean True only for an isolated recipe/upgrade save record requiring explicit refund recovery.
---@field reservation CcbCampTaskReservation Detached task-owned reservation ledger.
---@field state CcbCampTaskState `refund_pending` and `completed_unclaimed` retain escrow for explicit resolve/claim/retry.
---@field started_at TimePoint before_time_starts while pending.
---@field due_at TimePoint before_time_starts while pending.
---@field finished_at? TimePoint Present for completed/cancelled records.
---@field reservation_active boolean True only while the exact worker is reserved.
---@field token? CampTaskToken Present for pending/running/recoverable escrow records; retired after claim.

---@class CcbCampTaskPage
---@field camp GameHandle Exact camp handle used for the query.
---@field manager GameHandle Exact manager handle used for the query.
---@field worker GameHandle Exact worker handle used for the query.
---@field tasks CcbCampTaskSnapshot[] Bounded records for the exact worker.
---@field total integer Number of matching persisted task records.
---@field offset integer Explicit task-page offset.
---@field limit integer Effective bounded page limit.
---@field returned integer Number of records in this page.
---@field complete boolean True when all matching records were returned.
---@field truncated boolean True when the page limit capped the records.

---@class CcbCampTasksApi
local CcbCampTasksApi = {}

---@param camp GameHandle Exact live camp handle.
---@param manager GameHandle Exact live avatar or NPC Character authorized for the camp.
---@param worker GameHandle Exact live NPC worker handle; no selected/current worker is used.
---@param kind CcbCampTaskKind Registered task kind; unsupported kinds fail closed.
---@param descriptor? CcbCampResourceWorkDescriptor|CcbCampRecipeWorkDescriptor|CcbCampUpgradeWorkDescriptor Required for typed task kinds; forbidden for `worker_reservation`.
---@return CcbResult result `value` is a pending CcbCampTaskSnapshot with a CampTaskToken.
function CcbCampTasksApi.create(camp, manager, worker, kind, descriptor) end

---@param camp GameHandle Exact live camp handle.
---@param manager GameHandle Exact live avatar or NPC Character authorized for the camp.
---@param worker GameHandle Exact live NPC worker handle.
---@param options? table<string, integer> Bounded `offset` and `limit`.
---@return CcbResult result `value` is a CcbCampTaskPage.
function CcbCampTasksApi.page(camp, manager, worker, options) end

---@param camp GameHandle Exact live camp handle.
---@param manager GameHandle Exact live avatar or NPC Character authorized for the camp.
---@param worker GameHandle Exact live NPC worker handle.
---@param token CampTaskToken Exact task token bound to all three handles.
---@return CcbResult result `value` is a CcbCampTaskSnapshot.
function CcbCampTasksApi.get(camp, manager, worker, token) end

---@param camp GameHandle Exact live camp handle.
---@param manager GameHandle Exact live avatar or NPC Character authorized for the camp.
---@param worker GameHandle Exact live NPC worker handle.
---@param token CampTaskToken Exact task token bound to all three handles.
---@param destination_holder? CcbCampRecipeHolder Explicit Character destination for recipe/upgrade `refund_pending` or `completed_unclaimed` escrow; omitted means detached read only.
---@return CcbResult result `value` is a CcbCampTaskSnapshot.
function CcbCampTasksApi.resolve(camp, manager, worker, token, destination_holder) end

---@param camp GameHandle Exact live camp handle.
---@param manager GameHandle Exact live avatar or NPC Character authorized for the camp.
---@param worker GameHandle Exact worker identity carried by the token; recoverable escrow may use a stale unloaded handle.
---@param token CampTaskToken Exact refund_pending or completed_unclaimed token.
---@param destination_holder CcbCampRecipeHolder Explicit Character destination for recipe/upgrade escrow; all values must fit atomically.
---@return CcbResult result `value` is a retired CcbCampTaskSnapshot after successful claim.
function CcbCampTasksApi.claim(camp, manager, worker, token, destination_holder) end

---@param camp GameHandle Exact live camp handle.
---@param manager GameHandle Exact live avatar or NPC Character authorized for the camp.
---@param worker GameHandle Exact worker identity carried by the token; recoverable escrow may use a stale unloaded handle.
---@param token CampTaskToken Exact retryable refund_pending or completed_unclaimed token.
---@param destination_holder CcbCampRecipeHolder Explicit fallback holder for recipe/upgrade escrow; failure keeps escrow and token intact.
---@return CcbResult result `value` is a retired CcbCampTaskSnapshot after successful retry.
function CcbCampTasksApi.retry(camp, manager, worker, token, destination_holder) end

---@param camp GameHandle Exact live camp handle.
---@param manager GameHandle Exact live avatar or NPC Character authorized for the camp.
---@param worker GameHandle Exact live NPC worker handle.
---@param token CampTaskToken Exact pending task token.
---@param requests_or_duration? CcbCampRecipeItemRequest[]|integer Typed recipe/upgrade Item requests, or the existing duration integer for worker/resource tasks.
---@param duration_turns? integer Optional second duration; recipe/upgrade/resource descriptors must match it exactly.
---@return CcbResult result `value` is a running CcbCampTaskSnapshot with task-owned escrow for recipe_work or upgrade_work.
function CcbCampTasksApi.start(camp, manager, worker, token, requests_or_duration, duration_turns) end

---@param camp GameHandle Exact live camp handle.
---@param manager GameHandle Exact live avatar or NPC Character authorized for the camp.
---@param worker GameHandle Exact live NPC worker handle.
---@param token CampTaskToken Exact active task token.
---@return CcbResult result `value` is a cancelled or `refund_pending` CcbCampTaskSnapshot; recipe/upgrade escrow is never silently dropped.
function CcbCampTasksApi.cancel(camp, manager, worker, token) end

---@param camp GameHandle Exact live camp handle.
---@param manager GameHandle Exact live avatar or NPC Character authorized for the camp.
---@param worker GameHandle Exact live NPC worker handle.
---@param token CampTaskToken Exact active task token.
---@return CcbResult result `value` is a cancelled or `refund_pending` CcbCampTaskSnapshot; recipe/upgrade escrow is never silently dropped.
function CcbCampTasksApi.recall(camp, manager, worker, token) end

---@param camp GameHandle Exact live camp handle.
---@param manager GameHandle Exact live avatar or NPC Character authorized for the camp.
---@param worker GameHandle Exact live NPC worker handle.
---@param token CampTaskToken Exact due running task token.
---@return CcbResult result `value` is a `completed_unclaimed` CcbCampTaskSnapshot for recipe_work or upgrade_work when escrow remains, or a completed snapshot otherwise.
function CcbCampTasksApi.complete(camp, manager, worker, token) end

---@class CcbCampExpansionDirection
---@field x integer Relative OMT x direction in -1..1.
---@field y integer Relative OMT y direction in -1..1.

---@class CcbCampExpansionSnapshot
---@field token CampExpansionToken Exact expansion token.
---@field expansion_id integer Stable expansion identity.
---@field identity_generation integer Current expansion generation.
---@field camp GameHandle Exact owning camp handle.
---@field camp_stable_id integer Stable owning camp identity.
---@field direction CcbCampExpansionDirection Detached relative direction.
---@field position TripointCoord Absolute OMT position.
---@field type string Stable Platform expansion type.
---@field name string Detached expansion name.
---@field owner? GameId Faction owner snapshot.
---@field work_in_progress boolean True when legacy/native expansion work occupies this identity.

---@class CcbCampExpansionPageOptions
---@field offset? integer Explicit page offset, from 0 through 1000000.
---@field limit? integer Maximum returned expansions, from 0 through 256.

---@class CcbCampExpansionPage
---@field camp GameHandle Exact owning camp handle.
---@field items CcbCampExpansionSnapshot[] Bounded expansion snapshots ordered by stable id.
---@field total integer Total current expansions for this exact camp.
---@field offset integer Explicit page offset.
---@field limit integer Effective bounded page limit.
---@field returned integer Number of snapshots in this page.
---@field complete boolean True only when all expansions were returned.
---@field truncated boolean True when the explicit page limit capped the result.

---@class CcbCampExpansionsApi
local CcbCampExpansionsApi = {}

---@param camp GameHandle Exact live camp handle.
---@param manager GameHandle Exact live avatar or NPC Character authorized for the camp.
---@param position TripointCoord Explicit absolute OMT expansion position in the camp domain.
---@param type string Valid Platform camp expansion type.
---@param name string Bounded detached expansion name.
---@return CcbResult result `value` is a CcbCampExpansionSnapshot with a stable token.
function CcbCampExpansionsApi.create(camp, manager, position, type, name) end

---@param camp GameHandle Exact live camp handle.
---@param manager GameHandle Exact live avatar or NPC Character authorized for the camp.
---@param options? CcbCampExpansionPageOptions
---@return CcbResult result `value` is a bounded CcbCampExpansionPage.
function CcbCampExpansionsApi.list(camp, manager, options) end

---@param camp GameHandle Exact live camp handle.
---@param manager GameHandle Exact live avatar or NPC Character authorized for the camp.
---@param token CampExpansionToken Exact token for this camp and owner generation.
---@return CcbResult result `value` is a detached CcbCampExpansionSnapshot.
function CcbCampExpansionsApi.get(camp, manager, token) end

---@param camp GameHandle Exact live camp handle.
---@param manager GameHandle Exact live avatar or NPC Character authorized for the camp.
---@param token CampExpansionToken Exact token for this camp and owner generation.
---@return CcbResult result `value` contains the retired expansion identity.
function CcbCampExpansionsApi.remove(camp, manager, token) end

---@class CcbCampStorageTile
---@field holder CcbItemHolder Explicit `map_tile` holder for services.items.page/transfer.

---@class CcbCampStorageTilePage
---@field camp GameHandle Exact camp handle used for the query.
---@field items CcbCampStorageTile[] Bounded, sorted storage holders.
---@field total integer Number of stored camp storage tiles.
---@field offset integer Explicit page offset.
---@field limit integer Effective bounded page limit.
---@field returned integer Number of holders in this page.
---@field complete boolean True when all stored holders were returned.
---@field truncated boolean True when the page limit capped the holders.
---@field page_api string Always `services.items.page` for exact item traversal.

---@class CcbCampInventoryApi
local CcbCampInventoryApi = {}

---@param camp GameHandle Exact live camp handle.
---@param manager GameHandle Exact live avatar or NPC Character authorized for the camp.
---@param options? table<string, integer> Bounded `offset` and `limit`.
---@return CcbResult result `value` is a CcbCampStorageTilePage; call services.items.page for live items.
function CcbCampInventoryApi.storage_tiles(camp, manager, options) end

---@class CcbCampListOptions
---@field radius_omt? integer Explicit query radius around the supplied absolute OMT center, from 0 through 360.
---@field limit? integer Maximum returned snapshots, from 0 through 256.

---@class CcbCampSnapshot
---@field handle GameHandle Exact generation-safe camp handle. Position is a detached snapshot, never an identity lookup key.
---@field stable_id integer Persisted stable camp identity.
---@field identity_generation integer Camp identity generation for this handle.
---@field name string Detached camp name.
---@field board_name string Detached bulletin-board name.
---@field valid boolean False when the native camp is not usable.
---@field position TripointCoord Absolute overmap-terrain position snapshot.
---@field board_position TripointCoord Absolute map-square board position snapshot.
---@field owner? GameId Camp owner faction, when present.
---@field assigned_worker_count integer Current exact worker count snapshot.

---@class CcbCampListPage
---@field items CcbCampSnapshot[] Bounded explicit-center query results.
---@field center TripointCoord Absolute overmap-terrain query center.
---@field radius_omt integer Effective query radius.
---@field returned integer Number of snapshots in this page.
---@field limit integer Effective page limit.
---@field complete boolean True only when the explicit query was not capped by limit.

---@class CcbCampsApi
---@field resources CcbCampResourcesApi
---@field food CcbCampFoodApi
---@field inventory CcbCampInventoryApi
---@field tasks CcbCampTasksApi
---@field expansions CcbCampExpansionsApi
local CcbCampsApi = {}

---@class CcbCampCreateOptions
---@field type string Valid Platform camp type used to initialize the camp's base domain.

---@param owner_faction GameId Explicit faction owner; no player/avatar owner is inferred.
---@param manager GameHandle Exact live avatar or NPC Character belonging to owner_faction.
---@param omt_position TripointCoord Explicit absolute OMT position.
---@param name string Bounded camp name.
---@param options CcbCampCreateOptions Explicit camp type options.
---@return CcbResult result `value` is a detached CcbCampSnapshot with a new camp handle.
function CcbCampsApi.create(owner_faction, manager, omt_position, name, options) end

---@param camp GameHandle Exact live camp handle.
---@param manager GameHandle Exact live avatar or NPC Character authorized for the camp.
---@return CcbResult result `value` contains the retired camp handle and stable id.
function CcbCampsApi.remove(camp, manager) end

---@param center TripointCoord Explicit absolute overmap-terrain query center; never inferred from the avatar.
---@param options? CcbCampListOptions
---@return CcbResult result `value` is a bounded CcbCampListPage.
function CcbCampsApi.list(center, options) end

---@return CcbResult result `value` is a boolean from the native global player camp-list and current-faction ownership query.
function CcbCampsApi.has_player_owned_camp() end

---@param camp GameHandle Exact live camp handle.
---@param manager GameHandle Exact live avatar or NPC Character authorized for the camp.
---@return CcbResult result `value` is a detached CcbCampSnapshot.
function CcbCampsApi.get(camp, manager) end

---@param camp GameHandle Exact live camp handle.
---@param manager GameHandle Exact live avatar or NPC Character authorized for the camp.
---@param name string New bounded camp name.
---@return CcbResult result `value` contains the current camp handle and before/after names.
function CcbCampsApi.rename(camp, manager, name) end

---@param camp GameHandle Exact live camp handle.
---@param manager GameHandle Exact live avatar or NPC Character authorized for the camp.
---@param owner GameId Faction owner.
---@return CcbResult result `value` contains the current camp handle and before/after owner.
function CcbCampsApi.set_owner(camp, manager, owner) end

---@param camp GameHandle Exact live camp handle.
---@param manager GameHandle Exact live avatar or NPC Character authorized for the camp.
---@param position TripointCoord Explicit absolute map-square board position inside this camp.
---@return CcbResult result `value` contains the current camp handle and before/after positions.
function CcbCampsApi.set_board_position(camp, manager, position) end

---@param camp GameHandle Exact live camp handle.
---@param manager GameHandle Exact live avatar or NPC Character authorized for the camp.
---@param worker GameHandle Exact live NPC worker handle.
---@return CcbResult result `value` contains current camp/worker handles and assignment state.
function CcbCampsApi.assign_worker(camp, manager, worker) end

---@param camp GameHandle Exact live camp handle.
---@param manager GameHandle Exact live avatar or NPC Character authorized for the camp.
---@param worker GameHandle Exact live NPC worker handle.
---@return CcbResult result `value` contains current camp/worker handles and assignment state.
function CcbCampsApi.recall_worker(camp, manager, worker) end

-- Shared character combat methods are installed under `ccb.services.characters`
--- by the same generation-safe native layer used by `ccb.services.characters`.
---@class CcbBodyPartIdResult : CcbResult
---@field value GameId|nil Anatomy-weighted selected body part; present on success.

---@class CcbBodyPartsResult : CcbResult
---@field value GameId[]|nil Complete body-part IDs in native anatomy order; present on success.

---@class CcbTechniqueChoiceOptions
---@field critical? boolean Defaults to false.
---@field dodge_counter? boolean Defaults to false.
---@field block_counter? boolean Defaults to false.
---@field blacklist? (string|GameId)[] Raw technique IDs, including empty, unknown, NUL-containing and long text; typed entries use martial_art_technique kind. Order and duplicates are preserved.

---@class CcbTechniqueChoice
---@field found boolean Whether native selection produced a technique other than its tec_none fallback.
---@field accepted boolean Same selection outcome as found.
---@field technique GameId GameId<martial_art_technique>; inspect found before applying it.
---@field attack_vector GameId GameId<attack_vector>.
---@field contact_area GameId GameId<sub_body_part>.
---@field attacker GameHandle Exact selecting Character.
---@field target GameHandle Exact target Creature.

---@class CcbTechniqueChoiceResult: CcbResult
---@field value CcbTechniqueChoice|nil Present on success.

---@class CcbCharacterTrainingOffers
---@field skills GameId[] Up to 256 offered skill IDs in native order.
---@field proficiencies GameId[] Up to 256 offered proficiency IDs in native order.
---@field styles GameId[] Up to 256 offered martial-art style IDs in native order.
---@field spells GameId[] Up to 256 offered spell IDs in native order.
---@field skill_count integer Complete number of offered skills.
---@field proficiency_count integer Complete number of offered proficiencies.
---@field style_count integer Complete number of offered styles.
---@field spell_count integer Complete number of offered spells; remains exact when the returned list is truncated.
---@field truncated boolean True if any returned list exceeded its 256-entry cap.

---@class CcbCharacterTrainingOffersResult: CcbResult
---@field value? CcbCharacterTrainingOffers Present on success.

---@class CcbCharacterMutableState
---@field moves integer Current moves.
---@field pain integer Current pain.
---@field stamina integer Current stamina.
---@field hunger integer Current hunger.
---@field thirst integer Current thirst.
---@field sleepiness integer Current sleepiness.
---@field focus integer Current focus.
---@field radiation integer Current radiation.
---@field painkiller integer Current painkiller level.
---@field stored_kcal integer Current stored calories.
---@field cash integer Current cash in cents.

---Only the listed fields are accepted; each supplied integer must be within
---[-1000000, 1000000] (except `cash`, which accepts [-1000000000, 1000000000]).
---@class CcbCharacterAdjustments
---@field moves? integer Move delta.
---@field pain? integer Pain delta.
---@field stamina? integer Stamina delta.
---@field hunger? integer Hunger delta.
---@field thirst? integer Thirst delta.
---@field sleepiness? integer Sleepiness delta.
---@field focus? integer Focus delta.
---@field radiation? integer Radiation delta.
---@field painkiller? integer Painkiller delta.
---@field stored_kcal? integer Stored-calorie delta.
---@field cash? integer Cash delta in cents (bounded to ±1000000000).

---@class CcbCharacterAdjustmentValue
---@field before CcbCharacterMutableState State before changes.
---@field after CcbCharacterMutableState State after changes.

---@class CcbCharacterAdjustmentResult: CcbResult
---@field value? CcbCharacterAdjustmentValue Present on success.

---@class CcbCharactersApi
end
local CcbCharactersApi = {}

---@class CcbCharacterDamageOptions
---@field body_part? GameId GameId<body_part>; omitted selects through native hit rules.
---@field armor_penetration? number -1000000..1000000; defaults to 0.
---@field armor_penetration_multiplier? number -1000..1000; defaults to 1.
---@field damage_multiplier? number -1000..1000; defaults to 1.
---@field min_hit? integer -1..1000000; defaults to -1.
---@field max_hit? integer -1..1000000; defaults to -1, otherwise at least min_hit.
---@field hit_roll? integer -1000000..1000000; defaults to 0.
---@field can_attack_high? boolean Defaults to true.

---@class CcbCreatureDamageOptions: CcbCharacterDamageOptions
---@field source? GameHandle Exact Creature source; omitted means no source.

---@class CcbDamageValue
---@field damage_type GameId GameId<damage_type>
---@field body_part GameId GameId<body_part>
---@field requested number
---@field before integer
---@field after integer
---@field dealt integer
---@field total_dealt integer
---@field changed boolean
---@field source? GameHandle Present only for an explicit creatures.damage source.

---@class CcbDamageResult: CcbResult
---@field value? CcbDamageValue

---@class CcbHealingValue
---@field body_part GameId GameId<body_part>
---@field requested integer
---@field before integer
---@field after integer
---@field maximum integer
---@field healed integer

---@class CcbHealingResult: CcbResult
---@field value? CcbHealingValue

---@param character GameHandle Exact live Character; native damage source is the Character itself.
---@param damage_type GameId GameId<damage_type>
---@param amount number Finite -1000000..1000000.
---@param options? CcbCharacterDamageOptions
---@return CcbDamageResult
function CcbCharactersApi.damage(character, damage_type, amount, options) end

---@param character GameHandle Exact live Character.
---@param body_part GameId GameId<body_part> present on the Character.
---@param amount integer 1..10000.
---@return CcbHealingResult
function CcbCharactersApi.heal(character, body_part, amount) end

---@param character GameHandle Exact live Character.
---@param amount integer Native healing amount applied to all body parts.
---@return CcbResult
function CcbCharactersApi.heal_all(character, amount) end

---@param character GameHandle Exact live Character.
---@param amount integer Native damage amount applied to all body parts without an attacker.
---@return CcbResult
function CcbCharactersApi.hurt_all(character, amount) end

---@param character GameHandle Exact live Character.
---@param male string Translated text for a male avatar.
---@param female string Translated text for a female avatar.
---@return CcbResult result value is false for a non-avatar Character.
function CcbCharactersApi.add_memorial(character, male, female) end

---@param character GameHandle Exact live Character.
---@param body_part GameId Registered GameId<body_part>; current anatomy membership is not required.
---@return CcbResult result value is the native current HP, including the native null-body-part result when this Character lacks the registered part.
function CcbCharactersApi.hp(character, body_part) end

---@param character GameHandle Exact live Character.
---@param body_part GameId Registered GameId<body_part>; current anatomy membership is not required.
---@return CcbResult result value is the native maximum HP for the requested part.
function CcbCharactersApi.hp_max(character, body_part) end

---Assign raw HP directly without healing, affliction removal or a maximum-HP clamp.
---@param character GameHandle Exact live Character.
---@param body_part GameId Registered GameId<body_part>; must be present unless native_fallback is true.
---@param hp integer Native signed-int HP value.
---@param native_fallback? boolean Use the native best-match anatomy lookup, including equivalent or secondary parts.
---@return CcbResult result value contains body_part, before, after, maximum and changed.
function CcbCharactersApi.set_hp(character, body_part, hp, native_fallback) end

---Read the native raw HP sum for all, major or minor body parts.
---@param character GameHandle Exact live Character.
---@param group 'ALL'|'ALL_MAJOR'|'ALL_MINOR'
---@return CcbResult result `value` is the integer HP sum.
function CcbCharactersApi.hp_group(character, group) end

---Set each selected body's raw HP to the same value; this does not clamp to maximum HP or add a healing delta.
---@param character GameHandle Exact live Character.
---@param group 'ALL'|'ALL_MAJOR'|'ALL_MINOR'
---@param hp integer Native signed-int raw HP value.
---@return CcbResult result `value` includes group, value_per_part, parts, before and after.
function CcbCharactersApi.set_hp_group(character, group, hp) end

---@class CcbCharacterBodyPartPickOptions
---@field wounded? boolean If set, only select parts whose wound state matches this value.
---@field types? string[] Keep parts matching at least one native body-part type.
---@field exclude_types? string[] Exclude parts matching any native body-part type.
---@field flags? string[] Require every listed JSON character flag.
---@field exclude_flags? string[] Exclude parts with any listed JSON character flag.
---@field title? string Accepted but ignored by the non-interactive picker.
---@field allow_cancel? boolean Accepted but ignored by the non-interactive picker.

---Select a uniform random main body part without opening a UI; an empty candidate set returns `no_match`.
---@param character GameHandle Exact live Character handle.
---@param options? CcbCharacterBodyPartPickOptions
---@return CcbResult result `value` contains accepted, cancelled, body_part, candidates, interactive and optional wounded.
function CcbCharactersApi.pick_body_part(character, options) end

---Select through native combat rules in an active write callback; does not execute the attack.
---@param attacker GameHandle Exact live Character.
---@param target GameHandle Exact live Creature.
---@param options? CcbTechniqueChoiceOptions
---@return CcbTechniqueChoiceResult
function CcbCharactersApi.choose_technique(attacker, target, options) end


--- Return the actual game avatar, independently of dialogue participants.
---@return GameHandle player Generation-checked player handle.
function CcbCharactersApi.avatar() end

---Tests the Character's profession or a matching hobby.
---@param character GameHandle Exact live Character handle.
---@param profession_id string Native profession id.
---@return CcbResult result `value` is boolean.
function CcbCharactersApi.has_profession(character, profession_id) end

---Send one string argument through the exact Character's native player-only message hook.
---The format string must already be translated and follows native add_msg_if_player(format, argument) semantics.
---NPC hooks are no-ops; messages are not broadcast through the global messages service.
---@param character GameHandle Exact live Character handle.
---@param translated_format string Already translated format string, at most 8192 UTF-8 bytes.
---@param argument string Single string formatting argument, at most 8192 UTF-8 bytes.
---@return CcbResult result value is true when the exact Character accepted the native call.
function CcbCharactersApi.add_msg_if_player(character, translated_format, argument) end
---Immediately drop this exact avatar's wielded item with the native deliberate-drop behavior.
---@param character GameHandle Exact avatar Character handle.
---@return CcbResult result `value.dropped` is true when a physical wielded item was present.
function CcbCharactersApi.drop_weapon(character) end

---Apply bounded integer deltas to an exact live Character.
---@param character GameHandle Exact live Character handle.
---@param adjustments CcbCharacterAdjustments
---@return CcbCharacterAdjustmentResult result
function CcbCharactersApi.adjust(character, adjustments) end

---@class CcbCharacterDemographicsUpdate
---@field age? integer Effective age in years, 0 through 10000.
---@field height_cm? integer Base height in centimeters, 1 through 10000.
---@field male? boolean Native Character gender flag.

---Update age, base height or the saved gender flag of an exact Character.
---@param character GameHandle Exact live Character handle.
---@param updates CcbCharacterDemographicsUpdate At least one field is required.
---@return CcbResult result `value.before` and `value.after` contain demographic snapshots.
function CcbCharactersApi.set_demographics(character, updates) end

---Query vehicle occupancy at the Character's current map square, matching the native vehicle-at-position lookup.
---This may differ from snapshot movement.in_vehicle, which is a cached passenger flag.
---@param character GameHandle Exact live Character handle.
---@return CcbResult result `value` is true when a vehicle occupies character.pos_bub().
function CcbCharactersApi.is_in_vehicle(character) end
---Apply native wetness rules, including rain protection and periodic checks.
---@param character GameHandle Exact live Character handle; monsters are rejected.
---@param amount integer Native int amount after dbl_or_var truncation; service range is -1000000..1000000.
---@return CcbResult result `value` is true when the native wetness routine ran.
function CcbCharactersApi.add_wet(character, amount) end

---Add an integer trust delta to the exact Character's faction.
---@param character GameHandle Exact live Character handle with a faction.
---@param amount integer Integer delta in -1000000..1000000.
---@return CcbResult
function CcbCharactersApi.add_faction_trust(character, amount) end

---Query native offers between two exact Character handles; counts are complete even if lists are truncated.
---@param trainer GameHandle Exact live trainer Character handle.
---@param student GameHandle Exact live student Character handle.
---@return CcbCharacterTrainingOffersResult
function CcbCharactersApi.training_offers(trainer, student) end

--- Return a detached complete list without sorting or truncation; the unqualified part is not included.
---@param character GameHandle Exact live Character handle.
---@return CcbBodyPartsResult
function CcbCharactersApi.body_parts(character) end

--- Select using the character anatomy weights. Unlike pick_body_part, this is not uniform over parts.
---@param character GameHandle Exact live Character handle.
---@param main_parts_only? boolean Map the weighted selection to its main part; defaults to false.
---@return CcbBodyPartIdResult
function CcbCharactersApi.random_body_part(character, main_parts_only) end

---Read native intimidation, including weapons, stimulants, drunkenness and enchantment modifiers.
---@param character GameHandle Exact live Character; no implicit dialogue participant.
---@return CcbResult result `value` is the current integer score; unavailable/stale handles return an error.
function CcbCharactersApi.intimidation(character) end

---@alias CcbCharacterGender 'male'|'female'

---@class CcbCharacterGenderResult: CcbResult
---@field value? CcbCharacterGender

---@class CcbCharacterSetGenderValue
---@field gender CcbCharacterGender Gender after synchronous observers finish.
---@field changed boolean Whether the requested write changed the previous value.

---@class CcbCharacterSetGenderResult: CcbResult
---@field value? CcbCharacterSetGenderValue

---Read the exact live Character's gender.
---@param character GameHandle
---@return CcbCharacterGenderResult
function CcbCharactersApi.get_gender(character) end

---Set the exact live Character's gender and notify on changes only.
---Returns a handle error if an observer removes or invalidates the Character.
---@param character GameHandle
---@param gender CcbCharacterGender Only 'male' and 'female' are accepted.
---@return CcbCharacterSetGenderResult
function CcbCharactersApi.set_gender(character, gender) end

---@param character GameHandle Exact live Character handle; subtype and lifecycle are checked before access.
---@param body_part_limit? integer
---@return CcbResult result `value` is a detached CcbCharacterSnapshot.
function CcbCharactersApi.snapshot(character, body_part_limit) end

---@param character GameHandle Exact live Character.
---@return CcbResult result value is the Character's native signed kill-experience counter.
function CcbCharactersApi.kill_experience(character) end

---Open a native topic-only conversation for the exact Avatar. NPC Characters keep the native no-op behavior.
---No dialogue participant or Avatar fallback is inferred for a stale or invalid handle.
---@param character GameHandle Exact live Character.
---@param topic string Nonempty native dialogue-topic id, with no extra byte limit.
---@return CcbResult result value is true when the topic conversation opened, false for a non-Avatar Character.
function CcbCharactersApi.open_topic(character, topic) end

---@param character GameHandle Exact live Character handle.
---@param flag GameId GameId<json_flag>. MUTATION_THRESHOLD checks the native threshold state.
---@return CcbResult result `value` is the native flag membership.
function CcbCharactersApi.has_flag(character, flag) end

---@param character GameHandle Exact live Character handle.
---@return CcbResult result `value` is the NPC danger-cache safety result; non-NPC Characters return true.
function CcbCharactersApi.is_safe(character) end

---@param observer GameHandle Exact live Character observer handle.
---@param options? CcbCharacterNearbyOptions
---@return CcbResult result
function CcbCharactersApi.nearby(observer, options) end

---@param attacker GameHandle Character handle performing the attack.
---@param target GameHandle Any live Creature handle to attack.
---@param technique string Literal martial-art technique id; empty means no forced technique.
---@param options? CcbCharacterAttackOptions
---@return CcbResult
function CcbCharactersApi.attack(attacker, target, technique, options) end

---@param attacker GameHandle Character handle with the wielded firearm.
---@param target GameHandle Any live Creature handle at which to fire.
---@return CcbResult
function CcbCharactersApi.ranged_attack(attacker, target) end

---@param character GameHandle Character to knock back.
---@param options? CcbCharacterKnockbackOptions
---@return CcbResult
function CcbCharactersApi.knockback(character, options) end

---@param character GameHandle Character supplying the explosion source and default position.
---@param options? CcbCharacterExplosionOptions
---@return CcbResult
function CcbCharactersApi.explosion(character, options) end

---@param character GameHandle Character whose tile receives the emission.
---@param emission string Valid native emission id.
---@param chance? number Finite multiplier from 0 through 1000; defaults to 1.
---@return CcbResult
function CcbCharactersApi.emit(character, emission, chance) end

---@class CcbCharacterCastSpellOptions
---@field hit_self? boolean Build the native fake spell with the self-hit policy.
---@field min_level? integer Native minimum spell level. Defaults to zero.
---@field max_level? integer Native level cap. Use -1 for no cap.
---@field message? string Message shown for the player caster after casting.
---@field npc_message? string Message shown for an NPC caster after casting.
---@field target? TripointCoord Explicit native target for a noninteractive cast.
---@field targeted? boolean Run native targeting. Cannot be combined with an explicit target.

---@param character GameHandle Character caster.
---@param spell GameId GameId<spell> to construct as a native fake spell.
---@param options? CcbCharacterCastSpellOptions
---@return CcbResult
function CcbCharactersApi.cast_spell(character, spell, options) end

---@class CcbCharacterDieOptions
---@field remove_corpse? boolean Native NPC corpse policy; not applied to the Avatar.
---@field suppress_message? boolean Native NPC quiet-death policy; not applied to the Avatar.
---@field final_effect? GameId Registered GameId<effect> applied for one permanent turn after the native death attempt, even if death prevention saves the Character. The retained native Character is used; other APIs still reject dead handles.

---@param character GameHandle Character to kill through native death rules.
---@param options? CcbCharacterDieOptions
---@return CcbResult
function CcbCharactersApi.die(character, options) end

---@param character GameHandle Character whose vital parts should be restored through the virtual hook.
---@return CcbResult
function CcbCharactersApi.prevent_death(character) end

---@param character GameHandle Character whose native enchantment cache should be rebuilt.
---@return CcbResult
function CcbCharactersApi.recalculate_enchantments(character) end

---Read the current native enchantment cache's custom value for this character.
---@param character GameHandle Exact live Character.
---@param key string Nonempty native custom value key, at most 256 bytes.
---@param base? number Value before the native modifier is applied. Defaults to zero.
---@return CcbResult result `value` is the modified number.
function CcbCharactersApi.enchantment_value(character, key, base) end

---@class CcbSpellsApi
local CcbSpellsApi = {}

---Read the Native math spell_level() result for an exact Character. The
---Native null id selects the highest known level; unknown ids return -1.
---@param character GameHandle Exact live Character handle; no avatar fallback.
---@param raw_spell_id string Raw Native spell id text.
---@return CcbResult result `value` is the Native effective level.
function CcbSpellsApi.effective_level(character, raw_spell_id) end

---@param character GameHandle Exact live Character.
---@param spell GameId GameId<spell>.
---@return CcbResult result value contains a detached spell snapshot including experience, or not_known if absent.
function CcbSpellsApi.get(character, spell) end

---@param character GameHandle Exact live Character.
---@param spell GameId GameId<spell>.
---@param baseline? boolean Use definition difficulty even for a known spell. Defaults to false.
---@return CcbResult result value is the native numeric spell difficulty.
function CcbSpellsApi.difficulty(character, spell, baseline) end

---Assign a native spell level without granting its spell-school trait. Nonnegative levels can learn an unknown spell; negative levels forget it.
---@param character GameHandle Exact live Character.
---@param spell GameId GameId<spell>.
---@param level integer Native signed-int level, retained without an additional Platform cap.
---@return CcbResult result value contains before and after snapshots, each absent when the spell is not known at that point.
function CcbSpellsApi.set_level(character, spell, level) end

---Set each known spell of the school to its current effective level plus the signed amount.
---Native limits still apply. A negative resulting level forgets the spell.
---@param character GameHandle Exact live Character.
---@param school GameId GameId<mutation> of the spell school.
---@param amount integer Signed native integer offset.
---@return CcbResult result value is the number of spells whose native setter was invoked.
function CcbSpellsApi.adjust_school_levels(character, school, amount) end

---Set experience. The default requires a known spell and accepts 0..1000000000.
---@param character GameHandle Exact live Character handle.
---@param spell GameId GameId<spell>.
---@param experience integer
---@param native_assignment? boolean True uses native signed-int assignment. Nonnegative experience can learn an unknown spell and negative experience forgets a known spell.
---@return CcbResult result Before and after snapshots are absent when the spell is unknown at that point.
function CcbSpellsApi.set_experience(character, spell, experience, native_assignment) end

---Calculate the native spell-specific experience threshold at the supplied level.
---@param spell GameId GameId<spell>.
---@param level integer Native signed-int spell level.
---@return integer Native experience threshold saturated to the signed-int range.
function CcbSpellsApi.experience_for_level(spell, level) end

---Forget a known spell through native level removal.
---@param character GameHandle Exact live Character handle.
---@param spell GameId GameId<spell>.
---@return CcbResult result `value` contains the forgotten snapshot and whether the spell is still known. Unknown spells return not_known.
function CcbSpellsApi.forget(character, spell) end

---Count matching entries in the native spellbook, including known level-zero spells.
---@param character GameHandle Exact live Character.
---@param school? GameId GameId<mutation> of the spell school. Omit to count all schools.
---@return CcbResult result value is the number of matching known spells.
function CcbSpellsApi.count(character, school) end

---Read the highest effective level among the Character's known spells of the supplied school.
---@param character GameHandle Exact live Character.
---@param school GameId GameId<mutation> of the spell school.
---@return CcbResult result value is the highest effective level, or -1 when no matching spell is known.
function CcbSpellsApi.school_level(character, school) end

---Sum effective levels of known spells at or above the minimum level.
---@param character GameHandle Exact live Character.
---@param school? GameId GameId<mutation> of the spell school. Omit to include all schools.
---@param minimum_level? integer Minimum effective level, from 0 through 10000. Defaults to zero.
---@return CcbResult result value is the sum of the matching effective levels.
function CcbSpellsApi.level_sum(character, school, minimum_level) end

---Read the native current and maximum mana.
---@param character GameHandle Exact live Character.
---@return CcbResult result value includes current and maximum as integers.
function CcbSpellsApi.mana(character) end

---Set native mana directly, preserving signed and over-maximum mana values.
---@param character GameHandle Exact live Character.
---@param amount integer Native signed-int mana value.
---@return CcbResult result value contains before and after mana snapshots.
function CcbSpellsApi.set_mana_raw(character, amount) end

---@class CcbRelocationMoveOptions
---@field strict? true Strict mode; when supplied it must be `true`. This is the only accepted option; force and fallback policies are unsupported.

---@class CcbRelocationMoveValue
---@field changed boolean True after a committed move; false for a same-tile no-op.
---@field scope 'monster'|'avatar'|'npc'|'vehicle' Current result scope; only exact Monster, Avatar, NPC, or Vehicle subtypes are supported.
---@field handle GameHandle Current exact Monster, Avatar, NPC, or Vehicle handle after the no-op or committed move. VehiclePart handles and their identity remain valid across this move.
---@field position TripointCoord Current absolute map-square position.
---@field overmap_terrain TripointCoord Absolute overmap-terrain position derived from the current map-square position.

---@class CcbRelocationMoveResult: CcbResult
---@field value? CcbRelocationMoveValue Present only when the typed relocation succeeds.
---@field error? CcbPlatformResultError Present when the exact handle, target token, or strict relocation precondition is rejected.

---@class CcbRelocationDimensionTravelOptions
---@field npc_travel_radius? integer Radius from the Avatar for NPC selection, in 0..60; 0 selects none.
---@field npc_travel_filter? 'all'|'follower'|'enemy'|'none' NPC selection predicate; default is `all`.
---@field item_travel_radius? integer Radius from the Avatar for item selection, in -1..60; -1 disables item travel.
---@field take_vehicle? boolean Include the vehicle at the Avatar's current tile; absence returns `no_vehicle`.

---@class CcbRelocationDimensionTravelValue
---@field accepted boolean Native game transition result.
---@field changed boolean True when the active dimension changed.
---@field before string Previous active dimension id.
---@field after string Current active dimension id.
---@field npc_travellers? integer Number of NPC handles selected for travel; absent when already in the requested dimension.
---@field items? integer Number of item handles selected for travel; absent when already in the requested dimension.
---@field vehicle? boolean Whether a vehicle was selected for travel; absent when already in the requested dimension.
---@field reason? string Present as `already_there` when the requested dimension is already active.

---@class CcbRelocationDimensionTravelResult: CcbResult
---@field value? CcbRelocationDimensionTravelValue Present for valid dimensions, including already-there no-ops.
---@field error? CcbPlatformResultError Present when the dimension id is invalid or a requested vehicle is missing; malformed options raise a Lua error.

---@class CcbAvatarTeleportOptions
---@field force? boolean Native `force` policy: select a nearby passable tile for solid destinations and allow telefrag damage.
---@field force_safe? boolean Native `force_safe` policy: select nearby passable/unoccupied destinations instead of telefragging.

---@class CcbAvatarTeleportValue
---@field accepted boolean Native `teleport_to_point` return value; false means the teleport was not accepted, though native prechecks can still unboard the Avatar.
---@field changed boolean True when native accepted the operation or the Avatar position/vehicle-boarded state changed; force fallback can end at the source square.
---@field scope 'avatar'
---@field handle GameHandle Current exact Avatar handle after the attempt.
---@field position TripointCoord Current absolute map-square position after the attempt.
---@field overmap_terrain TripointCoord Absolute overmap-terrain position derived from the current map-square position.

---@class CcbAvatarTeleportResult: CcbResult
---@field value? CcbAvatarTeleportValue Present when the request was well-formed and the exact Avatar handle resolved.
---@field error? CcbPlatformResultError Present for unsupported/invalid handles; malformed options or non-absolute coordinates raise a Lua error.

---@class CcbRelocationApi
do
local CcbRelocationApi = {}

---@class CcbCharacterTeleportOptions: CcbAvatarTeleportOptions

---@class CcbCharacterTeleportValue
---@field accepted boolean Native teleport_to_point return value; a rejected attempt may still unboard the Character.
---@field changed boolean True when native accepted the operation or position/boarded state changed.
---@field scope 'avatar'|'npc'
---@field handle GameHandle Exact Character handle after the attempt.
---@field position TripointCoord Current absolute map-square position.
---@field overmap_terrain TripointCoord Current absolute overmap-terrain position.

---@class CcbCharacterTeleportResult: CcbResult
---@field value? CcbCharacterTeleportValue Present when the exact Character resolved and the request was well-formed.
---@field error? CcbPlatformResultError Present for unsupported, stale or invalid handles; malformed options or coordinates raise errors.

---Use native safe teleport rules for the exact Avatar or NPC, including force policies and linked-item translation on acceptance.
---Native target loading/recentering rules are retained. No teleglow or internal success/failure messages are added.
---@param character GameHandle Exact live Avatar or NPC; other subtypes return unsupported.
---@param position TripointCoord Absolute map-square destination within native map-load coordinate bounds.
---@param options? CcbCharacterTeleportOptions
---@return CcbCharacterTeleportResult
function CcbRelocationApi.teleport_character(character, position, options) end

---@param avatar GameHandle Exact live Avatar handle; NPCs, Monsters, generic Characters, Vehicles, Items, and Zones are unsupported.
---@param position TripointCoord Absolute map-square target; local, relative, and overmap coordinates are rejected.
---@param options? CcbAvatarTeleportOptions Optional native `force`/`force_safe` policy; omitted means both false.
---@return CcbAvatarTeleportResult result Uses native `teleport_to_point` with safe=true, no teleglow, and no internal messages. It may load/recenter the active map; requires an active Platform write callback.
function CcbRelocationApi.teleport_avatar(avatar, position, options) end

---@class CcbCreatureTeleportValue
---@field accepted boolean Native teleport result.
---@field changed boolean Whether the operation was accepted or changed position or boarding.
---@field scope 'avatar'|'npc'|'monster'|'creature'
---@field handle GameHandle Exact Creature handle after the attempt.
---@field position TripointCoord Current absolute map-square position after the attempt.
---@field overmap_terrain TripointCoord Absolute overmap terrain derived from the new position.

---@class CcbCreatureTeleportResult: CcbResult
---@field value? CcbCreatureTeleportValue
---@field error? CcbPlatformResultError

---Use the native teleport policy for a live Creature, including monsters.
---@param creature GameHandle Exact live Creature handle.
---@param position TripointCoord Absolute map-square destination.
---@param options? CcbAvatarTeleportOptions
---@return CcbCreatureTeleportResult result
function CcbRelocationApi.teleport_creature(creature, position, options) end

---Set a live Creature's absolute map-square position directly via native `setpos`.
---@param creature GameHandle Exact live Creature handle.
---@param position TripointCoord Absolute map-square destination.
---@return CcbResult result `value` is the updated TripointCoord position.
function CcbRelocationApi.set_position(creature, position) end

---Move the deceased avatar during the final avatar_death callback before native death camera and corpse placement. Does not grant a live handle or change death state.
---@param position TripointCoord Absolute map-square destination.
---@param options? CcbAvatarTeleportOptions
---@return boolean accepted Native teleport result.
function CcbRelocationApi.teleport_deceased_avatar(position, options) end

---@class CcbItemRelocationValue
---@field accepted boolean Whether the destination accepted the copied item.
---@field changed boolean Whether the source was moved or removed.
---@field source_removed boolean Whether the original item was removed.
---@field before TripointCoord Original absolute map-square position.
---@field requested TripointCoord Requested absolute map-square destination.
---@field after? TripointCoord Destination on acceptance; original position for a rejected item_at move, absent for a consumed rejected teleport.
---@field handle? GameHandle Fresh destination identity when still in the active map; absent for remote placement or a consumed identity.
---@field remote? boolean Whether acceptance used a detached destination map.
---@field reason? string Native rejection reason.

---Move one top-level loaded map item, including contents and linked-item offsets.
---Preserves separate stacks and retains the source if placement is rejected.
---@param item GameHandle Exact live top-level map Item handle.
---@param position TripointCoord Explicit absolute map-square destination; distant destinations load a temporary map.
---@return CcbResult result value is CcbItemRelocationValue.
function CcbRelocationApi.item_at(item, position) end

---Teleport one top-level loaded map item through native add_item_or_charges semantics.
---Merges charge stacks and always removes the source after the placement attempt, including native destination rejection.
---Contents and linked-item offsets move together. A remote result does not fabricate a live destination handle.
---@param item GameHandle Exact live top-level map Item handle.
---@param position TripointCoord Explicit absolute map-square destination.
---@return CcbResult result value is CcbItemRelocationValue; inspect accepted and source_removed separately.
function CcbRelocationApi.teleport_item(item, position) end

---@param entity GameHandle Exact live Monster, Avatar, NPC, or Vehicle GameHandle; generic Character and other unsupported subtypes return `unsupported`.
---@param target MapTileToken Exact token for the target map square; raw coordinates and implicit/fallback target lookup are unsupported.
---@param options? CcbRelocationMoveOptions Optional strict-only policy; omitted means strict mode. No force or fallback policy is supported.
---@return CcbRelocationMoveResult result `value` is a CcbRelocationMoveValue; failures return the typed error envelope.
function CcbRelocationApi.move(entity, target, options) end

---@param avatar GameHandle Exact live Avatar handle; generic Character and other GameHandle subtypes are unsupported.
---@param target OvermapTileToken Exact absolute OMT target token; the operation is expected to shift/load the active map as needed.
---@param options? CcbRelocationMoveOptions Optional strict-only policy; omitted means strict mode. No force or fallback policy is supported.
---@return CcbRelocationMoveResult result `value` is a CcbRelocationMoveValue; failures return the typed error envelope.
function CcbRelocationApi.travel_to_omt(avatar, target, options) end

---@param dimension string Registered dimension id.
---@param options? CcbRelocationDimensionTravelOptions Optional Avatar-centered NPC/item/vehicle selection options.
---@return CcbRelocationDimensionTravelResult result Requires an active map and a write callback; malformed options raise a Lua error. This operation may load/save worlds and change the active dimension.
function CcbRelocationApi.travel_to_dimension(dimension, options) end

---@class CcbWeatherTypeIdPage
---@field items GameId[] Bounded weather-type ids.
---@field total integer Total nested weather-type ids.
---@field returned integer Number of ids returned in the bounded page.
---@field truncated boolean True when the native list exceeded the nested bound.

---@class CcbWeatherSourceSnapshot
---@field weather GameId GameId<weather_type> Source weather type.
---@field mod string Mod id that supplied the source.

---@class CcbWeatherSourcePage
---@field items CcbWeatherSourceSnapshot[] Bounded weather-type sources.
---@field total integer Total sources.
---@field returned integer Number of sources returned in the bounded page.
---@field truncated boolean True when the native source list exceeded the nested bound.

---@class CcbWeatherTypeSnapshot
---@field id GameId GameId<weather_type>
---@field name string Detached translated weather name.
---@field loaded boolean Whether the native definition was loaded.
---@field symbol string Weather display symbol.
---@field sun_symbol string Sun display symbol.
---@field ranged_penalty integer
---@field sight_penalty number
---@field light_modifier integer
---@field light_multiplier number
---@field sun_multiplier number
---@field sound_attenuation integer
---@field dangerous boolean
---@field precipitation 'none'|'very_light'|'light'|'heavy'
---@field precipitation_mm_per_hour number
---@field rains boolean
---@field temperature_modifier_c number
---@field priority integer
---@field tiles_animation string
---@field sound_category 'silent'|'drizzle'|'rainy'|'rainstorm'|'thunder'|'flurries'|'snowstorm'|'snow'|'portal_storm'|'clear'|'sunny'|'cloudy'
---@field duration_min TimeDuration
---@field duration_max TimeDuration
---@field required_weathers CcbWeatherTypeIdPage
---@field sources CcbWeatherSourcePage

---@class CcbWeatherListOptions
---@field offset? integer Non-negative offset, bounded to 0..1000000.
---@field limit? integer Requested page size, bounded to 0..256.
---@field query? string Case-insensitive id/name query, at most 128 bytes.
---@field dangerous? boolean Filter by the dangerous flag.
---@field rains? boolean Filter by the rains flag.

---@class CcbWeatherListPage
---@field items CcbWeatherTypeSnapshot[] Bounded weather-type snapshots ordered by id.
---@field total integer Total matching weather types.
---@field returned integer Number of snapshots returned.
---@field offset integer Effective page offset.
---@field limit integer Effective page limit.
---@field truncated boolean True when the page limit capped the result.

---@class CcbWeatherPointSnapshot
---@field at TimePoint Sample time.
---@field weather GameId GameId<weather_type> Weather condition at the sample.
---@field temperature UnitValue Temperature UnitValue<temperature> in kelvins.
---@field temperature_c number Temperature in Celsius.
---@field humidity number
---@field pressure number
---@field wind_speed_mph number
---@field wind_direction_degrees integer
---@field wind_description string
---@field position TripointCoord Absolute map-square sample position.
---@field precipitation_mm_per_hour number
---@field sunlight number
---@field sun_irradiance number
---@field moonlight number
---@field is_day boolean
---@field is_night boolean

---@class CcbWeatherCurrentSnapshot
---@field weather GameId GameId<weather_type> Current weather id.
---@field type? CcbWeatherTypeSnapshot Current weather definition, when valid.
---@field temperature UnitValue Current temperature UnitValue<temperature> in kelvins.
---@field temperature_c number Current temperature in Celsius.
---@field wind_speed_mph integer
---@field wind_direction_degrees integer
---@field next_update TimePoint
---@field changed boolean
---@field lightning_active boolean
---@field weather_override? GameId GameId<weather_type> Active weather override, when present.
---@field temperature_override? UnitValue Temperature override UnitValue<temperature>, when present.
---@field wind_speed_override_mph? integer Wind-speed override, when present.
---@field wind_direction_override_degrees? integer Wind-direction override, when present.
---@field precise CcbWeatherPointSnapshot Precise current weather sample.

---@class CcbWeatherStringPage
---@field items string[] Bounded native strings.
---@field total integer Total native strings.
---@field returned integer Number of strings returned.
---@field truncated boolean True when the native list exceeded the nested bound.

---@class CcbWeatherSeasonModifiers
---@field temperature_modifier integer
---@field humidity_modifier integer

---@class CcbWeatherSeasonalSnapshot
---@field spring CcbWeatherSeasonModifiers
---@field summer CcbWeatherSeasonModifiers
---@field autumn CcbWeatherSeasonModifiers
---@field winter CcbWeatherSeasonModifiers

---@class CcbWeatherGeneratorSnapshot
---@field climate_station string Station id, or an empty string when station-based climate is disabled.
---@field id GameId GameId<weather_generator>
---@field loaded boolean Whether the native generator was loaded.
---@field base_temperature_c number
---@field base_humidity number
---@field base_pressure number
---@field base_wind_mph number
---@field wind_distribution_peaks integer
---@field wind_season_variation integer
---@field seasonal CcbWeatherSeasonalSnapshot
---@field blacklist CcbWeatherStringPage
---@field whitelist CcbWeatherStringPage
---@field sorted_weather CcbWeatherTypeIdPage

---@class CcbWeatherForecastOptions
---@field start? TimePoint Forecast start; defaults to the current turn.
---@field position? TripointCoord Absolute map-square position; defaults to the avatar position.
---@field step? TimeDuration Forecast step, from 1 minute through 24 hours.
---@field limit? integer Number of samples, bounded to 0..168.
---@field respect_override? boolean Whether the weather override affects conditions.

---@class CcbWeatherForecastPage
---@field items CcbWeatherPointSnapshot[] Dense forecast samples.
---@field returned integer Number of samples returned.
---@field limit integer Effective sample limit.
---@field start TimePoint Effective forecast start.
---@field step TimeDuration Effective forecast step.
---@field position TripointCoord Effective absolute map-square position.
---@field respected_override boolean Whether an active weather override was applied.

---@class CcbWeatherLimits
---@field catalog_limit integer Maximum weather-type page size.
---@field maximum_catalog_offset integer Maximum weather-type catalog offset.
---@field maximum_nested_values integer Maximum nested values returned by the weather API.
---@field forecast_limit integer Maximum forecast sample count.
---@field forecast_minimum_step TimeDuration Minimum forecast step.
---@field forecast_maximum_step TimeDuration Maximum forecast step.
---@field forecast_maximum_horizon TimeDuration Maximum forecast horizon.
---@field maximum_wind_speed_mph integer Maximum wind-speed override.
---@field maximum_wind_direction_degrees integer Maximum wind-direction override.
---@field maximum_temperature_kelvin number Maximum temperature override in kelvins.
---@field maximum_custom_light_level integer Maximum level accepted by override_light; append_light_event accepts the native signed integer range.
---@field maximum_custom_light_duration TimeDuration Maximum duration accepted by override_light; append_light_event accepts signed engine durations.
---@field maximum_custom_light_key_bytes integer Maximum key length accepted by override_light; append_light_event preserves native keys without this limit.
---@field maximum_pending_custom_light_events integer Maximum pending events accepted by override_light; append_light_event appends without this limit.

---@class CcbWeatherApi
local CcbWeatherApi = {}

---@param options? CcbWeatherListOptions
---@return CcbWeatherListPage result Detached bounded weather-type page.
function CcbWeatherApi.types(options) end

---@param id GameId GameId<weather_type>
---@return CcbWeatherTypeSnapshot result Detached weather-type snapshot.
function CcbWeatherApi.type(id) end

---@return CcbWeatherCurrentSnapshot result Detached current-weather snapshot.
function CcbWeatherApi.current() end

---@return CcbWeatherGeneratorSnapshot result Detached weather-generator snapshot.
function CcbWeatherApi.generator() end

---@param options? CcbWeatherForecastOptions
---@return CcbWeatherForecastPage result Detached bounded forecast page.
function CcbWeatherApi.forecast(options) end

---@return CcbWeatherLimits result Detached weather API limits.
function CcbWeatherApi.limits() end

---@class CcbWeatherWindOptions
---@field speed_mph? integer Wind-speed override in mph.
---@field direction_degrees? integer Wind-direction override in degrees.
---@field clear_speed? boolean Clear the wind-speed override.
---@field clear_direction? boolean Clear the wind-direction override.

---@class CcbWeatherLightOverrideResult
---@field level integer Applied custom-light level.
---@field duration TimeDuration Requested custom-light duration.
---@field expires_at TimePoint Custom-light expiration time.
---@field key string Custom-light coordination key, or an empty string.
---@field accepted boolean Whether the custom-light override was accepted.
---@field replaced boolean Whether an existing keyed event was replaced; append_light_event always returns false.

---@param id GameId GameId<weather_type>
---@return CcbResult result `value` is a CcbWeatherCurrentSnapshot.
function CcbWeatherApi.set_override(id) end

---@return CcbResult result `value` is a CcbWeatherCurrentSnapshot.
function CcbWeatherApi.clear_override() end

---Change the current weather sample and clear temperature caches. Normal weather refresh can replace the sample.
---@param temperature UnitValue UnitValue<temperature>, within 0..1000 kelvin.
---@return CcbResult result `value` is true after changing the sample.
function CcbWeatherApi.set_current_temperature(temperature) end

---Change the current weather humidity sample and clear temperature caches.
---@param humidity number Finite humidity value within -1000..1000.
---@return CcbResult result `value` is true after changing the sample.
function CcbWeatherApi.set_humidity(humidity) end

---Change the current weather pressure sample and clear temperature caches.
---@param pressure number Finite pressure value within -10000..100000.
---@return CcbResult result `value` is true after changing the sample.
function CcbWeatherApi.set_pressure(pressure) end

---Change the current weather sample windpower and clear temperature caches.
---@param windpower number Finite windpower value within -1000..1000.
---@return CcbResult result `value` is true after changing the sample.
function CcbWeatherApi.set_windpower(windpower) end

---@param temperature UnitValue UnitValue<temperature>
---@return CcbResult result `value` is a CcbWeatherCurrentSnapshot.
function CcbWeatherApi.set_temperature_override(temperature) end

---@return CcbResult result `value` is a CcbWeatherCurrentSnapshot.
function CcbWeatherApi.clear_temperature_override() end

---@param options CcbWeatherWindOptions
---@return CcbResult result `value` is a CcbWeatherCurrentSnapshot.
function CcbWeatherApi.set_wind(options) end

---@return CcbResult result `value` is a CcbWeatherCurrentSnapshot.
function CcbWeatherApi.clear_overrides() end

---@return CcbResult result `value` is a CcbWeatherCurrentSnapshot.
function CcbWeatherApi.refresh() end

---Make the normal weather update due this turn without immediately recomputing weather.
function CcbWeatherApi.request_update() end

---@return CcbResult result `value` is a CcbWeatherCurrentSnapshot.
function CcbWeatherApi.activate_lightning() end

---@param level integer
---@param duration TimeDuration
---@param key? string
---@return CcbResult result `value` is a CcbWeatherLightOverrideResult.
function CcbWeatherApi.override_light(level, duration, key) end

---@param level integer Native signed timed-event strength.
---@param duration TimeDuration Signed duration before the native one-second expiry offset.
---@param key? string Native timed-event key; every call appends, including duplicate keys.
---@return CcbResult result `value` is a CcbWeatherLightOverrideResult with `replaced` always false.
function CcbWeatherApi.append_light_event(level, duration, key) end

---@class ZoneToken
---@field faction GameId GameId<faction> Faction owning the zone.
---@field type GameId GameId<zone> Zone type identity.
---@field name string Zone name.
---@field start TripointCoord Absolute map-square start; for personal zones this is the current absolute view.
---@field end TripointCoord Absolute map-square end; for personal zones this is the current absolute view.
---@field relative_start? TripointCoord Relative map-square start for personal zones; use this for `set_position` round-trips.
---@field relative_end? TripointCoord Relative map-square end for personal zones; use this for `set_position` round-trips.
---@field vehicle boolean Whether the zone is vehicle-bound; vehicle zones are read-only loaded-map views.
---@field kind 'global'|'personal'|'vehicle' Zone storage and position kind.
---@field is_valid fun(self: ZoneToken): boolean False after the native zone, runtime, or world identity becomes stale.
---@field status fun(self: ZoneToken): CcbResult Typed status with a fail-closed error when the token is stale or no longer resolves.

---@class CcbZoneTypeSnapshot
---@field id GameId GameId<zone>
---@field name string

---@class CcbZoneTypeListOptions
---@field offset? integer
---@field limit? integer
---@field query? string

---@class CcbZoneTypePage
---@field items CcbZoneTypeSnapshot[]
---@field offset integer
---@field limit integer
---@field total integer
---@field returned integer
---@field has_more boolean

---@class CcbZoneListOptions
---@field offset? integer
---@field limit? integer
---@field query? string
---@field faction? GameId GameId<faction>
---@field type? GameId GameId<zone>
---@field kind? 'global'|'personal'|'vehicle' Filter by zone storage and position kind.

---@class CcbZoneOptionDescription
---@field label string Human-readable option label.
---@field value string Current option value.

---@class CcbZoneOptionPage
---@field items CcbZoneOptionDescription[] Bounded option descriptions.
---@field total integer Total native option descriptions.
---@field returned integer Number of option descriptions returned.
---@field truncated boolean True when the nested option bound capped the page.

---Personal-zone position round-trips through `set_position` use the optional
---relative coordinates; absolute `start`/`end` are the current view. Vehicle-bound
---zone views are read-only and describe the loaded map only.
---@class CcbZoneSnapshot
---@field token ZoneToken
---@field name string
---@field type GameId GameId<zone>
---@field type_name string Player-facing zone type name.
---@field faction GameId GameId<faction>
---@field start TripointCoord
---@field end TripointCoord
---@field relative_start? TripointCoord Relative map-square start for personal zones.
---@field relative_end? TripointCoord Relative map-square end for personal zones.
---@field center TripointCoord Absolute map-square center.
---@field invert boolean Whether the zone's inclusion rule is inverted.
---@field temporarily_disabled boolean Whether the zone is temporarily disabled.
---@field displayed boolean Whether the zone is currently displayed.
---@field vehicle boolean Whether the zone is vehicle-bound; vehicle zones are read-only views limited to the loaded map.
---@field kind 'global'|'personal'|'vehicle' Zone storage and position kind.
---@field enabled boolean
---@field has_options boolean Whether the zone has configurable options.
---@field options CcbZoneOptionPage Basic bounded option-description page.

---@class CcbZoneListPage
---@field items CcbZoneSnapshot[]
---@field faction GameId GameId<faction>
---@field position? TripointCoord
---@field offset integer
---@field limit integer
---@field total integer
---@field returned integer
---@field has_more boolean

---@class CcbZoneCreateOptions
---@field name string Bounded zone name.
---@field type GameId GameId<zone> Zone type identity.
---@field faction? GameId GameId<faction> Faction owning the zone; defaults to the native default faction.
---@field start TripointCoord Zone start position; personal zones require relative coordinates, other kinds require absolute coordinates.
---@field end TripointCoord Zone end position; personal zones require relative coordinates, other kinds require absolute coordinates.
---@field invert? boolean Whether the zone's inclusion rule is inverted.
---@field enabled? boolean Whether the zone is enabled.
---@field kind 'global'|'personal' Zone storage and position kind; required.

---@class CcbZoneMutationResult
---@field changed boolean Whether the requested mutation changed the zone.
---@field zone CcbZoneSnapshot Resulting detached zone snapshot.

---@class CcbZoneRemoveResult
---@field removed boolean Whether the zone was removed.
---@field zone CcbZoneSnapshot Detached snapshot of the removed zone.

---@class CcbZonesApi
local CcbZonesApi = {}

---@param options? CcbZoneTypeListOptions
---@return CcbZoneTypePage
function CcbZonesApi.types(options) end

---@param id GameId GameId<zone>
---@return CcbZoneTypeSnapshot
function CcbZonesApi.type(id) end

---@param options? CcbZoneListOptions
---@return CcbResult result `value` is a CcbZoneListPage.
function CcbZonesApi.list(options) end

---@param position TripointCoord
---@param options? CcbZoneListOptions
---@return CcbResult result `value` is a CcbZoneListPage.
function CcbZonesApi.at(position, options) end

---@param token ZoneToken
---@return CcbResult result `value` is a CcbZoneSnapshot.
function CcbZonesApi.get(token) end

---@param token ZoneToken
---@param position TripointCoord
---@return CcbResult result `value` is boolean.
function CcbZonesApi.contains(token, position) end

---Vehicle zones are read-only loaded-map views and cannot be created.
---@param options CcbZoneCreateOptions
---@return CcbResult result `value` is a CcbZoneSnapshot.
function CcbZonesApi.create(options) end

---@param token ZoneToken
---@param name string New bounded zone name.
---@return CcbResult result `value` is a CcbZoneMutationResult; vehicle tokens return error.code `unsupported_vehicle_mutation`.
function CcbZonesApi.rename(token, name) end

---@param token ZoneToken
---@param enabled boolean
---@return CcbResult result `value` is a CcbZoneMutationResult; vehicle tokens return error.code `unsupported_vehicle_mutation`.
function CcbZonesApi.set_enabled(token, enabled) end

---@param token ZoneToken
---@param disabled boolean
---@return CcbResult result `value` is a CcbZoneMutationResult; vehicle tokens return error.code `unsupported_vehicle_mutation`.
function CcbZonesApi.set_temporary_disabled(token, disabled) end

---Personal zones require relative map-square coordinates; all other kinds require absolute map-square coordinates.
---@param token ZoneToken
---@param start TripointCoord
---@param finish TripointCoord
---@return CcbResult result `value` is a CcbZoneMutationResult; vehicle tokens return error.code `unsupported_vehicle_mutation`.
function CcbZonesApi.set_position(token, start, finish) end

---@param token ZoneToken
---@return CcbResult result `value` is a CcbZoneRemoveResult; vehicle tokens return error.code `unsupported_vehicle_mutation`.
function CcbZonesApi.remove(token) end

---@class CcbHordeLimits
---@field maximum_radius integer Maximum supported horde query radius.
---@field maximum_radius_z integer Maximum supported vertical horde query radius.
---@field maximum_limit integer Maximum number of horde results per query.
---@field maximum_offset integer Maximum horde query offset.
---@field maximum_tracking_intensity integer Maximum supported horde tracking intensity.
---@field maximum_signal_power integer Maximum supported broadcast signal power.
---@field maximum_legacy_population integer Maximum supported legacy horde population.
---@field flavors string[] Supported horde flavors.
---@field existing_only boolean Whether live horde entities/groups are restricted to existing overmaps.

---@class HordeEntityToken
---@field position TripointCoord Absolute map-square position captured by this token.
---@field monster GameId GameId<monster> captured by this token.
---@field runtime_generation integer Lua Platform runtime generation bound at issuance.
---@field world_generation integer World generation bound at issuance.
---@field owner_generation integer Horde-token owner generation; changes when Platform runtime/world ownership is reset.
---@field identity_generation integer Process-local native identity generation of the referenced entity.
---@field is_valid fun(self: HordeEntityToken): boolean False when the token no longer resolves to the same live entity.
---@field __tostring fun(self: HordeEntityToken): string Stable token identity string.
---@operator eq(HordeEntityToken): boolean Equality compares position, monster, runtime, world, and native identity.

---@class LegacyHordeToken
---@field position TripointCoord Absolute submap position captured by this token.
---@field group GameId GameId<monster_group> captured by this token.
---@field runtime_generation integer Lua Platform runtime generation bound at issuance.
---@field world_generation integer World generation bound at issuance.
---@field owner_generation integer Horde-token owner generation; changes when Platform runtime/world ownership is reset.
---@field identity_generation integer Process-local native identity generation of the referenced group.
---@field is_valid fun(self: LegacyHordeToken): boolean False when the token no longer resolves to the same live group.
---@field __tostring fun(self: LegacyHordeToken): string Stable token identity string.
---@operator eq(LegacyHordeToken): boolean Equality compares position, group, runtime, world, and native identity.

---@class CcbHordePageOptions
---@field offset? integer Non-negative bounded page offset.
---@field limit? integer Page size, capped by CcbHordeLimits.maximum_limit.

---@class CcbHordeEntityQueryOptions: CcbHordePageOptions
---@field radius? integer Absolute OMT query radius from 0 through CcbHordeLimits.maximum_radius.
---@field radius_z? integer Absolute vertical query radius from 0 through CcbHordeLimits.maximum_radius_z.
---@field flavors? string[] Dense one-based flavor names.
---@field monster? GameId GameId<monster> filter.

---@class CcbHordeLegacyQueryOptions: CcbHordePageOptions
---@field radius? integer Absolute OMT query radius from 0 through CcbHordeLimits.maximum_radius.
---@field radius_z? integer Absolute vertical query radius from 0 through CcbHordeLimits.maximum_radius_z.
---@field horde_only? boolean Restrict results to legacy groups marked as hordes.

---@class CcbHordeLegacyGroupOptions
---@field group GameId GameId<monster_group> to instantiate.
---@field position TripointCoord Absolute submap insertion position.
---@field population? integer Population from 0 through CcbHordeLimits.maximum_legacy_population.
---@field interest? integer Interest from 15 through 100.
---@field dying? boolean Whether native decay is enabled.
---@field horde? boolean Whether this is a horde group.
---@field behavior? "none"|"city"|"roam"|"nemesis" Native horde behavior.
---@field target? TripointCoord Absolute submap target on the group's z-level.
---@field nemesis_target? TripointCoord Absolute submap nemesis target on the group's z-level.

---@class CcbHordeLegacyGroupUpdateOptions
---@field population? integer Population from 0 through CcbHordeLimits.maximum_legacy_population.
---@field interest? integer Interest from 15 through 100.
---@field dying? boolean Whether native decay is enabled.
---@field horde? boolean Whether this is a horde group.
---@field behavior? "none"|"city"|"roam"|"nemesis" Native horde behavior.
---@field target? TripointCoord Absolute submap target on the group's z-level.
---@field nemesis_target? TripointCoord Absolute submap target on the group's z-level.

---@class CcbHordeEntitySnapshot
---@field token HordeEntityToken Generation-bound identity token.
---@field position TripointCoord Absolute map-square position.
---@field overmap_position TripointCoord Absolute OMT position.
---@field monster GameId GameId<monster> identity.
---@field name string Detached monster name.
---@field flavor "active"|"idle"|"dormant"|"immobile" Native horde-map flavor.
---@field active boolean Whether tracking is active.
---@field heavy boolean Whether detailed monster state is retained.
---@field destination TripointCoord Absolute map-square destination.
---@field tracking_intensity integer Native tracking intensity.
---@field moves integer Native movement counter.
---@field last_processed TimePoint Native last-processed turn.

---@class CcbHordeEntityPage
---@field items CcbHordeEntitySnapshot[] Detached entity snapshots.
---@field total integer
---@field offset integer
---@field limit integer
---@field returned integer
---@field has_more boolean
---@field radius integer Effective query radius.
---@field radius_z integer Effective vertical query radius.
---@field existing_overmaps integer Number of existing overmaps inspected.
---@field existing_only boolean Always true for this bounded API.
---@field flavors integer Effective native flavor mask.

---@class CcbHordeLegacyMonsterSnapshot
---@field id GameId GameId<monster> identity.
---@field name string Detached monster name.
---@field position TripointCoord Absolute map-square position.

---@class CcbHordeLegacyMonsterPage
---@field items CcbHordeLegacyMonsterSnapshot[] Detached tracked-monster snapshots.
---@field total integer Total tracked monsters.
---@field limit integer Fixed native safety limit.
---@field returned integer
---@field truncated boolean True when the tracked-monster list exceeded the limit.

---@class CcbHordeLegacyGroupSnapshot
---@field token LegacyHordeToken Generation-bound identity token.
---@field group GameId GameId<monster_group> identity.
---@field position TripointCoord Absolute submap position.
---@field overmap_position TripointCoord Absolute OMT position.
---@field target TripointCoord Absolute submap target.
---@field nemesis_target TripointCoord Absolute submap target.
---@field population integer Native population when no individual monsters are tracked.
---@field tracked_monsters integer Number of individually tracked monsters.
---@field interest integer Native interest.
---@field dying boolean Native decay flag.
---@field horde boolean Native horde flag.
---@field behavior "none"|"city"|"roam"|"nemesis" Native behavior.
---@field empty boolean Whether the group is empty.
---@field safe boolean Native safety classification.
---@field average_speed number Native average speed.
---@field monsters CcbHordeLegacyMonsterPage Bounded tracked-monster page.

---@class CcbHordeLegacyGroupPage
---@field items CcbHordeLegacyGroupSnapshot[] Detached legacy-group snapshots.
---@field offset integer
---@field limit integer
---@field total integer
---@field returned integer
---@field has_more boolean
---@field radius integer Effective query radius.
---@field radius_z integer Effective vertical query radius.
---@field horde_only boolean Effective horde-only filter.
---@field existing_overmaps integer Number of existing overmaps inspected.
---@field existing_only boolean Always true for this bounded API.

---@class CcbHordeSummary
---@field position TripointCoord Absolute OMT query center.
---@field entities integer Number of horde entities.
---@field active integer Active entity count.
---@field idle integer Idle entity count.
---@field dormant integer Dormant entity count.
---@field immobile integer Immobile entity count.
---@field legacy_hordes integer Number of legacy horde groups.
---@field legacy_population integer Estimated legacy population.
---@field estimated_size integer Combined bounded estimate.
---@field has_horde boolean Whether any matching horde exists.
---@field existing_only boolean Always true for this bounded API.

---@class CcbHordeAlertResult
---@field status "committed" Status of the single-entity commit.
---@field before CcbHordeEntitySnapshot Detached pre-commit snapshot.
---@field after CcbHordeEntitySnapshot Detached post-commit snapshot; the token remains valid.

---@class CcbHordeEntityCreateResult: CcbHordeEntitySnapshot
---@field status "committed" Status of the single-entity creation commit.

---@class CcbHordeLegacyGroupUpdateResult
---@field status "committed" Status of the single-group commit.
---@field before CcbHordeLegacyGroupSnapshot Detached pre-commit snapshot.
---@field after CcbHordeLegacyGroupSnapshot Detached post-commit snapshot; the token remains valid.

---@class CcbHordeLegacyGroupCreateResult: CcbHordeLegacyGroupSnapshot
---@field status "committed" Status of the single-group creation commit.

---@class CcbHordeEntityRemoveResult: CcbHordeEntitySnapshot
---@field status "committed" Status of the single removal commit.
---@field removed boolean Always true when returned as a successful value; the token is stale afterward.

---@class CcbHordeSignalResult
---@field status "broadcast" Status of the completed signal broadcast.
---@field center TripointCoord Absolute map-square origin after native submap normalization.
---@field signal_power integer Broadcast signal power.

---@class CcbHordeLegacyGroupRemoveResult: CcbHordeLegacyGroupSnapshot
---@field status "committed" Status of the single removal commit.
---@field removed boolean Always true when returned as a successful value; the token is stale afterward.

---@class CcbHordeDefinitionSummary
---@field id GameId GameId<monster_group> Horde definition identity.
---@field default_monster GameId|nil GameId<monster>, if any.
---@field entries integer Number of entries in the definition.
---@field is_animal boolean Whether the definition is for animals.
---@field safe boolean Whether the definition is safe.

---@class CcbHordeStringPage
---@field items string[] Detached strings.
---@field total integer
---@field limit integer
---@field returned integer
---@field truncated boolean

---@class CcbHordeDefinitionEntry
---@field kind "group"|"monster" Entry kind.
---@field id GameId Monster or monster-group identity.
---@field frequency integer Entry frequency.
---@field cost_multiplier number Entry cost multiplier.
---@field pack_minimum integer Minimum pack size.
---@field pack_maximum integer Maximum pack size.
---@field starts TimeDuration Entry start delay.
---@field ends TimeDuration Entry end delay.
---@field lasts_forever boolean Whether the entry lasts forever.
---@field event string Holiday event name.
---@field conditions CcbHordeStringPage Entry conditions.

---@class CcbHordeDefinitionEntryPage
---@field items CcbHordeDefinitionEntry[] Detached horde definition entries.
---@field total integer
---@field offset integer
---@field limit integer
---@field returned integer
---@field has_more boolean

---@class CcbHordeDefinitionPage
---@field items CcbHordeDefinitionSummary[] Detached horde definitions.
---@field offset integer
---@field limit integer
---@field total integer
---@field returned integer
---@field has_more boolean

---@class CcbHordeDefinition
---@field id GameId GameId<monster_group> Horde definition identity.
---@field default_monster GameId|nil GameId<monster>, if any.
---@field is_animal boolean Whether the definition is for animals.
---@field replace_monster_group boolean Whether the definition replaces another group.
---@field new_monster_group GameId|nil Replacement monster-group identity, if any.
---@field replacement_time TimeDuration Replacement time.
---@field safe boolean Whether the definition is safe.
---@field frequency_total integer Total entry frequency.
---@field entries CcbHordeDefinitionEntryPage Definition entries page.

---@class CcbHordeMonsterPage
---@field items GameId[] GameId<monster> identities.
---@field group GameId GameId<monster_group> Horde definition identity.
---@field recursive boolean Whether recursively referenced groups were included.
---@field offset integer
---@field limit integer
---@field total integer
---@field returned integer
---@field has_more boolean

---@class CcbHordesApi
---@return CcbHordeLimits
function CcbHordesApi.limits() end

---@param options? CcbHordePageOptions
---@return CcbHordeDefinitionPage
function CcbHordesApi.definitions(options) end

---@param id GameId GameId<monster_group> Horde definition identity.
---@param options? CcbHordePageOptions
---@return CcbHordeDefinition
function CcbHordesApi.definition(id, options) end

---@class CcbHordeMonsterQuery: CcbHordePageOptions
---@field order? "id"|"native" Default id sorts and deduplicates; native retains original order and duplicate occurrences.

---@param id GameId GameId<monster_group> Horde definition identity.
---@param recursive? boolean Include recursively referenced groups.
---@param options? CcbHordeMonsterQuery
---@return CcbHordeMonsterPage
function CcbHordesApi.monsters(id, recursive, options) end

---@param group GameId GameId<monster_group> Horde definition identity.
---@param monster GameId GameId<monster> Monster identity.
---@return boolean
function CcbHordesApi.contains(group, monster) end

---@param center TripointCoord Absolute OMT query center.
---@param options? CcbHordeEntityQueryOptions
---@return CcbHordeEntityPage
function CcbHordesApi.entities(center, options) end

---@param token HordeEntityToken Exact generation-bound entity token.
---@return CcbResult result `value` is a CcbHordeEntitySnapshot.
function CcbHordesApi.entity(token) end

---@param center TripointCoord Absolute OMT query center.
---@param options? CcbHordeLegacyQueryOptions
---@return CcbHordeLegacyGroupPage
function CcbHordesApi.legacy_groups(center, options) end

---@param token LegacyHordeToken Exact generation-bound legacy-group token.
---@return CcbResult result `value` is a CcbHordeLegacyGroupSnapshot.
function CcbHordesApi.legacy_group(token) end

---@param position TripointCoord Absolute OMT query center.
---@return CcbHordeSummary
function CcbHordesApi.summary(position) end

---@param position TripointCoord Absolute map-square insertion position.
---@param monster GameId GameId<monster> to create.
---@return CcbResult result `value` is a CcbHordeEntityCreateResult; the returned token is valid.
function CcbHordesApi.spawn_entity(position, monster) end

---@param token HordeEntityToken Exact generation-bound entity token.
---@param destination TripointCoord Absolute map-square destination.
---@param intensity integer Tracking intensity from 0 through CcbHordeLimits.maximum_tracking_intensity.
---@return CcbResult result `value` is a CcbHordeAlertResult; the token remains valid after commit.
function CcbHordesApi.alert_entity(token, destination, intensity) end

---@param center TripointCoord Absolute map-square signal source; native behavior normalizes through absolute submap coordinates.
---@param signal_power integer Signal power from 0 through CcbHordeLimits.maximum_signal_power.
---@return CcbResult result `value` is a CcbHordeSignalResult.
function CcbHordesApi.broadcast_signal(center, signal_power) end

---@param token HordeEntityToken Exact generation-bound entity token.
---@return CcbResult result `value` is a CcbHordeEntityRemoveResult; the token is stale after commit.
function CcbHordesApi.remove_entity(token) end

---@param options CcbHordeLegacyGroupOptions
---@return CcbResult result `value` is a CcbHordeLegacyGroupCreateResult; the returned token is valid.
function CcbHordesApi.spawn_legacy_group(options) end

---@param token LegacyHordeToken Exact generation-bound legacy-group token.
---@param options CcbHordeLegacyGroupUpdateOptions
---@return CcbResult result `value` is a CcbHordeLegacyGroupUpdateResult; the token remains valid after commit.
function CcbHordesApi.update_legacy_group(token, options) end

---@param token LegacyHordeToken Exact generation-bound legacy-group token.
---@return CcbResult result `value` is a CcbHordeLegacyGroupRemoveResult; the token is stale after commit.
function CcbHordesApi.remove_legacy_group(token) end

---@class CcbPlatformServices
---@field lore CcbPlatformLoreApi
---@field native_events CcbPlatformNativeEventsApi
---@field snippets CcbPlatformSnippetsApi
---@field text CcbPlatformTextApi
---@field tileset CcbPlatformTilesetApi
---@field achievements CcbPlatformAchievementsApi
---@field activities CcbPlatformActivitiesApi
---@field addictions CcbAddictionsApi
---@field bionics CcbPlatformBionicsApi
---@field camps CcbCampsApi
---@field characters CcbCharactersApi
---@field constants CcbConstantsApi
---@field coords CcbCoordsApi
---@field crafting CcbCraftingApi
---@field creatures CcbCreaturesApi
---@field effects CcbEffectsApi
---@field enums CcbEnumsApi
---@field factions CcbFactionsApi
---@field followers CcbFollowersApi
---@field handles CcbHandlesApi Handles are bound to the exact Platform Mod runtime owner as well as its runtime/world generations.
---@field interaction CcbPlatformInteractionApi
---@field hordes CcbHordesApi
---@field inventory CcbPlatformInventoryApi
---@field items CcbItemsApi
---@field item_categories CcbItemCategoriesApi Runtime item-category spawn-rate service; distinct from content.ItemCategoryDefinition.
---@field martial_arts CcbPlatformMartialArtsApi
---@field messages CcbPlatformMessagesApi
---@field missions CcbMissionsApi
---@field morale CcbPlatformMoraleApi
---@field mapgen CcbMapgenApi
---@field map CcbMapApi Token-gated loaded map tile snapshots and edits.
---@field mutations CcbMutationsApi
---@field needs CcbNeedsApi
---@field npcs CcbNpcsApi
---@field overmap CcbOvermapApi
---@field proficiencies CcbProficienciesApi
---@field progression CcbPlatformProgressionApi
---@field random CcbPlatformRandomApi
---@field recipes CcbPlatformRecipesApi
---@field relocation CcbRelocationApi
---@field requirements CcbRequirementsApi
---@field registry CcbRegistryApi Read-only native definition registry.
---@field serde CcbSerdeApi
---@field skills CcbSkillsApi
---@field sound CcbPlatformSoundApi
---@field monsters CcbMonstersApi
---@field spawns CcbSpawnsApi
---@field spells CcbSpellsApi
---@field statistics CcbStatisticsApi
---@field targeting CcbTargetingApi
---@field time CcbTimeApi
---@field trade CcbTradeApi
---@field types CcbTypesApi
---@field units CcbUnitsApi
---@field variables CcbVariablesApi
---@field vehicles CcbVehiclesApi
---@field vitamins CcbVitaminsApi
---@field weather CcbWeatherApi
---@field wounds CcbPlatformWoundsApi
---@field world CcbWorldApi
---@field zones CcbZonesApi
---@field gameplay CcbPlatformGameplayApi
---@field equipment CcbEquipmentApi
end
local CcbPlatformServices = {}
---@param handle GameHandle
---@param job string Native NPC job. find_mount returns no_match when no mount is available and restores the NPC if it was performing a player activity.
---@return CcbResult
function CcbPlatformActivitiesApi.assign_npc_job(handle, job) end
---@param character_handle GameHandle
---@return any
function CcbPlatformActivitiesApi.clear_backlog(character_handle) end
---@param npc_handle GameHandle
---@return any
function CcbPlatformActivitiesApi.dismount(npc_handle) end
---@param character_handle GameHandle
---@param item_handle GameHandle
---@param quantity integer
---@param placement TripointCoord Required explicit relative map-square placement.
---@param force_ground? boolean
---@return CcbResult result `value` is a CcbItemActivityResult; the input handle is retired before scheduling.
function CcbPlatformActivitiesApi.drop_item(character_handle, item_handle, quantity, placement, force_ground) end
---@param npc_handle GameHandle
---@return any
function CcbPlatformActivitiesApi.drop_nonfavorite_items(npc_handle) end
---@param reason string
---@return any
function CcbPlatformActivitiesApi.offer_interruption(reason) end
---@param message string
---@return any
function CcbPlatformActivitiesApi.offer_portal_storm_interruption(message) end
---@param character_handle GameHandle
---@param item_handle GameHandle
---@param quantity integer
---@param autopickup? boolean
---@return CcbResult result `value` is a CcbItemActivityResult; the input handle is retired before scheduling.
function CcbPlatformActivitiesApi.pickup_item(character_handle, item_handle, quantity, autopickup) end
---@param character_handle GameHandle Exact avatar or NPC whose activity receives the selected batch.
---@param target TripointCoord Absolute map-square target passed to the native pickup selector.
---@param options? CcbPickupAtOptions
---@return CcbResult result `value` is a CcbPickupAtResult. Requires a write phase and active callback; the native picker presents map and vehicle items at the target, then schedules one pickup activity with the selected quantities. Options constrain the picker only; the activity receives the same default pick_info as native f_pickup_items. An empty or cancelled selection leaves the character activity unchanged.
function CcbPlatformActivitiesApi.pickup_at(character_handle, target, options) end
---@param character_handle GameHandle
---@param book_handle GameHandle
---@param duration TimeDuration
---@param ereader_handle? GameHandle
---@param continuous? boolean
---@param learner_handle? GameHandle
---@return any
function CcbPlatformActivitiesApi.read(character_handle, book_handle, duration, ereader_handle, continuous, learner_handle) end
---@param character_handle GameHandle
---@return any
function CcbPlatformActivitiesApi.resume(character_handle) end
---@param handle GameHandle Exact NPC.
---@return CcbResult result Always restores native mission/attitude and clears activity, backlog and destination. value.restored is true; legacy value.changed indicates a previously active job only.
function CcbPlatformActivitiesApi.revert_npc_job(handle) end
---@param character_handle GameHandle
---@param partner_handle GameHandle
---@param duration TimeDuration
---@return any
function CcbPlatformActivitiesApi.socialize(character_handle, partner_handle, duration) end
---@param teacher_handle GameHandle
---@param trainee_handles table
---@param subject_id GameId
---@param duration TimeDuration
---@return any
function CcbPlatformActivitiesApi.start_training(teacher_handle, trainee_handles, subject_id, duration) end
---@param character_handle GameHandle
---@return any
function CcbPlatformActivitiesApi.suspend(character_handle) end
---@param character_handle GameHandle
---@return any
function CcbPlatformActivitiesApi.target_practice(character_handle) end
---@param character_handle GameHandle
---@param npc_handle GameHandle
---@param duration TimeDuration
---@return any
function CcbPlatformActivitiesApi.wait_for_npc(character_handle, npc_handle, duration) end
---@param descriptor table
---@return any
function CcbMapgenApi.define(descriptor) end
---@return any
function CcbMapgenApi.limits() end
---@param descriptor table
---@return any
function CcbMapgenApi.register_palette(descriptor) end
---@param id string
---@return any
function CcbPlatformModQueries.load_order(id) end
---@param interval_turns integer
---@param handler_id string
---@param payload? table<string, boolean|integer|number|string|NullValue|TripointCoord|any[]> Persistent scalar or dense-array payload; live GameHandle values are rejected and never stored.
---@param payload_version? integer
---@param scope? 'character'|'world'
---@param actor? GameHandle Exact live Character, Item, Monster, or Vehicle handle; only the stable actor identity is persisted and the live handle is callback-transient.
---@param participants? table<string, GameHandle> Optional required participant handles keyed by unique role names; at most 4 participants. Role names must match ASCII `[A-Za-z_][A-Za-z0-9_]{0,31}`.
---@return integer task_id
function CcbPlatformTasks.every(interval_turns, handler_id, payload, payload_version, scope, actor, participants) end
---@param id integer
---@return CcbPlatformTaskSnapshot|nil
function CcbPlatformTasks.get(id) end
---@param handler_id? string
---@param scope? string
---@param requested_limit? integer
---@return CcbPlatformTaskPage
function CcbPlatformTasks.list(handler_id, scope, requested_limit) end
---@param handler_id string
---@param scope? string
---@return CcbPlatformTaskSnapshot|nil
function CcbPlatformTasks.next(handler_id, scope) end
---@param message string
---@return any
function CcbPlatformPresentation.notice_any_key(message) end
---@param message string
---@return any
function CcbPlatformPresentation.notice_large(message) end
---@param message string
---@return any
function CcbPlatformPresentation.notice_top(message) end

---@class CcbVehiclePartSnapshot
---@field handle? GameHandle Exact stable VehiclePart handle; absent for removed, fake, or unidentifiable parts.
---@field vehicle GameHandle Exact owning Vehicle handle.
---@field part_uid? integer Stable base-item UID; never a part-index lookup key.
---@field index integer Current diagnostic ordering only; never an identity.
---@field id GameId GameId<vehicle_part>
---@field location GameId GameId<vehicle_part_location>
---@field name string Detached bounded part name.
---@field mount table<string, integer> Stable mount coordinates for diagnostics.
---@field position TripointCoord Current absolute map-square position.
---@field variant string
---@field direction_degrees number Part-relative orientation, in degrees.
---@field hp integer
---@field durability integer
---@field damage_percent number
---@field broken boolean
---@field available boolean
---@field enabled boolean
---@field removed boolean
---@field fake boolean
---@field engine? table<string, any> Detached engine metadata including rated_shaft_power_watts, current rpm and optional typical_acceleration benchmark.
---@field transmission? VehiclePartTransmissionOptions Detached gearbox ratios and type.
---@field tire? VehiclePartTireOptions Detached tire data, plus overall_diameter_m.
---@field features table<string, boolean>
---@field ammo? table<string, any>

---@class CcbVehiclePartsPage
---@field items CcbVehiclePartSnapshot[] Dense bounded native-order snapshots.
---@field offset integer Requested diagnostic offset, not an identity cursor.
---@field limit integer Bounded page limit.
---@field total integer Current count of matching parts at query time.
---@field returned integer Number of returned parts.
---@field has_more boolean Whether another bounded page existed at query time.
---@field include_fake boolean
---@field include_removed boolean

---@class CcbVehicleSnapshot
---@field name string
---@field display_name string
---@field prototype GameId GameId<vehicle_prototype>
---@field position TripointCoord
---@field parts integer Current part count; part identity is exposed only by `vehicles.parts`.
---@field real_parts integer
---@field state table<string, any> Detached vehicle state.
---@field motion table<string, any> Detached motion state including gear/load, drive_layout, shaft_power_watts, wheel_power_watts and combined driveline_efficiency.
---@field lift table<string, any> Detached lift state.

---@class CcbVehicleSpawnOptions
---@field rotation_degrees? integer
---@field fuel_percent? integer
---@field status? integer
---@field merge_wrecks? boolean
---@field owner? GameId GameId<faction>

---@class CcbVehicleSpawnResult
---@field handle GameHandle New exact Vehicle handle.
---@field vehicle CcbVehicleSnapshot Detached vehicle snapshot.

---@class CcbVehiclePartMutationResult
---@field changed boolean
---@field before? CcbVehiclePartSnapshot
---@field after? CcbVehiclePartSnapshot
---@field vehicle GameHandle Exact owning Vehicle handle.
---@field part? GameHandle New/current exact VehiclePart handle when still live.
---@field part_stale boolean True when the operation removed/replaced the part.
---@field part_error? string Stable stale diagnostic when no part handle remains.

---@class CcbVehiclePartServiceResult
---@field status "cancelled"|"no_vehicle"|"no_value"|"no_output"|"payment_cancelled"|"invalidated"|"repairing"|"removing"|"installing" Immediate outcome of the service UI; a started activity has not yet completed.

---@class CcbVehiclesApi
do
local CcbVehiclesApi = {}

---@param options? CcbVehicleDefinitionQueryOptions
---@return CcbResult result `value` is a bounded page of detached prototype snapshots.
function CcbVehiclesApi.definitions(options) end
---@param id GameId GameId<vehicle_prototype>
---@return CcbResult result `value` is a detached prototype snapshot.
function CcbVehiclesApi.definition(id) end
---@param vehicle GameHandle Exact live Vehicle handle.
---@return CcbResult result `value` is a detached CcbVehicleSnapshot.
function CcbVehiclesApi.get(vehicle) end
---@param vehicle GameHandle Exact live Vehicle handle.
---@param options? CcbVehiclePartPageOptions `offset`/`limit` page diagnostics; returned part handles are stable and exact.
---@return CcbResult result `value` is a CcbVehiclePartsPage.
function CcbVehiclesApi.parts(vehicle, options) end
---@param vehicle GameHandle Exact live Vehicle handle.
---@return CcbResult result `value` is a bounded detached fuel page.
function CcbVehiclesApi.fuels(vehicle) end
---@param vehicle GameHandle Exact live Vehicle handle.
---@param name string Bounded vehicle name.
---@return CcbResult
function CcbVehiclesApi.rename(vehicle, name) end
---@param vehicle GameHandle Exact live Vehicle handle.
---@param velocity integer
---@return CcbResult
function CcbVehiclesApi.set_cruise_velocity(vehicle, velocity) end
---@param vehicle GameHandle Exact live Vehicle handle.
---@param options? CcbVehicleStopOptions
---@return CcbResult
function CcbVehiclesApi.stop(vehicle, options) end
---@param vehicle GameHandle Exact live Vehicle handle.
---@param enabled boolean
---@return CcbResult
function CcbVehiclesApi.set_tracking(vehicle, enabled) end
---@param vehicle GameHandle Exact live Vehicle handle.
---@param part GameHandle Exact stable VehiclePart handle returned by `vehicles.parts` and owned by `vehicle`.
---@param enabled boolean
---@return CcbResult result `value` is a CcbVehiclePartMutationResult; stale/replaced parts return no writable handle.
function CcbVehiclesApi.set_part_enabled(vehicle, part, enabled) end
---@param id GameId GameId<vehicle_prototype>
---@param post_cataclysm? boolean
---@return integer
function CcbVehiclesApi.prototype_value(id, post_cataclysm) end
---@param vehicle GameHandle Exact live Vehicle handle.
---@param options? CcbVehicleValueOptions
---@return CcbResult
function CcbVehiclesApi.value(vehicle, options) end
---@param vehicle GameHandle Exact live Vehicle handle.
---@return CcbResult
function CcbVehiclesApi.is_player_controlling(vehicle) end
---@param vehicle GameHandle Exact live Vehicle handle.
---@param flag string
---@param enabled? boolean
---@return CcbResult
function CcbVehiclesApi.has_part_flag(vehicle, flag, enabled) end
---@param prototype GameId GameId<vehicle_prototype>
---@param position TripointCoord Explicit absolute map-square spawn position.
---@param options? CcbVehicleSpawnOptions
---@return CcbResult result `value` is a CcbVehicleSpawnResult.
function CcbVehiclesApi.spawn(prototype, position, options) end
---@param vehicle GameHandle Exact live Vehicle handle.
---@return CcbResult result `value.handle_stale` is always true after destruction.
function CcbVehiclesApi.destroy(vehicle) end
---@param vehicle GameHandle Exact live Vehicle handle.
---@param owner GameId GameId<faction>
---@return CcbResult
function CcbVehiclesApi.set_owner(vehicle, owner) end
---@param vehicle GameHandle Exact live Vehicle handle.
---@param mechanic GameHandle Exact live NPC/Character mechanic handle.
---@param repair_multiplier? number
---@return CcbResult
function CcbVehiclesApi.quote_full_repair(vehicle, mechanic, repair_multiplier) end
---@param vehicle GameHandle Exact live Vehicle handle.
---@param mechanic GameHandle Exact live NPC/Character mechanic handle.
---@param repair_multiplier? number
---@return CcbResult
function CcbVehiclesApi.start_full_repair(vehicle, mechanic, repair_multiplier) end
--- Open the native vehicle-service UI for any Mod's chosen vehicle and mechanic; requires a writable runtime phase.
--- The vehicle must belong to the current player and must not be under the player's control.
--- Offers single-part repair, removal, installation, and rectangular batch installation of one part type.
--- The BATCH_INSTALL action selects an inclusive rectangle of at most 4096 mount positions.
--- When some positions and parts remain available, incompatible positions and shortages each require a choice
--- to cancel or install partially. Joint installation constraints can still reject the resulting order.
--- Accepted partial orders charge and reserve parts only for actual installations, with time based on that count.
--- Returns after cancellation or activity assignment. UI cancellation returns ok=true with status="cancelled";
--- payment cancellation uses "payment_cancelled". Handle failures return ok=false; invalid multipliers raise an error.
--- Uses the supplied mechanic's stock, trading prices, and credit ledger. Removal requires a loaded f_counter
--- near the mechanic in their faction's VEHICLE_SERVICE_OUTPUT zone. No Mod identity or NPC template is required.
---@param vehicle GameHandle Exact live Vehicle handle.
---@param mechanic GameHandle Exact live NPC/Character mechanic handle resolving to an NPC.
---@param repair_multiplier? number Finite value in (0, 1000]; defaults to 1.
---@param install_multiplier? number Finite value in (0, 1000]; defaults to 1.
---@return CcbResult result `value` is a CcbVehiclePartServiceResult.
function CcbVehiclesApi.open_part_service(vehicle, mechanic, repair_multiplier, install_multiplier) end

---@class CcbVehiclesLoadedOptions
---@field center? TripointCoord Absolute map-square center; defaults to the avatar position.
---@field radius? integer Non-negative Chebyshev distance radius around center.
---@field z_min? integer Inclusive minimum z-level.
---@field z_max? integer Inclusive maximum z-level.

---@class CcbVehicleTeleportOptions
---@field force? boolean Skip collision checks when teleporting.

---List loaded vehicles matching optional spatial filters.
---@param options? CcbVehiclesLoadedOptions
---@return CcbResult
function CcbVehiclesApi.loaded(options) end

---Teleport a loaded live vehicle to an absolute map-square destination.
---@param vehicle GameHandle Exact live Vehicle handle.
---@param destination TripointCoord Absolute map-square destination.
---@param options? CcbVehicleTeleportOptions
---@return CcbResult
function CcbVehiclesApi.teleport(vehicle, destination, options) end

---@class MissionToken
---@field uid integer Native mission instance id; not sufficient to resume after replacement.
---@field identity_generation integer Native mission-instance generation.
---@field runtime_generation integer Lua runtime generation bound to this token.
---@field world_generation integer World generation bound to this token.
---@field is_valid fun(self: MissionToken): boolean False after mission replacement, runtime replacement, or world reload.

---@class CcbMissionSnapshot
---@field token MissionToken Exact mission-instance token.
---@field uid integer Display-only native mission uid.
---@field id GameId GameId<mission> definition id.
---@field name string
---@field description string
---@field status 'reserved'|'active'|'success'|'failure'
---@field assigned boolean
---@field in_progress boolean
---@field failed boolean
---@field selected boolean True only relative to the explicit owner supplied to the query.
---@field has_deadline boolean
---@field deadline? TimePoint
---@field has_target boolean
---@field target? TripointCoord
---@field follow_up? GameId GameId<mission>
---@field value integer
---@field item? GameId GameId<item>
---@field npc_id? integer
---@field assigned_player_id? integer
---@field likely_rewards table
---@field has_generic_rewards boolean

---@class CcbMissionPage
---@field items CcbMissionSnapshot[] Missions assigned to the explicit owner.
---@field total integer
---@field offset integer
---@field limit integer
---@field returned integer
---@field has_more boolean
---@field owner GameHandle Exact avatar owner used for the query.
---@field status 'all'|'reserved'|'active'|'success'|'failure'

---@class CcbMissionActivePage
---@field items CcbMissionSnapshot[] Active missions in the owner's native active-vector order.
---@field total integer Total active missions for this owner before pagination.
---@field offset integer Starting native-vector index, bounded to 1000000.
---@field limit integer Page size, bounded to 256.
---@field returned integer Number of snapshots in this page.
---@field has_more boolean Whether a later native-vector page exists; callers must continue while true to inspect every mission.
---@field owner GameHandle Exact Character owner used for the query.

---@class CcbMissionMutation
---@field before? CcbMissionSnapshot
---@field after? CcbMissionSnapshot
---@field cancelled? CcbMissionSnapshot
---@field abandoned? CcbMissionSnapshot
---@field removed? boolean
---@field cleared? boolean
---@field changed? boolean
---@field step? integer
---@field forced? boolean

---@class CcbMissionsApi
local CcbMissionsApi = {}

---@param options? CcbMissionQueryOptions `offset`, `limit`, and `status`; definitions are detached and bounded.
---@return table
function CcbMissionsApi.definitions(options) end
---@param id GameId GameId<mission>
---@return table Detached mission definition.
function CcbMissionsApi.definition(id) end
---@param owner GameHandle Exact avatar owner; no ambient avatar is selected.
---@param options? CcbMissionQueryOptions `offset`, `limit`, and `status`.
---@return CcbMissionPage
function CcbMissionsApi.list(owner, options) end
---@param owner GameHandle Exact live Character owner; results preserve native active-vector order.
---@param options? CcbMissionActiveOptions `offset` and `limit`; continue through `has_more` to inspect every instance.
---@return CcbMissionActivePage
function CcbMissionsApi.active(owner, options) end
---@param token MissionToken Exact mission-instance token.
---@return CcbResult result `value` is a CcbMissionSnapshot.
function CcbMissionsApi.get(token) end
---@param owner GameHandle Exact avatar owner; no ambient current mission is selected.
---@return CcbResult result `value` is the owner's selected mission snapshot.
function CcbMissionsApi.selected(owner) end
---@param owner GameHandle Exact live Avatar or NPC owner.
---@param id GameId GameId<mission>
---@return CcbResult result `value` is boolean.
function CcbMissionsApi.has_active(owner, id) end
---@param origin GameEnum GameEnum<MissionOrigin>
---@param position TripointCoord Absolute overmap-terrain position.
---@return CcbResult result `value` is GameId<mission>.
function CcbMissionsApi.random_definition(origin, position) end
---@param id GameId GameId<mission>
---@param npc_id? integer Mission giver id, or nil when there is no giver.
---@return CcbResult result `value` is a reserved CcbMissionSnapshot.
function CcbMissionsApi.reserve(id, npc_id) end
---@param origin GameEnum GameEnum<MissionOrigin>
---@param position TripointCoord Absolute overmap-terrain position.
---@param npc_id? integer Mission giver id, or nil when there is no giver.
---@return CcbResult result `value` is a reserved CcbMissionSnapshot.
function CcbMissionsApi.reserve_random(origin, position, npc_id) end
---@param owner GameHandle Exact live Avatar or NPC owner.
---@param token MissionToken Exact mission-instance token.
---@return CcbResult result `value` is a CcbMissionSnapshot.
function CcbMissionsApi.assign(owner, token) end
---@param token MissionToken Exact mission-instance token.
---@param deadline? TimePoint
---@return CcbResult result `value` is a CcbMissionMutation.
function CcbMissionsApi.set_deadline(token, deadline) end
---@param owner GameHandle Exact Character holding the active mission.
---@param token MissionToken Exact mission-instance token.
---@param position TripointCoord Absolute overmap-terrain target.
---@return CcbResult result `value` is the assigned target position.
function CcbMissionsApi.set_target(owner, token, position) end
---@param owner GameHandle Exact avatar owner.
---@param token MissionToken Exact mission-instance token.
---@return CcbResult result `value` is a CcbMissionSnapshot.
function CcbMissionsApi.select(owner, token) end
---@param owner GameHandle Exact avatar owner.
---@param token MissionToken Exact mission-instance token.
---@param npc_id? integer Explicit mission-giver id used by the native goal check.
---@return CcbResult result `value` is boolean.
function CcbMissionsApi.is_complete(owner, token, npc_id) end
---@param owner GameHandle Exact avatar owner.
---@param token MissionToken Exact mission-instance token.
---@param step integer Bounded native step.
---@return CcbResult result `value` is a CcbMissionMutation.
function CcbMissionsApi.step_complete(owner, token, step) end
---@param owner GameHandle Exact avatar owner.
---@param token MissionToken Exact mission-instance token.
---@return CcbResult result `value` is a CcbMissionMutation.
function CcbMissionsApi.fail(owner, token) end
---@param owner GameHandle Exact avatar owner.
---@param token MissionToken Exact mission-instance token.
---@param force? boolean Explicit completion override.
---@return CcbResult result `value` is a CcbMissionMutation.
function CcbMissionsApi.complete(owner, token, force) end
---@param owner GameHandle Exact live Character owner.
---@param token MissionToken Exact active mission instance.
---@return CcbResult result `value` is a CcbMissionMutation; wraps up without querying goal completion, like native finish_mission success.
function CcbMissionsApi.finish(owner, token) end
---@param token MissionToken Exact unassigned mission-instance token.
---@return CcbResult result `value` is a CcbMissionMutation.
function CcbMissionsApi.cancel(token) end
---@param owner GameHandle Exact avatar owner.
---@param token MissionToken Exact mission-instance token.
---@return CcbResult result `value` is a CcbMissionMutation.
function CcbMissionsApi.abandon(owner, token) end

---@class CcbFactionReputation
---@field likes integer
---@field respects integer
---@field trusts integer
---@field ranking string
---@field respect string

---@class CcbFactionResources
---@field size integer
---@field power integer
---@field wealth integer
---@field food_kcal integer
---@field wealth_description string
---@field combat_ability string

---@class CcbFactionPolicy
---@field consumes_food boolean
---@field lone_wolf boolean
---@field limited_area_claim boolean
---@field stealing 'ask'|'always'|'never'

---@class CcbFactionSnapshot
---@field id GameId GameId<faction>
---@field name string
---@field description string
---@field summary string
---@field known_by_player boolean
---@field reputation CcbFactionReputation
---@field resources CcbFactionResources
---@field policy CcbFactionPolicy
---@field currency? GameId GameId<item>
---@field monster_faction? GameId GameId<monster_faction>
---@field members integer
---@field relationship_targets integer

---@class CcbFactionPage
---@field items CcbFactionSnapshot[]
---@field offset integer
---@field limit integer
---@field total integer
---@field returned integer
---@field has_more boolean

---@class CcbNeedsApi
end
local CcbNeedsApi = {}

---@param character GameHandle Exact live Character.
---@return CcbResult result value is the detached native needs snapshot, including thirst, stamina/stamina_max, oxygen/oxygen_max and stored_kcal.
function CcbNeedsApi.get(character) end

---@class CcbNeedsSetOptions
---@field hunger? integer Native signed-int hunger request.
---@field thirst? integer Native signed-int thirst request.
---@field sleepiness? integer Native signed-int sleepiness request.
---@field sleep_deprivation? integer Native signed-int sleep-deprivation request.
---@field stamina? integer Native signed-int stamina request.
---@field focus? integer Effective focus request within -1000000..1000000; preserves the current fractional focus pool.
---@field radiation? integer Native signed-int radiation request.
---@field painkiller? integer Native signed-int painkiller request.
---@field oxygen? integer Native signed-int oxygen request; clamped to zero through the Character's current maximum.
---@field stimulant? integer Native signed-int stimulant request.

---Assign the supplied fields through their native setters. At least one field is required; native clamps still apply.
---@param character GameHandle Exact live Character.
---@param values CcbNeedsSetOptions
---@return CcbResult result value contains before and after needs snapshots.
function CcbNeedsApi.set(character, values) end

---Adjust one Character's vitamin level through native clamping and daily tracking.
---@param character GameHandle Exact live Character handle.
---@param id GameId GameId<vitamin>.
---@param delta integer
---@return CcbResult result `value` contains before and after vitamin levels.
function CcbNeedsApi.modify_vitamin(character, id, delta) end

---@param character GameHandle Exact live Character handle.
---@param id GameId GameId<vitamin>.
---@return CcbResult result `value` is the current vitamin amount.
function CcbNeedsApi.get_vitamin(character, id) end

---@param character GameHandle Exact live Character handle.
---@param id GameId GameId<vitamin>.
---@param amount integer Requested vitamin level before native clamping.
---@return CcbResult result `value` contains before and after vitamin levels.
function CcbNeedsApi.set_vitamin(character, id, amount) end

---Adjust raw pain through the native setter, ignoring pain resistance.
---@param character GameHandle Exact live Character handle.
---@param delta integer Signed change to raw pain.
---@return CcbResult result `value` is the updated raw pain.
function CcbNeedsApi.modify_raw_pain(character, delta) end

---@class CcbHealthDeltas
---@field lifestyle? integer Native lifestyle delta within -200..200.
---@field daily_health? integer Daily health delta within -200..200; requires daily_health_cap.
---@field daily_health_cap? integer Native daily health cap within -200..200; requires daily_health.
---@field health_tally? integer Native health tally delta within -1000000..1000000.

---Apply the supplied health adjustments through native Character setters.
---@param character GameHandle Exact live Character handle.
---@param deltas CcbHealthDeltas At least one adjustment must be supplied.
---@return CcbResult result `value` contains before and after health snapshots.
function CcbNeedsApi.modify_health(character, deltas) end

---Adjust stored calories through native calorie accounting.
---@param character GameHandle Exact live Character handle.
---@param delta integer Signed kilocalorie change whose multiplication by 1000 fits the native signed-int calorie unit.
---@param ignore_weariness? boolean Skip the weariness adjustment when true.
---@return CcbResult result `value` contains before and after needs snapshots and the applied delta.
function CcbNeedsApi.modify_calories(character, delta, ignore_weariness) end

---@param character GameHandle Exact live Character.
---@param capacity_fraction number Target fraction of native stomach capacity.
---@param calories_per_ml number Kilocalories added per additional milliliter.
---@return CcbResult result value is the added volume in milliliters, or zero when already full enough.
function CcbNeedsApi.fill_stomach(character, capacity_fraction, calories_per_ml) end

---@param character GameHandle Exact live Character.
---@return CcbResult
function CcbNeedsApi.vomit(character) end

---@param character GameHandle Exact live Character.
---@param duration TimeDuration Native requested sleep duration.
---@return CcbResult
function CcbNeedsApi.fall_asleep(character, duration) end

---@class CcbFactionsApi
do
local CcbFactionsApi = {}

---@param options? CcbFactionQueryOptions `offset`, `limit`, and bounded text `query`.
---@return CcbResult result `value` is a CcbFactionPage.
function CcbFactionsApi.list(options) end
---@param id GameId GameId<faction>
---@return CcbResult result `value` is a CcbFactionSnapshot.
function CcbFactionsApi.get(id) end
---@param character GameHandle Exact live Character handle; no global player fallback.
---@return CcbResult result `value` is the Character's faction snapshot.
function CcbFactionsApi.for_character(character) end
---@param id GameId GameId<faction>
---@param options? CcbFactionQueryOptions Bounded `offset` and `limit`.
---@return CcbResult result `value` is a bounded member page.
function CcbFactionsApi.members(id, options) end
---@param id GameId GameId<faction>
---@param options? CcbFactionQueryOptions Bounded `offset` and `limit`.
---@return CcbResult result `value` is a bounded relationship page.
function CcbFactionsApi.relationships(id, options) end
---@param id GameId GameId<faction>
---@param target GameId GameId<faction>
---@return CcbResult result `value` is the typed relationship snapshot.
function CcbFactionsApi.relationship(id, target) end
---@param id GameId GameId<faction>
---@param options? CcbFactionQueryOptions Bounded `offset` and `limit`.
---@return CcbResult result `value` contains food and vitamin snapshots.
function CcbFactionsApi.food(id, options) end
---@param id GameId GameId<faction>
---@param name string Non-empty bounded faction name.
---@return CcbResult result
function CcbFactionsApi.rename(id, name) end
---@param id GameId GameId<faction>
---@param known boolean
---@return CcbResult result
function CcbFactionsApi.set_known(id, known) end
---@param id GameId GameId<faction>
---@param deltas table<string, integer> Typed `likes`, `respects`, and/or `trusts` deltas.
---@return CcbResult result
function CcbFactionsApi.modify_reputation(id, deltas) end
---Sets the supplied reputation fields to absolute values and preserves omitted fields.
---@param id GameId GameId<faction>
---@param values table<string, integer> Typed `likes`, `respects`, and/or `trusts` values.
---@return CcbResult result
function CcbFactionsApi.set_reputation(id, values) end
---@param id GameId GameId<faction>
---@param deltas table<string, integer> Typed `size`, `power`, and/or `wealth` deltas.
---@return CcbResult result
function CcbFactionsApi.modify_resources(id, deltas) end
---@param id GameId GameId<faction>
---@param kcal integer Bounded food delta.
---@return CcbResult result
function CcbFactionsApi.modify_food(id, kcal) end
---@param id GameId GameId<faction>
---@param options CcbFactionPolicyOptions Typed `consumes_food` and/or `stealing` values.
---@return CcbResult result
function CcbFactionsApi.set_policy(id, options) end
---@param id GameId GameId<faction>
---@param target GameId GameId<faction>
---@param options CcbFactionRelationshipOptions Typed relationship flags.
---@return CcbResult result
function CcbFactionsApi.set_relationship(id, target, options) end

---@class CcbItemPageContinuation
---@field continuation_id integer Opaque single-use cursor id; do not construct or reuse after consumption.
---@field holder CcbItemHolder Root holder bound to this cursor.
---@field page_size integer Bound page size.
---@field max_depth integer Bound nested-container depth.
---@field recursive boolean Whether nested contents are traversed.
---@field same_runtime_world_holder boolean True; runtime, world, holder, options, and holder mutation must remain unchanged.
---@field reason 'page'|'node_budget'

---@class CcbItemHolder
---@field kind 'character'|'map_tile'|'container_pocket'|'vehicle_cargo' Typed native holder kind; no item_location or string path is accepted.
---@field character? GameHandle Exact Character owner when kind is character.
---@field slot? 'inventory'|'worn'|'wielded' Explicit Character position when kind is character.
---@field tile? MapTileToken Exact token when kind is map_tile; bare/local/OMT coordinates are rejected.
---@field container? GameHandle Exact container Item handle when kind is container_pocket.
---@field pocket_index? integer Zero-based native pocket index when kind is container_pocket.
---@field vehicle? GameHandle Exact Vehicle handle when kind is vehicle_cargo.
---@field part? GameHandle Exact stable VehiclePart handle owned by `vehicle`; no part-index lookup is accepted.

---@class CcbItemPageEntry
---@field handle GameHandle Exact generation-safe Item handle.
---@field snapshot table<string, any> Detached bounded Item snapshot; no borrowed pointer.
---@field holder CcbItemHolder Exact holder of this Item at query time.
---@field depth integer Zero for a direct holder item.
---@field uid integer Display-only UID; never used to resume a cursor.
---@field parent_uid? integer Display-only immediate parent UID.

---@class CcbItemPageResult
---@field items CcbItemPageEntry[] Dense bounded page.
---@field holder CcbItemHolder Explicit query root holder.
---@field page_size integer Requested bounded page size.
---@field returned integer Number of entries in this page.
---@field complete boolean True only when traversal reached its natural end under the query bounds.
---@field truncated boolean True when a page, node budget, max depth, cycle, repetition, or invalid pocket stopped traversal.
---@field stop_reason 'empty'|'complete'|'page'|'node_budget'|'max_depth'|'cycle'|'repeated_item'|'invalid_pocket'|'stale_cursor'
---@field max_depth integer Explicit maximum nested depth.
---@field recursive boolean Whether nested contents were traversed.
---@field continuation? CcbItemPageContinuation Single-use continuation when traversal can safely resume.
---@field next? CcbItemPageContinuation Alias of continuation for callers that use next cursors.

---@class CcbItemUpdateOptions
---@field charges? integer
---@field damage? integer
---@field degradation? integer
---@field burnt? integer
---@field favorite? boolean
---@field active? boolean
---@field browsed? boolean
---@field relative_rot? number
---@field rot? TimeDuration

---@class CcbItemTransformOptions
---@field carrier? GameHandle Exact Character handle; if present the item must be owned by it.
---@field active? boolean
---@field browsed? boolean

---@class CcbItemTransformResult
---@field before table<string, any> Detached state before conversion.
---@field after table<string, any> Detached state after conversion.
---@field changed boolean
---@field old_handle_stale boolean Always true; the input handle is retired.
---@field handle GameHandle New generation-safe handle for the replacement identity.

---@class CcbItemActivationOptions
---@field target TripointCoord Required explicit absolute map-square target; no current-tile fallback.

---@class CcbItemActivationResult
---@field accepted boolean
---@field destroyed boolean
---@field stale boolean True when the input handle no longer resolves.
---@field method string
---@field item? table<string, any> Detached item snapshot when still live.
---@field handle? GameHandle Replacement/current handle when still live.

---@class CcbItemActivityResult
---@field quantity integer
---@field item_uid integer Display-only UID; never used to resolve a handle.
---@field input_handle_retired boolean The scheduled operation retires the input handle before it runs.
---@field activity table<string, any> Detached activity snapshot.

---@class CcbPickupAtOptions
---@field extra_moves_per_item? integer Native pickup extra-moves integer; negative values are passed through.
---@field max_volume_ml? number Truncated toward zero to the native integer milliliter volume; values outside the native int range are rejected, and negative values are passed through.
---@field max_mass_g? number Converted to integer milligrams by truncation toward zero; values outside native mass range are rejected, and negative values are passed through. This is the manual API's numeric limit, not a claim that legacy EOC max_mass migrates equivalently.

---@class CcbPickupAtResult
---@field scheduled boolean True when the native picker returned at least one selection and the character received one pickup activity.
---@field selected_count integer Number of selected drop locations returned by the native picker.
---@field activity table<string, any> Detached activity snapshot after selection; unchanged when scheduled is false.

---@class CcbItemTransferResult
---@field accepted boolean True only after destination insertion and exact source removal/charge mutation commit.
---@field changed boolean
---@field quantity integer Exact transferred quantity or charge count.
---@field source_handle_stale boolean True for a full transfer; partial charge transfers retain the source handle.
---@field old_handle_stale boolean Alias for source_handle_stale; the source handle is never silently re-resolved.
---@field handle GameHandle Exact generation-safe handle for the destination identity.
---@field source_holder CcbItemHolder Holder proven before the transfer.
---@field holder CcbItemHolder Current typed destination holder.
---@field item table<string, any> Detached bounded snapshot of the destination item.

---@class CcbItemFaultOptions
---@field force? boolean
---@field message? boolean
---@field holder? GameHandle Exact Character handle owning the item; never inferred.

-- Runtime item-category rate mutations are intentionally separate from the
-- content.ItemCategoryDefinition constructor and its definition-time field.
---@class CcbItemCategorySpawnRateOptions
---@field id GameId GameId<item_category> Existing native item category.
---@field spawn_rate number Finite multiplier in the inclusive range 0..1000000.

---@class CcbItemCategorySpawnRateResult
---@field id GameId GameId<item_category> Category whose runtime rate was changed.
---@field before number Runtime spawn rate before the commit.
---@field after number Runtime spawn rate after the commit.
---@field changed boolean Whether the runtime spawn rate changed.

---@class CcbItemCategorySpawnRateBatchResult
---@field items CcbItemCategorySpawnRateResult[] Results in submitted order.
---@field count integer Number of committed unique category updates.

---@class CcbItemCategoriesApi
local CcbItemCategoriesApi = {}

---@param id GameId GameId<item_category> Existing native item category.
---@return CcbResult result `value` is the current runtime spawn-rate number.
function CcbItemCategoriesApi.spawn_rate(id) end

---@param id GameId GameId<item_category> Existing native item category.
---@param rate number Finite multiplier in the inclusive range 0..1000000.
---@return CcbResult result `value` is a CcbItemCategorySpawnRateResult.
function CcbItemCategoriesApi.set_spawn_rate(id, rate) end

---@param updates CcbItemCategorySpawnRateOptions[] Dense one-based array of at most 256 unique category updates; all entries are validated before the commit.
---@return CcbResult result `value` is a CcbItemCategorySpawnRateBatchResult.
function CcbItemCategoriesApi.set_spawn_rates(updates) end

---@class CcbColorGradingMask
---@field color? string|integer[] Opaque hex/named RGB color or dense three-channel RGB array (0..255); random selectors and console color names are rejected. Reads return hex.
---@field intensity? number Finite 0..1 blend with the vehicle-paint recoloring result; defaults to 1.
---@field opacity? number Finite 0..1 multiplier of the source sprite alpha; defaults to 1.

---@class CcbItemsApi
local CcbItemsApi = {}

---@param item_handle GameHandle Exact live source Item handle; no same-id lookup.
---@param source_holder CcbItemHolder Exact current holder descriptor for the source.
---@param destination_holder CcbItemHolder Explicit destination holder descriptor.
---@param quantity? integer Whole item count or bounded charge count; defaults to the complete source item. Partial transfer of a container stack with contents returns unsupported_transfer.
---@return CcbResult result `value` is a CcbItemTransferResult; destination rejection leaves the source unchanged.
function CcbItemsApi.transfer(item_handle, source_holder, destination_holder, quantity) end
---@param holder CcbItemHolder Explicit Character, map-tile, container-pocket, or vehicle-cargo root.
---@param options? table<string, integer|boolean> `page_size` defaults to 64 (max 256); `max_depth` defaults to 8 (max 64); `recursive` defaults to true.
---@param continuation? CcbItemPageContinuation Single-use cursor returned by the prior page; holder/options must match exactly.
---@return CcbResult result `value` is a CcbItemPageResult; no total is claimed unless `complete` is true.
function CcbItemsApi.page(holder, options, continuation) end

---Capture all top-level loaded map items in native map::points_in_radius and map-stack order.
---Search is a same-z square clipped to the active map; the minimum exclusion uses native game distance.
---Nested contents are part of their container item, not separate returned handles. No snapshot or page limit applies.
---@param center TripointCoord Explicit absolute map-square search center.
---@param minimum integer Non-negative native signed-int minimum game distance.
---@param maximum integer Non-negative native signed-int square radius.
---@return CcbResult result value is a dense GameHandle array captured before caller mutations.
function CcbItemsApi.on_map(center, minimum, maximum) end
---@param handle GameHandle Exact live item handle.
---@param relation_limit? integer
---@return CcbResult result `value` is a detached bounded item snapshot, including optional effective `color_grading_mask` (CcbColorGradingMask).
function CcbItemsApi.snapshot(handle, relation_limit) end
---@param handle GameHandle Exact live item handle.
---@return CcbResult result `value` is the effective CcbColorGradingMask or nil.
function CcbItemsApi.get_color_grading_mask(handle) end
---@param handle GameHandle Exact live item handle.
---@param mask? CcbColorGradingMask Nil restores the type default; an empty table installs an identity override.
---@return CcbResult result `value` is the effective CcbColorGradingMask or nil after the saved instance update.
function CcbItemsApi.set_color_grading_mask(handle, mask) end
---@param id GameId GameId<item>
---@return integer
function CcbItemsApi.food_fun(id) end
---@param group GameId GameId<item_group>
---@param options? {order?: "id"|"native"} Default ID sorting; native preserves current item-group enumeration order.
---@return table
function CcbItemsApi.possible_from_group(group, options) end
---@param handle GameHandle Exact live item handle.
---@param updates CcbItemUpdateOptions
---@return CcbResult
function CcbItemsApi.update(handle, updates) end

---Change battery ammunition on an exact item, clamped between zero and its native battery capacity.
---@param handle GameHandle Exact live item.
---@param delta integer Signed native integer change.
---@return CcbResult result value contains before and after charge counts.
function CcbItemsApi.modify_battery_charges(handle, delta) end
---@param handle GameHandle Exact live item handle.
---@param damage_type? GameId GameId<damage_type>
---@return CcbResult
function CcbItemsApi.melee_damage(handle, damage_type) end
---@param handle GameHandle Exact live item handle.
---@param damage_type? GameId GameId<damage_type>
---@param with_ammo? boolean
---@return CcbResult
function CcbItemsApi.gun_damage(handle, damage_type, with_ammo) end
---@param handle GameHandle Exact live item handle.
---@param quality GameId GameId<quality>
---@param strict? boolean
---@return CcbResult
function CcbItemsApi.quality(handle, quality, strict) end
---@param handle GameHandle Exact live item handle.
---@param target GameId GameId<item>
---@param options? CcbItemTransformOptions
---@return CcbResult result `value` is a CcbItemTransformResult; the old handle is always retired.
function CcbItemsApi.transform(handle, target, options) end
---@param handle GameHandle Exact live item handle.
---@param key string
---@return CcbResult
function CcbItemsApi.get_var(handle, key) end
---@param handle GameHandle Exact live item handle.
---@param key string
---@param value string|number|TripointCoord
---@return CcbResult
function CcbItemsApi.set_var(handle, key, value) end
---@param handle GameHandle Exact live item handle.
---@param key string
---@return CcbResult
function CcbItemsApi.erase_var(handle, key) end
---@param handle GameHandle Exact live item handle.
---@param flag GameId GameId<json_flag>
---@return CcbResult
function CcbItemsApi.has_flag(handle, flag) end
---@param item_handle GameHandle Exact live item talker handle; may be outside the Character's inventory.
---@param character GameHandle Exact live alpha Character; queried as the carrier for native has_ammo semantics.
---@return CcbResult boolean matching the native has_ammo condition.
function CcbItemsApi.has_ammo(item_handle, character) end
---@param item_handle GameHandle Exact live item handle.
---@param character GameHandle Exact live Character holder; no avatar fallback.
---@param method? string
---@param quantity? integer
---@return CcbResult
function CcbItemsApi.ammo_sufficient(item_handle, character, method, quantity) end
---@param handle GameHandle Exact live item handle.
---@param flag GameId GameId<json_flag>
---@param enabled boolean
---@return CcbResult
function CcbItemsApi.set_flag(handle, flag, enabled) end
---@param item_handle GameHandle Exact live item handle.
---@param character_handle GameHandle Exact live Character holder.
---@param method string
---@param options CcbItemActivationOptions Required explicit target; no current-tile fallback.
---@return CcbResult result `value` is a CcbItemActivationResult.
function CcbItemsApi.activate(item_handle, character_handle, method, options) end
---@param handle GameHandle Exact live item handle.
---@param fault GameId GameId<fault>
---@param options? CcbItemFaultOptions
---@return CcbResult
function CcbItemsApi.set_fault(handle, fault, options) end
---@param handle GameHandle Exact live item handle.
---@param fault_type string
---@param options? CcbItemFaultOptions
---@return CcbResult
function CcbItemsApi.set_random_fault(handle, fault_type, options) end
---@param handle GameHandle Exact live item handle.
---@param technique GameId GameId<martial_art_technique>
---@return CcbResult
function CcbItemsApi.has_technique(handle, technique) end
---@param handle GameHandle Exact live item handle.
---@param technique GameId GameId<martial_art_technique>
---@param enabled boolean
---@return CcbResult
function CcbItemsApi.set_technique(handle, technique, enabled) end
---@param item_handle GameHandle Exact live item handle.
---@param owner GameHandle Exact Character owner.
---@param remember_previous? boolean
---@return CcbResult
function CcbItemsApi.set_owner(item_handle, owner, remember_previous) end
---@param item_handle GameHandle Exact live item handle.
---@param remember_previous? boolean
---@return CcbResult
function CcbItemsApi.clear_owner(item_handle, remember_previous) end
---@param item_handle GameHandle Exact live item handle.
---@return CcbResult
function CcbItemsApi.clear_old_owner(item_handle) end

---@class CcbInventoryApi
local CcbInventoryApi = {}

---@class CcbInventoryConsumeSumEntry
---@field item GameId GameId<item> Static item type ID. Unknown IDs are accepted and match no items, as in native itype_id lookup.
---@field amount number Finite positive value no greater than 1000000000.

---@class CcbInventoryConsumeDialogueSumValue
---@field coverage number Shared native weighted coverage; it may exceed 1 after the final row.
---@field fulfilled boolean Whether shared coverage reached at least 1.
---@field changed boolean Whether any item or charge stack changed.
---@field removed_items integer Number of whole item locations removed.
---@field modified_charge_stacks integer Number of charge stacks partially modified.

---@alias CcbInventoryDialogueParticipant 'alpha'|'beta'

---@class CcbInventoryWeaponState
---@field armed boolean True when the Character has a wielded item selected for attacks.
---@field can_stow boolean Native stow result, including weapon-bionic deactivation and current storage capacity.
---@field can_drop boolean Whether the armed Character's wielded item can be dropped.
---The native NO_UNWIELD flag prevents dropping; an unarmed Character returns false.
---@field id? GameId Wielded item type id, when an item is wielded.
---@field uid? integer Wielded item UID, when an item is wielded.

---@param character GameHandle Exact live Character handle.
---@param candidates GameHandle[] Exact item handles belonging to character.
---@param title? string
---@return CcbResult
function CcbInventoryApi.choose(character, candidates, title) end
---@param character GameHandle Exact live Character handle.
---@param candidates GameHandle[] Exact item handles belonging to character.
---@param title? string
---@return CcbResult
function CcbInventoryApi.choose_many(character, candidates, title) end
---@param character GameHandle Exact live Character handle.
---@param candidates GameHandle[] Exact map item handles.
---@param options? CcbInventoryChoiceOptions
---@return CcbResult
function CcbInventoryApi.choose_map(character, candidates, options) end
---@param character GameHandle Exact live Character handle.
---@param candidates GameHandle[] Exact map item handles.
---@param options? CcbInventoryChoiceOptions
---@return CcbResult
function CcbInventoryApi.choose_many_map(character, candidates, options) end
---@param character GameHandle Exact live Character handle.
---@param item_type GameId GameId<item>
---@param quantity integer
---@return CcbResult
function CcbInventoryApi.resources(character, item_type, quantity) end

---Query ownership of this exact item instance, including nested, worn and wielded items.
---@param character GameHandle Exact live Character.
---@param item GameHandle Exact live Item; stale identities return the normal handle error.
---@return CcbResult result value is the native Character::has_item result.
function CcbInventoryApi.contains(character, item) end

---Capture all exact matches in native carried-item order, including wielded, worn and nested items.
---@param character GameHandle Exact live Character.
---@param item_type GameId GameId<item>.
---@param shuffle? boolean Shuffle the matches with the native shared game RNG inside a writable callback.
---@return CcbResult result value is a dense array of live item handles.
function CcbInventoryApi.items_of_type(character, item_type, shuffle) end

---Return the Character's complete native inventory selection in traversal order.
---Includes the physical wielded item, worn items, and their nested contents.
---@param character GameHandle Exact live Character.
---@return CcbResult result `value` is a dense array of exact item handles.
function CcbInventoryApi.carried_items(character) end

---Capture all carried items with the effective native flag, in native traversal order.
---@param character GameHandle Exact live Character.
---@param flag GameId GameId<json_flag>.
---@return CcbResult result value is a dense array of live item handles.
function CcbInventoryApi.items_with_flag(character, flag) end

---Capture all directly worn items in native carried-item order.
---@param character GameHandle Exact live Character.
---@return CcbResult result value is a dense array of live item handles.
function CcbInventoryApi.worn_items(character) end

---Check for a carried instance or a positive native charge count of this item type.
---@param character GameHandle Exact live Character handle.
---@param item_type GameId GameId<item>.
---@return CcbResult result value is true when the Character has the item type.
function CcbInventoryApi.has_type(character, item_type) end

---@param character GameHandle Exact live Character handle.
---@param item_type GameId Valid GameId<item> queried with native u_has_items/npc_has_items count and charge rules.
---@param count integer Non-negative requested item count, at most 1000000000.
---@param charges integer Non-negative requested charge count, at most 1000000000.
---@return CcbResult boolean native-style item requirement result.
function CcbInventoryApi.has_items(character, item_type, count, charges) end
---@class CcbInventorySumEntry
---@field item GameId GameId<item> queried by native item type id.
---@field amount number Finite desired quantity in (0, 1000000000].

---@param character GameHandle Exact live Character handle; counts its crafting inventory and all cargo of loaded vehicles owned by its faction.
---@param entries CcbInventorySumEntry[] Dense array of 1..128 weighted item entries.
---@return CcbResult
function CcbInventoryApi.has_items_sum(character, entries) end
---@param character GameHandle Exact live Character handle.
---@param software GameId GameId<item>
---@param minimum_charges? integer
---@param device? GameId GameId<item>
---@return CcbResult
function CcbInventoryApi.has_software(character, software, minimum_charges, device) end
---@param character GameHandle Exact live Character handle.
---@param flag GameId GameId<json_flag>
---@param body_part? GameId GameId<body_part>
---@return CcbResult
function CcbInventoryApi.has_worn_flag(character, flag, body_part) end
---@param character GameHandle Exact live Character handle.
---@param item_type GameId GameId<item>
---@return CcbResult
function CcbInventoryApi.is_wearing(character, item_type) end
---@param character GameHandle Exact live Character handle.
---@param flag GameId GameId<json_flag>
---@return CcbResult
function CcbInventoryApi.has_item_flag(character, flag) end
---Test item type flags as native u_has_item_with_flag/npc_has_item_with_flag conditions do.
---This checks flags declared on item types, not per-instance flags. An unknown but well-formed
---flag ID keeps the native cache behavior.
---@param character GameHandle Exact live Character handle.
---@param flag GameId GameId<json_flag>
---@return CcbResult
function CcbInventoryApi.has_item_type_flag(character, flag) end
---@param character GameHandle Exact live Character handle.
---@param category GameId GameId<item_category>
---@return CcbResult
function CcbInventoryApi.category_count(character, category) end
---@param character GameHandle Exact live Character handle.
---@param flag GameId GameId<json_flag>
---@param aggregate? 'first'|'last'|'min'|'max'|'sum'|'average'
---@return CcbResult
function CcbInventoryApi.item_radiation(character, flag, aggregate) end
---@param character GameHandle Exact live Character handle.
---@param criterion GameId A json_flag, weapon_category, skill, ammunition, or material. Material matches a positive native material portion.
---@return CcbResult
function CcbInventoryApi.wielded_matches(character, criterion) end
---Search the holder's native inventory dump and test each item with
---`item:is_old_owner(owner, true)`, matching the legacy stolen-item condition.
---An item with no old-owner faction therefore matches, as it does natively.
---@param holder GameHandle Exact live Character whose inventory is searched.
---@param owner GameHandle Exact live Character compared with each item's old owner.
---@return CcbResult result `value` is a boolean.
function CcbInventoryApi.has_stolen_from(holder, owner) end
---Read native weapon state without changing equipment.
---`can_stow` is false when the Character has no selected wielded weapon.
---@param character GameHandle Exact live Character handle.
---@return CcbResult result `value` is a detached CcbInventoryWeaponState.
function CcbInventoryApi.weapon_state(character) end
---@param character GameHandle Exact live Character handle.
---@param item_type GameId GameId<item>
---@param quantity integer
---@param options? CcbInventoryGiveOptions
---@return CcbResult
function CcbInventoryApi.give(character, item_type, quantity, options) end
---@param character GameHandle Exact live Character handle.
---@param group GameId GameId<item_group>
---@param options? CcbInventoryGiveOptions
---@return CcbResult
function CcbInventoryApi.give_group(character, group, options) end

---@class CcbInventoryReceiptOptions
---@field force_equip? boolean Use native wear/wield/inventory fallback; defaults to false. This native dispatch has no success return and counts as an accepted attempt after dispatch.
---@field container? GameId For receive_item, create one container of this item type and attempt to fill it with the requested charges before delivery.

---Deliver native-default items through native i_add_or_drop, including drop fallback.
---Preserves default ammunition and PRESERVE_SPAWN_LOC; charge-counted items use quantity as their charges.
---@param character GameHandle Exact live Character.
---@param item_type GameId GameId<item>.
---@param quantity integer Native signed-int quantity, including zero and negative values.
---@param options? CcbInventoryReceiptOptions
---@return CcbResult result value contains id, name, attempted_instances and accepted_instances. Name is the native display text of the prepared item or container.
function CcbInventoryApi.receive_item(character, item_type, quantity, options) end

---@param character GameHandle Exact live Character.
---@param group GameId GameId<item_group>.
---@param options? CcbInventoryReceiptOptions
---@return CcbResult result value contains id, attempted_instances and accepted_instances. Uses native group generation and drop fallback.
function CcbInventoryApi.receive_group(character, group, options) end
---@param character GameHandle Exact live Character handle.
---@param item_type GameId GameId<item>
---@param count? integer
---@param charges? integer
---@return CcbResult
function CcbInventoryApi.consume(character, item_type, count, charges) end
---@class CcbInventoryConsumeByTypeResult
---@field id GameId GameId<item> that was requested.
---@field count integer Effective native item count after count-by-charges conversion.
---@field charges integer Effective native charge count after count-by-charges conversion.
---@field matched boolean Whether the native amount-or-charge branch matched; zero-count requests can match without changing items.
---@param character GameHandle Exact live Character handle.
---@param item_type GameId GameId<item> whose type is consumed.
---@param count integer Native signed-int item count; negative and zero values retain native behavior.
---@param charges integer Native signed-int charge count; matching charges may come from tools.
---@return CcbResult result `value` is a CcbInventoryConsumeByTypeResult.
---Uses the native Character search, including tool charges. Unknown IDs follow the native undefined-item and missing-popup path. Insufficient charges can still fall through to the amount branch; an unmatched request opens the native missing-item popup.
function CcbInventoryApi.consume_by_type(character, item_type, count, charges) end
---@param character GameHandle Exact live Character handle.
---@param item_type GameId GameId<item>
---@return CcbResult result `value` contains the item id and matching-item removal count.
---Removes matching items from inventory, worn equipment, wielded item, and nested contents.
function CcbInventoryApi.remove_type(character, item_type) end
---@param character GameHandle Exact live Character handle.
---@param recipient GameHandle Exact live Character handle.
---@param item_type GameId GameId<item>
---@param count? integer
---@param charges? integer
---@return CcbResult
function CcbInventoryApi.hand_in(character, recipient, item_type, count, charges) end
---@class CcbInventoryTransferByTypeResult
---@field id GameId GameId<item> whose type was transferred.
---@field count integer Native positive item count, interpreted as charges for charge-counted types when enough charges are available.
---@field matched boolean Whether the native charge-first/amount-fallback inventory search found enough stock.
---@field kind "charges"|"items"|"none" Which native inventory branch supplied the transferred fragments.
---@field fragments integer Number of item fragments returned by the native inventory operation.
---@field notice string Native success or missing-item popup text.
---@param character GameHandle Exact live Character inventory source.
---@param recipient GameHandle Exact live Character recipient; transferred fragments receive this Character's faction as owner.
---@param item_type GameId GameId<item>
---@param count integer Positive quantity within 1..1000000000; charge-counted items transfer matching charges first, then native item-count fallback.
---@return CcbResult result `value` is a CcbInventoryTransferByTypeResult. An insufficient-stock request is a successful service call with `matched = false` and no inventory mutation.
function CcbInventoryApi.transfer_by_type(character, recipient, item_type, count) end
---@param character GameHandle Exact live Character handle.
---@param entries table
---@return CcbResult
function CcbInventoryApi.consume_sum(character, entries) end
---Apply native u_consume_item_sum/npc_consume_item_sum inventory mutations to the selected Character.
---Scans owned recursive inventory, nearby map items, and loaded vehicle cargo as one unordered candidate set.
---Rows are processed in order with shared fractional coverage. Whole-item removal spills contents; charge stacks may be decremented in place. Mutation is incremental and has no rollback.
---Accepts an empty array or up to 128 dense rows with finite positive amounts <= 1000000000. Unknown item IDs are native no-match values.
---When the requested alpha/beta participant is absent, use the other provided participant, matching mutable dialogue::actor fallback.
---Native debug logging for the missing-beta fallback is not reproduced.
---@param alpha GameHandle|nil Exact live dialogue alpha Character, when proven by the caller.
---@param beta GameHandle|nil Exact live dialogue beta Character, when proven by the caller.
---@param participant CcbInventoryDialogueParticipant Native role requested by the effect.
---@param entries CcbInventoryConsumeSumEntry[] Ordered dense weighted item rows.
---@return CcbResult
function CcbInventoryApi.consume_dialogue_sum(alpha, beta, participant, entries) end

---@alias CcbEquipmentOperation 'wield'|'wear'|'unequip'
---@alias CcbEquipmentStowPath 'weapon_bionic'|'remove_weapon_i_add'

---@alias CcbEquipmentErrorCode
---| 'stale_runtime'
---| 'stale_world'
---| 'stale_identity'
---| 'stale_item'
---| 'stale_holder'
---| 'destroyed'
---| 'dead'
---| 'invalid_item'
---| 'invalid_identity'
---| 'invalid_charges'
---| 'wrong_kind'
---| 'wrong_subtype'
---| 'wrong_holder'
---| 'not_owned'
---| 'not_equipped'
---| 'unsupported_holder'
---| 'already_equipped'
---| 'cannot_wield'
---| 'cannot_wear'
---| 'cannot_unwield'
---| 'cannot_takeoff'
---| 'destination_rejected'
---| 'invalid_equipment'
---| 'source_changed'
---| 'operation_failed'
---| 'rollback_failed'

---@class CcbEquipmentError: CcbPlatformResultError
---@field code CcbEquipmentErrorCode Stable preflight, operation, or rollback rejection.

---@class CcbEquipmentDisplacedItem
---@field source_uid integer Display-only UID of the displaced source Item.
---@field source_handle_stale boolean Always true after a committed displacement.
---@field handle GameHandle New exact handle after displacement into the destination holder.
---@field item table<string, any> Detached bounded snapshot of the displaced Item.

---@class CcbEquipmentValue
---@field accepted true True only after the complete equipment transaction commits.
---@field changed boolean Always true for a committed equipment operation.
---@field operation CcbEquipmentOperation
---@field source_uid integer Display-only UID of the requested source Item.
---@field source_handle_stale boolean Always true after a committed operation.
---@field old_handle_stale boolean Alias for source_handle_stale.
---@field source_holder CcbItemHolder Exact source holder proven during preflight.
---@field destination_holder CcbItemHolder Explicit Character inventory destination.
---@field handle GameHandle New exact handle for the equipped or unequipped Item.
---@field item table<string, any> Detached bounded snapshot of the resulting Item.
---@field displaced CcbEquipmentDisplacedItem[] Dense displaced-item results; empty when no Item was displaced.
---@field displaced_count integer Number of displaced Items returned.

---@class CcbEquipmentResult: CcbResult
---@field value? CcbEquipmentValue Present only after the atomic equipment transaction commits.
---@field error? CcbEquipmentError Present when preflight, operation, or rollback rejects the request.

---@class CcbEquipmentStowValue
---@field invoked true True when the native stow branch was invoked; i_add may discard the physical Item when no pocket accepts it.
---@field path CcbEquipmentStowPath 'weapon_bionic' deactivates the selected weapon bionic; 'remove_weapon_i_add' force-runs the native physical-item path.
---@field bionic_deactivated? boolean Native deactivate_bionic result; false does not fall through to inventory stowing.

---@class CcbEquipmentStowResult: CcbResult
---@field value? CcbEquipmentStowValue Present when the native operation was invoked.
---@field error? CcbEquipmentError Present when the exact actor handle is rejected.

---@class CcbEquipmentApi
local CcbEquipmentApi = {}

---@param actor GameHandle Exact live avatar, Character, or NPC actor handle; never inferred.
---@param item GameHandle Exact live Item handle; never selected by type or current-item state.
---@param source_holder CcbItemHolder Exact holder containing `item`; Character slot must be inventory, worn, or wielded.
---@param displaced_destination CcbItemHolder Explicit Character inventory holder for displaced Items; capacity is preflighted atomically.
---@return CcbEquipmentResult result `value` is published only after the complete wield transaction commits; `error` preserves source/equipment/destination on rejection.
function CcbEquipmentApi.wield(actor, item, source_holder, displaced_destination) end

---@param actor GameHandle Exact live avatar, Character, or NPC actor handle; never inferred.
---@param item GameHandle Exact live Item handle; never selected by type or current-item state.
---@param source_holder CcbItemHolder Exact holder containing `item`; Character slot must be inventory, worn, or wielded.
---@param displaced_destination CcbItemHolder Explicit Character inventory holder for displaced Items; capacity is preflighted atomically.
---@return CcbEquipmentResult result `value` is published only after the complete wear transaction commits; `error` preserves source/equipment/destination on rejection.
function CcbEquipmentApi.wear(actor, item, source_holder, displaced_destination) end

---@param actor GameHandle Exact live avatar, Character, or NPC actor handle; never inferred.
---@param item GameHandle Exact currently wielded or worn Item handle owned by `actor`.
---@param destination_holder CcbItemHolder Explicit Character inventory holder for the unequipped Item; capacity is preflighted atomically.
---@return CcbEquipmentResult result `value` is published only after the complete unequip transaction commits; `error` preserves equipment/destination on rejection.
function CcbEquipmentApi.unequip(actor, item, destination_holder) end

---@param actor GameHandle Exact live avatar, Character, or NPC actor handle; never inferred.
---@return CcbEquipmentStowResult result Mirrors native branch order and does not preflight with inventory.weapon_state.can_stow. Native i_add does not report whether the physical Item was stored; invoked only means that native code ran.
function CcbEquipmentApi.stow_current_weapon(actor) end

---@class CcbNpcOpinion
---@field trust integer
---@field fear integer
---@field value integer
---@field anger integer
---@field owed integer
---@field sold integer

---@class CcbNpcAiRulesSnapshot
---@field aim string Current native aim policy name.
---@field engagement string Current native engagement policy name.
---@field cbm_recharge string Current native CBM recharge policy name.
---@field cbm_reserve string Current native CBM reserve policy name.
---@field allies string[] Effective enabled native ally rules in native catalog order.
---@field base_allies string[] Base enabled native ally rules, before overrides.
---@field overrides table<string, boolean> Values for ally rules with an enabled override.
---@field pickup_whitelist boolean Whether the native pickup whitelist is nonempty.

---@class CcbNpcSnapshot
---@field handle GameHandle Exact live NPC handle.
---@field id integer Native character identity; display-only.
---@field unique_id string Stable unique NPC identity when present.
---@field assigned_missions_value integer Native sum over every assigned mission, including finished entries until removed from the assigned list; not a paginated subtotal.
---@field name string
---@field display_name string
---@field position TripointCoord
---@field class GameId GameId<npc_class>
---@field template GameId|nil GameId<npc_template> when present.
---@field faction GameId|nil GameId<faction> when present.
---@field attitude GameId
---@field attitude_name string
---@field has_assigned_camp boolean
---@field dead boolean
---@field enemy boolean Native NPC enemy state (KILL or FLEE attitude).
---@field friendly boolean Native is_friendly result against the global avatar.
---@field following boolean Native FOLLOW or WAIT attitude.
---@field leader boolean Native LEAD attitude.
---@field player_ally boolean
---@field first_topic string
---@field opinion CcbNpcOpinion Stored opinion; no avatar lookup is performed.
---@field ai_rules CcbNpcAiRulesSnapshot
---@field dialogue_missions CcbNpcDialogueMissions

---@class CcbNpcDialogueMissions
---@field available_count integer
---@field assigned_count integer
---@field selected? CcbNpcSelectedMissionSnapshot
---@field selected_stale boolean

---@class CcbNpcSelectedMissionSnapshot
---@field token MissionToken
---@field uid integer
---@field id GameId GameId<mission>
---@field assigned boolean
---@field in_progress boolean
---@field failed boolean
---@field has_generic_rewards boolean

---@alias CcbNpcMissionStatus 'available'|'active'|'success'|'failure'
---@alias CcbNpcSelectedMissionPredicate 'complete'|'incomplete'|'failed'
---@alias CcbNpcMissionGoal
---| 'MGOAL_NULL'
---| 'MGOAL_GO_TO'
---| 'MGOAL_GO_TO_TYPE'
---| 'MGOAL_FIND_ITEM'
---| 'MGOAL_FIND_ANY_ITEM'
---| 'MGOAL_FIND_ITEM_GROUP'
---| 'MGOAL_FIND_MONSTER'
---| 'MGOAL_FIND_NPC'
---| 'MGOAL_ASSASSINATE'
---| 'MGOAL_KILL_MONSTER'
---| 'MGOAL_KILL_MONSTERS'
---| 'MGOAL_KILL_MONSTER_TYPE'
---| 'MGOAL_KILL_MONSTER_SPEC'
---| 'MGOAL_KILL_NEMESIS'
---| 'MGOAL_RECRUIT_NPC'
---| 'MGOAL_RECRUIT_NPC_CLASS'
---| 'MGOAL_COMPUTER_TOGGLE'
---| 'MGOAL_TALK_TO_NPC'
---| 'MGOAL_CONDITION'

---@class CcbNpcMissionSnapshot
---@field token MissionToken Exact mission-instance token bound to this runtime and world.
---@field uid integer Display-only native mission instance id.
---@field id GameId GameId<mission> definition id.
---@field name string Native mission name.
---@field status CcbNpcMissionStatus Native mission lifecycle status.
---@field assigned boolean True when the mission is assigned to an avatar.
---@field in_progress boolean True while the mission is active.
---@field failed boolean True after native mission failure.
---@field has_generic_rewards boolean Whether the mission has generic NPC rewards.
---@field generic_reward_claimed boolean Whether Platform has committed this generic reward.
---@field follow_up? GameId GameId<mission> follow-up definition, when present.

---@class CcbNpcMissionPage
---@field items CcbNpcMissionSnapshot[] Dense live mission snapshots in native order.
---@field total integer Number of live entries belonging to the provider.
---@field returned integer Number of live entries returned in `items`.
---@field truncated boolean True when the bounded result omitted source entries.

---@class CcbNpcMissionsState
---@field provider_id integer Exact NPC provider id.
---@field available CcbNpcMissionPage Missions currently offered by the provider.
---@field assigned CcbNpcMissionPage All missions assigned through this provider.
---@field selected? CcbNpcMissionSnapshot Provider-selected mission, when live; selection is provider-scoped and is not owner-filtered.
---@field selected_stale? boolean True when the provider's selected mission is no longer live.
---@field selected_invalid? boolean True when a live selected mission is not uniquely owned by this provider.

---@class CcbNpcProviderState
---@field id integer Native provider character id.
---@field name string Provider name.
---@field avatar boolean Always false for an NPC provider.
---@field hp integer Current summed main-body-part hit points.
---@field maximum_hp integer Maximum summed main-body-part hit points.
---@field bionics integer Number of bionics.
---@field mutations integer Number of mutations.
---@field mounted boolean Whether the provider is mounted.
---@field bleeding boolean Whether the provider has the bleeding effect.
---@field bitten boolean Whether the provider has the bite effect.
---@field infected boolean Whether the provider has the infected effect.
---@field inventory_stacks integer Number of inventory stacks.
---@field activity? GameId GameId<activity> for the current activity, when present.
---@field owed integer Provider debt/reward balance owed to the avatar.
---@field attitude integer Native NPC attitude enum value.
---@field busy_turns integer Remaining `currently_busy` duration in turns.
---@field current_activity string Native current-activity description.

---@alias CcbNpcRefusalRequest 'follow'|'lead'|'equipment'|'training'|'personal_info'

---@class CcbNpcRefusalResult
---@field request CcbNpcRefusalRequest Request recorded for this NPC.
---@field effect GameId Native refusal effect applied.
---@field duration TimeDuration Native duration in hours: follow/lead/training 6, equipment 1, personal_info 3.
---@field already_active boolean Whether the refusal effect was active before the call.
---@field active boolean Whether the refusal effect is active after the call.

---@class CcbNpcMissionsStateResult
---@field before CcbNpcMissionsState State before selecting a mission.
---@field after CcbNpcMissionsState State after selecting a mission.

---@class CcbNpcMissionOfferResult
---@field mission CcbNpcMissionSnapshot Newly offered mission.
---@field before CcbNpcMissionsState State before offering the mission.
---@field after CcbNpcMissionsState State after offering the mission.

---@class CcbNpcMissionAssignmentResult
---@field mission CcbNpcMissionSnapshot Newly assigned mission.
---@field owner GameHandle Exact avatar owner used for assignment.
---@field before CcbNpcMissionsState State before assignment.
---@field after CcbNpcMissionsState State after assignment.

---@class CcbNpcMissionActionResult
---@field action 'assign'|'success'|'failure'|'clear'|'reward' Native action performed.
---@field owner GameHandle Exact avatar owner used for the action.
---@field forced boolean True only for an explicit incomplete-goal success override.
---@field owed_delta integer Change to the provider's owed balance.
---@field before CcbNpcMissionsState Provider mission state before the action.
---@field after CcbNpcMissionsState Provider mission state after the action.
---@field provider_before CcbNpcProviderState Provider state before the action.
---@field provider_after CcbNpcProviderState Provider state after the action.

---@class CcbNpcMissionsApi
local CcbNpcMissionsApi = {}
---@param provider GameHandle Exact live NPC provider handle; no ambient provider is selected.
---@return CcbResult result `value` is a CcbNpcMissionsState.
function CcbNpcMissionsApi.state(provider) end
---@param provider GameHandle Exact live NPC provider handle.
---@param owner GameHandle Exact live avatar or active remotely controlled dialogue participant.
---@return CcbResult result `value` is the owner's assigned CcbNpcMissionPage, matching native dialogue mission ownership.
function CcbNpcMissionsApi.assigned_for_owner(provider, owner) end
---@param provider GameHandle Exact live NPC provider handle.
---@return CcbResult result `value` counts live, unassigned missions offered by this NPC, matching native dialogue filtering.
function CcbNpcMissionsApi.available_count(provider) end
---@param provider GameHandle Exact live NPC provider handle.
---@param owner GameHandle Exact live avatar or active remotely controlled dialogue participant for native mission goal checks.
---@param predicate CcbNpcSelectedMissionPredicate Native selected-mission predicate to evaluate.
---@return CcbResult result `value` is boolean; missing or stale selections return false. Live selected pointers are evaluated even if they are not in this provider's mission collections.
function CcbNpcMissionsApi.selected_condition(provider, owner, predicate) end
---@param provider GameHandle Exact live NPC provider handle.
---@param goal CcbNpcMissionGoal Native mission goal enum name.
---@return CcbResult result `value` is boolean; a missing or stale selection returns false.
function CcbNpcMissionsApi.selected_has_goal(provider, goal) end
---@param provider GameHandle Exact live NPC provider handle.
---@return CcbResult result Boolean matches the native condition; an empty selection returns true, stale nonempty selection errors, and native debugmsg logging is omitted.
function CcbNpcMissionsApi.selected_has_generic_rewards(provider) end
---@param provider GameHandle Exact live NPC provider handle.
---@param token MissionToken Exact mission-instance token offered or assigned by this provider.
---@return CcbResult result `value` is a CcbNpcMissionsStateResult.
function CcbNpcMissionsApi.select(provider, token) end
---@param provider GameHandle Exact live NPC provider handle.
---@param mission GameId GameId<mission> definition to reserve and offer.
---@return CcbResult result `value` is a CcbNpcMissionOfferResult.
function CcbNpcMissionsApi.offer(provider, mission) end
---@param provider GameHandle Exact live NPC provider handle.
---@param owner GameHandle Exact avatar owner handle; no ambient avatar is selected.
---@param mission GameId GameId<mission> definition to reserve and assign.
---@return CcbResult result `value` is a CcbNpcMissionAssignmentResult.
function CcbNpcMissionsApi.add_assigned(provider, owner, mission) end
---@param provider GameHandle Exact live NPC provider handle.
---@param owner GameHandle Exact live avatar or active remotely controlled dialogue participant.
---@return CcbResult result `value` is a CcbNpcMissionActionResult.
function CcbNpcMissionsApi.assign_selected(provider, owner) end
---@param provider GameHandle Exact live NPC provider handle.
---@param owner GameHandle Exact live avatar or active remotely controlled dialogue participant.
---@param force? boolean Explicit incomplete-goal success override.
---@return CcbResult result `value` is a CcbNpcMissionActionResult.
function CcbNpcMissionsApi.succeed_selected(provider, owner, force) end
---@param provider GameHandle Exact live NPC provider handle.
---@param owner GameHandle Exact live avatar or active remotely controlled dialogue participant.
---@return CcbResult result `value` is a CcbNpcMissionActionResult.
function CcbNpcMissionsApi.fail_selected(provider, owner) end
---@param provider GameHandle Exact live NPC provider handle.
---@param owner GameHandle Exact live avatar or active remotely controlled dialogue participant.
---@return CcbResult result `value` is a CcbNpcMissionActionResult.
function CcbNpcMissionsApi.clear_selected(provider, owner) end
---@param provider GameHandle Exact live NPC provider handle used as native dialogue beta.
---@param owner GameHandle Exact active avatar or active remotely controlled dialogue participant.
---@return CcbResult result `value` is true when the native reward trade opens or is queued for the current dialogue. The reward is credited once. A standalone local call with a missing selection retains the native diagnostic path.
function CcbNpcMissionsApi.open_selected_reward_trade(provider, owner) end
---@param provider GameHandle Exact live NPC provider handle.
---@param owner GameHandle Exact live avatar or active remotely controlled dialogue participant.
---@return CcbResult result `value` is a CcbNpcMissionActionResult; `error.code` is `no_generic_reward`, `already_claimed`, `not_successful`, or `reward_overflow` when claim preflight rejects.
function CcbNpcMissionsApi.claim_selected_reward(provider, owner) end

---@class CcbNpcMedicalApi
local CcbNpcMedicalApi = {}
---@param provider GameHandle Exact NPC provider handle.
---@param patient GameHandle Exact active avatar handle; required, no avatar fallback.
---@param level? 'basic'|'advanced'
---@param include_allies? boolean
---@return CcbResult
function CcbNpcMedicalApi.provide_aid(provider, patient, level, include_allies) end
---@param provider GameHandle Exact NPC provider handle.
---@param operation 'install'|'remove'
---@param patient GameHandle Exact Character handle, including the provider; no ally restriction or implicit avatar fallback.
---@return CcbResult
function CcbNpcMedicalApi.open_bionic_service(provider, operation, patient) end
---@param provider GameHandle Exact NPC provider handle.
---@param patient GameHandle Exact active avatar handle; required, no fallback.
---@return CcbResult
function CcbNpcMedicalApi.repair_bionic_limbs(provider, patient) end

---@class CcbNpcGroomingApi
local CcbNpcGroomingApi = {}
---@param provider GameHandle Exact NPC provider handle.
---@param client GameHandle Exact active avatar handle; required, no fallback.
---@param area 'hair'|'beard'
---@return CcbResult
function CcbNpcGroomingApi.open_style(provider, client, area) end
---@param provider GameHandle Exact NPC provider handle.
---@param client GameHandle Exact active avatar handle; required, no fallback.
---@param service 'haircut'|'shave'
---@return CcbResult
function CcbNpcGroomingApi.provide(provider, client, service) end

---@class CcbNpcTrainingOfferings
---@field teacher GameHandle Exact teacher Character.
---@field student GameHandle Exact student Character.
---@field skills GameId[] Complete skill offers in native order.
---@field proficiencies GameId[] Complete proficiency offers in native order.
---@field styles GameId[] Complete teachable martial-art style offers in native order.
---@field spells GameId[] Complete teachable spell offers in native order.
---@field skill_count integer Number of offered skills.
---@field proficiency_count integer Number of offered proficiencies.
---@field style_count integer Number of offered teachable martial-art styles.
---@field spell_count integer Number of offered teachable spells.
---@field has_any boolean Whether any of the four offer lists is non-empty.

---@class CcbNpcTrainingApi
local CcbNpcTrainingApi = {}
---@param teacher GameHandle Exact Character/NPC teacher handle.
---@param student GameHandle Exact Character student handle.
---@return CcbResult result `value` is a detached CcbNpcTrainingOfferings snapshot.
function CcbNpcTrainingApi.offerings(teacher, student) end
---@param teacher GameHandle Exact Character/NPC teacher handle.
---@param students GameHandle[] Exact student handles.
---@param subject GameId GameId<skill|proficiency|martial_art|spell>
---@return CcbResult
function CcbNpcTrainingApi.start(teacher, students, subject) end
---@param provider GameHandle Exact NPC provider handle.
---@param student GameHandle Exact active avatar or active remotely controlled dialogue participant. In npc mode this participant teaches the NPC.
---@param mode 'player'|'seminar'|'npc' Uses the NPC's selected course. Seminar mode lets the initiating player choose eligible nearby followers and themselves.
---@return CcbResult Activity flags describe current state. A remote seminar can queue participant selection and a paid course can queue payment before training starts.
function CcbNpcTrainingApi.start_selected(provider, student, mode) end

---@class CcbNpcDialogueActionsApi
local CcbNpcDialogueActionsApi = {}
---@param handle GameHandle Exact NPC handle.
---@return CcbResult
function CcbNpcDialogueActionsApi.finish(handle) end
---@param handle GameHandle Exact NPC handle.
---@return CcbResult
function CcbNpcDialogueActionsApi.provoke_combat(handle) end

---@alias CcbNpcDialogueStatus 'not_started'|'rejected'|'completed'

---@class CcbNpcDialogueResult
---@field status CcbNpcDialogueStatus Native synchronous start/completion outcome.
---@field started boolean True only when the native dialogue UI started.
---@field completed boolean True only after a started dialogue synchronously ended.

---@class CcbNpcOrdersApi
local CcbNpcOrdersApi = {}
---@param handle GameHandle Exact NPC handle.
---@param order 'dismount'|'drop_carried_items'|'drop_weapon'|'wake'|'clear_temporary_rules'|'lead_to_safety'
---@return CcbResult
function CcbNpcOrdersApi.run(handle, order) end
---@param handle GameHandle Exact NPC handle; ally membership is not required.
---@return CcbResult
function CcbNpcOrdersApi.open_pickup_rules(handle) end
---@param handle GameHandle Exact NPC handle.
---@return CcbResult
function CcbNpcOrdersApi.choose_combat_style(handle) end
---@param handle GameHandle Exact NPC handle.
---@return CcbResult
function CcbNpcOrdersApi.open_character_sheet(handle) end

---@class CcbNpcsApi
---@field orders CcbNpcOrdersApi
local CcbNpcsApi = {}
---Run the native talk-effect drop on this NPC; hallucinations are ignored and even an unarmed call passes its null weapon to the map-drop path.
---@param handle GameHandle Exact NPC handle.
---@return CcbResult result `value.dropped` is true only when a physical wielded item was dropped.
function CcbNpcsApi.drop_weapon(handle) end
---@param options? CcbNpcQueryOptions
---@return CcbResult result `value` is a bounded NPC-class page.
function CcbNpcsApi.classes(options) end
---@param id GameId GameId<npc_class>
---@return CcbResult
function CcbNpcsApi.class(id) end
---@param options? CcbNpcQueryOptions
---@return CcbResult result `value` is a bounded list of exact NPC snapshots.
function CcbNpcsApi.list(options) end
---Complete loaded NPC snapshot in native scene iteration order, without ID sorting, visibility or allegiance filters.
---Capture once before moving NPCs; later position changes do not change the copied selection.
---@return CcbResult result `value` is a dense CcbNpcSnapshot[] with exact generation-bound handles.
function CcbNpcsApi.loaded() end
---Loaded scene NPCs allied to the player and visible to the active player view.
---Preserves native scene iteration order; a complete snapshot, not the persistent follower roster.
---@return CcbResult result `value` is a dense CcbNpcSnapshot[] with exact live handles.
function CcbNpcsApi.visible_allies() end
---@param handle GameHandle Exact live NPC handle.
---@return CcbResult result `value` is a detached CcbNpcSnapshot.
function CcbNpcsApi.get(handle) end
---@param unique_id string Explicit stable unique NPC id; no nearby/first lookup.
---@return CcbResult result `value` is a detached CcbNpcSnapshot.
function CcbNpcsApi.find_unique(unique_id) end
---@param global? boolean
---@return integer
function CcbNpcsApi.count_allies(global) end
---@param origin GameHandle Exact observer/Character/Creature handle.
---@param role string Role ID of at most 256 bytes; embedded NUL is rejected.
---@param radius? integer Same-z rl_dist radius; defaults to 48 and must be within 0..1000.
---@return CcbResult
function CcbNpcsApi.has_role_nearby(origin, role, radius) end
---@param origin GameHandle Exact observer/Character/Creature handle.
---@param class GameId GameId<npc_class>
---@param radius? integer
---@return CcbResult
function CcbNpcsApi.has_follower_nearby(origin, class, radius) end
---@param handle GameHandle Exact NPC handle.
---@param name string
---@return CcbResult
function CcbNpcsApi.rename(handle, name) end
---@param handle GameHandle Exact NPC handle.
---@param attitude string
---@return CcbResult
function CcbNpcsApi.set_attitude(handle, attitude) end
---Recruit an NPC through the native follower operation, including roster, faction, goals and cash transfer.
---@param follower GameHandle Exact live NPC.
---@param leader GameHandle Exact live Character leading the NPC.
---@return CcbResult
function CcbNpcsApi.follow(follower, leader) end
---@param handle GameHandle Exact NPC handle.
---@param deltas CcbNpcOpinion
---@return CcbResult
function CcbNpcsApi.modify_opinion(handle, deltas) end
---@param handle GameHandle Exact NPC handle.
---@param amount integer
---@return CcbResult
function CcbNpcsApi.add_debt(handle, amount) end
---@param handle GameHandle Exact NPC handle.
---@param amount integer
---@return CcbResult
function CcbNpcsApi.add_faction_rep(handle, amount) end
---@param handle GameHandle Exact NPC handle.
---@param class GameId GameId<npc_class>
---@return CcbResult
function CcbNpcsApi.set_class(handle, class) end
---@param handle GameHandle Exact NPC handle.
---@param faction GameId GameId<faction>
---@return CcbResult
function CcbNpcsApi.set_faction(handle, faction) end
---@param handle GameHandle Exact NPC handle.
---@param topic string Explicit topic id.
---@return CcbResult
function CcbNpcsApi.set_first_topic(handle, topic) end
---@param handle GameHandle Exact NPC handle.
---@param avatar GameHandle Exact avatar owner handle; required, no global-player fallback.
---@param enabled boolean
---@return CcbResult
function CcbNpcsApi.set_radio_representative(handle, avatar, enabled) end
---@return table
function CcbNpcsApi.ai_rule_catalog() end
---@param handle GameHandle Exact NPC handle.
---@param family 'aim'|'engagement'|'cbm_recharge'|'cbm_reserve'
---@param rule string Native rule id from the selected family's ai_rule_catalog() entry.
---@return CcbResult
function CcbNpcsApi.set_ai_policy(handle, family, rule) end
---@param handle GameHandle Exact NPC handle.
---@param rule string Native ally rule id from ai_rule_catalog().allies.
---@param enabled? boolean When omitted, toggle according to the effective rule (including overrides); before/after report the base flag.
---@return CcbResult
function CcbNpcsApi.set_ally_rule(handle, rule, enabled) end
---@param handle GameHandle Exact NPC handle.
---@param rule string
---@param state 'inherit'|'allow'|'deny'
---@return CcbResult
function CcbNpcsApi.set_ally_override(handle, rule, state) end
---Copies AI rules only; does not re-equip or advance the NPC. Self-copy is a no-op.
---@param target GameHandle Exact target NPC handle.
---@param source GameHandle Exact source NPC handle.
---@return CcbResult
function CcbNpcsApi.copy_ai_rules(target, source) end
---@param handle GameHandle Exact NPC handle.
---@return CcbResult
function CcbNpcsApi.make_thankful(handle) end
---@param handle GameHandle Exact NPC handle.
---@param request CcbNpcRefusalRequest Exact legacy refusal category; applies the same native effect and duration as its talk effect.
---@return CcbResult result `value` is a CcbNpcRefusalResult; unsupported request strings are rejected.
function CcbNpcsApi.record_refusal(handle, request) end
---@param handle GameHandle Exact NPC handle.
---@return CcbResult
---Clear prior mission, destination and guard goals without joining the player faction.
function CcbNpcsApi.follow_temporarily(handle) end
function CcbNpcsApi.stop_temporary_following(handle) end
function CcbNpcsApi.make_neutral(handle) end
function CcbNpcsApi.start_fleeing(handle) end
function CcbNpcsApi.start_mugging(handle) end
---@param handle GameHandle Exact NPC handle.
---@param avatar GameHandle Exact avatar owner handle; required, no global-player fallback.
---Join the player faction, transfer cash and clear previous mission, destination and guard goals.
function CcbNpcsApi.join_player(handle, avatar) end
---@param handle GameHandle Exact NPC handle.
---@param avatar GameHandle Exact avatar owner handle; required, no global-player fallback.
function CcbNpcsApi.leave_player(handle, avatar) end
---@param handle GameHandle Exact NPC handle.
---@param enabled boolean
function CcbNpcsApi.set_guarding(handle, enabled) end
function CcbNpcsApi.become_hostile(handle) end

---@param handle GameHandle Exact NPC.
---@return CcbResult result Value.changed is false when already talking. Otherwise sets talk attitude and emits the native notification only when the NPC sees the avatar.
function CcbNpcsApi.request_talk(handle) end

function CcbNpcsApi.warn_player_departure(handle) end
function CcbNpcsApi.clear_stolen_item_claim(handle) end
---@param handle GameHandle Exact dialogue beta NPC whose faction owns the stolen items.
---@return CcbResult result Value.dropped reports whether any matching items were returned; matching items are recursively removed from the active avatar's inventory and placed at their current tile by the native operation.
function CcbNpcsApi.drop_stolen_items(handle) end
---@param handle GameHandle Exact NPC handle.
function CcbNpcsApi.destinations(handle) end
---@param handle GameHandle Exact NPC handle.
---@param goal TripointCoord
function CcbNpcsApi.plan_travel(handle, goal) end
function CcbNpcsApi.set_goal(handle, goal) end
function CcbNpcsApi.lead_to(handle, goal) end
function CcbNpcsApi.set_guard_position(handle, position) end
function CcbNpcsApi.companion_state(handle) end
function CcbNpcsApi.set_companion_role(handle, role) end
function CcbNpcsApi.open_companion_missions(handle, role) end
---@param recipient GameHandle Exact NPC recipient handle.
---@param giver GameHandle Exact Character giver handle; no avatar fallback.
---@param item GameHandle Exact item owned by giver.
---@param use_item? boolean
function CcbNpcsApi.offer_item(recipient, giver, item, use_item) end
---@param npc GameHandle Exact NPC interlocutor; no nearby/current fallback.
---@param speaker GameHandle Exact avatar speaker; no global-avatar fallback.
---@param topic string Required registered topic id; never inferred from either participant.
---@return CcbResult result `value` is a detached CcbNpcDialogueResult after synchronous UI teardown; it never carries a persistent or live dialogue session token.
function CcbNpcsApi.open_dialogue(npc, speaker, topic) end
---@param handle GameHandle Exact NPC handle; ally membership is not required.
---@return CcbResult
function CcbNpcsApi.open_rules(handle) end
---@param avatar GameHandle Exact avatar handle; required.
function CcbNpcsApi.open_control_menu(avatar) end
---@param handle GameHandle Exact allied NPC handle.
---@param avatar GameHandle Exact avatar owner handle; required, no global-player fallback.
function CcbNpcsApi.take_control(handle, avatar) end
---@param handle GameHandle Exact NPC handle.
---@return CcbResult result `value` is a CcbNpcAiRulesSnapshot.
function CcbNpcsApi.ai_rules(handle) end
---@field medical CcbNpcMedicalApi
---@field grooming CcbNpcGroomingApi
---@field training CcbNpcTrainingApi
---@field missions CcbNpcMissionsApi
---@field dialogue CcbNpcDialogueActionsApi

---@class TradeQuoteToken
---@field quote_id integer Opaque runtime-owned quote identity; never serialized or constructed by Lua.
---@field runtime_generation integer Runtime owner generation captured at issuance.
---@field world_generation integer World generation captured at issuance.
---@field seller_stable_id integer Exact seller Character/NPC stable identity.
---@field buyer_stable_id integer Exact buyer Character/NPC stable identity.
---@field seller_identity_generation integer Exact seller identity generation.
---@field buyer_identity_generation integer Exact buyer identity generation.
---@field holder_mutation_generation integer Global authoritative Item-holder mutation epoch; any Item mutation invalidates all quotes.
---@field pricing_generation integer Detached authoritative pricing-input generation.
---@field faction_generation integer Detached faction pricing-input generation.
---@field debt_generation integer Detached NPC debt-input generation.
---@field opinion_generation integer Detached NPC opinion-input generation.
---@field issued_turn integer Turn at which the quote was issued.
---@field expires_turn integer Exclusive expiry turn; the quote is stale at or after this turn.
---@field registered boolean True only while the token is in the active runtime registry.
---@field is_valid fun(self: TradeQuoteToken): boolean False after any runtime, world, participant, Item, holder, pricing, settlement, expiry, save, or shutdown invalidation.

---@alias CcbTradeQuoteSettlementStrategy 'cash'|'npc_debt'|'npc_allowance'

---@class CcbTradeQuoteSettlement
---@field strategy CcbTradeQuoteSettlementStrategy Explicit quote settlement preflight strategy.
---@field currency 'cash' Explicit supported currency; quote rejects other currencies.
---@field allowance? integer Required only for npc_allowance; native signed int. One whole native offered Item, NPC seller and active avatar buyer required; strict price < owed + allowance. The native offer price is recomputed, never supplied by Lua.

---@alias CcbTradeCommitSettlementStrategy 'npc_debt'|'npc_allowance'

---@class CcbTradeNpcDebtSettlement
---@field strategy 'npc_debt' Ordinary NPC debt settlement.
---@field currency 'cash' Explicit cash-denominated NPC debt account.

---@class CcbTradeAllowanceSettlement
---@field strategy 'npc_allowance' Commit the allowance and native offer price already bound into the quote.
---@field currency 'cash' Cash-denominated NPC allowance; no cash balance is transferred.

---Cash publication remains unavailable. Allowance is supplied only at quote time.
---@alias CcbTradeSettlement CcbTradeNpcDebtSettlement|CcbTradeAllowanceSettlement

---@class CcbTradeQuoteHolder
---@field kind 'character' Exact Character owner; contained sources additionally name the exact container and pocket. No map/vehicle or implicit selection.
---@field character GameHandle Exact Character/NPC holder handle.
---@field slot 'inventory'|'worn'|'wielded'|'contained' Explicit source slot; destinations must use inventory.
---@field container? GameHandle Required only for contained sources: exact Item container held by character.
---@field pocket_index? integer Required only for contained sources: zero-based index across all native pockets; the Item must be a direct member.

---@class CcbTradeQuoteHolderSnapshot: CcbTradeQuoteHolder
---@field locator table<string, any> Detached canonical holder locator captured at quote time.
---@field mutation_generation integer Global holder epoch captured at quote time.

---@class CcbTradeQuoteLineInput
---@field direction 'seller_to_buyer'|'buyer_to_seller' Explicit transfer direction.
---@field item GameHandle Exact generation-safe Item handle.
---@field quantity integer Exact whole-item quantity or charge quantity; charge Items must use 1..current charges and non-charge Items must use 1.
---@field source_holder CcbTradeQuoteHolder Exact source holder matching direction.
---@field destination_holder CcbTradeQuoteHolder Exact destination holder matching direction.

---@class CcbTradeQuoteOptions
---@field settlement CcbTradeQuoteSettlement Explicit settlement options with `strategy` and `currency`; no implicit participant or player-cash default.
---@field expiry_turns? integer Positive bounded quote lifetime in turns.

---@class CcbTradeQuoteLineSnapshot
---@field direction 'seller_to_buyer'|'buyer_to_seller'
---@field item GameHandle Exact quoted Item handle.
---@field item_uid integer Exact Item UID captured at quote time.
---@field item_identity_generation integer Exact Item identity generation captured at quote time.
---@field quantity integer Exact requested quantity captured at quote time.
---@field charges_at_quote integer Exact complete charge count captured at quote time.
---@field source_holder CcbTradeQuoteHolderSnapshot Canonical source holder locator and generation snapshot.
---@field destination_holder CcbTradeQuoteHolderSnapshot Canonical destination holder locator and generation snapshot.
---@field source_holder_mutation_generation integer Global holder mutation epoch at quote time.
---@field destination_holder_mutation_generation integer Global holder mutation epoch at quote time.
---@field unit_price integer Authoritative detached barter per-unit price; zero for npc_allowance, whose price is allowance_offer_price.
---@field total integer Authoritative detached barter line total; zero for npc_allowance.
---@field tax integer Detached line tax; currently zero when the native rule has no tax.
---@field accepted boolean True for a line in a successful detached quote.
---@field rejection_reason? string Present only when a line is rejected.

---@class CcbTradeQuoteSnapshot
---@field token TradeQuoteToken Runtime-owned nonpersistent QuoteToken.
---@field allowance? integer Native allowance bound at quote time; present only for npc_allowance.
---@field allowance_offer_price? number Native selling offer price bound at quote time; may be fractional.
---@field seller GameHandle Exact seller Character/NPC handle.
---@field buyer GameHandle Exact buyer Character/NPC handle.
---@field seller_stable_id integer
---@field buyer_stable_id integer
---@field seller_identity_generation integer
---@field buyer_identity_generation integer
---@field holder_mutation_generation integer Any Item mutation invalidates this quote and all other quotes.
---@field pricing_generation integer
---@field faction_generation integer
---@field debt_generation integer
---@field opinion_generation integer
---@field settlement_strategy CcbTradeQuoteSettlementStrategy Explicit selected settlement strategy.
---@field currency 'cash' Explicit supported currency; unsupported currencies are rejected.
---@field seller_to_buyer_total integer Total authoritative value moving from seller to buyer.
---@field buyer_to_seller_total integer Total authoritative value moving from buyer to seller.
---@field net integer Net settlement amount before the selected strategy is applied.
---@field tax integer Detached aggregate tax.
---@field settlement_amount integer Detached selected-strategy settlement amount.
---@field debt_before integer|nil Detached NPC debt before settlement.
---@field debt_after integer|nil Detached NPC debt after settlement.
---@field sold_before integer|nil Detached NPC sold/opinion value before settlement.
---@field sold_after integer|nil Detached NPC sold/opinion value after settlement.
---@field buyer_cash_before integer
---@field seller_cash_before integer
---@field free_exchange boolean Whether the authoritative NPC rules permit free exchange.
---@field issued_turn integer
---@field expires_turn integer
---@field available_settlement_modes string[] Modes explicitly accepted by the authoritative rules.
---@field lines CcbTradeQuoteLineSnapshot[] Detached line snapshots.
---@field rejection_reasons string[] Empty for a successful quote; rejected requests return CcbResult.error instead.

---@alias CcbTradeCommitStaleErrorCode
---| 'stale_quote'
---| 'stale_runtime'
---| 'stale_world'
---| 'expired_quote'
---| 'stale_holder'
---| 'stale_participant'
---| 'stale_identity'
---| 'stale_item'
---| 'wrong_holder'
---| 'wrong_subtype'
---| 'destroyed_creature'
---| 'dead_creature'
---| 'pricing_changed'
---| 'price_changed'
---| 'faction_changed'
---| 'debt_changed'
---| 'opinion_changed'
---| 'offer_unavailable'
---| 'stale_avatar_identity'

---@alias CcbTradeCommitRollbackErrorCode 'source_changed'|'rollback_failed'

---@alias CcbTradeCommitErrorCode
---| CcbTradeCommitStaleErrorCode
---| CcbTradeCommitRollbackErrorCode
---| 'invalid_quote'
---| 'consumed_quote'
---| 'unsupported_settlement'
---| 'unsupported_currency'
---| 'settlement_changed'
---| 'unsupported_participants'
---| 'unsupported_holder'
---| 'unsupported_item'
---| 'invalid_transaction'
---| 'invalid_quantity'
---| 'invalid_identity'
---| 'overlapping_holder'
---| 'destination_capacity'
---| 'destination_rejected'
---| 'credit_limit'
---| 'numeric_overflow'
---| 'settlement_publish_failed'
---| 'invalid_allowance'
---| 'allowance_exceeded'
---| 'invalid_price'
---| 'unsupported_lines'

---@class CcbTradeCommitError: CcbPlatformResultError
---@field code CcbTradeCommitErrorCode Stable commit rejection, stale, or rollback code.

---@class CcbTradeCommitLineResult
---@field direction 'seller_to_buyer'|'buyer_to_seller'
---@field item_uid integer Source Item UID captured by the quote.
---@field transferred_item_uid integer Destination Item UID after full or partial extraction.
---@field quantity integer Exact quantity transferred.
---@field total integer Detached authoritative quoted line total.

---@class CcbTradeCommitValue
---@field committed true True only after every Item and settlement publication succeeds.
---@field allowance? integer Native allowance bound at quote time; present only for npc_allowance.
---@field allowance_offer_price? number Native selling offer price bound at quote time; may be fractional.
---@field consumed true The QuoteToken is permanently single-use after success.
---@field quote_id integer Committed quote identity.
---@field commit_generation integer Monotonic generation after consuming the token.
---@field settlement_strategy CcbTradeCommitSettlementStrategy
---@field currency 'cash'
---@field settlement_amount integer Authoritative net amount applied to the NPC debt account.
---@field debt_before integer NPC debt before publication.
---@field debt_after integer NPC debt after publication.
---@field sold_before integer NPC sold/opinion value before publication.
---@field sold_after integer NPC sold/opinion value after publication.
---@field buyer_cash_before integer Detached buyer cash snapshot.
---@field seller_cash_before integer Detached seller cash snapshot.
---@field buyer_cash_after integer Detached buyer cash after the selected settlement plan.
---@field seller_cash_after integer Detached seller cash after the selected settlement plan.
---@field lines CcbTradeCommitLineResult[] Detached per-line transfer results.

---@class CcbTradeCommitResult: CcbResult
---@field value? CcbTradeCommitValue Present only after atomic Item transfer and publication of the selected NPC debt or allowance settlement.
---@field error? CcbTradeCommitError Present for invalid, consumed, stale, rejected, or rollback-failed commits.

---@class CcbTradeApi
local CcbTradeApi = {}

---Open the native barter window. Both handles are explicit; only the active avatar is supported as buyer. Runtime write phase only. Does not replace exact-Item quote/commit.
---@param seller GameHandle Exact NPC handle.
---@param buyer GameHandle Exact active avatar handle.
---@param cost integer Nonnegative service cost added to the barter balance.
---@param title string Deal title, at most 4096 bytes and no NUL.
---@param use_delegate? boolean Resolve the seller's native intercom trade delegate; defaults to false.
---@return CcbResult result `value` is true when accepted, false when cancelled.
function CcbTradeApi.open(seller, buyer, cost, title, use_delegate) end

---Pay the NPC using their existing credit ledger or the native barter window. No implicit buyer. Runtime write phase only.
---@param seller GameHandle Exact NPC handle.
---@param buyer GameHandle Exact active avatar handle.
---@param cost integer Nonnegative service cost in cents.
---@return CcbResult result `value` is true when paid, false when cancelled.
function CcbTradeApi.pay(seller, buyer, cost) end

---Read-only native price for a made-to-order item prototype, not an inventory reservation. Includes the native NPC pricing rules. Call again immediately before payment; delivery remains explicit Lua inventory logic.
---@param seller GameHandle Exact NPC handle.
---@param buyer GameHandle Exact different Character handle.
---@param item_type GameId Valid GameId<item>.
---@param count integer Quantity, 1..1000000 (charges for charge-counted items).
---@return CcbResult result `value` is { item: GameId, item_name: string, count: integer, cost_cents: integer, count_by_charges: boolean }. Invalid/nonpositive/overflow prices fail closed.
function CcbTradeApi.order_price(seller, buyer, item_type, count) end

---@class CcbSellingOffer
---@field source_holder CcbTradeQuoteHolder Exact source including container and pocket for nested Items; usable as quote line source_holder.
---@field item GameHandle Exact live offered Item.
---@field item_name string Complete native tname at query time, for translated offer messages.
---@field quantity integer Whole Item quantity for exact transfers: all charges for charge-counted Items, otherwise one. Native offer count/charges fields below describe pricing, not the transfer quantity.
---@field price number Native NPC selling-offer valuation; not a locked settlement quote.
---@field count integer Native offer count.
---@field charges integer Native offer charges.

---@param seller GameHandle Exact NPC.
---@return CcbResult result Value is a dense CcbSellingOffer[] in native order, without truncation. Query does not reserve or transfer items; revalidate through exact-item transactions.
function CcbTradeApi.selling_offers(seller) end


---@param seller GameHandle Exact seller Character/NPC handle; never inferred from avatar/current trader.
---@param buyer GameHandle Exact buyer Character/NPC handle; never inferred from avatar/current trader.
---@param lines CcbTradeQuoteLineInput[] Dense explicit direction, Item, quantity, source-holder, and destination-holder lines.
---@param options CcbTradeQuoteOptions Required explicit settlement strategy and currency.
---@return CcbResult result `value` is a detached CcbTradeQuoteSnapshot; quote performs no Item, currency, debt, or opinion mutation.
function CcbTradeApi.quote(seller, buyer, lines, options) end

---@param token TradeQuoteToken Runtime-owned nonpersistent quote token.
---@return CcbResult result `value` is the still-valid detached CcbTradeQuoteSnapshot; stale tokens fail closed.
function CcbTradeApi.get(token) end

---@param token TradeQuoteToken Runtime-owned nonpersistent quote token.
---@param settlement CcbTradeSettlement Explicit `npc_debt` or `npc_allowance` settlement matching the quote; no implicit avatar/current trader is used.
---@return CcbTradeCommitResult result `value` is published only after atomic two-way Item transfer and NPC debt settlement; `error.code` reports consumed/stale/rejection/rollback failures.
function CcbTradeApi.commit(token, settlement) end

---@class CcbPlatformInventoryApi: CcbInventoryApi
local CcbPlatformInventoryApi = {}

---Return the Character's singular physical wielded item without scanning a page.
---A force-unarmed martial-art style does not hide a physically wielded item;
---compose that policy separately through `martial_arts.current`.
---@param character GameHandle Character handle.
---@return CcbResult result `value` is a live item GameHandle or nil when no item is wielded.
function CcbPlatformInventoryApi.wielded(character) end

---Test whether the Character wears an item whose exact `itype_id` equals the
---requested item id.  Only `outfit::worn` membership is matched: the wielded
---item, json flags, categories, charges, and contained items are never
---considered, and an unknown or empty item id yields false instead of an error.
---@param character GameHandle Character handle.
---@param item GameId GameId<item>
---@return CcbResult result `value` is true only when a worn item has the exact requested type id.
function CcbPlatformInventoryApi.is_wearing(character, item) end

---@class CcbPlatformAchievementsApi: CcbAchievementsApi
local CcbPlatformAchievementsApi = {}

---Complete any currently tracked pending achievement, matching native gameplay awards.
---@param id GameId GameId<achievement>
---@return CcbResult result `value` is true only when this call changed the completion state.
function CcbPlatformAchievementsApi.complete(id) end

---@class CcbPlatformActivitySnapshot
---@field active boolean
---@field id? GameId GameId<activity>; nil when no activity is active.
---@field verb string Player-facing progressive verb, or an empty string when inactive.
---@field moves_total integer Native total move budget.
---@field moves_left integer Native remaining move budget.
---@field interruptible boolean
---@field interruptible_with_keyboard boolean
---@field auto_resume boolean
---@field rooted boolean
---@field resumable boolean
---@field progress number Clamped progress from zero through one when the move budget permits it.

---@class CcbPlatformCharacterActivitySnapshot: CcbPlatformActivitySnapshot
---@field backlog_size integer Total number of suspended native activities.
---@field backlog CcbPlatformActivitySnapshot[] Detached snapshots of the first 128 suspended activities, in native order.
---@field backlog_truncated boolean True when backlog_size exceeds the returned backlog length.

---@class CcbPlatformActivityMutation
---@field changed boolean
---@field activity CcbPlatformActivitySnapshot Resulting current activity.

---@class CcbPlatformActivityCancellation: CcbPlatformActivityMutation
---@field activity CcbPlatformCharacterActivitySnapshot Resulting current activity and backlog.

---@class CcbPlatformActivitiesApi
local CcbPlatformActivitiesApi = {}

---Read a detached snapshot of one Character's current native activity.
---@param character GameHandle Character handle.
---@return CcbResult result `value` is a CcbPlatformCharacterActivitySnapshot.
function CcbPlatformActivitiesApi.snapshot(character) end

---@class CcbTimedActivityOptions
---@field allow_auto_needs? boolean Permit an activity whose definition enables native automatic needs.

---Assign a plain time-based activity through native Character assignment rules.
---Native actors/handlers, EOC policies, multi-activity workflows, and speed/neither budgets require dedicated services.
---@param character GameHandle Character handle.
---@param id GameId GameId<activity>
---@param duration TimeDuration Positive duration whose move budget fits the native integer range.
---@param options? CcbTimedActivityOptions Authorizes automatic-needs handling when the activity opts into it.
---@return CcbResult result `value` is a CcbPlatformActivityMutation.
function CcbPlatformActivitiesApi.assign_timed(character, id, duration, options) end

---Cancel the current activity through native cleanup, backlog, and resumption rules.
---@param character GameHandle Character handle.
---@return CcbResult result `value` is a CcbPlatformActivityCancellation.
function CcbPlatformActivitiesApi.cancel(character) end

---@class CcbPlatformWoundSnapshot
---@field id GameId GameId<wound>
---@field base_pain integer Pain rolled when this wound instance was created.
---@field current_pain integer Current pain after native healing attenuation.
---@field healing_time TimeDuration Total native healing duration.
---@field healing_progress TimeDuration Accumulated native healing progress.
---@field healing_fraction number Native healing fraction from zero through one.

---@class CcbPlatformWoundMutation
---@field changed boolean Whether the exact body-part wound sequence changed.
---@field before CcbPlatformWoundSnapshot[] Detached native-order snapshot before mutation.
---@field after CcbPlatformWoundSnapshot[] Detached native-order snapshot after mutation.

---@class CcbPlatformWoundsApi
local CcbPlatformWoundsApi = {}

---Read one Character's wounds on an exact current-anatomy body part.
---No nearest-part or other body-part fallback is performed.
---Wrong GameId kinds or unknown ids raise invalid_argument; handle, target,
---and missing-part failures use the returned CcbResult error.
---@param character GameHandle Character handle.
---@param body_part GameId GameId<body_part>
---@return CcbResult result `value` is a dense native-order CcbPlatformWoundSnapshot array.
function CcbPlatformWoundsApi.snapshot(character, body_part) end

---Add or worsen one typed wound on an exact body part; runtime-callback write only.
---The Wound per-part limit is authoritative; reaching it returns `changed = false`.
---The explicit body part is authoritative: direct add bypasses the Wound's natural
---damage-selection body-part eligibility.  A changed add immediately resynchronizes
---the Character's perceived-pain derived state.
---Wrong GameId kinds or unknown ids raise invalid_argument before mutation.
---@param character GameHandle Character handle.
---@param body_part GameId GameId<body_part>
---@param wound GameId GameId<wound>
---@return CcbResult result `value` is a CcbPlatformWoundMutation with detached native-order before/after arrays.
function CcbPlatformWoundsApi.add(character, body_part, wound) end

---Remove every instance of one wound type from an exact body part; runtime-callback write only.
---A changed removal immediately resynchronizes the Character's perceived-pain derived state.
---Wrong GameId kinds or unknown ids raise invalid_argument before mutation.
---@param character GameHandle Character handle.
---@param body_part GameId GameId<body_part>
---@param wound GameId GameId<wound>
---@return CcbResult result `value` has detached native-order before/after arrays; absent instances produce `changed = false`.
function CcbPlatformWoundsApi.remove(character, body_part, wound) end

---Apply the native direct wound operation to the native next-best body part; runtime-callback write only.
---This intentionally bypasses Wound per-part limits and does not call Character::apply_wound,
---so it does not trigger that method's perceived-pain resynchronization.
---Wrong GameId kinds or unknown ids raise invalid_argument before mutation.
---@param character GameHandle Character handle.
---@param body_part GameId GameId<body_part>; native next-best body-part fallback is used.
---@param wound GameId GameId<wound>
---@return CcbResult result `value` is a CcbPlatformWoundMutation with detached native-order before/after arrays.
function CcbPlatformWoundsApi.add_unbounded(character, body_part, wound) end

---Remove every matching wound directly from the native next-best body part; runtime-callback write only.
---This intentionally does not call Character::on_stat_change or resynchronize perceived pain.
---Wrong GameId kinds or unknown ids raise invalid_argument before mutation.
---@param character GameHandle Character handle.
---@param body_part GameId GameId<body_part>; native next-best body-part fallback is used.
---@param wound GameId GameId<wound>
---@return CcbResult result `value` has detached native-order before/after arrays.
function CcbPlatformWoundsApi.remove_all_direct(character, body_part, wound) end

---@class CcbMutationTypeRemoval
---@field type string Requested mutation type (a mutation's `types` membership, not its category).
---@field removed GameId[] Detached GameId<mutation> array; ordering is unspecified.
---@field removed_count integer Number of removed mutations; zero when nothing matches.

---@class CcbEffectAddOptions
---@field body_part? GameId Registered GameId<body_part>; native effects may refer to parts outside the current anatomy.
---@field permanent? boolean Defaults to false.
---@field intensity? integer Native signed int range (-2147483648 through
---2147483647); defaults to zero. Nonpositive values use native default/stacking
---rules, not a signed delta.
---@field force? boolean Bypass native immunity checks; defaults to false.

---@class CcbMoraleAddOptions
---@field duration? TimeDuration Nonnegative; defaults to one hour.
---@field decay_start? TimeDuration Nonnegative; defaults to thirty minutes.
---@field capped? boolean Defaults to false; uses native stacking rules.

---@class CcbOfferedSkills
---@field items GameId[] Detached skill ids, at most 256 entries.
---@field total integer Number of teachable skills before truncation.
---@field returned integer Number of returned ids.
---@field truncated boolean Whether additional ids were omitted.

---@class CcbSkillState
---@field practical integer Native practical skill level.
---@field practical_effective integer Effective level including native modifiers.
---@field practical_exercise_percent integer Practical exercise as a percentage.
---@field practical_exercise_raw integer Native practical exercise points.
---@field knowledge integer Native theoretical skill level.

---@class CcbSkillSetOptions
---@field practical? integer Requested practical level in 0..10.
---@field knowledge? integer Requested theoretical level in 0..10, at least the practical level.
---@field exercise_percent? integer Practical exercise percent in 0..99. Mutually exclusive with exercise_raw.
---@field exercise_raw? integer Native signed-int practical exercise points. Applies native level rollover without training or focus modifiers.

---@class CcbSkillsApi
local CcbSkillsApi = {}

---Return the Character's effective skill level for an exact live Character handle.
---The raw ID is passed to the native getter without registry validation or an extra byte limit;
---unregistered IDs retain native zero-base-level and modifier behavior.
---@param character GameHandle Exact live Character handle; never inferred from the avatar.
---@param id string Raw skill ID text; empty, embedded NUL and long strings follow native ID lookup.
---@return CcbResult result `value` is the effective numeric level from Character:get_skill_level.
function CcbSkillsApi.level(character, id) end

---@param character GameHandle Exact live Character.
---@param id GameId GameId<skill>.
---@return CcbResult result value is a detached CcbSkillState.
function CcbSkillsApi.get(character, id) end

---@param character GameHandle Exact live Character.
---@param id GameId GameId<skill>.
---@param adjustments CcbSkillSetOptions
---@return CcbResult result value contains before and after CcbSkillState snapshots.
function CcbSkillsApi.set(character, id, adjustments) end

---Assign through native Character::set_skill_level, including its practical/theory bookkeeping and native clamping.
---@param character GameHandle Exact live Character.
---@param id GameId GameId<skill>.
---@param level integer Native signed-int level; no additional Platform level cap.
---@return CcbResult result value is the resulting effective skill level.
function CcbSkillsApi.set_level(character, id, level) end

---Skills the teacher can teach this student, using the student's knowledge level.
---@param teacher GameHandle Character handle.
---@param student GameHandle Character handle; never inferred from the avatar.
---@return CcbResult result `value` is CcbOfferedSkills; stale handles return an error.
function CcbSkillsApi.offered(teacher, student) end

---@class CcbMoraleApi
local CcbMoraleApi = {}

---Add morale to the explicit Character, preserving native caps, stacking and decay.
---@param character GameHandle
---@param morale GameId GameId<morale>.
---@param bonus integer Native signed 32-bit amount.
---@param max_bonus integer Native signed 32-bit cap.
---@param options? CcbMoraleAddOptions
---@return CcbResult result `value` contains before, after and changed.
function CcbMoraleApi.add(character, morale, bonus, max_bonus, options) end

---Remove one morale type. Repeated removal has no further effect.
---@param character GameHandle
---@param morale GameId GameId<morale>.
---@return CcbResult result `value` contains before, after and changed.
function CcbMoraleApi.remove(character, morale) end

---Bionic definition field shape confirmed by current migration sources.
---Other snapshot fields are not declared here until their Lua contract is audited.
---@class CcbBionicDefinition
---@field name string Localized display name.

---@class CcbBionicsApi
local CcbBionicsApi = {}

---@param bionic GameId GameId<bionic>.
---@return CcbBionicDefinition detached definition snapshot.
function CcbBionicsApi.definition(bionic) end

---Inspect native installed count, stored power, maximum power and capacity independently.
---@param character GameHandle Exact avatar or NPC handle.
---@return CcbResult result `value` contains installed_count, power, maximum_power and has_capacity.
function CcbBionicsApi.summary(character) end

---Query one concrete bionic type; ANY is not a bionic GameId.
---@param character GameHandle
---@param bionic GameId GameId<bionic>.
---@return CcbResult result `value` is boolean.
function CcbBionicsApi.has(character, bionic) end

---Grant directly through native Character rules, including storage capacity and duplicates.
---@param character GameHandle
---@param bionic GameId GameId<bionic>.
---@return CcbResult result `value` contains changed, uid and count.
function CcbBionicsApi.grant(character, bionic) end

---Remove the first matching native instance; absent types are harmless.
---@param character GameHandle
---@param bionic GameId GameId<bionic>.
---@return CcbResult result `value` contains changed and count.
function CcbBionicsApi.remove_type(character, bionic) end

---Explicit present empty value. Unlike nil it occupies a table/state key.
---Compare with services.types.null; tostring yields the empty string.
---@class NullValue

---@class CcbTypesApi
---@field null NullValue Immutable empty value retained across scalar payloads and saves.
local CcbTypesApi = {}

---Construct a typed ID; use is_valid() to inspect whether its definition exists.
---@param kind string Supported native ID kind.
---@param value string Stable ID text.
---@return GameId
function CcbTypesApi.id(kind, value) end

---@return string[] Supported native ID kinds.
function CcbTypesApi.id_kinds() end

---@class CcbVariableReadValue
---@field exists boolean Whether the requested variable is present.
---@field value? any Stored value; empty array slots use NullValue. Top-level empty and missing values are nil; use exists to distinguish.

---@class CcbVariableReadResult: CcbResult
---@field value? CcbVariableReadValue

---@class CcbVariableMutationOptions
---@field include_before? boolean Include the prior value in the result (default true). False omits `value.before` and skips converting the prior value to Lua.

---@class CcbVariablesApi
---Native-backed actor/item/vehicle/global storage preserves full byte sequences for top-level strings, including NUL.
---Top-level numeric writes preserve native IEEE doubles, including signed zero, infinity and NaN.
---Nested array strings and callback-context writes retain bounded diag-value conversion; native copy stays direct.
local CcbVariablesApi = {}

---@class CcbVariableCopyValue
---@field source_exists boolean
---@field destination_existed boolean

---@class CcbVariableCopyResult: CcbResult
---@field value? CcbVariableCopyValue

---Copy native values without converting arrays, nulls, coordinates, or full-length strings through Lua.
---Both owners are validated before mutation; missing sources write a stored empty value.
---An active write callback is required. Use nil owners for the global variable store.
---@param source_owner GameHandle|nil
---@param source_key string Native GameHandle/global storage key; callback-context key limits do not apply.
---@param destination_owner GameHandle|nil
---@param destination_key string Native GameHandle/global storage key; callback-context key limits do not apply.
---@return CcbVariableCopyResult
function CcbVariablesApi.copy(source_owner, source_key, destination_owner, destination_key) end

---@param character GameHandle Explicit live variable-owning actor.
---@param key string Native actor/item/vehicle storage key; callback-context key limits do not apply.
---@return CcbVariableReadResult
function CcbVariablesApi.get(character, key) end

---Write phases and an active callback are required for variable mutations.
---Actor/global nil writes store an empty native value with exists=true; remove deletes the key.
---@param character GameHandle Explicit live variable-owning actor.
---@param key string Native actor/item/vehicle storage key; callback-context key limits do not apply.
---@param value boolean|number|string|TripointCoord|NullValue|any[]|nil
---Top-level native strings preserve all bytes; strings in arrays remain bounded.
---Top-level numbers preserve IEEE double values, including infinity and NaN.
---@param options CcbVariableMutationOptions?
---@return CcbResult result `value` contains existed and after; before is present by default and omitted when include_before=false.
function CcbVariablesApi.set(character, key, value, options) end

---Store a native Character string and emit its variable-changed event during a writable callback.
---@param character GameHandle Exact live Character.
---@param key string Raw native storage key.
---@param value string
function CcbVariablesApi.set_string_notifying(character, key, value) end

---@param character GameHandle
---@param key string Native actor/item/vehicle storage key; callback-context key limits do not apply.
---@param options CcbVariableMutationOptions?
---@return CcbResult result `value` contains removed; before is present by default and omitted when include_before=false.
function CcbVariablesApi.remove(character, key, options) end

---@param key string Native global storage key; callback-context key limits do not apply.
---@return CcbVariableReadResult
function CcbVariablesApi.get_global(key) end

---@class CcbVariableStringReadValue
---@field exists boolean Whether the selected storage key is present.
---@field value? string Native string value; stored empty or incompatible values return the native empty string, while missing keys return nil.

---@class CcbVariableStringReadResult: CcbResult
---@field value? CcbVariableStringReadValue

---Read the native string type directly without converting the full stored value through Lua.
---Preserves native legacy-string conversion and type-mismatch diagnostics; array snapshot limits do not apply.
---@param key string Native global storage key; full byte sequences are preserved.
---@return CcbVariableStringReadResult
function CcbVariablesApi.get_global_string(key) end

---Read the string type of a callback data slot, preserving missing versus explicit NullValue.
---Strings retain all bytes. Numbers/booleans, arrays and absolute map-square coordinates emit the
---same native diag_value string-type diagnostic and return an empty string; NullValue is empty without a diagnostic.
---Only the outer storage type is queried: Lua tables are array-typed here, and their contents are not copied or validated.
---@param context table<string, any>|nil Callback data; nil means all keys are missing.
---@param key string Raw storage key; empty, long, control and embedded-NUL bytes are allowed.
---@return CcbVariableStringReadResult
function CcbVariablesApi.get_context_string(context, key) end

---Read an actor, item, or vehicle variable as the native string type without converting the full stored value through Lua.
---Preserves native legacy-string conversion and type-mismatch diagnostics; array snapshot limits do not apply.
---@param owner GameHandle Creature, item, or vehicle variable owner.
---@param key string Native storage key; full byte sequences are preserved.
---@return CcbVariableStringReadResult
function CcbVariablesApi.get_string(owner, key) end

---@class CcbVariableNumberReadValue
---@field exists boolean Whether the selected native storage key is present.
---@field value? number Native numeric read; explicit empty values yield zero, missing keys yield nil.

---@class CcbVariableNumberReadResult: CcbResult
---@field value? CcbVariableNumberReadValue

---@class CcbVariableNumberReadOptions
---@field strict? boolean Default false. True returns a variable_type_mismatch error for incompatible stored types, preserving valid zero and missing keys.

---Read the native numeric type directly, including legacy conversion and type diagnostics.
---A stored incompatible type emits its native diagnostic and yields zero; no array snapshot limits apply.
---With strict=true, incompatible types return a structured error instead of emitting a type diagnostic and yielding zero.
---Legacy conversion retains native caching and diagnostics in either mode.
---@param key string Raw native global key.
---@param options? CcbVariableNumberReadOptions
---@return CcbVariableNumberReadResult
function CcbVariablesApi.get_global_number(key, options) end

---Read the numeric type of a callback slot. Boolean values use native numeric storage (1 or 0).
---NullValue yields zero without a diagnostic; strings, arrays and absolute map-square coordinates
---emit the native type diagnostic and yield zero. Array contents are not traversed.
---With strict=true, incompatible types return variable_type_mismatch without traversing array contents or emitting a type diagnostic.
---@param context table<string, any>|nil
---@param key string Raw key, including empty, long and embedded-NUL bytes.
---@param options? CcbVariableNumberReadOptions
---@return CcbVariableNumberReadResult
function CcbVariablesApi.get_context_number(context, key, options) end

---Read an actor, item or vehicle variable directly as a native number, retaining handle validation.
---Strict reads distinguish type errors from zero/missing; handle errors remain their original error codes.
---@param owner GameHandle
---@param key string Raw native storage key.
---@param options? CcbVariableNumberReadOptions
---@return CcbVariableNumberReadResult
function CcbVariablesApi.get_number(owner, key, options) end

---@class CcbVariableTripointReadValue
---@field exists boolean Whether the selected native storage key is present.
---@field value? TripointCoord Native absolute map-square coordinate; missing keys yield nil.

---@class CcbVariableTripointReadResult: CcbResult
---@field value? CcbVariableTripointReadValue

---Read a stored Native coordinate, retaining legacy-string conversion and type-mismatch diagnostics.
---Explicit empty values yield the native zero coordinate; incompatible values yield zero with their native diagnostic.
---Ordinary strings are not parsed as legacy coordinates; unrelated arrays are not traversed or snapshotted.
---@param owner GameHandle Creature, item or vehicle variable owner; retains handle lifetime checks.
---@param key string Raw native key; empty, long and embedded-NUL bytes are supported.
---@return CcbVariableTripointReadResult
function CcbVariablesApi.get_tripoint(owner, key) end

---Read a Native global coordinate with the same conversion, presence and diagnostics as get_tripoint.
---@param key string Raw native global storage key.
---@return CcbVariableTripointReadResult
function CcbVariablesApi.get_global_tripoint(key) end

---Read only the coordinate type of a callback slot; accepted coordinates must be absolute map squares.
---NullValue yields zero without a diagnostic. Numeric/boolean, string and table values emit the Native type diagnostic
---and yield zero. Tables are queried as the Native array type without traversing their contents.
---@param context table<string, any>|nil Nil means all keys are missing.
---@param key string Raw callback storage key.
---@return CcbVariableTripointReadResult
function CcbVariablesApi.get_context_tripoint(context, key) end

---@param key string Native global storage key; callback-context key limits do not apply.
---@param value boolean|number|string|TripointCoord|NullValue|any[]|nil
---Top-level native strings preserve all bytes; strings in arrays remain bounded.
---Top-level numbers preserve IEEE double values, including infinity and NaN.
---@param options CcbVariableMutationOptions?
---@return CcbResult result `value` contains existed and after; before is present by default and omitted when include_before=false.
function CcbVariablesApi.set_global(key, value, options) end

---@param key string Native global storage key; callback-context key limits do not apply.
---@param options CcbVariableMutationOptions?
---@return CcbResult result `value` contains removed; before is present by default and omitted when include_before=false.
function CcbVariablesApi.remove_global(key, options) end

---For u/npc scope the supplied actor is the owner; scope does not select a dialogue participant.
---Optional participants select alpha for u and beta for npc, including indirect references.
---When supplied, an absent participant means missing; otherwise actor remains the explicit owner.
---All lookup keys, including callback context and var references, use raw native string semantics.
---Empty, long, ASCII-control and embedded-NUL keys are allowed, including indirect targets.
---@param context table<string, any>|nil Callback data for context/var references.
---@param actor GameHandle|nil Explicit owner for actor references.
---@param scope 'u'|'npc'|'global'|'context'|'var'
---@param key string Raw native storage key for the selected scope.
---@return CcbVariableReadResult
---@param participants {alpha: GameHandle?, beta: GameHandle?}?
function CcbVariablesApi.resolve(context, actor, scope, key, participants) end

---For context scope, nil clears the entry; services.types.null retains an empty value.
---resolve returns exists=true,value=nil for that explicit empty value.
---Native u/npc/global targets, including var-indirection targets ending there, preserve top-level string bytes.
---Context writes and nested array strings retain the existing bounded diag-value conversion.
---All lookup keys, including callback context and var references, use raw native string semantics.
---Empty, long, ASCII-control and embedded-NUL keys are allowed, including indirect targets.
---When include_before is false, the prior snapshot is omitted for every scope, including context.
---@param context table<string, any>|nil
---@param actor GameHandle|nil Explicit owner, including indirect actor references.
---@param scope 'u'|'npc'|'global'|'context'|'var'
---@param key string Raw native storage key for the selected scope.
---@param value boolean|number|string|TripointCoord|NullValue|any[]|nil
---@return CcbResult result `value` contains existed and after; before is present by default and omitted when include_before=false.
---@param participants {alpha: GameHandle?, beta: GameHandle?}? Same participant selection as resolve.
---@param options CcbVariableMutationOptions? Same snapshot behavior as set/remove. If passing options without participants, pass nil for participants.
function CcbVariablesApi.set_resolved(context, actor, scope, key, value, participants, options) end

---@class CcbEffectRelatedIdPage
---@field items GameId[] Detached related IDs.
---@field total integer
---@field returned integer
---@field truncated boolean

---@class CcbEffectResistanceIds
---@field mutations CcbEffectRelatedIdPage
---@field effects CcbEffectRelatedIdPage

---@class CcbEffectSnapshot
---@field id GameId GameId<effect>.
---@field name string
---@field description string
---@field short_description string
---@field mod_source string
---@field uses_body_part_description boolean
---@field duration TimeDuration
---@field maximum_duration TimeDuration
---@field start_time TimePoint
---@field intensity integer
---@field maximum_intensity integer
---@field maximum_effective_intensity integer
---@field effective_intensity integer
---@field permanent boolean
---@field impairs_movement boolean
---@field harmful_cough boolean
---@field duration_add_percent integer
---@field intensity_add integer
---@field intensity_duration TimeDuration
---@field body_part? GameId GameId<body_part>; absent for an unqualified effect.
---@field resisted_by CcbEffectResistanceIds
---@field blocks_effects CcbEffectRelatedIdPage

---@class CcbEffectSnapshotResult: CcbResult
---@field value? CcbEffectSnapshot

---@class CcbEffectsApi
local CcbEffectsApi = {}

---Apply an effect through native Creature rules. Nonpositive duration is preserved;
---it still applies immediately and expires when native effect processing runs.
---@param creature GameHandle Exact live Creature handle; Character or monster.
---@param effect GameId
---@param duration TimeDuration Native signed int turn range
---(-2147483648 through 2147483647); effect definition applies its own maximum duration.
---@param options? CcbEffectAddOptions
---@return CcbResult
function CcbEffectsApi.add(creature, effect, duration, options) end

---Inspect one effect on the explicit Creature; compose any-of queries with Lua `or`.
---@param creature GameHandle Exact live Creature handle; Character or monster.
---@param effect GameId
---@param body_part? GameId Registered part ID; current anatomy membership is not required. Omit to use native bp_null lookup, which matches effects on any body part.
---@param intensity? number Finite minimum intensity from -1000000 through 1000000.
---@return CcbResult result `value` is boolean.
function CcbEffectsApi.has(creature, effect, body_part, intensity) end

---Inspect the effect for one exact body part. Omit the part for whole-body effects.
---@param creature GameHandle Exact live Creature handle.
---@param effect GameId GameId<effect>. Unknown effect IDs count as absent.
---@param body_part? GameId GameId<body_part>.
---@return CcbResult result `value` is native intensity or nil if absent.
function CcbEffectsApi.exact_intensity(creature, effect, body_part) end

---Read a detached effect snapshot. Absence returns not_found; other failures must not be treated as absence.
---@param creature GameHandle Exact live Creature handle; Character or monster.
---@param effect GameId GameId<effect>.
---@param body_part? GameId Registered part ID; current anatomy membership is not required. Omit for native unqualified lookup.
---@return CcbEffectSnapshotResult
function CcbEffectsApi.get(creature, effect, body_part) end

---Remove an effect by native body-part semantics; bp_null removes all instances.
---@param creature GameHandle Exact live Creature handle; Character or monster.
---@param effect GameId
---@param body_part? GameId Registered part ID; need not match current anatomy. Omit to use native bp_null, which removes all instances.
---@return CcbResult result `value` is whether any instance was removed.
function CcbEffectsApi.remove(creature, effect, body_part) end

---@class CcbProficienciesApi
end
local CcbProficienciesApi = {}

---@param id GameId GameId<proficiency>.
---@return table Definition snapshot with time_to_learn as TimeDuration.
function CcbProficienciesApi.definition(id) end

---@param character GameHandle Exact live Character.
---@param id GameId GameId<proficiency>.
---@return CcbResult result The state snapshot in value includes practiced and remaining as TimeDuration.
function CcbProficienciesApi.get(character, id) end

---Write the native practiced time directly. A negative time removes the proficiency.
---At or beyond the learning threshold, the engine clears partial progress and tries to learn it with native prerequisites.
---@param character GameHandle Exact live Character.
---@param id GameId GameId<proficiency>.
---@param progress TimeDuration Native signed turn range.
---@return CcbResult result The before and after proficiency snapshots are in value.
function CcbProficienciesApi.set_practiced_time(character, id, progress) end

---Read whether an exact Character knows a proficiency using native ID-text lookup.
---Unknown IDs return false, matching Character::has_proficiency; no registry lookup is required.
---@param character GameHandle Exact live Character handle.
---@param id_text string Raw native proficiency ID text without GameId validation.
---@return CcbResult result `value` is boolean.
function CcbProficienciesApi.has_id_text(character, id_text) end

---@class CcbMutationsApi
do
local CcbMutationsApi = {}

---@class CcbMutationDefinitionQuery
---@field offset? integer
---@field limit? integer
---@field order? "id"|"native" Default id; native preserves the loaded mutation registry order.

---Read detached mutation definitions in pages, optionally preserving native registry order.
---@param options? CcbMutationDefinitionQuery
---@return table page Contains items, total, offset, limit, returned and has_more; each item has a mutation GameId in id.
function CcbMutationsApi.definitions(options) end

---Read whether the explicit Character has a mutation; compose multiple queries with Lua `or`.
---@param character GameHandle Exact avatar or NPC handle.
---@param mutation GameId GameId<mutation>.
---@return CcbResult result `value` is boolean.
function CcbMutationsApi.has(character, mutation) end

---Read a Character's mutation cache by the exact native ID text used by
---native `has_trait` and `has_any_trait` predicates.
---Unknown text returns false like Character::has_trait.
---Long and control-containing text is passed through unchanged.
---@param character GameHandle Exact avatar or NPC handle.
---@param id_text string Raw native mutation ID text; no GameId length or character validation is applied.
---@return CcbResult result `value` is boolean.
function CcbMutationsApi.has_id_text(character, id_text) end

---Count native mutation-category entries. With owned_only, count the Character's held mutations.
---@param character GameHandle Exact avatar or NPC handle.
---@param category GameId GameId<mutation_category>.
---@param count_type? "POSITIVE"|"NEGATIVE"|"ALL" Defaults to ALL.
---@param owned_only? boolean Count currently held mutations rather than all entries in the category; defaults to false.
---@return CcbResult result `value` is the native mutation count.
function CcbMutationsApi.category_count(character, category, count_type, owned_only) end

---Check a mutation's visibility to the explicit observer, including the native visibility threshold.
---@param observed GameHandle Character whose mutation is inspected.
---@param observer GameHandle Character performing the observation.
---@param mutation GameId GameId<mutation>.
---@return CcbResult result `value` is boolean.
function CcbMutationsApi.is_visible_to(observed, observer, mutation) end

---Read the explicit Character's current purifiability, including intrinsic overrides.
---This is not the static mutation definition's purifiable flag.
---@param character GameHandle Exact avatar or NPC handle.
---@param mutation GameId GameId<mutation>.
---@return CcbResult result `value` is boolean; stale handles return an error envelope.
function CcbMutationsApi.is_purifiable(character, mutation) end

---Read purifiability with the exact native ID text used by EOC conditions.
---Unknown text returns false; long and control-containing text passes through unchanged.
---This includes the definition flag and the Character's intrinsic override.
---@param character GameHandle Exact avatar or NPC handle.
---@param id_text string Raw native mutation ID text, without GameId validation.
---@return CcbResult result `value` is boolean; stale handles return an error envelope.
function CcbMutationsApi.is_purifiable_id_text(character, id_text) end

---Set a present mutation's intrinsic purifiability override; runtime-callback write only.
---Absent mutations are unchanged. The definition's own non-purifiable flag still applies.
---@param character GameHandle Exact avatar or NPC handle.
---@param mutation GameId GameId<mutation>.
---@param purifiable boolean
---@return CcbResult result `value` contains present, before, after and changed booleans.
function CcbMutationsApi.set_purifiable(character, mutation, purifiable) end

---Grant a new permanent mutation without clearing other mutations sharing its types.
---An existing mutation returns already_present; success emits gains_mutation.
---@param character GameHandle Exact avatar or NPC handle; runtime-callback write only.
---@param mutation GameId GameId<mutation>.
---@param variant? string Optional known variant id.
---@return CcbResult result `value` is a detached mutation state snapshot.
function CcbMutationsApi.grant(character, mutation, variant) end

---Replace other mutations sharing any type, then apply the requested mutation using native set semantics.
---Keeps base-trait bookkeeping and adds no gain/loss events; native hooks still apply.
---@param character GameHandle Exact avatar or NPC handle; runtime-callback write only.
---@param mutation GameId GameId<mutation>.
---@param variant? string Native variant selection; unknown or omitted variants use native fallback.
---@return CcbResult result `value` contains present and variant.
function CcbMutationsApi.replace(character, mutation, variant) end

---Clear native mutation state, retaining base-trait bookkeeping and adding no loss event.
---An absent mutation is accepted; native unset hooks and cache updates still run as applicable.
---@param character GameHandle Exact avatar or NPC handle; runtime-callback write only.
---@param mutation GameId GameId<mutation>.
---@return CcbResult result `value` contains existed, present and base_trait.
function CcbMutationsApi.erase(character, mutation) end

---Remove a permanent mutation and synchronize base-trait bookkeeping and native events.
---An absent permanent mutation returns not_permanent. This is not legacy unset_mutation semantics.
---@param character GameHandle Exact avatar or NPC handle; runtime-callback write only.
---@param mutation GameId GameId<mutation>.
---@return CcbResult result `value` contains the removed snapshot and remaining present flag.
function CcbMutationsApi.remove(character, mutation) end

---Invoke the native activation/deactivation action, including repeat costs, transforms and callbacks.
---Does not require a permanent or activatable trait. The native action may create cached mutation state.
---@param character GameHandle Exact avatar or NPC handle; runtime-callback write only.
---@param mutation GameId GameId<mutation>.
---@param active boolean true invokes activation; false invokes deactivation.
---@return CcbResult result `value` contains resulting present and active flags.
function CcbMutationsApi.invoke_activation(character, mutation, active) end

---Request an activatable permanent mutation's state, skipping an already-satisfied state.
---Not-permanent or non-activatable mutations return errors; accepted indicates the resulting state.
---@param character GameHandle Exact avatar or NPC handle; runtime-callback write only.
---@param mutation GameId GameId<mutation>.
---@param active boolean
---@return CcbResult result `value` contains before, after, requested, accepted and present.
---@param retrigger? boolean Invoke activation/deactivation again even if already in the requested state; defaults to false. Repeated calls may consume resources or run callbacks.
function CcbMutationsApi.set_active(character, mutation, active, retrigger) end

---Remove all mutations of a category using native unset semantics, without purifier downgrades.
---@param character GameHandle Exact avatar or NPC handle; runtime-callback write only.
---@param category GameId Valid GameId<mutation_category>.
---@return CcbResult result `value` contains category, removed GameId<mutation>[] and removed_count.
function CcbMutationsApi.remove_category(character, category) end

---Invoke native random mutation selection for the explicit Character.
---@param character GameHandle Exact avatar or NPC handle; runtime-callback write only.
---@param true_random_chance? integer Non-negative chance from 0 through 1000000; defaults to 0.
---@param use_vitamins? boolean Defaults to true.
---@return CcbResult result `value` contains changed, before_count and after_count.
function CcbMutationsApi.mutate(character, true_random_chance, use_vitamins) end

---Invoke native category mutation selection for the explicit Character.
---@param character GameHandle Exact avatar or NPC handle; runtime-callback write only.
---@param category? GameId GameId<mutation_category>; nil selects any category.
---@param use_vitamins? boolean Defaults to true.
---@param true_random? boolean Defaults to false.
---@return CcbResult result `value` contains changed, before_count and after_count.
function CcbMutationsApi.mutate_category(character, category, use_vitamins, true_random) end

---Mutate the explicit Character toward a permanent mutation using native rules.
---@param character GameHandle Exact avatar or NPC handle; runtime-callback write only.
---@param mutation GameId Valid GameId<mutation>.
---@param category? GameId Optional GameId<mutation_category>; nil uses native default category selection.
---@param use_vitamins? boolean Defaults to true.
---@return CcbResult result `value` contains changed, before_count, after_count and accepted.
function CcbMutationsApi.mutate_towards(character, mutation, category, use_vitamins) end

---Remove all mutations of a type from the explicit avatar or NPC; runtime-callback write only.
---Uses native unset semantics, without purifier downgrades or restoring prerequisites.
---Unknown types succeed with an empty result. Invalid types raise invalid_argument;
---expired, wrong-kind or stale handles return the normal GameHandle error envelope.
---@param character GameHandle Exact Character handle.
---@param mutation_type string Nonempty, NUL-free mutation type, at most 256 bytes.
---@return CcbResult result `value` is CcbMutationTypeRemoval.
function CcbMutationsApi.remove_type(character, mutation_type) end

---@class CcbPlatformBionicsApi: CcbBionicsApi
local CcbPlatformBionicsApi = {}

---@class CcbPlatformBionicSummary
---@field installed_count integer Number of installed bionic instances; power-storage capacity may exist without an instance.
---@field power UnitValue Current bionic energy.
---@field maximum_power UnitValue Maximum bionic energy.
---@field has_capacity boolean Whether maximum bionic energy is greater than zero.

---Read composable installed-count and power-capacity facts without a paginated instance scan.
---@param character GameHandle Character handle.
---@return CcbResult result `value` is a CcbPlatformBionicSummary.
function CcbPlatformBionicsApi.summary(character) end

---Grant a bionic through native gameplay rules without an inspection-list limit.
---@param character GameHandle Character handle.
---@param id GameId GameId<bionic>
---@return CcbResult result `value.changed` reports whether the character gained instances.
function CcbPlatformBionicsApi.grant(character, id) end

---Remove the first matching bionic instance through native gameplay rules.
---@param character GameHandle Character handle.
---@param id GameId GameId<bionic>
---@return CcbResult result `value.changed` reports whether an instance was removed.
function CcbPlatformBionicsApi.remove_type(character, id) end

---@class CcbRecipeQueryOptions
---@field offset? integer Non-negative bounded page offset.
---@field limit? integer Positive bounded page size.
---@field batch? integer Positive native crafting batch.
---@field include_obsolete? boolean
---@field known? boolean
---@field craftable? boolean
---@field skill? GameId GameId<skill>
---@field result? GameId GameId<item>
---@field flag? string

---@class CcbRecipePage
---@field items table
---@field total integer
---@field offset integer
---@field limit integer
---@field returned integer
---@field has_more boolean
---@field batch integer

---@class CcbRequirementQueryOptions
---@field offset? integer Non-negative bounded page offset.
---@field limit? integer Positive bounded page size.
---@field batch? integer Positive native crafting batch.

---@class CcbRecipesApi
local CcbRecipesApi = {}

---@class CcbCraftingStartValue
---@field recipe GameId GameId<recipe>
---@field batch integer
---@field continue_while_possible boolean
---@field craft_activity_active boolean
---@field activity? GameId GameId<activity>

---@class CcbCraftingStartResult: CcbResult
---@field value? CcbCraftingStartValue

---@class CcbCraftingApi
local CcbCraftingApi = {}

---@param character GameHandle Exact avatar; NPC crafting uses activities.assign_npc_job.
---@param recipe GameId GameId<recipe> currently available to the avatar.
---@param batch? integer 1..1000; defaults to 1.
---@param continue_while_possible? boolean Defaults to false.
---@return CcbCraftingStartResult result Native component selection may open prompts or be cancelled; the value reports the resulting activity.
function CcbCraftingApi.start(character, recipe, batch, continue_while_possible) end

---@class CcbRequirementsApi
end
local CcbRequirementsApi = {}

---@class CcbPlatformRecipesApi: CcbRecipesApi
do
local CcbPlatformRecipesApi = {}

---All recipe availability queries require an exact Character handle; no avatar fallback.
---@param character GameHandle Exact live Character used for inventory/skill availability.
---@param options? CcbRecipeQueryOptions
---@return CcbResult result `value` is a CcbRecipePage.
function CcbPlatformRecipesApi.list(character, options) end
---@param character GameHandle Exact live Character used for inventory/skill availability.
---@param options? CcbRecipeQueryOptions
---@return CcbResult result `value` is a CcbRecipePage.
function CcbPlatformRecipesApi.all(character, options) end
---@param skill GameId GameId<skill>
---@param character GameHandle Exact live Character used for availability.
---@param options? CcbRecipeQueryOptions
---@return CcbResult result `value` is a CcbRecipePage.
function CcbPlatformRecipesApi.by_skill(skill, character, options) end
---@param flag string Bounded native recipe flag.
---@param character GameHandle Exact live Character used for availability.
---@param options? CcbRecipeQueryOptions
---@return CcbResult result `value` is a CcbRecipePage.
function CcbPlatformRecipesApi.by_flag(flag, character, options) end
---@param character GameHandle Exact live Character used for availability.
---@param id GameId GameId<recipe>
---@param batch? integer
---@return CcbResult result `value` is a detached recipe snapshot.
function CcbPlatformRecipesApi.get(character, id, batch) end
---@param id GameId GameId<recipe>
---@param flag string
---@return boolean
function CcbPlatformRecipesApi.has_flag(id, flag) end

---@param character GameHandle Exact live Character used for inventory/skill availability.
---@param options? CcbRequirementQueryOptions
---@return CcbResult result `value` is a bounded requirement page.
function CcbRequirementsApi.list(character, options) end
---@param character GameHandle Exact live Character used for inventory/skill availability.
---@param id string
---@param batch? integer
---@return CcbResult result `value` is a detached requirement snapshot or nil.
function CcbRequirementsApi.get(character, id, batch) end
---@param character GameHandle Exact live Character used for inventory/skill availability.
---@param id GameId GameId<recipe>
---@param batch? integer
---@return CcbResult result `value` is a detached requirement snapshot.
function CcbRequirementsApi.for_recipe(character, id, batch) end

---Query learned knowledge rather than temporary book/helper availability.
---@param character GameHandle Character handle.
---@param id GameId GameId<recipe>
---@return CcbResult result `value` is true only when the Character knows this recipe.
function CcbPlatformRecipesApi.knows(character, id) end

---Teach a recipe through native character rules, including `never_learn` policy.
---@param character GameHandle Character handle.
---@param id GameId GameId<recipe>
---@return CcbResult result `value.changed` reports whether learned state changed; `value.known` is the resulting state.
function CcbPlatformRecipesApi.learn(character, id) end

---Forget one learned recipe through native character rules.
---@param character GameHandle Character handle.
---@param id GameId GameId<recipe>
---@return CcbResult result `value.changed` reports whether learned state changed; `value.known` is the resulting state.
function CcbPlatformRecipesApi.forget(character, id) end

---@class CcbPlatformRecipeCategoryForget
---@field changed boolean Whether at least one learned recipe was forgotten.
---@field forgotten_count integer Number of learned recipes removed.
---@field known_before integer Learned-recipe count before removal.
---@field known_after integer Learned-recipe count after removal.
---@field category GameId GameId<crafting_category> used for selection.
---@field subcategory? string Optional native subcategory selector.

---Forget every learned recipe in one category, optionally narrowed to a subcategory.
---This does not enumerate or mutate recipes available only from books, helpers, or other temporary sources.
---Native CSC_ALL/FAVORITE/RECENT/HIDDEN selectors retain their engine selection rules.
---@param character GameHandle Character handle.
---@param category GameId GameId<crafting_category>
---@param subcategory? string Native subcategory id; omitted or empty selects the whole category.
---@return CcbResult result `value` is a CcbPlatformRecipeCategoryForget.
function CcbPlatformRecipesApi.forget_category(character, category, subcategory) end

---@class CcbTechniqueIdPage
---@field items GameId[]
---@field total integer
---@field returned integer
---@field truncated boolean

---@class CcbTechniqueFlagPage
---@field items string[]
---@field total integer
---@field returned integer
---@field truncated boolean

---@class CcbTechniqueDefinitionSnapshot
---@field cooldown_seconds number Base manual-activation cooldown in game seconds.
---@field dynamic_cooldown boolean Whether a cooldown-duration handler is attached.
---@field target_mode 'creature'|'position' Native targeting mode.
---@field id GameId GameId<martial_art_technique>.
---@field name string Localized technique name.
---@field description string Complete native rule description.
---@field flavor_description string Localized authored short description, without generated rule text.
---@field goal string
---@field avatar_message string
---@field npc_message string
---@field defensive boolean
---@field side_switch boolean
---@field dummy boolean
---@field critical_only boolean
---@field critical_compatible boolean
---@field reach_only boolean
---@field reach_compatible boolean
---@field dodge_counter boolean
---@field block_counter boolean
---@field miss_recovery boolean
---@field grab_break boolean
---@field disarms boolean
---@field take_weapon boolean
---@field needs_ammo boolean
---@field wall_adjacent boolean
---@field weight integer
---@field repeat_min integer
---@field repeat_max integer
---@field down_duration integer
---@field stun_duration integer
---@field knockback_distance integer
---@field knockback_spread number
---@field knockback_follow boolean
---@field area string
---@field flags CcbTechniqueFlagPage
---@field attack_vectors CcbTechniqueIdPage GameId<attack_vector> entries.
---@field eocs CcbTechniqueIdPage Native attached condition identifiers; not a Lua authoring interface.
---@field manual_activation boolean Whether the player may select the technique as an active attack.
---@field cooldown_turns integer Configured per-technique cooldown in game turns.
---@field conditional_activation boolean Whether a Lua activation policy is attached.
---@field grapple_action string Empty for non-grappling techniques; otherwise hold, drag or throw.
---@field grapple_power integer Configured leverage percentage.
---@field grapple_stamina integer Configured base stamina requirement.
---@field grapple_cooldown_turns integer Shared action cooldown in game turns.
---@field scripted_grapple boolean Whether a Lua grapple plan is attached.
---@class CcbMartialArtsApi
local CcbMartialArtsApi = {}

---Read the selected native style, including the force-unarmed rule used by weapon predicates.
---@param character GameHandle Character handle.
---@return CcbResult result `value.force_unarmed` is the selected style's native value.
function CcbMartialArtsApi.current(character) end

---@class CcbPlatformMartialArtsApi: CcbMartialArtsApi
local CcbPlatformMartialArtsApi = {}

---@class CcbTechniqueCooldownPayload
---The handler returns exactly one finite number in 0..86400 game seconds, rounded up. Missing, erroring, or invalid handlers use the base cooldown. Duration handlers should be side-effect-free.
---@field technique_id string
---@field character GameHandle Typed character handle.
---@field weapon_id string Empty when unarmed.
---@field base_cooldown_seconds number

---@class CcbTechniqueState
---@field id GameId GameId<martial_art_technique>.
---@field available boolean Whether native and Lua activation requirements permit starting now; target checks are separate.
---@field reason string Localized unavailability reason, empty when available.
---@field base_cooldown_seconds number
---@field remaining_seconds number Read-only remaining cooldown, derived from native calendar time.

---Read detached character-specific availability without invoking a cooldown-duration handler.
---@param character GameHandle
---@param id GameId GameId<martial_art_technique>.
---@return CcbResult result `value` is CcbTechniqueState.
function CcbPlatformMartialArtsApi.technique_state(character, id) end

---Read a detached native technique definition, including short and complete descriptions.
---@param id GameId GameId<martial_art_technique>.
---@return CcbTechniqueDefinitionSnapshot
function CcbPlatformMartialArtsApi.technique_definition(id) end

---Read the native technique name, translated at each call.
---Unknown IDs retain the native factory diagnostic and fallback definition.
---@param id string Raw technique ID; empty, NUL-containing and long IDs are not prevalidated.
---@return string name Localized authored name.
function CcbPlatformMartialArtsApi.technique_name(id) end

---Read the native authored short description, translated at each call.
---Unknown IDs retain the native factory diagnostic and fallback definition.
---@param id string Raw technique ID; empty, NUL-containing and long IDs are not prevalidated.
---@return string description Localized authored short text, without generated rule text.
function CcbPlatformMartialArtsApi.technique_description(id) end


---Learn one martial-art style without coupling the mutation to presentation.
---Uses the native effect's typed-id storage semantics; registry presence is not checked.
---@param character GameHandle Character handle.
---@param id GameId GameId<martial_art>
---@return CcbResult result `value.changed` reports whether known state changed; `value.known` is the resulting state.
function CcbPlatformMartialArtsApi.learn(character, id) end

---Forget one martial-art style through the character's native style collection.
---Uses the native effect's typed-id matching semantics; registry presence is not checked.
---@param character GameHandle Character handle.
---@param id GameId GameId<martial_art>
---@return CcbResult result `value.changed` reports whether known state changed; `value.known` is the resulting state.
function CcbPlatformMartialArtsApi.forget(character, id) end

---@class CcbPlatformMoraleOptions
---@field duration? TimeDuration Non-negative; defaults to one hour.
---@field decay_start? TimeDuration Non-negative; defaults to thirty minutes.
---@field capped? boolean Defaults to false.

---@class CcbPlatformMoraleApi
local CcbPlatformMoraleApi = {}

---Add or combine one typed morale instance through native stacking rules.
---@param character GameHandle Character handle.
---@param id GameId GameId<morale>
---@param bonus integer
---@param max_bonus integer
---@param options? CcbPlatformMoraleOptions
---@return CcbResult result `value.before` and `value.after` are the matching net bonuses.
function CcbPlatformMoraleApi.add(character, id, bonus, max_bonus, options) end

---Remove all item-specific variants of one morale type.
---@param character GameHandle Character handle.
---@param id GameId GameId<morale>
---@return CcbResult result `value.before` and `value.after` are the matching net bonuses; `value.changed` reports whether they differ.
function CcbPlatformMoraleApi.remove(character, id) end

---@class CcbPlatformRandomApi: CcbRandomApi
end
local CcbPlatformRandomApi = {}

---@alias CcbProgressionKind 'mutation'|'spell'|'recipe'|'bionic'

---@class CcbProgressionGrantMissingResult
---@field granted boolean True when one missing candidate was selected and its native setter was invoked.
---@field id? GameId Selected typed id; present only when granted is true.
---@field name? string Native display name for the selected candidate; present only when granted is true.

---@class CcbPlatformProgressionApi
do
local CcbPlatformProgressionApi = {}

---Select one missing progression entry with the native global game RNG and invoke its native setter.
---Filtering follows native talker has_* checks; for recipes this means learned recipes, not recipes merely available from books/groups.
---The input must be a dense ordered list of 1..64 valid GameIds of the requested kind, each at most 256 UTF-8 bytes.
---Duplicate IDs remain separate weighted rows. If every candidate is already present, returns granted=false without drawing.
---Otherwise consumes exactly one native rng(0, n-1) draw, including when only one missing row remains.
---@param character GameHandle Live Character handle.
---@param kind CcbProgressionKind
---@param ids GameId[] Dense ordered list of same-kind typed IDs; duplicate rows contribute duplicate weight.
---@return CcbResult result `value` is a CcbProgressionGrantMissingResult; `id` and `name` are set when `granted` is true.
function CcbPlatformProgressionApi.grant_random_missing(character, kind, ids) end

---@param minimum integer Inclusive lower bound in native signed integer range -2147483648..2147483647.
---@param maximum integer Inclusive upper bound in native signed integer range -2147483648..2147483647.
---@return integer
function CcbPlatformRandomApi.int(minimum, maximum) end

---Draw through the native global game RNG during a runtime or save-reconstruction enchantment callback.
---@param minimum integer Inclusive lower bound in native signed integer range -2147483648..2147483647.
---@param maximum integer Inclusive upper bound in native signed integer range -2147483648..2147483647.
---@return integer
function CcbPlatformRandomApi.native_int(minimum, maximum) end

---Draw through native rng_float during a runtime or save-reconstruction enchantment callback.
---Reversed bounds are swapped. Equal finite bounds still consume a native draw.
---A NaN or infinite bound emits a native diagnostic and returns zero without drawing.
---@param minimum number Native floating-point range endpoint.
---@param maximum number Native floating-point range endpoint.
---@return number
function CcbPlatformRandomApi.native_float(minimum, maximum) end

---Draw through native x_in_y using the shared game RNG, including in save-reconstruction enchantment callbacks.
---Always consumes one native floating-point draw and compares it to numerator / denominator.
---@param numerator number Native operand, passed through without clamping.
---@param denominator number Native operand, passed through without clamping.
---@return boolean
function CcbPlatformRandomApi.native_probability(numerator, denominator) end

---Pick an original 1-based row using native weighted_int_list semantics and the shared game RNG.
---Rows with nonpositive weights are ignored. Dense rows are limited only by the
---native Lua integer index range, and the positive total must not exceed 2147483647.
---A zero-total list returns nil after one global RNG draw; a single positive row also consumes one draw.
---@param weights integer[] Dense ordered array of native signed integers.
---@return integer|nil index Original 1-based row selected, or nil when no row has positive weight.
function CcbPlatformRandomApi.weighted_index(weights) end

---@param numerator integer
---@param denominator integer Positive denominator up to 1000000000.
---@return boolean
function CcbPlatformRandomApi.chance(numerator, denominator) end

---@param denominator number Truncated toward zero into -2147483648..2147483647; values at or below one always succeed.
---@return boolean
function CcbPlatformRandomApi.one_in(denominator) end

---@param numerator number
---@param denominator number Positive finite denominator with `0 <= numerator <= denominator`.
---@return boolean
function CcbPlatformRandomApi.probability(numerator, denominator) end

---@param minimum integer Inclusive lower bound.
---@param maximum integer Inclusive upper bound.
---@param count integer Number of results from 0 through 1024.
---@param with_replacement? boolean Defaults to false.
---@return integer[] values Dense sampled values; unique unless replacement was requested.
function CcbPlatformRandomApi.sample_integers(minimum, maximum, count, with_replacement) end

---Roll on this Mod's isolated deterministic stream; unlike native_int, this does not advance the shared game RNG.
---@param check number Finite check value.
---@param difficulty number Finite difficulty value.
---@param die_size? integer Inclusive upper bound in 1..1000000000; defaults to 10.
---@return boolean success True when `random(1, die_size) + check > difficulty`.
function CcbPlatformRandomApi.contested(check, difficulty, die_size) end

---@class CcbPlatformStringPredicates
local CcbPlatformStringPredicates = {}

---@param values string[] At least two strings.
---@return boolean duplicate_found
function CcbPlatformStringPredicates.any_equal(values) end

---@param values string[] At least one string.
---@return boolean all_match
function CcbPlatformStringPredicates.all_equal(values) end

---@class CcbPlatformModQueries
local CcbPlatformModQueries = {}

---@param mod_id string
---@return boolean loaded Includes active Lua-first Platform Mods and the world's active Mod order.
function CcbPlatformModQueries.is_loaded(mod_id) end
---@param mod_id string Bounded non-empty native Mod id; `dda` is treated as the `ccb` core alias.
---@return boolean True only when the canonical ID appears in the world's active Mod order.
function CcbPlatformModQueries.is_active_in_world(mod_id) end

---@class CcbPlatformEnvironmentQueries
local CcbPlatformEnvironmentQueries = {}

---@return string dimension_id Stable id of the currently active dimension.
function CcbPlatformEnvironmentQueries.dimension() end

---@return boolean is_night True while the sun is at or below civil dawn (i.e. it is not
--- the legacy EOC "is_day" state); ordinary Lua code may negate it directly.
function CcbPlatformEnvironmentQueries.is_night() end

---@param position TripointCoord Absolute map-square coordinate; out-of-bounds positions return true, matching map::is_outside.
---@return boolean
function CcbPlatformEnvironmentQueries.is_outside(position) end

---@param position TripointCoord Absolute map-square coordinate.
---@return boolean Native map passability, including furniture.
function CcbPlatformEnvironmentQueries.is_passable(position) end

---@param position TripointCoord Absolute map-square coordinate.
---Apply native Marloss fungal spread at this tile, including its game RNG draws.
function CcbPlatformEnvironmentQueries.marlossify(position) end

---@param from TripointCoord Absolute map-square coordinate; the source may be outside the active map.
---@param to TripointCoord Absolute map-square coordinate; map::sees returns false when the target is outside the active map.
---@param range number Finite value whose truncation toward zero fits native int. A negative native range disables the distance limit.
---@param with_fields? boolean Defaults to true; false ignores fields when checking transparency.
---@return boolean visible
function CcbPlatformEnvironmentQueries.line_of_sight(from, to, range, with_fields) end

---@param position TripointCoord Absolute map-square coordinate inside the active map.
---@param flag string Bounded non-empty furniture flag id; unknown ids and out-of-bounds
--- positions return false.
---@return boolean
function CcbPlatformEnvironmentQueries.furniture_has_flag(position, flag) end

---@param position TripointCoord Absolute map-square coordinate; no inbounds gate
--- (mirrors the legacy map_terrain_id handler, so out-of-bounds resolves to the
--- null terrain id).
---@return string
function CcbPlatformEnvironmentQueries.terrain_id(position) end

---@param position TripointCoord Absolute map-square coordinate; no inbounds gate
--- (mirrors the legacy map_furniture_id handler, so out-of-bounds resolves to the
--- null furniture id).
---@return string
function CcbPlatformEnvironmentQueries.furniture_id(position) end

---@param position TripointCoord Absolute map-square center with z inside native map bounds; out-of-bounds z returns 0. set_terrain never infers a position from an EOC alpha/beta talker.
---@param terrain_id string Registered terrain id.
---@param radius? number Defaults to 1. Finite value truncated toward zero; the result must be in 0..32767 map squares. Larger radii can overflow native integer distance calculations.
---@param square? boolean Defaults to false; false uses the native circle rule trig_dist < radius + 0.5, true uses a square.
---@param avoid_creatures? boolean Defaults to false; true skips squares containing a creature, matching map::ter_set.
---@return integer changed_squares Number of current-map squares whose terrain changed.
--- Only squares on the requested z-level are considered. Without z-level support, native map setters resolve legal non-current z writes against the active map storage. The call does not load maps or generate map data.
function CcbPlatformEnvironmentQueries.set_terrain(position, terrain_id, radius, square, avoid_creatures) end

---@param position TripointCoord Absolute map-square center with z inside native map bounds; out-of-bounds z returns 0. set_furniture never infers a position from an EOC alpha/beta talker.
---@param furniture_id string Registered furniture id; use f_null to clear furniture.
---@param radius? number Defaults to 1. Finite value truncated toward zero; the result must be in 0..32767 map squares. The native EOC parser has no explicit upper bound, but larger circles can overflow its integer distance calculation.
---@param square? boolean Defaults to false; false uses the native circle rule trig_dist < radius + 0.5, true uses a square.
---@param avoid_creatures? boolean Defaults to false; true skips squares containing a creature, matching map::furn_set.
---@return integer accepted_squares Number of current-map squares whose furn_set call succeeded, including unchanged furniture.
--- Only squares on the requested z-level are considered. Without z-level support, native map setters resolve legal non-current z writes against the active map storage. The call does not load maps or generate map data.
function CcbPlatformEnvironmentQueries.set_furniture(position, furniture_id, radius, square, avoid_creatures) end

---@param position TripointCoord Absolute map-square center; out-of-bounds z returns 0.
---@param trap_id string Native trap-id string. tr_null clears a placed trap; unknown byte strings retain native invalid-ID diagnostics and null-id fallback.
---@param radius? number Defaults to 1 and truncates toward zero like the native double-to-int conversion. The truncated value must fit a native int and center +/- radius must remain within native iterator arithmetic. Circle mode supports -46340..46340 because native trig_dist squares int coordinate differences; square mode may use larger native-safe radii.
---@param square? boolean Defaults to false; false uses native trig_dist < radius + 0.5, true uses a square. Negative radii visit no squares in either mode.
---@return integer attempted_squares Number of in-map map::trap_set calls, including same-id resets and attempts refused by built-in terrain traps.
--- The call uses only active-map coordinates and never loads maps or submaps. It preserves the requested z-level and native setter behavior; out-of-map XY candidates are skipped because map::trap_set silently ignores them. The string is not length-limited or NUL-filtered.
function CcbPlatformEnvironmentQueries.set_trap_area(position, trap_id, radius, square) end

---@class CcbPlatformFieldAreaOptions
---@field radius? number Defaults to 1; finite input truncated toward zero to 0..32767 map squares.
---@field intensity? number Defaults to 1; finite input truncated toward zero to a native int and clamped by the field type.
---@field age? TimeDuration Defaults to one turn; native field lifetime passed to map::add_field.
---@field square? boolean Defaults to false; false uses native trig_dist < radius + 0.5 circle, true uses a square.
---@field outdoor_only? boolean Defaults to false; only tiles map::is_outside reports outdoors are visited.
---@field indoor_only? boolean Defaults to false; only tiles map::is_outside reports indoors are visited.
---@field hit_player? boolean Defaults to true; preserves map::add_field's player contact behavior.

---@param position TripointCoord Absolute map-square center; native field placement considers exactly this z-level.
---@param field_id string Field type id; unknown ids return 0 without placement.
---@param options? CcbPlatformFieldAreaOptions
---@return integer accepted_squares Number of current-map squares whose native map::add_field call succeeded.
--- Placement uses only the active map's existing submaps and does not load maps or z-levels. Radius is capped at 32767 for bounded integer distance; larger legacy radii remain TODO.
function CcbPlatformEnvironmentQueries.add_field_area(position, field_id, options) end

---@param position TripointCoord Absolute map-square coordinate.
---@param field_id string Bounded non-empty field type id.
---@param alive_only? boolean Defaults to true. Pass false to also inspect entries awaiting field cleanup.
---@return boolean
function CcbPlatformEnvironmentQueries.field_exists(position, field_id, alive_only) end

---@param position TripointCoord Absolute map-square coordinate.
---@param flag string Bounded non-empty terrain flag id.
---@return boolean
function CcbPlatformEnvironmentQueries.terrain_has_flag(position, flag) end

---Check for swimmable deep water using the native map's terrain and furniture flags.
---@param position TripointCoord Absolute map-square coordinate.
---@return boolean
function CcbPlatformEnvironmentQueries.is_divable(position) end

---@param position TripointCoord Absolute map-square coordinate; out-of-bounds
--- returns false (mirroring the legacy map_is_outside handler).
---@return boolean True when the tile is indoors or under cover.
function CcbPlatformEnvironmentQueries.is_indoor_tile(position) end

---@param direction string One of N/NE/E/SE/S/SW/W/NW (cardinal direction).
---@return boolean Whether the avatar's safe-mode visibility marks that
--- direction dangerous (mirrors the legacy u_safe_mode_trigger handler).
function CcbPlatformEnvironmentQueries.safe_mode_dangerous(direction) end

---@class CcbPlatformGameplayApi
---@field strings CcbPlatformStringPredicates
---@field mods CcbPlatformModQueries
---@field environment CcbPlatformEnvironmentQueries
---@field options CcbPlatformGameplayOptionsApi
local CcbPlatformGameplayApi = {}

---@class CcbCharacterSensesSnapshot
---@field can_see boolean Native Character visibility state: not blind and either awake or flagged SEESLEEP.
---@field fine_detail_vision_legacy integer Native fine-detail vision modifier rounded up for activity visibility checks.

---@class CcbCharacterMovementSnapshot
---@field driving boolean Native absolute-position vehicle query converted to the Character's map square; true only when that vehicle is moving and the Character controls it.
---@field controlling_vehicle boolean Native bubble-position vehicle query; true when the Character controls the vehicle at its map square, whether or not it is moving.

---@class CcbCharacterNpcStateSnapshot
---@field present boolean Whether the Character is an NPC.
---@field following? boolean Present for NPCs; native FOLLOW or WAIT attitude.

---@class CcbCharacterActivityStateSnapshot
---@field active boolean Whether the current native player_activity is non-null.
---@field id? GameId GameId<activity> for the current activity, when present.
---@field level_index integer Native Character activity level index.

---@class CcbCharacterTravelSnapshot
---@field has_path boolean Whether the native overmap travel path is non-empty.

---@class CcbCharacterCombatSnapshot
---@field dodge number Effective native dodge, including current bonuses and penalties.
---@field artifact_resonance number Raw native cached artifact-resonance modifier; truncate toward zero for the Character's integer resonance.

---@class CcbCharacterSnapshot
---@field combat CcbCharacterCombatSnapshot
---@field name string
---@field x integer
---@field y integer
---@field z integer
---@field moves integer
---@field stamina integer
---@field stamina_max integer
---@field pain integer
---@field focus integer
---@field speed integer
---@field hunger integer
---@field thirst integer
---@field sleepiness integer
---@field stats CcbCharacterAttributesSnapshot
---@field senses CcbCharacterSensesSnapshot
---@field environment CcbCharacterEnvironmentSnapshot
---@field movement CcbCharacterMovementSnapshot
---@field npc_state CcbCharacterNpcStateSnapshot
---@field activity CcbCharacterActivityStateSnapshot
---@field travel CcbCharacterTravelSnapshot

---@class CcbCharacterAttributesSnapshot
---@field strength integer Current native strength.
---@field dexterity integer Current native dexterity.
---@field perception integer Current native perception.
---@field intelligence integer Current native intelligence; matches Character::get_int()/talker int_cur().
---@field strength_base integer Native base strength.
---@field dexterity_base integer Native base dexterity.
---@field perception_base integer Native base perception.
---@field intelligence_base integer Native base intelligence.
---@field strength_bonus integer Native strength bonus.
---@field dexterity_bonus integer Native dexterity bonus.
---@field perception_bonus integer Native perception bonus.
---@field intelligence_bonus integer Native intelligence bonus.

---@class CcbCharacterEnvironmentSnapshot
---@field outside boolean Native is_creature_outside result, including its surface-z check.
---@field safe_space boolean Native overmap safe-state combined with NPC danger-cache safety.

---@class CcbMovementModesSnapshot
---@field items table
---@field count integer
---@field current_id string
---@field desired_id string

---@class CcbBoundedItemList
---@field items table
---@field total integer
---@field returned integer
---@field limit integer
---@field truncated boolean

---@class CcbCreatureSnapshot
---@field color_grading_mask? CcbColorGradingMask Detached effective type or instance mask.
---@field kind 'avatar'|'npc'|'monster'|'creature'
---@field size 'tiny'|'small'|'medium'|'large'|'huge'|'unknown'
---@field name string
---@field display_name string
---@field position TripointCoord
---@field outside boolean Native is_creature_outside result, including its surface-z check.
---@field visible? boolean Present only when a separate observer was supplied.
---@field distance? integer Present only when a separate observer was supplied.
---@field attitude? string Present only when a separate observer was supplied.
---@field dead boolean
---@field hp integer
---@field hp_max integer
---@field perceived_pain integer Native perceived pain after applicable pain relief.

---@class CcbCreaturesApi
local CcbCreaturesApi = {}

---@param target GameHandle Exact live avatar, NPC or monster.
---@param damage_type GameId GameId<damage_type>
---@param amount number Finite -1000000..1000000.
---@param options? CcbCreatureDamageOptions
---@return CcbDamageResult result Uses native damage and virtual HP; monsters have aggregate HP.
function CcbCreaturesApi.damage(target, damage_type, amount, options) end

---@param target GameHandle Exact live avatar, NPC or monster.
---@param body_part GameId GameId<body_part> present on the target.
---@param amount integer 1..10000.
---@return CcbHealingResult result Uses native healing; monster healing affects aggregate HP.
function CcbCreaturesApi.heal(target, body_part, amount) end

---@return GameHandle Exact handle for the active avatar.
function CcbCreaturesApi.avatar() end

---@param handle GameHandle Exact live Creature handle.
---@return CcbResult result `value` is a detached CcbCreatureSnapshot; stale or dead handles fail closed.
function CcbCreaturesApi.snapshot(handle) end

---@param handle GameHandle Exact live avatar, NPC or monster.
---@return CcbResult result `value` is the effective CcbColorGradingMask or nil.
function CcbCreaturesApi.get_color_grading_mask(handle) end

---@param handle GameHandle Exact live avatar, NPC or monster.
---@param mask? CcbColorGradingMask Nil restores the type default; an empty table installs an identity override.
---@return CcbResult result `value` is the effective CcbColorGradingMask or nil after the saved instance update.
function CcbCreaturesApi.set_color_grading_mask(handle, mask) end

---Use total volume, including carried and wielded items for Characters.
---@param creature GameHandle Exact live Creature handle.
---@return CcbResult result `value` is native volume in milliliters.
function CcbCreaturesApi.volume_ml(creature) end

---@param position TripointCoord Absolute map-square position.
---@param allow_hallucination? boolean Include hallucinations. Defaults to true.
---@return CcbResult result `value` is the live creature handle at the given position.
function CcbCreaturesApi.at(position, allow_hallucination) end

---@param creature GameHandle Exact live Creature handle.
---@param flag GameId GameId<json_flag|monster_flag>. Monster flags apply to monsters only.
---@return CcbResult result `value` is the native flag membership.
function CcbCreaturesApi.has_flag(creature, flag) end

---Query the native flag text without requiring a definition in one flag registry.
---Character and Monster virtual flag routing, including Monster effect flags and unknown ids, is preserved.
---@param creature GameHandle Exact live Creature handle.
---@param flag string Raw native flag id.
---@return CcbResult result value is the native flag membership.
function CcbCreaturesApi.has_flag_text(creature, flag) end

---@param creature GameHandle Exact live Creature handle.
---@param species GameId GameId<species>.
---@return CcbResult result `value` is the native species membership.
function CcbCreaturesApi.has_species(creature, species) end

---@param creature GameHandle Exact live Creature handle.
---@param body_type string Native body type, such as human or blob.
---@return CcbResult result `value` is the native body type match.
function CcbCreaturesApi.has_body_type(creature, body_type) end

---@param observer GameHandle Exact live Character observer handle.
---@param options? CcbCreatureNearbyOptions Query limits and filters; results contain generation-safe handles and detached values.
---@return CcbResult result
function CcbCreaturesApi.nearby(observer, options) end

---@class CcbVisibleMonsterSummary
---@field direction string Native cardinal direction id.
---@field count integer Total visible monsters counted in the direction.
---@field type_count integer Number of distinct visible monster types in the direction.
---@field present boolean Whether at least one visible monster type exists in the direction.
---@field dangerous boolean Native safe-mode danger state in the direction.

---@param observer GameHandle Exact live Creature observer handle.
---@param target GameHandle Exact live Creature target handle.
---@return CcbResult result `value` is boolean, using Creature::sees.
function CcbCreaturesApi.can_see(observer, target) end

---@param target GameHandle Exact live Creature target handle.
---@return CcbResult result `value` is boolean from the active player view; this can differ from an avatar Creature's own vision.
function CcbCreaturesApi.player_can_see(target) end

---@param observer GameHandle Exact live Creature observer handle.
---@param target GameHandle Exact live Creature target handle.
---@return CcbResult result `value` is boolean from coordinate-only map::sees at MAX_VIEW_DISTANCE.
function CcbCreaturesApi.has_line_of_sight(observer, target) end

---@param observer GameHandle Exact live avatar handle; NPC/monster/other Character handles fail closed.
---@param direction string One of N/NE/E/SE/S/SW/W/NW/L.
---@return CcbVisibleMonsterSummary
function CcbCreaturesApi.visible_monsters(observer, direction) end

---@class CcbTimeSnapshot
---@field turn integer
---@field year integer
---@field season_id string
---@field season_name string

---@class CcbWeatherSnapshot
---@field id string
---@field temperature_c number
---@field wind_speed number
---@field wind_direction number

function CcbPlatformServices.message(text) end

---Report an explicit developer diagnostic through the native debug-message facility.
---Requires an active world callback; does not evaluate an expression or change gameplay state.
---@param text string Diagnostic text, with no additional byte limit.
function CcbPlatformServices.diagnostic(text) end

---Format text with the game's native printf syntax, including positional %1$s arguments.
---Available after world_ready. Pass translated text from translate/translate_plural when needed.
---Arguments are a dense array; NUL text/strings, unsupported values and format mismatches raise errors.
---@param text string Native printf format string.
---@param arguments (string|number|boolean)[] Dense ordered arguments; use an empty array for no arguments.
---@return string
function CcbPlatformServices.format(text, arguments) end

---Translate runtime text using the current game language. Available after world_ready.
---Uses native translation-object semantics: empty text stays empty without a catalog lookup.
---Text and context accept embedded NUL and have no imposed byte limit. Context lookup uses
---C-string prefixes; without context, disabled localization preserves all source bytes.
---Missing translations return the native source text (or its C-string prefix).
---The lookup runs when called, so dialogue callbacks can compose separately translated fragments.
---@param text string Literal source text for extraction.
---@param context? string Literal disambiguation context.
---@return string
function CcbPlatformServices.translate(text, context) end

---Translate runtime plural text using the native catalog's plural rules.
---Without a translation, count 1 selects singular; other counts select plural.
---Available after world_ready. Text/context must not contain NUL.
---@param singular string Literal singular source text.
---@param plural string Literal plural source text.
---@param count integer Nonnegative and representable by the target's native size_t.
---@param context? string Literal disambiguation context.
---@return string
function CcbPlatformServices.translate_plural(singular, plural, count, context) end

---@return integer
function CcbPlatformServices.turn() end

---Return the current turn using the native int conversion used by legacy effects.
---@return integer
function CcbPlatformServices.turn_native_int() end

---@param character GameHandle Exact live Character handle; no implicit avatar is selected.
---@return CcbResult result `value` is a detached CcbCharacterSnapshot.
function CcbPlatformServices.character_snapshot(character) end

---@param character GameHandle Exact live Character handle.
---@return CcbResult result `value` is a detached CcbMovementModesSnapshot.
function CcbPlatformServices.movement_modes_snapshot(character) end

---@return CcbTimeSnapshot
function CcbPlatformServices.time_snapshot() end

---@return CcbWeatherSnapshot
function CcbPlatformServices.weather_snapshot() end

---@param limit? integer
---@param character GameHandle Exact live Character handle.
---@param limit? integer
---@return CcbResult result `value` is a detached CcbBoundedItemList.
function CcbPlatformServices.inventory_snapshot(character, limit) end

---@param character GameHandle Exact live Character handle.
---@param limit? integer
---@return CcbResult result `value` is a detached bounded effect list.
function CcbPlatformServices.effects_snapshot(character, limit) end

---@param character GameHandle Exact live Character handle.
---@param limit? integer
---@return CcbResult result `value` is a detached bounded skill list.
function CcbPlatformServices.skills_snapshot(character, limit) end

---@param character GameHandle Exact live Character handle.
---@param limit? integer
---@return CcbResult result `value` is a detached bounded equipment snapshot.
function CcbPlatformServices.equipment_snapshot(character, limit) end

---@param character GameHandle Exact live Character handle owning the searched inventory.
---@param item_handle GameHandle Exact item handle owned by `character`; no UID search is performed.
---@param offset? integer Non-negative bounded page offset.
---@param limit? integer Positive bounded page size.
---@return CcbResult result `value` is a detached bounded contents snapshot.
function CcbPlatformServices.item_contents_snapshot(character, item_handle, offset, limit) end

---@param character GameHandle Exact live Character handle.
---@param field_limit? integer
---@return CcbResult result `value` is a detached bounded tile snapshot.
function CcbPlatformServices.current_tile_snapshot(character, field_limit) end

---@param character GameHandle Exact live Character handle.
---@param limit? integer
---@return CcbResult result `value` is a detached bounded mutation list.
function CcbPlatformServices.mutations_snapshot(character, limit) end

---@param character GameHandle Exact live Character handle.
---@param limit? integer
---@return CcbResult result `value` is a detached bounded bionic list.
function CcbPlatformServices.bionics_snapshot(character, limit) end

---@param character GameHandle Exact live Character handle.
---@param limit? integer
---@return CcbResult result `value` is a detached bounded mission list.
function CcbPlatformServices.missions_snapshot(character, limit) end

---@param character GameHandle Exact live Character handle.
---@param limit? integer
---@return CcbResult result `value` is a detached bounded activity snapshot.
function CcbPlatformServices.activity_snapshot(character, limit) end

---@param character GameHandle Exact live Character handle used as the observer.
---@param radius? integer
---@param limit? integer
---@return CcbResult result `value` is a detached bounded creature list.
function CcbPlatformServices.nearby_creatures_snapshot(character, radius, limit) end


---@class CcbVitaminDefinitionQuery
---@field offset? integer
---@field limit? integer
---@field query? string Filter identifier or translated name.
---@field order? "id"|"native" Default id; native preserves loaded registry order after filtering.

---@class CcbVitaminsApi
local CcbVitaminsApi = {}

---Read detached vitamin definitions with bounded pagination.
---@param options? CcbVitaminDefinitionQuery
---@return table page Contains items, total, offset, limit, returned and has_more; items contain vitamin GameIds in id.
function CcbVitaminsApi.definitions(options) end

---@class CcbRegistryQuery
---@field offset? integer
---@field limit? integer
---@field query? string
---@field details? boolean
---@field order? "id"|"native" Default id; native retains registry enumeration order before filtering and pagination.

---@class CcbRegistrySnapshot
---@field kind string
---@field name? string
---@field book_skill? string Raw skill ID, present only for books that teach a skill.

---@class CcbRegistryRawSnapshot: CcbRegistrySnapshot
---@field id string

---@class CcbRegistryTypedSnapshot: CcbRegistrySnapshot
---@field id GameId
---@field value string
---@field valid true
---@field detail_level "snapshot"|"identity"

---@class CcbRegistryDefinitionsApi
local CcbRegistryDefinitionsApi = {}
---@param id GameId
---@return CcbRegistryTypedSnapshot? snapshot
function CcbRegistryDefinitionsApi.get(id) end

---@param kind string
---@param options? CcbRegistryQuery
---@return table page Item entries include `book_skill` when `details` is true and the book teaches a skill.
function CcbRegistryDefinitionsApi.list(kind, options) end

---@class CcbRegistryApi
---@field definitions CcbRegistryDefinitionsApi
local CcbRegistryApi = {}
---@param kind string
---@param id string
---@return CcbRegistryRawSnapshot? snapshot
function CcbRegistryApi.get(kind, id) end

---@param kind string
---@param options? CcbRegistryQuery
---@return table page Item entries include `book_skill` when `details` is true and the book teaches a skill.
function CcbRegistryApi.list(kind, options) end

---Read the native monster definition's default faction as raw text.
---Unknown IDs retain the native factory diagnostic and fallback definition.
---@param id string Raw monster ID, including empty, NUL-containing and long names; no snapshot ID validation.
---@return string faction Native default faction ID text.
function CcbRegistryApi.monster_default_faction(id) end

---@class CcbSpawnsApi
local CcbSpawnsApi = {}

---Select one monster using the native group weights and game RNG.
---@param group GameId GameId<monster_group>.
---@return GameId monster GameId<monster>.
function CcbSpawnsApi.choose_monster_from_group(group) end

---@param monster_type GameId Monster definition ID.
---@param position TripointCoord Loaded absolute map-square coordinate.
---@param radius? integer Search radius 0..60, default 0; center first, then nearest available ring.
---@param upgrade? boolean Apply native monster upgrade after placement; defaults to true.
---@return CcbResult result Value contains handle, monster, position and hallucination; blocked when no position exists.
function CcbSpawnsApi.monster(monster_type, position, radius, upgrade) end

---@class CcbMonsterPopulationOptions
---@field count? integer|fun():integer Real-monster attempts, 0..2147483647; defaults to one. A synchronous provider runs once after native prototype construction, before placement, and is never retained.
---@field hallucinations? integer Hallucination attempts, 0..2147483647; defaults to zero. These run before real-monster attempts.
---@field min_radius? integer Native placement radius, 0..60; defaults to one.
---@field max_radius? integer Native placement radius, 0..60; defaults to ten and cannot be below min_radius.
---@field outdoor_only? boolean Restrict native placement to outdoor tiles.
---@field indoor_only? boolean Restrict native placement to indoor tiles; mutually exclusive with outdoor_only.
---@field open_air_allowed? boolean Permit native open-air placement.
---@field friendly? boolean Set permanent friendliness on successful spawns.
---@field temporary_drop_items? boolean Allow temporary real monsters to leave native items/corpses; defaults to false.
---@field lifespan? TimeDuration|{minimum:TimeDuration,maximum:TimeDuration} A constant or inclusive native integer range within 0 turns..10000 days. A range draws after each accepted placement, before hallucination creation or after real-monster creation; equal endpoints still draw. Zero uses the native non-temporary/default-hallucination policy. Positive real-monster lifetimes set native summon time and drop policy.

---Place a population through native randomized nearby-position searches. The native Monster prototype is prepared before the attempts; no additional upgrade pass runs.
---Counts/visibility follow the native loaded creature tracker, including hallucination tracking behavior. Blocked attempts are not errors and do not draw a lifespan.
---@param monster_type GameId GameId<monster> for one prototype, or GameId<monster_group> to draw and prepare a new member before each placement attempt.
---@param position TripointCoord Loaded absolute map-square center.
---@param options? CcbMonsterPopulationOptions
---@return CcbResult result value contains native tracked spawned and visible counts.
function CcbSpawnsApi.population(monster_type, position, options) end

---Choose a loaded hostile monster near the avatar and place a hallucination of its type near position.
---One candidate uses no selection draw. Placement uses native randomized searches 1..10 tiles from position.
---@param position TripointCoord Loaded absolute map-square center.
---@param target_range integer Maximum native distance from the avatar when selecting candidates.
---@param lifespan TimeDuration Native lifetime within 0 turns..10000 days; zero uses native defaults.
---@return boolean spawned True when a hallucination was placed.
function CcbSpawnsApi.hostile_hallucination(position, target_range, lifespan) end

---@class CcbNpcSpawnOptions
---@field min_radius? integer Native placement radius, 0..60; defaults to zero.
---@field max_radius? integer Native placement radius, 0..60; defaults to zero and cannot be below min_radius.
---@field outdoor_only? boolean Restrict native placement to outdoor tiles.
---@field indoor_only? boolean Restrict native placement to indoor tiles; mutually exclusive with outdoor_only.
---@field open_air_allowed? boolean Permit native open-air placement.
---@field hallucination? boolean Add the native HALLUCINATION trait and clear unique_id.
---@field unique_id? string Optional unique NPC ID, at most 256 bytes and without embedded NUL.
---@field traits? GameId[] Dense GameId<mutation> array, at most 128 entries.
---@field lifespan? TimeDuration|{minimum:TimeDuration,maximum:TimeDuration} A positive constant up to 10000 days, or an inclusive native integer range within 0 turns..10000 days. Range endpoints must be ordered. A range draws only after a valid placement is found, before native NPC creation; equal endpoints still draw. A zero draw uses the native default lifetime.

---Spawn one native NPC from its template. Compose loops in Lua to create groups.
---@param template GameId GameId<npc_template>.
---@param position TripointCoord Loaded absolute map-square placement center.
---@param options? CcbNpcSpawnOptions
---@return CcbResult result Value contains handle, template, id, unique_id, position and hallucination. tracked/visible follow the native default creature tracker and active Avatar vision. Expected placement failures use blocked, spawn_rejected or spawn_unavailable.
function CcbSpawnsApi.npc(template, position, options) end

---@class CcbMonstersApi
local CcbMonstersApi = {}

---@class CcbNearbyMonstersResult: CcbResult
---@field value? GameHandle[]

---Return live monsters on the origin's z-level in native tracker order.
---@param origin TripointCoord Absolute map-square center.
---@param radius integer Native game distance in 0..1000.
---@param ids? GameId[] Dense array of at most 256 registered GameId<monster> values. Nil or empty matches all.
---@return CcbNearbyMonstersResult result
function CcbMonstersApi.nearby(origin, radius, ids) end

---Read a flag from the registered monster type, including after the individual monster's death.
---@param monster_type GameId GameId<monster>.
---@param flag GameId GameId<monster_flag>.
---@return boolean
function CcbMonstersApi.type_has_flag(monster_type, flag) end

---Cast a native fake spell from a live monster. With no target, use the caster's tile.
---@param monster GameHandle Exact live Monster.
---@param spell GameId GameId<spell>.
---@param options? CcbCharacterCastSpellOptions
---@return CcbResult
function CcbMonstersApi.cast_spell(monster, spell, options) end

---Assign raw aggregate monster HP through the native setter, without clamping or running healing effects.
---@param monster GameHandle Exact live Monster.
---@param hp integer Native signed integer.
---@return CcbResult result The assigned HP.
function CcbMonstersApi.set_hp(monster, hp) end

---@class CcbNearbyMonsterCountOptions
---@field radius? integer Native game distance in 0..1000; defaults to 1000.
---@field attitude? 'hostile'|'friendly'|'both' Native monster attitude relative to the active player; defaults to hostile.

---Count the complete native creature selection without pagination. Nil/empty IDs match every monster type.
---@param origin TripointCoord Absolute map-square center.
---@param ids? GameId[] Dense array of at most 256 registered GameId<monster> values.
---@param options? CcbNearbyMonsterCountOptions
---@return CcbResult result value is the native selected count.
function CcbMonstersApi.count_nearby(origin, ids, options) end

---@class CcbMonsterDeathOptions
---@field remove_corpse? boolean Native death_drops policy; true disables native death drops. Omission preserves the Monster's existing policy.
---@field suppress_message? boolean Native quiet_death policy. Omission preserves the existing policy.

---Enter native Monster death, including its native death callbacks and events. Storage is retained until the detached result is produced, even if a death callback removes it from the scene.
---@param monster GameHandle Exact live Monster belonging to the active native scene.
---@param options? CcbMonsterDeathOptions
---@return CcbResult result value contains dead, changed and the explicitly requested flags; no removed Monster handle is fabricated.
function CcbMonstersApi.die(monster, options) end

---Return same-z monsters that can see the tile, in native creature iteration order.
---@param position TripointCoord Absolute map-square position.
---@param radius integer Native distance, 0 through 1000.
---@return GameHandle[] monsters
function CcbMonstersApi.seeing_position(position, radius) end

---@param monster GameHandle Exact live monster.
---@param friendly boolean True sets permanent friendliness (-1); false sets 0.
---@return CcbResult result
function CcbMonstersApi.set_friendly(monster, friendly) end

---@class CcbMonsterDispositionOptions
---@field anger? integer Native anger value.
---@field morale? integer Native morale value.
---@field friendly? integer Native friendliness counter; zero is unfriendly, negative is permanent.

---@param monster GameHandle Exact live monster.
---@param values CcbMonsterDispositionOptions
---@return CcbResult
function CcbMonstersApi.set_disposition(monster, values) end

---@class CcbMonsterDefinitionDeathPayload
---@field monster_type_id string Native id of the dying monster.
---@field monster GameHandle Identity of the dying monster. Live-creature services still reject it.
---@field killer? GameHandle Native killer identity, when supplied.
---@field position CcbPlatformAbsoluteMapSquarePayload Position of the dying monster.
---@field killer_position? TripointCoord Killer's absolute map-square position, when supplied.
---@field get_number fun(key: string): number? Read a number from the dying monster's native variables during this callback. A missing value returns nil.

---Bind an existing monster's Lua death callback without redefining its native stats, attacks, or corpse rules.
---@param monster_id string Native or same-transaction Monster id.
---@param handler_id string Named handler receiving a CcbMonsterDefinitionDeathPayload.
function CcbPlatformContent.bind_monster_death(monster_id, handler_id) end

---Add a spell or replace a definition from the same or an earlier source in Mod load order.
---@param definition SpellDefinition
function CcbPlatformContent.upsert_spell(definition) end

---Practice a proficiency with native prerequisites, focus and learning rules.
---@param character GameHandle Exact live Character.
---@param id GameId GameId<proficiency>.
---@param amount TimeDuration Positive practice duration.
---@return CcbResult
function CcbProficienciesApi.practice(character, id, amount) end

---@class CcbSpellCastingAdjustmentOptions
---@field spell? GameId Match a single GameId<spell>.
---@field school? GameId Match a GameId<mutation> spell class.
---@field mod? GameId Match a GameId<mod>.
---@field flag_whitelist? string Restrict matches to spells with this flag.
---@field flag_blacklist? string Exclude matches with this flag.

---Add a temporary adjustment to matching known spells.
---@param character GameHandle Exact live Character.
---@param property 'caster_level'|'casting_time'|'damage'|'cost'|'aoe'|'range'|'duration'|'difficulty'|'somatic_difficulty'|'sound'|'concentration'
---@param amount number Finite native adjustment.
---@param options? CcbSpellCastingAdjustmentOptions
---@return CcbResult
function CcbSpellsApi.adjust_casting(character, property, amount, options) end

---@class StaticSpellEnergy
---@field source string
---@field vitamin? string
---@field color? string

---@class StaticSpellChannel
---@field turns integer
---@field spell string
---@field end_spell string
---@field interrupt_spell? string
---@field uses_energy? boolean

---@class StaticSpellFollowup
---@field spell string
---@field self? boolean
---@field min_level? integer
---@field max_level? integer
---@field once_in? integer
---@field message? string|LocalizedText
---@field npc_message? string|LocalizedText

---@class StaticSpellLearned
---@field spell string
---@field level integer

---@class OrderedSpellStat
---@field handler string Named runtime handler evaluated with the spell's dialogue participants.
---@field fallback number Value available before world callbacks are ready or if the handler fails.

---@class StaticSpellOptions
---@field id? string Provide either id or abstract.
---@field abstract? string Base definition available for inheritance.
---@field copy_from? string Parent loaded by the native spell registry.
---@field name? string|LocalizedText
---@field description? string|LocalizedText
---@field message? string|LocalizedText
---@field sound_description? string|LocalizedText
---@field caster_condition_fail_message? string|LocalizedText
---@field target_condition_fail_message? string|LocalizedText
---@field skill? string
---@field components? string
---@field sound_type? string
---@field sound_id? string
---@field sound_variant? string
---@field shape? string
---@field effect? string
---@field impact_handler? string Named runtime handler for each valid spell impact.
---@field caster_when? string Named caster predicate evaluated when checking the spell.
---@field target_when? string Named target predicate evaluated when checking the spell.
---@field effect_data? string
---@field explosion_light? string
---@field field? string
---@field spell_class? string
---@field damage_type? string
---@field magic_type? string
---@field get_level_formula? string
---@field exp_for_level_formula? string
---@field teachable? boolean
---@field sound_ambient? boolean
---@field max_book_level? integer
---@field valid_targets? string[]
---@field targeted_monsters? string[]
---@field targeted_species? string[]
---@field ignored_species? string[]
---@field affected_bodyparts? string[]
---@field extend_flags? string[]
---@field flags? string|string[]
---@field energy_source? string|StaticSpellEnergy
---@field channel? StaticSpellChannel
---@field extra_spells? StaticSpellFollowup[]
---@field learned_spells? StaticSpellLearned[]
---@field field_chance? number|OrderedSpellStat
---@field min_field_intensity? number|OrderedSpellStat
---@field field_intensity_increment? number|OrderedSpellStat
---@field max_field_intensity? number|OrderedSpellStat
---@field field_intensity_variance? number|OrderedSpellStat
---@field min_accuracy? number|OrderedSpellStat
---@field accuracy_increment? number|OrderedSpellStat
---@field max_accuracy? number|OrderedSpellStat
---@field min_damage? number|OrderedSpellStat
---@field damage_increment? number|OrderedSpellStat
---@field max_damage? number|OrderedSpellStat
---@field min_range? number|OrderedSpellStat
---@field range_increment? number|OrderedSpellStat
---@field max_range? number|OrderedSpellStat
---@field min_aoe? number|OrderedSpellStat
---@field aoe_increment? number|OrderedSpellStat
---@field max_aoe? number|OrderedSpellStat
---@field min_dot? number|OrderedSpellStat
---@field dot_increment? number|OrderedSpellStat
---@field max_dot? number|OrderedSpellStat
---@field min_duration? number|OrderedSpellStat
---@field duration_increment? number|OrderedSpellStat
---@field max_duration? number|OrderedSpellStat
---@field min_pierce? number|OrderedSpellStat
---@field pierce_increment? number|OrderedSpellStat
---@field max_pierce? number|OrderedSpellStat
---@field min_bash_scaling? number|OrderedSpellStat
---@field bash_scaling_increment? number|OrderedSpellStat
---@field max_bash_scaling? number|OrderedSpellStat
---@field base_energy_cost? number|OrderedSpellStat
---@field final_energy_cost? number|OrderedSpellStat
---@field energy_increment? number|OrderedSpellStat
---@field difficulty? number|OrderedSpellStat
---@field multiple_projectiles? number|OrderedSpellStat
---@field max_level? number|OrderedSpellStat
---@field base_casting_time? number|OrderedSpellStat
---@field final_casting_time? number|OrderedSpellStat
---@field casting_time_increment? number|OrderedSpellStat

---Define a spell with a native effect at its ordered position during content loading.
---@param options StaticSpellOptions
function CcbPlatformContent.define_spell(options) end

---@class StaticTechniqueSkill
---@field id string Native skill ID.
---@field level integer Minimum skill level.

---@class StaticTechniqueWeaponDamage
---@field type string Native damage type.
---@field minimum integer Minimum damage of this type on the weapon.

---@class StaticTechniqueBonus
---@field stat string Native affected stat, such as hit, damage or movecost.
---@field scale number Native flat or multiplicative scale.
---@field damage_type? string Damage type when the affected stat is damage.
---@field scaling_stat? string Native attribute or skill used to scale the bonus.

---@class CcbTechniqueCombatContext
---@field attacker GameHandle Attacking Character.
---@field target GameHandle Target Creature.
---@field attacker_size integer Native creature size ordinal.
---@field target_size integer Native creature size ordinal.
---@field attacker_strength integer Current attacker's strength.
---@field target_grab_strength integer Monster grab strength, or zero for a Character.

---@class CcbTechniqueApplicationContext
---@field technique_id string
---@field attacker GameHandle Attacking Character.
---@field target GameHandle Target Creature.
---@field repeat_index integer One-based repetition currently being applied.
---@field repeat_count integer Total repetitions.
---@field total_damage? number Adjusted damage before applying it to the target.
---@field weapon_id? string Current weapon type if present.

---@class StaticTechniqueEffect
---@field id string Native effect ID.
---@field duration_turns? integer Duration in game turns.
---@field chance? integer Native percentage chance.
---@field permanent? boolean
---@field on_damage? boolean
---@field required_flag? string Native Character flag for the effect.
---@field message? string|LocalizedText Singular native effect message without context.
---@field when? string Named handler receiving CcbTechniqueCombatContext and returning a boolean after the native chance and damage checks.

---@class StaticTechniqueOptions
---@field id? string Stable technique ID.
---@field abstract? string Abstract definition ID, in place of id.
---@field copy_from? string Parent technique loaded before this definition.
---@field name? string|LocalizedText Technique name, required without inheritance.
---@field description? string|LocalizedText
---@field messages? (string|LocalizedText)[] Avatar and NPC messages in that order.
---@field when? string Named handler receiving CcbTechniqueCombatContext and returning a boolean when this technique is evaluated against a target.
---@field condition_description? string|LocalizedText Singular description of the technique condition.
---@field on_apply? string Named handler receiving CcbTechniqueApplicationContext after each repetition's native effects.
---@field crit_tec? boolean
---@field crit_ok? boolean
---@field wall_adjacent? boolean
---@field reach_tec? boolean
---@field reach_ok? boolean
---@field manual_activation? boolean
---@field needs_ammo? boolean
---@field defensive? boolean
---@field disarms? boolean
---@field take_weapon? boolean
---@field side_switch? boolean
---@field dummy? boolean
---@field dodge_counter? boolean
---@field block_counter? boolean
---@field miss_recovery? boolean
---@field grab_break? boolean
---@field knockback_follow? boolean
---@field unarmed_allowed? boolean
---@field melee_allowed? boolean
---@field strictly_unarmed? boolean
---@field weighting? integer Native selection weight, including negative weights.
---@field repeat_min? integer
---@field repeat_max? integer
---@field down_dur? integer
---@field stun_dur? integer
---@field knockback_dist? integer
---@field knockback_spread? number
---@field aoe? string Native shape ID.
---@field cooldown? string Duration with a native unit.
---@field grapple_action? "hold"|"drag"|"throw"
---@field grapple_power? integer
---@field grapple_stamina? integer
---@field grapple_cooldown? string Duration with a native unit.
---@field attack_vectors? string[]
---@field flags? string[]
---@field weapon_categories? string[]
---@field required_buffs_all? string[]
---@field required_buffs_any? string[]
---@field forbidden_buffs_all? string[]
---@field forbidden_buffs_any? string[]
---@field required_weapon_flags? string[]
---@field required_char_flags? string[]
---@field required_char_flags_all? string[]
---@field forbidden_char_flags? string[]
---@field skills? StaticTechniqueSkill[]
---@field weapon_damage? StaticTechniqueWeaponDamage[]
---@field flat_bonuses? StaticTechniqueBonus[]
---@field mult_bonuses? StaticTechniqueBonus[]
---@field effects? StaticTechniqueEffect[]

---Load a martial technique with native rules at this definition's position in Mod data order.
---@param options StaticTechniqueOptions
function CcbPlatformContent.define_technique(options) end

---@class StaticMartialArtAutolearnSkill
---@field skill? string
---@field id? string
---@field level? integer
---@field [1]? string
---@field [2]? integer

---@class StaticMartialArtBonus
---@field stat string
---@field scale number
---@field type? string
---@field damage_type? string
---@field scaling_stat? string

---@class StaticMartialArtSkillRequirement
---@field name? string
---@field id? string
---@field level integer

---@class StaticMartialArtWeaponDamageRequirement
---@field type string
---@field min? integer
---@field minimum? integer

---@class StaticMartialArtBuff
---@field id string
---@field name string|LocalizedText
---@field description string|LocalizedText
---@field buff_duration? integer|string
---@field max_stacks? integer
---@field persists? boolean
---@field bonus_dodges? integer
---@field free_dodges? integer
---@field bonus_blocks? integer
---@field quiet? boolean
---@field stealthy? boolean
---@field melee_bash_damage_cap_bonus? boolean
---@field unarmed_allowed? boolean
---@field melee_allowed? boolean
---@field strictly_unarmed? boolean
---@field wall_adjacent? boolean
---@field weapon_categories_allowed? string|string[]
---@field flags? string[]
---@field required_buffs_all? string[]
---@field required_buffs_any? string[]
---@field forbidden_buffs_all? string[]
---@field forbidden_buffs_any? string[]
---@field req_flags? string[]
---@field required_char_flags? string[]
---@field required_char_flags_all? string[]
---@field forbidden_char_flags? string[]
---@field skill_requirements? StaticMartialArtSkillRequirement[]
---@field weapon_damage_requirements? StaticMartialArtWeaponDamageRequirement[]
---@field flat_bonuses? StaticMartialArtBonus[]
---@field mult_bonuses? StaticMartialArtBonus[]

---@class StaticMartialArtModifySet
---@field weapons? string[]
---@field techniques? string[]
---@field weapon_category? string[]

---@class StaticMartialArtOptions
---@field id string
---@field copy_from? string
---@field name? string|LocalizedText
---@field description? string|LocalizedText
---@field initiate? (string|LocalizedText)[]
---@field autolearn? ([string, integer]|StaticMartialArtAutolearnSkill)[]
---@field priority? integer
---@field primary_skill? string
---@field learn_difficulty? integer
---@field teachable? boolean
---@field strictly_melee? boolean
---@field strictly_unarmed? boolean
---@field allow_all_weapons? boolean
---@field force_unarmed? boolean
---@field prevent_weapon_blocking? boolean
---@field leg_block? integer
---@field arm_block? integer
---@field nonstandard_block? integer
---@field arm_block_with_bio_armor_arms? boolean
---@field leg_block_with_bio_armor_legs? boolean
---@field techniques? string[]
---@field weapons? string[]
---@field weapon_category? string[]
---@field static_buffs? StaticMartialArtBuff[]
---@field onmove_buffs? StaticMartialArtBuff[]
---@field onpause_buffs? StaticMartialArtBuff[]
---@field onhit_buffs? StaticMartialArtBuff[]
---@field onattack_buffs? StaticMartialArtBuff[]
---@field ondodge_buffs? StaticMartialArtBuff[]
---@field onblock_buffs? StaticMartialArtBuff[]
---@field ongethit_buffs? StaticMartialArtBuff[]
---@field onmiss_buffs? StaticMartialArtBuff[]
---@field oncrit_buffs? StaticMartialArtBuff[]
---@field onkill_buffs? StaticMartialArtBuff[]
---@field extend? StaticMartialArtModifySet
---@field delete? StaticMartialArtModifySet

---Load a martial art style in file order during ordered data loading.
---@param options StaticMartialArtOptions
function CcbPlatformContent.define_martial_art(options) end

---@class StaticAchievementTarget
---@field type string Native event statistic value type, e.g. 'trait_id'.
---@field value string Serialized value of that type.

---@class StaticAchievementRequirement
---@field statistic string Event statistic ID.
---@field comparison '=='|'<='|'>='|'anything'
---@field target? integer|boolean|StaticAchievementTarget Required for comparisons other than 'anything'.
---@field visibility? 'always'|'never'|'when_requirement_completed'|'when_achievement_completed'
---@field description? string|LocalizedText

---@class StaticAchievementTimeLimit
---@field since 'cataclysm'|'game_start'
---@field comparison '=='|'<='|'>='
---@field duration string Native duration such as '1 day'.

---@class StaticAchievementOptions
---@field id? string Stable achievement or conduct ID.
---@field abstract? string Abstract ID in place of id.
---@field copy_from? string Base definition to inherit.
---@field name? string|LocalizedText Required without inheritance.
---@field description? string|LocalizedText
---@field hidden_by? string[]
---@field manual? boolean Award through gameplay code instead of automatic tracking.
---@field time_limit? StaticAchievementTimeLimit
---@field requirements? StaticAchievementRequirement[] Required without inheritance, including an empty list for manually granted achievements.

---Load a tracked achievement at its position in Mod data order.
---@param options StaticAchievementOptions
function CcbPlatformContent.define_achievement(options) end

---Load a tracked conduct at its position in Mod data order.
---@param options StaticAchievementOptions
function CcbPlatformContent.define_conduct(options) end

---Set one lifecycle callback on an already loaded style from an ordered data file.
---After native effects for the phase, invoke the named handler from this Mod's runtime.
---@param id string Stable style ID.
---@param phase CcbMartialArtPhase
---@param handler_id string Named handler receiving CcbMartialArtPhaseContext.
function CcbPlatformContent.set_martial_art_handler(id, phase, handler_id) end

---@class StaticOrderedTool
---@field max_charges? integer
---@field initial_charges? integer
---@field charges_per_use? integer
---@field charge_factor? integer
---@field turns_per_charge? integer
---@field fuel_efficiency? number
---@field power_draw? string Power with a native unit.
---@field crafting_subtype? string Native equivalent crafting tool ID.
---@field transfer_rate? string Electronic transfer rate with a native unit.
---@field ammo_types? string|string[]
---@field revert_message? string|LocalizedText
---@field consumption_per_use? StaticItemFiringRequirement[]

---@class StaticOrderedPetArmor
---@field thickness? number
---@field environmental_protection? integer
---@field protection_with_filter? integer
---@field max_pet_volume? string
---@field min_pet_volume? string
---@field body_type? string
---@field power_armor? boolean

---@class StaticOrderedSeedStage
---@field stage string Native growth stage flag.
---@field duration string Duration with a native unit.

---@class StaticOrderedCropClimate
---@field base_c number
---@field optimum_c number
---@field min_c number
---@field max_c number
---@field degree_days number
---@field water_mm number
---@field growing_days integer
---@field water_peak? number
---@field vernalization_days? integer
---@field root_zone_water_mm? number
---@field harvest_yield_g_per_m2? number
---@field photoperiod_sensitivity? number

---@class StaticOrderedSeed
---@field plant_name? string|LocalizedText
---@field fruit? string
---@field growth_temperature? string
---@field required_terrain_flag? string
---@field drop_seeds? boolean
---@field water_consumption? integer
---@field byproducts? string[]
---@field growth_stages? StaticOrderedSeedStage[]
---@field climate? StaticOrderedCropClimate

---@class StaticOrderedMilling
---@field result? string
---@field recipe? string

---@class StaticOrderedBionicItem
---@field difficulty? integer
---@field upgrade? boolean
---@field installation? string Native installation-data ID.

---@class StaticOrderedWheel
---@field diameter? integer Native wheel diameter in inches.
---@field width? integer Native wheel width in inches.

---@class StaticOrderedNamedAction
---@field kind 'native'
---@field id string Native item action ID.
---@field ammo_scale integer Native ammunition use multiplier.

---@class StaticItemTransformation
---@field target? string
---@field target_group? string
---@field variant_kind? string
---@field container? string
---@field target_ammo? string
---@field target_timer? string|integer
---@field target_charges? integer
---@field random_charges? integer[]
---@field sealed? boolean

---@class StaticOrderedTransformOptions: StaticItemTransformation
---@field ammo_scale? integer
---@field sound_volume? integer
---@field moves? integer
---@field chance? integer
---@field need_fire? integer
---@field need_charges? integer
---@field set_timer? boolean
---@field need_worn? boolean
---@field need_wielding? boolean
---@field need_empty? boolean
---@field qualities? table<string, integer>
---@field message? string|LocalizedText
---@field menu_text? string|LocalizedText
---@field damage_failure? string|LocalizedText
---@field need_charges_message? string|LocalizedText
---@field need_fire_message? string|LocalizedText

---@class StaticOrderedTransformAction: StaticOrderedTransformOptions
---@field kind "transform"

---@class StaticItemShrapnel
---@field casing_mass integer
---@field fragment_mass? number
---@field recovery? integer
---@field drop? string

---@class StaticItemBlast
---@field power number
---@field distance_factor? number
---@field max_noise? integer
---@field fire? boolean
---@field light_effect? string
---@field shrapnel? integer|StaticItemShrapnel

---@class StaticOrderedExplosionAction
---@field kind "explosion"
---@field ammo_scale? integer
---@field blast? StaticItemBlast
---@field ammo_effects? string[]
---@field field? string Field type, required when field_radius is positive.
---@field field_radius? integer
---@field field_minimum? integer
---@field field_maximum? integer
---@field flash? boolean
---@field flash_immune? boolean
---@field draw_radius? integer
---@field draw_color? string
---@field emp_radius? integer
---@field scrambler_radius? integer

---@class StaticHealingByproduct
---@field id string
---@field quantity? integer
---@field charges? integer
---@field flags? string[]

---@class StaticOrderedHealingAction
---@field kind "heal"
---@field ammo_scale? integer
---@field moves integer
---@field limb_power? number
---@field head_power? number
---@field torso_power? number
---@field limb_scaling? number
---@field head_scaling? number
---@field torso_scaling? number
---@field bandages_power? number
---@field bandages_scaling? number
---@field disinfectant_power? number
---@field disinfectant_scaling? number
---@field bleed? integer
---@field bite? number
---@field infect? number
---@field effects? StaticOrderedDrugEffect[]
---@field byproduct? string|StaticHealingByproduct

---@class StaticOrderedInstrumentAction
---@field kind "musical_instrument"
---@field ammo_scale? integer
---@field volume integer
---@field fun integer
---@field fun_bonus? integer
---@field speed_penalty? integer
---@field description_interval integer|string Turns or a native duration.
---@field player_messages? (string|LocalizedText)[]
---@field npc_messages? (string|LocalizedText)[]

---@class StaticOrderedPlayInstrumentAction
---@field kind "play_instrument"
---@field ammo_scale? integer

---@class StaticOrderedManualSoundAction
---@field kind "manualnoise"
---@field ammo_scale? integer
---@field volume? integer
---@field moves? integer
---@field sound_id? string
---@field sound_variant? string
---@field message? string|LocalizedText
---@field sound_message? string|LocalizedText

---@class StaticOrderedRepairAction
---@field kind "repair_item"
---@field ammo_scale? integer
---@field id string
---@field materials string[]
---@field cost_scaling number
---@field skill? string
---@field tool_quality? integer
---@field move_cost? integer
---@field trains_skill_to? integer

---@class StaticOrderedPlaceMonsterAction
---@field kind "place_monster"
---@field ammo_scale? integer
---@field monster string
---@field skills? string[]
---@field friendly_message? string|LocalizedText
---@field hostile_message? string|LocalizedText
---@field difficulty? integer
---@field moves? integer
---@field need_charges? integer
---@field place_randomly? boolean
---@field is_pet? boolean

---@class StaticOrderedFirestarterAction
---@field kind "firestarter"
---@field ammo_scale? integer
---@field moves? integer
---@field slow_moves? integer
---@field need_sunlight? boolean
---@field qualities? table<string, integer>

---@class StaticOrderedMusicPlayerAction
---@field kind "mp3"
---@field ammo_scale? integer
---@field target string
---@field activate boolean
---@field message string|LocalizedText

---@class StaticOrderedSoundAction
---@field kind "sound"
---@field ammo_scale? integer
---@field menu_text? string|LocalizedText
---@field message? string|LocalizedText
---@field volume? integer
---@field sound_id? string
---@field sound_variant? string
---@field sound_type? string

---@class StaticOrderedInscribeAction
---@field kind "inscribe"
---@field ammo_scale? integer
---@field verb? string|LocalizedText
---@field gerund? string|LocalizedText
---@field cost? integer
---@field on_items? boolean
---@field on_terrain? boolean
---@field material_restricted? boolean
---@field materials? string[]

---@class StaticOrderedCableAction
---@field kind "link_up"
---@field ammo_scale? integer
---@field cable_length? integer
---@field charge_rate? string
---@field efficiency? number
---@field move_cost? integer
---@field menu_text? string|LocalizedText
---@field targets? string[]
---@field can_extend? string[]

---@class StaticOrderedEmitAction
---@field kind "emit_actor"
---@field ammo_scale? integer
---@field emissions? string[]
---@field scale_quantity? boolean

---@class StaticOrderedDelayedTransformAction: StaticOrderedTransformOptions
---@field kind "delayed_transform"
---@field age integer Minimum age in turns.
---@field not_ready_message string|LocalizedText

---@class StaticOrderedDrugVitamin
---@field id string
---@field minimum integer
---@field maximum? integer Defaults to minimum.

---@class StaticOrderedDrugEffect
---@field id string
---@field duration? string|integer
---@field bodypart? string
---@field permanent? boolean
---@field intensity? integer

---@class StaticOrderedDrugAction
---@field kind 'consume_drug'
---@field ammo_scale? integer
---@field message? string|LocalizedText
---@field moves? integer
---@field used_up_item? string
---@field charges_needed? table<string, integer>
---@field tools_needed? table<string, integer>
---@field fields_produced? table<string, integer>
---@field stat_adjustments? table<string, integer>
---@field vitamins? StaticOrderedDrugVitamin[]
---@field effects? StaticOrderedDrugEffect[]

---@class StaticOrderedHolsterAction
---@field kind 'holster'
---@field ammo_scale? integer
---@field prompt? string|LocalizedText
---@field message? string|LocalizedText

---@class StaticOrderedMessageAction
---@field kind 'message'
---@field ammo_scale? integer
---@field menu_text? string|LocalizedText
---@field message? string|LocalizedText

---@class StaticOrderedMolleAttachAction
---@field kind 'attach_molle'
---@field ammo_scale? integer
---@field size integer
---@field moves? integer

---@class StaticOrderedMolleDetachAction
---@field kind 'detach_molle'
---@field ammo_scale? integer
---@field moves? integer

---@class StaticOrderedCastSpellAction
---@field kind 'cast_spell'
---@field ammo_scale? integer
---@field spell string
---@field level integer
---@field no_fail boolean
---@field need_worn? boolean
---@field need_wielding? boolean
---@field mundane? boolean

---@class StaticOrderedDeployTentAction
---@field kind 'deploy_tent'
---@field ammo_scale? integer
---@field radius? integer
---@field broken_type? string
---@field wall? string
---@field floor? string
---@field floor_center? string
---@field door_opened? string
---@field door_closed? string

---@class StaticOrderedDeployApplianceAction
---@field kind 'deploy_appliance'
---@field ammo_scale? integer
---@field base? string

---@class StaticOrderedDeployFurnAction
---@field kind 'deploy_furn'
---@field ammo_scale? integer
---@field furn_type? string

---@class StaticOrderedPlaceTrapAction
---@field kind 'place_trap'
---@field ammo_scale? integer
---@field trap? string
---@field moves? integer
---@field practice? integer
---@field done_message? string|LocalizedText

---@class StaticOrderedWeighSelfAction
---@field kind 'weigh_self'
---@field ammo_scale? integer
---@field max_weight? string

---@class StaticOrderedChangeScentAction
---@field kind 'change_scent'
---@field ammo_scale? integer
---@field scent_typeid? string
---@field duration? string|integer
---@field moves? integer
---@field charges_to_use? integer
---@field effects? StaticOrderedDrugEffect[]

---@class StaticOrderedFireweaponOffAction
---@field kind 'fireweapon_off'
---@field ammo_scale? integer
---@field target_id? string
---@field moves? integer
---@field noise? integer
---@field success_message? string|LocalizedText

---@class StaticOrderedFireweaponOnAction
---@field kind 'fireweapon_on'
---@field ammo_scale? integer
---@field noise_chance? integer
---@field noise_message? string|LocalizedText
---@field charges_extinguish_message? string|LocalizedText
---@field water_extinguish_message? string|LocalizedText

---@class StaticOrderedLearnSpellAction
---@field kind 'learn_spell'
---@field ammo_scale? integer
---@field spells? string[]

---@class StaticOrderedPlaceNpcAction
---@field kind 'place_npc'
---@field ammo_scale? integer
---@field npc_class_id? string
---@field moves? integer
---@field place_randomly? boolean
---@field summon_msg? string|LocalizedText

---@class StaticOrderedSewAdvancedAction
---@field kind 'sew_advanced'
---@field ammo_scale? integer
---@field skill? string
---@field materials? string[]
---@field clothing_mods? string[]

---@class StaticOrderedPaintVehicleAction
---@field kind 'paint_vehicle'
---@field ammo_scale? integer

---@alias StaticOrderedItemAction string|StaticOrderedNamedAction|StaticOrderedTransformAction|StaticOrderedDrugAction|StaticOrderedHolsterAction|StaticOrderedMessageAction|StaticOrderedMolleAttachAction|StaticOrderedMolleDetachAction|StaticOrderedCastSpellAction|StaticOrderedDelayedTransformAction|StaticOrderedRepairAction|StaticOrderedPlaceMonsterAction|StaticOrderedFirestarterAction|StaticOrderedMusicPlayerAction|StaticOrderedSoundAction|StaticOrderedInscribeAction|StaticOrderedCableAction|StaticOrderedEmitAction|StaticOrderedExplosionAction|StaticOrderedHealingAction|StaticOrderedInstrumentAction|StaticOrderedPlayInstrumentAction|StaticOrderedManualSoundAction|StaticOrderedDeployTentAction|StaticOrderedDeployApplianceAction|StaticOrderedDeployFurnAction|StaticOrderedPlaceTrapAction|StaticOrderedWeighSelfAction|StaticOrderedChangeScentAction|StaticOrderedFireweaponOffAction|StaticOrderedFireweaponOnAction|StaticOrderedLearnSpellAction|StaticOrderedPlaceNpcAction|StaticOrderedSewAdvancedAction|StaticOrderedPaintVehicleAction

---@class StaticOrderedCountedId
---@field id string
---@field count integer

---@class StaticOrderedMagazineAdapter
---@field ammo_type string Native ammunition type used by the host item.
---@field magazines string[] Compatible magazine item IDs.

---@class StaticOrderedAttachment
---@field ammo_types? string[] Replaces the host's ammunition types.
---@field compatible_ammo? string[] Restricts which ammunition types the host may accept before modification.
---@field capacity_multiplier? number
---@field magazine_adapters? StaticOrderedMagazineAdapter[]
---@field added_pockets? StaticItemPocket[]

---@class StaticOrderedGunmod: StaticOrderedAttachment
---@field install_time? string Duration with a native unit.
---@field location? string|LocalizedText Native installation location.
---@field targets? (string|LocalizedText)[] Native firearm types. Localized text uses the gun_type_type context.
---@field barrel_length? string Length with a native unit. Shared with the gun subtype.
---@field energy_drain_modifier? string Energy with a native unit.
---@field loudness_modifier? integer
---@field loudness_multiplier? number
---@field to_hit_modifier? integer
---@field dispersion_modifier? integer
---@field field_of_view? integer
---@field sight_dispersion? integer
---@field aim_speed? integer
---@field aim_speed_modifier? number
---@field handling_modifier? integer
---@field range_modifier? integer
---@field range_multiplier? number
---@field consume_chance? integer
---@field consume_divisor? integer
---@field ammo_per_shot_modifier? integer
---@field ammo_per_shot_multiplier? number
---@field min_cycle_recoil? integer
---@field reload_modifier? integer
---@field strength_modifier? integer
---@field prone_strength_modifier? integer
---@field shot_spread_modifier? number
---@field energy_drain_multiplier? number
---@field weight_multiplier? number
---@field overheat_threshold_modifier? number
---@field overheat_threshold_multiplier? number
---@field cooling_modifier? number
---@field cooling_multiplier? number
---@field heat_per_shot_modifier? number
---@field heat_per_shot_multiplier? number
---@field bayonet? boolean
---@field visible_when_installed? boolean
---@field effects? string[] Ammunition effects shared with the gun subtype.
---@field hidden_modes? string[]
---@field incompatible_mods? string[]
---@field incompatible_slots? string[]
---@field added_slots? StaticOrderedCountedId[]
---@field damage_modifier? StaticItemDamage
---@field modes? StaticItemGunMode[]

---@class StaticOrderedArtifactCharge
---@field charges? integer
---@field charges_per_use? integer
---@field max_charges? integer
---@field regenerate_ammo? boolean
---@field recharge_type? string Native recharge rule.
---@field recharge_condition? string Native condition for accumulating charges.
---@field interval? string Duration with a native unit.

---@class StaticOrderedArtifactEnchantment
---@field id string
---@field has? string
---@field condition? string

---@class StaticOrderedArtifact
---@field enchantments? (string|StaticOrderedArtifactEnchantment)[] Native enchantment IDs or conditioned entries resolved during item finalization.
---@field charge? StaticOrderedArtifactCharge

---@class StaticOrderedMountedCharge
---@field max_steps integer
---@field damage_type string
---@field multiplier_per_step number
---@field max_multiplier number

---Apply a signed pain change through native Character rules, including pain resistance.
---@param character GameHandle Exact live Character.
---@param delta integer Native signed-int pain change.
---@return CcbResult
function CcbNeedsApi.modify_pain(character, delta) end

---Count recorded consumption events in the native history window. Item matching includes eats_like aliases.
---@param character GameHandle Exact live Character.
---@param item? GameId GameId<item>. Omit to count all items.
---@param window? TimeDuration Defaults to 48 hours.
---@return CcbResult result value is the number of matching events.
function CcbCharactersApi.consumption_count(character, item, window) end
end

---@class CcbPlatformV1
---@field platform_version 1
---@field ModDefinition fun(options: ModDefinitionOptions): ModDefinition
---@field content CcbPlatformContent
---@field runtime CcbPlatformRuntime
---@field dialogue CcbPlatformDialogueApi
---@field state CcbPlatformState
---@field tasks CcbPlatformTasks
---@field presentation CcbPlatformPresentation
---@field services CcbPlatformServices
local ccb = {}

return ccb
