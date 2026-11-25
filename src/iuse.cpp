#include "radio_car_control.h"
#include "talker.h"
#include "dialogue.h"
#include "iuse.h"
#include "vehicle_heating.h"

#include "item_activation.h"
#include "remote_vehicle_activity.h"
#include "tool_activity_target.h"

#include <clone_ptr.h>
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <list>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "action.h"
#include "activity_actor_definitions.h"
#include "avatar.h"
#include "avatar_action.h"
#include "bionics.h"
#include "bodypart.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "character.h"
#include "chopping_activity.h"
#include "character_action_guard.h"
#include "character_id.h"
#include "character_martial_arts.h"
#include "city.h"
#include "color.h"
#include "construction.h"
#include "coordinates.h"
#include "core/ui_prompt_hook.h"
#include "crafting.h"
#include "mp_client_conn.h"
#include "mp_inventory_activity.h"
#include "crafting_enums.h"
#include "creature.h"
#include "creature_tracker.h"
#include "cuboid_rectangle.h"
#include "cursesdef.h"
#include "damage.h"
#include "debug.h"
#include "effect.h" // for weed_msg
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "explosion.h"
#include "field.h"
#include "field_type.h"
#include "flag.h"
#include "flat_set.h" // IWYU pragma: keep
#include "flexbuffer_json.h"
#include "game.h"
#include "hacksaw_activity.h"
#include "vehicle_tool_use.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "handle_liquid.h"
#include "iexamine.h"
#include "input_context.h"
#include "input_enums.h"
#include "input_popup.h"
#include "inventory.h"
#include "inventory_ui.h"
#include "item.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_transformation.h"
#include "iteminfo_query.h"
#include "itype.h"
#include "json.h"
#include "json_loader.h"
#include "line.h"
#include "lua_platform_runtime.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "martialarts.h"
#include "memory_fast.h"
#include "messages.h"
#include "mongroup.h"
#include "monster.h"
#include "mtype.h"
#include "music.h"
#include "mutation.h"
#include "npc.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overmap.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "player_activity.h"
#include "pocket_type.h"
#include "point.h"
#include "popup.h" // For play_game
#include "proficiency.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "ret_val.h"
#include "rng.h"
#include "safe_reference.h"
#include "sounds.h"
#include "speech.h"
#include "stomach.h"
#include "string_formatter.h"
#include "teleport.h"
#include "temp_crafting_inventory.h"
#include "text_snippets.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "try_parse_integer.h"
#include "type_id.h"
#include "ui_manager.h"
#include "uilist.h"
#include "units.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "veh_interact.h"
#include "vehicle.h"
#include "vehicle_control.h"
#include "viewer.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "weather.h"
#include "weather_gen.h"
#include "weather_type.h"

static const flag_id json_flag_NO_MANUAL_ACTIVATION( "NO_MANUAL_ACTIVATION" );
static const ter_str_id ter_t_grave_new( "t_grave_new" );

class exosuit_interact
{
    public:
        static int run( item *it ) {
            exosuit_interact menu( it );
            menu.interact_loop();
            return menu.moves;
        }

    private:
        explicit exosuit_interact( item *it ) : suit( it ), ctxt( "", keyboard_mode::keycode ) {
            ctxt.register_navigate_ui_list();
            ctxt.register_leftright();
            ctxt.register_action( "SCROLL_INFOBOX_UP" );
            ctxt.register_action( "SCROLL_INFOBOX_DOWN" );
            ctxt.register_action( "CONFIRM" );
            ctxt.register_action( "QUIT" );
            // mouse selection
            ctxt.register_action( "SELECT" );
            ctxt.register_action( "SEC_SELECT" );
            ctxt.register_action( "MOUSE_MOVE" );
            ctxt.register_action( "SCROLL_UP" );
            ctxt.register_action( "SCROLL_DOWN" );
            pocket_count = it->get_container_pockets().size();
            height = std::max( pocket_count, height_default ) + 2;
            width_menu = 30;
            for( const item_pocket *pkt : it->get_container_pockets() ) {
                int tmp = utf8_width( get_pocket_name( pkt ) );
                if( tmp > width_menu ) {
                    width_menu = tmp;
                }
            }
            width_menu = std::min( width_menu, 50 );
            width_info = 80 - width_menu;
            moves = 0;
        }
        ~exosuit_interact() = default;

