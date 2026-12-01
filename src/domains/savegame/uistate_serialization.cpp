#include "uistate.h"

#include <string>
#include <vector>

#include "advanced_inv_area.h"
#include "generic_factory.h"
#include "json.h"
#include "translations.h"

void inventory_selector_save_state::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "uimode", uimode );
    json.end_object();
}

void inventory_selector_save_state::deserialize( JsonObject const &jo )
{
    jo.read( "uimode", uimode );
}

namespace io
{
template <>
std::string enum_to_string<inventory_uimode>( inventory_uimode mode )
{
    switch( mode ) {
        case inventory_uimode::hierarchy:
            return pgettext( "inventory ui mode", "hierarchy" );
        case inventory_uimode::last:
        case inventory_uimode::categories:
            break;
    }
    return pgettext( "inventory ui mode", "categories" );
}

template<>
std::string enum_to_string<aim_exit>( const aim_exit v )
{
    switch( v ) {
        // *INDENT-OFF*
        case aim_exit::none: return "none";
        case aim_exit::okay: return "okay";
        case aim_exit::re_entry: return "re_entry";
        // *INDENT-ON*
        case aim_exit::last:
            break;
    }
    cata_fatal( "Invalid aim_exit" );
}

template<>
std::string enum_to_string<aim_entry>( const aim_entry v )
{
    switch( v ) {
        // *INDENT-OFF*
        case aim_entry::START: return "START";
        case aim_entry::VEHICLE: return "VEHICLE";
        case aim_entry::MAP: return "MAP";
        case aim_entry::RESET: return "RESET";
        // *INDENT-ON*
        case aim_entry::last:
            break;
    }
    cata_fatal( "Invalid aim_entry" );
}

template<>
std::string enum_to_string<editmap_shapetype>( editmap_shapetype data )
{
    switch( data ) {
        // *INDENT-OFF*
        case editmap_shapetype::editmap_point: return _( "Point" );
        case editmap_shapetype::editmap_rect: return _( "Rectangle" );
        case editmap_shapetype::editmap_rect_filled: return _( "Rectangle, Filled" );
        case editmap_shapetype::editmap_line: return _( "Line" );
        case editmap_shapetype::editmap_circle: return _( "Circle" );
        // *INDENT-ON*
        default:
            cata_fatal( "Invalid editmap_shapetype in enum_to_string" );
    }
}

template<>
std::string enum_to_string<editmap_mode>( editmap_mode data )
{
    switch( data ) {
        // *INDENT-OFF*
        case editmap_mode::EMM_DRAWING: return _( "EMM_DRAWING" );
        case editmap_mode::EMM_SELECTING: return _( "EMM_SELECTING" );
        // *INDENT-ON*
        default:
            cata_fatal( "Invalid based_on_type in enum_to_string" );
    }
}

template<>
std::string enum_to_string<surroundings_menu_tab_enum>( surroundings_menu_tab_enum data )
{
    switch( data ) {
        case surroundings_menu_tab_enum::num_tabs:
        case surroundings_menu_tab_enum::items:
            return "items";
        case surroundings_menu_tab_enum::monsters:
            return "monsters";
        case surroundings_menu_tab_enum::terfurn:
            return "terfurn";
    }
    cata_fatal( "Invalid surroundings menu tab" );
}

template<>
std::string enum_to_string<bionic_ui_sort_mode>( bionic_ui_sort_mode mode )
{
    switch( mode ) {
        case bionic_ui_sort_mode::nsort:
        case bionic_ui_sort_mode::NONE:
            return "none";
        case bionic_ui_sort_mode::POWER:
            return "power";
        case bionic_ui_sort_mode::NAME:
            return "name";
        case bionic_ui_sort_mode::INVLET:
            return "invlet";
    }
    return "error";
}
} // namespace io

inventory_selector_save_state inventory_sel_default_state{ inventory_uimode::categories };
inventory_selector_save_state inventory_ui_default_state{ inventory_uimode::categories };
inventory_selector_save_state pickup_sel_default_state{ inventory_uimode::categories };
inventory_selector_save_state pickup_ui_default_state{ inventory_uimode::hierarchy };

