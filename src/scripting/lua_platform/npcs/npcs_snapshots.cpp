#include "scripting/lua_platform/npcs/npcs_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
#include "sim/world/world_runtime.h"
#include "domains/missions/mission.h"
#include "domains/npc/npc.h"

namespace cata::lua_platform::npcs_detail
{

namespace
{

bool live_mission_pointer( const ccb::sim::WorldRuntime *world, const mission *candidate )
{
    if( candidate == nullptr || world == nullptr || world->missions() == nullptr ) {
        return false;
    }
    const std::vector<mission *> live = world->missions()->get_all_active();
    return std::find( live.begin(), live.end(), candidate ) != live.end();
}

template<typename Mapping, typename Value>
std::string reverse_string_lookup( const Mapping &mapping, const Value &value )
{
    for( const auto &entry : mapping ) {
        if( entry.second == value ) {
            return entry.first;
        }
    }
    return std::string();
}

} // namespace

std::string lowercase_ascii( std::string value )
{
    std::transform( value.begin(), value.end(), value.begin(),
    []( const unsigned char ch ) {
        return static_cast<char>( std::tolower( ch ) );
    } );
    return value;
}

void require_npc_class_id(
    const script_game_id &id, const std::string_view api_name )
{
    if( id.kind() != "npc_class" ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires GameId<npc_class>" );
    }
    if( !id.is_valid() ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires a valid GameId<npc_class>" );
    }
}

void require_npc_domain_id(
    const script_game_id &id, const std::string_view kind,
    const std::string_view api_name )
{
    if( id.kind() != kind || !id.is_valid() ) {
        throw std::invalid_argument(
            std::string( api_name ) + " requires a valid GameId<" +
            std::string( kind ) + ">" );
    }
}

// These operations have two live participants.  Resolve both from the
// handles captured by the caller before touching either native object; in
// particular, never recover the avatar through a world or player
// singleton after the NPC handle has been accepted.
bool resolve_exact_npc_with_avatar_owner(
    const game_handle &npc_handle, const game_handle &avatar_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation, npc *&npc_value,
    Character *&avatar_value, std::optional<game_handle_error> &error )
{
    npc_value = resolve_exact_npc(
                    npc_handle, runtime_generation, world_generation, error );
    if( npc_value == nullptr ) {
        avatar_value = nullptr;
        return false;
    }
    avatar_value = resolve_exact_avatar(
                       avatar_handle, runtime_generation,
                       world_generation, error );
    return avatar_value != nullptr;
}

game_handle make_npc_handle(
    npc &entry, const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const tripoint_abs_ms position =
        entry.pos_abs();
    return game_handle::from_creature(
    entry, {
        "npc", entry.getID().get_value(),
        position.x(), position.y(), position.z(), {}
    },
    runtime_generation, world_generation );
}

sol::table snapshot_opinion(
    sol::state_view lua, const npc_opinion snapshot )
{
    sol::table result = lua.create_table();
    result["trust"] = snapshot.trust;
    result["fear"] = snapshot.fear;
    result["value"] = snapshot.value;
    result["anger"] = snapshot.anger;
    result["owed"] = snapshot.owed;
    result["sold"] = snapshot.sold;
    return result;
}

npc_ai_rules_snapshot capture_ai_rules( const npc &entry )
{
    const npc_follower_rules &rules = entry.rules;
    npc_ai_rules_snapshot snapshot;
    snapshot.aim = reverse_string_lookup( aim_rule_strs, rules.aim );
    snapshot.engagement = reverse_string_lookup(
                              combat_engagement_strs, rules.engagement );
    snapshot.cbm_recharge = reverse_string_lookup(
                                cbm_recharge_strs, rules.cbm_recharge );
    snapshot.cbm_reserve = reverse_string_lookup(
                               cbm_reserve_strs, rules.cbm_reserve );
    snapshot.allies.reserve( ally_rule_strs.size() );
    snapshot.base_allies.reserve( ally_rule_strs.size() );
    snapshot.overrides.reserve( ally_rule_strs.size() );
    for( const auto &rule_entry : ally_rule_strs ) {
        if( rules.has_flag( rule_entry.second.rule ) ) {
            snapshot.allies.push_back( rule_entry.first );
        }
        if( rules.has_flag( rule_entry.second.rule, false ) ) {
            snapshot.base_allies.push_back( rule_entry.first );
        }
        if( rules.has_override_enable( rule_entry.second.rule ) ) {
            snapshot.overrides.emplace_back(
                rule_entry.first, rules.has_override( rule_entry.second.rule ) );
        }
    }
    snapshot.pickup_whitelist = !rules.pickup_whitelist->empty();
    return snapshot;
}

sol::table snapshot_ai_rules(
    sol::state_view lua, const npc_ai_rules_snapshot &snapshot )
{
    sol::table result = lua.create_table();
    result["aim"] = snapshot.aim;
    result["engagement"] = snapshot.engagement;
    result["cbm_recharge"] = snapshot.cbm_recharge;
    result["cbm_reserve"] = snapshot.cbm_reserve;
    sol::table allies = lua.create_table();
    sol::table base_allies = lua.create_table();
    sol::table overrides = lua.create_table();
    for( std::size_t index = 0; index < snapshot.allies.size(); ++index ) {
        allies[index + 1] = snapshot.allies[index];
    }
    for( std::size_t index = 0; index < snapshot.base_allies.size(); ++index ) {
        base_allies[index + 1] = snapshot.base_allies[index];
    }
    for( const auto &entry : snapshot.overrides ) {
        overrides[entry.first] = entry.second;
    }
    result["allies"] = std::move( allies );
    result["base_allies"] = std::move( base_allies );
    result["overrides"] = std::move( overrides );
    result["pickup_whitelist"] = snapshot.pickup_whitelist;
    return result;
}

companion_assignment_snapshot_data capture_companion_assignment(
    const npc &entry )
{
    companion_assignment_snapshot_data snapshot;
    snapshot.companion = entry.get_companion_mission();
    snapshot.assigned = entry.has_companion_mission();
    snapshot.source_role = entry.companion_mission_role_id;
    snapshot.departure_time = entry.companion_mission_time;
    snapshot.return_time = entry.companion_mission_time_ret;
    snapshot.return_due = snapshot.assigned &&
                          snapshot.return_time != calendar::before_time_starts &&
                          snapshot.return_time <= calendar::now( entry.world() );
    snapshot.exertion = entry.companion_mission_exertion;
    snapshot.travel_time = entry.companion_mission_travel_time;
    snapshot.point_count = entry.companion_mission_points.size();
    snapshot.inventory_stacks = entry.companion_mission_inv.size();
    return snapshot;
}

sol::table snapshot_companion_assignment(
    sol::state_view lua, const companion_assignment_snapshot_data &snapshot )
{
    sol::table result = lua.create_table();
    result["assigned"] = snapshot.assigned;
    result["source_role"] = snapshot.source_role;
    result["role"] = snapshot.companion.role_id;
    result["kind"] =
        io::enum_to_string( snapshot.companion.miss_id.id );
    result["parameters"] =
        snapshot.companion.miss_id.parameters;
    if( snapshot.companion.position == tripoint_abs_omt::invalid ) {
        result["position"] = sol::nil;
    } else {
        result["position"] =
            script_tripoint_coord::from_native(
                coords::origin::abs,
                coords::scale::overmap_terrain,
                snapshot.companion.position.raw() );
    }
    if( snapshot.companion.destination ) {
        result["destination"] =
            script_tripoint_coord::from_native(
                coords::origin::abs,
                coords::scale::overmap_terrain,
                snapshot.companion.destination->raw() );
    } else {
        result["destination"] = sol::nil;
    }
    result["departure_time"] =
        script_time_point::from_native(
            snapshot.departure_time );
    result["return_time"] =
        script_time_point::from_native(
            snapshot.return_time );
    result["return_due"] = snapshot.return_due;
    result["exertion"] = snapshot.exertion;
    result["travel_time"] =
        script_time_duration::from_native(
            snapshot.travel_time );
    result["point_count"] = snapshot.point_count;
    result["inventory_stacks"] = snapshot.inventory_stacks;
    return result;
}

npc_snapshot_data capture_npc_snapshot(
    npc &entry, const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    npc_snapshot_data snapshot( make_npc_handle(
                                    entry, runtime_generation, world_generation ) );
    snapshot.id = entry.getID().get_value();
    snapshot.unique_id = entry.get_unique_id();
    snapshot.assigned_missions_value = entry.assigned_missions_value();
    snapshot.name = entry.get_name();
    snapshot.display_name = entry.display_name();
    snapshot.position = entry.pos_abs();
    snapshot.class_id = entry.myclass.str();
    if( !entry.idz.is_null() ) {
        snapshot.template_id = entry.idz.str();
    }
    const faction_id faction = entry.get_fac_id();
    if( !faction.is_null() ) {
        snapshot.faction_id = faction.str();
    }
    const npc_attitude attitude = entry.get_attitude();
    snapshot.attitude = npc_attitude_id( attitude );
    snapshot.attitude_name = npc_attitude_name( attitude );
    snapshot.mission = io::enum_to_string( entry.mission );
    snapshot.status = entry.get_current_status();
    snapshot.activity = entry.get_current_activity();
    snapshot.male = entry.get_gender();
    snapshot.dead = entry.is_dead();
    snapshot.hallucination = entry.is_hallucination();
    snapshot.enemy = entry.is_enemy();
    const ccb::sim::WorldRuntime *const world =
        entry.world() != nullptr ? entry.world() : runtime_generation.world_runtime();
    snapshot.friendly = ( world != nullptr && world->primary_avatar() != nullptr )
                        ? entry.is_friendly( world->u() ) : false;
    snapshot.following = entry.is_following();
    snapshot.player_ally = entry.is_player_ally();
    snapshot.leader = entry.is_leader();
    snapshot.guarding = entry.is_guarding();
    snapshot.patrolling = entry.is_patrolling();
    snapshot.shopkeeper = entry.is_shopkeeper();
    snapshot.restock_turn = to_turn<std::int64_t>( entry.restock_time() );
    snapshot.faction_representative = entry.faction_representative;
    snapshot.first_topic = entry.chatbin.first_topic;
    snapshot.companion_role = entry.companion_mission_role_id;
    snapshot.companion_assignment = capture_companion_assignment( entry );
    snapshot.assigned_camp = entry.assigned_camp;
    snapshot.available_missions = entry.chatbin.missions.size();
    snapshot.assigned_missions = entry.chatbin.missions_assigned.size();
    const mission *selected_mission = entry.chatbin.mission_selected;
    const bool selected_live = live_mission_pointer( world, selected_mission );
    snapshot.selected_mission_stale = selected_mission != nullptr && !selected_live;
    if( selected_live ) {
        snapshot.selected_mission = selected_mission_snapshot_data {
            selected_mission->get_id(),
            selected_mission->identity_generation(),
            selected_mission->mission_id().str(),
            selected_mission->is_assigned(),
            selected_mission->in_progress(),
            selected_mission->has_failed(),
            selected_mission->has_generic_rewards()
        };
    }
    snapshot.travelling = !entry.mind().omt_path.empty();
    snapshot.ai_rules = capture_ai_rules( entry );
    snapshot.opinion = entry.op_of_u;
    // Preserve negative values in the native signed personality fields.
    // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
    snapshot.aggression = entry.personality.aggression;
    // Preserve negative values in the native signed personality fields.
    // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
    snapshot.bravery = entry.personality.bravery;
    // Preserve negative values in the native signed personality fields.
    // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
    snapshot.collector = entry.personality.collector;
    // Preserve negative values in the native signed personality fields.
    // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
    snapshot.altruism = entry.personality.altruism;
    return snapshot;
}

sol::table snapshot_npc(
    sol::state_view lua, const npc_snapshot_data &snapshot,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::table result = lua.create_table();
    result["handle"] = snapshot.handle;
    result["id"] = snapshot.id;
    result["unique_id"] = snapshot.unique_id;
    result["assigned_missions_value"] = snapshot.assigned_missions_value;
    result["name"] = snapshot.name;
    result["display_name"] = snapshot.display_name;
    result["position"] = script_tripoint_coord::from_native(
                             coords::origin::abs, coords::scale::map_square,
                             snapshot.position.raw() );
    result["class"] = script_game_id( "npc_class", snapshot.class_id );
    if( snapshot.template_id ) {
        result["template"] = script_game_id( "npc_template", *snapshot.template_id );
    } else {
        result["template"] = sol::nil;
    }
    if( snapshot.faction_id ) {
        result["faction"] = script_game_id( "faction", *snapshot.faction_id );
    } else {
        result["faction"] = sol::nil;
    }
    result["attitude"] = snapshot.attitude;
    result["attitude_name"] = snapshot.attitude_name;
    result["mission"] = snapshot.mission;
    result["status"] = snapshot.status;
    result["activity"] = snapshot.activity;
    result["male"] = snapshot.male;
    result["dead"] = snapshot.dead;
    result["hallucination"] = snapshot.hallucination;
    result["enemy"] = snapshot.enemy;
    result["friendly"] = snapshot.friendly;
    result["following"] = snapshot.following;
    result["player_ally"] = snapshot.player_ally;
    result["leader"] = snapshot.leader;
    result["guarding"] = snapshot.guarding;
    result["patrolling"] = snapshot.patrolling;
    result["shopkeeper"] = snapshot.shopkeeper;
    result["restock_turn"] = snapshot.restock_turn;
    result["faction_representative"] = snapshot.faction_representative;
    result["first_topic"] = snapshot.first_topic;
    result["companion_role"] = snapshot.companion_role;
    result["companion_assignment"] = snapshot_companion_assignment(
                                         lua, snapshot.companion_assignment );
    result["has_assigned_camp"] = snapshot.assigned_camp.has_value();
    if( snapshot.assigned_camp ) {
        result["assigned_camp"] = script_tripoint_coord::from_native(
                                      coords::origin::abs,
                                      coords::scale::overmap_terrain,
                                      snapshot.assigned_camp->raw() );
    } else {
        result["assigned_camp"] = sol::nil;
    }
    sol::table dialogue_missions = lua.create_table();
    dialogue_missions["available_count"] = snapshot.available_missions;
    dialogue_missions["assigned_count"] = snapshot.assigned_missions;
    dialogue_missions["selected_stale"] = snapshot.selected_mission_stale;
    if( !snapshot.selected_mission ) {
        dialogue_missions["selected"] = sol::nil;
    } else {
        sol::table selected = lua.create_table();
        selected["token"] = mission_token(
                                snapshot.selected_mission->uid,
                                snapshot.selected_mission->identity_generation,
                                runtime_generation, world_generation );
        selected["uid"] = snapshot.selected_mission->uid;
        selected["id"] = script_game_id( "mission", snapshot.selected_mission->id );
        selected["assigned"] = snapshot.selected_mission->assigned;
        selected["in_progress"] = snapshot.selected_mission->in_progress;
        selected["failed"] = snapshot.selected_mission->failed;
        selected["has_generic_rewards"] = snapshot.selected_mission->has_generic_rewards;
        dialogue_missions["selected"] = std::move( selected );
    }
    result["dialogue_missions"] = std::move( dialogue_missions );
    result["travelling"] = snapshot.travelling;
    result["ai_rules"] = snapshot_ai_rules( lua, snapshot.ai_rules );
    result["opinion"] = snapshot_opinion( lua, snapshot.opinion );
    sol::table personality = lua.create_table();
    personality["aggression"] = snapshot.aggression;
    personality["bravery"] = snapshot.bravery;
    personality["collector"] = snapshot.collector;
    personality["altruism"] = snapshot.altruism;
    result["personality"] = std::move( personality );
    return result;
}

} // namespace cata::lua_platform::npcs_detail

#endif // CATA_ENABLE_LUA_PLATFORM