        item *suit;
        weak_ptr_fast<ui_adaptor> ui;
        input_context ctxt;
        catacurses::window w_border;
        catacurses::window w_info;
        catacurses::window w_menu;
        std::map<int, inclusive_rectangle<point>> pkt_map;
        int moves = 0;
        int pocket_count = 0;
        int cur_pocket = 0;
        int scroll_pos = 0;
        int height = 0;
        const int height_default = 20;
        int width_info = 30;
        int width_menu = 30;
        int sel_frame = 0;

        static std::string get_pocket_name( const item_pocket *pkt ) {
            if( !pkt->get_pocket_data()->pocket_name.empty() ) {
                return pkt->get_pocket_data()->pocket_name.translated();
            }
            const pocket_data::FlagsSetType &flags = pkt->get_pocket_data()->get_flag_restrictions();
            return enumerate_as_string( flags, []( const flag_id & fid ) {
                if( fid->name().empty() ) {
                    return fid.str();
                }
                return fid->name();
            } );
        }

        void init_windows() {
            const point topleft( TERMX / 2 - ( width_info + width_menu + 3 ) / 2, TERMY / 2 - height / 2 );
            //NOLINTNEXTLINE(cata-use-named-point-constants)
            w_menu = catacurses::newwin( height - 2, width_menu, topleft + point( 1, 1 ) );
            w_info = catacurses::newwin( height - 2, width_info, topleft + point( 2 + width_menu, 1 ) );
            w_border = catacurses::newwin( height, width_info + width_menu + 3, topleft );
        }

        void draw_menu() {
            pkt_map.clear();
            // info box
            pkt_map.emplace( -1, inclusive_rectangle<point>( point( 2 + width_menu, 1 ),
                    point( 2 + width_menu + width_info, height - 2 ) ) );
            werase( w_menu );
            int row = 0;
            for( const item_pocket *pkt : suit->get_container_pockets() ) {
                nc_color colr = row == cur_pocket ? h_white : c_white;
                std::string txt = get_pocket_name( pkt );
                int remaining = width_menu - utf8_width( txt, true );
                if( remaining > 0 ) {
                    txt.append( remaining, ' ' );
                }
                trim_and_print( w_menu, point( 0, row ), width_menu, colr, txt );
                pkt_map.emplace( row, inclusive_rectangle<point>( point( 0, row ), point( width_menu, row ) ) );
                row++;
            }
            wnoutrefresh( w_menu );
        }

        void draw_iteminfo() {
            std::vector<iteminfo> dummy;
            std::vector<iteminfo> suitinfo;
            item_pocket *pkt = suit->get_container_pockets()[cur_pocket];
            pkt->general_info( suitinfo, cur_pocket, true );
            pkt->contents_info( suitinfo, cur_pocket, true );
            item_info_data data( suit->tname(), suit->type_name(), suitinfo, dummy, scroll_pos );
            data.without_getch = true;
            data.without_border = true;
            data.scrollbar_left = false;
            data.use_full_win = true;
            data.padding = 0;
            draw_item_info( w_info, data );
        }

