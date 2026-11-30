#define MP_ENABLED
#include "domains/game/game_internal.h"
#include "game.h"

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
#include "character.h"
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
#include "legacy_frontends/input/input.h"
#include "inventory.h"
#include "item.h"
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
#include "legacy_frontends/menus/live_view.h"
#include "lua_platform_loader.h"
#include "lua_platform_runtime.h"
#include "magic.h"
#include "map.h"
#include "map_selector.h"
#include "map_viewpoint.h"
#include "mapbuffer.h"
#include "mapdata.h"
#include "messages.h"
#include "monster.h"
#include "mp_client_conn.h"
#include "mp_inventory_activity.h"
#include "mp_world_session.h"
#include "npc.h"
#include "output.h"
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
#include "vehicle.h"
#include "vehicle_control.h"
#include "vertical_movement.h"
#include "viewer.h"
#include "vpart_position.h"
#include "walking.h"
#include "weather.h"
#include "domains/map/map_vision_ops.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/prompts/gameplay_bridge_port.h"
#ifdef MP_ENABLED
    #include "mp_gamestate.h"
    #include "mp_melee.h"
    #include "mp_unload.h"
    #include "mp_equipment.h"
#endif

float game::natural_light_level( const int zlev ) const
{
    // ignore while underground or above limits
    if( zlev > OVERMAP_HEIGHT || zlev < 0 ) {
        return LIGHT_AMBIENT_MINIMAL;
    }

    if( latest_lightlevels[zlev] > std::numeric_limits<float>::lowest() ) {
        // Already found the light level for now?
        return latest_lightlevels[zlev];
    }

    float ret = LIGHT_AMBIENT_MINIMAL;

    // Sunlight/moonlight related stuff
    ret = sun_moon_light_at( calendar::turn );
    ret *= get_weather().weather_id->light_multiplier;
    ret += get_weather().weather_id->light_modifier;

    // Artifact light level changes here. Even though some of these only have an effect
    // aboveground it is cheaper performance wise to simply iterate through the entire
    // list once instead of twice.
    float mod_ret = -1;
    // Each artifact change does std::max(mod_ret, new val) since a brighter end value
    // will trump a lower one.
    if( const timed_event *e = timed_events.get( timed_event_type::DIM ) ) {
        // timed_event_type::DIM slowly dims the natural sky level, then relights it.
        const time_duration left = e->when - calendar::turn;
        // timed_event_type::DIM has an occurrence date of turn + 50, so the first 25 dim it,
        if( left > 25_turns ) {
            mod_ret = std::max( static_cast<double>( mod_ret ), ( ret * ( left - 25_turns ) ) / 25_turns );
            // and the last 25 scale back towards normal.
        } else {
            mod_ret = std::max( static_cast<double>( mod_ret ), ( ret * ( 25_turns - left ) ) / 25_turns );
        }
    }
    if( timed_events.queued( timed_event_type::ARTIFACT_LIGHT ) ) {
        // timed_event_type::ARTIFACT_LIGHT causes everywhere to become as bright as day.
        mod_ret = std::max<float>( ret, default_daylight_level() );
    }
    if( const timed_event *e = timed_events.get( timed_event_type::CUSTOM_LIGHT_LEVEL ) ) {
        mod_ret = e->strength;
    }
    // If we had a changed light level due to an artifact event then it overwrites
    // the natural light level.
    if( mod_ret > -1 ) {
        ret = mod_ret;
    }

    // Cap everything to our minimum light level
    ret = std::max<float>( LIGHT_AMBIENT_MINIMAL, ret );

    latest_lightlevels[zlev] = ret;

    return ret;
}

unsigned char game::light_level( const int zlev ) const
{
    const float light = natural_light_level( zlev );
    return LIGHT_RANGE( light );
}

void game::reset_light_level()
{
    for( float &lev : latest_lightlevels ) {
        lev = std::numeric_limits<float>::lowest();
    }
}
bool game::is_empty( const tripoint_bub_ms &p )
{
    map &here = get_map();

    return ( here.passable( p ) || here.has_flag( ter_furn_flag::TFLAG_LIQUID, p ) ) &&
           get_creature_tracker().creature_at( p ) == nullptr;
}

