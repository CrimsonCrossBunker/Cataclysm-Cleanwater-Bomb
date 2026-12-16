#include "domains/missions/mission.h" // IWYU pragma: associated
#include "sim/scripting/domain_content_registries.h"

#include "domains/map/coords_fwd.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <utility>

#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "item.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/rng.h"

static const std::map<std::string, std::function<void( mission *, Character & )>>
mission_function_map = {{
        // Starts
        { "standard", { } },
        { "kill_nemesis", mission_start::kill_nemesis },
        { "place_npc_software", mission_start::place_npc_software },
        { "place_deposit_box", mission_start::place_deposit_box },
        { "find_safety", mission_start::find_safety },
        { "place_book", mission_start::place_book },
        { "reveal_refugee_center", mission_start::reveal_refugee_center },
        // Endings
        // Failures
    }
};

static const
std::map<std::string, std::function<bool( const tripoint_abs_omt &, const ccb::sim::WorldRuntime * )>>
tripoint_function_map = {{
        { "never", mission_place::never },
        { "always", mission_place::always },
        { "near_town", mission_place::near_town }
    }
};

namespace io
{
template<>
std::string enum_to_string<mission_origin>( mission_origin data )
{
    switch( data ) {
        // *INDENT-OFF*
        case ORIGIN_NULL: return "ORIGIN_NULL";
        case ORIGIN_GAME_START: return "ORIGIN_GAME_START";
        case ORIGIN_OPENER_NPC: return "ORIGIN_OPENER_NPC";
        case ORIGIN_ANY_NPC: return "ORIGIN_ANY_NPC";
        case ORIGIN_SECONDARY: return "ORIGIN_SECONDARY";
        case ORIGIN_COMPUTER: return "ORIGIN_COMPUTER";
        // *INDENT-ON*
        case mission_origin::NUM_ORIGIN:
            break;
    }
    cata_fatal( "Invalid mission_origin" );
}

template<>
std::string enum_to_string<mission_goal>( mission_goal data )
{
    switch( data ) {
        // *INDENT-OFF*
        case MGOAL_NULL: return "MGOAL_NULL";
        case MGOAL_GO_TO: return "MGOAL_GO_TO";
        case MGOAL_GO_TO_TYPE: return "MGOAL_GO_TO_TYPE";
        case MGOAL_FIND_ITEM: return "MGOAL_FIND_ITEM";
        case MGOAL_FIND_ANY_ITEM: return "MGOAL_FIND_ANY_ITEM";
        case MGOAL_FIND_ITEM_GROUP: return "MGOAL_FIND_ITEM_GROUP";
        case MGOAL_FIND_MONSTER: return "MGOAL_FIND_MONSTER";
        case MGOAL_FIND_NPC: return "MGOAL_FIND_NPC";
        case MGOAL_ASSASSINATE: return "MGOAL_ASSASSINATE";
        case MGOAL_KILL_MONSTER: return "MGOAL_KILL_MONSTER";
        case MGOAL_KILL_MONSTERS: return "MGOAL_KILL_MONSTERS";
        case MGOAL_KILL_MONSTER_TYPE: return "MGOAL_KILL_MONSTER_TYPE";
        case MGOAL_KILL_MONSTER_SPEC: return "MGOAL_KILL_MONSTER_SPEC";
        case MGOAL_KILL_NEMESIS: return "MGOAL_KILL_NEMESIS";
        case MGOAL_RECRUIT_NPC: return "MGOAL_RECRUIT_NPC";
        case MGOAL_RECRUIT_NPC_CLASS: return "MGOAL_RECRUIT_NPC_CLASS";
        case MGOAL_COMPUTER_TOGGLE: return "MGOAL_COMPUTER_TOGGLE";
        case MGOAL_TALK_TO_NPC: return "MGOAL_TALK_TO_NPC";
        case MGOAL_CONDITION: return "MGOAL_CONDITION";
        // *INDENT-ON*
        case mission_goal::NUM_MGOAL:
            break;
    }
    cata_fatal( "Invalid mission_goal" );
}
} // namespace io

static generic_factory<mission_type> mission_type_factory( "mission_type" );

