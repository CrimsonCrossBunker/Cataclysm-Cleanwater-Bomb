#include "legacy_frontends/menus/veh_interact.h"
#include "legacy_frontends/menus/veh_interact_internal.h"

#include <algorithm>
#include <climits>
#include <functional>
#include <map>
#include <numeric>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/character/pimpl.h"
#include "domains/items/fault.h"
#include "domains/items/flag.h"
#include "item.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/itype.h"
#include "domains/map/map.h"
#include "domains/map/point.h"
#include "domains/npc/npc.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/vehicles/veh_utils.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vpart_range.h"
#include "game.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/menus/legacy_prompt_ports.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "sim/prompts/vehicle_map_prompt_port.h"

namespace
{
const ammotype ammo_battery( "battery" );

void print_engine_details( const vehicle_part &pt, const catacurses::window &w, int y )
{
    right_print(
        w, y, 1, item::find_type( pt.ammo_current() )->color,
        string_format(
            "%s     <color_light_gray>%s</color>",
            !pt.fuel_current().is_null() ? item::nname( pt.fuel_current() ) : "",
            //~ translation should not exceed 3 console cells
            right_justify( pt.enabled ? _( "Yes" ) : _( "No" ), 3 ) ) );
}

} // namespace

namespace ccb::legacy_frontends::menus::veh_interact_detail
{

void print_tank_details( const vehicle_part &pt, const catacurses::window &w, int y )
{
    if( pt.ammo_current().is_null() ) {
        if( pt.is_leaking() ) {
            right_print( w, y, 0, c_light_gray, str_cat( leak_marker, "      ", leak_marker ) );
        }
        return;
    }
    std::string specials;
    const item &it = ccb::domains::items::legacy_front( pt.base );
    if( it.has_own_flag( flag_FROZEN ) ) {
        specials += _( " (frozen)" );
    } else if( ccb::domains::items::rotten( it ) ) {
        specials += _( " (rotten)" );
    }
    const itype *pt_ammo_cur = item::find_type( pt.ammo_current() );
    int offset = pt.is_leaking() ? 0 : 1;
    std::string fmtstring = pt.is_leaking()
                            ? str_cat( "%s %s ", leak_marker, "%s", leak_marker )
                            : "%s %s  %s";
    right_print( w, y, offset, pt_ammo_cur->color,
                 string_format( fmtstring, specials, pt_ammo_cur->nname( 1 ),
                                pt_ammo_cur->item_measure_prefix( pt.ammo_remaining() ) ) );
}

} // namespace ccb::legacy_frontends::menus::veh_interact_detail

