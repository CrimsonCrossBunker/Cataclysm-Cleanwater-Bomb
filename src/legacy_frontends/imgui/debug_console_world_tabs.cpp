#include "legacy_frontends/imgui/debug_console.h"
#include "legacy_frontends/imgui/debug_console_widgets.h"

#include <array>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <imgui/imgui.h>

#include "domains/character/effect.h"
#include "domains/game/action.h"
#include "domains/map/map.h"
#include "domains/systems/calendar.h"
#include "domains/systems/color.h"
#include "domains/systems/debug_console_snap.h"
#include "domains/systems/debug_menu_types.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "legacy_frontends/avatar.h"
#include "legacy_frontends/game.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "legacy_frontends/legacy_world_globals.h"

namespace debug_menu
{

namespace
{

// Vehicle at the avatar's tile, or nullopt.
struct current_vehicle_ref {
    vehicle *v;
    map *m;
};

std::optional<current_vehicle_ref> current_vehicle_for_avatar()
{
    map &m = get_map();
    const optional_vpart_position vp = m.veh_at( get_avatar().pos_bub( m ) );
    vehicle *v = veh_pointer_or_null( vp );
    if( v == nullptr ) {
        return std::nullopt;
    }
    return current_vehicle_ref{ v, &m };
}

void draw_map_wind_controls( weather_manager &weather )
{
    struct wind_dir {
        const char *label;
        int deg;
    };
    static constexpr std::array<wind_dir, 8> dirs = { {
            { "N",  0   }, { "NE", 45  }, { "E",  90  }, { "SE", 135 },
            { "S",  180 }, { "SW", 225 }, { "W",  270 }, { "NW", 315 },
        }
    };
    const int cur_dir = weather.wind_direction_override.value_or( -1 );
    int combo_idx = 8; // "Auto" by default
    for( int i = 0; i < 8; i++ ) {
        if( cur_dir == dirs[i].deg ) {
            combo_idx = i;
            break;
        }
    }
    ImGui::SetNextItemWidth( 80 );
    if( ImGui::BeginCombo( "Wind dir",
                           combo_idx < 8 ? dirs[combo_idx].label : "Auto" ) ) {
        if( ImGui::Selectable( "Auto", combo_idx == 8 ) ) {
            weather.wind_direction_override.reset();
            weather.set_nextweather( calendar::turn );
        }
        for( int i = 0; i < 8; i++ ) {
            if( ImGui::Selectable( dirs[i].label, combo_idx == i ) ) {
                weather.wind_direction_override = dirs[i].deg;
                weather.set_nextweather( calendar::turn );
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();

    int wspeed = weather.windspeed_override.value_or( weather.windspeed );
    const bool has_override = weather.windspeed_override.has_value();
    ImGui::SetNextItemWidth( 120 );
    if( ImGui::SliderInt( "Wind spd", &wspeed, 0, 100 ) ) {
        weather.windspeed_override = wspeed;
        weather.set_nextweather( calendar::turn );
    }
    if( has_override ) {
        ImGui::SameLine();
        if( ImGui::SmallButton( "Reset##wind" ) ) {
            weather.windspeed_override.reset();
            weather.set_nextweather( calendar::turn );
        }
        if( ImGui::IsItemHovered() ) {
            ImGui::SetTooltip( "%s",
                               "Restore generator-driven wind speed" );
        }
    }
}

void draw_map_temp_controls( weather_manager &weather )
{
    bool has_forced = weather.forced_temperature.has_value();
    if( ImGui::Checkbox( "Force temp", &has_forced ) ) {
        if( !has_forced ) {
            weather.forced_temperature.reset();
        } else {
            weather.forced_temperature = units::from_celsius( 20 );
        }
    }
    if( weather.forced_temperature.has_value() ) {
        ImGui::SameLine();
        int temp_c = static_cast<int>( units::to_celsius( *weather.forced_temperature ) );
        ImGui::SetNextItemWidth( 80 );
        if( ImGui::InputInt( "C##temp", &temp_c ) ) {
            weather.forced_temperature = units::from_celsius( temp_c );
        }
    }
}

void draw_map_environment_section( debug_console &host )
{
    framed_section( "m_env", "Environment", [&]() {
        host.debug_button( debug_menu_index::CHANGE_WEATHER );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::CHANGE_TIME );

        weather_manager &weather = get_weather();
        draw_map_wind_controls( weather );
        draw_map_temp_controls( weather );
    } );
}

void draw_map_local_overlays_section( debug_console &host )
{
    framed_section( "m_overlay_local", "Local display overlays", [&]() {
        ImGui::TextDisabled( "%s",
                             "Mutually exclusive: enabling one disables the others." );
        game &g_ref = *g;
        // pulse_idx maps each ACTION_DISPLAY_* overlay to its matching
        // debug_menu_index, so an omnibox jump to e.g. "Scent type" can
        // pulse the checkbox here rather than landing on a tab with no
        // visible cue.
        auto overlay_checkbox = [&]( const char *label, action_id act,
                                     debug_menu_index pulse_idx ) {
            bool active = g_ref.display_overlay_state( act );
            if( host.highlight_checkbox( label, &active, pulse_idx ) ) {
                g_ref.display_toggle_overlay( act );
            }
            ImGui::SameLine();
        };
        overlay_checkbox( "Scent", ACTION_DISPLAY_SCENT,
                          debug_menu_index::DISPLAY_SCENTS_LOCAL );
        overlay_checkbox( "Scent type", ACTION_DISPLAY_SCENT_TYPE,
                          debug_menu_index::DISPLAY_SCENTS_TYPE_LOCAL );
        overlay_checkbox( "Temperature", ACTION_DISPLAY_TEMPERATURE,
                          debug_menu_index::DISPLAY_TEMP );
        overlay_checkbox( "Snow depth", ACTION_DISPLAY_SNOW_DEPTH,
                          debug_menu_index::DISPLAY_SNOW_DEPTH );
        overlay_checkbox( "Vehicle AI", ACTION_DISPLAY_VEHICLE_AI,
                          debug_menu_index::DISPLAY_VEHICLE_AI );
        overlay_checkbox( "Radiation", ACTION_DISPLAY_RADIATION,
                          debug_menu_index::DISPLAY_RADIATION );
        overlay_checkbox( "Transparency", ACTION_DISPLAY_TRANSPARENCY,
                          debug_menu_index::DISPLAY_TRANSPARENCY );
        overlay_checkbox( "NPC attack", ACTION_DISPLAY_NPC_ATTACK_POTENTIAL,
                          debug_menu_index::DISPLAY_NPC_ATTACK );
        ImGui::NewLine();

        host.debug_button( debug_menu_index::DISPLAY_VISIBILITY );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::DISPLAY_LIGHTING );
        ImGui::SameLine();
        bool npc_path = g_ref.debug_pathfinding;
        if( ImGui::Checkbox( "NPC paths", &npc_path ) ) {
            g_ref.debug_pathfinding = npc_path;
        }
        ImGui::SameLine();
        host.debug_button( debug_menu_index::SHOW_SOUND );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::HOUR_TIMER );
    } );
}

void draw_vehicle_part_row( vehicle &v, map &m, const vpart_reference &vp )
{
    const vehicle_part &part = vp.part();
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::Text( "%d", static_cast<int>( vp.part_index() ) );
    ImGui::TableNextColumn();
    ImGui::Text( "%d,%d", part.mount.x(), part.mount.y() );
    ImGui::TableNextColumn();
    cataimgui::draw_colored_text( part.name(), c_white );
    ImGui::TableNextColumn();
    ImGui::Text( "%d%%",
                 static_cast<int>( part.damage_percent() * 100.0 ) );
    ImGui::TableNextColumn();
    if( part.is_broken() ) {
        ImGui::TextColored( ImVec4( 0.95f, 0.5f, 0.5f, 1.0f ),
                            "%s", "yes" );
    } else {
        ImGui::TextDisabled( "%s", "no" );
    }
    ImGui::TableNextColumn();
    ImGui::TextUnformatted( part.enabled ? "on" : "off" );
    ImGui::TableNextColumn();
    const itype_id fuel = part.fuel_current();
    if( fuel.is_null() ) {
        ImGui::TextDisabled( "-" );
    } else {
        ImGui::Text( "%s: %d", fuel.str().c_str(),
                     ccb::domains::vehicles::fuel::engine_fuel_left( v, m, part ) );
    }
}

void draw_vehicle_parts_section( vehicle &v, map &m )
{
    // get_all_parts() iterates real (non-fake, non-removed) parts only.
    // part_index() is stable across a session and disambiguates duplicate
    // names (wheels, doors, mirrors) better than the part type id alone.
    const vehicle_part_range parts = v.get_all_parts();
    const int visible = static_cast<int>( v.part_count_real_cached() );
    if( !ImGui::BeginTable( "v_parts_table", 7,
                            ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg |
                            ImGuiTableFlags_Borders | ImGuiTableFlags_SizingStretchProp,
                            ImVec2( 0.0f, fit_table_height( visible, 280.0f ) ) ) ) {
        return;
    }
    fit_col( "#" );
    fit_col( "Mount" );
    ImGui::TableSetupColumn( "Name" );
    fit_col( "Status" );
    fit_col( "Broken" );
    fit_col( "On" );
    fit_col( "Fuel" );
    ImGui::TableSetupScrollFreeze( 0, 1 );
    ImGui::TableHeadersRow();
    for( const vpart_reference &vp : parts ) {
        draw_vehicle_part_row( v, m, vp );
    }
    ImGui::EndTable();
}

void draw_vehicle_effects_section( vehicle &v )
{
    const std::vector<std::reference_wrapper<const effect>> effs = v.get_effects();
    if( effs.empty() ) {
        ImGui::TextDisabled( "%s", "(none)" );
        return;
    }
    for( const effect &e : effs ) {
        ImGui::Bullet();
        ImGui::SameLine();
        cataimgui::draw_colored_text( e.disp_name(), c_white );
        ImGui::SameLine();
        ImGui::Text( "int=%d", e.get_intensity() );
    }
}

} // namespace

const char *tab_spawn_view::label() const
{
    return "Spawn";
}

void tab_spawn_view::draw_body( debug_console &host )
{
    framed_section( "s_items", "Items", [&]() {
        host.debug_button( debug_menu_index::WISH );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::SPAWN_ITEM_GROUP );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::SPAWN_ARTIFACT );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::SPAWN_CLAIRVOYANCE );
    } );

    framed_section( "s_creatures", "Creatures", [&]() {
        host.debug_button( debug_menu_index::SPAWN_MON );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::SPAWN_HORDE );

        host.debug_button( debug_menu_index::SPAWN_NPC );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::SPAWN_NPC_FOLLOWER );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::SPAWN_NAMED_NPC );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::SPAWN_OM_NPC );
    } );

    framed_section( "s_vehicles", "Vehicles", [&]() {
        host.debug_button( debug_menu_index::SPAWN_VEHICLE );
    } );
}

