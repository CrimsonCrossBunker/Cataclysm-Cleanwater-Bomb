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
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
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
static const bionic_id bio_painkiller( "bio_painkiller" );
static const json_character_flag json_flag_MANUAL_CBM_INSTALLATION( "MANUAL_CBM_INSTALLATION" );
static const json_character_flag json_flag_PAIN_IMMUNE( "PAIN_IMMUNE" );

static const quality_id qual_ANESTHESIA( "ANESTHESIA" );

static const requirement_id requirement_data_anesthetic( "anesthetic" );

static const trait_id trait_DEBUG_BIONICS( "DEBUG_BIONICS" );

using ccb::legacy_frontends::menus::game_inv_detail::inv_internal;

namespace
{
class smokable_selector_preset : public inventory_selector_preset
{
    public:
        bool is_shown( const item_location &location ) const override {
            return !ccb::domains::items::rotten( *( location ) ) &&
                   ccb::domains::items::is_smokable( *( location ) );
        }
};
} // namespace

drop_locations game_menus::inv::smoke_food( Character &you, units::volume total_capacity,
        units::volume used_capacity )
{
    const smokable_selector_preset preset;

    auto make_raw_stats = [ &total_capacity, &used_capacity ]
    ( const std::vector<std::pair<item_location, int>> &locs ) {
        units::volume added_volume = 0_ml;
        for( std::pair<item_location, int> loc : locs ) {
            added_volume += loc.first->volume() * loc.second / loc.first->count();
        }
        std::string volume_caption = string_format( _( "Volume (%s):" ), volume_units_abbr() );
        return inventory_selector::convert_stats_to_header_stats( inventory_selector::stats{
            {
                display_stat( volume_caption,
                              units::to_milliliter( used_capacity + added_volume ),
                              units::to_milliliter( total_capacity ), []( int v )
                {
                    return format_volume( units::from_milliliter( v ) );
                } )
            }
        } );
    };

    inventory_multiselector smoke_s( you, preset, _( "FOOD TO SMOKE" ), make_raw_stats );

    smoke_s.add_nearby_items( pickup_range );
    smoke_s.add_character_items( you );

    smoke_s.set_title( _( "Insert food into smoking rack" ) );
    smoke_s.set_hint( _( "To select items, type a number before selecting." ) );
    smoke_s.set_invlet_type( inventory_selector::selector_invlet_type::SELECTOR_INVLET_ALPHA );

    if( smoke_s.empty() ) {
        popup( std::string( _( "You don't have any food that can be smoked." ) ), PF_GET_KEY );
        return drop_locations();
    }

    return smoke_s.execute();
}

namespace game_menus::inv
{

class compare_item_menu : public cataimgui::window
{
    public:
        compare_item_menu( const item &first, const item &second, const std::string &confirm_message = "" );
        bool show();

    protected:
        void draw_controls() override;
        cataimgui::bounds get_bounds() override;

    private:
        item first;
        item second;
        const std::string confirm_message;
        input_context ctxt;
        std::vector<iteminfo> first_info;
        std::vector<iteminfo> second_info;
        cataimgui::scroll s = cataimgui::scroll::none;
};

} // namespace game_menus::inv

game_menus::inv::compare_item_menu::compare_item_menu( const item &first, const item &second,
        const std::string &confirm_message ) :
    cataimgui::window( "compare", ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                       ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoNavInputs ),
    first( first ),
    second( second ),
    confirm_message( confirm_message )
{
    touch_scrollable = true;
    ctxt.register_action( "HELP_KEYBINDINGS" );
    if( !confirm_message.empty() ) {
        ctxt.register_action( "CONFIRM" );
    }
    ctxt.register_action( "QUIT" );
    ctxt.register_navigate_ui_list();
    ctxt.set_timeout( 10 );

    // todo: regen info when toggling language?
    const ccb::sim::WorldRuntime *const wr = g != nullptr ? &g->runtime() : nullptr;
    ccb::domains::items::info( first, true, first_info, wr );
    ccb::domains::items::info( second, true, second_info, wr );
}

