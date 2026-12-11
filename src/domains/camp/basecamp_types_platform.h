#pragma once
#ifndef CATA_SRC_BASECAMP_TYPES_PLATFORM_H
#define CATA_SRC_BASECAMP_TYPES_PLATFORM_H

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/mapgendata.h"
#include "domains/systems/memory_fast.h"
#include "domains/map/point.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"

class basecamp;
class npc;

struct expansion_data {
    std::string type;
    std::vector<itype_id> available_pseudo_items;
    std::map<std::string, int> provides;
    std::map<std::string, int> in_progress;
    tripoint_abs_omt pos;
    // legacy camp level, replaced by provides map and set to -1
    int cur_level = 0;

};

using npc_ptr = shared_ptr_fast<npc>;
using comp_list = std::vector<npc_ptr>;

namespace base_camps
{

enum tab_mode : int {
    TAB_MAIN,
    TAB_N,
    TAB_NE,
    TAB_E,
    TAB_SE,
    TAB_S,
    TAB_SW,
    TAB_W,
    TAB_NW
};

struct direction_data {
    // used for composing mission ids
    std::string id;
    // tab order
    tab_mode tab_order;
    // such as [B], [NW], etc
    translation bracket_abbr;
    // MAIN, [NW], etc
    translation tab_title;
};

// base_dir and the eight directional points
extern const std::map<point_rel_omt, direction_data> all_directions;

point_rel_omt direction_from_id( const std::string &id );

constexpr point_rel_omt base_dir;
const std::string prefix = "faction_base_";
const std::string id = "FACTION_CAMP";
const int prefix_len = 13;
std::string faction_encode_short( const std::string &type );
std::string faction_encode_abs( const expansion_data &e, int number );
std::string faction_decode( std::string_view full_type );
time_duration to_workdays( const time_duration &work_time );
int max_upgrade_by_type( const std::string &type );
} // namespace base_camps

// camp resource structures
struct basecamp_resource {
    itype_id fake_id;
    itype_id ammo_id;
    int available = 0;
    int consumed = 0;
};

struct basecamp_fuel {
    itype_id ammo_id;
    int available = 0;
};

/** A typed, all-or-nothing change to one Platform-visible camp resource. */
struct basecamp_platform_resource_change {
    itype_id resource_id;
    std::int64_t delta = 0;
};

enum class basecamp_platform_actor_lookup_status : std::uint8_t {
    found,
    authoritative_not_found,
    unknown,
    ambiguous
};

struct basecamp_platform_actor_lookup_result {
    basecamp_platform_actor_lookup_status status =
        basecamp_platform_actor_lookup_status::unknown;
    npc_ptr actor;
};

using basecamp_platform_actor_lookup = std::function <
                                       basecamp_platform_actor_lookup_result( character_id id ) >;

inline constexpr std::uint32_t basecamp_platform_task_schema_version = 3;
inline constexpr std::uint32_t basecamp_platform_task_schema_version_legacy_v1 = 1;
inline constexpr std::uint32_t basecamp_platform_task_schema_version_legacy = 2;
inline constexpr std::string_view basecamp_platform_worker_reservation_kind =
    "worker_reservation";
inline constexpr std::string_view basecamp_platform_resource_work_kind =
    "resource_work";
inline constexpr std::string_view basecamp_platform_resource_work_parameter_schema =
    "resource_work_v1";
inline constexpr std::string_view basecamp_platform_recipe_work_kind =
    "recipe_work";
inline constexpr std::string_view basecamp_platform_recipe_work_parameter_schema =
    "recipe_work_v1";
inline constexpr std::string_view basecamp_platform_upgrade_work_kind =
    "upgrade_work";
inline constexpr std::string_view basecamp_platform_upgrade_work_parameter_schema =
    "upgrade_work_v1";
inline constexpr std::uint32_t basecamp_platform_expansion_schema_version = 1;

/** A typed resource or food delta used by the Platform resource-work kind. */
struct basecamp_platform_resource_work {
    std::vector<basecamp_platform_resource_change> resource_inputs;
    std::vector<basecamp_platform_resource_change> resource_outputs;
    std::optional<std::int64_t> food_input_kcal;
    std::optional<std::int64_t> food_output_kcal;
    std::int64_t duration_turns = 0;
};

/** A persisted, explicit holder identity used by the recipe_work vertical slice.
 *
 * The first slice deliberately accepts only Character-owned slots.  The native
 * item holder API remains the source of truth for other holder kinds, but they
 * are rejected here until their escrow/refund lifecycle can be persisted safely.
 */
enum class basecamp_platform_recipe_holder_kind : std::uint8_t {
    character,
};

struct basecamp_platform_recipe_holder {
    basecamp_platform_recipe_holder_kind kind =
        basecamp_platform_recipe_holder_kind::character;
    character_id character;
    std::uint64_t identity_generation = 0;
    std::string slot;
};

