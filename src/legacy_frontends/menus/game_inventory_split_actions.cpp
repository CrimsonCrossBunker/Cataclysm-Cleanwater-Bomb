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
static const trait_id trait_NPC_STARTING_NPC( "NPC_STARTING_NPC" );
static const trait_id trait_NPC_STATIC_NPC( "NPC_STATIC_NPC" );

namespace
{
const std::string item_action_errstring( "ERROR" );

std::optional<input_event> key_bound_to( const input_context &ctxt,
        const item_action_id &act )
{
    const std::vector<input_event> keys = ctxt.keys_bound_to( act, /*maximum_modifier_count=*/1 );
    if( keys.empty() ) {
        return std::nullopt;
    } else {
        return keys.front();
    }
}

class actmenu_cb : public uilist_callback
{
    private:
        const action_map am;
    public:
        explicit actmenu_cb( const action_map &acm ) : am( acm ) { }
        ~actmenu_cb() override = default;

        bool key( const input_context &ctxt, const input_event &event, int /*idx*/,
                  uilist * /*menu*/ ) override {
            const std::string &action = ctxt.input_to_action( event );
            const auto itemless_action = am.find( action );
            if( itemless_action != am.end() ) {
                popup( _( "You do not have an item that can perform this action." ) );
                return true;
            }
            return false;
        }
};
} // namespace


namespace
{

using item_action_row = std::tuple<item_action_id, std::string, std::string, std::string>;

std::pair<std::vector<item *>, bool> collect_item_action_pseudos( const item_location &loc )
{
    std::vector<item *> pseudos;
    if( !loc ) {
        std::vector<const item *> pseudo_items =
            ccb::domains::character::get_pseudo_items( get_player_character() );
        pseudos.reserve( pseudo_items.size() );
        for( const item *pseudo : pseudo_items ) {
            pseudos.push_back( const_cast<item *>( pseudo ) );
        }
        return { pseudos, true };
    }
    if( loc.get_item()->type->has_use() ) {
        pseudos.push_back( const_cast<item *>( loc.get_item() ) );
    }
    ccb::domains::items::visit_contents( *loc.get_item(), [&pseudos]( item * node, item * ) {
        if( node->type->use_methods.empty() ) {
            return VisitResponse::NEXT;
        }
        pseudos.push_back( node );
        return VisitResponse::NEXT;
    } );
    return { pseudos, false };
}

item_action_row make_item_action_row( const std::pair<item_action_id, item *> &elem )
{
    std::string ss = elem.second->display_name();
    if( ccb::domains::items::uses_firing_requirements( *elem.second ) ) {
        ss += "(" + ccb::domains::items::format_consumption_requirements( *elem.second, elem.first ) + ")";
    } else if( ccb::domains::items::ammo_required( *elem.second ) ) {
        if( elem.second->has_flag( flag_USES_BIONIC_POWER ) ) {
            ss += string_format( "(%d kJ)", ccb::domains::items::ammo_required( *elem.second ) );
        } else {
            auto iter = elem.second->type->ammo_scale.find( elem.first );
            ss += string_format( "(-%d)", ccb::domains::items::ammo_required( *elem.second ) *
                                 ( iter == elem.second->type->ammo_scale.end() ? 1 : iter->second ) );
        }
    }
    const use_function *method = elem.second->get_use( elem.first );
    if( method ) {
        return std::make_tuple( method->get_type(), method->get_name(), ss, method->get_description() );
    }
    return std::make_tuple( item_action_errstring, std::string( "NO USE FUNCTION" ), ss, std::string() );
}

std::vector<item_action_row> build_item_action_menu_rows(
    const item_action_map &iactions, const action_map &item_actions,
    const item_action_generator &gen, const input_context &ctxt, bool include_unbound )
{
    std::vector<item_action_row> menu_items;
    const auto sort_menu = []( auto from, auto to ) {
        std::sort( from, to, []( const auto & lhs, const auto & rhs ) {
            return std::get<1>( lhs ).compare( std::get<1>( rhs ) ) < 0;
        } );
    };
    std::transform( iactions.begin(), iactions.end(), std::back_inserter( menu_items ),
                    make_item_action_row );
    sort_menu( menu_items.begin(), menu_items.end() );
    if( include_unbound ) {
        for( const auto &elem : item_actions ) {
            if( key_bound_to( ctxt, elem.first ).has_value() &&
                iactions.find( elem.first ) == iactions.end() ) {
                menu_items.emplace_back( elem.first, gen.get_action_name( elem.first ), "-", std::string() );
            }
        }
    }
    auto iter = menu_items.begin();
    std::advance( iter, iactions.size() );
    sort_menu( iter, menu_items.end() );
    return menu_items;
}

} // namespace