static void draw_column( const std::string &label, const ImVec2 &size, const item &it,
                         std::vector<iteminfo> &first, std::vector<iteminfo> &second, cataimgui::scroll &s )
{
    if( ImGui::BeginChild( label.c_str(), size ) ) {
        cataimgui::TextColoredParagraph( c_light_gray, it.tname() );
        ImGui::NewLine();
        if( it.tname().find( it.type_name() ) == std::string::npos ) {
            cataimgui::TextColoredParagraph( c_light_gray, it.type_name() );
            ImGui::NewLine();
        }
        ImGui::NewLine();
        cataimgui::set_scroll( s );
        display_item_info( first, second );
    }
    ImGui::EndChild();
}

void game_menus::inv::compare_item_menu::draw_controls()
{
    float half_width = ImGui::GetContentRegionAvail().x / 2;
    float height = ImGui::GetContentRegionAvail().y;
    ImGuiStyle &style = ImGui::GetStyle();
    float spacing_x = style.ItemSpacing.x;
    float top_y = ImGui::GetCursorPosY();
    float confirm_height = confirm_message.empty() ? 0.f : ImGui::GetFrameHeightWithSpacing();

    // cataimgui::set_scroll resets scroll, so we need a copy for parallel scrolling
    // not ideal, but this is such a special use case it's probably not worth changing
    // todo: also synchronize scrolling when using mouse wheel/dragging scroll bar?
    cataimgui::scroll s_copy = s;

    draw_column( "compare_left", ImVec2( half_width - spacing_x, height - confirm_height ), first,
                 first_info, second_info, s );
    ImGui::SetCursorPos( { half_width + spacing_x, top_y } );
    draw_column( "compare_right", ImVec2( half_width - spacing_x, height - confirm_height ), second,
                 second_info, first_info, s_copy );

    if( !confirm_message.empty() ) {
        ImGui::AlignTextToFramePadding();
        cataimgui::TextColoredParagraph( c_white, confirm_message );
        // todo: spacing should be part of paragraph so it behaves the same as other elements
        ImGui::Spacing();
        ImGui::SameLine();
        action_button( "CONFIRM", ctxt.get_button_text( "CONFIRM" ) );
        ImGui::SameLine();
        action_button( "QUIT", ctxt.get_button_text( "QUIT" ) );
    }
}

cataimgui::bounds game_menus::inv::compare_item_menu::get_bounds()
{
    return { 0.f, 0.f, ImGui::GetMainViewport()->Size.x, ImGui::GetMainViewport()->Size.y };
}

bool game_menus::inv::compare_item_menu::show()
{
    while( true ) {
        ui_manager::redraw();

        std::string action = has_button_action() ? get_button_action() : ctxt.handle_input();

        if( action == "UP" ) {
            s = cataimgui::scroll::line_up;
        } else if( action == "DOWN" ) {
            s = cataimgui::scroll::line_down;
        } else if( action == "PAGE_UP" ) {
            s = cataimgui::scroll::page_up;
        } else if( action == "PAGE_DOWN" ) {
            s = cataimgui::scroll::page_down;
        } else if( action == "HOME" ) {
            s = cataimgui::scroll::begin;
        } else if( action == "END" ) {
            s = cataimgui::scroll::end;
        } else if( action == "CONFIRM" ) {
            return true;
        } else if( action == "QUIT" ) {
            return false;
        }
    }

    return false;
}

bool game_menus::inv::confirm_compare_items( const item &first, const item &second,
        const std::string &confirm_message )
{
    return compare_item_menu( first, second, confirm_message ).show();
}

void game_menus::inv::compare( const std::optional<tripoint_rel_ms> &offset )
{
    avatar &you = get_avatar();
    you.inventory_state().inv->restack( you );

    inventory_compare_selector inv_s( you );

    inv_s.add_character_items( you );
    inv_s.set_title( _( "Compare" ) );
    inv_s.set_hint( _( "Select two items to compare them." ) );

    if( offset ) {
        inv_s.add_map_items( you.pos_bub() + *offset );
        inv_s.add_vehicle_items( you.pos_bub() + *offset );
    } else {
        inv_s.add_nearby_items();
    }

    if( inv_s.empty() ) {
        popup( std::string( _( "There are no items to compare." ) ), PF_GET_KEY );
        return;
    }

    do {
        const auto to_compare = inv_s.execute();

        if( to_compare.first == nullptr || to_compare.second == nullptr ) {
            break;
        }

        compare_item_menu menu( *to_compare.first, *to_compare.second );
        menu.show();
    } while( true );
}

