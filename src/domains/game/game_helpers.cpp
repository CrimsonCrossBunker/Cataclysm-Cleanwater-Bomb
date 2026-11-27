#define MP_ENABLED
#include "domains/game/game_internal.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "achievement.h"
#include "action.h"
#include "activity_actor_definitions.h"
#include "avatar.h"
#include "avatar_action.h"
#include "cata_utility.h"
#include "character_attire.h"
#include "climbing.h"
#include "clzones.h"
#include "computer.h"
#include "condition.h"
#include "core/ui_prompt_hook.h"
#include "creature_tracker.h"
#include "current_map.h"
#include "debug_capture.h"
#include "domains/game/legacy_runtime.h"
#include "editmap.h"
#include "sim/world/world_runtime.h"
#include "enums.h"
#include "event_bus.h"
#include "flag.h"
#include "flexbuffer_json-inl.h"
#include "gates.h"
#include "global_vars.h"
#include "iexamine.h"
#include "inventory.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_stack.h"
#include "item_wakeup.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "json.h"
#include "lua_platform_runtime.h"
#include "magic_enchantment.h"
#include "map_selector.h"
#include "map_viewpoint.h"
#include "mapbuffer.h"
#include "memorial_logger.h"
#include "messages.h"
#include "mission.h"
#include "mod_manager.h"
#include "monster.h"
#include "mp_inventory_activity.h"
#include "mp_world_session.h"
#include "output.h"
#include "panels.h"
#include "path_info.h"
#include "pathfinding.h"
#include "player_activity.h"
#include "popup.h"
#include "rng.h"
#include "scenario.h"
#include "scent_map.h"
#include "start_location.h"
#include "stats_tracker.h"
#include "string_formatter.h"
#include "surroundings_menu.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "timed_event.h"
#include "tool_activity_target.h"
#include "translations.h"
#include "trap.h"
#include "veh_appliance.h"
#include "veh_interact.h"
#include "vehicle_control.h"
#include "vertical_movement.h"
#include "viewer.h"
#include "vpart_position.h"
#include "walking.h"
#include "weather.h"
#ifdef MP_ENABLED
    #include "mp_gamestate.h"
    #include "mp_melee.h"
    #include "mp_unload.h"
    #include "mp_equipment.h"
#endif

namespace ccb::internal::game_split
{

bool notify_popup_or_headless( const char *source, const std::string &msg )
{
    if( ccb::core::try_headless_notify_popup( source, msg ) ) {
        return true;
    }
    popup( "%s", msg );
    return false;
}

bool confirm_yn_or_headless( const char *source, const std::string &msg )
{
    if( const std::optional<bool> ans = ccb::core::try_headless_confirm_yn( source, msg ) ) {
        return *ans;
    }
    return query_yn( "%s", msg );
}

bool character_confirm_yn_or_headless( const Character &who, const char *source,
                                       const std::string &msg )
{
    if( who.is_avatar() ) {
        if( const std::optional<bool> ans = ccb::core::try_headless_confirm_yn( source, msg ) ) {
            return *ans;
        }
    }
    return who.query_yn( msg );
}

bool is_valid_headless_choice( const std::vector<ccb::core::ui_prompt_option> &options,
                               const int chosen )
{
    return std::any_of( options.begin(), options.end(),
    [chosen]( const ccb::core::ui_prompt_option & opt ) {
        return opt.enabled && opt.retval == chosen;
    } );
}

} // namespace ccb::internal::game_split
namespace ccb::internal::game_split
{
bool cancel_auto_move( Character &you, const std::string &text )
{
    if( !you.has_destination() ) {
        return false;
    }
    g->invalidate_main_ui_adaptor();
    if( confirm_yn_or_headless( "game::cancel_auto_move",
                                string_format( _( "%s Cancel auto move?" ), text ) ) ) {
        add_msg( m_warning, _( "%s Auto move canceled." ), text );
        you.abort_automove();
        return true;
    }
    return false;
}
} // namespace ccb::internal::game_split
unsigned int game::get_seed() const
{
    return seed;
}

void game::set_npcs_dirty()
{
    npcs_dirty = true;
}

void game::set_critter_died()
{
    critter_died = true;
}
int game::assign_mission_id()
{
    int ret = next_mission_id;
    next_mission_id++;
    return ret;
}
character_id game::assign_npc_id()
{
    if( next_npc_id.get_value() == std::numeric_limits<int>::max() ) {
        throw std::overflow_error( "Character ID space exhausted" );
    }
    character_id ret = next_npc_id;
    ++next_npc_id;
    return ret;
}

void game::observe_npc_id( character_id id )
{
    if( !id.is_valid() || id.get_value() == std::numeric_limits<int>::max() ) {
        throw std::invalid_argument( "Invalid persisted character ID" );
    }
    if( !( id < next_npc_id ) ) {
        next_npc_id = character_id( id.get_value() + 1 );
    }
}

int64_t game::assign_item_uid()
{
    return next_item_uid++;
}

