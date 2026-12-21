#include "domains/savegame/savegame_internal.h"

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_actor.h"
#include "activities/activity_actor_definitions.h"
#include "activities/activity_type.h"
#include "domains/character/addiction.h"
#include "domains/items/auto_pickup.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/cata_variant.h"
#include "domains/character/character_id.h"
#include "domains/character/character_martial_arts.h"
#include "domains/map/clzones.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue_chatbin.h"
#include "domains/character/effect.h"
#include "domains/npc/faction.h"
#include "domains/items/flag.h"
#include "domains/items/inventory.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_source.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/magic.h"
#include "domains/map/map_memory.h"
#include "domains/missions/mission.h"
#include "domains/character/morale.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/pathfinding.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/systems/profession.h"
#include "domains/character/proficiency.h"
#include "domains/vehicles/radio_car_control.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/scenario.h"
#include "sim/world/world_runtime.h"
#include "domains/character/skill.h"
#include "domains/character/stomach.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/character/vitamin.h"
#include "domains/npc/npc.h"

void npc_personality::deserialize( const JsonObject &data )
{
    data.allow_omitted_members();
    int tmpagg = 0;
    int tmpbrav = 0;
    int tmpcol = 0;
    int tmpalt = 0;
    if( data.read( "aggression", tmpagg ) &&
        data.read( "bravery", tmpbrav ) &&
        data.read( "collector", tmpcol ) &&
        data.read( "altruism", tmpalt ) ) {
        aggression = static_cast<signed char>( tmpagg );
        bravery = static_cast<signed char>( tmpbrav );
        collector = static_cast<signed char>( tmpcol );
        altruism = static_cast<signed char>( tmpalt );
    } else {
        debugmsg( "npc_personality: bad data" );
    }
}

void npc_personality::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "aggression", static_cast<int>( aggression ) );
    json.member( "bravery", static_cast<int>( bravery ) );
    json.member( "collector", static_cast<int>( collector ) );
    json.member( "altruism", static_cast<int>( altruism ) );
    json.end_object();
}

void npc_opinion::deserialize( const JsonObject &data )
{
    data.allow_omitted_members();
    data.read( "trust", trust );
    data.read( "fear", fear );
    data.read( "value", value );
    data.read( "anger", anger );
    data.read( "owed", owed );
    data.read( "sold", sold );
}

void npc_opinion::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "trust", trust );
    json.member( "fear", fear );
    json.member( "value", value );
    json.member( "anger", anger );
    json.member( "owed", owed );
    json.member( "sold", sold );
    json.end_object();
}

void job_data::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "task_priorities", task_priorities );
    json.member( "fetch_history", fetch_history );
    json.end_object();
}

void job_data::deserialize( const JsonValue &jv )
{
    if( jv.test_object() ) {
        JsonObject jo = jv;
        jo.allow_omitted_members();
        jo.read( "task_priorities", task_priorities );
        jo.read( "fetch_history", fetch_history );
    }
}

/*
 * load npc
 */
void npc::deserialize( const JsonObject &data )
{
    load( data );
}

