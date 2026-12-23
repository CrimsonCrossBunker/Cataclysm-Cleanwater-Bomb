#include "legacy_frontends/menus/surroundings_menu.h"

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
#include "domains/game/view_action.h"
#include <algorithm>
#include <cfloat>
#include <functional>
#include <iterator>
#include <list>
#include <memory>
#include <set>
#include <tuple>
#include <utility>

#include "domains/game/action.h"
#if defined(TILES)
    #include "legacy_frontends/imgui/adaptive_imgui_dialog.h"
#endif
#if defined(__ANDROID__)
    #include "core/android_ui_mode.h"
#endif
#include "avatar.h"
#include "domains/character/avatar_action.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "game.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "legacy_frontends/menus/game_ui.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/map_draw_ui.h"
#include "domains/systems/input_enums.h"
#include "legacy_frontends/menus/input_popup.h"
#include "item.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_search.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_entity_stack.h"
#include "domains/map/mapdata.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#ifdef MP_ENABLED
    #include "session/multiplayer/mp_gamestate.h"
#endif
#include "domains/npc/npc.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/menus/panels.h"
#include "domains/map/point.h"
#include "legacy_frontends/menus/popup.h"
#include "domains/systems/safemode_ui.h"
#include "sim/world/world_runtime.h"
#include "domains/combat/sling.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/text.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/menus/ui_extended_description.h"
#include "legacy_frontends/menus/ui_iteminfo.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/uistate.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_vision_ops.h"


#if defined(__ANDROID__)
static bool dangerous_menu_action( const int action )
{
    return action == ACTION_QUICKLOAD || action == ACTION_QUIT_TO_SNAPSHOT ||
           action == ACTION_SUICIDE;
}
#endif

static int query_action_menu_entries( const std::string &title,
                                      const std::vector<uilist_entry> &entries,
                                      const std::string &hud_scene_id = std::string(),
                                      const std::string &hud_scene_title = std::string() )
{
#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        std::vector<adaptive_imgui_dialog::entry> imgui_entries;
        imgui_entries.reserve( entries.size() );
        for( const uilist_entry &entry : entries ) {
            imgui_entries.push_back( { entry.txt, entry.desc, entry.enabled,
                                       dangerous_menu_action( entry.retval ) } );
        }
        const std::optional<int> selected = adaptive_imgui_dialog::select(
                                                title, imgui_entries, std::string(), 0,
                                                hud_scene_id, hud_scene_title );
        return selected ? entries[*selected].retval : -1;
    }
#endif
    ( void )hud_scene_id;
    ( void )hud_scene_title;
    uilist menu;
    menu.settext( title );
    menu.entries = entries;
    menu.query();
    return menu.ret;
}

action_id handle_interact( map &here, const tripoint_bub_ms &pos )
{
    const input_context ctxt = get_default_mode_input_context();

    std::vector<action_id> valid_actions;
    static const std::vector<action_id> check_actions = {
        ACTION_EXAMINE,
        ACTION_PICKUP,
        ACTION_OPEN,
        ACTION_CLOSE,
        ACTION_BUTCHER,
        ACTION_CHAT,
        ACTION_MOVE_UP,
        ACTION_MOVE_DOWN
    };

    for( action_id act : check_actions ) {
        if( can_interact_at( act, here, pos ) ) {
            valid_actions.push_back( act );
        }
    }

    if( valid_actions.empty() ) {
        return ACTION_NULL;
    }

    if( valid_actions.size() == 1 ) {
        return valid_actions.front();
    }

    std::vector<uilist_entry> entries;
    entries.reserve( valid_actions.size() );
    for( action_id act : valid_actions ) {
        entries.emplace_back( act, true, hotkey_for_action( act, 1 ),
                              ctxt.get_action_name( action_ident( act ) ) );
    }

    const int selected = query_action_menu_entries(
                             _( "Actions for this tile" ), entries,
                             "gameplay.interact", _( "Actions for this tile" ) );
    if( selected < 0 ) {
        return ACTION_NULL;
    }

    return static_cast<action_id>( selected );
}