void ccb::legacy_frontends::menus::open_item_action_menu( avatar &u, item_location loc )
{
    const item_action_generator &gen = item_action_generator::generator();
    const action_map &item_actions = gen.get_item_action_map();
    const auto [pseudos, use_player_inventory] = collect_item_action_pseudos( loc );
    item_action_map iactions = gen.map_actions_to_items( u, pseudos, use_player_inventory );
    if( iactions.empty() ) {
        popup( _( "You don't have any items with registered uses" ) );
    }

    uilist kmenu;
    kmenu.desc_enabled = true;
    kmenu.text = _( "Execute which action?" );
    kmenu.input_category = "ITEM_ACTIONS";
    input_context ctxt( "ITEM_ACTIONS", keyboard_mode::keycode );
    for( const std::pair<const item_action_id, item_action> &id : item_actions ) {
        ctxt.register_action( id.first, id.second.name );
        kmenu.additional_actions.emplace_back( id.first, id.second.name );
    }
    actmenu_cb callback( item_actions );
    kmenu.callback = &callback;

    const std::vector<item_action_row> menu_items =
        build_item_action_menu_rows( iactions, item_actions, gen, ctxt, !loc );
    int num = 0;
    for( const item_action_row &elem : menu_items ) {
        const std::optional<input_event> bind = key_bound_to( ctxt, std::get<0>( elem ) );
        const bool enabled = iactions.find( std::get<0>( elem ) ) != iactions.end();
        kmenu.addentry_desc( num, enabled, bind, std::get<1>( elem ), std::get<3>( elem ) );
        kmenu.entries[num].ctxt = std::get<2>( elem );
        num++;
    }

    kmenu.footer_text = string_format( _( "[<color_yellow>%s</color>] keybindings" ),
                                       ctxt.get_desc( "HELP_KEYBINDINGS" ) );
    kmenu.query();
    if( kmenu.ret < 0 || kmenu.ret >= static_cast<int>( iactions.size() ) ) {
        return;
    }

    const item_action_id action = std::get<0>( menu_items[kmenu.ret] );
    item *it = iactions[action];
    std::string method = action;
    if( it && u.has_item( *it ) &&
        ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
            return cata_mp::client_activate_item( form_loc_recursive<Character>( u, *it ), method );
        } ) ) {
        return;
    }
    ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
        u.invoke_item( it, method );
    } );
    u.inventory_state().inv->restack( u );
    u.inventory_state().inv->unsort();
}

void game::item_action_menu( item_location loc )
{
    ccb::legacy_frontends::menus::open_item_action_menu( sim_world().u, std::move( loc ) );
}

