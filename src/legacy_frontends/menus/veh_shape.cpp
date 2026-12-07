#include "legacy_frontends/menus/veh_shape.h"

#include <algorithm>
#include <map>
#include <memory>

#include "avatar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "game.h"
#include "domains/systems/game_constants.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/input/input_context.h"
#include "domains/systems/input_enums.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "legacy_frontends/menus/legacy_prompt_helpers.h"
#include "domains/systems/localized_comparator.h"
#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/memory_fast.h"
#include "session/multiplayer/mp_client_conn.h"
#include "domains/items/item_uid.h"
#include "domains/systems/options.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "domains/systems/units.h"
#include "legacy_frontends/menus/veh_interact.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/veh_utils.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"

veh_shape::veh_shape( map &here, vehicle &vehicle ): veh( vehicle ), here( here ) { }

player_activity veh_shape::start( const tripoint_bub_ms &pos )
{
    map &temp = here; // Work around to get 'here' to be accepted into the lambda list
    avatar &you = get_avatar();
    on_out_of_scope cleanup( [&temp]() {
        temp.invalidate_map_cache( get_avatar().mind().view_offset.z() );
    } );
    restore_on_out_of_scope view_offset_prev( you.mind().view_offset );

    cursor_allowed.clear();
    for( const vpart_reference &part : veh.get_all_parts() ) {
        cursor_allowed.insert( part.pos_bub( here ) );
    }

    // The shape editor does not allow changing z-levels.  Initialise its plane
    // from the selected part, rather than the default z=0 cursor position.
    cursor_pos = pos;
    if( !set_cursor_pos( pos ) ) {
        debugmsg( "failed to set cursor at given part" );
        set_cursor_pos( veh.bub_part_pos( here, 0 ) );
    }

    const auto target_ui_cb = make_shared_fast<game::draw_callback_t>(
    [&]() {
        const avatar &you = get_avatar();
        g->draw_cursor_unobscuring( you.pos_bub( here ) + you.mind().view_offset );
    } );
    g->add_draw_callback( target_ui_cb );
    ui_adaptor ui;
    ui.mark_resize();
    init_input();

    std::string action = "CONFIRM";

    while( true ) {
        g->invalidate_main_ui_adaptor();
        ui_manager::redraw();

        if( action.empty() ) {
            action = ctxt.handle_input( get_option<int>( "EDGE_SCROLL" ) );
        }

        if( handle_cursor_movement( action ) || ( action == "HELP_KEYBINDINGS" ) ) {
            action.clear();
            continue;
        } else if( action == "CONFIRM" ) {
            std::optional<vpart_reference> part;
            do {
                part = select_part_at_cursor( _( "Choose part to change shape" ),
                                              _( "Confirm to select or quit to select another tile." ),
                []( const vpart_reference & vp ) {
                    if( vp.info().variants.size() <= 1 ) {
                        return ret_val<void>::make_failure( _( "Only one shape" ) );
                    } else if( vp.part_displayed() && vp.part_displayed()->part_index() != vp.part_index() ) {
                        return ret_val<void>::make_success( _( "Part is obscured" ) );
                    }
                    return ret_val<void>::make_success();
                }, part );
                if( part.has_value() ) {
                    change_part_shape( part.value() );
                    if( cata_mp::is_client_mode() && you.mind().activity.execution() == activity_execution::presentation ) {
                        return player_activity();
                    }
                }
            } while( part.has_value() );
            action.clear();
        } else if( action == "QUIT" ) {
            return player_activity();
        } else {
            debugmsg( "here be dragons" );
            return player_activity();
        }
    }
}

std::vector<vpart_reference> veh_shape::parts_under_cursor() const
{
    std::vector<vpart_reference> res;
    // TODO: tons of methods getting parts from vehicle but all of them seem inadequate?
    for( int part_idx = 0; part_idx < veh.part_count_real(); part_idx++ ) {
        const vehicle_part &p = veh.part( part_idx );
        if( veh.bub_part_pos( here, p ) == get_cursor_pos() && !p.is_fake ) {
            res.emplace_back( veh, part_idx );
        }
    }
    return res;
}

std::optional<vpart_reference> veh_shape::select_part_at_cursor(
    const std::string &title, const std::string &extra_description,
    const std::function<ret_val<void>( const vpart_reference & )> &predicate,
    const std::optional<vpart_reference> &preselect ) const
{
    const std::vector<vpart_reference> parts = parts_under_cursor();
    if( parts.empty() ) {
        return std::nullopt;
    }

    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.desc_enabled = !extra_description.empty();
    cfg.hilight_disabled = true;
    cfg.text = title;
    std::vector<ccb::sim::prompts::PromptMenuOption> opts;
    opts.reserve( parts.size() );

    for( const vpart_reference &pt : parts ) {
        ret_val<void> predicate_result = predicate( pt );
        const bool enabled = predicate_result.success();
        if( preselect && preselect->part_index() == pt.part_index() ) {
            cfg.initial_selected = static_cast<int>( opts.size() );
        }
        ccb::sim::prompts::PromptMenuOption opt;
        opt.retval = enabled ? static_cast<int>( opts.size() ) : -2;
        opt.id = std::to_string( opts.size() );
        opt.label = pt.part().name();
        opt.enabled = enabled;
        opt.hotkey = -1;
        opt.desc = extra_description;
        opt.col2 = predicate_result.str();
        opts.push_back( std::move( opt ) );
    }
    const int ret = ccb::legacy_frontends::menus::choose_menu(
                        "veh_shape::select_part", cfg, opts, nullptr, nullptr, nullptr, true );

    return ret >= 0 && static_cast<size_t>( ret ) < parts.size()
           ? std::optional<vpart_reference>( parts[ret] ) : std::nullopt;
}