void save_inv_state( JsonOut &json )
{
    json.member( "inventory_sel_default_state", inventory_sel_default_state );
    json.member( "inventory_ui_state", inventory_ui_default_state );
    json.member( "pickup_sel_state", pickup_sel_default_state );
    json.member( "pickup_ui_state", pickup_ui_default_state );
}

void load_inv_state( const JsonObject &jo )
{
    jo.read( "inventory_sel_default_state", inventory_sel_default_state );
    jo.read( "inventory_ui_state", inventory_ui_default_state );
    jo.read( "pickup_sel_state", pickup_sel_default_state );
    jo.read( "pickup_ui_state", pickup_ui_default_state );
}

void overmap_sidebar_uistate::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "overmap_sidebar_quickref", quickref_header );
    json.member( "overmap_sidebar_layers", layers_header );
    json.member( "overmap_sidebar_debug", debug_header );
    json.end_object();
}

void overmap_sidebar_uistate::deserialize( const JsonObject &jo )
{
    mandatory( jo, false, "overmap_sidebar_quickref", quickref_header );
    mandatory( jo, false, "overmap_sidebar_layers", layers_header );
    mandatory( jo, false, "overmap_sidebar_debug", debug_header );
}

void consume_menu_uistate::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "consume_menu_selections", consume_menu_selections );
    json.member( "consume_menu_filter", consume_menu_filter );
    json.member( "collated", collated );
    json.member( "consume_menu_comestype", consume_menu_comestype );
    json.end_object();
}

void consume_menu_uistate::deserialize( const JsonObject &jo )
{
    jo.read( "consume_menu_selections", consume_menu_selections );
    consume_menu_selected_items.clear();
    if( jo.has_member( "consume_menu_selected_items" ) ) {
        static_cast<void>( jo.get_member( "consume_menu_selected_items" ) );
    }
    jo.read( "consume_menu_filter", consume_menu_filter );
    jo.read( "collated", collated );
    jo.read( "consume_menu_comestype", consume_menu_comestype );
}

void editmap_brush::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "origin", origin );
    json.member( "target", target );
    json.member( "selected_terrain", selected_terrain );
    json.member( "selected_furniture", selected_furniture );
    json.member( "selected_trap", selected_trap );
    json.member( "selected_field", selected_field );
    json.member( "selected_radiation", selected_radiation );
    json.member( "drawing_terrain", drawing_terrain );
    json.member( "drawing_furniture", drawing_furniture );
    json.member( "drawing_trap", drawing_trap );
    json.member( "drawing_field", drawing_field );
    json.member( "drawing_radiation", drawing_radiation );
    json.member( "selected_field_intensity", selected_field_intensity );
    json.member( "shape_basic_brush", shape_basic_brush );
    json.end_object();
}

void editmap_brush::deserialize( const JsonObject &jo )
{
    jo.read( "origin", origin );
    jo.read( "target", target );
    jo.read( "selected_terrain", selected_terrain );
    jo.read( "selected_furniture", selected_furniture );
    jo.read( "selected_trap", selected_trap );
    jo.read( "selected_field", selected_field );
    jo.read( "selected_radiation", selected_radiation );
    jo.read( "drawing_terrain", drawing_terrain );
    jo.read( "drawing_furniture", drawing_furniture );
    jo.read( "drawing_trap", drawing_trap );
    jo.read( "drawing_field", drawing_field );
    jo.read( "drawing_radiation", drawing_radiation );
    jo.read( "selected_field_intensity", selected_field_intensity );
    jo.read( "shape_basic_brush", shape_basic_brush );
}

void editmap_uistate::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "brush", brush );
    json.member( "mode", mode );
    json.member( "advanced_info_toggle", advanced_info_toggle );
    json.member( "blink", blink );
    json.member( "run_post_process", run_post_process );
    json.member( "fast_scroll", fast_scroll );
    json.end_object();
}