/** One exact item moved into a persistent recipe task escrow. */
struct basecamp_platform_recipe_escrow_item {
    std::int64_t stable_uid = 0;
    std::uint64_t identity_generation = 0;
    std::int64_t charges = 0;
    bool tool = false;
    // Native item serialization is task-owned persistence, not a Lua-facing
    // JSON/object API and never contains a GameHandle.
    std::string serialized_item;
    basecamp_platform_recipe_holder source_holder;
};

/** Typed recipe task descriptor.  Source holders and destination are stable
 * values; live Lua handles are supplied again at start/cancel/complete. */
struct basecamp_platform_recipe_work {
    std::string recipe_id;
    int batch = 1;
    std::int64_t duration_turns = 0;
    std::vector<basecamp_platform_recipe_holder> source_holders;
    basecamp_platform_recipe_holder destination_holder;
};

enum class basecamp_platform_upgrade_target_kind : std::uint8_t {
    camp_core,
    expansion,
};

enum class basecamp_platform_upgrade_commit_state : std::uint8_t {
    committed,
    not_committed,
    unknown,
};

/** Typed, persisted descriptor for one Platform camp blueprint upgrade. */
struct basecamp_platform_upgrade_work {
    std::string upgrade_id;
    std::string blueprint_id;
    basecamp_platform_upgrade_target_kind target_kind =
        basecamp_platform_upgrade_target_kind::camp_core;
    std::uint64_t target_core_generation = 0;
    std::uint64_t target_expansion_id = 0;
    std::uint64_t target_expansion_generation = 0;
    tripoint_abs_omt target_position;
    std::string target_terrain;
    mapgen_arguments mapgen_args;
    std::int64_t duration_turns = 0;
    std::vector<basecamp_platform_recipe_holder> source_holders;
    // Remaining non-consumed tools and failed-refund values are returned only
    // to this explicit Character holder after terminal settlement.
    basecamp_platform_recipe_holder destination_holder;
};

/** A detached, generation-safe identity for one Platform camp expansion. */
struct basecamp_platform_expansion {
    std::uint64_t expansion_id = 0;
    std::uint64_t identity_generation = 1;
    std::uint64_t camp_id = 0;
    point_rel_omt direction;
    tripoint_abs_omt position;
    std::string type;
    std::string name;
    bool work_in_progress = false;
};

/** Operations a Platform camp-task executor may expose. */
enum class basecamp_platform_task_operation : std::uint8_t {
    preflight,
    resolve,
    start,
    cancel,
    complete
};

enum class basecamp_platform_task_state : std::uint8_t {
    pending,
    running,
    refund_pending,
    completed_unclaimed,
    completed,
    cancelled
};

struct basecamp_platform_task {
    std::uint64_t task_id = 0;
    std::uint64_t identity_generation = 1;
    std::uint64_t camp_id = 0;
    faction_id owner_faction;
    character_id manager;
    character_id worker;
    std::uint64_t manager_identity_generation = 0;
    std::uint64_t worker_identity_generation = 0;
    std::string kind;
    std::string parameters;
    basecamp_platform_task_state state = basecamp_platform_task_state::pending;
    time_point started_at = calendar::before_time_starts;
    time_point due_at = calendar::before_time_starts;
    std::optional<time_point> finished_at;
    // Typed resource_work parameters and its persisted task-owned input ledger.
    std::optional<basecamp_platform_resource_work> resource_work;
    std::vector<basecamp_platform_resource_change> reserved_resources;
    std::int64_t reserved_food_kcal = 0;
    bool reservation_discarded = false;
    // Typed recipe_work parameters and task-owned serialized item escrow.
    std::optional<basecamp_platform_recipe_work> recipe_work;
    // Typed upgrade_work parameters reuse the same task-owned Item escrow;
    // upgrade completion never publishes an Item directly to an external
    // holder.
    std::optional<basecamp_platform_upgrade_work> upgrade_work;
    std::vector<basecamp_platform_recipe_escrow_item> recipe_escrow;
    // Non-zero only after the detached authoritative recipe settlement has
    // been committed into this task's escrow.  It is persisted so a reload
    // cannot mistake a completed-unclaimed escrow for an uncommitted recipe.
    std::uint64_t recipe_commit_marker = 0;
    // Non-zero only after a transactional upgrade has published its mapgen
    // and metadata change.  It makes completion idempotent across reloads.
    std::uint64_t upgrade_commit_marker = 0;
    // Non-zero only while an upgrade mapgen transaction is being applied.  A
    // save observed at this boundary must reconcile against authoritative
    // terrain and metadata before it can be retried or finalized.
    std::uint64_t upgrade_applying_marker = 0;
    // Invalid persisted escrow is isolated in-place so recovery tooling can
    // inspect it without silently dropping an owned Item value.
    bool recipe_recovery_required = false;
    // This is runtime-only state.  Active records set it after deserialization
    // or an actor unload and keep the durable record alive until the exact
    // actor lifetime is seen again.
    bool awaiting_reconciliation = false; // NOLINT(cata-serialize)
};