static std::string action_menu_category_name( const std::string &category_id )
{
    if( category_id == "look" ) {
        return _( "Look" );
    }
    if( category_id == "interact" ) {
        return _( "Interact" );
    }
    if( category_id == "inventory" ) {
        return _( "Inventory" );
    }
    if( category_id == "combat" ) {
        return _( "Combat" );
    }
    if( category_id == "craft" ) {
        return _( "Craft" );
    }
    if( category_id == "info" ) {
        return _( "Info" );
    }
    if( category_id == "misc" ) {
        return _( "Misc" );
    }
    if( category_id == "debug" ) {
        return _( "Debug" );
    }
    return category_id;
}

static std::vector<std::pair<action_id, int>> build_action_menu_weightings( map &here )
{
    std::map<action_id, int> action_weightings;

    Character &player_character = get_player_character();
    if( !ccb::domains::character::get_hostile_creatures( player_character,
            MAX_VIEW_DISTANCE ).empty() ) {
        if( !player_character.body_state().controlling_vehicle ) {
            action_weightings[ACTION_CYCLE_MOVE] = 400;
            action_weightings[ACTION_CYCLE_MOVE_REVERSE] = 400;
        }
        const item_location weapon = player_character.get_wielded_item();
        if( weapon && ( weapon->is_gun() || is_sling_launcher( *weapon ) ||
                        weapon->has_flag( flag_REACH_ATTACK ) ) ) {
            action_weightings[ACTION_FIRE] = 350;
        }
    }

    if( player_character.is_running() ) {
        action_weightings[ACTION_TOGGLE_RUN] = 300;
    }
    if( player_character.is_crouching() ) {
        action_weightings[ACTION_TOGGLE_CROUCH] = 300;
    }
    if( player_character.is_prone() ) {
        action_weightings[ACTION_TOGGLE_PRONE] = 300;
    }

    if( here.veh_at( player_character.pos_bub() ) ) {
        action_weightings[ACTION_CONTROL_VEHICLE] = 300;
    }

    for( const tripoint_bub_ms &pos : here.points_in_radius( player_character.pos_bub(), 1 ) ) {
        if( pos != player_character.pos_bub() ) {
            if( can_interact_at( ACTION_OPEN, here, pos ) ) {
                action_weightings[ACTION_OPEN] = 200;
            }
            if( can_interact_at( ACTION_CLOSE, here, pos ) ) {
                action_weightings[ACTION_CLOSE] = 200;
            }
            if( can_interact_at( ACTION_EXAMINE, here, pos ) ) {
                action_weightings[ACTION_EXAMINE] = 200;
            }
        } else {
            if( can_interact_at( ACTION_BUTCHER, here, pos ) ) {
                action_weightings[ACTION_BUTCHER] = 200;
            }
            if( can_interact_at( ACTION_MOVE_UP, here, pos ) ) {
                action_weightings[ACTION_MOVE_UP] = 200;
            }
            if( can_interact_at( ACTION_MOVE_DOWN, here, pos ) ) {
                action_weightings[ACTION_MOVE_DOWN] = 200;
            }
        }
    }

    if( player_character.inventory_state().hauling ) {
        action_weightings[ACTION_HAUL_TOGGLE] = 300;
    }

    std::vector<std::pair<action_id, int>> sorted_pairs;
    std::copy( action_weightings.begin(), action_weightings.end(),
               std::back_inserter<std::vector<std::pair<action_id, int>>>( sorted_pairs ) );
    std::reverse( sorted_pairs.begin(), sorted_pairs.end() );
    return sorted_pairs;
}

#define REGISTER_ACTION( name ) entries.emplace_back( name, true, hotkey_for_action( name, 1 ), \
        ctxt.get_action_name( action_ident( name ) ) );