const char *tab_game_view::label() const
{
    return "Game";
}

void tab_game_view::draw_body( debug_console &host )
{
    framed_section( "g_unlock", "Unlock", [&]() {
        host.debug_button( debug_menu_index::ENABLE_ACHIEVEMENTS );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::UNLOCK_ALL );
    } );

    framed_section( "g_quick", "Quick setup", [&]() {
        host.debug_button( debug_menu_index::QUICK_SETUP );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::TOGGLE_SETUP_MUTATION );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::NORMALIZE_BODY_STAT );
    } );

    framed_section( "g_save", "Save / load", [&]() {
        host.debug_button( debug_menu_index::SAVE_SCREENSHOT );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::GAME_REPORT );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::GAME_MIN_ARCHIVE );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::QUICKLOAD );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::QUIT_NOSAVE );
    } );

    framed_section( "g_debug", "Debug", [&]() {
        host.debug_button( debug_menu_index::SHOW_MSG );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::CRASH_GAME );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::TEST_END_SCREEN );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::IMGUI_DEMO );
    } );
}

const char *tab_map_view::label() const
{
    return "Map";
}

void tab_map_view::draw_body( debug_console &host )
{
    framed_section( "m_tp", "Teleport", [&]() {
        host.debug_button( debug_menu_index::SHORT_TELEPORT );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::LONG_TELEPORT );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::OM_TELEPORT );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::OM_TELEPORT_COORDINATES );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::OM_TELEPORT_CITY );
    } );

    framed_section( "m_edit", "Editing", [&]() {
        host.debug_button( debug_menu_index::MAP_EDITOR );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::OM_EDITOR );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::PALETTE_VIEWER );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::MAP_EXTRA );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::NESTED_MAPGEN );
    } );

    draw_map_environment_section( host );

    framed_section( "m_actions", "Actions", [&]() {
        host.confirm_button( "Kill in area", "confirm_kill_area",
                             "Kill every creature in selected area?  Cannot undo.",
                             debug_menu_index::KILL_AREA );
        ImGui::SameLine();
        host.confirm_button( "Kill NPCs", "confirm_kill_npcs",
                             "Kill every NPC on the loaded map?  Cannot undo.",
                             debug_menu_index::KILL_NPCS );
        ImGui::SameLine();
        host.confirm_button( "Kill monsters", "confirm_kill_mons",
                             "Kill every monster on the loaded map?  Cannot undo.",
                             debug_menu_index::KILL_MONS );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::GEN_SOUND );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::PRINT_OVERMAPS );
    } );

    framed_section( "m_overlay_om", "Overmap overlays", [&]() {
        host.debug_button( debug_menu_index::DISPLAY_HORDES );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::DISPLAY_WEATHER );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::DISPLAY_SCENTS );
    } );

    draw_map_local_overlays_section( host );
}