namespace
{

void load_npc_positions( npc &who, const JsonObject &data )
{
    if( !data.has_member( "location" ) ) {
        point_abs_sm submap_coords;
        data.read( "submap_coords", submap_coords );
        const tripoint_bub_ms pos = ccb::internal::savegame_split::read_legacy_creature_pos( data );
        who.set_pos_abs_only( tripoint_abs_ms( project_to<coords::ms>( submap_coords ),
                                               0 ) + tripoint( pos.x() % SEEX, pos.y() % SEEY, pos.z() ) );
        std::optional<tripoint_bub_ms> opt;
        if( data.read( "last_player_seen_pos", opt ) && opt ) {
            who.last_player_seen_pos = who.pos_abs() + ( *opt - pos );
        }
        if( data.read( "pulp_location", opt ) && opt ) {
            who.pulp_location = who.pos_abs() + ( *opt - pos );
        }
        tripoint_abs_ms tmp;
        if( data.read( "guardx", tmp.x() ) && data.read( "guardy", tmp.y() ) &&
            data.read( "guardz", tmp.z() ) &&
            tmp != tripoint_abs_ms::min ) {
            who.guard_pos = tmp;
        }
        if( data.read( "chair_pos", tmp ) && tmp != tripoint_abs_ms::min ) {
            who.chair_pos = tmp;
        }
        if( data.read( "wander_pos", tmp ) && tmp != tripoint_abs_ms::min ) {
            who.wander_pos = tmp;
        }
    } else {
        data.read( "last_player_seen_pos", who.last_player_seen_pos );
        data.read( "guard_pos", who.guard_pos );
        data.read( "pulp_location", who.pulp_location );
        data.read( "chair_pos", who.chair_pos );
        data.read( "wander_pos", who.wander_pos );
    }
}

void load_npc_mission_and_attitude( npc &who, const JsonObject &data,
                                    character_id &follower_leader, npc_attitude &attitude,
                                    npc_attitude &previous_attitude )
{
    int misstmp = 0;
    if( data.read( "mission", misstmp ) ) {
        who.mission = static_cast<npc_mission>( misstmp );
        static const std::set<npc_mission> legacy_missions = { NPC_MISSION_LEGACY_1 };
        if( legacy_missions.count( who.mission ) > 0 ) {
            who.mission = NPC_MISSION_NULL;
        }
    }
    if( data.read( "previous_mission", misstmp ) ) {
        who.previous_mission = static_cast<npc_mission>( misstmp );
        static const std::set<npc_mission> legacy_missions = { NPC_MISSION_LEGACY_1 };
        if( legacy_missions.count( who.previous_mission ) > 0 ) {
            who.previous_mission = NPC_MISSION_NULL;
        }
    }

    faction_id facID;
    if( data.read( "my_fac", facID ) ) {
        const bool valid_fac = who.world() != nullptr && who.world()->factions() != nullptr ?
                               who.world()->factions()->is_valid( facID ) :
                               npc_factions::is_valid( facID );
        if( valid_fac ) {
            who.identity().fac_id = facID;
        } else {
            who.identity().fac_id = faction_id::NULL_ID();
        }
    }
    int temp_fac_api_ver = 0;
    if( data.read( "faction_api_ver", temp_fac_api_ver ) ) {
        who.identity().faction_api_version = temp_fac_api_ver;
    } else {
        who.identity().faction_api_version = 0;
    }

    follower_leader = character_id();
    data.read( "follower_leader", follower_leader );
    int atttmp = 0;
    if( data.read( "attitude", atttmp ) ) {
        attitude = static_cast<npc_attitude>( atttmp );
        static const std::set<npc_attitude> legacy_attitudes = {{
                NPCATT_LEGACY_1, NPCATT_LEGACY_2, NPCATT_LEGACY_3,
                NPCATT_LEGACY_4, NPCATT_LEGACY_5, NPCATT_LEGACY_6
            }
        };
        if( legacy_attitudes.count( attitude ) > 0 ) {
            attitude = NPCATT_NULL;
        }
    }
    if( data.read( "previous_attitude", atttmp ) ) {
        previous_attitude = static_cast<npc_attitude>( atttmp );
        static const std::set<npc_attitude> legacy_attitudes = {{
                NPCATT_LEGACY_1, NPCATT_LEGACY_2, NPCATT_LEGACY_3,
                NPCATT_LEGACY_4, NPCATT_LEGACY_5, NPCATT_LEGACY_6
            }
        };
        if( legacy_attitudes.count( previous_attitude ) > 0 ) {
            previous_attitude = NPCATT_NULL;
        }
    }
}

void load_npc_companion_mission( npc &who, const JsonObject &data,
                                 npc_companion_mission &comp_mission )
{
    std::string comp_miss_role;
    tripoint_abs_omt comp_miss_pt;
    std::string companion_mission_role;
    time_point companion_mission_t = calendar::turn_zero;
    time_point companion_mission_t_r = calendar::turn_zero;
    float companion_mission_e = 1.0f;
    time_duration companion_mission_t_t;

    data.read( "comp_mission_id", comp_mission.miss_id );

    if( data.read( "comp_mission_pt", comp_miss_pt ) ) {
        comp_mission.position = comp_miss_pt;
    }

    if( data.read( "comp_mission_role", comp_miss_role ) ) {
        comp_mission.role_id = comp_miss_role;
    }

    if( data.read( "companion_mission_role_id", companion_mission_role ) ) {
        who.companion_mission_role_id = companion_mission_role;
    }

    who.companion_mission_points.clear();
    std::vector<tripoint_abs_omt> companion_mission_pts;
    data.read( "companion_mission_points", companion_mission_pts );
    for( auto pt : companion_mission_pts ) {
        who.companion_mission_points.push_back( pt );
    }

    if( !data.read( "companion_mission_time", companion_mission_t ) ) {
        who.companion_mission_time = calendar::before_time_starts;
    } else {
        who.companion_mission_time = companion_mission_t;
    }

    if( !data.read( "companion_mission_time_ret", companion_mission_t_r ) ) {
        who.companion_mission_time_ret = calendar::before_time_starts;
    } else {
        who.companion_mission_time_ret = companion_mission_t_r;
    }

    if( data.read( "companion_mission_exertion", companion_mission_e ) ) {
        who.companion_mission_exertion = companion_mission_e;
    }

    if( data.read( "companion_mission_travel_time", companion_mission_t_t ) ||
        data.read( "comp_mission_travel_time", companion_mission_t_t ) ) {
        who.companion_mission_travel_time = companion_mission_t_t;
    }

    who.companion_mission_inv.clear();
    if( data.has_member( "companion_mission_inv" ) ) {
        who.companion_mission_inv.json_load_items( data.get_member( "companion_mission_inv" ) );
    }

    if( !data.read( "restock", who.restock ) ) {
        who.restock = calendar::before_time_starts;
    }
}

} // namespace