bool game::is_empty( map *here, const tripoint_abs_ms &p )
{
    const tripoint_bub_ms pos = here->get_bub( p );
    return ( here->passable( pos ) || here->has_flag( ter_furn_flag::TFLAG_LIQUID, pos ) ) &&
           get_creature_tracker().creature_at( p ) == nullptr;
}

bool game::is_in_sunlight( const tripoint_bub_ms &p )
{
    return !is_sheltered( p ) &&
           incident_sun_irradiance( get_weather().weather_id, calendar::turn ) > irradiance::minimal;
}

bool game::is_in_sunlight( map *here, const tripoint_bub_ms &p )
{
    return !is_sheltered( here, p ) &&
           incident_sun_irradiance( current_weather( here->get_abs( p ), calendar::turn ),
                                    calendar::turn ) > irradiance::minimal;
}

bool game::is_sheltered( const tripoint_bub_ms &p )
{
    map &here = get_map();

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
    map &here = get_map();
    const tripoint_abs_ms origin = u.pos_abs();
    const std::optional<ccb::protocol::world_coord> p_wc =
        ccb::sim::prompts::choose_direction_delta( _( "Peek where?" ), true );
    if( !p_wc || u.pos_abs() != origin ) {
        return;
    }
    const std::optional<tripoint_rel_ms> p( tripoint_rel_ms( p_wc->x, p_wc->y, p_wc->z ) );
    if( p->z() != 0 ) {
        if( cata_mp::client_query_peek( p->z() ) ) {
            return;
        }
        const vertical_move_prompt prompt = make_peek_prompt( u, here, p->z() );
        if( const auto choice = prompt.query( u ) ) {
            const auto current = peek_destinations( u, here, p->z() );
            if( std::find( current.begin(), current.end(), choice->target ) != current.end() ) {
                peek( here.get_bub( choice->target ) );
            }
        }
        return;
    }
    const auto target = u.pos_bub( here ) + *p;
    if( cata_mp::is_client_mode() || ( here.inbounds( target ) && here.passable( target ) ) ) {
        peek( target );
    }
}

look_around_result game::look_from( const tripoint_bub_ms &p, bool standing, int z_range )
{
    map &here = get_map();
    if( !here.inbounds( p ) ) {
        return {};
    }
    const restore_on_out_of_scope restore_rng( rng_get_engine() );
    const scoped_map_viewpoint view( here, u, here.get_abs( p ), standing, z_range );
    tripoint_bub_ms center = p;
    ccb::domains::maps::build_map_cache( here,  p.z() );
    here.update_visibility_cache( p.z() );
    return look_around( { true, center, center, false, false, true, true } );
}