/**
 * Native context handed to one registered Platform task executor.
 *
 * The basecamp layer owns lookup, staging, and final swaps.  A kind executor
 * owns only its typed lifecycle semantics through this context; it never
 * receives a UI mission or a raw JSON object.
 */
struct basecamp_platform_task_execution_context {
    basecamp *camp = nullptr;
    basecamp_platform_task *task = nullptr;
    npc_ptr worker;
    std::vector<basecamp_platform_task> *staged_tasks = nullptr;
    std::vector<npc_ptr> *staged_assigned = nullptr;
    std::vector<basecamp_resource> *staged_resources = nullptr;
    std::int64_t staged_food_delta_kcal = 0;
    std::int64_t staged_food_liability_kcal = 0;
    bool commit_worker_assignment = false;
    bool commit_worker_release = false;
    const std::vector<basecamp_platform_recipe_escrow_item> *recipe_escrow = nullptr;
    const std::vector<basecamp_platform_recipe_escrow_item> *recipe_original_escrow = nullptr;
    bool recipe_completion = false;
    bool recipe_claim = false;
    bool upgrade_completion = false;
    // These two flags are used only by the upgrade executor's staged
    // transaction.  The prepare pass may set an applying marker; the commit
    // pass is deliberately no-fail and only publishes already-prepared
    // detached values after mapgen succeeds.
    bool upgrade_prepare_only = false;
    bool upgrade_commit_ready = false;
    time_point now = calendar::before_time_starts;
    time_duration duration = time_duration::from_turns( 0 );
    bool complete = false;
};

using basecamp_platform_task_executor_dispatch = bool ( * )(
        basecamp_platform_task_operation operation,
        basecamp_platform_task_execution_context &context, std::string &error );

/**
 * The single native registry entry for a Platform camp-task kind.
 *
 * The executor owns the parameter schema and explicitly declares every
 * lifecycle operation it can perform.  UI mission kinds are not registry
 * entries and cannot reach the Platform task API through this boundary.
 */
struct basecamp_platform_task_kind_executor {
    std::string_view kind;
    std::string_view parameter_schema;
    bool supports_preflight = false;
    bool supports_resolve = false;
    bool supports_start = false;
    bool supports_cancel = false;
    bool supports_complete = false;
    bool ( *validate_parameters )( std::string_view parameters,
                                   std::string &error ) = nullptr;
    basecamp_platform_task_executor_dispatch dispatch = nullptr;
};

const basecamp_platform_task_kind_executor *find_basecamp_platform_task_executor(
    std::string_view kind ) noexcept;
bool validate_basecamp_platform_task_kind(
    std::string_view kind, std::string_view parameters,
    basecamp_platform_task_operation operation, std::string &error );
bool dispatch_basecamp_platform_task(
    std::string_view kind, basecamp_platform_task_operation operation,
    basecamp_platform_task_execution_context &context, std::string &error );

bool validate_basecamp_platform_resource_work(
    const basecamp_platform_resource_work &work, std::string &error );
bool validate_basecamp_platform_recipe_work(
    const basecamp_platform_recipe_work &work, std::string &error );
bool validate_basecamp_platform_upgrade_work(
    const basecamp_platform_upgrade_work &work, std::string &error );
/** Resolve blueprint mirror/rotation flags for an exact camp direction. */
bool basecamp_upgrade_orientation_flags(
    const recipe_id &recipe, const point_rel_omt &direction,
    bool &mirror_horizontal, bool &mirror_vertical, int &rotation,
    std::string_view base_error_message, const std::string &actor );

/** Keep newly created task ids above ids restored from a save. */
void reserve_platform_task_id( std::uint64_t id );
/** Keep newly created expansion ids above ids restored from a save. */
void reserve_platform_expansion_id( std::uint64_t id );

std::string basecamp_platform_task_state_name( basecamp_platform_task_state state );
std::optional<basecamp_platform_task_state>
basecamp_platform_task_state_from_name( std::string_view name );

struct basecamp_upgrade {
    std::string bldg;
    mapgen_arguments args;
    translation name;
    bool avail = false;
    bool in_progress = false;
};

struct expansion_salt_water_pipe_segment {
    tripoint_abs_omt point;
    bool started;
    bool finished;
};

struct expansion_salt_water_pipe {
    point_rel_omt expansion;
    point_rel_omt connection_direction;
    std::vector<expansion_salt_water_pipe_segment> segments;
};

#endif // CATA_SRC_BASECAMP_TYPES_PLATFORM_H