void npc::load( const JsonObject &data )
{
    if( world() != nullptr && data.world() == nullptr ) {
        data.bind_world( world() );
    } else if( world() == nullptr && data.world() != nullptr ) {
        bind_world( data.world() );
    }
    Character::load( data );
    if( !data.read( "last_live_environment_update", last_live_environment_update ) ) {
        last_live_environment_update = calendar::before_time_starts;
    }
    clear_bodytemp_target_environment();
    load_npc_positions( *this, data );

    std::string act_id;
    data.read( "marked_for_death", marked_for_death );
    data.read( "dead", dead );
    data.read( "patience", patience );
    if( data.has_string( "myclass" ) ) {
        data.read( "myclass", myclass );
    }
    if( data.has_string( "idz" ) ) {
        data.read( "idz", idz );
    } else {
        idz = string_id<npc_template>( myclass.str() );
    }
    migrate_death_effects();
    data.read( "known_to_u", known_to_u );
    data.read( "personality", personality );

    data.read( "goalx", goal.x() );
    data.read( "goaly", goal.y() );
    data.read( "goalz", goal.z() );

    if( data.read( "current_activity_id", act_id ) ) {
        current_activity_id = activity_id( act_id );
    } else if( mind_.activity ) {
        current_activity_id = mind_.activity.id();
    }

    data.read( "assigned_camp", assigned_camp );
    data.read( "job", job );

    load_npc_mission_and_attitude( *this, data, follower_leader_, attitude, previous_attitude );
    load_npc_companion_mission( *this, data, comp_mission );

    data.read( "op_of_u", op_of_u );
    legacy_opinion_owner = character_id();
    data.read( "op_of_u_owner", legacy_opinion_owner );
    opinions.clear();
    for( const JsonObject entry : data.get_array( "opinions" ) ) {
        character_id who;
        entry.read( "character", who );
        npc_opinion opinion;
        entry.read( "opinion", opinion );
        if( who.is_valid() && who != opinion_owner() ) {
            opinions.emplace( who, opinion );
        }
    }
    data.read( "faction_representative", faction_representative );
    data.read( "chatbin", chatbin );
    if( !data.read( "rules", rules ) ) {
        data.read( "misc_rules", rules );
        data.read( "combat_rules", rules );
    }
    real_weapon = item();
    data.read( "real_weapon", real_weapon );

    complaints.clear();
    for( const JsonMember member : data.get_object( "complaints" ) ) {
        time_point p = calendar::turn_zero;
        member.read( p );
        complaints.emplace( member.name(), p );
    }
    data.read( "unique_id", unique_id );
    std::uint64_t loaded_platform_identity_generation = 0;
    if( data.read( "platform_identity_generation", loaded_platform_identity_generation ) &&
        loaded_platform_identity_generation != 0 ) {
        platform_identity_generation_ = loaded_platform_identity_generation;
        reserve_platform_npc_identity_generation( platform_identity_generation_ );
    }
    if( data.world() == nullptr && world() != nullptr ) {
        data.bind_world( world() );
    }
    data.read( "may_activity_occupancy_after_end_items_loc",
               inventory_.may_activity_occupancy_after_end_items_loc );
}

