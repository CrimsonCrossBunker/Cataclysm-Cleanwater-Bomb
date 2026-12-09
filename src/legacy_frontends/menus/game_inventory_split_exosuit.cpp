#define MP_ENABLED
#include "domains/items/game_inventory.h"

#include "legacy_frontends/imgui/cata_imgui.h"
#include "domains/systems/coordinates.h"
#include <imgui/imgui.h>
#include <algorithm>
#include <array>
#include <bitset>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <iterator>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "activities/activity_actor_definitions.h"
#if defined(__ANDROID__)
    #include "legacy_frontends/menus/android_native_ui.h"
    #include "core/android_ui_mode.h"
    #include "legacy_frontends/menus/ui_profile.h" // IWYU pragma: keep
#endif
#include "domains/items/auto_pickup.h"
#include "avatar.h"
#include "domains/character/avatar_action.h"
#include "domains/camp/basecamp.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_id.h"
#include "domains/map/clzones.h"
#include "domains/systems/color.h"
#include "domains/items/contents_change_handler.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/cuboid_rectangle.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/frontend_lifecycle.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/map_draw_ui.h"
#include "legacy_frontends/menus/creature_ui.h"
#include "legacy_frontends/menus/game_inventory_ui.h"
#include "legacy_frontends/menus/game_tile_info_ui.h"
#include "legacy_frontends/menus/legacy_prompt_helpers.h"
#include "legacy_frontends/ui_prompt_hook.h"
#include "legacy_frontends/zone_manager_ui.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/systems/display.h"
#include "domains/character/character_actions.h"
#include "domains/game/game_internal.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_sub_internal.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/game/sim_world.h"
#include "game.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/game_constants.h"
#include "domains/items/gunmod_ui.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context.h"
#include "domains/systems/input_enums.h"
#include "legacy_frontends/menus/input_popup.h"
#include "domains/items/inventory.h"
#include "legacy_frontends/menus/inventory_ui.h"
#include "item.h"
#include "domains/items/item_action.h"
#include "domains/items/item_category.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_insert.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/iteminfo_query.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_equipment.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_inventory_activity.h"
#include "session/multiplayer/mp_unload.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npc.h"
#include "domains/npc/npctrade.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "legacy_frontends/menus/panels.h"
#include "domains/items/pickup.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "legacy_frontends/menus/popup.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/text.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/menus/ui_extended_description.h"
#include "legacy_frontends/menus/ui_helpers.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/uistate.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/game/view_action.h"
#include "domains/character/vitamin.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/world_ui_session.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_vision_ops.h"

#include "legacy_frontends/menus/game_inventory_internal.h"