void editmap_uistate::deserialize( const JsonObject &jo )
{
    jo.read( "brush", brush );
    jo.read( "mode", mode );
    jo.read( "advanced_info_toggle", advanced_info_toggle );
    jo.read( "blink", blink );
    jo.read( "run_post_process", run_post_process );
    jo.read( "fast_scroll", fast_scroll );
}

void uistatedata::serialize( JsonOut &json ) const
{
    const unsigned int input_history_save_max = 25;
    json.start_object();

    transfer_save.serialize( json, "transfer_save_" );
    save_inv_state( json );

    json.member( "ags_pay_gas_selected_pump", ags_pay_gas_selected_pump );
    json.member( "adv_inv_container_location", adv_inv_container_location );
    json.member( "adv_inv_container_index", adv_inv_container_index );
    json.member( "adv_inv_container_in_vehicle", adv_inv_container_in_vehicle );
    json.member( "adv_inv_container_type", adv_inv_container_type );
    json.member( "adv_inv_container_content_type", adv_inv_container_content_type );
    json.member( "unload_auto_contain", unload_auto_contain );
    json.member( "hide_entries_override", hide_entries_override );
    json.member( "overmap_blinking", overmap_blinking );
    json.member( "overmap_show_overlays", overmap_show_overlays );
    json.member( "overmap_show_map_notes", overmap_show_map_notes );
    json.member( "overmap_show_land_use_codes", overmap_show_land_use_codes );
    json.member( "overmap_show_city_labels", overmap_show_city_labels );
    json.member( "overmap_show_hordes", overmap_show_hordes );
    json.member( "overmap_show_revealed_omts", overmap_show_revealed_omts );
    json.member( "overmap_show_forest_trails", overmap_show_forest_trails );
    json.member( "vmenu_tab", vmenu_tab );
    json.member( "vmenu_item_sort", vmenu_item_sort );
    json.member( "vmenu_monster_sort", vmenu_monster_sort );
    json.member( "vmenu_terfurn_sort", vmenu_terfurn_sort );
    json.member( "read_items", read_items );
    json.member( "list_item_filter_active", list_item_filter_active );
    json.member( "list_item_downvote_active", list_item_downvote_active );
    json.member( "list_item_priority_active", list_item_priority_active );
    json.member( "list_monster_filter_active", list_monster_filter_active );
    json.member( "list_terfurn_filter_active", list_terfurn_filter_active );
    json.member( "construction_filter", construction_filter );
    json.member( "last_construction", last_construction );
    json.member( "construction_tab", construction_tab );
    json.member( "hidden_recipes", hidden_recipes );
    json.member( "favorite_recipes", favorite_recipes );
    json.member( "expanded_recipes", expanded_recipes );
    json.member( "read_recipes", read_recipes );
    json.member( "recent_recipes", recent_recipes );
    json.member( "crafting_expand_details", crafting_expand_details );
    json.member( "crafting_expand_steps", crafting_expand_steps );
    json.member( "bionic_ui_sort_mode", bionic_sort_mode );
    json.member( "overmap_debug_weather", overmap_debug_weather );
    json.member( "overmap_visible_weather", overmap_visible_weather );
    json.member( "overmap_debug_mongroup", overmap_debug_mongroup );
    json.member( "overmap_fast_travel", overmap_only_auto_travel );
    json.member( "overmap_fast_scroll", overmap_fast_scroll );
    json.member( "tileset_zoom", tileset_zoom );
    json.member( "overmap_tileset_zoom", overmap_tileset_zoom );
    json.member( "distraction_noise", distraction_noise );
    json.member( "distraction_pain", distraction_pain );
    json.member( "distraction_attack", distraction_attack );
    json.member( "distraction_hostile_close", distraction_hostile_close );
    json.member( "distraction_hostile_spotted", distraction_hostile_spotted );
    json.member( "distraction_conversation", distraction_conversation );
    json.member( "distraction_asthma", distraction_asthma );
    json.member( "distraction_dangerous_field", distraction_dangerous_field );
    json.member( "distraction_weather_change", distraction_weather_change );
    json.member( "distraction_hunger", distraction_hunger );
    json.member( "distraction_thirst", distraction_thirst );
    json.member( "distraction_temperature", distraction_temperature );
    json.member( "distraction_mutation", distraction_mutation );
    json.member( "distraction_oxygen", distraction_oxygen );
    json.member( "distraction_withdrawal", distraction_withdrawal );
    json.member( "distraction_craft_step_complete", distraction_craft_step_complete );
    json.member( "distraction_non_hostile_melee", distraction_non_hostile_melee );
    json.member( "distraction_toxin_food", distraction_toxin_food );
    json.member( "numpad_navigation", numpad_navigation );

    json.member( "overmap_sidebar_uistate" );
    overmap_sidebar_state.serialize( json );
    json.member( "consume_menu_uistate" );
    consume_uistate.serialize( json );
    json.member( "editmap_uistate" );
    editmap_state.serialize( json );

    json.member( "input_history" );
    json.start_object();
    for( const auto &e : input_history ) {
        json.member( e.first );
        const std::vector<std::string> &history = e.second;
        json.start_array();
        int save_start = 0;
        if( history.size() > input_history_save_max ) {
            save_start = history.size() - input_history_save_max;
        }
        for( std::vector<std::string>::const_iterator hit = history.begin() + save_start;
             hit != history.end(); ++hit ) {
            json.write( *hit );
        }
        json.end_array();
    }
    json.end_object(); // input_history

    json.member( "lastreload", lastreload );

    json.end_object();
}