/*
 * save npc
 */
void npc::serialize( JsonOut &json ) const
{
    json.start_object();
    // This must be after the json object has been started, so any super class
    // puts their data into the same json object.
    store( json );
    json.end_object();
}

void npc::store( JsonOut &json ) const
{
    Character::store( json );

    json.member( "last_live_environment_update", last_live_environment_update );

    json.member( "marked_for_death", marked_for_death );
    json.member( "dead", dead );
    json.member( "patience", patience );
    json.member( "myclass", myclass.str() );
    json.member( "idz", idz.str() );
    json.member( "known_to_u", known_to_u );
    json.member( "personality", personality );

    json.member( "last_player_seen_pos", last_player_seen_pos );

    json.member( "goalx", goal.x() );
    json.member( "goaly", goal.y() );
    json.member( "goalz", goal.z() );

    json.member( "guard_pos", guard_pos );
    json.member( "current_activity_id", current_activity_id.str() );
    json.member( "pulp_location", pulp_location );
    json.member( "assigned_camp", assigned_camp );
    json.member( "chair_pos", chair_pos );
    json.member( "wander_pos", wander_pos );
    json.member( "job", job );
    // TODO: stringid
    json.member( "mission", mission );
    json.member( "previous_mission", previous_mission );
    json.member( "faction_api_ver", identity_.faction_api_version );
    if( !identity_.fac_id.str().empty() ) { // set in constructor
        json.member( "my_fac", identity_.fac_id.c_str() );
    }
    json.member( "attitude", static_cast<int>( attitude ) );
    if( follower_leader_.is_valid() ) {
        json.member( "follower_leader", follower_leader_ );
    }
    json.member( "previous_attitude", static_cast<int>( previous_attitude ) );
    json.member( "op_of_u", op_of_u );
    json.member( "op_of_u_owner", opinion_owner() );
    json.member( "opinions" );
    json.start_array();
    for( const auto &entry : opinions ) {
        json.start_object();
        json.member( "character", entry.first );
        json.member( "opinion", entry.second );
        json.end_object();
    }
    json.end_array();
    json.member( "faction_representative", faction_representative );
    json.member( "chatbin" );
    chatbin.serialize( json, world() );
    json.member( "rules", rules );

    if( !real_weapon.is_null() ) {
        json.member( "real_weapon", real_weapon ); // also saves contents
    }

    json.member( "comp_mission_id", comp_mission.miss_id );
    json.member( "comp_mission_pt", comp_mission.position );
    json.member( "comp_mission_role", comp_mission.role_id );
    json.member( "companion_mission_role_id", companion_mission_role_id );
    json.member( "companion_mission_points", companion_mission_points );
    json.member( "companion_mission_time", companion_mission_time );
    json.member( "companion_mission_time_ret", companion_mission_time_ret );
    json.member( "companion_mission_exertion", companion_mission_exertion );
    json.member( "companion_mission_travel_time", companion_mission_travel_time );
    json.member( "companion_mission_inv" );
    companion_mission_inv.json_save_items( json );
    json.member( "restock", restock );

    json.member( "complaints", complaints );
    json.member( "unique_id", unique_id );
    json.member( "platform_identity_generation", platform_identity_generation_ );
    json.member( "may_activity_occupancy_after_end_items_loc",
                 inventory_.may_activity_occupancy_after_end_items_loc );
}

