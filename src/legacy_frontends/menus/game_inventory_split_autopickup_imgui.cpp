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

namespace
{

#if defined(__ANDROID__)
struct adaptive_auto_pickup_row {
    int index = 0;
    std::string rule;
    bool active = true;
    bool exclude = false;
};

struct adaptive_auto_pickup_snapshot {
    std::string title;
    std::vector<std::string> tabs;
    std::vector<adaptive_auto_pickup_row> rows;
    int selected_tab = 0;
    int selected_row = 0;
    bool enabled = false;
    bool can_swap = false;
};

enum class adaptive_auto_pickup_action_type : int {
    select_tab,
    select_row,
    toggle_enabled,
    toggle_active,
    toggle_exclude,
    add,
    edit,
    remove,
    copy,
    move_up,
    move_down,
    swap_tab,
    close,
};

struct adaptive_auto_pickup_action {
    adaptive_auto_pickup_action_type type;
    int index = 0;
};

class adaptive_auto_pickup_ui : public cataimgui::window
{
    public:
        adaptive_auto_pickup_ui() : cataimgui::window(
                "Adaptive auto pickup",
                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
                ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                ImGuiWindowFlags_NoSavedSettings ) {}

        void set_snapshot( adaptive_auto_pickup_snapshot next ) {
            snapshot = std::move( next );
        }

        std::optional<adaptive_auto_pickup_action> take_action() {
            if( actions.empty() ) {
                return std::nullopt;
            }
            adaptive_auto_pickup_action result = actions.front();
            actions.pop_front();
            return result;
        }

    protected:
        cataimgui::bounds get_bounds() override {
            const cata::ui::profile profile = cata::ui::current_profile();
            return profile.is_touch() ? cataimgui::bounds{ 0.0F, 0.0F, 1.0F, 1.0F } :
                   cataimgui::bounds{ -1.0F, -1.0F, profile.page_width, profile.page_height };
        }

        void draw_controls() override {
            const ImVec2 window_pos = ImGui::GetWindowPos();
            const ImVec2 window_size = ImGui::GetWindowSize();
            const cata::ui::profile profile = cata::ui::current_profile();
            const float edge_padding = std::max( profile.frame_padding_x,
                                                 profile.item_spacing_x * 1.5F );
            const float footer_height = profile.row_wide;
            ImGui::GetWindowDrawList()->AddRectFilled(
                window_pos, ImVec2( window_pos.x + window_size.x, window_pos.y + window_size.y ),
                IM_COL32( 6, 9, 12, 255 ) );
            const bool scaled_font = profile.text_scale != 1.0F;
            if( scaled_font ) {
                cataimgui::PushGuiFontScaled( profile.text_scale );
            }
            ImGui::PushStyleVar( ImGuiStyleVar_FrameRounding, profile.corner_radius );
            ImGui::PushStyleVar(
                ImGuiStyleVar_FramePadding,
                ImVec2( profile.frame_padding_x, profile.frame_padding_y ) );
            ImGui::PushStyleVar(
                ImGuiStyleVar_ItemSpacing,
                ImVec2( profile.item_spacing_x, profile.item_spacing_y ) );
            ImGui::PushStyleVar(
                ImGuiStyleVar_WindowPadding,
                ImVec2( edge_padding, profile.frame_padding_y * 1.5F ) );
            ImGui::PushStyleColor( ImGuiCol_ChildBg, ImVec4( 0.035F, 0.050F, 0.062F, 1.0F ) );
            ImGui::PushStyleColor( ImGuiCol_Border, ImVec4( 0.22F, 0.36F, 0.40F, 0.78F ) );
            ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0.065F, 0.085F, 0.105F, 1.0F ) );
            ImGui::PushStyleColor( ImGuiCol_ButtonHovered, ImVec4( 0.10F, 0.28F, 0.31F, 1.0F ) );
            ImGui::PushStyleColor( ImGuiCol_ButtonActive, ImVec4( 0.13F, 0.39F, 0.42F, 1.0F ) );
            ImGui::PushStyleColor( ImGuiCol_Text, ImVec4( 0.90F, 0.94F, 0.95F, 1.0F ) );