void uistatedata::deserialize( const JsonObject &jo )
{
    jo.allow_omitted_members();

    transfer_save.deserialize( jo, "transfer_save_" );
    load_inv_state( jo );
    jo.read( "ags_pay_gas_selected_pump", ags_pay_gas_selected_pump );
    jo.read( "adv_inv_container_location", adv_inv_container_location );
    jo.read( "adv_inv_container_index", adv_inv_container_index );
    jo.read( "adv_inv_container_in_vehicle", adv_inv_container_in_vehicle );
    jo.read( "adv_inv_container_type", adv_inv_container_type );
    jo.read( "adv_inv_container_content_type", adv_inv_container_content_type );
    jo.read( "unload_auto_contain", unload_auto_contain );
    jo.read( "hide_entries_override", hide_entries_override );

    //TODO: remove in 0.J
    bool migrate_editmap_nsa_viewmode = false;
    jo.read( "editmap_nsa_viewmode", migrate_editmap_nsa_viewmode );

    jo.read( "overmap_blinking", overmap_blinking );
    jo.read( "overmap_show_overlays", overmap_show_overlays );
    jo.read( "overmap_show_map_notes", overmap_show_map_notes );
    jo.read( "overmap_show_land_use_codes", overmap_show_land_use_codes );
    jo.read( "overmap_show_city_labels", overmap_show_city_labels );
    jo.read( "overmap_show_hordes", overmap_show_hordes );
    jo.read( "overmap_show_revealed_omts", overmap_show_revealed_omts );
    jo.read( "overmap_show_forest_trails", overmap_show_forest_trails );
    jo.read( "consume_menu_uistate", consume_uistate );
    jo.read( "hidden_recipes", hidden_recipes );
    jo.read( "favorite_recipes", favorite_recipes );
    jo.read( "expanded_recipes", expanded_recipes );
    jo.read( "read_recipes", read_recipes );
    jo.read( "recent_recipes", recent_recipes );
    jo.read( "crafting_expand_details", crafting_expand_details );
    jo.read( "crafting_expand_steps", crafting_expand_steps );
    jo.read( "bionic_ui_sort_mode", bionic_sort_mode );
    jo.read( "overmap_debug_weather", overmap_debug_weather );
    jo.read( "overmap_visible_weather", overmap_visible_weather );
    jo.read( "overmap_debug_mongroup", overmap_debug_mongroup );
    jo.read( "overmap_fast_travel", overmap_only_auto_travel );
    jo.read( "overmap_fast_scroll", overmap_fast_scroll );
    jo.read( "tileset_zoom", tileset_zoom );
    jo.read( "overmap_tileset_zoom", overmap_tileset_zoom );
    if( tileset_zoom <= 0 ) {
        tileset_zoom = DEFAULT_TILESET_ZOOM;
    }
    if( overmap_tileset_zoom <= 0 ) {
        overmap_tileset_zoom = DEFAULT_TILESET_ZOOM;
    }
    jo.read( "overmap_sidebar_uistate", overmap_sidebar_state );
    jo.read( "editmap_uistate", editmap_state );
    jo.read( "distraction_noise", distraction_noise );
    jo.read( "distraction_pain", distraction_pain );
    jo.read( "distraction_attack", distraction_attack );
    jo.read( "distraction_hostile_close", distraction_hostile_close );
    jo.read( "distraction_hostile_spotted", distraction_hostile_spotted );
    jo.read( "distraction_conversation", distraction_conversation );
    jo.read( "distraction_asthma", distraction_asthma );
    jo.read( "distraction_dangerous_field", distraction_dangerous_field );
    jo.read( "distraction_weather_change", distraction_weather_change );
    jo.read( "distraction_hunger", distraction_hunger );
    jo.read( "distraction_thirst", distraction_thirst );
    jo.read( "distraction_temperature", distraction_temperature );
    jo.read( "distraction_mutation", distraction_mutation );
    jo.read( "distraction_oxygen", distraction_oxygen );
    jo.read( "distraction_withdrawal", distraction_withdrawal );
    jo.read( "distraction_craft_step_complete", distraction_craft_step_complete );
    jo.read( "distraction_non_hostile_melee", distraction_non_hostile_melee );
    jo.read( "distraction_toxin_food", distraction_toxin_food );
    jo.read( "numpad_navigation", numpad_navigation );
    jo.read( "vmenu_tab", vmenu_tab );
    jo.read( "vmenu_item_sort", vmenu_item_sort );
    jo.read( "vmenu_monster_sort", vmenu_monster_sort );
    jo.read( "vmenu_terfurn_sort", vmenu_terfurn_sort );
    jo.read( "read_items", read_items );
    jo.read( "list_item_filter_active", list_item_filter_active );
    jo.read( "list_item_downvote_active", list_item_downvote_active );
    jo.read( "list_item_priority_active", list_item_priority_active );
    jo.read( "list_monster_filter_active", list_monster_filter_active );
    jo.read( "list_terfurn_filter_active", list_terfurn_filter_active );

    jo.read( "construction_filter", construction_filter );
    jo.read( "last_construction", last_construction );
    jo.read( "construction_tab", construction_tab );

    for( const JsonMember member : jo.get_object( "input_history" ) ) {
        std::vector<std::string> &v = gethistory( member.name() );
        v.clear();
        for( const std::string line : member.get_array() ) {
            v.push_back( line );
        }
    }
    if( !gethistory( "item_filter" ).empty() ) {
        list_item_filter = gethistory( "item_filter" ).back();
    }
    if( !gethistory( "list_item_downvote" ).empty() ) {
        list_item_downvote = gethistory( "list_item_downvote" ).back();
    }
    if( !gethistory( "list_item_priority" ).empty() ) {
        list_item_priority = gethistory( "list_item_priority" ).back();
    }
    if( !gethistory( "monster_filter" ).empty() ) {
        monster_filter = gethistory( "monster_filter" ).back();
    }
    if( !gethistory( "terfurn_filter" ).empty() ) {
        terfurn_filter = gethistory( "terfurn_filter" ).back();
    }

    jo.read( "lastreload", lastreload );
}

void cancel_aim_processing()
{
    uistate.transfer_save.re_enter_move_all = aim_entry::START;
    uistate.transfer_save.aim_all_location = AIM_AROUND_BEGIN;
    uistate.transfer_save.exit_code = aim_exit::none;
}
