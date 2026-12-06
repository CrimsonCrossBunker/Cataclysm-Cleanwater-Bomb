#pragma once
#ifndef CATA_SRC_OVERMAP_UI_H
#define CATA_SRC_OVERMAP_UI_H

#include <cstddef>
#include <climits>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "domains/worldgen/city.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/string_id.h"

class Character;
class ui_adaptor;
class input_context;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

constexpr int RANDOM_CITY_ENTRY = INT_MIN;

struct weather_type;

using weather_type_id = string_id<weather_type>;

namespace ui
{

namespace omap
{

// Surface labels may project upwards.  Subterranean and elevated sites belong
// to their own layer and must not reveal themselves through floors.
constexpr bool label_visible_at_z( int label_z, int viewed_z )
{
    return label_z == viewed_z || ( label_z == 0 && viewed_z > 0 );
}

/**
 * Display overmap centered at the player's position.
 */
void display();
/**
 * Display overmap centered at starting_pos.
 */
void look_around_map( tripoint_abs_ms starting_pos );
/**
 * Display overmap centered at the given NPC's position and visually move across their intended OMT path.
 */
void display_npc_path( tripoint_abs_omt starting_pos,
                       const std::vector<tripoint_abs_omt> &display_path );
/**
 * Display overmap like with @ref display() and display hordes.
 */
void display_hordes();
/**
 * Display overmap like with @ref display() and display the weather.
 */
void display_weather();
/**
 * Display overmap like with @ref display() and display the weather that is within line of sight.
 */
void display_visible_weather();
/**
 * Display overmap like with @ref display() and display scent traces.
 */
void display_scents();
/**
 * Display overmap like with @ref display() and display the given zone.
 */
void display_zones( const tripoint_abs_omt &center, const tripoint_abs_omt &select,
                    const std::string &zone_name );
/**
 * Display overmap like with @ref display() and enable the overmap editor.
 */
void display_editor();

/**
 * Interactive point choosing; used as the map screen.
 * The map is initially center at the players position.
 * @returns The absolute coordinates of the chosen point or
 * point::invalid if canceled with Escape (or similar key).
 */
tripoint_abs_omt choose_point( const std::string &message = "", bool show_debug_info = false,
                               const int distance = INT_MAX );

/**
 * Interactive point choosing; used as the map screen.
 * The map is initially center at the players x and y
 * location and the given z level.
 * @returns The absolute coordinates of the chosen point or
 * point::invalid if canceled with Escape (or similar key).
 */
tripoint_abs_omt choose_point( const std::string &message, int z, bool show_debug_info = false,
                               const int distance = INT_MAX );

/**
 * Interactive point choosing; used as the map screen.
 * The map is initially centered on the @ref origin.
 * @returns The absolute coordinates of the chosen point or
 * point::invalid if canceled with Escape (or similar key).
 */
tripoint_abs_omt choose_point( const std::string &message, const tripoint_abs_omt &origin,
                               bool show_debug_info = false, const int distance = INT_MAX );

void range_mark( const tripoint_abs_omt &origin, int range, bool add_notes = true,
                 const std::string &message = "Y;X: MAX RANGE" );

void line_mark(
    const tripoint_abs_omt &origin, const tripoint_abs_omt &dest, bool add_notes = true,
    const std::string &message = "R;X: PATH" );

void path_mark(
    const std::vector<tripoint_abs_omt> &note_pts, bool add_notes = true,
    const std::string &message = "R;X: PATH" );

void force_quit();
} // namespace omap

} // namespace ui

namespace overmap_ui
{
// drawing relevant data, e.g. what to draw.
struct overmap_draw_data_t {
    // draw editor.
    bool debug_editor = false;
    // draw scent traces.
    bool debug_scent = false;
    // draw debug info.
    bool debug_info = false;
    // darken explored tiles
    bool show_explored = true;
    // currently auto traveling with overmap-only mode on
    bool overmap_only_auto_travel = false;
    // message to display while using the map
    std::string message;
    // if there is a distance limit to pick the OMT
    int distance = INT_MAX;

    // draw zone location.
    tripoint_abs_omt select = tripoint_abs_omt( -1, -1, -1 );
    std::optional<tripoint_abs_omt> zone_position;
    std::string zone_name;
    std::vector<tripoint_abs_omt> display_path;
    //center of UI view; usually player OMT position
    tripoint_abs_omt origin_pos = tripoint_abs_omt( -1, -1, -1 );
    /**
     * remainder for smooth toggle between map and look_around
     * SEEX = SEEY is half of OMT, so point_rel_ms( SEEX, SEEY ) is middle of a tile
     */
    point_omt_ms origin_remainder = point_omt_ms( SEEX, SEEY );
    //UI view cursor position
    tripoint_abs_omt cursor_pos = tripoint_abs_omt( -1, -1, -1 );
    //the UI adaptor for the overmap; this can keep the overmap displayed while turns are processed
    std::shared_ptr<ui_adaptor> ui;

    overmap_draw_data_t() = default;
};

#if defined(TILES)
struct tiles_redraw_info {
    tripoint_abs_omt center;
    bool blink = false;
};
extern tiles_redraw_info redraw_info;
#endif

// what an overmap loop pass can change without input
struct map_view_state {
    tripoint_abs_omt cursor;
    bool show_overlays = false;
};
// whether the overmap map area must be redrawn after a pass: any action but
// TIMEOUT may have changed what the draw reads
bool map_redraw_needed( const std::string &action, const map_view_state &drawn,
                        const map_view_state &now, bool animated_tiles );

weather_type_id get_weather_at_point( ccb::sim::WorldRuntime *rt, const tripoint_abs_omt &pos );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
weather_type_id get_weather_at_point( const tripoint_abs_omt &pos );
std::tuple<char, nc_color, size_t> get_note_display_info( std::string_view note );
bool get_and_assign_los( int &los, Character &player_character, const tripoint_abs_omt &omp,
                         const int &sight_points );
bool is_generated_omt( const point_abs_omt &omp );

} // namespace overmap_ui
#endif // CATA_SRC_OVERMAP_UI_H
