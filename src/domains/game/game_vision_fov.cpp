#include "domains/game/game_internal.h"
#include "sim/prompts/session_prompt_port.h"
#include "game.h"
#include "domains/game/sim_world.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <limits>
#include <optional>
#include <string>
#include <vector>

#include "action.h"
#include "activity_actor_definitions.h"
#include "activity_item_handling.h"
#include "auto_pickup.h"
#include "avatar.h"
#include "avatar_action.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_scope_helpers.h"
#include "cata_utility.h"
#include "character_martial_arts.h"
#include "clzones.h"
#include "color.h"
#include "computer.h"
#include "condition.h"
#include "construction.h"
#include "creature_tracker.h"
#include "current_map.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "enums.h"
#include "event_bus.h"
#include "flexbuffer_json-inl.h"
#include "gates.h"
#include "iexamine.h"
#include "sim/world/world_runtime.h"
#include "inventory.h"
#include "item_activation.h"
#include "item_contents.h"
#include "item_disposition.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_stack.h"
#include "item_wakeup.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "json.h"
#include "level_cache.h"
#include "lightmap.h"
#include "magic.h"
#include "map.h"
#include "map_selector.h"
#include "map_viewpoint.h"
#include "mapbuffer.h"
#include "mapdata.h"
#include "messages.h"
#include "monster.h"
#include "sim/world/world_session_hooks.h"
#include "domains/systems/output_text.h"
#include "overmap_ui.h"
#include "path_info.h"
#include "pathfinding.h"
#include "pickup.h"
#include "rng.h"
#include "scent_map.h"
#include "start_location.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "timed_event.h"
#include "tool_activity_target.h"
#include "translations.h"
#include "trap.h"
#include "veh_appliance.h"
#include "vehicle_control.h"
#include "vertical_movement.h"
#include "viewer.h"
#include "vpart_position.h"
#include "walking.h"
#include "weather.h"
#include "domains/map/map_vision_ops.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/prompts/gameplay_bridge_port.h"

float game::natural_light_level( const int zlev ) const
{
    // ignore while underground or above limits
    if( zlev > OVERMAP_HEIGHT || zlev < 0 ) {
        return LIGHT_AMBIENT_MINIMAL;
    }

    if( sim_world().latest_lightlevels[zlev] > std::numeric_limits<float>::lowest() ) {
        // Already found the light level for now?
        return sim_world().latest_lightlevels[zlev];
    }

    float ret = LIGHT_AMBIENT_MINIMAL;

    // Sunlight/moonlight related stuff
    ret = sun_moon_light_at( calendar::now( runtime() ) );
    ret *= runtime().weather()->weather_id->light_multiplier;
    ret += runtime().weather()->weather_id->light_modifier;

    // Artifact light level changes here. Even though some of these only have an effect
    // aboveground it is cheaper performance wise to simply iterate through the entire
    // list once instead of twice.
    float mod_ret = -1;
    // Each artifact change does std::max(mod_ret, new val) since a brighter end value
    // will trump a lower one.
    if( const timed_event *e = sim_world().timed_events.get( timed_event_type::DIM ) ) {
        // timed_event_type::DIM slowly dims the natural sky level, then relights it.
        const time_duration left = e->when - calendar::now( runtime() );
        // timed_event_type::DIM has an occurrence date of turn + 50, so the first 25 dim it,
        if( left > 25_turns ) {
            mod_ret = std::max( static_cast<double>( mod_ret ), ( ret * ( left - 25_turns ) ) / 25_turns );
            // and the last 25 scale back towards normal.
        } else {
            mod_ret = std::max( static_cast<double>( mod_ret ), ( ret * ( 25_turns - left ) ) / 25_turns );
        }
    }
    if( sim_world().timed_events.queued( timed_event_type::ARTIFACT_LIGHT ) ) {
        // timed_event_type::ARTIFACT_LIGHT causes everywhere to become as bright as day.
        mod_ret = std::max<float>( ret, default_daylight_level() );
    }
    if( const timed_event *e = sim_world().timed_events.get( timed_event_type::CUSTOM_LIGHT_LEVEL ) ) {
        mod_ret = e->strength;
    }
    // If we had a changed light level due to an artifact event then it overwrites
    // the natural light level.
    if( mod_ret > -1 ) {
        ret = mod_ret;
    }

    // Cap everything to our minimum light level
    ret = std::max<float>( LIGHT_AMBIENT_MINIMAL, ret );

    sim_world().latest_lightlevels[zlev] = ret;

    return ret;
}

unsigned char game::light_level( const int zlev ) const
{
    const float light = natural_light_level( zlev );
    return LIGHT_RANGE( light );
}