namespace
{
struct deferred_mission_queue {
    std::vector<std::pair<JsonObject, std::string>> entries;
    ~deferred_mission_queue() {
        clear();
    }
    void clear() {
        for( auto &entry : entries ) {
            entry.first.allow_omitted_members();
        }
        entries.clear();
    }
};
deferred_mission_queue deferred_mission_loads;
bool mission_load_deferred = false;
} // namespace

generic_factory<mission_type> &ccb::domains::registries::mission_type_registry()
{
    return mission_type_factory;
}

/** @relates string_id */
template<>
const mission_type &string_id<mission_type>::obj() const
{
    return mission_type_factory.obj( *this );
}

/** @relates string_id */
template<>
bool string_id<mission_type>::is_valid() const
{
    return mission_type_factory.is_valid( *this );
}

void mission_type::load_mission_type( const JsonObject &jo, const std::string &src )
{
    std::optional<mission_type_id> deferred_id;
    std::optional<mission_type> previous_entry;
    if( jo.has_string( "id" ) ) {
        deferred_id = mission_type_id( jo.get_string( "id" ) );
        if( deferred_id->is_valid() ) {
            previous_entry = deferred_id->obj();
        }
    }
    mission_load_deferred = false;
    mission_type_factory.load( jo, src );
    if( mission_load_deferred ) {
        if( deferred_id ) {
            if( previous_entry ) {
                mission_type_factory.restore( *previous_entry );
            } else {
                mission_type_factory.erase( *deferred_id );
            }
        }
        deferred_mission_loads.entries.emplace_back( jo, src );
        jo.allow_omitted_members();
        mission_load_deferred = false;
    }
}

void mission_type::reset()
{
    deferred_mission_loads.clear();
    mission_load_deferred = false;
    mission_type_factory.reset();
    ccb::domains::registries::clear_staged_mission_actions();
}

template <typename Fun>
static void assign_function( const JsonObject &jo, const std::string &id, Fun &target,
                             const std::map<std::string, Fun> &cont )
{
    if( jo.has_string( id ) ) {
        const auto iter = cont.find( jo.get_string( id ) );
        if( iter != cont.end() ) {
            target = iter->second;
        } else {
            jo.throw_error_at( id, "Invalid mission function" );
        }
    }
}

bool mission_type::load( const JsonObject &jo, const std::string_view src )
{
    mandatory( jo, was_loaded, "name", name );

    mandatory( jo, was_loaded, "difficulty", difficulty );
    mandatory( jo, was_loaded, "value", value );

    optional( jo, was_loaded, "origins", origins, enum_flags_reader<mission_origin> { "mission_origin" } );

    if( std::any_of( origins.begin(), origins.end(), []( mission_origin origin ) {
    return origin == ORIGIN_ANY_NPC || origin == ORIGIN_OPENER_NPC || origin == ORIGIN_SECONDARY;
} ) ) {
        JsonObject djo = jo.get_object( "dialogue" );
        // TODO: There should be a cleaner way to do it
        mandatory( djo, was_loaded, "describe", dialogue[ "describe" ] );
        mandatory( djo, was_loaded, "offer", dialogue[ "offer" ] );
        mandatory( djo, was_loaded, "accepted", dialogue[ "accepted" ] );
        mandatory( djo, was_loaded, "rejected", dialogue[ "rejected" ] );
        mandatory( djo, was_loaded, "advice", dialogue[ "advice" ] );
        mandatory( djo, was_loaded, "inquire", dialogue[ "inquire" ] );
        mandatory( djo, was_loaded, "success", dialogue[ "success" ] );
        mandatory( djo, was_loaded, "success_lie", dialogue[ "success_lie" ] );
        mandatory( djo, was_loaded, "failure", dialogue[ "failure" ] );
    }

    optional( jo, was_loaded, "description", description );
    optional( jo, was_loaded, "urgent", urgent );
    optional( jo, was_loaded, "item", item_id );
    optional( jo, was_loaded, "item_group", group_id );
    optional( jo, was_loaded, "count", item_count, 1 );
    optional( jo, was_loaded, "required_container", container_id );
    optional( jo, was_loaded, "remove_container", remove_container );
    //intended for situations where closed and open container are different
    optional( jo, was_loaded, "empty_container", empty_container );
    optional( jo, was_loaded, "has_generic_rewards", has_generic_rewards, true );

    mandatory( jo, was_loaded, "goal", goal, enum_flags_reader<mission_goal> { "mission_goal" } );

    assign_function( jo, "place", place, tripoint_function_map );
    const auto parse_phase = [&]( const std::string & phase, std::string_view callback_phase,
    std::function<void( mission *, Character & )> &phase_func ) {
        if( jo.has_string( phase ) ) {
            assign_function( jo, phase, phase_func, mission_function_map );
        } else if( jo.has_member( phase ) ) {
            JsonObject j_start = jo.get_object( phase );
            if( !parse_funcs( j_start, src, callback_phase, phase_func ) ) {
                j_start.allow_omitted_members();
                return false;
            }
        }
        return true;
    };
    if( !parse_phase( "start", "start", start ) ) {
        mission_load_deferred = true;
        return false;
    }
    if( !parse_phase( "end", "success", end ) ) {
        mission_load_deferred = true;
        return false;
    }
    if( !parse_phase( "fail", "failure", fail ) ) {
        mission_load_deferred = true;
        return false;
    }

    optional( jo, was_loaded, "deadline", deadline );

    optional( jo, was_loaded, "followup", follow_up, mission_type_id::NULL_ID() );
    optional( jo, was_loaded, "monster_species", monster_species );
    optional( jo, was_loaded, "monster_type", monster_type, mtype_id::NULL_ID() );
    optional( jo, was_loaded, "monster_kill_goal", monster_kill_goal, -1 );
    optional( jo, was_loaded, "destination", target_id );

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    if( const auto callback = jo.get_member_opt( "//ccb_lua_mission_goal" ) ) {
        if( callback->has_source_file() ) {
            callback->throw_error( "mission goal callbacks are reserved for ordered Lua definitions" );
        }
        goal_condition = [owner = std::string( src ), mission_id = id.str(),
                          handler = callback->get_string()]( const const_dialogue & d ) {
            return ccb::sim::scripting::domain_script_port( d.world() ).invoke_mission_condition_handler(
                       owner, mission_id, "goal", handler, d ).value_or( false );
        };
    }
#endif
    if( jo.has_member( "goal_condition" ) ) {
        jo.throw_error_at( "goal_condition",
                           "Mission JSON goal_condition is retired; use Lua mission complete_when handlers" );
    }

    optional( jo, was_loaded, "invisible_on_complete", invisible_on_complete, false );

    return true;
}

