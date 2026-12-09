#pragma once
#ifndef CATA_SRC_CATA_TILES_H
#define CATA_SRC_CATA_TILES_H

#include <array>
#include <atomic>
#include <bitset>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/character/pimpl.h"
#include "domains/creatures/creature.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/map/point.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_small_literal_vector.h"
#include "domains/systems/color_grading_mask.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/hsv_color.h"
#include "domains/systems/options.h"
#include "domains/systems/sct_effect.h"
#include "domains/systems/transient_effect.h"
#include "domains/systems/transient_visual_layer.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/weighted_list.h"
#include "domains/worldgen/weather.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/sdl/animation.h"
#include "legacy_frontends/sdl/atlas_bake_plan.h"
#include "legacy_frontends/sdl/cata_shader.h"
#include "legacy_frontends/sdl/map_view_cache_state.h"
#include "legacy_frontends/sdl/sdl_geometry.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"
#include "legacy_frontends/sdl/shockwave.h"
#include "legacy_frontends/sdl/smooth_lighting.h"
#include "legacy_frontends/sdl/tile_category.h"
#include "legacy_frontends/sdl/tile_preparation.h"
#include "legacy_frontends/sdl/view_snapshot.h"

namespace cata_shader
{
class variant_pass;
} // namespace cata_shader

// Maps draw-dispatch inputs to the variant_kind enum the GPU shader path
// consumes.
enum class lit_level : uint8_t;
cata_shader::variant_kind compute_variant_kind( lit_level ll, bool use_nv_tiles );

class Character;
class map;
class memorized_tile;
class monster;
class nc_color;
class pixel_minimap;
class tile_lookup_frame;
class vehicle;
enum class snow_cover : uint8_t;
struct sprite_screen_bounds;
struct tile_tint;
struct tint_sprite_record;
struct tile_render_info;
class sprite_command_frame;
struct sprite_command_frame_fwd;
struct tile_layer_view;
struct creature_render_view;
struct entity_render_view;
class creature_tracker;
struct level_cache;
struct field_render_view;
struct item_layer_view;
struct dynamic_tile_context;
struct sprite_draw_command;
struct sprite_geometry_input;
struct vehicle_part_sprite;
class explosion_light;

namespace catacurses
{
class window;
} // namespace catacurses
struct visibility_variables;
enum class direction : unsigned int;
enum class lit_level : uint8_t;
enum class visibility_type : int;

// IWYU pragma: begin_exports
#include "legacy_frontends/sdl/cata_tiles_hdr_types.h"
#include "legacy_frontends/sdl/cata_tiles_hdr_tileset.h"
// IWYU pragma: end_exports

class cata_tiles
{
        friend class cata_tiles_test_helper;
        friend struct renderer_recovery_test_support;

    public:
        cata_tiles( const SDL_Renderer_Ptr &render, const GeometryRenderer_Ptr &geometry,
                    tileset_cache &cache );
        ~cata_tiles();

        /** Reload tileset, with the given scale. Scale is divided by 16 to allow for scales < 1 without risking
         *  float inaccuracies. */
        void set_draw_scale( int scale );

        void on_options_changed();

        // lighting the map drew with last frame, and why it is not smooth
        smooth_lighting::lighting_status effective_lighting() const {
            return lighting_status_;
        }
        // where sprites of `category` with `id` take their smooth light from
        // when their tile doesn't say: terrain by terrain_light_anchor,
        // furniture, monsters and vehicle parts on their base; nullopt leaves
        // the rest to their shape
        static std::optional<smooth_lighting::light_anchor> default_light_anchor(
            TILE_CATEGORY category, const std::string &id );
        // the memory look smooth lighting fades into: `active` from the variant
        // pass, else the custom MEMORY_RGB_* colors and MEMORY_GAMMA
        static cata_shader::memory_look memory_look_from_options(
            std::optional<cata_shader::memory_preset> active );

        // checks if the tileset_ptr is valid
        bool is_valid() {
            return tileset_ptr != nullptr;
        }

