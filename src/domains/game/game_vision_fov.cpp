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
#include "activity_handlers.h"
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
#include "core/ui_prompt_hook.h"
#include "creature_tracker.h"
#include "current_map.h"
#include "editmap.h"
#include "enums.h"
#include "event_bus.h"
#include "flexbuffer_json-inl.h"
#include "gates.h"
#include "iexamine.h"
#include "input.h"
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
#include "live_view.h"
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
#include "popup.h"
#include "rng.h"
#include "scent_map.h"
#include "start_location.h"
#include "surroundings_menu.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "timed_event.h"
#include "tool_activity_target.h"
#include "translations.h"
#include "trap.h"
#include "ui_manager.h"
#include "uilist.h"
#include "veh_appliance.h"
#include "veh_interact.h"
#include "vehicle.h"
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
    const std::optional<tripoint_rel_ms> p = choose_direction( _( "Peek where?" ), true );
    if( !p || u.pos_abs() != origin ) {
        return;
    }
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
    here.build_map_cache( p.z() );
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
    editmap_ui editmap;
    editmap.handle_action();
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
        const tripoint_bub_ms view_center = u.pos_bub() + u.view_offset;
        visibility_type visibility = visibility_type::HIDDEN;
        const bool inbounds = here.inbounds( lp );
        if( inbounds ) {
            visibility = here.get_visibility( here.apparent_light_at( lp, cache ), cache );
        }
        if( visibility == visibility_type::CLEAR ) {
            const Creature *const creature = get_creature_tracker().creature_at( lp, true );
            if( creature != nullptr && u.sees( here, *creature ) ) {
                creature->draw( w_terrain, view_center, true );
            } else {
                here.drawsq( w_terrain, lp, drawsq_params().highlight( true ).center( view_center ) );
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
            mvwputch( w_terrain, screen_pos.raw().xy(), visibility_indicator_color, visibility_indicator );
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
        bool got_val = false;
        if( ccb::core::has_active_ui_prompt_hook() ) {
            if( const std::optional<double> val = ccb::core::try_headless_number_input(
                    "game::display_scent", prompt_msg, 0.0 ) ) {
                if( std::isfinite( *val ) && *val >= static_cast<double>( INT_MIN ) &&
                    *val <= static_cast<double>( INT_MAX ) ) {
                    div = static_cast<int>( *val );
                    got_val = true;
                }
            }
        } else {
            got_val = query_int( div, false, prompt_msg );
        }
        if( !got_val || div != 0 ) {
            return;
        }
        shared_ptr_fast<game::draw_callback_t> scent_cb = make_shared_fast<game::draw_callback_t>( [&]() {
            scent.draw( w_terrain, div * 2, u.pos_bub() + u.view_offset );
        } );
        g->add_draw_callback( scent_cb );

        ui_manager::redraw();
        if( !ccb::core::has_active_ui_prompt_hook() ) {
            inp_mngr.wait_for_any_key();
        }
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
            locations.emplace_back( get_player_character().pos_bub() ); // add player first.
            for( const Creature &critter : g->all_creatures() ) {
                if( critter.is_avatar() ) {
                    continue;
                }
                labels.emplace_back( critter.disp_name() );
                locations.emplace_back( critter.pos_bub() );
            }

            int chosen_ret = UILIST_CANCEL;
            if( ccb::core::has_active_ui_prompt_hook() ) {
                std::vector<ccb::core::ui_prompt_option> options;
                options.reserve( labels.size() );
                for( size_t idx = 0; idx < labels.size(); ++idx ) {
                    options.push_back( {
                        static_cast<int>( idx ), std::to_string( idx ), labels[idx], true
                    } );
                }
                if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                        "game::display_visibility", _( "Display visibility" ), options, true ) ) {
                    if( ccb::internal::game_split::is_valid_headless_choice( options, *chosen ) ) {
                        chosen_ret = *chosen;
                    }
                }
            } else {
                uilist creature_menu;
                int num_creatures = 0;
                for( const std::string &lbl : labels ) {
                    creature_menu.addentry( num_creatures++, true, MENU_AUTOASSIGN, "%s", lbl );
                }

                pointmenu_cb callback( locations );
                creature_menu.callback = &callback;
                creature_menu.query();
                chosen_ret = creature_menu.ret;
            }
            if( chosen_ret >= 0 && static_cast<size_t>( chosen_ret ) < locations.size() ) {
                Creature *creature = get_creature_tracker().creature_at<Creature>( locations[chosen_ret] );
                displaying_visibility_creature = creature;
            }
        } else {
            const std::string msg = _( "No support for curses mode" );
            if( ccb::internal::game_split::notify_popup_or_headless( "game::display_visibility_curses",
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
        if( !g->display_overlay_state( ACTION_DISPLAY_LIGHTING ) ) {
            return;
        }
        std::vector<std::string> lighting_menu_strings{
            "Global lighting conditions"
        };

        int chosen_ret = UILIST_CANCEL;
        if( ccb::core::has_active_ui_prompt_hook() ) {
            std::vector<ccb::core::ui_prompt_option> options;
            options.reserve( lighting_menu_strings.size() );
            for( size_t idx = 0; idx < lighting_menu_strings.size(); ++idx ) {
                options.push_back( {
                    static_cast<int>( idx ), std::to_string( idx ), lighting_menu_strings[idx], true
                } );
            }
            if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                    "game::display_lighting", _( "Display lighting" ), options, true ) ) {
                if( ccb::internal::game_split::is_valid_headless_choice( options, *chosen ) ) {
                    chosen_ret = *chosen;
                }
            }
        } else {
            uilist lighting_menu;
            int count = 0;
            for( const auto &menu_str : lighting_menu_strings ) {
                lighting_menu.addentry( count++, true, MENU_AUTOASSIGN, "%s", menu_str );
            }

            lighting_menu.query();
            chosen_ret = lighting_menu.ret;
        }
        if( ( chosen_ret >= 0 ) &&
            ( static_cast<size_t>( chosen_ret ) < lighting_menu_strings.size() ) ) {
            g->displaying_lighting_condition = chosen_ret;
        }
    } else {
        const std::string msg = _( "No support for curses mode" );
        if( ccb::internal::game_split::notify_popup_or_headless( "game::display_lighting_curses", msg ) ) {
            add_msg( m_info, "%s", msg );
        }
    }
}