void game::reset_light_level()
{
    for( float &lev : sim_world().latest_lightlevels ) {
        lev = std::numeric_limits<float>::lowest();
    }
}
bool game::is_empty( const tripoint_bub_ms &p )
{
    map &here = runtime().current_map();

    return ( here.passable( p ) || here.has_flag( ter_furn_flag::TFLAG_LIQUID, p ) ) &&
           runtime().creatures()->creature_at( p ) == nullptr;
}

bool game::is_empty( map *here, const tripoint_abs_ms &p )
{
    const tripoint_bub_ms pos = here->get_bub( p );
    return ( here->passable( pos ) || here->has_flag( ter_furn_flag::TFLAG_LIQUID, pos ) ) &&
           runtime().creatures()->creature_at( p ) == nullptr;
}

bool game::is_in_sunlight( const tripoint_bub_ms &p )
{
    return !is_sheltered( p ) &&
           incident_sun_irradiance( runtime().weather()->weather_id,
                                    calendar::now( runtime() ) ) > irradiance::minimal;
}

bool game::is_in_sunlight( map *here, const tripoint_bub_ms &p )
{
    ccb::sim::WorldRuntime *rt = here != nullptr &&
                                 here->world() != nullptr ? here->world() : &runtime();
    const time_point now = calendar::now( rt );
    return !is_sheltered( here, p ) &&
           incident_sun_irradiance( current_weather( *rt->weather(), here->get_abs( p ), now ),
                                    now ) > irradiance::minimal;
}

bool game::is_sheltered( const tripoint_bub_ms &p )
{
    map &here = runtime().current_map();

    return game::is_sheltered( &here, p );
}

bool game::is_sheltered( map *here, const tripoint_bub_ms &p )
{
    const optional_vpart_position vp = here->veh_at( p );
    bool is_inside = vp && vp->is_inside();

    return !here->is_outside( p ) ||
           p.z() < 0 ||
           is_inside;
}
void game::peek()
{
    map &here = runtime().current_map();
    const tripoint_abs_ms origin = sim_world().u.pos_abs();
    const std::optional<ccb::protocol::world_coord> p_wc =
        ccb::sim::prompts::choose_direction_delta( _( "Peek where?" ), true );
    if( !p_wc || sim_world().u.pos_abs() != origin ) {
        return;
    }
    const std::optional<tripoint_rel_ms> p( tripoint_rel_ms( p_wc->x, p_wc->y, p_wc->z ) );
    if( p->z() != 0 ) {
        if( runtime().mp_hooks() != nullptr &&
            runtime().mp_hooks()->client_query_peek( runtime(), p->z() ) ) {
            return;
        }
        const vertical_move_prompt prompt = make_peek_prompt( sim_world().u, here, p->z() );
        if( const auto choice = prompt.query( sim_world().u ) ) {
            const auto current = peek_destinations( sim_world().u, here, p->z() );
            if( std::find( current.begin(), current.end(), choice->target ) != current.end() ) {
                peek( here.get_bub( choice->target ) );
            }
        }
        return;
    }
    const auto target = sim_world().u.pos_bub( here ) + *p;
    if( ( runtime().mp_hooks() != nullptr && runtime().mp_hooks()->is_client_mode( runtime() ) ) ||
        ( here.inbounds( target ) && here.passable( target ) ) ) {
        peek( target );
    }
}

look_around_result game::look_from( const tripoint_bub_ms &p, bool standing, int z_range )
{
    map &here = runtime().current_map();
    if( !here.inbounds( p ) ) {
        return {};
    }
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( here.world() ) );
    const scoped_map_viewpoint view( here, sim_world().u, here.get_abs( p ), standing, z_range );
    tripoint_bub_ms center = p;
    ccb::domains::maps::build_map_cache( here,  p.z() );
    here.update_visibility_cache( p.z() );
    ccb::sim::prompts::LookAroundRequest req;
    req.show_window = true;
    req.center_bub = { center.x(), center.y(), center.z() };
    req.start_point_bub = req.center_bub;
    req.has_first_point = false;
    req.select_zone = false;
    req.peeking = true;
    req.change_lv = true;
    ccb::sim::prompts::LookAroundResponse res;
    std::optional<view_action> selection;
    ccb::sim::prompts::look_around_ext_into( req, res, &selection );
    look_around_result out;
    if( res.position_bub.has_value() ) {
        out.position = tripoint_bub_ms( res.position_bub->x, res.position_bub->y, res.position_bub->z );
    }
    out.peek_action = res.peek_action;
    out.selection = selection;
    return out;
}