namespace
{

auto make_basecamp_equipment_stats( units::volume &total_volume, units::mass &total_mass )
{
    return [&total_volume, &total_mass]( const std::vector<std::pair<item_location, int>> &locs ) {
        total_volume = 0_ml;
        for( const auto &pair : locs ) {
            total_volume += pair.first->volume( false, true, pair.second );
        }

        total_mass = 0_gram;
        for( const auto &pair : locs ) {
            total_mass += pair.first->weight();
        }

        auto to_string = []( int val ) -> std::string {
            if( val == INT_MAX )
            {
                return pgettext( "short for infinity", "inf" );
            }
            return string_format( "%3d", val );
        };
        using stats = inventory_selector::stats;
        return inventory_selector::convert_stats_to_header_stats( stats{ {
                display_stat( _( "Volume (L)" ), total_volume.value() / 1000, INT_MAX, to_string ),
                display_stat( _( "Weight (kg)" ), total_mass.value() / 1000000, INT_MAX, to_string )
            } } );
    };
}

class reload_selector_preset : public inventory_selector_preset
{
    public:
        explicit reload_selector_preset() : you( get_avatar() ) {
            _pk_type = { pocket_type::CONTAINER, pocket_type::MOD };
        }
        bool is_shown( const item_location &location ) const override {
            return !location.is_invisible_installed_gunmod() &&
                   ccb::domains::character::rate_action_reload( you,  *location ) == hint_rating::good;
        }
    private:
        const Character &you;
};

struct npc_dist_to_player {
    const tripoint_abs_omt ppos{};
    npc_dist_to_player() : ppos( get_player_character().pos_abs_omt() ) { }
    bool operator()( const shared_ptr_fast<npc> &a,
                     const shared_ptr_fast<npc> &b ) const {
        const tripoint_abs_omt apos = a->pos_abs_omt();
        const tripoint_abs_omt bpos = b->pos_abs_omt();
        return square_dist( ppos.xy(), apos.xy() ) <
               square_dist( ppos.xy(), bpos.xy() );
    }
};

void draw_footsteps( const catacurses::window &window, const tripoint_rel_ms &offset )
{
    wattron( window, c_yellow );
    for( const tripoint_bub_ms &footstep : sounds::get_footstep_markers() ) {
        char glyph = '?';
        if( footstep.z() != offset.z() ) {
            glyph = footstep.z() > offset.z() ? '^' : 'v';
        }
        mvwaddch( window, footstep.raw().xy() + offset.raw().xy(), glyph );
    }
    wattroff( window, c_yellow );
}

} // namespace

drop_locations basecamp::give_basecamp_equipment( inventory_filter_preset &preset,
        const std::string &title, const std::string &column_title, const std::string &msg_empty ) const
{
    inventory_multiselector inv_s( get_player_character(), preset, column_title );

    inv_s.add_basecamp_items( *this );
    inv_s.set_title( title );

    if( inv_s.empty() ) {
        ccb::legacy_frontends::menus::notify_popup(
            "basecamp::give_basecamp_equipment", msg_empty, static_cast<int>( PF_GET_KEY ) );
        return {};
    }
    return inv_s.execute();
}

drop_locations basecamp::give_equipment( Character *pc, const inventory_filter_preset &preset,
        const std::string &msg, const std::string &title, units::volume &total_volume,
        units::mass &total_mass )
{
    inventory_multiselector inv_s( *pc, preset, msg,
                                   make_basecamp_equipment_stats( total_volume, total_mass ),
                                   /*allow_select_contained =*/ true );

    inv_s.add_character_items( *pc );
    inv_s.add_nearby_items( pickup_range );
    inv_s.set_title( title );
    inv_s.set_hint( _( "To select items, type a number before selecting." ) );

    if( inv_s.empty() ) {
        ccb::legacy_frontends::menus::notify_popup(
            "basecamp::give_equipment", _( "You have nothing to send." ),
            static_cast<int>( PF_GET_KEY ) );
        return {};
    }
    return inv_s.execute();
}

drop_locations basecamp::get_equipment( tinymap *target_bay, const tripoint_omt_ms &target,
                                        Character *pc,
                                        const inventory_filter_preset &preset,
                                        const std::string &msg, const std::string &title, units::volume &total_volume,
                                        units::mass &total_mass )
{
    inventory_multiselector inv_s( *pc, preset, msg,
                                   make_basecamp_equipment_stats( total_volume, total_mass ),
                                   /*allow_select_contained =*/ true );

    inv_s.add_remote_map_items( target_bay, target );
    inv_s.set_title( title );
    inv_s.set_hint( _( "To select items, type a number before selecting." ) );

    if( inv_s.empty() ) {
        ccb::legacy_frontends::menus::notify_popup(
            "basecamp::get_equipment", _( "You have nothing to retrieve." ),
            static_cast<int>( PF_GET_KEY ) );
        return {};
    }
    return inv_s.execute();
}