static void append_back_category_entries( const input_context &ctxt,
        const std::vector<std::pair<action_id, int>> &sorted_pairs,
        std::vector<uilist_entry> &entries, std::map<int, std::string> &categories_by_int,
        int &last_category )
{
    std::string catgname;
#define REGISTER_CATEGORY( id )  categories_by_int[last_category] = id; \
    catgname = action_menu_category_name( id ); \
    catgname += "…"; \
    entries.emplace_back( last_category, true, -1, catgname ); \
    last_category++;

    for( auto it = sorted_pairs.begin(); it != sorted_pairs.end(); ++it ) {
        if( it->second >= 200 ) {
            REGISTER_ACTION( it->first );
        }
    }

    std::set<std::string> registered_categories;
    const auto register_category = [&]( const std::string & category_id ) {
        if( registered_categories.insert( category_id ).second ) {
            REGISTER_CATEGORY( category_id );
        }
    };
    register_category( "look" );
    register_category( "interact" );
    register_category( "inventory" );
    register_category( "combat" );
    register_category( "craft" );
    register_category( "info" );
    register_category( "misc" );
    if( hotkey_for_action( ACTION_QUICKSAVE, 1 ).has_value() ) {
        REGISTER_ACTION( ACTION_QUICKSAVE );
    }
    REGISTER_ACTION( ACTION_SAVE );
    if( hotkey_for_action( ACTION_QUICKLOAD, 1 ).has_value() ) {
        REGISTER_ACTION( ACTION_QUICKLOAD );
    }
    if( hotkey_for_action( ACTION_SUICIDE, 1 ).has_value() ) {
        REGISTER_ACTION( ACTION_SUICIDE );
    }
    REGISTER_ACTION( ACTION_HELP );
    if( uilist_entry *entry = &entries.back() ) {
        entry->txt += "…";
    }
    if( hotkey_for_action( ACTION_DEBUG, 1 ).has_value() ) {
        register_category( "debug" );
        if( uilist_entry *entry = &entries.back() ) {
            entry->hotkey = hotkey_for_action( ACTION_DEBUG, 1 );
        }
    }
#undef REGISTER_CATEGORY
}