namespace
{

void print_battery_details( const vehicle_part &pt, const catacurses::window &w, int y )
{
    int pct = ( static_cast<double>( pt.ammo_remaining() ) /
                pt.ammo_capacity( ammo_battery ) ) * 100;
    int offset = pt.is_leaking() ? 0 : 1;
    std::string fmtstring = pt.is_leaking()
                            ? str_cat( "%i   ", leak_marker, "%3i%%", leak_marker )
                            : "%i    %3i%%";
    right_print( w, y, offset, item::find_type( pt.ammo_current() )->color,
                 string_format( fmtstring, pt.ammo_capacity( ammo_battery ), pct ) );
}

void print_ammo_details( const vehicle_part &pt, const catacurses::window &w, int y )
{
    if( !pt.ammo_remaining() ) {
        return;
    }
    int offset = pt.is_leaking() ? 0 : 1;
    std::string fmtstring = pt.is_leaking()
                            ? str_cat( "%s  ", leak_marker, "%5i", leak_marker )
                            : "%s   %5i";
    right_print( w, y, offset, item::find_type( pt.ammo_current() )->color,
                 string_format( fmtstring, item::nname( pt.ammo_current() ), pt.ammo_remaining() ) );
}

void print_multimag_details( vehicle *veh, const vehicle_part &pt,
                             const catacurses::window &w, int y )
{
    const turret_data td = ccb::domains::vehicles::interaction::turret_query(
                               *( veh ), const_cast<vehicle_part &>( pt ) );
    const std::vector<multimag_display_pocket> dps = td.multimag_display_state();
    int row = y + 1;
    for( const multimag_display_pocket &dp : dps ) {
        std::string ammo_text = "-";
        nc_color ammo_clr = c_light_gray;
        if( !dp.ammo_itype.is_null() ) {
            const itype *ad = item::find_type( dp.ammo_itype );
            ammo_text = ad ? ad->nname( std::max( dp.effective_qty, 1 ) ) : dp.pocket_id;
            ammo_clr = ad ? ad->color : c_light_gray;
        }
        const nc_color row_clr = ( dp.effective_qty < dp.per_use_qty ) ? c_red : c_light_gray;
        const std::string source_tag = dp.vehicle_bound ? colorize( "[v] ", c_cyan ) : "    ";
        trim_and_print( w, point( 8, row ), getmaxx( w ) - 14, row_clr, "%s", dp.pocket_id );
        right_print( w, row, 1, ammo_clr,
                     string_format( "%s%s   %5i", source_tag, colorize( ammo_text, ammo_clr ),
                                    dp.effective_qty ) );
        row++;
    }
}

void print_seat_details( const vehicle_part &pt, const catacurses::window &w, int y )
{
    const npc *who = pt.crew( g != nullptr ? &g->runtime() : nullptr );
    if( who ) {
        right_print( w, y, 1, pt.passenger_id == who->getID() ? c_green : c_light_gray,
                     who->get_name() );
    }
}

void print_battery_header( units::power epower, const catacurses::window &w, int y )
{
    std::string batt;
    if( epower < 10_kW || epower > 10_kW ) {
        batt = string_format( _( "Batteries: %s%+4d W</color>" ),
                              ccb::legacy_frontends::menus::veh_interact_detail::health_color( epower >= 0_W ),
                              units::to_watt( epower ) );
    } else {
        batt = string_format( _( "Batteries: %s%+4.1f kW</color>" ),
                              ccb::legacy_frontends::menus::veh_interact_detail::health_color( epower >= 0_W ),
                              units::to_watt( epower ) / 1000.0 );
    }
    trim_and_print( w, point( 1, y ), getmaxx( w ) - 2, c_light_gray, batt );
    right_print( w, y, 1, c_light_gray, _( "Capacity  Status" ) );
}

void print_reactor_header( vehicle *veh, const catacurses::window &w, int y )
{
    units::power reactor_epower = ccb::domains::vehicles::power_grid::max_reactor_epower( *( veh ) );
    std::string reactor;
    if( reactor_epower == 0_W ) {
        reactor = _( "Reactors" );
    } else if( reactor_epower < 10_kW ) {
        reactor = string_format( _( "Reactors: Up to %s%+4d W</color>" ),
                                 ccb::legacy_frontends::menus::veh_interact_detail::health_color( reactor_epower > 0_W ),
                                 units::to_watt( reactor_epower ) );
    } else {
        reactor = string_format( _( "Reactors: Up to %s%+4.1f kW</color>" ),
                                 ccb::legacy_frontends::menus::veh_interact_detail::health_color( reactor_epower > 0_W ),
                                 units::to_watt( reactor_epower ) / 1000.0 );
    }
    trim_and_print( w, point( 1, y ), getmaxx( w ) - 2, c_light_gray, reactor );
    right_print( w, y, 1, c_light_gray, _( "Contents     Qty" ) );
}

void init_overview_headers(
    std::map<std::string, std::function<void( const catacurses::window &, int )>> &headers,
    vehicle *veh, map &here )
{
    units::power epower = veh->net_battery_charge_rate( here, true );
    headers["1_ENGINE"] = [veh, &here]( const catacurses::window & w, int y ) {
        trim_and_print( w, point( 1, y ), getmaxx( w ) - 2, c_light_gray,
                        string_format( _( "Power: %sShaft %4d kW</color> %sWheels %4d kW</color>" ),
                                       ccb::legacy_frontends::menus::veh_interact_detail::health_color( true ),
                                       units::to_kilowatt( ccb::domains::vehicles::kinematics::total_power( *( veh ), here ) ),
                                       ccb::legacy_frontends::menus::veh_interact_detail::health_color( false ),
                                       units::to_kilowatt( veh->wheel_power( here ) ) ) );
        right_print( w, y, 1, c_light_gray, _( "Fuel     Use" ) );
    };
    headers["2_TANK"] = []( const catacurses::window & w, int y ) {
        trim_and_print( w, point( 1, y ), getmaxx( w ) - 2, c_light_gray, _( "Tanks" ) );
        right_print( w, y, 1, c_light_gray, _( "Contents     Qty" ) );
    };
    headers["3_BATTERY"] = [epower]( const catacurses::window & w, int y ) {
        print_battery_header( epower, w, y );
    };
    headers["4_REACTOR"] = [veh]( const catacurses::window & w, int y ) {
        print_reactor_header( veh, w, y );
    };
    headers["5_TURRET"] = []( const catacurses::window & w, int y ) {
        trim_and_print( w, point( 1, y ), getmaxx( w ) - 2, c_light_gray, _( "Turrets" ) );
        right_print( w, y, 1, c_light_gray, _( "Ammo     Qty" ) );
    };
    headers["6_SEAT"] = []( const catacurses::window & w, int y ) {
        trim_and_print( w, point( 1, y ), getmaxx( w ) - 2, c_light_gray, _( "Seats" ) );
        right_print( w, y, 1, c_light_gray, _( "Who" ) );
    };
    headers["7_WHEELS"] = []( const catacurses::window & w, int y ) {
        trim_and_print( w, point( 1, y ), getmaxx( w ) - 2, c_light_gray, _( "Wheels" ) );
    };
}

std::optional<input_event> veh_keybind( const std::optional<std::string> &hotkey )
{
    if( !hotkey.has_value() || hotkey->empty() ) {
        return std::nullopt;
    }
    const std::vector<input_event> hk = input_context( "VEHICLE" )
                                        .keys_bound_to( *hotkey, /* maximum_modifier_count = */ 1 );
    if( !hk.empty() ) {
        return hk.front();
    }
    return input_event();
}

class veh_menu_cb : public uilist_callback
{
    public:
        explicit veh_menu_cb( const std::vector<tripoint> &pts ) : points( pts ) {
            last = INT_MIN;
            avatar &player_character = get_avatar();
            last_view = player_character.mind().view_offset;
            terrain_draw_cb = make_shared_fast<game::draw_callback_t>( [this, &player_character]() {
                if( draw_trail && last >= 0 && static_cast<size_t>( last ) < points.size() ) {
                    g->draw_trail_to_square( player_character.mind().view_offset, true );
                }
            } );
            g->add_draw_callback( terrain_draw_cb );
        }

