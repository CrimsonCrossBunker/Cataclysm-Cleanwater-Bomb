#pragma once
#ifndef CATA_SRC_CATA_TILES_H
#define CATA_SRC_CATA_TILES_H

#include <atomic>
#include <bitset>
#include <string_view>

#include "domains/character/pimpl.h"
#include "domains/map/mapdata.h"
#include "domains/systems/options.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/sdl/cata_shader.h"
#include "legacy_frontends/sdl/sdl_geometry.h"
#include "legacy_frontends/sdl/vehicle_compositor.h"

namespace cata_shader
{
class variant_pass;
} // namespace cata_shader

// Maps draw-dispatch inputs to the variant_kind enum the GPU shader path consumes.
enum class lit_level : uint8_t;
cata_shader::variant_kind compute_variant_kind( lit_level ll, bool use_nv_tiles );

class Character;
class creature_tracker;
class map;
class memorized_tile;
class monster;
class nc_color;
class pixel_minimap;
class sprite_command_frame;
class tile_lookup_frame;
class vehicle;
enum class direction : unsigned int;
enum class snow_cover : uint8_t;
enum class visibility_type : int;
struct creature_render_view;
struct dynamic_tile_context;
struct entity_render_view;
struct explosion_light;
struct field_render_view;
struct item_layer_view;
struct level_cache;
struct render_world_snapshot;
struct sprite_command_frame_fwd;
struct sprite_draw_command;
struct sprite_geometry_input;
struct sprite_screen_bounds;
struct tile_layer_view;
struct tile_render_info;
struct tile_tint;
struct tint_sprite_record;
struct vehicle_part_sprite;
struct visibility_variables;

namespace catacurses
{
class window;
} // namespace catacurses

// IWYU pragma: begin_exports
#include "legacy_frontends/sdl/cata_tiles_types.h"
#include "legacy_frontends/sdl/cata_tiles_tileset.h"
#include "legacy_frontends/sdl/cata_tiles_effects.h"
#include "legacy_frontends/sdl/cata_tiles_state.h"
// IWYU pragma: end_exports

class cata_tiles : public cata_tiles_effects, protected cata_tiles_render_state
{
        friend class cata_tiles_test_helper;
        friend struct renderer_recovery_test_support;
        friend struct cata_tiles_om_drawer;

    public:
        cata_tiles( const SDL_Renderer_Ptr &render, const GeometryRenderer_Ptr &geometry,
                    tileset_cache &cache );
        ~cata_tiles();

        void set_draw_scale( int scale );
        struct sim_viewport_proj;
        void set_draw_scale_exact( double scale );
        void on_options_changed();
        smooth_lighting::lighting_status effective_lighting() const {
            return lighting_status_;
        }
        static std::optional<smooth_lighting::light_anchor> default_light_anchor(
            TILE_CATEGORY category, const std::string &id );
        static cata_shader::memory_look memory_look_from_options(
            std::optional<cata_shader::memory_preset> active );
        bool is_valid() {
            return tileset_ptr != nullptr;
        }
        const texture *ui_sprite( const std::string &id ) const;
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
        void publish_viewport_geometry( const point &dest, int width, int height );
        ccb::session::RenderViewportGeometry latest_viewport_geometry() const;
        void capture_sim_snapshot( const point &dest, const tripoint_bub_ms &center,
                                   int width, int height, const point &op_shift,
                                   std::shared_ptr<const ccb::session::RenderSidebarSnapshot> sidebar,
                                   bool capture_minimap,
                                   std::shared_ptr<const ccb::session::RenderWeatherSnapshot> weather = nullptr );
        void capture_sim_snapshot_async(
            const tripoint_bub_ms &center,
            std::shared_ptr<const ccb::session::RenderSidebarSnapshot> sidebar,
            std::shared_ptr<const ccb::session::RenderWeatherSnapshot> weather = nullptr );
        bool draw_from_published_snapshot( const point &dest, int width, int height,
                                           std::multimap<point, formatted_text> &overlay_strings,
                                           color_block_overlay_container &color_blocks );
        bool acquire_latest_snapshot();
        bool has_published_snapshot() const;
        std::uint64_t published_snapshot_count() const;
        bool has_pending_vfx_events() const;
        bool is_external_draw_cache_dirty() const;
        std::optional<ccb::session::RenderFrameHeader> latest_snapshot_header() const;
        std::shared_ptr<const ccb::session::RenderSidebarSnapshot> latest_sidebar_snapshot() const;
        std::shared_ptr<const ccb::session::RenderMinimapSnapshot> latest_minimap_snapshot() const;
        void enqueue_vfx_event( ccb::session::RenderVfxEvent ev );
        void drain_vfx_events();
        void draw_om( const point &dest, const tripoint_abs_omt &center_abs_omt, bool blink );