bool mission_type::test_goal_condition( struct dialogue &d ) const
{
    if( goal_condition ) {
        return goal_condition( d );
    }
    return true;
}

void mission_type::finalize_all()
{
    while( !deferred_mission_loads.entries.empty() ) {
        std::vector<std::pair<JsonObject, std::string>> pending;
        pending.swap( deferred_mission_loads.entries );
        const std::size_t before = pending.size();
        for( auto &entry : pending ) {
            if( entry.first.has_string( "type" ) ) {
                entry.first.get_string( "type" );
            }
            load_mission_type( entry.first, entry.second );
        }
        if( deferred_mission_loads.entries.size() >= before ) {
            deferred_mission_loads.clear();
            break;
        }
    }
    mission_type_factory.finalize();
    ccb::domains::registries::clear_staged_mission_actions();
}

void mission_type::check_consistency()
{
    for( const mission_type &m : get_all() ) {
        if( !m.item_id.is_empty() && !item::type_is_defined( m.item_id ) ) {
            debugmsg( "Mission %s has undefined item id %s", m.id.c_str(), m.item_id.c_str() );
        }
    }
}

const mission_type *mission_type::get( const mission_type_id &id )
{
    if( id.is_null() ) {
        return nullptr;
    }

    return &id.obj();
}

const std::vector<mission_type> &mission_type::get_all()
{
    return mission_type_factory.get_all();
}

void mission_type::set_platform_name( const std::string &value )
{
    set_platform_name( no_translation( value ) );
}

void mission_type::set_platform_name( translation value )
{
    name = std::move( value );
}

mission_type_id mission_type::get_random_id( const mission_origin origin,
        const tripoint_abs_omt &p, const ccb::sim::WorldRuntime *world )
{
    std::vector<mission_type_id> valid;
    for( const mission_type &t : get_all() ) {
        if( std::find( t.origins.begin(), t.origins.end(), origin ) == t.origins.end() ) {
            continue;
        }
        if( t.place( p, world ) ) {
            valid.push_back( t.id );
        }
    }
    return random_entry( world,  valid, mission_type_id::NULL_ID() );
}