        shared_ptr_fast<ui_adaptor> create_or_get_ui_adaptor() {
            shared_ptr_fast<ui_adaptor> current_ui = ui.lock();
            if( !current_ui ) {
                ui = current_ui = make_shared_fast<ui_adaptor>();
                current_ui->on_screen_resize( [this]( ui_adaptor & cui ) {
                    init_windows();
                    cui.position_from_window( w_border );
                } );
                current_ui->mark_resize();
                current_ui->on_redraw( [this]( const ui_adaptor & ) {
                    draw_border( w_border, c_white, suit->tname(), c_light_green );
                    wattron( w_border, c_white );
                    mvwvline( w_border, point( width_menu + 1, 1 ), LINE_XOXO, height - 2 );
                    mvwaddch( w_border, point( width_menu + 1, height - 1 ), LINE_XXOX );
                    wattroff( w_border, c_white );
                    wnoutrefresh( w_border );
                    draw_menu();
                    draw_iteminfo();
                } );
            }
            return current_ui;
        }

        void interact_loop() {
            bool done = false;
            shared_ptr_fast<ui_adaptor> current_ui = create_or_get_ui_adaptor();
            while( !done ) {
                ui_manager::redraw();
                std::string action = ctxt.handle_input();
                if( action == "MOUSE_MOVE" || action == "SELECT" ) {
                    std::optional<point> coord = ctxt.get_coordinates_text( w_border );
                    if( !!coord ) {
                        int tmp_frame = 0;
                        run_for_point_in<int, point>( pkt_map, *coord,
                        [&tmp_frame]( const std::pair<int, inclusive_rectangle<point>> &p ) {
                            if( p.first == -1 ) {
                                tmp_frame = 1;
                            }
                        } );
                        sel_frame = tmp_frame;
                    }
                    coord = ctxt.get_coordinates_text( w_menu );
                    if( !!coord ) {
                        int tmp_pocket = cur_pocket;
                        run_for_point_in<int, point>( pkt_map, *coord,
                        [&tmp_pocket, &action]( const std::pair<int, inclusive_rectangle<point>> &p ) {
                            if( p.first >= 0 ) {
                                tmp_pocket = p.first;
                                if( action == "SELECT" ) {
                                    action = "CONFIRM";
                                }
                            }
                        } );
                        cur_pocket = tmp_pocket;
                    }
                } else if( action == "SCROLL_UP" || action == "SCROLL_DOWN" ) {
                    if( sel_frame == 0 ) {
                        action = action == "SCROLL_UP" ? "UP" : "DOWN";
                    } else {
                        action = action == "SCROLL_UP" ? "SCROLL_INFOBOX_UP" : "SCROLL_INFOBOX_DOWN";
                    }
                }
                if( action == "QUIT" || action == "SEC_SELECT" ) {
                    scroll_pos = 0;
                    done = true;
                } else if( action == "CONFIRM" ) {
                    scroll_pos = 0;
                    int nmoves = insert_replace_activate_mod(
                                     suit->get_container_pockets()[cur_pocket], suit );
                    moves = moves > nmoves ? moves : nmoves;
                    if( !get_player_character().activity.is_null() ) {
                        done = true;
                    }
                } else if( navigate_ui_list( action, cur_pocket, 5, pocket_count, true ) ) {
                    scroll_pos = 0;
                    sel_frame = 0;
                } else if( action == "SCROLL_INFOBOX_UP" ) {
                    scroll_pos--;
                    sel_frame = 1;
                } else if( action == "SCROLL_INFOBOX_DOWN" ) {
                    scroll_pos++;
                    sel_frame = 1;
                }
            }
        }