void veh_shape::change_part_shape( vpart_reference vpr ) const
{
    vehicle_part &part = vpr.part();
    const vpart_info &vpi = part.info();
    veh_menu menu( this->veh, _( "Choose cosmetic variant:" ) );
    std::string chosen_variant = part.variant; // support for cancel
    const bool client = cata_mp::is_client_mode();
    const int index = vpr.part_index();
    const int64_t uid = part.get_base().uid().get_value();
    const auto vehicle_ref = veh.get_safe_reference();

    for( const auto &[vvid, vv] : vpi.variants ) {
        menu.add( vv.get_label() )
            .text_color( ( part.variant == vvid ) ? c_light_green : c_light_gray )
            .skip_locked_check()
            .skip_theft_check()
            .location( veh.bub_part_pos( here, part ).raw() )
            .desc( _( "Confirm to save or exit to revert" ) )
            .symbol( vv.get_symbol_curses( 0_degrees, false ) )
            .symbol_color( vpi.color )
        .on_select( [&part, client, variant_id = vvid]() {
            if( !client ) {
                part.variant = variant_id;
            }
        } )
        .on_submit( [&chosen_variant, variant_id = vvid]() {
            chosen_variant = variant_id;
        } );
    }

    menu.sort( []( const veh_menu_item & a, const veh_menu_item & b ) -> int {
        return localized_compare( a._text, b._text );
    } );
    menu.query();

    if( client ) {
        if( vehicle_ref && index >= 0 && index < veh.part_count() ) {
            const vehicle_part &selected = veh.part( index );
            if( !selected.removed && selected.get_base().uid().get_value() == uid &&
                chosen_variant != selected.variant ) {
                ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                    cata_mp::client_start_vehicle_work( here, VEHICLE_SHAPE, veh, selected.mount_pos3(),
                                                        selected.info(), &selected, item_location(),
                                                        false, false, chosen_variant );
                } );
            }
        }
    } else {
        part.variant = chosen_variant;
    }
}

tripoint_bub_ms veh_shape::get_cursor_pos() const
{
    return cursor_pos;
}

bool veh_shape::set_cursor_pos( const tripoint_bub_ms &new_pos )
{
    avatar &you = get_avatar();

    int z = std::max( { new_pos.z(), -fov_3d_z_range, -OVERMAP_DEPTH } );
    z = std::min( {z, fov_3d_z_range, OVERMAP_HEIGHT } );

    if( !allow_zlevel_shift ) {
        z = cursor_pos.z();
    }
    tripoint_bub_ms target_pos( new_pos.xy(), z );

    if( cursor_allowed.find( target_pos ) == cursor_allowed.cend() ) {
        return false;
    }

    if( z != cursor_pos.z() ) {
        here.invalidate_map_cache( z );
    }
    cursor_pos = target_pos;
    you.mind().view_offset = cursor_pos - you.pos_bub();
    return true;
}

bool veh_shape::handle_cursor_movement( const std::string &action )
{
    if( action == "MOUSE_MOVE" || action == "TIMEOUT" ) {
        tripoint_rel_ms edge_scroll = g->mouse_edge_scrolling_terrain( ctxt );
        set_cursor_pos( get_cursor_pos() + edge_scroll );
    } else if( const std::optional<tripoint_rel_ms> delta = ctxt.get_direction_rel_ms( action ) ) {
        set_cursor_pos( get_cursor_pos() + *delta ); // move cursor with directional keys
    } else if( action == "zoom_in" ) {
        g->zoom_in();
    } else if( action == "zoom_out" ) {
        g->zoom_out();
    } else if( action == "SELECT" ) {
        const std::optional<tripoint_bub_ms> mouse_pos = ctxt.get_coordinates(
                game_windows( *g ).w_terrain );
        if( !mouse_pos ) {
            return false;
        }
        if( get_cursor_pos() != *mouse_pos ) {
            set_cursor_pos( *mouse_pos );
        }
    } else if( action == "LEVEL_UP" ) {
        set_cursor_pos( get_cursor_pos() + tripoint::above );
    } else if( action == "LEVEL_DOWN" ) {
        set_cursor_pos( get_cursor_pos() + tripoint::below );
    } else {
        return false;
    }

    return true;
}

void veh_shape::init_input()
{
    ctxt = input_context( "VEH_SHAPES", keyboard_mode::keycode );
    ctxt.set_iso( true );
    ctxt.register_directions();
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "SELECT" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    ctxt.register_action( "MOUSE_MOVE" );
    ctxt.register_action( "LEVEL_UP" );
    ctxt.register_action( "LEVEL_DOWN" );
    ctxt.register_action( "REMOVE" );
    ctxt.register_action( "zoom_out" );
    ctxt.register_action( "zoom_in" );
}
