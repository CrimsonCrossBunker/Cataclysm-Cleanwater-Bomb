#define MP_ENABLED
#include "domains/game/game_internal.h"
#include "game.h"

#include <algorithm>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <set>
#include <string>
#include <utility>

#include "action.h"
#include "activity_handlers.h"
#include "avatar.h"
#include "avatar_action.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "character.h"
#include "clzones.h"
#include "color.h"
#include "computer.h"
#include "condition.h"
#include "construction.h"
#include "coordinates.h"
#include "creature_tracker.h"
#include "cuboid_rectangle.h"
#include "current_map.h"
#include "debug.h"
#include "debug_menu.h"
#include "dialogue.h"
#include "editmap.h"
#include "effect_on_condition.h"
#include "end_screen.h"
#include "enums.h"
#include "event_bus.h"
#include "flexbuffer_json-inl.h"
#include "gates.h"
#include "iexamine.h"
#include "init.h"
#include "inventory.h"
#include "item.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_stack.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "json.h"
#include "level_cache.h"
#include "lightmap.h"
#include "line.h"
#include "lua_platform_hooks.h"
#include "lua_platform_runtime.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_selector.h"
#include "map_viewpoint.h"
#include "mapbuffer.h"
#include "messages.h"
#include "mission.h"
#include "monster.h"
#include "mp_client_conn.h"
#include "mp_inventory_activity.h"
#include "mp_world_session.h"
#include "mtype.h"
#include "npc.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overmap.h"
#include "overmapbuffer.h"
#include "panels.h"
#include "path_info.h"
#include "pathfinding.h"
#include "power_network.h"
#include "rng.h"
#include "safe_reference.h"
#include "scent_map.h"
#include "sounds.h"
#include "start_location.h"
#include "string_formatter.h"
#include "string_input_popup.h"
#include "surroundings_menu.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "tileray.h"
#include "tool_activity_target.h"
#include "translations.h"
#include "trap.h"
#include "uilist.h"
#include "uistate.h"
#include "units.h"
#include "veh_appliance.h"
#include "veh_interact.h"
#include "veh_type.h"
#include "vehicle.h"
#include "vehicle_control.h"
#include "vehicle_turning.h"
#include "vertical_movement.h"
#include "viewer.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "walking.h"
#include "wcwidth.h"
#include "weakpoint.h"
#include "weather.h"
#include "weather_type.h"
#ifdef MP_ENABLED
    #include "mp_gamestate.h"
    #include "mp_melee.h"
    #include "mp_unload.h"
    #include "mp_equipment.h"
#endif

static const skill_id skill_driving( "driving" );

static int veh_lumi( vehicle &veh )
{
    float veh_luminance = 0.0f;
    float iteration = 1.0f;
    auto lights = veh.lights();

    for( const vehicle_part *pt : lights ) {
        const vpart_info &vp = pt->info();
        if( vp.has_flag( VPFLAG_CONE_LIGHT ) ||
            vp.has_flag( VPFLAG_WIDE_CONE_LIGHT ) ) {
            veh_luminance += vp.bonus / iteration;
            iteration = iteration * 1.1f;
        }
    }
    // Calculation: see lightmap.cpp
    return LIGHT_RANGE( ( veh_luminance * 3 ) );
}