        ~veh_menu_cb() override {
            get_avatar().mind().view_offset = last_view;
        }

        std::function<void()> on_select;
        bool draw_trail = false;
    private:
        const std::vector<tripoint> &points;
        int last;
        tripoint_rel_ms last_view;
        shared_ptr_fast<game::draw_callback_t> terrain_draw_cb;

        void select( uilist *menu ) override {
            if( last == menu->selected ) {
                return;
            }
            last = menu->selected;
            avatar &player_character = get_avatar();
            if( menu->selected < 0 || menu->selected >= static_cast<int>( points.size() ) ) {
                player_character.mind().view_offset = tripoint_rel_ms::zero;
            } else {
                const tripoint &center = points[menu->selected];
                player_character.mind().view_offset = tripoint_rel_ms( center - player_character.pos_bub().raw() );
                player_character.mind().view_offset.z() = 0;
            }
            g->invalidate_main_ui_adaptor();
            if( on_select ) {
                on_select();
                map &here = get_map();
                here.invalidate_map_cache( here.get_abs_sub().z() );
            }
        }
};

nc_color prompt_color_to_nc( const ccb::sim::prompts::ColorAttrView &c )
{
    nc_color col = nc_color::from_color_pair_index( c.color_pair_index );
    if( c.is_bold ) {
        col = col.bold();
    }
    if( c.is_blink ) {
        col = col.blink();
    }
    return col;
}
} // namespace

void veh_interact::add_overview_engine( vehicle_part &pt, bool selectable,
        const input_event &hotkey )
{
    auto msg_cb = [this]( const vehicle_part & part ) {
        msg = std::string();
        for( const auto &e : part.faults() ) {
            msg = msg.value() + string_format( "%s\n  %s\n\n", colorize( e->name(), c_red ),
                                               colorize( e->description(), c_light_gray ) );
        }
    };
    overview_opts.emplace_back( "1_ENGINE", &pt, selectable, hotkey, print_engine_details, msg_cb );
}

void veh_interact::add_overview_battery( vehicle_part &pt, bool selectable,
        const input_event &hotkey )
{
    overview_opts.emplace_back( "3_BATTERY", &pt, selectable, hotkey, print_battery_details );
}

