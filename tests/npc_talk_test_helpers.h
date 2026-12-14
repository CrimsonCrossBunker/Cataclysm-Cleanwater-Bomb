#pragma once
#ifndef CATA_TESTS_NPC_TALK_TEST_HELPERS_H
#define CATA_TESTS_NPC_TALK_TEST_HELPERS_H

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_id.h"
#include "domains/worldgen/climate_seasons.h"
#include "domains/dialogue/dialogue_predicates.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_chatbin.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/character/player_session_state.h"
#include "legacy_frontends/menus/dialogue_win.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/systems/flexbuffer_json.h"
#include "game.h"
#include "domains/game/sim_world.h"
#include "domains/systems/global_vars.h"
#include "domains/systems/input_enums.h"
#include "domains/items/inventory.h"
#include "item.h"
#include "domains/items/item_category.h"
#include "domains/items/item_location.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/combat/kill_statistics.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "domains/character/player_identity.h"
#include "domains/dialogue/talker_npc.h"
#include "domains/systems/translation.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    #include "scripting/lua_platform/lua_platform_dialogue.h"
    #include "scripting/lua_platform/lua_platform_loader.h"
    #include "scripting/lua_platform/lua_platform_runtime.h"
    #include "scripting/lua_platform/lua_platform_sol.h"
#endif
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/systems/magic.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/missions/mission_dialogue.h"
#include "domains/creatures/monster.h"
#include "domains/character/mutation.h"
#include "domains/npc/npc.h"
#include "domains/npc/npc_lifetime.h"
#include "domains/npc/npc_opinion.h"
#include "domains/npc/npctalk.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/character/player_control.h"
#include "player_helpers.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/dialogue/talker_topic.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_thermal_ops.h"


inline const efftype_id effect_sleep( "sleep" );
inline const trait_id trait_WEB_WEAVER( "WEB_WEAVER" );

inline std::string gameplay_rng_state()
{
    std::ostringstream state;
    state << rng_get_engine();
    return state.str();
}


inline npc &create_test_talker( bool shopkeep = false )
{
    const string_id<npc_template> test_talker( shopkeep ? "test_shopkeep" : "test_talker" );
    const character_id model_id = get_map().place_npc( point_bub_ms( 25, 25 ), test_talker );
    g->load_npcs();

    npc *model_npc = g->find_npc( model_id );
    REQUIRE( model_npc != nullptr );

    for( const trait_id &tr : model_npc->get_mutations() ) {
        model_npc->unset_mutation( tr );
    }
    model_npc->identity().name = "Beta NPC";
    model_npc->set_hunger( 0 );
    model_npc->set_thirst( 0 );
    model_npc->set_sleepiness( 0 );
    model_npc->remove_effect( effect_sleep );
    // An ugly hack to prevent NPC falling asleep during testing due to massive sleepiness
    model_npc->set_mutation( trait_WEB_WEAVER );

    return *model_npc;
}

inline void gen_response_lines( dialogue &d, size_t expected_count )
{
    d.gen_responses( d.topic_stack.back() );
    for( talk_response &response : d.responses ) {
        response.create_option_line( d, "" );
    }
    if( d.responses.size() != expected_count ) {
        printf( "Test failure in %s\n", d.topic_stack.back().id.c_str() );
        for( talk_response &response : d.responses ) {
            printf( "response: %s\n", response.text.c_str() );
        }
    }
    CAPTURE( d.responses );
    REQUIRE( d.responses.size() == expected_count );
}

inline std::string gen_dynamic_line( dialogue &d )
{
    std::string challenge = d.dynamic_line( d.topic_stack.back() );
    return challenge;
}

inline void change_om_type( const std::string &new_type )
{
    const tripoint_abs_omt omt_pos( coords::project_to<coords::omt>( get_map().get_abs(
                get_player_character().pos_bub() ) ) );
    overmap_buffer.ter_set( omt_pos, oter_id( new_type ) );
}

inline npc &prep_test( dialogue &d, bool shopkeep = false )
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    cata::lua_platform::on_world_ready( true, &g->runtime() );
#endif
    map &here = get_map();
    clear_avatar();
    clear_vehicles();
    clear_map_without_vision();
    avatar &player_character = get_avatar();
    player_character.set_value( "test_var", "It's avatar" );
    player_character.identity().name = "Alpha Avatar";
    REQUIRE_FALSE( player_character.body_state().in_vehicle );

    const tripoint_bub_ms test_origin( 15, 15, 0 );
    player_character.setpos( here, test_origin );

    g->sim_world().faction_manager_ptr->create_if_needed();

    npc &beta = create_test_talker( shopkeep );
    beta.set_value( "test_var", "It's npc" );
    d = dialogue( get_talker_for( player_character ), get_talker_for( beta ) );
    return beta;
}


#endif // CATA_TESTS_NPC_TALK_TEST_HELPERS_H