void game::calc_driving_offset( vehicle *veh )
{
    map &here = get_map();

    if( veh == nullptr || !get_option<bool>( "DRIVING_VIEW_OFFSET" ) ) {
        set_driving_view_offset( point_rel_ms::zero );
        return;
    }
    const int g_light_level = static_cast<int>( light_level( u.posz() ) );
    const int light_sight_range = u.sight_range( g_light_level );
    int sight = std::max( veh_lumi( *veh ), light_sight_range );

    // The maximal offset will leave at least this many tiles
    // between the PC and the edge of the main window.
    static const int border_range = 2;
    point_rel_ms max_offset( ( getmaxx( w_terrain ) + 1 ) / 2 - border_range - 1,
                             ( getmaxy( w_terrain ) + 1 ) / 2 - border_range - 1 );

    // velocity at or below this results in no offset at all
    static const float min_offset_vel = 1 * vehicles::vmiph_per_tile;
    // velocity at or above this results in maximal offset
    const float max_offset_vel = std::min( max_offset.y(), max_offset.x() ) *
                                 vehicles::vmiph_per_tile;
    float velocity = veh->velocity;
    rl_vec2d offset = veh->move_vec();
    if( !veh->skidding && veh->player_in_control( here,  u ) &&
        std::abs( veh->cruise_velocity - veh->velocity ) < 7 * vehicles::vmiph_per_tile ) {
        // Use cruise_velocity, but only if
        // it is not too different from the actual velocity.
        // The actual velocity changes too often (see above slowdown).
        // Using it makes would make the offset change far too often.
        offset = veh->face_vec();
        velocity = veh->cruise_velocity;
    }
    const float rel_offset = inverse_lerp( min_offset_vel, max_offset_vel, velocity );
    // Squeeze into the corners, by making the offset vector longer,
    // the PC is still in view as long as both offset.x and
    // offset.y are <= 1
    if( std::fabs( offset.x ) > std::fabs( offset.y ) && std::fabs( offset.x ) > 0.2 ) {
        offset.y /= std::fabs( offset.x );
        offset.x = ( offset.x > 0 ) ? +1 : -1;
    } else if( std::fabs( offset.y ) > 0.2 ) {
        offset.x /= std::fabs( offset.y );
        offset.y = offset.y > 0 ? +1 : -1;
    }
    offset.x *= rel_offset;
    offset.y *= rel_offset;
    offset.x *= max_offset.x();
    offset.y *= max_offset.y();
    // [ ----@---- ] sight=6
    // [ --@------ ] offset=2
    // [ -@------# ] offset=3
    // can see sights square in every direction, total visible area is
    // (2*sight+1)x(2*sight+1), but the window is only
    // getmaxx(w_terrain) x getmaxy(w_terrain)
    // The area outside of the window is maxoff (sight-getmax/2).
    // If that value is <= 0, the whole visible area fits the window.
    // don't apply the view offset at all.
    // If the offset is > maxoff, only apply at most maxoff, everything
    // above leads to invisible area in front of the car.
    // It will display (getmax/2+offset) squares in one direction and
    // (getmax/2-offset) in the opposite direction (centered on the PC).
    const point_rel_ms maxoff( ( sight * 2 + 1 - getmaxx( w_terrain ) ) / 2,
                               ( sight * 2 + 1 - getmaxy( w_terrain ) ) / 2 );
    if( maxoff.x() <= 0 ) {
        offset.x = 0;
    } else if( offset.x > 0 && offset.x > maxoff.x() ) {
        offset.x = maxoff.x();
    } else if( offset.x < 0 && -offset.x > maxoff.x() ) {
        offset.x = -maxoff.x();
    }
    if( maxoff.y() <= 0 ) {
        offset.y = 0;
    } else if( offset.y > 0 && offset.y > maxoff.y() ) {
        offset.y = maxoff.y();
    } else if( offset.y < 0 && -offset.y > maxoff.y() ) {
        offset.y = -maxoff.y();
    }

    // Turn the offset into a vector that increments the offset toward the desired position
    // instead of setting it there instantly, should smooth out jerkiness.
    const point_rel_ms offset_difference( -driving_view_offset + point( offset.x, offset.y ) );

    const point_rel_ms offset_sign( ( offset_difference.x() < 0 ) ? -1 : 1,
                                    ( offset_difference.y() < 0 ) ? -1 : 1 );
    // Shift the current offset in the direction of the calculated offset by one tile
    // per draw event, but snap to calculated offset if we're close enough to avoid jitter.
    offset.x = ( std::abs( offset_difference.x() ) > 1 ) ?
               ( driving_view_offset.x() + offset_sign.x() ) : offset.x;
    offset.y = ( std::abs( offset_difference.y() ) > 1 ) ?
               ( driving_view_offset.y() + offset_sign.y() ) : offset.y;

    set_driving_view_offset( { offset.x, offset.y } );
}