        /** Minimap functionality */
        void draw_minimap( const point &dest, const tripoint_bub_ms &center,
                           int width, int height, bool force_scale_to_fit = false );
        bool draw_minimap_from_latest_snapshot( const point &dest, int width, int height,
                                                bool force_scale_to_fit = false );

        std::string find_bullet_sprite_id( const std::string &id, TILE_CATEGORY category );

        bool resolve_sprite_layers_3d( const std::string &id, TILE_CATEGORY category,
                                       const tripoint_bub_ms &p, int subtile, int rota,
                                       bool force_rota, sprite_layers_3d &out,
                                       const std::string &variant = "",
                                       const std::optional<color_grading_mask> &mask = std::nullopt,
                                       bool frozen_fallback = false );

        // 3D-only: HSV recolor for painted vehicle parts and paper-doll overlay lookup.
        std::optional<texture_draw_data> resolve_tinted_sprite_3d( int sprite_index,
                const RGBColor &tint, std::shared_ptr<SDL_Texture> &owner );
        bool find_overlay_looks_like_3d( bool male, const std::string &overlay,
                                         const std::string &variant, std::string &draw_id );

        void get_terrain_rota_subtile( const tripoint_bub_ms &p, int &rota, int &subtile );
        void get_furniture_rota_subtile( const tripoint_bub_ms &p, int &rota, int &subtile );
        void get_field_rota_subtile_3d( int field_id, const std::array<int, 4> &neighborhood,
                                        int &subtile, int &rotation );

        bool draw_vehicle_preview( const catacurses::window &w_disp, const vehicle &veh,
                                   const point_rel_ms &cursor_vp_mount, int &cpart,
                                   const std::optional<std::pair<point_rel_ms, point_rel_ms>> &selection = std::nullopt,
                                   int deck = 0, bool coarse = false, bool show_anchors = true );
        std::optional<point_rel_ms> vehicle_preview_click_delta(
            const catacurses::window &w_disp, const vehicle &veh, const point &coord_px,
            bool coarse = false );
        static SDL_Rect vehicle_preview_selection_rect( const point_rel_ms &first,
                const point_rel_ms &second, const point_rel_ms &cursor_vp_mount,
                const point &center_px, const point &tile_size );

        SDL_Texture *render_character_preview( const Character &ch, int scale, int &out_w,
                                               int &out_h );