const char *tab_vehicle_view::label() const
{
    return "Vehicle";
}

void tab_vehicle_view::draw_body( debug_console &host )
{
    framed_section( "v_actions", "Vehicle actions", [&]() {
        host.debug_button( debug_menu_index::VEHICLE_BATTERY_CHARGE );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::VEHICLE_DELETE );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::VEHICLE_EXPORT );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::VEHICLE_EFFECTS );
    } );

    framed_section( "v_current", "Current vehicle", [&]() {
        std::optional<current_vehicle_ref> cv = current_vehicle_for_avatar();
        if( !cv ) {
            ImGui::TextDisabled( "%s", "(not in vehicle)" );
            return;
        }
        vehicle *v = cv->v;
        map &m = *cv->m;

        label_value( "Name", "%s", v->name.c_str() );
        ImGui::SameLine( 0, 20.0f );
        label_value( "Velocity", "%d", v->velocity );
        ImGui::SameLine( 0, 20.0f );
        label_value( "Battery", "%d",
                     static_cast<int>( ccb::domains::vehicles::power_grid::battery_left( *( v ),  m ) ) );
        ImGui::SameLine();
        add_monitor_button( "veh_mon_current", "veh:" + v->name,
                            snap::vehicle_under_avatar() );

        label_value( "Wheel area", "%d", ccb::domains::vehicles::kinematics::wheel_area( *( v ) ) );
        ImGui::SameLine( 0, 20.0f );
        label_value( "Wheel config", "%s",
                     ccb::domains::vehicles::kinematics::valid_wheel_config( *( v ),  m ) ? "valid" : "invalid" );
    } );

    framed_section( "v_parts", "Parts", [&]() {
        std::optional<current_vehicle_ref> cv = current_vehicle_for_avatar();
        if( !cv ) {
            ImGui::TextDisabled( "%s", "(not in vehicle)" );
            return;
        }
        draw_vehicle_parts_section( *cv->v, *cv->m );
    } );

    framed_section( "v_effects", "Active effects", [&]() {
        std::optional<current_vehicle_ref> cv = current_vehicle_for_avatar();
        if( !cv ) {
            ImGui::TextDisabled( "%s", "(not in vehicle)" );
            return;
        }
        draw_vehicle_effects_section( *cv->v );
    } );
}

} // namespace debug_menu