        int insert_replace_activate_mod( item_pocket *pkt, item *it ) {
            Character &c = get_player_character();
            map &here = get_map();
            const pocket_data::FlagsSetType &flags = pkt->get_pocket_data()->get_flag_restrictions();
            if( flags.empty() ) {
                //~ Modular exoskeletons require pocket restrictions to insert modules. %s = pocket name.
                const std::string msg = string_format( _( "%s doesn't define any restrictions for modules!" ),
                                                       get_pocket_name( pkt ) );
                if( !ccb::core::try_headless_notify_popup( "iuse::exosuit_no_restrictions", msg ) ) {
                    popup( msg );
                } else {
                    add_msg( m_info, msg );
                }
                return 0;
            }

            // If pocket already contains a module, ask to unload or replace
            const bool not_empty = !pkt->empty();
            if( not_empty ) {
                item *mod_it = pkt->all_items_top().front();
                std::string mod_name = mod_it->tname();
                //~ Prompt the player to handle the module inside the modular exoskeleton
                const std::string menu_title = _( "What to do with the existing module?" );
                const bool can_activate = ( mod_it->has_relic_activation() && mod_it->can_use_relic( c ) ) ||
                                          mod_it->type->has_use();
                const bool can_reload_mod = mod_it->is_reloadable() && c.can_reload( *mod_it );
                const bool can_unload_mod = !mod_it->is_container_empty();
                const std::string opt0 = string_format( _( "Unload everything from this %s" ),
                                                        get_pocket_name( pkt ) );
                const std::string opt1 = string_format( _( "Replace the %s" ), mod_name );
                const std::string opt2 = string_format(
                                             mod_it->active ? _( "Deactivate the %s" ) : _( "Activate the %s" ), mod_name );
                const std::string opt3 = string_format( _( "Reload the %s" ), mod_name );
                const std::string opt4 = string_format( _( "Unload the %s" ), mod_name );
                int ret = UILIST_CANCEL;
                if( ccb::core::has_active_ui_prompt_hook() ) {
                    const std::vector<ccb::core::ui_prompt_option> options = {
                        { 0, "unload_all", opt0, true },
                        { 1, "replace", opt1, true },
                        { 2, "toggle_activate", opt2, can_activate },
                        { 3, "reload", opt3, can_reload_mod },
                        { 4, "unload_mod", opt4, can_unload_mod },
                    };
                    if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                            "iuse::exosuit_existing_mod", menu_title, options, true ) ) {
                        if( *chosen >= 0 && *chosen < static_cast<int>( options.size() ) &&
                            options[*chosen].enabled ) {
                            ret = *chosen;
                        }
                    }
                } else {
                    uilist amenu;
                    amenu.text = menu_title;
                    amenu.addentry( -1, true, MENU_AUTOASSIGN, opt0 );
                    amenu.addentry( -1, true, MENU_AUTOASSIGN, opt1 );
                    amenu.addentry( -1, can_activate, MENU_AUTOASSIGN, opt2 );
                    amenu.addentry( -1, can_reload_mod, MENU_AUTOASSIGN, opt3 );
                    amenu.addentry( -1, can_unload_mod, MENU_AUTOASSIGN, opt4 );
                    amenu.query();
                    ret = amenu.ret;
                }
                item_location loc_it;
                item_location held = c.get_wielded_item();
                if( !!held && held->has_item( *mod_it ) ) {
                    loc_it = item_location( held, mod_it );
                } else {
                    for( const item_location &loc : c.top_items_loc() ) {
                        if( loc->has_item( *mod_it ) ) {
                            loc_it = item_location( loc, mod_it );
                            break;
                        }
                    }
                }
                if( ret < 0 || ret > 4 ) {
                    return 0;
                } else if( ret == 0 ) {
                    // Unload existing module
                    pkt->remove_items_if( [&c, &here]( const item & i ) {
                        here.add_item_or_charges( c.pos_bub(), i );
                        return true;
                    } );
                    return to_moves<int>( 5_seconds );
                } else if( ret == 2 ) {
                    if( !!loc_it ) {
                        avatar_action::use_item( get_avatar(), loc_it );
                    }
                    return 0;
                } else if( ret == 3 ) {
                    if( !!loc_it ) {
                        g->reload( loc_it );
                    }
                    return 0;
                } else if( ret == 4 ) {
                    if( !!loc_it ) {
                        c.unload( loc_it );
                    }
                    return 0;
                }
            }

            const item_filter filter = [&flags, pkt, it]( const item & i ) {
                return i.has_any_flag( flags ) && ( pkt->empty() || !it->has_item( i ) ) &&
                       pkt->can_contain( i ).success();
            };

            std::vector<item_location> candidates;
            for( item *i : c.items_with( filter ) ) {
                candidates.emplace_back( c, i );
            }
            for( const tripoint_bub_ms &p : here.points_in_radius( c.pos_bub(),
                    pickup_range ) ) {
                for( item &i : here.i_at( p ) ) {
                    if( filter( i ) ) {
                        candidates.emplace_back( map_cursor( p ), &i );
                    }
                }
            }
            if( candidates.empty() ) {
                //~ The player has nothing that fits in the modular exoskeleton's pocket
                const std::string msg = _( "You don't have anything compatible with this module!" );
                if( !ccb::core::try_headless_notify_popup( "iuse::exosuit_no_compatible_modules", msg ) ) {
                    popup( msg );
                } else {
                    add_msg( m_info, msg );
                }
                return 0;
            }

            //~ Prompt the player to select an item to attach to the modular exoskeleton's pocket (%s)
            const std::string attach_title = string_format( _( "Which module to attach to the %s?" ),
                get_pocket_name( pkt ) );
            int ret = UILIST_CANCEL;
            if( ccb::core::has_active_ui_prompt_hook() ) {
                std::vector<ccb::core::ui_prompt_option> options;
                options.reserve( candidates.size() );
                for( size_t i = 0; i < candidates.size(); ++i ) {
                    options.push_back( { static_cast<int>( i ), std::to_string( i ), candidates[i]->tname(), true } );
                }
                if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                        "iuse::exosuit_attach_module", attach_title, options, true ) ) {
                    ret = *chosen;
                }
            } else {
                uilist imenu( attach_title, {} );
                for( const item_location &i : candidates ) {
                    imenu.addentry( -1, true, MENU_AUTOASSIGN, i->tname() );
                }
                imenu.query();
                ret = imenu.ret;
            }
            if( ret < 0 || static_cast<size_t>( ret ) >= candidates.size() ) {
                // Cancelled
                return 0;
            }

            int moves = 0;

            // Unload existing module
            if( not_empty ) {
                pkt->remove_items_if( [&c, &here]( const item & i ) {
                    here.add_item_or_charges( c.pos_bub(), i );
                    return true;
                } );
                moves += to_moves<int>( 5_seconds );
            }
            ret_val<item *> rval = pkt->insert_item( *candidates[ret] );
            if( rval.success() ) {
                candidates[ret].remove_item();
                moves += to_moves<int>( 5_seconds );
                return moves;
            }
            debugmsg( "Could not insert item \"%s\" into pocket \"%s\": %s",
                      candidates[ret]->type_name(), get_pocket_name( pkt ), rval.str() );
            return moves;
        }
};