        void draw_explosion_frame();
        void draw_custom_explosion_frame();
        void draw_explosion_light_frame( int view_z );
        void draw_bullet_anim_frame( int view_z );
        void draw_sct_frame( int view_z, std::multimap<point, formatted_text> &overlay_strings );
        void draw_bullet_frame();
        void draw_hit_frame();
        void draw_footsteps_frame( const tripoint_bub_ms &center );
        void draw_line();
        void init_draw_cursor( const tripoint_bub_ms &p,
                               std::optional<point> subtile = std::nullopt );
        void draw_cursor();
        void init_draw_highlight( const tripoint_bub_ms &p );
        void draw_highlight();
        void draw_highlights( int view_z );
        void draw_weather_frame();
        void draw_sct_frame( std::multimap<point, formatted_text> &overlay_strings );
        void draw_zones_frame();
        void draw_async_anim();
        void load_tileset( const std::string &tileset_id, bool precheck = false,
                           bool force = false, bool pump_events = false, bool terrain = false );
        void prewarm_smooth_lighting();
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
            const point &win_size, const point_bub_ms &center, bool iso );
        static std::pair<point_bub_ms, point> screen_to_player_subtile(
            const point &scr_pos, const point &tile_size,
            const point &win_size, const point_bub_ms &center, bool iso );
        static std::vector<options_manager::id_and_option> build_renderer_list();
        static std::vector<options_manager::id_and_option> build_gpu_backend_list();
        static std::vector<options_manager::id_and_option> build_display_list();
        static bool handle_render3d_zoom_action( bool zoom_in );

        bool has_animated_tiles() const {
            return has_animated_tiles_;
        }
        bool has_blinking_minimap() const;
        void reset_minimap();
        void reset_character_preview();
        void reset_tint_mask();
        void reset_snow_texture();
        void reset_vehicle_compositor();
        void abandon_vehicle_compositor();
        void set_draw_cache_dirty();

        std::string memory_map_mode = "color_pixel_sepia";

    protected:
        point get_window_base_tile_counts( const point &size ) const;
        static point get_window_base_tile_counts(
            const point &size, const point &tile_size, bool iso );
        half_open_rectangle<point> get_window_any_tile_range( const point &size, int z ) const;
        half_open_rectangle<point> get_window_full_base_tile_range( const point &size ) const;

        std::optional<tile_lookup_res> find_tile_with_season( const std::string &id ) const;
        std::optional<tile_lookup_res> find_tile_looks_like(
            const std::string &id, TILE_CATEGORY category, const std::string &variant,
            int looks_like_jumps_limit = 10 ) const;
        bool find_overlay_looks_like( bool male, const std::string &overlay,
                                      const std::string &variant, std::string &draw_id );

        bool draw_from_id_string( const std::string &id, const tripoint_bub_ms &pos, int subtile,
                                  int rota, lit_level ll, bool apply_night_vision_goggles );
        bool draw_from_id_string( const std::string &id, const tripoint_abs_omt &pos, int subtile,
                                  int rota, lit_level ll, bool apply_night_vision_goggles ) {
            return draw_from_id_string( id, tripoint_bub_ms( pos.raw() ), subtile, rota, ll,
                                        apply_night_vision_goggles );
        }
        bool draw_from_id_string( const std::string &id, TILE_CATEGORY category,
                                  const std::string &subcategory, const tripoint_bub_ms &pos,
                                  int subtile, int rota, lit_level ll,
                                  bool apply_night_vision_goggles );
        bool draw_from_id_string( const std::string &id, TILE_CATEGORY category,
                                  const std::string &subcategory, const tripoint_abs_omt &pos,
                                  int subtile, int rota, lit_level ll,
                                  bool apply_night_vision_goggles ) {
            return draw_from_id_string( id, category, subcategory, tripoint_bub_ms( pos.raw() ),
                                        subtile, rota, ll, apply_night_vision_goggles );
        }
        bool draw_from_id_string( const std::string &id, TILE_CATEGORY category,
                                  const std::string &subcategory, const tripoint_bub_ms &pos,
                                  int subtile, int rota, lit_level ll,
                                  bool apply_night_vision_goggles, int &height_3d );
        bool draw_from_id_string( const std::string &id, TILE_CATEGORY category,
                                  const std::string &subcategory, const tripoint_abs_omt &pos,
                                  int subtile, int rota, lit_level ll,
                                  bool apply_night_vision_goggles, int &height_3d ) {
            return draw_from_id_string( id, category, subcategory, tripoint_bub_ms( pos.raw() ),
                                        subtile, rota, ll, apply_night_vision_goggles, height_3d );
        }
        bool draw_from_id_string( const std::string &id, TILE_CATEGORY category,
                                  const std::string &subcategory, const tripoint_bub_ms &pos,
                                  int subtile, int rota, lit_level ll,
                                  bool apply_night_vision_goggles, int &height_3d,
                                  int intensity_level );
        bool draw_from_id_string( const std::string &id, TILE_CATEGORY category,
                                  const std::string &subcategory, const tripoint_bub_ms &pos,
                                  int subtile, int rota, lit_level ll,
                                  bool apply_night_vision_goggles, int &height_3d,
                                  int intensity_level, const std::string &variant );
        bool draw_from_id_string( const std::string &id, TILE_CATEGORY category,
                                  const std::string &subcategory, const tripoint_bub_ms &pos,
                                  int subtile, int rota, lit_level ll,
                                  bool apply_night_vision_goggles, int &height_3d,
                                  int intensity_level, const std::string &variant,
                                  const point &offset );
        bool draw_sprite_at(
            const tile_type &tile, const weighted_int_list<std::vector<int>> &svlist,
            const point &, unsigned int loc_rand, bool rota_fg, int rota,
            const tile_render_params &rp, int retract, int &height_3d, const point &offset,
            bool allow_diagonal_rota = false );
        bool draw_tile_at( const tile_type &tile, const point &, unsigned int loc_rand, int rota,
                           const tile_render_params &rp, int retract, int &height_3d,
                           const point &offset, bool allow_diagonal_rota = false );

        const memorized_tile &get_terrain_memory_at( const tripoint_abs_ms &p ) const;
        const memorized_tile &get_furniture_memory_at( const tripoint_abs_ms &p ) const;
        const memorized_tile &get_trap_memory_at( const tripoint_abs_ms &p ) const;
        const memorized_tile &get_vpart_memory_at( const tripoint_abs_ms &p ) const;

        bool would_apply_vision_effects( visibility_type visibility ) const;
        bool apply_vision_effects( const tripoint_bub_ms &pos, visibility_type visibility,
                                   int &height_3d );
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
        void flush_subtile_pass_for_z( int cur_zlevel, int center_z );
        void prepare_subtile_vehicles_prepass( const render_world_snapshot &snap );
        void draw_composited_vehicles_bucket_for_z(
            const render_world_snapshot &snap, int cur_zlevel, int center_z,
            ccb::domains::vehicles::render_plan::composite_bucket bucket,
            bool emissive_pass = false );
        void apply_subtile_sprite_geometry( const tile_type &tile, int sprite_count,
                                            int sprite_num, bool rotate_sprite,
                                            sprite_geometry_input &geometry_input ) const;
        bool draw_subtile_vehicle_preview(
            const catacurses::window &w_disp, const vehicle &veh,
            const point_rel_ms &cursor_vp_mount, int &cpart,
            const std::optional<std::pair<point_rel_ms, point_rel_ms>> &selection, int deck,
            const point &win_px_beg, const point &win_px_size, bool coarse, bool show_anchors );
        bool defer_or_offset_subtile_critter( const render_world_snapshot &snap, const tripoint_bub_ms &p,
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
        bool draw_zone_mark( const tripoint_bub_ms &p, lit_level ll, int &height_3d,
                             const std::array<bool, 5> &invisible );
        bool draw_zombie_revival_indicators( const tripoint_bub_ms &pos, lit_level ll,
                                             int &height_3d,
                                             const std::array<bool, 5> &invisible );
        void draw_zlevel_overlay( const tripoint_bub_ms &p, lit_level ll, int &height_3d );
        void flush_sprite_shader_for_untextured_draw();
        void draw_entity_with_overlays( const Character &ch, const tripoint_bub_ms &p, lit_level ll,
                                        int &height_3d,
                                        FacingDirection facing_override = FacingDirection::NONE );
        void draw_entity_with_overlays( const Character &ch, const tripoint_abs_omt &p,
                                        lit_level ll, int &height_3d ) {
            draw_entity_with_overlays( ch, tripoint_bub_ms( p.raw() ), ll, height_3d );
        }
        void draw_entity_with_overlays( const monster &mon, const tripoint_bub_ms &p, lit_level ll,
                                        int &height_3d );
        bool draw_item_highlight( const tripoint_bub_ms &pos, int &height_3d );

        template <typename maptype>
        void tile_loading_report_map( const maptype &tiletypemap, TILE_CATEGORY category,
                                      const std::string &prefix = "" );
        template <typename Sequence>
        void tile_loading_report_seq_types( const Sequence &tiletypes, TILE_CATEGORY category,
                                            const std::string &prefix = "" );
        template <typename Sequence>
        void tile_loading_report_seq_ids( const Sequence &tiletypes, TILE_CATEGORY category,
                                          const std::string &prefix = "" );
        template <typename basetype>
        void tile_loading_report_count( size_t count, TILE_CATEGORY category,
                                        const std::string &prefix = "" );
        template<typename Iter, typename Func>
        void lr_generic( Iter begin, Iter end, Func id_func, TILE_CATEGORY category,
                         const std::string &prefix );
        void tile_loading_report_dups();
        void init_light();
        void ensure_tint_mask_texture( int w, int h );
        void note_lighting_status( smooth_lighting::lighting_status s );
        bool begin_smooth_lighting( const render_world_snapshot &snap,
                                    const half_open_rectangle<point> &fill_area, int min_z,
                                    int max_z );
        smooth_lighting::lit_quad_params prepare_lit_sprite( const texture &tex,
                const SDL_Rect &dst, smooth_lighting::quarter_turn turn, CataFlipMode flip,
                const tripoint_bub_ms &pos, const point &anchor, bool standing );

        const SDL_Renderer_Ptr &renderer;
        const GeometryRenderer_Ptr &geometry;
        tileset_cache &cache;

    private:
        pimpl<pixel_minimap> minimap;
        struct tinted_tile_scratch;
        struct row_sprite_entry;

        unsigned int resolve_sprite_seed( const std::string &found_id,
                                          TILE_CATEGORY category,
                                          const tripoint_bub_ms &pos ) const;
        bool draw_from_id_string_internal( const std::string &id, const tripoint_bub_ms &pos,
                                           int subtile, int rota, lit_level ll, int retract,
                                           bool apply_night_vision_goggles, int &height_3d );
        bool draw_from_id_string_internal( const std::string &id, TILE_CATEGORY category,
                                           const std::string &subcategory,
                                           const tripoint_bub_ms &pos, int subtile, int rota,
                                           lit_level ll, int retract,
                                           bool apply_night_vision_goggles, int &height_3d,
                                           int intensity_level, const std::string &variant,
                                           const point &offset );
        std::pair<std::string, bool> get_omt_id_rotation_and_subtile( const tripoint_abs_omt &omp,
                int &rota, int &subtile );

        void apply_smooth_terrain_camera( const tripoint_bub_ms &center,
                                          const tripoint_abs_ms &center_abs,
                                          int width, int height, const point &dest,
                                          double subtile_dx = 0.0, double subtile_dy = 0.0 );
        void setup_draw_viewport_and_memory( map &here, avatar &you, const sim_viewport_proj &proj,
                                             const tripoint_bub_ms &center, int width, int height,
                                             std::vector<half_open_rectangle<point>> &z_any_tile_range,
                                             const point &min_visible, const point &max_visible,
                                             point &screen_min, point &screen_max,
                                             bool underwater_view, const point &op_shift );
        void rebuild_draw_cache_grid( map &here, avatar &you, const sim_viewport_proj &proj,
                                      const visibility_variables &cache,
                                      const tripoint_bub_ms &center, int width, int height,
                                      int draw_min_z, const point &min_visible,
                                      const point &max_visible,
                                      const half_open_rectangle<point> &top_any_tile_range,
                                      bool underwater_view, visibility_type offscreen_type,
                                      const std::map<tripoint_bub_ms, int> &npc_attack_rating_map,
                                      int max_npc_effectiveness );
        void rebuild_draw_cache_column( map &here, avatar &you, const sim_viewport_proj &proj,
                                        const visibility_variables &cache,
                                        const std::vector<const level_cache *> &draw_levels,
                                        const tripoint_bub_ms &center, int draw_min_z,
                                        const point &min_visible, const point &max_visible,
                                        bool underwater_view, visibility_type offscreen_type,
                                        const std::map<tripoint_bub_ms, int> &npc_attack_rating_map,
                                        int max_npc_effectiveness, creature_tracker &creatures,
                                        const point &tile_pt, int row );
        void capture_debug_tile_overlays( map &here, const sim_viewport_proj &proj,
                                          const tripoint_bub_ms &pos,
                                          int center_z, const std::array<bool, 5> &invisible,
                                          const std::map<tripoint_bub_ms, int> &npc_attack_rating_map,
                                          int max_npc_effectiveness );
        void capture_tile_static_layers( map &here, const avatar &you, const tripoint_bub_ms &pos,
                                         const std::array<bool, 5> &invisible,
                                         tile_render_info &target_entry ) const;
        tile_preparation::frame::lease acquire_and_run_tile_preparation(
            const render_world_snapshot &snap, const tripoint_bub_ms &center, int cur_zlevel,
            const half_open_rectangle<point> &top_any_tile_range,
            const std::vector<half_open_rectangle<point>> &z_any_tile_range,
            bool tint_overlay );
        void draw_z_levels_and_overlays( render_world_snapshot &snap,
                                         const tripoint_bub_ms &center, int width, int height,
                                         const half_open_rectangle<point> &top_any_tile_range,
                                         const std::vector<half_open_rectangle<point>> &z_any_tile_range,
                                         sprite_command_frame &command_frame, bool &draw_aborted,
                                         std::optional<int> &invalid_silhouette_sprite );
        void draw_zlevel_rows( render_world_snapshot &snap, const tripoint_bub_ms &center,
                               int cur_zlevel,
                               const half_open_rectangle<point> &cur_any_tile_range,
                               bool zlev_has_color, bool iso, bool shader_tint,
                               bool captured_frame, bool do_draw_shadow,
                               const std::vector<decltype( &cata_tiles::draw_furniture )> &drawing_layers,
                               std::size_t &preparation_index,
                               std::vector<row_sprite_entry> &row_sprites,
                               std::vector<tinted_tile_scratch> &row_tinted,
                               sprite_command_frame &command_frame, bool &draw_aborted,
                               std::optional<int> &invalid_silhouette_sprite );
        void draw_single_row_layers( const render_world_snapshot &snap, const tripoint_bub_ms &center,
                                     int cur_zlevel, bool iso, bool shader_tint, bool do_draw_shadow,
                                     const std::vector<decltype( &cata_tiles::draw_furniture )> &drawing_layers,
                                     draw_points_cache_t::row_vec &points,
                                     std::vector<row_sprite_entry> &row_sprites );
        void prepare_row_sprites_and_tints( draw_points_cache_t::row_vec &row_points,
                                            const render_world_snapshot &snap, int cur_zlevel,
                                            int center_z, bool zlev_has_color, bool captured_frame,
                                            std::size_t &preparation_index,
                                            std::vector<row_sprite_entry> &row_sprites,
                                            std::vector<tinted_tile_scratch> &row_tinted );
        void draw_row_tint_overlay( int cur_zlevel, int center_z, bool iso,
                                    const std::vector<tinted_tile_scratch> &row_tinted,
                                    sprite_command_frame &command_frame, bool &draw_aborted,
                                    std::optional<int> &invalid_silhouette_sprite );
        void draw_ortho_tint_row( int cur_zlevel, int center_z,
                                  const std::vector<tinted_tile_scratch> &row_tinted,
                                  sprite_command_frame &command_frame, bool &draw_aborted,
                                  std::optional<int> &invalid_silhouette_sprite );
        void draw_deferred_glide_critters_for_z();
        void draw_deferred_glide_vparts_for_z( bool roof );
        void build_vehicle_z_cell_visibility(
            const render_world_snapshot &snap, int cur_zlevel,
            const half_open_rectangle<point> &cur_any_tile_range );
        void draw_composited_vehicles_floor_for_row(
            const render_world_snapshot &snap, int cur_zlevel, int center_z,
            const std::vector<row_sprite_entry> &row_sprites );
        void draw_active_map_animations( const render_world_snapshot &snap,
                                         const tripoint_bub_ms &center,
                                         std::multimap<point, formatted_text> &overlay_strings );
        void draw_post_layer_animations( const render_world_snapshot &snap,
                                         const tripoint_bub_ms &center,
                                         const half_open_rectangle<point> &top_any_tile_range,
                                         std::multimap<point, formatted_text> &overlay_strings );
        void capture_upper_wall_points( map &here, const sim_viewport_proj &proj,
                                        const visibility_variables &cache,
                                        const tripoint_bub_ms &center, int width, int height,
                                        const point &you_pos_xy, const point &min_visible,
                                        const point &max_visible,
                                        const half_open_rectangle<point> &top_any_tile_range );
        void capture_upper_wall_zlevel( map &here, const sim_viewport_proj &proj,
                                        const visibility_variables &cache,
                                        int zlevel, const half_open_rectangle<point> &range,
                                        const point &you_pos_xy, const point &min_visible,
                                        const point &max_visible );
        void draw_upper_wall_points_pass( const render_world_snapshot &snap, int &cur_zlevel,
                                          const tripoint_bub_ms &center, int width, int height,
                                          const half_open_rectangle<point> &top_any_tile_range,
                                          sprite_command_frame &command_frame,
                                          bool &draw_aborted );
        void draw_ground_snow_row( const render_world_snapshot &snap, int cur_zlevel, int center_z,
                                   bool iso, const std::vector<row_sprite_entry> &row_sprites );

        static unsigned sparse_layer_for( decltype( &cata_tiles::draw_furniture ) f );
        static std::vector<decltype( &cata_tiles::draw_furniture )> build_drawing_layers(
            const std::shared_ptr<const tileset> &tileset_ptr, bool zones_manager_open );
        int compute_occlusion_retract( const tripoint_bub_ms &pos, int retract ) const;
        bool try_draw_ascii_fallback( const std::string &id, const std::string &found_id,
                                      TILE_CATEGORY category, const tripoint_bub_ms &pos,
                                      int subtile, int rota, lit_level ll, int retract,
                                      bool nv_color_active, int &height_3d,
                                      const std::string &variant );
        bool finish_draw_matched_tile( const std::optional<tile_lookup_res> &res,
                                       const tile_type *tt, const std::string &found_id,
                                       TILE_CATEGORY category, const std::string &subcategory,
                                       const tripoint_bub_ms &pos, const point &screen_pos,
                                       int subtile, int rota, lit_level ll, int retract,
                                       bool nv_color_active, int &height_3d, const point &offset );
        const texture *resolve_lit_and_graded_sprite(
            int sprite_index, const tile_render_params &rp,
            cata_shader::variant_kind variant, bool shader_bound,
            std::optional<size_t> mask_fg = std::nullopt );
        void apply_sprite_lighting_command( const tile_type &tile, const tile_render_params &rp,
                                            const texture *sprite_tex, const point &p,
                                            const SDL_Rect &destination,
                                            smooth_lighting::quarter_turn render_turn,
                                            CataFlipMode render_flip, int width, int height,
                                            int retract, int height_3d, const point &offset,
                                            cata_shader::variant_kind variant, bool shader_bound,
                                            sprite_draw_command &command );
        bool draw_contextual_field_layer( const std::string &terfurn_key, const tripoint_bub_ms &p,
                                          lit_level ll, int &height_3d,
                                          const field_type_id &fld,
                                          const field_render_view &view );
        bool draw_contextual_item_layers( const tripoint_bub_ms &p, lit_level ll, int &height_3d,
                                          const dynamic_tile_context &tile,
                                          const std::vector<item_layer_view> &layer_items,
                                          bool &drawtop );
        bool draw_contextual_item_key( const std::string &terfurn_key, const tripoint_bub_ms &p,
                                       lit_level ll, int &height_3d,
                                       const std::vector<item_layer_view> &layer_items,
                                       bool &drawtop );
        bool draw_uppermost_item_at( const tripoint_bub_ms &p, lit_level ll, int &height_3d,
                                     const std::array<bool, 5> &invisible, bool it_overridden,
                                     const std::map<tripoint_bub_ms, std::tuple<itype_id, mtype_id, bool>>::const_iterator &it_override,
                                     bool drawtop );
        bool render_character_preview_work_pass( const Character &ch, int work_w, int work_h,
                sprite_screen_bounds &bounds );
        bool apply_critter_animation_offset( const render_world_snapshot &snap,
                                             const tripoint_bub_ms &p,
                                             lit_level ll, int height_3d,
                                             const std::array<bool, 5> &invisible, point &off,
                                             bool &deferred );
        void compute_active_critter_offset( const render_world_snapshot &snap,
                                            const tripoint_bub_ms &p, point &off );
        void draw_sct_ascii_effect( const sct_effect &eff, const point &screen_p, int fg );
        std::optional<shockwave_state> build_explosion_shockwave(
            const active_explosion_light &blast, const explosion_light &eff, float tile_px ) const;
        void draw_explosion_radial_tiles( const active_explosion_light &blast,
                                          const explosion_light &eff );

#if defined(TILES)
        std::unique_ptr<vehicle_compositor> m_vehicle_compositor;
        std::uint64_t m_vehicle_prepass_snapshot_gen = 0;
        std::unordered_map<point_bub_ms, vehicle_compositor_cell_vis> m_vehicle_z_cell_vis;
#endif
};

#endif // CATA_SRC_CATA_TILES_H