static bool append_world_inventory_category_entries( const std::string &category,
        const input_context &ctxt, std::vector<uilist_entry> &entries )
{
    if( category == "look" ) {
        REGISTER_ACTION( ACTION_LOOK );
        REGISTER_ACTION( ACTION_PEEK );
        REGISTER_ACTION( ACTION_LIST_ITEMS );
        REGISTER_ACTION( ACTION_ZONES );
        REGISTER_ACTION( ACTION_MAP );
        REGISTER_ACTION( ACTION_SKY );
        return true;
    }
    if( category == "inventory" ) {
        REGISTER_ACTION( ACTION_INVENTORY );
        REGISTER_ACTION( ACTION_ADVANCEDINV );
        REGISTER_ACTION( ACTION_SORT_ARMOR );
        REGISTER_ACTION( ACTION_TIDY_CONTAINERS );
        REGISTER_ACTION( ACTION_TIDY_CONTAINERS_RULES );
        REGISTER_ACTION( ACTION_DIR_DROP );
        REGISTER_ACTION( ACTION_INSERT_ITEM );
        REGISTER_ACTION( ACTION_UNLOAD_CONTAINER );
        REGISTER_ACTION( ACTION_DROP );
        REGISTER_ACTION( ACTION_COMPARE );
        REGISTER_ACTION( ACTION_ORGANIZE );
        REGISTER_ACTION( ACTION_USE );
        REGISTER_ACTION( ACTION_WEAR );
        REGISTER_ACTION( ACTION_TAKE_OFF );
        REGISTER_ACTION( ACTION_EAT );
        REGISTER_ACTION( ACTION_OPEN_CONSUME );
        REGISTER_ACTION( ACTION_READ );
        REGISTER_ACTION( ACTION_WIELD );
        REGISTER_ACTION( ACTION_UNLOAD );
        return true;
    }
    if( category == "debug" ) {
        REGISTER_ACTION( ACTION_DEBUG );
        if( uilist_entry *entry = &entries.back() ) {
            entry->txt += "…";
        }
#if !defined(TILES)
        REGISTER_ACTION( ACTION_TOGGLE_FULLSCREEN );
#endif
#if defined(TILES)
        REGISTER_ACTION( ACTION_TOGGLE_PIXEL_MINIMAP );
        REGISTER_ACTION( ACTION_RELOAD_TILESET );
        REGISTER_ACTION( ACTION_TOGGLE_PREVENT_OCCLUSION );
#endif // TILES
        REGISTER_ACTION( ACTION_TOGGLE_PANEL_ADM );
        REGISTER_ACTION( ACTION_DISPLAY_SCENT );
        REGISTER_ACTION( ACTION_DISPLAY_SCENT_TYPE );
        REGISTER_ACTION( ACTION_DISPLAY_TEMPERATURE );
        REGISTER_ACTION( ACTION_DISPLAY_SNOW_DEPTH );
        REGISTER_ACTION( ACTION_DISPLAY_VEHICLE_AI );
        REGISTER_ACTION( ACTION_DISPLAY_VISIBILITY );
        REGISTER_ACTION( ACTION_DISPLAY_LIGHTING );
        REGISTER_ACTION( ACTION_DISPLAY_TRANSPARENCY );
        REGISTER_ACTION( ACTION_DISPLAY_RADIATION );
        REGISTER_ACTION( ACTION_DISPLAY_NPC_ATTACK_POTENTIAL );
        REGISTER_ACTION( ACTION_TOGGLE_DEBUG_MODE );
        return true;
    }
    if( category == "interact" ) {
        REGISTER_ACTION( ACTION_EXAMINE );
        REGISTER_ACTION( ACTION_EXAMINE_AND_PICKUP );
        REGISTER_ACTION( ACTION_SMASH );
        REGISTER_ACTION( ACTION_MOVE_DOWN );
        REGISTER_ACTION( ACTION_MOVE_UP );
        REGISTER_ACTION( ACTION_OPEN );
        REGISTER_ACTION( ACTION_CLOSE );
        REGISTER_ACTION( ACTION_CHAT );
        REGISTER_ACTION( ACTION_PICKUP );
        REGISTER_ACTION( ACTION_PICKUP_ALL );
        REGISTER_ACTION( ACTION_GRAB );
        REGISTER_ACTION( ACTION_HAUL );
        REGISTER_ACTION( ACTION_HAUL_TOGGLE );
        REGISTER_ACTION( ACTION_BUTCHER );
        REGISTER_ACTION( ACTION_LOOT );
        return true;
    }
    return false;
}

