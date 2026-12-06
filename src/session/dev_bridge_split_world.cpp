#define ASIO_STANDALONE
#include "session/dev_bridge.h"

#include <asio.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <fstream>
#include <future>
#include <iomanip>
#include <limits>
#include <list>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <system_error>
#include <thread>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>


#include "domains/systems/calendar.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "core/arch_layer.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/game/sim_world.h"
#include "protocol/command.h"
#include "sim/world/command_dispatcher.h"
#include "sim/world/world_mutation_log.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/get_version.h"
#include "domains/systems/input_enums.h"
#include "item.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "scripting/lua_platform/lua_platform_loader.h"
#include "domains/map/map.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/npc/npc.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/point.h"
#include "protocol/commands.h"
#include "protocol/handles.h"
#include "protocol/inspect_schema.h"
#include "protocol/play_commands.h"
#include "protocol/world_view.h"
#include "protocol/zeus_commands.h"
#include "session/live_sim_session.h"
#include "sim/prompts/prompt_types.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/session/viewport_presentation_port.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/game/worldfactory.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_pockets_ops.h"

#include "session/dev_bridge_split_internal.h"

namespace ccb::internal::dev_bridge_split
{

static void write_snapshot_player( JsonOut &js, const Character &you )
{
    js.member( "player" );
    js.start_object();
    js.member( "name", you.identity().name );
    write_point_obj( js, "pos_bub", you.pos_bub() );
    write_point_obj( js, "pos_abs", you.pos_abs() );
    js.member( "str", you.get_str() );
    js.member( "dex", you.get_dex() );
    js.member( "int", you.get_int() );
    js.member( "per", you.get_per() );
    js.member( "hp_percentage", you.hp_percentage() );
    js.member( "hp_cur", you.get_hp() );
    js.member( "hp_max", you.get_hp_max() );
    js.member( "stamina", you.get_stamina() );
    js.member( "stamina_max", you.get_stamina_max() );
    js.member( "focus", you.get_focus() );
    js.member( "moves", you.get_moves() );
    js.member( "pain", you.get_pain() );
    js.member( "hunger", you.get_hunger() );
    js.member( "thirst", you.get_thirst() );
    js.member( "sleepiness", you.get_sleepiness() );
    js.member( "in_vehicle", you.body_state().in_vehicle );
    js.member( "wielded", you.get_wielded_item() ? you.get_wielded_item()->typeId().str() : "" );

    js.member( "traits" );
    js.start_array();
    for( const trait_id &t : you.get_mutations() ) {
        js.write( t.str() );
    }
    js.end_array();

    js.member( "effects" );
    js.start_array();
    for( const effect &eff : you.get_effects() ) {
        js.start_object();
        js.member( "id", eff.get_id().str() );
        js.member( "name", eff.disp_name() );
        js.member( "intensity", eff.get_intensity() );
        js.member( "duration_turns", to_turns<int>( eff.get_duration() ) );
        js.end_object();
    }
    js.end_array();

    js.member( "inventory" );
    js.start_array();
    int inv_count = 0;
    for( const item_location &loc : const_cast<Character &>( you ).all_items_loc() ) {
        if( !loc ) {
            continue;
        }
        if( inv_count++ >= 64 ) {
            break;
        }
        js.start_object();
        js.member( "id", loc->typeId().str() );
        js.member( "name", loc->tname() );
        js.member( "charges", loc->count_by_charges() ? loc->charges : 1 );
        js.end_object();
    }
    js.end_array();
    js.end_object();
}

static void write_snapshot_creatures( JsonOut &js, const Character &you, map &here, int radius,
                               bool want_monsters, bool want_npcs )
{
    if( want_monsters ) {
        js.member( "monsters" );
        js.start_array();
        int mon_count = 0;
        const tripoint_bub_ms center = you.pos_bub();
        if( you.world() != nullptr && you.world()->creatures() != nullptr ) {
            for( const shared_ptr_fast<monster> &mon : you.world()->creatures()->get_monsters_list() ) {
                if( !mon || mon->is_dead() ) {
                    continue;
                }
                const tripoint_bub_ms mp = mon->pos_bub( here );
                if( rl_dist( center, mp ) > radius ) {
                    continue;
                }
                if( mon_count++ >= 64 ) {
                    break;
                }
                js.start_object();
                js.member( "id", mon->type->id.str() );
                js.member( "name", mon->disp_name() );
                write_point_obj( js, "pos_bub", mp );
                js.member( "dist", rl_dist( center, mp ) );
                js.member( "hp", mon->get_hp() );
                js.member( "hp_max", mon->get_hp_max() );
                js.end_object();
            }
        }
        js.end_array();
    }

    if( want_npcs ) {
        js.member( "npcs" );
        js.start_array();
        int npc_count = 0;
        const tripoint_bub_ms center = you.pos_bub();
        if( you.world() != nullptr && you.world()->overmaps() != nullptr ) {
            overmapbuffer &omb = *you.world()->overmaps();
            for( const shared_ptr_fast<npc> &guy : omb.get_npcs_near_player( radius ) ) {
                if( !guy || guy->is_dead() ) {
                    continue;
                }
                if( npc_count++ >= 32 ) {
                    break;
                }
                const tripoint_bub_ms np = guy->pos_bub( here );
                js.start_object();
                js.member( "name", guy->identity().name );
                write_point_obj( js, "pos_bub", np );
                js.member( "dist", rl_dist( center, np ) );
                js.member( "hp_percentage", guy->hp_percentage() );
                js.end_object();
            }
        }
        js.end_array();
    }
}

std::string handle_snapshot( const JsonObject &params )
{
    WORLD *cur = nullptr;
    ccb::sim::WorldRuntime *rt = nullptr;
    if( !is_world_ready( &cur, &rt ) || rt->primary_avatar() == nullptr ||
        rt->active_map_context() == nullptr ) {
        throw std::runtime_error( "snapshot requires an active in-world game session" );
    }
    const int radius = std::clamp( params.get_int( "radius", 8 ), 1, 30 );
    const int msg_limit = std::clamp( params.get_int( "message_limit", 25 ), 0, 100 );

    bool want_player = true;
    bool want_monsters = true;
    bool want_npcs = true;
    bool want_messages = true;
    bool want_mods = true;
    if( params.has_array( "fields" ) ) {
        want_player = false;
        want_monsters = false;
        want_npcs = false;
        want_messages = false;
        want_mods = false;
        for( const std::string &f : params.get_string_array( "fields" ) ) {
            if( f == "player" ) {
                want_player = true;
            } else if( f == "monsters" ) {
                want_monsters = true;
            } else if( f == "npcs" ) {
                want_npcs = true;
            } else if( f == "messages" ) {
                want_messages = true;
            } else if( f == "mods" ) {
                want_mods = true;
            }
        }
    }

    const Character &you = rt->u();
    map &here = rt->current_map();

    std::ostringstream os;
    JsonOut js( os );
    js.start_object();
    js.member( "ok", true );
    js.member( "turn", to_turn<int>( calendar::now( you.world() ) ) );
    js.member( "world_name", cur != nullptr ? cur->world_name : "" );
    js.member( "ui_stack_depth", ccb::sim::prompts::gameplay_ui_stack_depth() );

    if( want_mods ) {
        js.member( "mods", cata::lua_platform::loaded_mod_ids() );
    }

    if( want_player ) {
        write_snapshot_player( js, you );
    }

    write_snapshot_creatures( js, you, here, radius, want_monsters, want_npcs );

    if( want_messages ) {
        js.member( "messages" );
        js.start_array();
        for( const std::pair<std::string, std::string> &m :
             ccb::sim::messages::recent( you.world(), static_cast<size_t>( msg_limit ) ) ) {
            js.start_object();
            js.member( "time", m.first );
            js.member( "text", m.second );
            js.end_object();
        }
        js.end_array();
    }

    js.end_object();
    return os.str();
}

std::string handle_eval_lua( const JsonObject &params )
{
    const std::string code = params.get_string( "code", "" );
    if( code.empty() ) {
        throw std::runtime_error( "eval_lua requires non-empty 'code'" );
    }
    const std::string mod_id = params.get_string( "mod_id", "ccb" );
    std::string output;
    std::string error;
    const bool ok = cata::lua_platform::execute_console( mod_id, code, output, error );
    std::ostringstream os;
    JsonOut js( os );
    js.start_object();
    js.member( "ok", ok );
    js.member( "mod_id", mod_id );
    js.member( "output", output );
    js.member( "error", error );
    js.end_object();
    return os.str();
}

std::string handle_reload_lua()
{
    std::string error;
    const bool ok = cata::lua_platform::reload_active_mods( error );
    const bool requires_full_reload = !ok && error.rfind( "requires_full_data_reload:", 0 ) == 0;
    std::ostringstream os;
    JsonOut js( os );
    js.start_object();
    js.member( "ok", ok );
    js.member( "reloaded_mods", cata::lua_platform::loaded_mod_ids() );
    js.member( "requires_full_data_reload", requires_full_reload );
    js.member( "error", error );
    js.end_object();
    return os.str();
}

static void handle_debug_give_item( const JsonObject &params, Character &you, map &here, JsonOut &js )
{
    const std::string item_id_str = params.get_string( "item_id", "" );
    const itype_id iid( item_id_str );
    if( item_id_str.empty() || !iid.is_valid() ) {
        throw std::runtime_error( "Invalid item_id: " + item_id_str );
    }
    const int count = std::clamp( params.get_int( "count", 1 ), 1, 100 );
    const int charges = params.get_int( "charges", -1 );
    const bool in_container = params.get_bool( "in_container", true );
    const bool wear = params.get_bool( "wear", false );
    for( int i = 0; i < count; ++i ) {
        item it( iid, calendar::now( you.world() ), -1, you.world() );
        if( charges >= 0 ) {
            it.charges = charges;
        }
        if( it.made_of( phase_id::LIQUID ) ) {
            if( in_container ) {
                it = ccb::domains::items::in_its_container( it, 0, you.world() );
            } else {
                here.add_item_or_charges( you.pos_bub(), std::move( it ) );
                continue;
            }
        }
        if( wear && it.is_armor() ) {
            if( !you.wear_item( it, false, true ).has_value() ) {
                throw std::runtime_error( "Failed to wear item: " + item_id_str );
            }
            continue;
        }
        you.i_add( std::move( it ), true, nullptr, nullptr, /*allow_drop=*/true,
                   /*allow_wield=*/false );
    }
    js.member( "item_id", item_id_str );
    js.member( "count", count );
}

static void handle_debug_spawn_npc( const JsonObject &params, ccb::sim::WorldRuntime &rt,
                             Character &you, map &here, JsonOut &js )
{
    const std::string npc_id_str = params.get_string( "npc_id", "bandit" );
    const npc_template_id tid( npc_id_str );
    if( npc_id_str.empty() || !tid.is_valid() ) {
        throw std::runtime_error( "Invalid npc_id: " + npc_id_str );
    }
    const int dx = params.get_int( "dx", 2 );
    const int dy = params.get_int( "dy", 0 );
    const int dz = params.get_int( "dz", 0 );
    const int radius = std::clamp( params.get_int( "radius", 4 ), 0, 10 );
    const tripoint_bub_ms target = you.pos_bub() + tripoint( dx, dy, dz );
    tripoint_bub_ms spawn_point;
    bool found = ccb::domains::game::find_nearby_spawn_point( rt, target, 0, radius, spawn_point,
        false, false, false );
    if( !found ) {
        found = ccb::domains::game::find_nearby_spawn_point( rt, you.pos_bub(), 1, std::max( radius, 6 ),
            spawn_point, false, false, false );
    }
    if( !found ) {
        throw std::runtime_error( "Failed to find valid NPC spawn position" );
    }
    std::unordered_set<int> existing_ids;
    for( const npc &existing : rt.creatures()->all_npcs() ) {
        if( existing.getID().is_valid() ) {
            existing_ids.insert( existing.getID().get_value() );
        }
    }
    overmapbuffer &omb = *rt.overmaps();
    for( const shared_ptr_fast<npc> &existing : omb.get_npcs_near_player( 6 ) ) {
        if( existing && existing->getID().is_valid() ) {
            existing_ids.insert( existing->getID().get_value() );
        }
    }
    std::string unique_id;
    std::vector<trait_id> traits;
    if( !ccb::domains::game::spawn_npc( rt, spawn_point, tid, unique_id, traits, std::nullopt ) ) {
        throw std::runtime_error( "Failed to spawn NPC: " + npc_id_str );
    }
    npc *placed = rt.creatures()->creature_at<npc>( spawn_point, true );
    if( placed == nullptr ) {
        for( npc &cand : rt.creatures()->all_npcs() ) {
            if( cand.getID().is_valid() && !cand.is_dead() &&
                existing_ids.count( cand.getID().get_value() ) == 0 ) {
                placed = &cand;
                break;
            }
        }
    }
    if( placed == nullptr ) {
        for( const shared_ptr_fast<npc> &cand : omb.get_npcs_near_player( 6 ) ) {
            if( cand && cand->getID().is_valid() && !cand->is_dead() &&
                existing_ids.count( cand->getID().get_value() ) == 0 ) {
                placed = cand.get();
                break;
            }
        }
    }
    if( placed == nullptr || !placed->getID().is_valid() ) {
        throw std::runtime_error( "Spawned NPC unavailable in creature tracker" );
    }
    js.member( "npc_id", npc_id_str );
    js.member( "actor_id", static_cast<std::int64_t>( placed->getID().get_value() ) );
    js.member( "name", placed->identity().name );
    write_point_obj( js, "pos_bub", placed->pos_bub( here ) );
    write_point_obj( js, "pos_abs", placed->pos_abs() );
}

std::string handle_debug_action( const JsonObject &params )
{
    ccb::sim::WorldRuntime *rt = nullptr;
    if( !is_world_ready( nullptr, &rt ) || rt->primary_avatar() == nullptr ||
        rt->active_map_context() == nullptr ) {
        throw std::runtime_error( "debug_action requires an active in-world game session" );
    }
    const std::string action = params.get_string( "action", "" );
    if( action.empty() ) {
        throw std::runtime_error( "debug_action requires non-empty 'action'" );
    }
    Character &you = rt->u();
    map &here = rt->current_map();

    std::ostringstream os;
    JsonOut js( os );
    js.start_object();
    js.member( "ok", true );
    js.member( "action", action );

    if( action == "give_item" ) {
        handle_debug_give_item( params, you, here, js );
    } else if( action == "spawn_monster" ) {
        const std::string mon_id_str = params.get_string( "monster_id", "" );
        const mtype_id mid( mon_id_str );
        if( mon_id_str.empty() || !mid.is_valid() ) {
            throw std::runtime_error( "Invalid monster_id: " + mon_id_str );
        }
        const int dx = params.get_int( "dx", 2 );
        const int dy = params.get_int( "dy", 0 );
        const int dz = params.get_int( "dz", 0 );
        const int radius = std::clamp( params.get_int( "radius", 3 ), 0, 10 );
        const tripoint_bub_ms target = you.pos_bub() + tripoint( dx, dy, dz );
        monster *placed = ccb::domains::game::place_critter_at( *rt, mid, target );
        if( placed == nullptr && radius > 0 ) {
            placed = ccb::domains::game::place_critter_around( *rt, mid, target, radius );
        }
        if( placed == nullptr ) {
            throw std::runtime_error( "Failed to place monster at target coordinates" );
        }
        js.member( "monster_id", mon_id_str );
        write_point_obj( js, "pos_bub", placed->pos_bub( here ) );
    } else if( action == "spawn_npc" ) {
        handle_debug_spawn_npc( params, *rt, you, here, js );
    } else if( action == "clear_monsters" ) {
        const int radius = std::clamp( params.get_int( "radius", 20 ), 1, 120 );
        const tripoint_bub_ms center = you.pos_bub();
        std::vector<shared_ptr_fast<monster>> to_remove;
        for( const shared_ptr_fast<monster> &mon : rt->creatures()->get_monsters_list() ) {
            if( mon && !mon->is_dead() && rl_dist( center, mon->pos_bub( here ) ) <= radius ) {
                to_remove.push_back( mon );
            }
        }
        for( const shared_ptr_fast<monster> &mon : to_remove ) {
            rt->creatures()->remove( *mon );
        }
        js.member( "removed", static_cast<int>( to_remove.size() ) );
    } else if( action == "teleport_rel" ) {
        const int dx = params.get_int( "dx", 0 );
        const int dy = params.get_int( "dy", 0 );
        const int dz = params.get_int( "dz", 0 );
        const tripoint_bub_ms dest = you.pos_bub() + tripoint( dx, dy, dz );
        you.setpos( here, dest );
        write_point_obj( js, "pos_bub", you.pos_bub() );
    } else if( action == "set_trait" ) {
        const std::string trait_str = params.get_string( "trait_id", "" );
        const trait_id tid( trait_str );
        if( trait_str.empty() || !tid.is_valid() ) {
            throw std::runtime_error( "Invalid trait_id: " + trait_str );
        }
        const bool enabled = params.get_bool( "enabled", true );
        if( enabled ) {
            you.set_mutation( tid );
        } else {
            you.unset_mutation( tid );
        }
        js.member( "trait_id", trait_str );
        js.member( "enabled", enabled );
    } else if( action == "heal_all" ) {
        you.healall( 1000 );
        you.set_stamina( you.get_stamina_max() );
        you.set_pain( 0 );
    } else if( action == "quicksave" ) {
        ccb::domains::game::quicksave( *rt );
    } else if( action == "quit_game" ) {
        rt->sim_world()->uquit = QUIT_NOSAVED;
    } else {
        throw std::runtime_error( "Unknown debug_action: " + action );
    }

    js.end_object();
    return os.str();
}

void write_world_coord( JsonOut &js, const std::string &name,
                        const ccb::protocol::world_coord &p )
{
    js.member( name );
    js.start_object();
    js.member( "x", p.x );
    js.member( "y", p.y );
    js.member( "z", p.z );
    js.end_object();
}

static void write_control_modes( JsonOut &js,
                          const ccb::sim::player_control_modes &ctrl,
                          const ccb::session::live_world_adapter &world )
{
    js.member( "ok", true );
    js.member( "mode",
               ctrl.mode() == ccb::protocol::controller_mode::zeus_observer
               ? "zeus_observer"
               : "attached_actor" );
    js.member( "attached_actor", ctrl.attached_actor().value );
    js.member( "primary_actor", ctrl.primary_actor().value );
    write_world_coord( js, "observer_pos", ctrl.observer_position() );
    write_world_coord( js, "view_center", ctrl.effective_view_center( world ) );
    js.member( "view_radius", ctrl.effective_view_radius() );
    js.member( "pending_prompts" );
    js.start_array();
    for( const ccb::protocol::prompt_request &pr : ctrl.prompts().pending() ) {
        js.start_object();
        js.member( "prompt_id", pr.prompt_id );
        js.member( "title", pr.title );
        js.member( "message", pr.message );
        js.end_object();
    }
    js.end_array();
}

ccb::protocol::world_coord resolve_target_coord( const JsonObject &params,
        const ccb::protocol::world_coord &base )
{
    if( params.has_member( "x" ) || params.has_member( "y" ) || params.has_member( "z" ) ) {
        return ccb::protocol::world_coord{
            params.get_int( "x", base.x ),
            params.get_int( "y", base.y ),
            params.get_int( "z", base.z )
        };
    }
    return ccb::protocol::world_coord{
        base.x + params.get_int( "dx", 0 ),
        base.y + params.get_int( "dy", 0 ),
        base.z + params.get_int( "dz", 0 )
    };
}

std::string handle_controller( const JsonObject &params )
{
    ccb::sim::WorldRuntime *rt = nullptr;
    if( !is_world_ready( nullptr, &rt ) ) {
        throw std::runtime_error( "controller requires an active in-world game session" );
    }
    const std::string action = params.get_string( "action", "status" );
    if( action.empty() ) {
        throw std::runtime_error( "controller requires non-empty 'action'" );
    }

    ccb::session::live_sim_session &session = ccb::session::shared_live_sim_session();
    session.sync( rt );
    const ccb::session::live_world_adapter &world = session.world();
    const ccb::sim::player_control_modes &ctrl = session.controller();

    std::ostringstream os;
    JsonOut js( os );
    js.start_object();

    if( action == "status" ) {
        js.member( "action", action );
        write_control_modes( js, ctrl, world );
    } else if( action == "list_actors" ) {
        const int radius = std::clamp( params.get_int( "radius", 24 ), 1, 120 );
        const ccb::protocol::world_coord origin = ctrl.effective_view_center( world );
        const std::vector<ccb::sim::actor_summary> actors = world.list_actors_near( origin, radius );
        js.member( "ok", true );
        js.member( "action", action );
        write_world_coord( js, "origin", origin );
        js.member( "radius", radius );
        js.member( "actors" );
        js.start_array();
        for( const ccb::sim::actor_summary &actor : actors ) {
            js.start_object();
            js.member( "handle", actor.handle.value );
            js.member( "name", actor.name );
            write_world_coord( js, "pos", actor.pos );
            js.member( "is_player_avatar", actor.is_player_avatar );
            js.member( "alive", actor.alive );
            js.end_object();
        }
        js.end_array();
    } else if( action == "release_zeus" ) {
        const ccb::protocol::world_coord origin =
            resolve_target_coord( params, ctrl.effective_view_center( world ) );
        const int view_radius = params.get_int( "view_radius", ctrl.effective_view_radius() );
        ccb::protocol::control_command_envelope env;
        env.sequence = ctrl.last_sequence() + 1;
        env.authority = ccb::protocol::command_authority::dev_mcp;
        env.payload = ccb::protocol::release_actor_cmd{ origin, view_radius };
        const ccb::core::status res = session.submit_control( rt, env );
        if( !res.ok() ) {
            throw std::runtime_error( res.message );
        }
        js.member( "action", action );
        write_control_modes( js, ctrl, world );
    } else if( action == "move_observer" ) {
        const ccb::protocol::world_coord dest =
            resolve_target_coord( params, ctrl.observer_position() );
        const int view_radius = params.get_int( "view_radius", ctrl.effective_view_radius() );
        ccb::protocol::control_command_envelope env;
        env.sequence = ctrl.last_sequence() + 1;
        env.authority = ccb::protocol::command_authority::dev_mcp;
        env.payload = ccb::protocol::move_observer_cmd{ dest, view_radius };
        const ccb::core::status res = session.submit_control( rt, env );
        if( !res.ok() ) {
            throw std::runtime_error( res.message );
        }
        js.member( "action", action );
        write_control_modes( js, ctrl, world );
    } else if( action == "possess_actor" ) {
        if( !params.has_member( "actor_id" ) || !params.has_int( "actor_id" ) ) {
            throw std::runtime_error( "possess_actor requires integer 'actor_id'" );
        }
        const std::int64_t actor_id = params.get_int64( "actor_id" );
        ccb::protocol::control_command_envelope env;
        env.sequence = ctrl.last_sequence() + 1;
        env.authority = ccb::protocol::command_authority::dev_mcp;
        env.payload = ccb::protocol::possess_actor_cmd{ ccb::protocol::actor_handle{ actor_id } };
        const ccb::core::status res = session.submit_control( rt, env );
        if( !res.ok() ) {
            throw std::runtime_error( res.message );
        }
        js.member( "action", action );
        write_control_modes( js, ctrl, world );
    } else if( action == "restore_primary" ) {
        const ccb::core::status res = session.restore_primary(
                                          rt,
                                          ctrl.last_sequence() + 1,
                                          ccb::protocol::command_authority::dev_mcp );
        if( !res.ok() ) {
            throw std::runtime_error( res.message );
        }
        js.member( "action", action );
        write_control_modes( js, ctrl, world );
    } else {
        throw std::runtime_error( "Unknown controller action: " + action );
    }

    js.end_object();
    return os.str();
}

} // namespace ccb::internal::dev_bridge_split