        /**
         * Resolve one already-loaded tile sprite for native UI presentation.
         * The returned texture remains owned by this tile context and must not
         * escape the current UI frame.
         */
        const texture *ui_sprite( const std::string &id ) const;
        // 3D-only cache identity. Holding the shared_ptr also prevents address
        // reuse from making a reloaded tileset look like the previous one.
        static constexpr int snow_tile_pixels = 32;
        static constexpr int snow_sheet_width = 16 * snow_tile_pixels;
        static constexpr int snow_sheet_height = 12 * snow_tile_pixels;
        const SDL_Texture_Ptr &get_snow_texture();
        static SDL_Rect snow_sprite( snow_cover depth, const point_abs_ms &pos );

        const std::shared_ptr<const tileset> &get_tileset_3d() const {
            return tileset_ptr;
        }

        /** Draw to screen */
        void draw( const point &dest, const tripoint_bub_ms &center, int width, int height,
                   std::multimap<point, formatted_text> &overlay_strings,
                   color_block_overlay_container &color_blocks );
        void draw_om( const point &dest, const tripoint_abs_omt &center_abs_omt, bool blink );

        /** Minimap functionality */
        void draw_minimap( const point &dest, const tripoint_bub_ms &center,
                           int width, int height, bool force_scale_to_fit = false );

        /**
         * Resolve a candidate tile id (following looks_like fallbacks) and return
         * the id of an existing sprite, or an empty string if none is found.
         * Public wrapper around find_tile_looks_like for callers outside the
         * renderer (e.g. per-ammo bullet sprite lookup in ballistics).
         */
        std::string find_bullet_sprite_id( const std::string &id, TILE_CATEGORY category );

        // 3D-only: resolves the fg/bg sprites with the selection logic
        // draw_from_id_string_internal + draw_sprite_at use for 2D.
        bool resolve_sprite_layers_3d( const std::string &id, TILE_CATEGORY category,
                                       const tripoint_bub_ms &p, int subtile, int rota,
                                       bool force_rota, sprite_layers_3d &out,
                                       const std::string &variant = "",
                                       const std::optional<color_grading_mask> &mask = std::nullopt,
                                       bool frozen_fallback = false );

        // 3D-only: the paper-doll overlay lookup 2D's draw_entity_with_overlays
        // performs through find_overlay_looks_like.
        bool find_overlay_looks_like_3d( bool male, const std::string &overlay,
                                         const std::string &variant, std::string &draw_id );

        // Multitile subtile + rotation for the terrain/furniture at p.
        void get_terrain_rota_subtile( const tripoint_bub_ms &p, int &rota, int &subtile );
        void get_furniture_rota_subtile( const tripoint_bub_ms &p, int &rota, int &subtile );

        // 3D-only: the connection subtile/rotation draw_field_or_item derives
        // from neighboring tiles carrying the same field (get_tile_values).
        void get_field_rota_subtile_3d( int field_id, const std::array<int, 4> &neighborhood,
                                        int &subtile, int &rotation );

    protected:
        /** How many rows and columns of tiles fit into given dimensions. */
        point get_window_base_tile_counts( const point &size ) const;
        static point get_window_base_tile_counts(
            const point &size, const point &tile_size, bool iso );
        /** Coordinate range of tiles at relative z-level that fit in dimensions. */
        half_open_rectangle<point> get_window_any_tile_range( const point &size, int z ) const;
        /** Coordinate range of fully shown tiles that fit into dimensions. */
        half_open_rectangle<point> get_window_full_base_tile_range( const point &size ) const;

        std::optional<tile_lookup_res> find_tile_with_season( const std::string &id ) const;

        std::optional<tile_lookup_res>
        find_tile_looks_like( const std::string &id, TILE_CATEGORY category, const std::string &variant,
                              int looks_like_jumps_limit = 10 ) const;

        bool find_overlay_looks_like( bool male, const std::string &overlay, const std::string &variant,
                                      std::string &draw_id );