static void append_combat_misc_category_entries( const std::string &category,
        const input_context &ctxt, std::vector<uilist_entry> &entries )
{
    if( category == "combat" ) {
        REGISTER_ACTION( ACTION_CYCLE_MOVE );
        REGISTER_ACTION( ACTION_RESET_MOVE );
        REGISTER_ACTION( ACTION_TOGGLE_RUN );
        REGISTER_ACTION( ACTION_TOGGLE_CROUCH );
        REGISTER_ACTION( ACTION_TOGGLE_PRONE );
        REGISTER_ACTION( ACTION_OPEN_MOVEMENT );
        REGISTER_ACTION( ACTION_FIRE );
        REGISTER_ACTION( ACTION_RELOAD_ITEM );
        REGISTER_ACTION( ACTION_RELOAD_WEAPON );
        REGISTER_ACTION( ACTION_RELOAD_WIELDED );
        REGISTER_ACTION( ACTION_CAST_SPELL );
        REGISTER_ACTION( ACTION_RECAST_SPELL );
        REGISTER_ACTION( ACTION_SELECT_FIRE_MODE );
        REGISTER_ACTION( ACTION_RELEASE_BOLT );
        REGISTER_ACTION( ACTION_SELECT_DEFAULT_AMMO );
        REGISTER_ACTION( ACTION_THROW );
        REGISTER_ACTION( ACTION_THROW_WIELDED );
        REGISTER_ACTION( ACTION_FIRE_BURST );
        REGISTER_ACTION( ACTION_FIRE_SWEEP );
        REGISTER_ACTION( ACTION_PICK_STYLE );
        REGISTER_ACTION( ACTION_ACTIVE_TECHNIQUE );
        REGISTER_ACTION( ACTION_TOGGLE_AUTO_TRAVEL_MODE );
        REGISTER_ACTION( ACTION_TOGGLE_SAFEMODE );
        REGISTER_ACTION( ACTION_TOGGLE_AUTOSAFE );
        REGISTER_ACTION( ACTION_IGNORE_ENEMY );
        REGISTER_ACTION( ACTION_TOGGLE_AUTO_FEATURES );
        REGISTER_ACTION( ACTION_TOGGLE_AUTO_PULP_BUTCHER );
        REGISTER_ACTION( ACTION_TOGGLE_AUTO_MINING );
        REGISTER_ACTION( ACTION_TOGGLE_AUTO_FORAGING );
    } else if( category == "craft" ) {
        REGISTER_ACTION( ACTION_CRAFT );
        REGISTER_ACTION( ACTION_RECRAFT );
        REGISTER_ACTION( ACTION_LONGCRAFT );
        REGISTER_ACTION( ACTION_CONSTRUCT );
        REGISTER_ACTION( ACTION_DISASSEMBLE );
    } else if( category == "info" ) {
        REGISTER_ACTION( ACTION_PL_INFO );
        REGISTER_ACTION( ACTION_MISSIONS );
        REGISTER_ACTION( ACTION_FACTIONS );
        REGISTER_ACTION( ACTION_MORALE );
        REGISTER_ACTION( ACTION_MEDICAL );
        REGISTER_ACTION( ACTION_BODYSTATUS );
        REGISTER_ACTION( ACTION_MESSAGES );
        REGISTER_ACTION( ACTION_DIARY );
    } else if( category == "misc" ) {
        REGISTER_ACTION( ACTION_WAIT );
        REGISTER_ACTION( ACTION_SLEEP );
        REGISTER_ACTION( ACTION_WORKOUT );
        REGISTER_ACTION( ACTION_BIONICS );
        REGISTER_ACTION( ACTION_MUTATIONS );
        REGISTER_ACTION( ACTION_CONTROL_VEHICLE );
        REGISTER_ACTION( ACTION_VEHICLE_TURNING_ASSIST );
        REGISTER_ACTION( ACTION_VEHICLE_SHIFT_DOWN );
        REGISTER_ACTION( ACTION_VEHICLE_SHIFT_UP );
        REGISTER_ACTION( ACTION_VEHICLE_GUIDANCE );
        REGISTER_ACTION( ACTION_ITEMACTION );
        REGISTER_ACTION( ACTION_TOGGLE_THIEF_MODE );
#if defined(TILES)
        if( use_tiles ) {
            REGISTER_ACTION( ACTION_ZOOM_OUT );
            REGISTER_ACTION( ACTION_ZOOM_IN );
        }
#endif
    }
}

#undef REGISTER_ACTION