            ImGui::TextUnformatted( snapshot.title.c_str() );
            ImGui::SameLine();
            const char *enabled_text = snapshot.enabled ? _( "Enabled" ) : _( "Disabled" );
            if( ImGui::Button( enabled_text,
                               ImVec2( profile.width_compact, profile.row_compact ) ) ) {
                actions.push_back( { adaptive_auto_pickup_action_type::toggle_enabled, 0 } );
            }
            draw_tabs();
            ImGui::Separator();
            draw_rows( footer_height );
            ImGui::Separator();
            draw_toolbar();

            ImGui::PopStyleColor( 6 );
            ImGui::PopStyleVar( 4 );
            if( scaled_font ) {
                cataimgui::PopGuiFontScaled();
            }
        }

    private:
        adaptive_auto_pickup_snapshot snapshot;
        std::deque<adaptive_auto_pickup_action> actions;
        bool dragging = false;
        ImVec2 drag_start;

        void draw_tabs() {
            const cata::ui::profile profile = cata::ui::current_profile();
            for( size_t index = 0; index < snapshot.tabs.size(); ++index ) {
                if( index > 0 ) {
                    ImGui::SameLine();
                }
                const bool selected = static_cast<int>( index ) == snapshot.selected_tab;
                if( selected ) {
                    ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0.08F, 0.30F, 0.34F, 1.0F ) );
                    ImGui::PushStyleColor( ImGuiCol_Border, ImVec4( 0.32F, 0.72F, 0.75F, 1.0F ) );
                }
                const std::string label = remove_color_tags( snapshot.tabs[index] ) +
                                          "###adaptive_auto_tab_" + std::to_string( index );
                if( ImGui::Button(
                        label.c_str(),
                        ImVec2( profile.width_normal, profile.row_compact ) ) && !selected ) {
                    actions.push_back( { adaptive_auto_pickup_action_type::select_tab,
                                         static_cast<int>( index ) } );
                }
                if( selected ) {
                    ImGui::PopStyleColor( 2 );
                }
            }
        }

        bool handle_drag() {
            const cata::ui::profile profile = cata::ui::current_profile();
            if( !profile.allow_swipe ) {
                return false;
            }
            ImGuiIO &io = ImGui::GetIO();
            if( ImGui::IsWindowHovered( ImGuiHoveredFlags_AllowWhenBlockedByActiveItem ) &&
                ImGui::IsMouseClicked( ImGuiMouseButton_Left ) ) {
                dragging = true;
                drag_start = io.MousePos;
            }
            if( !dragging ) {
                return false;
            }
            const ImVec2 distance( io.MousePos.x - drag_start.x, io.MousePos.y - drag_start.y );
            const bool moved = std::hypot( distance.x, distance.y ) >
                               profile.frame_padding_x;
            if( ImGui::IsMouseDown( ImGuiMouseButton_Left ) &&
                std::abs( distance.y ) > std::abs( distance.x ) ) {
                ImGui::SetScrollY( ImGui::GetScrollY() - io.MouseDelta.y );
            }
            if( ImGui::IsMouseReleased( ImGuiMouseButton_Left ) ) {
                dragging = false;
            }
            return moved;
        }

        void draw_rows( float footer_height ) {
            const cata::ui::profile profile = cata::ui::current_profile();
            if( ImGui::BeginChild( "##adaptive_auto_rows", ImVec2( 0.0F, -footer_height ),
                                   ImGuiChildFlags_Borders,
                                   ImGuiWindowFlags_AlwaysVerticalScrollbar ) ) {
                const bool suppress_click = handle_drag();
                if( ImGui::BeginTable( "##adaptive_auto_table", 4,
                                       ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV |
                                       ImGuiTableFlags_SizingStretchProp ) ) {
                    ImGui::TableSetupColumn( "#", ImGuiTableColumnFlags_WidthFixed,
                                             profile.minimum_target );
                    ImGui::TableSetupColumn( _( "Rules" ), ImGuiTableColumnFlags_WidthStretch, 0.62F );
                    ImGui::TableSetupColumn( _( "Active" ), ImGuiTableColumnFlags_WidthStretch, 0.18F );
                    ImGui::TableSetupColumn( _( "Inc/Exc" ), ImGuiTableColumnFlags_WidthStretch, 0.20F );
                    ImGui::TableHeadersRow();
                    for( const adaptive_auto_pickup_row &row : snapshot.rows ) {
                        ImGui::PushID( row.index );
                        ImGui::TableNextRow( ImGuiTableRowFlags_None, profile.row_normal );
                        ImGui::TableSetColumnIndex( 0 );
                        ImGui::Text( "%d", row.index + 1 );
                        ImGui::TableSetColumnIndex( 1 );
                        const bool selected = row.index == snapshot.selected_row;
                        const std::string rule_label = ( row.rule.empty() ? _( "<empty rule>" ) : row.rule ) +
                                                       "###adaptive_auto_rule";
                        if( ImGui::Selectable( rule_label.c_str(), selected,
                                               ImGuiSelectableFlags_None,
                                               ImVec2( 0.0F, profile.row_compact ) ) &&
                            !suppress_click ) {
                            actions.push_back( { adaptive_auto_pickup_action_type::select_row, row.index } );
                        }
                        ImGui::TableSetColumnIndex( 2 );
                        if( ImGui::Button( row.active ? _( "Enabled" ) : _( "Disabled" ),
                                           ImVec2( -1.0F, profile.row_compact ) ) &&
                            !suppress_click ) {
                            actions.push_back( { adaptive_auto_pickup_action_type::toggle_active, row.index } );
                        }
                        ImGui::TableSetColumnIndex( 3 );
                        if( ImGui::Button( row.exclude ? _( "Exclude" ) : _( "Include" ),
                                           ImVec2( -1.0F, profile.row_compact ) ) &&
                            !suppress_click ) {
                            actions.push_back( { adaptive_auto_pickup_action_type::toggle_exclude, row.index } );
                        }
                        ImGui::PopID();
                    }
                    ImGui::EndTable();
                }
            }
            ImGui::EndChild();
        }

        void draw_toolbar() {
            const cata::ui::profile profile = cata::ui::current_profile();
            const std::array<std::pair<adaptive_auto_pickup_action_type, const char *>, 8> buttons = {{
                    { adaptive_auto_pickup_action_type::add, _( "Add" ) },
                    { adaptive_auto_pickup_action_type::edit, _( "Edit" ) },
                    { adaptive_auto_pickup_action_type::remove, _( "Remove" ) },
                    { adaptive_auto_pickup_action_type::copy, _( "Copy" ) },
                    { adaptive_auto_pickup_action_type::move_up, _( "Up" ) },
                    { adaptive_auto_pickup_action_type::move_down, _( "Down" ) },
                    { adaptive_auto_pickup_action_type::swap_tab, _( "Move" ) },
                    { adaptive_auto_pickup_action_type::close, _( "Back" ) },
                }
            };
            const float width = std::max(
                                    1.0F,
                                    ( ImGui::GetContentRegionAvail().x -
                                      profile.item_spacing_x * ( buttons.size() - 1 ) ) /
                                    buttons.size() );
            for( size_t index = 0; index < buttons.size(); ++index ) {
                if( index > 0 ) {
                    ImGui::SameLine();
                }
                const bool disabled = snapshot.rows.empty() &&
                                      buttons[index].first != adaptive_auto_pickup_action_type::add &&
                                      buttons[index].first != adaptive_auto_pickup_action_type::close;
                if( disabled || ( buttons[index].first == adaptive_auto_pickup_action_type::swap_tab &&
                                  !snapshot.can_swap ) ) {
                    ImGui::BeginDisabled();
                }
                if( ImGui::Button( buttons[index].second,
                                   ImVec2( width, profile.row_normal ) ) ) {
                    actions.push_back( { buttons[index].first, snapshot.selected_row } );
                }
                if( disabled || ( buttons[index].first == adaptive_auto_pickup_action_type::swap_tab &&
                                  !snapshot.can_swap ) ) {
                    ImGui::EndDisabled();
                }
            }
        }
};
#endif

} // namespace