void game::set_driving_view_offset( const point_rel_ms &p )
{
    // remove the previous driving offset,
    // store the new offset and apply the new offset.
    u.view_offset.raw() -=
                     driving_view_offset.raw(); // TODO: Implement -= etc. for relative coordinates.
    driving_view_offset = p;
    u.view_offset.raw() +=
                     driving_view_offset.raw(); // TODO: Implement -= etc. for relative coordinates.
}
// A little helper to draw footstep glyphs.
static void draw_footsteps( const catacurses::window &window, const tripoint_rel_ms &offset )
{
    wattron( window, c_yellow );
    for( const tripoint_bub_ms &footstep : sounds::get_footstep_markers() ) {
        char glyph = '?';
        if( footstep.z() != offset.z() ) { // Here z isn't an offset, but a coordinate
            glyph = footstep.z() > offset.z() ? '^' : 'v';
        }

        mvwaddch( window, footstep.raw().xy() + offset.raw().xy(), glyph );
    }
    wattroff( window, c_yellow );
}
void game::init_draw_async_anim_curses( const tripoint_bub_ms &p, const std::string &ncstr,
                                        const nc_color &nccol )
{
    std::pair <std::string, nc_color> anim( ncstr, nccol );
    async_anim_layer_curses[p] = anim;
}

void game::draw_async_anim_curses()
{
    map &here = get_map();
    const tripoint_bub_ms pos = u.pos_bub( here );

    // game::draw_async_anim_curses can be called multiple times, storing each animation to be played in async_anim_layer_curses
    // Iterate through every animation in async_anim_layer
    for( const auto &anim : async_anim_layer_curses ) {
        const tripoint_bub_ms p = anim.first - u.view_offset + tripoint( POSX - pos.x(), POSY - pos.y(),
            -pos.z() );
        const std::string ncstr = anim.second.first;
        const nc_color nccol = anim.second.second;

        mvwprintz( w_terrain, p.xy().raw(), nccol, ncstr );
    }
}

bool game::void_async_anim_curses()
{
    if( async_anim_layer_curses.empty() ) {
        return false;
    }
    async_anim_layer_curses.clear();
    return true;
}

void game::init_draw_blink_curses( const tripoint_bub_ms &p, const std::string &ncstr,
                                   const nc_color &nccol )
{
    std::pair <std::string, nc_color> anim( ncstr, nccol );
    blink_layer_curses[p] = anim;
}

void game::draw_blink_curses()
{
    map &here = get_map();

    // game::draw_blink_curses can be called multiple times, storing each animation to be played in blink_layer_curses
    // Iterate through every animation in async_anim_layer
    const tripoint_bub_ms pos = u.pos_bub( here );

    for( const auto &anim : blink_layer_curses ) {
        const tripoint_bub_ms p = anim.first - u.view_offset + tripoint( POSX - pos.x(), POSY - pos.y(),
            -u.posz() );
        const std::string ncstr = anim.second.first;
        const nc_color nccol = anim.second.second;

        mvwprintz( w_terrain, p.raw().xy(), nccol, ncstr );
    }
}

void game::void_blink_curses()
{
    blink_layer_curses.clear();
}

bool game::has_blink_curses()
{
    return !blink_layer_curses.empty();
}