action_id handle_action_menu( map &here )
{
    const input_context ctxt = get_default_mode_input_context();
    const std::vector<std::pair<action_id, int>> sorted_pairs =
                build_action_menu_weightings( here );

    std::string category = "back";

    while( true ) {
        std::vector<uilist_entry> entries;
        std::map<int, std::string> categories_by_int;
        int last_category = NUM_ACTIONS + 1;

        if( category == "back" ) {
            append_back_category_entries( ctxt, sorted_pairs, entries, categories_by_int, last_category );
        } else if( !append_world_inventory_category_entries( category, ctxt, entries ) ) {
            append_combat_misc_category_entries( category, ctxt, entries );
        }

        if( category != "back" ) {
            std::string msg = _( "Back" );
            msg += "…";
            entries.emplace_back( 2 * NUM_ACTIONS, true,
                                  hotkey_for_action( ACTION_ACTIONMENU, 1 ), msg );
        }

        std::string title = _( "Actions" );
        if( category != "back" ) {
            title += ": " + uppercase_first_letter( action_menu_category_name( category ) );
        }

        const int selection = query_action_menu_entries(
                                  title, entries, "gameplay.action_menu", _( "Actions" ) );

        if( selection < 0 || selection == NUM_ACTIONS ) {
            return ACTION_NULL;
        } else if( selection == 2 * NUM_ACTIONS ) {
            if( category != "back" ) {
                category = "back";
            } else {
                return ACTION_NULL;
            }
        } else if( selection > NUM_ACTIONS ) {
            category = categories_by_int[selection];
        } else {
            return static_cast<action_id>( selection );
        }
    }
}

action_id handle_main_menu()
{
    const input_context ctxt = get_default_mode_input_context();
    std::vector<uilist_entry> entries;

    const auto REGISTER_ACTION = [&]( action_id name, std::optional<char> kb = std::nullopt ) {
        std::optional<input_event> hotkey = hotkey_for_action( name, 1 );
        if( hotkey.has_value() || !kb.has_value() ) {
            entries.emplace_back( name, true, hotkey, ctxt.get_action_name( action_ident( name ) ) );
        } else {
            entries.emplace_back( name, true, kb.value(), ctxt.get_action_name( action_ident( name ) ) );
        }
    };

    REGISTER_ACTION( ACTION_HELP );

    entries.emplace_back( ACTION_KEYBINDINGS, true, std::nullopt,
                          ctxt.get_action_name( action_ident( ACTION_KEYBINDINGS ) ) );

    REGISTER_ACTION( ACTION_OPTIONS );
    REGISTER_ACTION( ACTION_TOGGLE_PANEL_ADM );
    REGISTER_ACTION( ACTION_AUTOPICKUP );
    REGISTER_ACTION( ACTION_AUTONOTES );
    REGISTER_ACTION( ACTION_SAFEMODE );
    REGISTER_ACTION( ACTION_DISTRACTION_MANAGER );
    REGISTER_ACTION( ACTION_COLOR );
    REGISTER_ACTION( ACTION_WORLD_MODS );
#ifdef MP_ENABLED
    if( !cata_mp::is_client_mode() && !cata_mp::is_server_mode() ) {
        REGISTER_ACTION( ACTION_COOP_SESSION );
    }
#endif
    REGISTER_ACTION( ACTION_ACTIONMENU );
#if defined(__ANDROID__)
    entries.emplace_back( ACTION_MANAGE_ANDROID_EXTRA_BUTTONS, true, std::nullopt,
                          android_ui_mode::is_new_ui_build() ?
                          _( "Customize Android HUD" ) : _( "Manage extra buttons" ) );
#endif
    REGISTER_ACTION( ACTION_QUICKSAVE );
    REGISTER_ACTION( ACTION_SAVE );
    REGISTER_ACTION( ACTION_SNAPSHOT_MENU );
    REGISTER_ACTION( ACTION_QUIT_TO_SNAPSHOT );
    if( hotkey_for_action( ACTION_DEBUG, 1, false ).has_value() ) {
        REGISTER_ACTION( ACTION_DEBUG, 'D' );
    }
    REGISTER_ACTION( ACTION_QUICKLOAD );

    entries.emplace_back( ACTION_EXPORT_BUG_REPORT_ARCHIVE, true, 'd',
                          _( "Export save archive for github bug report" ) );

    const int selection = query_action_menu_entries(
                              _( "MAIN MENU" ), entries,
                              "gameplay.main_menu", _( "MAIN MENU" ) );

    if( selection < 0 || selection >= NUM_ACTIONS ) {
        return ACTION_NULL;
    } else {
        return static_cast<action_id>( selection );
    }
}
