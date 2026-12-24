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
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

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
#include "domains/systems/json_loader.h"
#include "domains/systems/path_info.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_equipment.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_inventory_activity.h"
#include "session/multiplayer/mp_unload.h"
#include "domains/creatures/mtype.h"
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

namespace
{

std::vector<item_pocket::favorite_settings> load_pocket_presets()
{
    std::vector<item_pocket::favorite_settings> presets;
    cata_path file = PATH_INFO::pocket_presets();
    std::ifstream fin( file.get_unrelative_path(), std::ifstream::in | std::ifstream::binary );
    if( fin.good() ) {
        try {
            JsonValue jsin = json_loader::from_path( file );
            for( JsonObject jo : jsin.get_array() ) {
                item_pocket::favorite_settings preset;
                preset.deserialize( jo );
                presets.emplace_back( std::move( preset ) );
            }
        } catch( const JsonError &e ) {
            debugmsg( "Error while loading pocket presets: %s", e.what() );
        }
    }
    return presets;
}

void save_pocket_presets( const std::vector<item_pocket::favorite_settings> &presets )
{
    cata_path file = PATH_INFO::pocket_presets();
    write_to_file( file, [&]( std::ostream & fout ) {
        JsonOut jout( fout, true );
        jout.start_array();
        for( const item_pocket::favorite_settings &preset : presets ) {
            preset.serialize( jout );
        }
        jout.end_array();
    }, _( "pocket preset configuration" ) );
}

std::vector<item_pocket::favorite_settings>::iterator find_pocket_preset(
    std::vector<item_pocket::favorite_settings> &presets, const std::string &name )
{
    return std::find_if( presets.begin(), presets.end(),
    [&name]( const item_pocket::favorite_settings & preset ) {
        return preset.get_preset_name().value() == name;
    } );
}

static int resolve_headless_choice_local( const std::optional<int> &chosen,
        const std::vector<ccb::core::ui_prompt_option> &options )
{
    if( !chosen.has_value() ) {
        return UILIST_CANCEL;
    }
    const bool valid = std::any_of( options.begin(),
    options.end(), [&chosen]( const ccb::core::ui_prompt_option & opt ) {
        return opt.enabled && opt.retval == *chosen;
    } );
    return valid ? *chosen : UILIST_CANCEL;
}

int choose_pocket_list_option(
    const std::string &hook_id, const std::string &prompt_title,
    const std::vector<std::string> &ids, const std::vector<std::string> &labels )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( labels.size() );
        for( size_t idx = 0; idx < labels.size(); ++idx ) {
            options.push_back( {
                static_cast<int>( idx ),
                idx < ids.size() ? ids[idx] : std::to_string( idx ),
                labels[idx],
                true
            } );
        }
        return resolve_headless_choice_local(
                   ccb::core::try_headless_choose( hook_id, prompt_title, options, true ),
                   options );
    }
    uilist selector_menu;
    if( !prompt_title.empty() ) {
        selector_menu.title = prompt_title;
    }
    for( const std::string &label : labels ) {
        selector_menu.addentry( label );
    }
    selector_menu.query();
    return selector_menu.ret;
}

} // namespace