void npc_follower_rules::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "engagement", static_cast<int>( engagement ) );
    json.member( "aim", static_cast<int>( aim ) );
    json.member( "burst", static_cast<int>( burst ) );
    json.member( "allow_sweep", allow_sweep );
    json.member( "cbm_reserve", static_cast<int>( cbm_reserve ) );
    json.member( "cbm_recharge", static_cast<int>( cbm_recharge ) );

    // serialize the flags so they can be changed between save games
    for( const auto &rule : ally_rule_strs ) {
        json.member( "rule_" + rule.first, has_flag( rule.second.rule, false ) );
    }
    for( const auto &rule : ally_rule_strs ) {
        json.member( "override_enable_" + rule.first, has_override_enable( rule.second.rule ) );
    }
    for( const auto &rule : ally_rule_strs ) {
        json.member( "override_" + rule.first, has_override( rule.second.rule ) );
    }

    json.member( "pickup_whitelist", *pickup_whitelist );

    json.end_object();
}

void npc_follower_rules::deserialize( const JsonObject &data )
{
    data.allow_omitted_members();
    int tmpeng = 0;
    data.read( "engagement", tmpeng );
    engagement = static_cast<combat_engagement>( tmpeng );
    int tmpaim = 0;
    data.read( "aim", tmpaim );
    aim = static_cast<aim_rule>( tmpaim );
    int saved_burst = static_cast<int>( burst_rule::ADAPTIVE );
    data.read( "burst", saved_burst );
    allow_sweep = data.get_bool( "allow_sweep", false );
    burst = saved_burst >= static_cast<int>( burst_rule::ADAPTIVE ) &&
            saved_burst <= static_cast<int>( burst_rule::FULL_AUTO )
            ? static_cast<burst_rule>( saved_burst ) : burst_rule::ADAPTIVE;
    int tmpreserve = static_cast<int>( cbm_reserve_rule::CBM_RESERVE_AUTO );
    data.read( "cbm_reserve", tmpreserve );
    cbm_reserve = static_cast<cbm_reserve_rule>( tmpreserve );
    int tmprecharge = static_cast<int>( cbm_recharge_rule::CBM_RECHARGE_AUTO );
    data.read( "cbm_recharge", tmprecharge );
    cbm_recharge = static_cast<cbm_recharge_rule>( tmprecharge );

    // Missing rules inherit current defaults; saved commands take precedence.
    const npc_follower_rules defaults;
    for( const auto &rule : ally_rule_strs ) {
        bool tmpflag = defaults.has_flag( rule.second.rule, false );
        // Legacy unprefixed values are superseded by explicitly saved rules.
        data.read( rule.first, tmpflag );
        data.read( "rule_" + rule.first, tmpflag );
        if( tmpflag ) {
            set_flag( rule.second.rule );
        } else {
            clear_flag( rule.second.rule );
        }
        tmpflag = false;
        data.read( "override_enable_" + rule.first, tmpflag );
        if( tmpflag ) {
            enable_override( rule.second.rule );
        } else {
            disable_override( rule.second.rule );
        }
        tmpflag = false;
        data.read( "override_" + rule.first, tmpflag );
        if( tmpflag ) {
            set_override( rule.second.rule );
        } else {
            clear_override( rule.second.rule );
        }

        // This and the following two entries are for legacy save game handling.
        // "avoid_combat" was renamed "follow_close" to better reflect behavior.
        if( data.has_member( "rule_avoid_combat" ) ) {
            data.read( "rule_avoid_combat", tmpflag );
            if( tmpflag ) {
                set_flag( ally_rule::follow_close );
            } else {
                clear_flag( ally_rule::follow_close );
            }
        }
        if( data.has_member( "override_enable_avoid_combat" ) ) {
            data.read( "override_enable_avoid_combat", tmpflag );
            if( tmpflag ) {
                enable_override( ally_rule::follow_close );
            } else {
                disable_override( ally_rule::follow_close );
            }
        }
        if( data.has_member( "override_avoid_combat" ) ) {
            data.read( "override_avoid_combat", tmpflag );
            if( tmpflag ) {
                set_override( ally_rule::follow_close );
            } else {
                clear_override( ally_rule::follow_close );
            }
        }
    }

    data.read( "pickup_whitelist", *pickup_whitelist );
}