    private:
        unsigned int resolve_sprite_seed( const map &here, const std::string &found_id,
                                          TILE_CATEGORY category, const tripoint_bub_ms &pos ) const;
        bool draw_from_id_string_internal( const std::string &id, const tripoint_bub_ms &pos, int subtile,
                                           int rota,
                                           lit_level ll, int retract, bool apply_night_vision_goggles, int &height_3d );
        bool draw_from_id_string_internal( const std::string &id, TILE_CATEGORY category,
                                           const std::string &subcategory, const tripoint_bub_ms &pos, int subtile, int rota,
                                           lit_level ll, int retract, bool apply_night_vision_goggles, int &height_3d, int intensity_level,
                                           const std::string &variant, const point &offset );
    protected:
        bool draw_from_id_string( const std::string &id, const tripoint_bub_ms &pos, int subtile, int rota,
                                  lit_level ll,
                                  bool apply_night_vision_goggles );
        bool draw_from_id_string( const std::string &id, const tripoint_abs_omt &pos, int subtile, int rota,
                                  lit_level ll,
                                  bool apply_night_vision_goggles ) {
            // tripoint_abs_omt coordinates are cast to tripoint_bub_ms and forwarded.
            return draw_from_id_string( id, tripoint_bub_ms( pos.raw() ), subtile, rota, ll,
                                        apply_night_vision_goggles );
        }
        bool draw_from_id_string( const std::string &id, TILE_CATEGORY category,
                                  const std::string &subcategory, const tripoint_bub_ms &pos, int subtile, int rota,
                                  lit_level ll, bool apply_night_vision_goggles );
        bool draw_from_id_string( const std::string &id, TILE_CATEGORY category,
                                  const std::string &subcategory, const tripoint_abs_omt &pos, int subtile, int rota,
                                  lit_level ll, bool apply_night_vision_goggles ) {
            return draw_from_id_string( id, category, subcategory, tripoint_bub_ms( pos.raw() ), subtile, rota,
                                        ll, apply_night_vision_goggles );
        }
        bool draw_from_id_string( const std::string &id, TILE_CATEGORY category,
                                  const std::string &subcategory, const tripoint_bub_ms &pos, int subtile, int rota,
                                  lit_level ll, bool apply_night_vision_goggles, int &height_3d );
        bool draw_from_id_string( const std::string &id, TILE_CATEGORY category,
                                  const std::string &subcategory, const tripoint_abs_omt &pos, int subtile, int rota,
                                  lit_level ll, bool apply_night_vision_goggles, int &height_3d ) {
            return draw_from_id_string( id, category, subcategory, tripoint_bub_ms( pos.raw() ), subtile, rota,
                                        ll, apply_night_vision_goggles, height_3d );
        }
        bool draw_from_id_string( const std::string &id, TILE_CATEGORY category,
                                  const std::string &subcategory, const tripoint_bub_ms &pos, int subtile, int rota,
                                  lit_level ll, bool apply_night_vision_goggles, int &height_3d, int intensity_level );
        bool draw_from_id_string( const std::string &id, TILE_CATEGORY category,
                                  const std::string &subcategory, const tripoint_bub_ms &pos, int subtile, int rota,
                                  lit_level ll, bool apply_night_vision_goggles, int &height_3d, int intensity_level,
                                  const std::string &variant );
        bool draw_from_id_string( const std::string &id, TILE_CATEGORY category,
                                  const std::string &subcategory, const tripoint_bub_ms &pos, int subtile, int rota,
                                  lit_level ll, bool apply_night_vision_goggles, int &height_3d, int intensity_level,
                                  const std::string &variant, const point &offset );
        bool draw_sprite_at(
            const tile_type &tile, const weighted_int_list<std::vector<int>> &svlist,
            const point &, unsigned int loc_rand, bool rota_fg, int rota,
            const tile_render_params &rp, int retract, int &height_3d, const point &offset,
            bool allow_diagonal_rota = false );
        bool draw_tile_at( const tile_type &tile, const point &, unsigned int loc_rand, int rota,
                           const tile_render_params &rp, int retract, int &height_3d,
                           const point &offset, bool allow_diagonal_rota = false );

        /* Tile Picking */

        /** Map memory */
        const memorized_tile &get_terrain_memory_at( const tripoint_abs_ms &p ) const;
        const memorized_tile &get_furniture_memory_at( const tripoint_abs_ms &p ) const;
        const memorized_tile &get_trap_memory_at( const tripoint_abs_ms &p ) const;
        const memorized_tile &get_vpart_memory_at( const tripoint_abs_ms &p ) const;