std::optional<int> iuse::manage_exosuit( Character *p, item *it, const tripoint_bub_ms & )
{
    if( !p->is_avatar() ) {
        return std::nullopt;
    }
    if( it->get_container_pockets().empty() ) {
        add_msg( m_warning, _( "Your %s does not have any pockets to contain modules." ), it->tname() );
        return std::nullopt;
    }
    p->mod_moves( -exosuit_interact::run( it ) );
    return 0;
}

std::optional<int> iuse::spray_can( Character *p, item *it, const tripoint_bub_ms & )
{
    map &here = get_map();

    const std::optional<tripoint_bub_ms> dest_ = choose_adjacent( _( "Spray where?" ) );
    if( !dest_ ) {
        return std::nullopt;
    }

    if( !it->activation_success() ) {
        p->add_msg_if_player( m_bad,
                              _( "Your attempt to perform a test spray with your %s is unsuccessful.  Nothing happens." ),
                              it->tname() );
        return std::nullopt;
    }

    return handle_ground_graffiti( *p, it, _( "Spray what?" ), &here, dest_.value() );
}

std::optional<int> iuse::handle_ground_graffiti( Character &p, item *it, const std::string &prefix,
        map *here, const tripoint_bub_ms &where )
{
    const std::string default_text = here->has_graffiti_at( where ) ? here->graffiti_at(
                                         where ) : std::string();
    std::string message;
    bool cancelled = false;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        if( const std::optional<std::string> input = ccb::core::try_headless_text_input(
                "iuse::graffiti", prefix, default_text ) ) {
            message = *input;
        } else {
            cancelled = true;
        }
    } else {
        string_input_popup_imgui popup( 50, default_text );
        popup.set_description( prefix + " " + _( "(To delete, clear the text and confirm)" ) );
        popup.set_identifier( "graffiti" );
        message = popup.query();
        cancelled = popup.cancelled();
    }
    if( cancelled ) {
        return std::nullopt;
    }

    bool grave = here->ter( where ) == ter_t_grave_new;
    int move_cost;
    if( message.empty() ) {
        if( here->has_graffiti_at( where ) ) {
            move_cost = 3 * here->graffiti_at( where ).length();
            here->delete_graffiti( where );
            if( grave ) {
                p.add_msg_if_player( m_info, _( "You blur the inscription on the grave." ) );
            } else {
                p.add_msg_if_player( m_info, _( "You manage to get rid of the message on the surface." ) );
            }
        } else {
            return std::nullopt;
        }
    } else {
        here->set_graffiti( where, message );
        if( grave ) {
            p.add_msg_if_player( m_info, _( "You carve an inscription on the grave." ) );
        } else {
            p.add_msg_if_player( m_info, _( "You write a message on the surface." ) );
        }
        move_cost = 2 * message.length();
    }
    p.mod_moves( -move_cost );
    if( it != nullptr ) {
        return 1;
    } else {
        return 0;
    }
}