namespace ccb::legacy_frontends::menus
{

drop_locations select_basecamp_equipment(
    const basecamp &camp,
    const std::function<bool( const item_location & )> &filter,
    const std::string &title,
    const std::string &column_title,
    const std::string &msg_empty )
{
    inventory_filter_preset preset( filter );
    return camp.give_basecamp_equipment( preset, title, column_title, msg_empty );
}

drop_locations select_give_basecamp_equipment(
    basecamp &camp,
    Character *pc,
    const std::function<bool( const item_location & )> &filter,
    const std::string &msg,
    const std::string &title,
    units::volume &total_volume,
    units::mass &total_mass )
{
    const inventory_filter_preset preset( filter );
    return camp.give_equipment( pc, preset, msg, title, total_volume, total_mass );
}

drop_locations select_get_basecamp_equipment(
    basecamp &camp,
    tinymap *target_bay,
    const tripoint_omt_ms &target,
    Character *pc,
    const std::function<bool( const item_location & )> &filter,
    const std::string &msg,
    const std::string &title,
    units::volume &total_volume,
    units::mass &total_mass )
{
    const inventory_filter_preset preset( filter );
    return camp.get_equipment( target_bay, target, pc, preset, msg, title,
                               total_volume, total_mass );
}

} // namespace ccb::legacy_frontends::menus

void game::reload_item()
{
    const reload_selector_preset preset;
    item_location item_loc = inv_map_splice( preset,
        _( "Reload item" ), 1, _( "You have nothing to reload." ) );

    if( !item_loc ) {
        add_msg( _( "Never mind." ) );
        return;
    }

    reload( item_loc );
}

void game::disp_NPCs()
{
    avatar &u = sim_world().u;
    map &here = get_map();

    const tripoint_abs_omt ppos = u.pos_abs_omt();
    const tripoint_bub_ms lpos = u.pos_bub();
    const int scan_range = 120;
    std::vector<shared_ptr_fast<npc>> npcs = overmap_buffer.get_npcs_near_player( scan_range );
    std::sort( npcs.begin(), npcs.end(), npc_dist_to_player() );

    if( ccb::legacy_frontends::menus::is_prompt_headless() ) {
        ccb::legacy_frontends::menus::notify_popup(
            "game::disp_NPCs",
            string_format(
                _( "Your overmap position: %s\nYour local position: %s\nTotal NPCs within %d OMTs: %d." ),
                ppos.to_string(), lpos.to_string(), scan_range, npcs.size() ) );
        return;
    }

    catacurses::window w;
    ui_adaptor ui;
    ui.on_screen_resize( [&]( ui_adaptor & ui ) {
        ui_helpers::full_screen_window( ui, &w );
    } );
    ui.mark_resize();
    ui.on_redraw( [&]( const ui_adaptor & ) {
        werase( w );
        mvwprintz( w, point::zero, c_white, _( "Your overmap position: %s" ), ppos.to_string() );
        // NOLINTNEXTLINE(cata-use-named-point-constants)
        mvwprintz( w, point( 0, 1 ), c_white, _( "Your local position: %s" ), lpos.to_string() );
        size_t i;
        int static_npc_count = 0;
        for( i = 0; i < npcs.size(); i++ ) {
            if( npcs[i]->has_trait( trait_NPC_STARTING_NPC ) ||
                npcs[i]->has_trait( trait_NPC_STATIC_NPC ) ) {
                static_npc_count++;
            }
        }
        mvwprintz( w, point( 0, 2 ), c_white, _( "Total NPCs within %d OMTs: %d.  %d are static NPCs." ),
                   scan_range, npcs.size(), static_npc_count );
        for( i = 0; i < 20 && i < npcs.size(); i++ ) {
            const tripoint_abs_omt apos = npcs[i]->pos_abs_omt();
            mvwprintz( w, point( 0, i + 4 ), c_white, "%s: %s", npcs[i]->get_name(),
                       apos.to_string() );
        }
        wattron( w, c_white );
        for( const monster &m : all_monsters() ) {
            const tripoint_bub_ms m_pos = m.pos_bub( here );
            mvwprintw( w, point( 0, i + 4 ), "%s: %d, %d, %d", m.name(),
                       m_pos.x(), m_pos.y(), m.posz() );
            ++i;
        }
        wattroff( w, c_white );
        wnoutrefresh( w );
    } );

    input_context ctxt( "DISP_NPCS" );
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    bool stop = false;
    while( !stop ) {
        ui_manager::redraw();
        const std::string action = ctxt.handle_input();
        if( action == "CONFIRM" || action == "QUIT" ) {
            stop = true;
        }
    }
}