namespace auto_pickup
{

#if defined(__ANDROID__)
namespace
{

void edit_imgui_autopickup_rule( rule &target, bool &bStuffChanged )
{
    std::optional<std::string> value;
    if( ccb::legacy_frontends::menus::is_prompt_headless() ) {
        value = ccb::legacy_frontends::menus::prompt_text_imgui(
                    "auto_pickup::edit_rule_imgui", 60, target.sRule,
                    _( "Pickup Rule:" ), {}, {}, 120 );
    } else {
        value = android_native_ui::text_input(
                    _( "Pickup Rule:" ), target.sRule, 120 );
    }
    if( value && !value->empty() ) {
        target.sRule = wildcard_trim_rule( *value );
        bStuffChanged = true;
    }
}

adaptive_auto_pickup_snapshot build_autopickup_snapshot(
    const std::string &title, const std::vector<user_interface::tab> &tabs,
    size_t selected_tab, int selected_row )
{
    const rule_list &rules = tabs[selected_tab].new_rules;
    adaptive_auto_pickup_snapshot snapshot;
    snapshot.title = title;
    snapshot.selected_tab = static_cast<int>( selected_tab );
    snapshot.selected_row = selected_row;
    snapshot.enabled = get_option<bool>( "AUTO_PICKUP" );
    snapshot.can_swap = tabs.size() == 2 && !rules.empty();
    for( const user_interface::tab &entry : tabs ) {
        snapshot.tabs.push_back( entry.title );
    }
    for( size_t index = 0; index < rules.size(); ++index ) {
        snapshot.rows.push_back( { static_cast<int>( index ), rules[index].sRule,
                                   rules[index].bActive, rules[index].bExclude } );
    }
    return snapshot;
}

bool handle_autopickup_imgui_action(
    const adaptive_auto_pickup_action &ui_action,
    std::vector<user_interface::tab> &tabs,
    size_t &selected_tab, int &selected_row, bool &bStuffChanged )
{
    rule_list &rules = tabs[selected_tab].new_rules;
    switch( ui_action.type ) {
        case adaptive_auto_pickup_action_type::select_tab:
            selected_tab = std::clamp( ui_action.index, 0, static_cast<int>( tabs.size() ) - 1 );
            selected_row = 0;
            return true;
        case adaptive_auto_pickup_action_type::select_row:
            selected_row = ui_action.index;
            return true;
        case adaptive_auto_pickup_action_type::toggle_enabled:
            get_options().get_option( "AUTO_PICKUP" ).setNext();
            get_options().save();
            return true;
        case adaptive_auto_pickup_action_type::toggle_active:
            if( ui_action.index >= 0 && ui_action.index < static_cast<int>( rules.size() ) ) {
                rules[ui_action.index].bActive = !rules[ui_action.index].bActive;
                bStuffChanged = true;
            }
            return true;
        case adaptive_auto_pickup_action_type::toggle_exclude:
            if( ui_action.index >= 0 && ui_action.index < static_cast<int>( rules.size() ) ) {
                rules[ui_action.index].bExclude = !rules[ui_action.index].bExclude;
                bStuffChanged = true;
            }
            return true;
        case adaptive_auto_pickup_action_type::add: {
            rule new_rule( "", true, false );
            edit_imgui_autopickup_rule( new_rule, bStuffChanged );
            if( !new_rule.sRule.empty() ) {
                rules.push_back( std::move( new_rule ) );
                selected_row = static_cast<int>( rules.size() ) - 1;
            }
            return true;
        }
        case adaptive_auto_pickup_action_type::edit:
            if( !rules.empty() ) {
                edit_imgui_autopickup_rule( rules[selected_row], bStuffChanged );
            }
            return true;
        case adaptive_auto_pickup_action_type::remove:
            if( !rules.empty() ) {
                rules.erase( rules.begin() + selected_row );
                selected_row = std::max( 0, selected_row - 1 );
                bStuffChanged = true;
            }
            return true;
        case adaptive_auto_pickup_action_type::copy:
            if( !rules.empty() ) {
                rules.push_back( rules[selected_row] );
                selected_row = static_cast<int>( rules.size() ) - 1;
                bStuffChanged = true;
            }
            return true;
        case adaptive_auto_pickup_action_type::move_up:
            if( selected_row > 0 ) {
                std::swap( rules[selected_row], rules[selected_row - 1] );
                --selected_row;
                bStuffChanged = true;
            }
            return true;
        case adaptive_auto_pickup_action_type::move_down:
            if( selected_row + 1 < static_cast<int>( rules.size() ) ) {
                std::swap( rules[selected_row], rules[selected_row + 1] );
                ++selected_row;
                bStuffChanged = true;
            }
            return true;
        case adaptive_auto_pickup_action_type::swap_tab:
            if( tabs.size() == 2 && !rules.empty() ) {
                const size_t destination = ( selected_tab + 1 ) % 2;
                tabs[destination].new_rules.push_back( rules[selected_row] );
                rules.erase( rules.begin() + selected_row );
                selected_tab = destination;
                selected_row = static_cast<int>( tabs[selected_tab].new_rules.size() ) - 1;
                bStuffChanged = true;
            }
            return true;
        case adaptive_auto_pickup_action_type::close:
            return false;
    }
    return true;
}

} // namespace

void user_interface::show_imgui()
{
    if( ccb::legacy_frontends::menus::is_prompt_headless() ) {
        ccb::legacy_frontends::menus::notify_popup(
            "auto_pickup::user_interface_imgui", title );
        return;
    }
    size_t selected_tab = 0;
    int selected_row = 0;
    bStuffChanged = false;
    adaptive_auto_pickup_ui viewer;
    input_context ctxt( "AUTO_PICKUP" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "SELECT" );
    ctxt.register_action( "MOUSE_MOVE" );

    while( true ) {
        const rule_list &rules = tabs[selected_tab].new_rules;
        selected_row = rules.empty() ? 0 : std::clamp( selected_row, 0, static_cast<int>( rules.size() ) - 1 );
        viewer.set_snapshot( build_autopickup_snapshot( title, tabs, selected_tab, selected_row ) );
        ui_manager::redraw();

        const std::optional<adaptive_auto_pickup_action> ui_action = viewer.take_action();
        if( !ui_action ) {
            if( ctxt.handle_input() == "QUIT" ) {
                break;
            }
            continue;
        }
        if( !handle_autopickup_imgui_action( *ui_action, tabs, selected_tab, selected_row, bStuffChanged ) ) {
            break;
        }
    }

    if( !bStuffChanged ) {
        return;
    }
    const std::string save_msg = _( "Save changes?" );
    if( !ccb::legacy_frontends::menus::confirm_yn(
            "auto_pickup::save_changes_imgui", save_msg ) ) {
        bStuffChanged = false;
        return;
    }
    for( tab &entry : tabs ) {
        entry.rules.get() = entry.new_rules;
    }
}
#endif

void player_settings::show()
{
    user_interface ui;

    Character &player_character = get_player_character();
    ui.title = _( "Auto pickup manager" );
    ui.tabs.emplace_back( _( "[<Global>]" ), global_rules );
    if( !player_character.identity().name.empty() ) {
        ui.tabs.emplace_back( _( "[<Character>]" ), character_rules );
    }

    ui.show();

    if( !ui.bStuffChanged ) {
        return;
    }

    save_global();
    if( !player_character.identity().name.empty() ) {
        save_character( player_character.world() );
    }
    invalidate();
}

void npc_settings::show( const std::string &name )
{
    user_interface ui;
    ui.title = string_format( _( "Pickup rules for %s" ), name );
    ui.tabs.emplace_back( name, rules );
    ui.show();
    // Don't need to save the rules here, it will be save along with the NPC object itself.
    if( !ui.bStuffChanged ) {
        return;
    }
    invalidate();
}

} // namespace auto_pickup