        /** Drawing Layers */
        bool would_apply_vision_effects( visibility_type visibility ) const;
        bool apply_vision_effects( const tripoint_bub_ms &pos, visibility_type visibility, int &height_3d );
        void draw_square_below( const point_bub_ms &p, const nc_color &col, int sizefactor );
        bool draw_layer_view( const tile_layer_view &view, int &height_3d );
        bool draw_terrain( const tripoint_bub_ms &p, lit_level ll, int &height_3d,
                           const std::array<bool, 5> &invisible );
        bool draw_furniture( const tripoint_bub_ms &p, lit_level ll, int &height_3d,
                             const std::array<bool, 5> &invisible );
        bool draw_graffiti( const tripoint_bub_ms &p, lit_level ll, int &height_3d,
                            const std::array<bool, 5> &invisible );
        bool draw_trap( const tripoint_bub_ms &p, lit_level ll, int &height_3d,
                        const std::array<bool, 5> &invisible );
        bool draw_part_con( const tripoint_bub_ms &p, lit_level ll, int &height_3d,
                            const std::array<bool, 5> &invisible );
        bool draw_field_or_item( const tripoint_bub_ms &p, lit_level ll, int &height_3d,
                                 const std::array<bool, 5> &invisible );
        bool draw_vpart( const tripoint_bub_ms &p, lit_level ll, int &height_3d,
                         const std::array<bool, 5> &invisible, bool roof );
        bool draw_vpart_no_roof( const tripoint_bub_ms &p, lit_level ll, int &height_3d,
                                 const std::array<bool, 5> &invisible );
        bool draw_vpart_roof( const tripoint_bub_ms &p, lit_level ll, int &height_3d,
                              const std::array<bool, 5> &invisible );
        std::optional<std::pair<std::string, std::string>> resolve_subtile_vpart_tile(
                    const vehicle_part_sprite &entry ) const;
        int subtile_vpart_z_order( const vehicle_part_sprite &entry ) const;
        bool draw_subtile_vpart_entry( const vehicle_part_sprite &entry,
                                       const tripoint_bub_ms &p, lit_level ll, int &height_3d,
                                       subtile_vpart_pass pass = subtile_vpart_pass::all );
        bool draw_subtile_vparts_in_tile( const tile_render_info::sprite &cap,
                                          const tripoint_bub_ms &p, lit_level ll, int &height_3d,
                                          const std::array<bool, 5> &invisible, bool roof );
        void flush_subtile_pass_for_z();
        void apply_subtile_sprite_geometry( const tile_type &tile, int sprite_count,
                                            int sprite_num, bool rotate_sprite,
                                            sprite_geometry_input &geometry_input ) const;
        bool draw_subtile_vehicle_preview(
            const catacurses::window &w_disp, const vehicle &veh,
            const point_rel_ms &cursor_vp_mount, int &cpart,
            const std::optional<std::pair<point_rel_ms, point_rel_ms>> &selection, int deck,
            const point &win_px_beg, const point &win_px_size );
        bool defer_or_offset_subtile_critter( const map &here, const tripoint_bub_ms &p,
                                              lit_level ll, int height_3d,
                                              const std::array<bool, 5> &invisible, point &off );
        void draw_subtile_cursor_marker( const tripoint_bub_ms &p );
        std::optional<RGBColor> get_vpart_tint( const vehicle &veh,
                                                const tripoint_rel_ms &mount ) const;
        std::optional<creature_render_view> capture_critter_view( const tripoint_bub_ms &p,
                bool invisible ) const;
        void draw_entity_view( const entity_render_view &view, const tripoint_bub_ms &p,
                               lit_level ll, int &height_3d );
        bool draw_critter_at( const tripoint_bub_ms &p, lit_level ll, int &height_3d,
                              const std::array<bool, 5> &invisible );
        bool draw_critter_above( const tripoint_bub_ms &p, lit_level ll, int &height_3d,
                                 const std::array<bool, 5> &invisible );

        point m_entity_draw_offset;
        bool draw_zone_mark( const tripoint_bub_ms &p, lit_level ll, int &height_3d,
                             const std::array<bool, 5> &invisible );
        bool draw_zombie_revival_indicators( const tripoint_bub_ms &pos, lit_level ll, int &height_3d,
                                             const std::array<bool, 5> &invisible );
        void draw_zlevel_overlay( const tripoint_bub_ms &p, lit_level ll, int &height_3d );
        void flush_sprite_shader_for_untextured_draw();
        void draw_entity_with_overlays( const Character &ch, const tripoint_bub_ms &p, lit_level ll,
                                        int &height_3d, FacingDirection facing_override = FacingDirection::NONE );
        void draw_entity_with_overlays( const Character &ch, const tripoint_abs_omt &p, lit_level ll,
                                        int &height_3d ) {
            draw_entity_with_overlays( ch, tripoint_bub_ms( p.raw() ), ll, height_3d );
        }