void game::vehicle_turning_assist()
{
    map &here = get_map();
    vehicle *veh = controlled_vehicle( u, here );
    if( !veh ) {
        add_msg( m_info, _( "You must be driving to choose a turning control point." ) );
        return;
    }
    if( cata_mp::is_client_mode() ) {
        add_msg( m_info, _( "Turning control points are not yet supported on multiplayer clients." ) );
        return;
    }
    if( veh->turning_arc ) {
        veh->turning_arc.reset();
        add_msg( m_info, _( "Turning assistance cancelled." ) );
        return;
    }
    if( veh->velocity <= 0 || veh->skidding || veh->is_flying_in_air() || veh->is_on_ramp ||
        veh->can_use_rails( here ) || !veh->valid_wheel_config( here ) ||
        veh->steering_effectiveness( here ) <= 0.0f || !veh->can_control_on_land( u ) ||
        veh->is_autodriving || veh->autopilot_on ) {
        add_msg( m_info,
                 _( "Turning assistance requires a forward-moving land vehicle under your control." ) );
        return;
    }
    const safe_reference<vehicle> lifetime = veh->get_safe_reference();
    add_msg( m_info, _( "Select a visible point ahead and to one side to define the turning arc." ) );
    const std::optional<tripoint_bub_ms> target = look_around();
    if( !target || !lifetime || controlled_vehicle( u, here ) != veh ) {
        return;
    }
    const tripoint_bub_ms origin = veh->pos_bub( here );
    if( target->z() != origin.z() || !here.inbounds( *target ) || !u.sees( here, *target ) ) {
        add_msg( m_info, _( "Choose a visible point on the same level as your vehicle." ) );
        return;
    }
    const tripoint_rel_ms delta = *target - origin;
    const double heading = to_radians( veh->turn_dir );
    const double forward = delta.x() * std::cos( heading ) + delta.y() * std::sin( heading );
    const double lateral = -delta.x() * std::sin( heading ) + delta.y() * std::cos( heading );
    const std::optional<vehicle_turning_arc> arc = vehicle_turning_arc::through( forward, lateral );
    if( !arc ) {
        add_msg( m_info,
                 _( "That point requires too sharp a turn.  Choose a point farther ahead and to one side." ) );
        return;
    }
    veh->pldrive( here, u, 0, 0, 0, arc );
    if( lifetime && veh->turning_arc ) {
        vehicle_guidance = true;
        add_msg( m_info,
                 _( "Turning assistance engaged.  Steer manually, brake, or choose this action again to cancel." ) );
    }
}