using ccb::legacy_frontends::menus::game_inv_detail::item_filter;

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
            pocket_count = ccb::domains::items::get_container_pockets( *(it) ).size();
            height = std::max( pocket_count, height_default ) + 2;
            width_menu = 30;
            for( const item_pocket *pkt : ccb::domains::items::get_container_pockets( *(it) ) ) {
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
            for( const item_pocket *pkt : ccb::domains::items::get_container_pockets( *(suit) ) ) {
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
            item_pocket *pkt = ccb::domains::items::get_container_pockets( *(suit) )[cur_pocket];
            const Character *const viewer = g != nullptr ? &g->runtime().player() : nullptr;
            pkt->general_info( suitinfo, cur_pocket, true, viewer );
            pkt->contents_info( suitinfo, cur_pocket, true, viewer );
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

        void handle_mouse_or_scroll( std::string &action ) {
            if( action == "MOUSE_MOVE" || action == "SELECT" ) {
                if( std::optional<point> coord = ctxt.get_coordinates_text( w_border ) ) {
                    int tmp_frame = 0;
                    run_for_point_in<int, point>( pkt_map, *coord,
                    [&tmp_frame]( const std::pair<int, inclusive_rectangle<point>> &p ) {
                        if( p.first == -1 ) {
                            tmp_frame = 1;
                        }
                    } );
                    sel_frame = tmp_frame;
                }
                if( std::optional<point> coord = ctxt.get_coordinates_text( w_menu ) ) {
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
        }

        void interact_loop() {
            bool done = false;
            shared_ptr_fast<ui_adaptor> current_ui = create_or_get_ui_adaptor();
            while( !done ) {
                ui_manager::redraw();
                std::string action = ctxt.handle_input();
                handle_mouse_or_scroll( action );
                if( action == "QUIT" || action == "SEC_SELECT" ) {
                    scroll_pos = 0;
                    done = true;
                } else if( action == "CONFIRM" ) {
                    scroll_pos = 0;
                    int nmoves = insert_replace_activate_mod(
                                     ccb::domains::items::get_container_pockets( *( suit ) )[cur_pocket], suit );
                    moves = moves > nmoves ? moves : nmoves;
                    if( !get_player_character().mind().activity.is_null() ) {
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

        item_location find_exosuit_mod_loc( Character &c, item *mod_it ) const {
            item_location held = c.get_wielded_item();
            if( !!held && held->has_item( *mod_it ) ) {
                return item_location( held, mod_it );
            }
            for( const item_location &loc : ccb::domains::character::top_items_loc( c ) ) {
                if( loc->has_item( *mod_it ) ) {
                    return item_location( loc, mod_it );
                }
            }
            return item_location();
        }

        std::pair<bool, int> handle_existing_exosuit_mod( Character &c, map &here, item_pocket *pkt ) {
            item *mod_it = pkt->all_items_top().front();
            std::string mod_name = mod_it->tname();
            //~ Prompt the player to handle the module inside the modular exoskeleton
            const std::string menu_title = _( "What to do with the existing module?" );
            const bool can_activate = ( ccb::domains::items::has_relic_activation( *( mod_it ) ) &&
                                        ccb::domains::items::can_use_relic( *( mod_it ), c ) ) ||
                                      mod_it->type->has_use();
            const bool can_reload_mod = ccb::domains::items::is_reloadable( *( mod_it ) ) &&
                                        ccb::domains::character::can_reload( c, *mod_it );
            const bool can_unload_mod = !ccb::domains::items::is_container_empty( *( mod_it ) );
            ccb::sim::prompts::PromptMenuConfig cfg;
            cfg.title = menu_title;
            cfg.text = menu_title;
            const std::vector<ccb::sim::prompts::PromptMenuOption> options = {
                { 0, "unload_all", string_format( _( "Unload everything from this %s" ), get_pocket_name( pkt ) ), true },
                { 1, "replace", string_format( _( "Replace the %s" ), mod_name ), true },
                { 2, "toggle_activate", string_format( mod_it->active ? _( "Deactivate the %s" ) : _( "Activate the %s" ), mod_name ), can_activate },
                { 3, "reload", string_format( _( "Reload the %s" ), mod_name ), can_reload_mod },
                { 4, "unload_mod", string_format( _( "Unload the %s" ), mod_name ), can_unload_mod },
            };
            int ret = ccb::legacy_frontends::menus::choose_menu(
                          "iuse::exosuit_existing_mod", cfg, options, nullptr, nullptr, nullptr, false, false );
            if( ret < 0 || ret >= static_cast<int>( options.size() ) || !options[ret].enabled ) {
                return { true, 0 };
            }
            if( ret == 1 ) {
                return { false, 0 };
            }
            if( ret == 0 ) {
                pkt->remove_items_if( [&c, &here]( const item & i ) {
                    here.add_item_or_charges( c.pos_bub(), i );
                    return true;
                } );
                return { true, to_moves<int>( 5_seconds ) };
            }
            const item_location loc_it = find_exosuit_mod_loc( c, mod_it );
            if( !!loc_it ) {
                ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                    if( ret == 2 ) {
                        avatar_action::use_item( get_avatar(), loc_it );
                    } else if( ret == 3 ) {
                        g->reload( loc_it );
                    } else if( ret == 4 ) {
                        ccb::domains::character::unload( c, loc_it );
                    }
                } );
            }
            return { true, 0 };
        }

        std::vector<item_location> collect_exosuit_candidates(
            Character &c, map &here, const pocket_data::FlagsSetType &flags,
            item_pocket *pkt, item *it ) const {
            const item_filter filter = [&flags, pkt, it]( const item & i ) {
                return i.has_any_flag( flags ) && ( pkt->empty() || !it->has_item( i ) ) &&
                       pkt->can_contain( i ).success();
            };
            std::vector<item_location> candidates;
            for( item *i : c.items_with( filter ) ) {
                candidates.emplace_back( c, i );
            }
            for( const tripoint_bub_ms &p : here.points_in_radius( c.pos_bub(), pickup_range ) ) {
                for( item &i : here.i_at( p ) ) {
                    if( filter( i ) ) {
                        candidates.emplace_back( map_cursor( here, p ), &i );
                    }
                }
            }
            return candidates;
        }

        int insert_replace_activate_mod( item_pocket *pkt, item *it ) {
            Character &c = get_player_character();
            map &here = get_map();
            const pocket_data::FlagsSetType &flags = pkt->get_pocket_data()->get_flag_restrictions();
            if( flags.empty() ) {
                //~ Modular exoskeletons require pocket restrictions to insert modules. %s = pocket name.
                const std::string msg = string_format( _( "%s doesn't define any restrictions for modules!" ),
                                                       get_pocket_name( pkt ) );
                if( ccb::legacy_frontends::menus::notify_popup( "iuse::exosuit_no_restrictions", msg ) ) {
                    add_msg( m_info, msg );
                }
                return 0;
            }

            // If pocket already contains a module, ask to unload or replace
            const bool not_empty = !pkt->empty();
            if( not_empty ) {
                const auto [handled, existing_moves] = handle_existing_exosuit_mod( c, here, pkt );
                if( handled ) {
                    return existing_moves;
                }
            }

            std::vector<item_location> candidates = collect_exosuit_candidates( c, here, flags, pkt, it );
            if( candidates.empty() ) {
                //~ The player has nothing that fits in the modular exoskeleton's pocket
                const std::string msg = _( "You don't have anything compatible with this module!" );
                if( ccb::legacy_frontends::menus::notify_popup( "iuse::exosuit_no_compatible_modules", msg ) ) {
                    add_msg( m_info, msg );
                }
                return 0;
            }

            //~ Prompt the player to select an item to attach to the modular exoskeleton's pocket (%s)
            const std::string attach_title = string_format( _( "Which module to attach to the %s?" ),
                get_pocket_name( pkt ) );
            std::vector<std::string> candidate_labels;
            candidate_labels.reserve( candidates.size() );
            for( const item_location &i : candidates ) {
                candidate_labels.push_back( i->tname() );
            }
            const int ret = ccb::legacy_frontends::menus::choose_label(
                                "iuse::exosuit_attach_module", attach_title, candidate_labels, {}, true );
            if( ret < 0 || static_cast<size_t>( ret ) >= candidates.size() ) {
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

namespace ccb::legacy_frontends::menus
{

int run_exosuit_interact_ui( item *it )
{
    return exosuit_interact::run( it );
}

} // namespace ccb::legacy_frontends::menus