        void draw_entity_with_overlays( const monster &mon, const tripoint_bub_ms &p, lit_level ll,
                                        int &height_3d );

        bool draw_item_highlight( const tripoint_bub_ms &pos, int &height_3d );

    public:
        bool draw_vehicle_preview( const catacurses::window &w_disp, const vehicle &veh,
                                   const point_rel_ms &cursor_vp_mount, int &cpart,
                                   const std::optional<std::pair<point_rel_ms, point_rel_ms>> &selection = std::nullopt,
                                   int deck = 0 );

        /** Convert a click/hover buffer coordinate inside w_disp into a mount cursor delta. */
        std::optional<point_rel_ms> vehicle_preview_click_delta(
            const catacurses::window &w_disp, const vehicle &veh, const point &coord_px );

        /** Convert an inclusive mount rectangle to pixels in the fixed vehicle preview layout. */
        static SDL_Rect vehicle_preview_selection_rect( const point_rel_ms &first,
                const point_rel_ms &second, const point_rel_ms &cursor_vp_mount,
                const point &center_px, const point &tile_size );

        SDL_Texture *render_character_preview( const Character &ch, int scale, int &out_w,
                                               int &out_h );

#include "legacy_frontends/sdl/cata_tiles_hdr_anim.h" // IWYU pragma: export

        void set_disable_occlusion( bool val );

        void load_tileset( const std::string &tileset_id, bool precheck = false,
                           bool force = false, bool pump_events = false, bool terrain = false );
        void reinit();

        bool is_isometric() const {
            return tileset_ptr->is_isometric();
        }
        int get_tile_height() const {
            return tile_height;
        }
        int get_tile_width() const {
            return tile_width;
        }
        half_open_rectangle<point> get_max_tile_extent() const {
            return max_tile_extent;
        }
        void do_tile_loading_report();
        std::optional<point> tile_to_player( const point &colrow ) const;
        static std::optional<point_bub_ms> tile_to_player(
            const point &colrow, const point_bub_ms &o,
            const point &base_tile_cnt, bool iso );
        point player_to_tile( const point_bub_ms &pos ) const;
        point player_to_screen( const point_bub_ms &pos ) const;
        point player_to_screen( const point_abs_omt &pos ) const {
            return player_to_screen( point_bub_ms( pos.raw() ) );
        }
        static point_bub_ms screen_to_player(
            const point &scr_pos, const point &tile_size,
            const point &win_size, const point_bub_ms &center,
            bool iso );
        static std::pair<point_bub_ms, point> screen_to_player_subtile(
            const point &scr_pos, const point &tile_size,
            const point &win_size, const point_bub_ms &center,
            bool iso );
        static std::vector<options_manager::id_and_option> build_renderer_list();
        // "auto", then every GPU driver SDL was built with
        static std::vector<options_manager::id_and_option> build_gpu_backend_list();
        static std::vector<options_manager::id_and_option> build_display_list();
        // Experimental 3D camera overlay/visibility toggles bound to zoom actions.
        static bool handle_render3d_zoom_action( bool zoom_in );
    private:
        friend struct cata_tiles_om_drawer;
        std::pair<std::string, bool> get_omt_id_rotation_and_subtile( const tripoint_abs_omt &omp,
                int &rota, int &subtile );

#include "legacy_frontends/sdl/cata_tiles_hdr_members.h" // IWYU pragma: export

    public:
        // True if the last draw() rendered any animated tiles.
        bool has_animated_tiles() const {
            return has_animated_tiles_;
        }

        // True if the minimap rendered critters with blinking beacons.
        bool has_blinking_minimap() const;

        // Drop the pixel minimap's renderer-owned resources and cache so
        // they rebuild against the live renderer on the next draw.
        void reset_minimap();
        void reset_character_preview();

        // Drop the scratch silhouette mask target so the next tinted ortho
        // draw reallocates it against the live renderer.
        void reset_tint_mask();
        void reset_snow_texture();

        // Draw caches persist data between draws and are only recalculated when dirty
        void set_draw_cache_dirty();

        std::string memory_map_mode = "color_pixel_sepia";
};

#endif // CATA_SRC_CATA_TILES_H