void game::draw_vehicle_guidance()
{
    map &here = get_map();
    const vehicle *veh = controlled_vehicle( u, here );
    if( !vehicle_guidance || !veh || is_looking || u.view_offset.z() != 0 ||
        veh->skidding || veh->is_flying_in_air() || veh->is_on_ramp ) {
        return;
    }
    const tripoint_bub_ms origin = veh->pos_bub( here );
    const tripoint_bub_ms center = u.pos_bub( here ) + u.view_offset;
    const double heading = to_radians( veh->face.dir() );
    double left = 0.0;
    double right = 0.0;
    double front = 0.0;
    double rear = 0.0;
    for( const tripoint_abs_ms &p : veh->get_points() ) {
        const tripoint_rel_ms d = here.get_bub( p ) - origin;
        const double longitudinal = d.x() * std::cos( heading ) + d.y() * std::sin( heading );
        const double lateral = -d.x() * std::sin( heading ) + d.y() * std::cos( heading );
        left = std::min( left, lateral );
        right = std::max( right, lateral );
        rear = std::min( rear, longitudinal );
        front = std::max( front, longitudinal );
    }
    // Match the movement engine's tile-step budget for one second.  Drag,
    // acceleration, terrain and collisions can change the actual endpoint.
    const int steps = std::clamp( static_cast<int>( std::ceil( std::abs( veh->velocity ) /
        vehicles::vmiph_per_tile ) ), 0, 60 );
    const double skill = u.get_skill_level( skill_driving );
    const int uncertainty = std::clamp( static_cast<int>( std::ceil( steps /
        ( 2.0 * ( skill + 1.0 ) ) ) ), 0, 6 );
    std::set<tripoint_bub_ms> guides;
    std::set<tripoint_bub_ms> estimate;
    tripoint_bub_ms predicted = origin;
    tileray ray = veh->face;
    std::optional<vehicle_turning_arc> arc = veh->turning_arc;
    if( !arc && veh->turn_dir != ray.dir() ) {
        ray.init( veh->turn_dir );
    }
    for( int step = 0; step <= steps; ++step ) {
        const double angle = to_radians( ray.dir() );
        // Project the two sides of the vehicle along its predicted heading.
        for( const double side : {
                 left - 1.0, right + 1.0
             } ) {
            const tripoint_bub_ms p = predicted + point(
                                          std::lround( front * std::cos( angle ) - side * std::sin( angle ) ),
                                          std::lround( front * std::sin( angle ) + side * std::cos( angle ) ) );
            guides.insert( p );
        }
        if( step == steps ) {
            int min_x = INT_MAX;
            int max_x = INT_MIN;
            int min_y = INT_MAX;
            int max_y = INT_MIN;
            for( const double along : {
                     rear, front
                 } ) {
                for( const double side : {
                         left, right
                     } ) {
                    const point corner(
                        std::lround( along * std::cos( angle ) - side * std::sin( angle ) ),
                        std::lround( along * std::sin( angle ) + side * std::cos( angle ) ) );
                    min_x = std::min( min_x, corner.x - uncertainty );
                    max_x = std::max( max_x, corner.x + uncertainty );
                    min_y = std::min( min_y, corner.y - uncertainty );
                    max_y = std::max( max_y, corner.y + uncertainty );
                }
            }
            for( int x = min_x; x <= max_x; ++x ) {
                estimate.insert( predicted + point( x, min_y ) );
                estimate.insert( predicted + point( x, max_y ) );
            }
            for( int y = min_y; y <= max_y; ++y ) {
                estimate.insert( predicted + point( min_x, y ) );
                estimate.insert( predicted + point( max_x, y ) );
            }
            break;
        }
        if( arc ) {
            const units::angle next = ray.dir() + units::from_radians( arc->advance( angle ) );
            ray.redirect( next );
            if( arc->finished() ) {
                arc.reset();
            }
        }
        ray.advance( veh->velocity < 0 ? -1 : 1 );
        predicted += point( ray.dx(), ray.dy() );
    }
    guides.insert( estimate.begin(), estimate.end() );
    for( const tripoint_bub_ms &p : guides ) {
        if( !here.inbounds( p ) || !is_in_viewport( p ) || !u.sees( here, p ) ) {
            continue;
        }
        if( use_tiles ) {
            draw_highlight( p );
        } else {
            const point screen = p.xy().raw() - center.xy().raw() + point( POSX, POSY );
            mvwputch( w_terrain, screen, estimate.count( p ) ? c_yellow : c_light_cyan,
                      estimate.count( p ) ? '?' : '+' );
        }
    }
}
void game::draw_panels( bool force_draw )
{
    static int previous_turn = -1;
    const int current_turn = to_turns<int>( calendar::turn - calendar::turn_zero );
    const bool draw_this_turn = current_turn > previous_turn || force_draw;
    panel_manager &mgr = panel_manager::get_manager();
    int y = 0;
    const bool sidebar_right = get_option<std::string>( "SIDEBAR_POSITION" ) == "right";
    int spacer = get_option<bool>( "SIDEBAR_SPACERS" ) ? 1 : 0;
    // Total up height used by all panels, and see what is left over for log
    int log_height = 0;
    for( const window_panel &panel : mgr.get_current_layout().panels() ) {
        // Skip height processing
        if( !panel.toggle || !panel.render() ) {
            continue;
        }
        // The panel with height -2 is the message log panel
        const int p_height = panel.get_height();
        if( p_height != -2 ) {
            log_height += p_height + spacer;
        }
    }
    log_height = std::max( TERMY - log_height, 3 );
    // Draw each panel having render() true
    for( const window_panel &panel : mgr.get_current_layout().panels() ) {
        if( panel.render() ) {
            // height clamped to window height.
            int h = std::min( panel.get_height(), TERMY - y );
            // The panel with height -2 is the message log panel
            if( h == -2 ) {
                h = log_height;
            }
            h += spacer;
            if( panel.toggle && panel.render() && h > 0 ) {
                if( panel.always_draw || draw_this_turn ) {
                    catacurses::window w = catacurses::newwin( h, panel.get_width(),
                        point( sidebar_right ? TERMX - panel.get_width() : 0, y ) );
                    int tmp_h = panel.draw( { u, w, panel.get_widget() } );
                    h += tmp_h;
                    // lines skipped for rendering -> reclaim space in the sidebar
                    if( tmp_h < 0 ) {
                        y += h;
                        log_height -= tmp_h;
                        continue;
                    }
                }
                if( show_panel_adm ) {
                    const std::string panel_name = panel.get_name();
                    const int panel_name_width = utf8_width( panel_name );
                    catacurses::window label = catacurses::newwin( 1, panel_name_width, point( sidebar_right ?
                        TERMX - panel.get_width() - panel_name_width - 1 : panel.get_width() + 1, y ) );
                    werase( label );
                    mvwprintz( label, point::zero, c_light_red, panel_name );
                    wnoutrefresh( label );
                    label = catacurses::newwin( h, 1,
                                                point( sidebar_right ? TERMX - panel.get_width() - 1 : panel.get_width(), y ) );
                    werase( label );
                    wattron( label, c_light_red );
                    if( h == 1 ) {
                        mvwaddch( label, point::zero, LINE_OXOX );
                    } else {
                        mvwaddch( label, point::zero, LINE_OXXX );
                        // NOLINTNEXTLINE(cata-use-named-point-constants)
                        mvwvline( label, point( 0, 1 ), LINE_XOXO, h - 2 ) ;
                        mvwaddch( label, point( 0, h - 1 ), sidebar_right ? LINE_XXOO : LINE_XOOX );
                    }
                    wattroff( label, c_light_red );
                    wnoutrefresh( label );
                }
                y += h;
            }
        }
    }
    previous_turn = current_turn;
}
void game::draw_critter( const Creature &critter, const tripoint_bub_ms &center )
{
    const map &here = get_map();

    const tripoint_bub_ms critter_pos = critter.pos_bub( here );
    const int my = POSY + ( critter_pos.y() - center.y() );
    const int mx = POSX + ( critter_pos.x() - center.x() );
    if( !is_valid_in_w_terrain( { mx, my } ) ) {
        return;
    }
    if( critter_pos.z() != center.z() ) {
        if( critter_pos.z() == center.z() - 1 &&
            ( debug_mode || u.sees( here, critter ) ) &&
            here.valid_move( critter_pos, critter_pos + tripoint::above, false, true ) ) {
            // Monster is below
            // TODO: Make this show something more informative than just green 'v'
            // TODO: Allow looking at this mon with look command
            init_draw_blink_curses( { critter_pos.xy(), center.z() }, "v", c_green_cyan );
        }
        if( critter_pos.z() == center.z() + 1 &&
            ( debug_mode || u.sees( here, critter ) ) &&
            here.valid_move( critter_pos, critter_pos + tripoint::below, false, true ) ) {
            // Monster is above
            init_draw_blink_curses( { critter_pos.xy(), center.z() }, "^", c_green_cyan );
        }
        return;
    }
    if( u.sees( here, critter ) || &critter == &u ) {
        critter.draw( w_terrain, point_bub_ms( center.xy() ), false );
        return;
    }
    const_dialogue d( get_const_talker_for( u ), get_const_talker_for( critter ) );
    const enchant_cache::special_vision sees_with_special = u.enchantment_cache->get_vision( d );
    if( !sees_with_special.is_empty() ) {
        const enchant_cache::special_vision_descriptions special_vis_desc =
            u.enchantment_cache->get_vision_description_struct( sees_with_special, d );
        mvwputch( w_terrain, point( mx, my ), special_vis_desc.color, special_vis_desc.symbol );
    }
}
void game::draw_ter( const bool draw_sounds )
{
    map &here = get_map();

    draw_ter( u.pos_bub( here ) + u.view_offset, is_looking,
              draw_sounds );
}