namespace ccb::legacy_frontends::menus::game_inv_detail
{

void handle_fav_priority( item_pocket *selected_pocket )
{
    const std::string prompt_title = _( "Enter Priority" );
    if( ccb::core::has_active_ui_prompt_hook() ) {
        if( const std::optional<double> val = ccb::core::try_headless_number_input(
                "item_contents::fav_priority", prompt_title,
                static_cast<double>( selected_pocket->settings.priority() ) ) ) {
            selected_pocket->settings.set_priority( static_cast<int>( *val ) );
            selected_pocket->settings.set_was_edited();
        }
        return;
    }
    number_input_popup<int> popup( 34, selected_pocket->settings.priority(), prompt_title );
    const int ret = popup.query();
    if( !popup.cancelled() ) {
        selected_pocket->settings.set_priority( ret );
        selected_pocket->settings.set_was_edited();
    }
}

void handle_fav_item( item_pocket *selected_pocket, bool whitelist )
{
    const std::string remove_prefix = "<color_light_red>-</color> ";
    const std::string add_prefix = "<color_green>+</color> ";
    const cata::flat_set<itype_id> &listed_itypes = whitelist
            ? selected_pocket->settings.get_item_whitelist()
            : selected_pocket->settings.get_item_blacklist();
    const std::string prompt_title = _( "Select an item from nearby" );
    std::vector<std::pair<itype_id, std::string>> listed_names;
    std::vector<std::pair<itype_id, std::string>> nearby_names;
    ccb::internal::item_sub_split::collect_nearby_pocket_item_names(
        selected_pocket, listed_itypes, listed_names, nearby_names, get_player_character() );
    if( listed_names.empty() && nearby_names.empty() ) {
        const std::string msg = _( "No nearby items would fit here." );
        if( ccb::core::try_headless_notify_popup( "item_contents::fav_item", msg ) ) {
            add_msg( m_info, "%s", msg );
        } else {
            popup( msg, PF_GET_KEY );
        }
        return;
    }
    std::vector<std::string> ids;
    std::vector<std::string> labels;
    ids.reserve( listed_names.size() + nearby_names.size() );
    labels.reserve( listed_names.size() + nearby_names.size() );
    for( const std::pair<itype_id, std::string> &it : listed_names ) {
        ids.push_back( it.first.str() );
        labels.push_back( remove_prefix + it.second );
    }
    for( const std::pair<itype_id, std::string> &it : nearby_names ) {
        ids.push_back( it.first.str() );
        labels.push_back( add_prefix + it.second );
    }
    const int selected = choose_pocket_list_option( "item_contents::fav_item", prompt_title, ids,
                         labels );
    if( selected < 0 || static_cast<size_t>( selected ) >= ids.size() ) {
        return;
    }
    const size_t idx = static_cast<size_t>( selected );
    const itype_id selected_id = idx < listed_names.size()
                                 ? listed_names[idx].first
                                 : nearby_names[idx - listed_names.size()].first;
    if( !selected_id.is_null() ) {
        if( whitelist ) {
            selected_pocket->settings.whitelist_item( selected_id );
        } else {
            selected_pocket->settings.blacklist_item( selected_id );
        }
        selected_pocket->settings.set_was_edited();
    }
}

void handle_fav_category( item_pocket *selected_pocket, bool whitelist )
{
    const std::string remove_prefix = "<color_light_red>-</color> ";
    const std::string add_prefix = "<color_green>+</color> ";
    const cata::flat_set<item_category_id> &listed_cat = whitelist
            ? selected_pocket->settings.get_category_whitelist()
            : selected_pocket->settings.get_category_blacklist();
    const std::vector<item_category> all_cat =
        ccb::internal::item_sub_split::sorted_pocket_categories( listed_cat );
    std::vector<std::string> ids;
    std::vector<std::string> labels;
    ids.reserve( all_cat.size() );
    labels.reserve( all_cat.size() );
    for( const item_category &cat : all_cat ) {
        ids.push_back( cat.get_id().str() );
        labels.push_back( ( listed_cat.count( cat.get_id() ) ? remove_prefix : add_prefix ) +
                          cat.name_header() );
    }
    const int selected_ret = choose_pocket_list_option( "item_contents::fav_category", std::string(),
                             ids, labels );
    if( selected_ret >= 0 && static_cast<size_t>( selected_ret ) < all_cat.size() ) {
        const item_category_id id( all_cat.at( selected_ret ).get_id() );
        if( whitelist ) {
            selected_pocket->settings.whitelist_category( id );
        } else {
            selected_pocket->settings.blacklist_category( id );
        }
        selected_pocket->settings.set_was_edited();
    }
}

void handle_fav_save_preset( item_pocket *selected_pocket )
{
    const std::string prompt_title = _( "Enter a preset name:" );
    const std::string default_name = selected_pocket->settings.get_preset_name().value_or( "" );
    std::optional<std::string> entered_name;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        entered_name = ccb::core::try_headless_text_input(
                           "item_contents::fav_save_preset", prompt_title, default_name );
    } else {
        string_input_popup_imgui popup( 34, default_name, prompt_title );
        const std::string &rval = popup.query();
        if( !popup.cancelled() ) {
            entered_name = rval;
        }
    }
    if( !entered_name.has_value() ) {
        return;
    }
    const std::string &rval = *entered_name;
    std::vector<item_pocket::favorite_settings> presets = load_pocket_presets();
    const auto existing = find_pocket_preset( presets, rval );
    if( existing != presets.end() ) {
        const std::string overwrite_msg = _( "Preset already exists, overwrite?" );
        const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                            "item_contents::fav_save_preset_overwrite", overwrite_msg );
        if( !( ans ? *ans : query_yn( overwrite_msg ) ) ) {
            return;
        }
        presets.erase( existing );
    }
    selected_pocket->settings.set_preset_name( rval );
    presets.emplace_back( selected_pocket->settings );
    save_pocket_presets( presets );
}