void game_menus::inv::reassign_letter( item &it )
{
    avatar &you = get_avatar();
    while( true ) {
        const int invlet = popup_getkey(
                               _( "Enter new letter.  Press SPACE to clear a manually-assigned letter, ESCAPE to cancel." ) );

        if( invlet == KEY_ESCAPE ) {
            break;
        } else if( invlet == ' ' ) {
            ccb::domains::character::reassign_item( you,  it, 0 );
            const std::string auto_setting = get_option<std::string>( "AUTO_INV_ASSIGN" );
            if( auto_setting == "enabled" || ( auto_setting == "favorites" && it.is_favorite ) ) {
                popup_getkey(
                    _( "Note: The Auto Inventory Letters setting might still reassign a letter to this item.\n"
                       "If this is undesired, you may wish to change the setting in Options." ) );
            }
            break;
        } else if( inv_chars.valid( invlet ) ) {
            ccb::domains::character::reassign_item( you,  it, invlet );
            break;
        }
    }
}

void game_menus::inv::swap_letters()
{
    avatar &you = get_avatar();
    you.inventory_state().inv->restack( you );

    inventory_pick_selector inv_s( you );

    inv_s.add_character_items( you );
    inv_s.set_title( _( "Swap Inventory Letters" ) );
    inv_s.set_display_stats( false );

    if( inv_s.empty() ) {
        popup( std::string( _( "Your inventory is empty." ) ), PF_GET_KEY );
        return;
    }

    while( true ) {
        const std::string invlets = colorize_symbols( inv_chars.get_allowed_chars(),
        [ &you ]( const std::string::value_type & elem ) {
            if( you.inventory_state().inv->assigned_invlet.count( elem ) ) {
                return c_yellow;
            } else if( ccb::domains::character::invlet_to_item( you,  elem ) != nullptr ) {
                return c_white;
            } else {
                return c_dark_gray;
            }
        } );

        inv_s.set_hint( invlets );

        item_location loc = inv_s.execute();

        if( !loc ) {
            break;
        }

        reassign_letter( *loc );
    }
}

static item_location autodoc_internal( Character &you, Character &patient,
                                       const inventory_selector_preset &preset, int radius, bool surgeon = false )
{
    inventory_pick_selector inv_s( you, preset );
    std::string hint;
    int drug_count = 0;

    if( !surgeon ) { //surgeon use their own anesthetic, player just need money
        if( patient.has_flag( json_flag_PAIN_IMMUNE ) ) {
            hint = _( "<color_yellow>Patient has deadened nerves.  Anesthesia unneeded.</color>" );
        } else if( patient.has_bionic( bio_painkiller ) ) {
            hint = _( "<color_yellow>Patient has Sensory Dulling CBM installed.  Anesthesia unneeded.</color>" );
        } else {
            const temp_crafting_inventory &crafting_inv = you.crafting_inventory();
            std::vector<const item *> a_filter = crafting_inv.items_with( []( const item & it ) {
                return it.has_quality( qual_ANESTHESIA );
            } );
            for( const item *anesthesia_item : a_filter ) {
                if( anesthesia_item->ammo_remaining( ) >= 1 ) {
                    drug_count += anesthesia_item->ammo_remaining( );
                }
            }
            hint = string_format( _( "<color_yellow>Available anesthetic: %i mL</color>" ), drug_count );
        }
    }

    std::vector<const item *> install_programs = patient.crafting_inventory().items_with( [](
                const item & it ) -> bool { return it.has_flag( flag_BIONIC_INSTALLATION_DATA ); } );

    if( !install_programs.empty() ) {
        hint += string_format(
                    _( "\n<color_light_green>Found bionic installation data.  Affected CBMs are marked with an asterisk.</color>" ) );
    }

    inv_s.set_title( string_format( _( "Bionic installation patient: %s" ), patient.get_name() ) );

    inv_s.set_hint( hint );
    inv_s.set_display_stats( false );

    do {
        you.inventory_state().inv->restack( you );

        inv_s.clear_items();
        inv_s.add_character_items( you );
        if( you.getID() != patient.getID() ) {
            inv_s.add_character_items( patient );
        }
        inv_s.add_nearby_items( radius );

        if( inv_s.empty() ) {
            popup( _( "You don't have any bionics to install." ), PF_GET_KEY );
            return item_location();
        }

        item_location location = inv_s.execute();

        return location;

    } while( true );
}