void game::draw_ter( const tripoint_bub_ms &center, const bool looking, const bool draw_sounds )
{
    map &here = get_map();
    const tripoint_bub_ms pos = u.pos_bub( );

    ter_view_p = center;

    here.draw( w_terrain, tripoint_bub_ms( center ) );

    if( draw_sounds ) {
        draw_footsteps( w_terrain, tripoint_rel_ms( -center.x(), -center.y(), center.z() ) + point( POSX,
                POSY ) );
    }

    for( Creature &critter : all_creatures() ) {
        draw_critter( critter, center );
    }

    if( !destination_preview.empty() && u.view_offset.z() == 0 ) {
        // Draw auto move preview trail
        const tripoint_bub_ms &final_destination = destination_preview.back();
        tripoint_bub_ms line_center = pos + u.view_offset;
        draw_line( final_destination, line_center, destination_preview, true );
        // TODO: fix point types
        mvwputch( w_terrain,
                  final_destination.xy().raw() - u.view_offset.xy().raw() +
                  point( POSX - pos.x(), POSY - pos.y() ), c_white, 'X' );
    }

#ifdef MP_ENABLED
    if( ( u.controlling_vehicle || cata_mp::client_ctrl_veh() ) && !looking ) {
#else
    if( u.controlling_vehicle && !looking ) {
#endif
        draw_veh_dir_indicator( false );
        draw_veh_dir_indicator( true );
    }
}

std::optional<tripoint_rel_ms> game::get_veh_dir_indicator_location( bool next ) const
{
    map &here = get_map();

    if( !get_option<bool>( "VEHICLE_DIR_INDICATOR" ) ) {
        return std::nullopt;
    }
#ifdef MP_ENABLED
    if( cata_mp::is_client_mode() && cata_mp::client_ctrl_veh() ) {
        vehicle *veh = nullptr;
        if( const optional_vpart_position vp = here.veh_at( u.pos_bub() ) ) {
            veh = &vp->vehicle();
        } else {
            const tripoint_abs_ms vabs = cata_mp::client_ctrl_veh_abs();
            if( here.inbounds( vabs ) ) {
                if( const optional_vpart_position cvp = here.veh_at( here.get_bub( vabs ) ) ) {
                    veh = &cvp->vehicle();
                }
            }
        }
        if( !veh ) {
            return std::nullopt;
        }
        rl_vec2d face = next ? veh->dir_vec() : veh->face_vec();
        float r = 10.0f;
        return tripoint_rel_ms( static_cast<int>( r * face.x ), static_cast<int>( r * face.y ),
                                u.posz() );
    }
#endif
    const optional_vpart_position vp = here.veh_at( u.pos_bub() );
    if( !vp ) {
        return std::nullopt;
    }
    vehicle *const veh = &vp->vehicle();
    rl_vec2d face = next ? veh->dir_vec() : veh->face_vec();
    float r = 10.0f;
    return tripoint_rel_ms( static_cast<int>( r * face.x ), static_cast<int>( r * face.y ), u.posz() );
}

void game::draw_veh_dir_indicator( bool next )
{
    if( const std::optional<tripoint_rel_ms> indicator_offset = get_veh_dir_indicator_location(
            next ) ) {
        nc_color col = next ? c_white : c_dark_gray;
        mvwputch( w_terrain, indicator_offset->raw().xy() - u.view_offset.xy().raw() + point( POSX, POSY ),
                  col,
                  'X' );
    }
}
void game::toggle_debug_hour_timer()
{
    debug_hour_timer.toggle();
}

void game::debug_hour_timer::toggle()
{
    enabled = !enabled;
    start_time = std::nullopt;
    add_msg( string_format( "debug timer %s", enabled ? "enabled" : "disabled" ) );
}

void game::debug_hour_timer::print_time()
{
    if( enabled ) {
        if( calendar::once_every( time_duration::from_hours( 1 ) ) ) {
            const IRLTimeMs now = std::chrono::time_point_cast<std::chrono::milliseconds>(
                                      std::chrono::steady_clock::now() );
            if( start_time ) {
                add_msg( "in-game hour took: %d ms", ( now - *start_time ).count() );
            } else {
                add_msg( "starting debug timer" );
            }
            start_time = now;
        }
    }
}