void handle_fav_apply_or_del_preset( item_pocket *selected_pocket, bool delete_mode )
{
    std::vector<item_pocket::favorite_settings> presets = load_pocket_presets();
    std::vector<std::string> names;
    names.reserve( presets.size() );
    for( const item_pocket::favorite_settings &preset : presets ) {
        names.push_back( preset.get_preset_name().value() );
    }
    const std::string hook = delete_mode ? "item_contents::fav_del_preset" :
                             "item_contents::fav_apply_preset";
    const std::string title = delete_mode ? std::string() : _( "Select a preset" );
    const int selected_ret = choose_pocket_list_option( hook, title, names, names );
    if( selected_ret < 0 || static_cast<size_t>( selected_ret ) >= presets.size() ) {
        return;
    }
    if( !delete_mode ) {
        selected_pocket->settings = presets[selected_ret];
        return;
    }
    const std::string msg = string_format(
                                _( "Are you sure you wish to delete preset %s?" ),
                                presets[selected_ret].get_preset_name().value() );
    const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                        "item_contents::fav_del_preset_confirm", msg );
    if( ans ? *ans : query_yn( msg ) ) {
        presets.erase( presets.begin() + selected_ret );
        save_pocket_presets( presets );
    }
}

bool handle_fav_context_menu( const input_context &ctxt,
                              const std::function<bool( const input_event & )> &dispatch )
{
    static const std::array<std::string, 13> fav_actions = {
        "FAV_MOVE_ITEM", "FAV_ITEM", "FAV_CATEGORY", "FAV_WHITELIST", "FAV_BLACKLIST",
        "FAV_PRIORITY", "FAV_AUTO_PICKUP", "FAV_AUTO_UNLOAD", "FAV_SAVE_PRESET",
        "FAV_APPLY_PRESET", "FAV_DEL_PRESET", "FAV_WHITELIST_CONTENTS", "FAV_CLEAR"
    };
    const std::string prompt_title = _( "Action to take on this pocket" );
    int cmenu_ret = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<std::string> ids( fav_actions.begin(), fav_actions.end() );
        std::vector<std::string> labels;
        labels.reserve( fav_actions.size() );
        for( const std::string &act : fav_actions ) {
            labels.push_back( ctxt.get_action_name( act ) );
        }
        cmenu_ret = choose_pocket_list_option( "item_contents::fav_context_menu", prompt_title, ids,
                                               labels );
    } else {
        uilist cmenu( prompt_title, {} );
        for( size_t idx = 0; idx < fav_actions.size(); ++idx ) {
            cmenu.addentry( static_cast<int>( idx ), true,
                            inp_mngr.get_first_char_for_action( fav_actions[idx], "INVENTORY" ),
                            ctxt.get_action_name( fav_actions[idx] ) );
        }
        cmenu.query();
        cmenu_ret = cmenu.ret;
    }
    if( cmenu_ret < 0 || static_cast<size_t>( cmenu_ret ) >= fav_actions.size() ) {
        return true;
    }
    const std::vector<input_event> evlist =
        inp_mngr.get_input_for_action( fav_actions[cmenu_ret], "INVENTORY" );
    if( !evlist.empty() ) {
        return dispatch( evlist.front() );
    }
    return true;
}

} // namespace ccb::legacy_frontends::menus::game_inv_detail