void game::peek( const tripoint_bub_ms &p )
{
    map &here = runtime().current_map();
    const tripoint_abs_ms origin_abs = sim_world().u.pos_abs();
    const tripoint_abs_ms target_abs = here.get_abs( p );
    if( runtime().mp_hooks() != nullptr &&
        runtime().mp_hooks()->client_peek(
            runtime(),
            ccb::protocol::world_coord{ origin_abs.x(), origin_abs.y(), origin_abs.z() },
            ccb::protocol::world_coord{ target_abs.x(), target_abs.y(), target_abs.z() } ) ) {
        return;
    }
    if( !here.inbounds( p ) ) {
        return;
    }
    const tripoint_abs_ms origin = sim_world().u.pos_abs();
    const tripoint_abs_ms peek_position = here.get_abs( p );
    sim_world().u.mod_moves( -sim_world().u.get_speed() * 2 );
    const look_around_result result = look_from( p, p == sim_world().u.pos_bub( here ) && sim_world().u.is_crouching() );
    if( sim_world().u.pos_abs() != origin || !here.inbounds( peek_position ) ) {
        return;
    }
    if( result.selection ) {
        apply_view_action( *result.selection );
    }
    if( result.peek_action ) {
        if( *result.peek_action == PA_BLIND_THROW ) {
            item_location loc;
            avatar_action::plthrow( sim_world().u, loc, here.get_bub( peek_position ) );
        } else if( *result.peek_action == PA_BLIND_THROW_WIELDED ) {
            avatar_action::plthrow_wielded( sim_world().u, here.get_bub( peek_position ) );
        }
    }
}

////////////////////////////////////////////////////////////////////////////////////////////
std::optional<tripoint_bub_ms> game::look_debug()
{
    ccb::sim::prompts::run_editmap_handle_action();
    return std::nullopt;
}
////////////////////////////////////////////////////////////////////////////////////////////

bool game::display_overlay_state( const action_id action )
{
    return displaying_overlays && *displaying_overlays == action;
}

void game::display_toggle_overlay( const action_id action )
{
    if( display_overlay_state( action ) ) {
        displaying_overlays.reset();
    } else {
        displaying_overlays = action;
    }
}

void game::display_visibility()
{
    if( use_tiles ) {
        display_toggle_overlay( ACTION_DISPLAY_VISIBILITY );
        if( display_overlay_state( ACTION_DISPLAY_VISIBILITY ) ) {
            std::vector< tripoint_bub_ms > locations;
            std::vector<std::string> labels;
            labels.emplace_back( _( "You" ) );
            locations.emplace_back( sim_world().u.pos_bub() ); // add player first.
            for( const Creature &critter : all_creatures() ) {
                if( &critter == &sim_world().u ) {
                    continue;
                }
                labels.emplace_back( critter.disp_name() );
                locations.emplace_back( critter.pos_bub() );
            }

            std::vector<ccb::protocol::world_coord> loc_coords;
            loc_coords.reserve( locations.size() );
            for( const tripoint_bub_ms &pt : locations ) {
                loc_coords.push_back( { pt.x(), pt.y(), pt.z() } );
            }
            const int chosen_ret = ccb::sim::prompts::choose_gameplay_point_menu(
                                       "game::display_visibility", _( "Display visibility" ),
                                       labels, loc_coords );
            if( chosen_ret >= 0 && static_cast<size_t>( chosen_ret ) < locations.size() ) {
                Creature *creature = runtime().creatures()->creature_at<Creature>( locations[chosen_ret] );
                displaying_visibility_creature = creature;
            }
        } else {
            const std::string msg = _( "No support for curses mode" );
            if( ccb::sim::prompts::notify_gameplay_popup( "game::display_visibility_curses",
                    msg ) ) {
                ccb::sim::messages::push( &runtime(),  m_info, "%s", msg );
            }
            displaying_visibility_creature = nullptr;
        }
    }
}
void game::display_lighting()
{
    if( use_tiles ) {
        display_toggle_overlay( ACTION_DISPLAY_LIGHTING );
        if( !display_overlay_state( ACTION_DISPLAY_LIGHTING ) ) {
            return;
        }
        std::vector<std::string> lighting_menu_strings{
            "Global lighting conditions"
        };

        const int chosen_ret = ccb::sim::prompts::choose_gameplay_label(
                                   "game::display_lighting", _( "Display lighting" ),
                                   lighting_menu_strings, {}, true );
        if( ( chosen_ret >= 0 ) &&
            ( static_cast<size_t>( chosen_ret ) < lighting_menu_strings.size() ) ) {
            displaying_lighting_condition = chosen_ret;
        }
    } else {
        const std::string msg = _( "No support for curses mode" );
        if( ccb::sim::prompts::notify_gameplay_popup( "game::display_lighting_curses", msg ) ) {
            ccb::sim::messages::push( &runtime(),  m_info, "%s", msg );
        }
    }
}