int64_t game::assign_monster_uid()
{
    if( next_monster_uid <= 0 ) {
        next_monster_uid = 1;
    }
    if( next_monster_uid == std::numeric_limits<int64_t>::max() ) {
        return 0;
    }
    return next_monster_uid++;
}

void game::observe_monster_uid( const int64_t uid )
{
    if( uid <= 0 ) {
        return;
    }

    constexpr int64_t max_uid = std::numeric_limits<int64_t>::max();
    if( uid == max_uid ) {
        next_monster_uid = max_uid;
    } else {
        next_monster_uid = std::max( next_monster_uid, uid + 1 );
    }
}

int64_t game::assign_vehicle_uid()
{
    if( next_vehicle_uid <= 0 ) {
        next_vehicle_uid = 1;
    }
    if( next_vehicle_uid == std::numeric_limits<int64_t>::max() ) {
        return 0;
    }
    return next_vehicle_uid++;
}

void game::observe_vehicle_uid( const int64_t uid )
{
    if( uid <= 0 ) {
        return;
    }

    constexpr int64_t max_uid = std::numeric_limits<int64_t>::max();
    if( uid == max_uid ) {
        next_vehicle_uid = max_uid;
    } else {
        next_vehicle_uid = std::max( next_vehicle_uid, uid + 1 );
    }
}

int64_t game::assign_construction_uid()
{
    next_construction_uid = std::max<int64_t>( next_construction_uid, 1 );
    if( next_construction_uid == std::numeric_limits<int64_t>::max() ) {
        return 0;
    }
    return next_construction_uid++;
}

void game::observe_construction_uid( int64_t uid )
{
    if( uid > 0 ) {
        next_construction_uid = std::max( next_construction_uid,
                                          uid == std::numeric_limits<int64_t>::max() ? uid : uid + 1 );
    }
}
namespace ccb::internal::game_split
{
static const flag_id json_flag_NO_RELOAD( "NO_RELOAD" );

hint_rating rate_action_insert( const avatar &you, const item_location &loc )
{
    if( loc->will_spill_if_unsealed()
        && loc.where() != item_location::type::map
        && !you.is_wielding( *loc ) ) {

        return hint_rating::cant;
    }
    if( loc.get_item()->has_flag( json_flag_NO_RELOAD ) ) {
        return hint_rating::cant;
    }
    return hint_rating::good;
}

bool is_vehicle_ladder_aid( const climbing_aid &aid )
{
    return aid.base_condition.cat == climbing_aid::category::veh &&
           aid.base_condition.flag == "LADDER";
}

int effective_vehicle_ladder_climb_height( const climbing_aid &aid,
        const climbing_aid::condition_list &conditions, const int base_height )
{
    if( !is_vehicle_ladder_aid( aid ) ) {
        return base_height;
    }

    for( const climbing_aid::condition &cond : conditions ) {
        if( cond.cat == aid.base_condition.cat && cond.flag == aid.base_condition.flag &&
            cond.range > 0 ) {
            return std::min( base_height, cond.range );
        }
    }

    return 0;
}
} // namespace ccb::internal::game_split

ccb::sim::WorldRuntime &legacy_runtime()
{
    return g->runtime();
}

achievements_tracker &get_achievements()
{
    return *legacy_runtime().services().achievements;
}

Character &get_player_character()
{
    return *legacy_runtime().services().primary_avatar;
}

viewer &get_player_view()
{
    return *legacy_runtime().services().player_view;
}

avatar &get_avatar()
{
    return *legacy_runtime().services().primary_avatar;
}

map &get_map()
{
    return legacy_runtime().services().active_map->get_map();
}

map &reality_bubble()
{
    return *legacy_runtime().services().primary_map;
}

creature_tracker &get_creature_tracker()
{
    return *legacy_runtime().services().creatures;
}

event_bus &get_event_bus()
{
    return *legacy_runtime().services().events;
}

memorial_logger &get_memorial()
{
    return *legacy_runtime().services().memorial;
}

const scenario *get_scenario()
{
    return legacy_runtime().scenario_ptr();
}
void set_scenario( const scenario *new_scenario )
{
    g->scen = new_scenario;
    legacy_runtime().set_scenario( new_scenario );
}

scent_map &get_scent()
{
    const cata_mp::world_session &session = g->multiplayer_session();
    if( session.has_regions() ) {
        if( scent_map *regional = session.scent_for( get_map() ) ) {
            return *regional;
        }
    }
    return *legacy_runtime().services().primary_scent;
}

stats_tracker &get_stats()
{
    return *legacy_runtime().services().stats;
}

timed_event_manager &get_timed_events()
{
    return *legacy_runtime().services().timed_events;
}

item_wakeup_manager &get_item_wakeups()
{
    return *legacy_runtime().services().item_wakeups;
}

weather_manager &get_weather()
{
    return *legacy_runtime().services().weather;
}

global_variables &get_globals()
{
    return *legacy_runtime().services().globals;
}