void dialogue_chatbin::serialize( JsonOut &json, const ccb::sim::WorldRuntime *world ) const
{
    json.start_object();
    json.member( "first_topic", first_topic );
    json.member( "talk_radio", talk_radio );
    json.member( "talk_leader", talk_leader );
    json.member( "talk_friend", talk_friend );
    json.member( "talk_stole_item", talk_stole_item );
    json.member( "talk_wake_up", talk_wake_up );
    json.member( "talk_mug", talk_mug );
    json.member( "talk_stranger_aggressive", talk_stranger_aggressive );
    json.member( "talk_stranger_scared", talk_stranger_scared );
    json.member( "talk_stranger_wary", talk_stranger_wary );
    json.member( "talk_stranger_friendly", talk_stranger_friendly );
    json.member( "talk_stranger_neutral", talk_stranger_neutral );
    json.member( "talk_friend_guard", talk_friend_guard );
    json.member( "talk_mission_inquire", talk_mission_inquire );
    json.member( "talk_mission_describe_urgent", talk_mission_describe_urgent );

    if( mission_selected != nullptr ) {
        json.member( "mission_selected", mission_selected->get_id() );
    }
    json.member( "skill", skill );
    json.member( "style", style );
    json.member( "dialogue_spell", dialogue_spell );
    json.member( "proficiency", proficiency );
    json.member( "missions", mission::to_uid_vector( world, missions ) );
    json.member( "missions_assigned", mission::to_uid_vector( world, missions_assigned ) );
    json.end_object();
}

void dialogue_chatbin::deserialize( const JsonObject &data )
{
    data.allow_omitted_members();

    if( data.has_int( "first_topic" ) ) {
        int tmptopic = 0;
        data.read( "first_topic", tmptopic );
        first_topic = convert_talk_topic( static_cast<talk_topic_enum>( tmptopic ) );
    } else {
        data.read( "first_topic", first_topic );
    }
    data.read( "talk_radio", talk_radio );
    data.read( "talk_leader", talk_leader );
    data.read( "talk_friend", talk_friend );
    data.read( "talk_stole_item", talk_stole_item );
    data.read( "talk_wake_up", talk_wake_up );
    data.read( "talk_mug", talk_mug );
    data.read( "talk_stranger_aggressive", talk_stranger_aggressive );
    data.read( "talk_stranger_scared", talk_stranger_scared );
    data.read( "talk_stranger_wary", talk_stranger_wary );
    data.read( "talk_stranger_friendly", talk_stranger_friendly );
    data.read( "talk_stranger_neutral", talk_stranger_neutral );
    data.read( "talk_friend_guard", talk_friend_guard );
    data.read( "skill", skill );
    data.read( "style", style );
    data.read( "dialogue_spell", dialogue_spell );
    data.read( "proficiency", proficiency );
    data.read( "talk_mission_inquire", talk_mission_inquire );
    data.read( "talk_mission_describe_urgent", talk_mission_describe_urgent );

    std::vector<int> tmpmissions;
    data.read( "missions", tmpmissions );
    ccb::sim::WorldRuntime *const world = data.world();
    missions = ( world != nullptr && world->missions() != nullptr ) ?
               world->missions()->to_ptr_vector( tmpmissions, /* ok_missing */ true ) :
               std::vector<mission *>();
    std::vector<int> tmpmissions_assigned;
    data.read( "missions_assigned", tmpmissions_assigned );
    missions_assigned = ( world != nullptr && world->missions() != nullptr ) ?
                        world->missions()->to_ptr_vector( tmpmissions_assigned, /* ok_missing */ true ) :
                        std::vector<mission *>();

    int tmpmission_selected = 0;
    mission_selected = nullptr;
    if( data.read( "mission_selected", tmpmission_selected ) && tmpmission_selected != -1 &&
        world != nullptr && world->missions() != nullptr ) {
        mission_selected = world->missions()->find( tmpmission_selected, /* ok_missing */ true );
    }
}
