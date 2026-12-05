#include <algorithm>
#include <array>
#include <climits>
#include <cstdint>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "activity_actor.h"
#include "activity_actor_definitions.h"
#include "activity_type.h"
#include "addiction.h"
#include "auto_pickup.h"
#include "avatar.h"
#include "bionics.h"
#include "bodypart.h"
#include "calendar.h"
#include "cata_scope_helpers.h"
#include "cata_utility.h"
#include "cata_variant.h"
#include "character_id.h"
#include "character_martial_arts.h"
#include "clone_ptr.h"
#include "clzones.h"
#include "coordinates.h"
#include "craft_command.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "dialogue_chatbin.h"
#include "effect.h"
#include "enums.h"
#include "faction.h"
#include "flag.h"
#include "game_constants.h"
#include "inventory.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_source.h"
#include "itype.h"
#include "json.h"
#include "json_loader.h"
#include "kill_tracker.h"
#include "magic.h"
#include "map_memory.h"
#include "mission.h"
#include "morale.h"
#include "mp_actor_binding.h"
#include "mutation.h"
#include "options.h"
#include "overmapbuffer.h"
#include "pathfinding.h"
#include "pimpl.h"
#include "player_activity.h"
#include "player_identity.h"
#include "point.h"
#include "profession.h"
#include "proficiency.h"
#include "radio_car_control.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "rng.h"
#include "scenario.h"
#include "skill.h"
#include "stomach.h"
#include "temp_crafting_inventory.h"
#include "type_id.h"
#include "units.h"
#include "units_utility.h"
#include "vitamin.h"
#include "domains/character/char_mutations_ops.h"
#include "sim/world/world_runtime.h"

////////////////////////////////////////////////////////////////////////////////////////////////////
///// avatar.h

void avatar::serialize( JsonOut &json ) const
{
    json.start_object();

    store( json );

    json.end_object();
}

void avatar::store( JsonOut &json ) const
{
    Character::store( json );

    if( local_player_id.valid() ) {
        json.member( "local_player_id", local_player_id.str() );
    }

    // player-specific specifics
    if( identity_.prof != nullptr ) {
        json.member( "profession", identity_.prof->ident() );
    }
    if( world() != nullptr && world()->scenario() != nullptr ) {
        json.member( "scenario", world()->scenario()->ident() );
    }
    if( !identity_.hobbies.empty() ) {
        json.member( "hobbies" );
        json.start_array();
        for( const profession *hobby : identity_.hobbies ) {
            json.write( hobby->ident() );
        }
        json.end_array();
    }

    json.member( "followers", follower_ids );
    if( shadow_npc ) {
        json.member( "shadow_npc", *shadow_npc );
    }
    // someday, npcs may drive
    json.member( "controlling_vehicle", body_state_.controlling_vehicle );

    // npc: unimplemented, potentially useful


    // Player only, snippets they have read at least once.
    json.member( "snippets_read", snippets_read );

    json.member( "translocators", translocators );

    // mission stuff
    json.member( "active_point_of_interest_pos", active_point_of_interest.pos );
    json.member( "active_point_of_interest_text",
                 active_point_of_interest.pos == tripoint_abs_omt::invalid ? "" : active_point_of_interest.text );


    json.member( "points_of_interest" );
    json.start_array();
    for( const point_of_interest &entry : points_of_interest ) {
        json.start_object();
        json.member( "pos", entry.pos );
        json.member( "text", entry.text );
        json.end_object();
    }
    json.end_array();

    json.member( "assigned_invlet" );
    json.start_array();
    for( const auto &iter : inventory_.inv->assigned_invlet ) {
        json.start_array();
        json.write( iter.first );
        json.write( iter.second );
        json.end_array();
    }
    json.end_array();

    json.member( "invcache" );
    inventory_.inv->json_save_invcache( json );

    json.member( "calorie_diary", calorie_diary );

    json.member( "preferred_aiming_mode", preferred_aiming_mode );

    json.member( "power_prev_turn", power_prev_turn );
    json.member( "may_activity_occupancy_after_end_items_loc",
                 inventory_.may_activity_occupancy_after_end_items_loc );
}

void avatar::deserialize( const JsonObject &data )
{
    data.allow_omitted_members();
    load( data );
}