void veh_interact::add_overview_turret_or_reactor( vehicle_part &pt, bool selectable,
        const input_event &hotkey )
{
    if( pt.is_reactor() ) {
        overview_opts.emplace_back( "4_REACTOR", &pt, selectable, hotkey, print_ammo_details );
    }
    if( !pt.is_turret() ) {
        return;
    }
    if( ccb::domains::items::uses_firing_requirements( pt.get_base() ) ) {
        auto multimag_details = [veh = this->veh]( const vehicle_part & p,
        const catacurses::window & w, int y ) {
            print_multimag_details( veh, p, w, y );
        };
        auto multimag_extra_rows = [veh = this->veh]( const vehicle_part & p ) {
            const turret_data td = ccb::domains::vehicles::interaction::turret_query(
                                       *( veh ), const_cast<vehicle_part &>( p ) );
            return static_cast<int>( td.multimag_display_state().size() );
        };
        overview_opts.emplace_back( "5_TURRET", &pt, selectable, hotkey, multimag_details );
        overview_opts.back().extra_rows = multimag_extra_rows;
    } else {
        overview_opts.emplace_back( "5_TURRET", &pt, selectable, hotkey, print_ammo_details );
    }
}

void veh_interact::calc_overview( map &here )
{
    const hotkey_queue &hotkeys = hotkey_queue::alphabets();
    const auto next_hotkey = [&]( input_event & evt ) {
        input_event prev = evt;
        evt = main_context.next_unassigned_hotkey( hotkeys, evt );
        return prev;
    };
    const auto is_selectable = [&]( const vehicle_part & pt ) {
        return overview_action && overview_enable && overview_enable( here, pt );
    };

    overview_opts.clear();
    overview_headers.clear();
    init_overview_headers( overview_headers, veh, here );

    input_event hotkey = main_context.first_unassigned_hotkey( hotkeys );
    for( const vpart_reference &vpr : veh->get_all_parts() ) {
        vehicle_part &pt = vpr.part();
        if( !pt.is_available() ) {
            continue;
        }
        const bool sel = is_selectable( pt );
        const auto pick_hk = [&]() {
            return sel ? next_hotkey( hotkey ) : input_event();
        };
        if( pt.is_engine() ) {
            add_overview_engine( pt, sel, pick_hk() );
        }
        if( pt.is_tank() || ( pt.is_fuel_store() &&
                              !( pt.is_turret() || pt.is_battery() || pt.is_reactor() ) ) ) {
            add_overview_fuel_store( pt, sel, pick_hk() );
        }
        if( pt.is_battery() ) {
            add_overview_battery( pt, sel, pick_hk() );
        }
        if( pt.is_reactor() || pt.is_turret() ) {
            add_overview_turret_or_reactor( pt, sel, pick_hk() );
        }
        if( pt.is_seat() ) {
            overview_opts.emplace_back( "6_SEAT", &pt, sel, pick_hk(), print_seat_details );
        }
        if( pt.is_wheel() ) {
            auto dummy_lambda = []( const vehicle_part &, const catacurses::window &, int ) {};
            overview_opts.emplace_back( "7_WHEELS", &pt, sel, pick_hk(), dummy_lambda );
        }
    }

    auto compare = []( veh_interact::part_option & s1, veh_interact::part_option & s2 ) {
        // NOLINTNEXTLINE cata-use-localized-sorting
        return s1.key < s2.key;
    };
    std::sort( overview_opts.begin(), overview_opts.end(), compare );
}

void veh_interact::display_overview( const map &here )
{
    werase( w_list );
    std::string last;
    int y = 0;
    if( overview_offset ) {
        trim_and_print( w_list, point( 1, y ), getmaxx( w_list ) - 1,
                        c_yellow, _( "'{' to scroll up" ) );
        y++;
    }
    for( int idx = overview_offset; idx != static_cast<int>( overview_opts.size() ); ++idx ) {
        const vehicle_part &pt = *overview_opts[idx].part;
        if( last != overview_opts[idx].key ) {
            y += last.empty() ? 0 : 1;
            overview_headers[overview_opts[idx].key]( w_list, y );
            y += 2;
            last = overview_opts[idx].key;
        }
        bool highlighted = false;
        if( overview_pos < 0 && overview_enable && !overview_action ) {
            highlighted = overview_enable( here, pt );
        } else if( overview_pos == idx ) {
            highlighted = true;
        }
        nc_color col = overview_opts[idx].selectable ? c_white : c_dark_gray;
        trim_and_print( w_list, point( 1, y ), getmaxx( w_list ) - 1,
                        highlighted ? hilite( col ) : col,
                        "<color_dark_gray>%s </color>%s",
                        right_justify( overview_opts[idx].hotkey.short_description(), 2 ), pt.name() );
        overview_opts[idx].details( pt, w_list, y );
        const int rows_used = 1 + ( overview_opts[idx].extra_rows
                                    ? overview_opts[idx].extra_rows( pt ) : 0 );
        y += rows_used;
        if( y < ( getmaxy( w_list ) - 1 ) ) {
            overview_limit = overview_offset;
        } else {
            overview_limit = idx;
            trim_and_print( w_list, point( 1, y ), getmaxx( w_list ) - 1,
                            c_yellow, _( "'}' to scroll down" ) );
            break;
        }
    }
    wnoutrefresh( w_list );
}