namespace
{
// Menu used by Autodoc when installing a bionic
class bionic_install_preset: public inventory_selector_preset
{
    public:
        bionic_install_preset( Character &you, Character &patient ) :
            you( you ), pa( patient ) {
            append_cell( [ this ]( const item_location & loc ) {
                return get_failure_chance( loc );
            }, _( "FAILURE CHANCE" ) );

            append_cell( [ this ]( const item_location & loc ) {
                return get_operation_duration( loc );
            }, _( "OPERATION DURATION" ) );

            append_cell( [this]( const item_location & loc ) {
                return get_anesth_amount( loc );
            }, _( "ANESTHETIC REQUIRED" ) );
        }

        bool is_shown( const item_location &loc ) const override {
            return ccb::domains::items::is_bionic( *( loc ) );
        }

        std::string get_denial( const item_location &loc ) const override {

            const ret_val<void> installable = ccb::domains::character::is_installable( pa,  loc.get_item(),
                                              true );
            if( installable.success() &&
                !ccb::domains::character::has_enough_anesth( you,  *loc.get_item()->type, pa ) ) {
                const int weight = units::to_kilogram( ccb::domains::character::bodyweight( pa ) ) / 10;
                const int duration = loc.get_item()->type->bionic->difficulty * 2;
                const requirement_data req_anesth = *requirement_data_anesthetic *
                                                    duration * weight;
                return string_format( _( "%i mL" ), req_anesth.get_tools().front().front().count );
            } else if( !installable.success() ) {
                return installable.str();
            }

            return std::string();
        }

    protected:
        Character &you;
        Character &pa;

    private:
        // Returns a formatted string of how long the operation will take.
        std::string get_operation_duration( const item_location &loc ) {
            const int difficulty = loc.get_item()->type->bionic->difficulty;
            // 20 minutes per bionic difficulty.
            return to_string( time_duration::from_minutes( difficulty * 20 ) );
        }

        // Failure chance for bionic install. Combines multiple other functions together.
        std::string get_failure_chance( const item_location &loc ) {

            const int difficulty = loc.get_item()->type->bionic->difficulty;
            int chance_of_failure = 100;
            Character &installer = you;

            std::vector<const item *> install_programs = you.crafting_inventory().items_with( [loc](
                        const item & it ) -> bool { return it.typeId() == loc.get_item()->type->bionic->installation_data; } );

            const bool has_install_program = !install_programs.empty();

            if( get_player_character().has_trait( trait_DEBUG_BIONICS ) ||
                get_player_character().has_flag( json_flag_MANUAL_CBM_INSTALLATION ) ) {
                chance_of_failure = 0;
            } else {
                chance_of_failure = 100 - bionic_success_chance( true, has_install_program ? 10 : -1, difficulty,
                                    installer );
            }

            return string_format( has_install_program ? _( "<color_white>*</color> %i%%" ) : _( "%i%%" ),
                                  chance_of_failure );
        }