void use_function::dump_info( const item &it, std::vector<iteminfo> &dump ) const
{
    if( actor != nullptr ) {
        actor->info( it, dump );
    }
}

ret_val<void> use_function::can_call( const Character &p, const item &it,
                                      const tripoint_bub_ms &pos ) const
{
    return use_function::can_call( p, it, &get_map(), pos );
}

ret_val<void> use_function::can_call( const Character &p, const item &it,
                                      map *here, const tripoint_bub_ms &pos ) const
{
    if( actor == nullptr ) {
        return ret_val<void>::make_failure( _( "You can't do anything interesting with your %s." ),
                                            it.tname() );
    } else if( it.is_broken() ) {
        return ret_val<void>::make_failure( _( "Your %s is broken and won't activate." ),
                                            it.tname() );
    } else if( it.has_flag( json_flag_NO_MANUAL_ACTIVATION ) ) {
        return ret_val<void>::make_failure( _( "You can't do anything interesting with your %s." ),
                                            it.tname() );
    }
    return actor->can_use( p, it, here, pos );
}

std::optional<int> use_function::call( Character *p, item &it,
                                       const tripoint_bub_ms &pos ) const
{
    return use_function::call( p, it, &get_map(), pos );
}

bool iuse_actor::query_activation_choices( item_activation_choices &choices ) const
{
    choices = {};
    return supports_owned_activation();
}

bool iuse_actor::valid_activation_choices( const item_activation_choices &choices ) const
{
    return supports_owned_activation() && choices.empty();
}

std::optional<int> iuse_actor::use_with_choices( Character *p, item &it, map *here,
        const tripoint_bub_ms &pos, const item_activation_choices &choices ) const
{
    return valid_activation_choices( choices ) ? use( p, it, here, pos ) : std::nullopt;
}

std::optional<int> use_function::call( Character *p, item &it,
                                       map *here, const tripoint_bub_ms &pos,
                                       const item_activation_choices *choices ) const
{
    return choices ? actor->use_with_choices( p, it, here, pos, *choices ) :
           actor->use( p, it, here, pos );
}