void game::peek( const tripoint_bub_ms &p )
{
    map &here = get_map();
    if( cata_mp::client_peek( u.pos_abs(), here.get_abs( p ) ) ) {
        return;
    }
    if( !here.inbounds( p ) ) {
        return;
    }
    const tripoint_abs_ms origin = u.pos_abs();
    const tripoint_abs_ms peek_position = here.get_abs( p );
    u.mod_moves( -u.get_speed() * 2 );
    const look_around_result result = look_from( p, p == u.pos_bub( here ) && u.is_crouching() );
    if( u.pos_abs() != origin || !here.inbounds( peek_position ) ) {
        return;
    }
    if( result.selection ) {
        apply_view_action( *result.selection );
    }
    if( result.peek_action ) {
        if( *result.peek_action == PA_BLIND_THROW ) {
            item_location loc;
            avatar_action::plthrow( u, loc, here.get_bub( peek_position ) );
        } else if( *result.peek_action == PA_BLIND_THROW_WIELDED ) {
            avatar_action::plthrow_wielded( u, here.get_bub( peek_position ) );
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

void game::draw_look_around_cursor( const tripoint_bub_ms &lp, const visibility_variables &cache )
{
    const map &here = get_map();

    if( !liveview.is_enabled() ) {
#if defined( TILES )
        if( is_draw_tiles_mode() ) {
            draw_cursor( lp );
            return;
        }
#endif
        const tripoint_bub_ms view_center = u.pos_bub() + u.mind().view_offset;
        visibility_type visibility = visibility_type::HIDDEN;
        const bool inbounds = here.inbounds( lp );
        if( inbounds ) {
            visibility = ccb::domains::maps::get_visibility( here,  ccb::domains::maps::apparent_light_at( here,  lp, cache ), cache );
        }
        if( visibility == visibility_type::CLEAR ) {
            const Creature *const creature = get_creature_tracker().creature_at( lp, true );
            if( creature != nullptr && u.sees( here, *creature ) ) {
                ccb::sim::prompts::draw_terrain_creature_3d(
                    *creature, { view_center.x(), view_center.y(), view_center.z() }, true );
            } else {
                ccb::sim::prompts::draw_terrain_highlight_tile(
                    here, { lp.x(), lp.y(), lp.z() },
                    ccb::protocol::world_coord{ view_center.x(), view_center.y(), view_center.z() } );
            }
        } else {
            std::string visibility_indicator;
            nc_color visibility_indicator_color = c_white;
            switch( visibility ) {
                case visibility_type::CLEAR:
                    // Already handled by the outer if statement
                    break;
                case visibility_type::BOOMER:
                case visibility_type::BOOMER_DARK:
                    visibility_indicator = '#';
                    visibility_indicator_color = c_pink;
                    break;
                case visibility_type::DARK:
                    visibility_indicator = '#';
                    visibility_indicator_color = c_dark_gray;
                    break;
                case visibility_type::LIT:
                    visibility_indicator = '#';
                    visibility_indicator_color = c_light_gray;
                    break;
                case visibility_type::HIDDEN:
                    visibility_indicator = 'x';
                    visibility_indicator_color = c_white;
                    break;
            }

            const tripoint_rel_ms screen_pos = point_rel_ms( POSX, POSY ) + lp - view_center;
            ccb::sim::prompts::draw_terrain_putch(
                { screen_pos.x(), screen_pos.y() },
                { visibility_indicator_color.to_color_pair_index(), visibility_indicator_color.is_bold(), visibility_indicator_color.is_blink() },
                visibility_indicator );
        }
    }
}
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

void game::display_scent()
{
    if( !use_tiles ) {
        int div = 0;
        const std::string prompt_msg = _( "Set scent map sensitivity to?" );
        const std::optional<int> chosen_div =
            ccb::sim::prompts::prompt_gameplay_query_int(
                "game::display_scent", prompt_msg, false );
        if( !chosen_div || *chosen_div != 0 ) {
            return;
        }
        div = *chosen_div;
        shared_ptr_fast<game::draw_callback_t> scent_cb = make_shared_fast<game::draw_callback_t>( [&]() {
            const tripoint_bub_ms center = u.pos_bub() + u.mind().view_offset;
            ccb::sim::prompts::draw_scent_map_on_terrain(
                scent, div * 2, { center.x(), center.y(), center.z() } );
        } );
        add_draw_callback( scent_cb );

        ccb::sim::prompts::redraw_gameplay_ui();
        ccb::sim::prompts::wait_gameplay_any_key();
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
            locations.emplace_back( u.pos_bub() ); // add player first.
            for( const Creature &critter : all_creatures() ) {
                if( critter.capabilities().requires_prompts ) {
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
                Creature *creature = get_creature_tracker().creature_at<Creature>( locations[chosen_ret] );
                displaying_visibility_creature = creature;
            }
        } else {
            const std::string msg = _( "No support for curses mode" );
            if( ccb::sim::prompts::notify_gameplay_popup( "game::display_visibility_curses",
                    msg ) ) {
                add_msg( m_info, "%s", msg );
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
            add_msg( m_info, "%s", msg );
        }
    }
}