void veh_interact::overview( map &here, const overview_enable_t &enable,
                             const overview_action_t &action )
{
    restore_on_out_of_scope prev_overview_enable( overview_enable );
    restore_on_out_of_scope prev_overview_action( overview_action );
    overview_enable = enable;
    overview_action = action;

    restore_on_out_of_scope prev_overview_pos( overview_pos );
    shared_ptr_fast<ui_adaptor> current_ui = create_or_get_ui_adaptor( here );

    while( true ) {
        calc_overview( here );

        if( overview_pos < 0 || static_cast<size_t>( overview_pos ) >= overview_opts.size() ) {
            overview_pos = -1;
            do {
                if( ++overview_pos >= static_cast<int>( overview_opts.size() ) ) {
                    overview_pos = -1;
                    break;
                }
            } while( !overview_opts[overview_pos].selectable );
        }
        const bool has_any_selectable_part = std::any_of( overview_opts.begin(), overview_opts.end(),
        []( const part_option & e ) {
            return e.selectable;
        } );
        if( !has_any_selectable_part ) {
            return;
        }

        if( overview_pos >= 0 && static_cast<size_t>( overview_pos ) < overview_opts.size() ) {
            cursor_level = overview_opts[overview_pos].part->mount_level;
            move_cursor( here, ( overview_opts[overview_pos].part->mount.raw() + cursor_vp_mount ).rotate( 3 ) );
        }
        if( overview_pos >= 0 && static_cast<size_t>( overview_pos ) < overview_opts.size() &&
            overview_opts[overview_pos].message ) {
            overview_opts[overview_pos].message( *overview_opts[overview_pos].part );
        } else {
            msg.reset();
        }

        ui_manager::redraw();

        const std::string input = main_context.handle_input();
        msg.reset();
        if( input == "CONFIRM" && overview_opts[overview_pos].selectable && overview_action ) {
            overview_action( here, *overview_opts[overview_pos].part );
            break;
        } else if( input == "QUIT" ) {
            break;
        } else if( input == "UP" ) {
            do {
                move_overview_line( -1 );
                if( --overview_pos < 0 ) {
                    overview_pos = overview_opts.size() - 1;
                }
            } while( !overview_opts[overview_pos].selectable );
        } else if( input == "DOWN" ) {
            do {
                move_overview_line( 1 );
                if( ++overview_pos >= static_cast<int>( overview_opts.size() ) ) {
                    overview_pos = 0;
                }
            } while( !overview_opts[overview_pos].selectable );
        } else if( input == "ANY_INPUT" ) {
            const input_event hotkey = main_context.get_raw_input();
            if( hotkey != input_event() && overview_action ) {
                auto iter = std::find_if( overview_opts.begin(), overview_opts.end(),
                [&hotkey]( const part_option & e ) {
                    return e.hotkey == hotkey;
                } );
                if( iter != overview_opts.end() ) {
                    overview_action( here, *iter->part );
                    break;
                }
            }
        }
    }
}

void veh_interact::move_overview_line( int amount )
{
    overview_offset += amount;
    overview_offset = std::max( 0, overview_offset );
    overview_offset = std::min( overview_limit, overview_offset );
}

vehicle_part *veh_interact::get_most_damaged_part() const
{
    auto part_damage_comparison = []( const vpart_reference & a, const vpart_reference & b ) {
        return !b.part().removed && b.part().base.damage() > a.part().base.damage();
    };
    const vehicle_part_range vpr = veh->get_all_parts();
    auto high_damage_iterator = std::max_element( vpr.begin(), vpr.end(), part_damage_comparison );
    if( high_damage_iterator == vpr.end() || high_damage_iterator->part().removed ) {
        return nullptr;
    }
    return &( *high_damage_iterator ).part();
}