        std::string get_anesth_amount( const item_location &loc ) {

            const int weight = units::to_kilogram( ccb::domains::character::bodyweight( pa ) ) / 10;
            const int duration = loc.get_item()->type->bionic->difficulty * 2;
            const requirement_data req_anesth = *requirement_data_anesthetic *
                                                duration * weight;
            int count = 0;
            if( !req_anesth.get_tools().empty() && !req_anesth.get_tools().front().empty() ) {
                count = req_anesth.get_tools().front().front().count;
            }
            return string_format( _( "%i mL" ), count );
        }
};

// Menu used by surgeon when installing a bionic
class bionic_install_surgeon_preset : public inventory_selector_preset
{
    public:
        bionic_install_surgeon_preset( Character &you, Character &patient ) :
            you( you ), pa( patient ) {
            append_cell( [this]( const item_location & loc ) {
                return get_failure_chance( loc );
            }, _( "FAILURE CHANCE" ) );

            append_cell( [this]( const item_location & loc ) {
                return get_operation_duration( loc );
            }, _( "OPERATION DURATION" ) );

            append_cell( [this]( const item_location & loc ) {
                return get_money_amount( loc );
            }, _( "PRICE" ) );
        }

        bool is_shown( const item_location &loc ) const override {
            return ( loc->is_owned_by( you ) || loc->is_owned_by( pa ) ) &&
                   ccb::domains::items::is_bionic( *( loc ) );
        }

        std::string get_denial( const item_location &loc ) const override {
            if( you.is_npc() ) {
                int const price = npc_trading::bionic_install_price( you, pa, loc );
                ret_val<void> const refusal =
                    you.as_npc()->wants_to_sell( loc, price );
                if( !refusal.success() ) {
                    std::string refused_text = refusal.str();
                    parse_tags( refused_text, you, pa );
                    return refused_text;
                }
            }
            const ret_val<void> installable = ccb::domains::character::is_installable( pa,  loc.get_item(),
                                              false );
            return installable.str();
        }

    protected:
        Character &you;
        Character &pa;

    private:
        // Returns a formatted string of how long the operation will take.
        std::string get_operation_duration( const item_location &loc ) {
            const int difficulty = loc.get_item()->type->bionic->difficulty;
            // 20 minutes per bionic difficulty.
            return to_string( time_duration::from_minutes( difficulty * 20 ) );
        }

        // Failure chance for bionic install. Combines multiple other functions together.
        std::string get_failure_chance( const item_location &loc ) {

            const int difficulty = loc.get_item()->type->bionic->difficulty;
            int chance_of_failure = 100;
            Character &installer = you;

            if( get_player_character().has_trait( trait_DEBUG_BIONICS ) ||
                get_player_character().has_flag( json_flag_MANUAL_CBM_INSTALLATION ) ) {
                chance_of_failure = 0;
            } else {
                chance_of_failure = 100 - bionic_success_chance( true, 20, difficulty, installer );
            }

            return string_format( _( "%i%%" ), chance_of_failure );
        }

        std::string get_money_amount( const item_location &loc ) {
            return format_money( npc_trading::bionic_install_price( you, pa, loc ) );
        }
};
} // namespace

item_location game_menus::inv::install_bionic( Character &installer, Character &patron,
        Character &patient, bool surgeon )
{
    if( surgeon ) {
        return autodoc_internal( patron, patient, bionic_install_surgeon_preset( installer, patient ), 5,
                                 surgeon );
    } else {
        return autodoc_internal( patron, patient, bionic_install_preset( installer, patient ), 5 );
    }

}

namespace
{
class change_sprite_inventory_preset: public inventory_selector_preset
{
    public:
        explicit change_sprite_inventory_preset( Character &pl ) :
            you( pl ) {
            append_cell( []( const item_location & loc ) -> std::string {
                if( loc->has_var( "sprite_override" ) ) {
                    const itype_id sprite_override( std::string( loc->get_var( "sprite_override" ) ) );
                    const std::string variant = loc->get_var( "sprite_override_variant" );
                    if( !item::type_is_defined( sprite_override ) ) {
                        return _( "Unknown" );
                    }
                    item tmp( sprite_override );
                    ccb::domains::items::set_itype_variant( tmp,  variant );
                    return tmp.tname();
                }
                return _( "Default" );
            }, _( "Shown as" ) );
        }

        bool is_shown( const item_location &loc ) const override {
            return loc->is_armor();
        }

    protected:
        Character &you;
};
} // namespace

item_location game_menus::inv::change_sprite( Character &you )
{
    return inv_internal( you, change_sprite_inventory_preset( you ),
                         _( "Change appearance of your armor:" ), -1,
                         _( "You have nothing to wear." ) );
}