void avatar::load( const JsonObject &data, const JsonObject *legacy_kills )
{
    if( world() != nullptr && data.world() == nullptr ) {
        data.bind_world( world() );
    } else if( world() == nullptr && data.world() != nullptr ) {
        bind_world( data.world() );
    }
    // Validate before mutating the Character. A corrupt identity must not
    // silently become a new player, and an old save must clear any prior ID.
    player_id restored_player;
    if( data.has_member( "local_player_id" ) ) {
        try {
            restored_player = player_id( data.get_string( "local_player_id" ) );
        } catch( const std::invalid_argument & ) {
            data.throw_error_at( "local_player_id", "Invalid local player identity" );
        }
    }
    Character::load( data, legacy_kills );
    local_player_id = restored_player;

    std::string prof_ident = "(null)";
    if( data.read( "profession", prof_ident ) && string_id<profession>( prof_ident ).is_valid() ) {
        identity_.prof = &string_id<profession>( prof_ident ).obj();
    } else {
        //We are likely an older profession which has since been removed so just set to default.  This is only cosmetic after game start.
        identity_.prof = profession::generic();
    }

    std::vector<string_id<profession>> hobby_ids;
    data.read( "hobbies", hobby_ids );
    for( const profession_id &hobby : hobby_ids ) {
        identity_.hobbies.insert( identity_.hobbies.end(), &hobby.obj() );
    }

    data.read( "followers", follower_ids );
    if( data.has_member( "shadow_npc" ) ) {
        shadow_npc = std::make_unique<npc>();
        shadow_npc->bind_world( world() );
        data.read( "shadow_npc", *shadow_npc );
    }
    data.read( "controlling_vehicle", body_state_.controlling_vehicle );

    // Preserve the shared loader's identity. Re-grabbing here could bind a
    // different object before the saved map is loaded.
    refresh_grab_memory();

    ccb::domains::character::calc_mutation_levels( *this );
    ccb::domains::character::drench_mut_calc( *this );
    std::string scen_ident = "(null)";
    if( ccb::sim::WorldRuntime *const wr = world() ) {
        if( data.read( "scenario", scen_ident ) && string_id<scenario>( scen_ident ).is_valid() ) {
            wr->assign_scenario( &string_id<scenario>( scen_ident ).obj() );

            if( wr->scenario() != nullptr && !wr->scenario()->allowed_start( identity_.start_location ) ) {
                identity_.start_location = wr->scenario()->random_start_location( wr );
            }
        } else {
            const scenario *generic_scenario = scenario::generic();

            debugmsg( "Tried to use non-existent scenario '%s'. Setting to generic '%s'.",
                      scen_ident.c_str(), generic_scenario->ident().c_str() );
            wr->assign_scenario( generic_scenario );
        }
    } else {
        static_cast<void>( data.read( "scenario", scen_ident ) );
    }


    progression_.valid_autolearn_skills->clear(); // Invalidates the cache

    data.read( "translocators", translocators );

    for( JsonObject object : data.get_array( "points_of_interest" ) ) {
        point_of_interest poi;
        object.read( "pos", poi.pos );
        object.read( "text", poi.text );
        points_of_interest.push_back( poi );
    }

    if( !data.read( "active_point_of_interest_pos", active_point_of_interest.pos ) ) {
        active_point_of_interest.pos = tripoint_abs_omt::invalid;
        active_point_of_interest.text = "";
    } else {
        data.read( "active_point_of_interest_text", active_point_of_interest.text );
    }

    for( JsonArray pair : data.get_array( "assigned_invlet" ) ) {
        inventory_.inv->assigned_invlet[static_cast<char>( pair.get_int( 0 ) )] =
            itype_id( pair.get_string( 1 ) );
    }

    if( data.has_member( "invcache" ) ) {
        inventory_.inv->json_load_invcache( data.get_member( "invcache" ) );
    }

    data.read( "calorie_diary", calorie_diary );

    data.read( "preferred_aiming_mode", preferred_aiming_mode );

    if( data.has_member( "power_prev_turn" ) ) {
        data.read( "power_prev_turn", power_prev_turn );
    }

    data.read( "snippets_read", snippets_read );
    data.read( "may_activity_occupancy_after_end_items_loc",
               inventory_.may_activity_occupancy_after_end_items_loc );
}

////////////////////////////////////////////////////////////////////////////////////////////////////
///// npc.h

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

void dialogue_chatbin::serialize( JsonOut &json ) const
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
    json.member( "missions", mission::to_uid_vector( missions ) );
    json.member( "missions_assigned", mission::to_uid_vector( missions_assigned ) );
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