vehicle_part *veh_interact::get_most_repairable_part() const
{
    if( !cached_most_repairable ) {
        cached_most_repairable = veh_utils::most_repairable_part( *veh, get_player_character() );
    }
    return *cached_most_repairable;
}

void veh_interact::count_durability()
{
    const vehicle_part_range vpr = veh->get_all_parts();
    int qty = std::accumulate( vpr.begin(), vpr.end(), 0,
    []( int lhs, const vpart_reference & rhs ) {
        return lhs + std::max( rhs.part().base.damage(), rhs.part().base.degradation() );
    } );
    int total = std::accumulate( vpr.begin(), vpr.end(), 0,
    []( int lhs, const vpart_reference & rhs ) {
        return lhs + rhs.part().base.max_damage();
    } );
    int pct = total ? 100 * qty / total : 0;

    if( pct < 5 ) {
        total_durability_text = _( "like new" );
        total_durability_color = c_light_green;
    } else if( pct < 33 ) {
        total_durability_text = pgettext( "adjective", "dented" );
        total_durability_color = c_yellow;
    } else if( pct < 66 ) {
        total_durability_text = _( "battered" );
        total_durability_color = c_magenta;
    } else if( pct < 100 ) {
        total_durability_text = _( "wrecked" );
        total_durability_color = c_red;
    } else {
        total_durability_text = _( "destroyed" );
        total_durability_color = c_dark_gray;
    }
}

namespace ccb::legacy_frontends::menus
{
ccb::sim::prompts::VehMenuPromptResult run_veh_menu_uilist(
    const ccb::sim::prompts::VehMenuPromptSpec &spec )
{
    ccb::sim::prompts::VehMenuPromptResult result;
    if( spec.entries.empty() ) {
        return result;
    }

    uilist menu;
    menu.input_category = "VEHICLE";
    menu.title = spec.title;
    menu.hilight_disabled = true;

    std::vector<tripoint> locations;
    locations.reserve( spec.entries.size() );
    bool all_have_locations = true;

    for( size_t i = 0; i < spec.entries.size(); ++i ) {
        const ccb::sim::prompts::VehMenuEntrySpec &it = spec.entries[i];
        if( it.hotkey_action.has_value() ) {
            menu.additional_actions.emplace_back( it.hotkey_action.value(), translation() );
        }
        uilist_entry entry( it.text, std::nullopt );
        if( it.hotkey_action.has_value() ) {
            entry = uilist_entry( it.text, veh_keybind( it.hotkey_action ) );
        } else if( it.hotkey_char.has_value() ) {
            entry = uilist_entry( it.text, it.hotkey_char.value() );
        }
        entry.retval = static_cast<int>( i );
        entry.desc = it.desc;
        entry.enabled = it.enabled;
        entry.text_color = prompt_color_to_nc( it.text_color );
        if( it.symbol != 0 ) {
            entry.extratxt.color = prompt_color_to_nc( it.symbol_color );
            entry.extratxt.sym = it.symbol;
        }
        if( !entry.desc.empty() ) {
            menu.desc_enabled = true;
        }
        menu.entries.push_back( std::move( entry ) );
        if( it.location.has_value() ) {
            locations.emplace_back( it.location->x, it.location->y, it.location->z );
        } else {
            all_have_locations = false;
        }
    }

    veh_menu_cb cb( locations );
    if( spec.on_highlight_index ) {
        cb.on_select = [&spec, &menu]() {
            if( menu.selected >= 0 &&
                static_cast<size_t>( menu.selected ) < spec.entries.size() ) {
                spec.on_highlight_index( menu.selected );
            }
        };
    }
    if( all_have_locations && locations.size() == spec.entries.size() ) {
        menu.callback = &cb;
        menu.desired_bounds = { 4.0, -1.0, -1.0, -1.0 };
    } else {
        menu.callback = nullptr;
    }

    if( spec.last_selected.has_value() ) {
        menu.selected = std::min( static_cast<int>( spec.entries.size() ), *spec.last_selected );
    } else {
        for( menu.selected = 0; menu.selected < static_cast<int>( spec.entries.size() );
             ++menu.selected ) {
            if( spec.entries[static_cast<size_t>( menu.selected )].selected ) {
                break;
            }
        }
    }

    menu.query();
    result.selected_index = menu.ret;
    result.highlighted_index = menu.selected;
    return result;
}
} // namespace ccb::legacy_frontends::menus
