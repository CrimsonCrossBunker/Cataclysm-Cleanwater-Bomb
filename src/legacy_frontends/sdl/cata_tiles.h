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
struct explosion_light;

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
    public:
        // Animation layers
        void init_explosion( const tripoint_bub_ms &p, int radius );
        void draw_explosion_frame();
        void void_explosion();

        void init_custom_explosion_layer( const std::map<tripoint_bub_ms, explosion_tile> &layer );
        void draw_custom_explosion_frame();
        void void_custom_explosion();

        // Modern explosion light overlay (phase one): a blended colour cover per
        // tile, driven by a 0..1 progress sweep, replacing the legacy sprites.
        // Registers (appends) a new asynchronous blast that advances itself each
        // frame; several may overlap. \p radius_tiles is the blast's max extent in
        // tiles (used to size the shockwave ring). \p per_ms / \p end_progress
        // drive the real-time sweep.  Returns a handle so the caller can cancel
        // the blast mid-flight via cancel_effect().
        effect_handle init_explosion_light( const std::map<tripoint_bub_ms, float> &intensity,
                                            const explosion_light_str_id &effect,
                                            const tripoint_bub_ms &center, float radius_tiles,
                                            float per_ms, float end_progress,
                                            bool circular_shockwave = true,
                                            shockwave_state::sw_shape shock_shape =
                                                shockwave_state::sw_shape::disc,
                                            const tripoint_bub_ms &shock_target = tripoint_bub_ms(),
                                            float shock_half_angle = 0.0f );
        // Advance all active explosion lights by real elapsed time and drop the
        // finished ones. Called once at the start of each draw().
        void advance_explosion_lights();
        // True while any explosion light overlay is playing. Used by the input loop
        // to raise its redraw rate so the blast plays smoothly while idle.
        bool has_explosion_light_anim() const {
            return !m_explosion_lights.empty();
        }
        void draw_explosion_light_frame( int view_z );
        void void_explosion_light();

        // --- Asynchronous bullet animation (ANIMATION_PROJECTILES_ASYNC) -----
        // Mirrors the explosion-light async model: a shot registers its visible
        // flight path here and returns immediately, so the game keeps running and
        // many units firing in one turn don't each block the main thread. The
        // animation advances by real elapsed time every frame.
        //   as_line  true  -> the whole path shows at once for a short life (the
        //                     BULLETS_AS_LASERS gun-line look).
        //            false -> a single bullet sprite sweeps tile-to-tile along the
        //                     path (the classic moving-dot look).
        // per_ms drives the sweep (dot) or the life countdown (line).
        // Returns a handle so the caller can cancel the tracer mid-flight.
        effect_handle init_bullet_anim( const std::vector<tripoint_bub_ms> &points,
                                        const std::vector<std::string> &sprites,
                                        const std::vector<int> &rotations,
                                        bool as_line, float per_ms );
        // Advance all active bullet animations by real elapsed time, dropping the
        // finished ones. Called once at the start of each draw().
        void advance_bullet_anims();
        // True while any async bullet animation is playing (raises idle redraw rate).
        bool has_bullet_anim() const {
            return !m_bullet_anims.empty();
        }
        void draw_bullet_anim_frame( int view_z );
        // Drop all in-flight bullet animations (used on tileset reload / renderer
        // recovery, like void_explosion_light), so stale tiles computed against old
        // metrics don't paint onto the rebuilt scene.
        void void_bullet_anim();

        // --- Asynchronous SCT (Scrolling Combat Text) ---
        // Fire-and-forget floating combat-text labels that rise and fade over real
        // time.  Follows the same async model as explosion lights and bullet anims:
        // the caller registers a label and returns immediately; the label advances
        // every draw frame and is cleaned up when its duration expires.  Lives
        // alongside the legacy overlay_strings SCT path (init_draw_sct / void_sct).
        // Returns a handle so the caller can cancel the label mid-flight.
        effect_handle init_sct( const tripoint_bub_ms &pos, const std::string &text, nc_color color,
                                float duration_ms = 800.0f );
        void advance_sct();
        bool has_sct() const {
            return !m_sct_effects.empty();
        }
        void draw_sct_frame( int view_z,
                             std::multimap<point, formatted_text> &overlay_strings );

        // --- Unified transient-effect advance ---
        // Advances all transient effects (explosion lights, bullet tracers,
        // creature move glides, SCT labels, highlights, screen shake) by real
        // elapsed time.  Called once at the start of draw() in place of the
        // individual advance_* calls.
        void advance_all_transient_effects();

        // Advance the sound-driven screen shake by real elapsed time. Called once at
        // the start of each draw(), alongside the other wall-clock animations.
        void advance_screen_shake_frame();
        // Capped elapsed-ms helper shared by the wall-clock present effects above:
        // returns the steady-clock ms since the tick stored in \p last_ms (which it
        // updates), clamped to one frame's worth, or 0 on the priming call.
        static int64_t capped_frame_dt_ms( std::optional<int64_t> &last_ms );

        void init_draw_bullet( const tripoint_bub_ms &p, std::string name, int rotation = 0 );
        void init_draw_bullets( const std::vector<tripoint_bub_ms> &ps,
                                const std::vector<std::string> &names, const std::vector<int> &rotations );
        void draw_bullet_frame();
        void void_bullet();

        // \p damage_fraction scales the reaction; \p dir_tiles is the knockback
        // direction (victim - attacker, in tiles; zero if unknown). \p dead skips
        // the reaction so a freshly-killed creature's bounce can't linger and get
        // mistakenly triggered when something else later steps onto the tile.
        void init_draw_hit( const Creature &critter, float damage_fraction = 1.0f,
                            const point &dir_tiles = point::zero, bool dead = false );
        void draw_hit_frame();
        void void_hit();
        // Prune expired hit animations.  Returns true if any were removed.
        bool expire_hit_animations();

        // --- Creature move animation (opt-in CREATURE_MOVE_ANIM) ---
        // Interpolation curve for the per-tile glide.
        enum class move_anim_curve : int {
            smooth = 0,   // ease-in-out horizontal glide
            parabola,     // smooth horizontal + symmetric half-tile vertical hop
            leap,         // backward bob + long hang over origin, then short quick fall
        };
        // Register (or restart) a glide for a creature that just moved from
        // \p from_abs to \p to_abs. New animations overwrite any existing one for
        // the same creature and play from the start, so they never block the game.
        // No-op when the option is off, on z-changes, or on jumps further than one
        // tile (teleports snap instantly). \p is_player gates the avatar's glide on
        // the separate PLAYER_MOVE_ANIM option.  Returns a handle so the caller
        // can cancel the glide mid-flight via cancel_effect().
        effect_handle start_creature_move_anim( const tripoint_abs_ms &from_abs,
                                                const tripoint_abs_ms &to_abs, bool is_player );
        // Advance all active glides by real elapsed time and drop finished ones.
        void advance_creature_move_anims();
        // True while any creature move glide is in flight. Used by the input loop
        // to raise its redraw rate so the glide looks smooth instead of stepping.
        bool has_creature_move_anim() const {
            return !m_creature_anims.empty();
        }
        // Register (or restart) a "got hit" reaction for the creature now standing
        // at \p pos_abs. No-op when the CREATURE_HIT_ANIM option is off. Shares the
        // redraw framerate and deferred-overlay path with the move glide.
        // \p damage_fraction is the hit's damage as a fraction of the creature's max
        // HP (0..1); it scales the reaction magnitude between a small floor and a
        // half-tile maximum. \p dir_tiles is the knockback direction (attacker ->
        // victim, in tiles); when zero, or when the curve option is "bounce", a
        // vertical pop-and-fall is used instead of a horizontal knockback.
        // \p is_player gates the avatar's reaction on the separate PLAYER_HIT_ANIM option.
        // Returns a handle so the caller can cancel via cancel_effect().
        effect_handle start_creature_hit_anim( const tripoint_abs_ms &pos_abs, float damage_fraction,
                                               const point &dir_tiles, bool is_player );
        // True while any hit reaction is in flight.
        bool has_creature_hit_anim() const {
            return !m_creature_hit_anims.empty();
        }
        // Register (or restart) an attack lunge for the attacker at \p pos_abs that
        // just struck a target in direction \p dir_tiles (attacker -> target, in
        // tiles): a quick lunge toward the target and back. No-op when the
        // CREATURE_ATTACK_ANIM option is off. \p is_player gates the avatar's lunge
        // on the separate PLAYER_ATTACK_ANIM option.  Returns a handle so the
        // caller can cancel the lunge mid-flight via cancel_effect().
        effect_handle start_creature_attack_anim( const tripoint_abs_ms &pos_abs,
                const point &dir_tiles, bool is_player );
        // True while any attack lunge is in flight.
        bool has_creature_attack_anim() const {
            return !m_creature_attack_anims.empty();
        }
        // True while any creature or overlay animation (glide, hit, attack,
        // SCT label, or highlight) is in flight.  Used by the input loop to
        // raise its redraw rate so animations look smooth instead of stepping.
        // (Explosion lights and bullet tracers have their own independent
        // has_* gates that are checked separately in the in_animation gate.)
        bool has_creature_anim() const {
            return has_creature_move_anim() || has_creature_hit_anim() ||
                   has_creature_attack_anim() || has_sct() || has_highlight();
        }

        void draw_footsteps_frame( const tripoint_bub_ms &center );

        // pseudo-animated layer, not really though.
        void init_draw_line( const tripoint_bub_ms &p, std::vector<tripoint_bub_ms> trajectory,
                             std::string line_end_name, bool target_line );
        void draw_line();
        void void_line();

        void init_draw_cursor( const tripoint_bub_ms &p,
                               std::optional<point> subtile = std::nullopt );
        void draw_cursor();
        void void_cursor();

        void init_draw_highlight( const tripoint_bub_ms &p );
        void draw_highlight();
        void void_highlight();

        // --- Asynchronous highlight overlay ---
        // Fire-and-forget highlight that fades over real time, following the
        // same async model as explosion lights.  Lives alongside the legacy
        // synchronous path (init_draw_highlight / void_highlight).
        effect_handle add_highlight( const tripoint_bub_ms &pos,
                                     float duration_ms = 500.0f );
        void advance_highlights();
        bool has_highlight() const {
            return !m_highlights.empty();
        }
        void draw_highlights( int view_z );

        // --- Handle system ---
        // Allocate a new handle for a freshly-created effect, registering
        // its category in the handle index so cancel_effect() can later
        // dispatch to the correct container.
        effect_handle alloc_handle( effect_kind kind );
        // Cancel an effect by its handle.  No-op if unknown.  Walks the
        // matching container and erases the entry whose handle matches.
        void cancel_effect( effect_handle h );
        // True if at least one tile in `tiles` is inside the loaded map grid
        // (the reality bubble).  Used by advance_* to drop effects that have
        // left the player's vicinity.
        bool any_tile_in_bubble( const std::vector<tripoint_bub_ms> &tiles ) const;

        void init_draw_weather( weather_printable weather, std::string name );
        void draw_weather_frame();
        void void_weather();

        void init_draw_sct();
        void draw_sct_frame( std::multimap<point, formatted_text> &overlay_strings );
        void void_sct();

        void init_draw_zones( const tripoint_bub_ms &start, const tripoint_bub_ms &end,
                              const tripoint_rel_ms &offset );
        void draw_zones_frame();
        void void_zones();

        void init_draw_async_anim( const tripoint_bub_ms &p, const std::string &tile_id );
        void draw_async_anim();
        bool void_async_anim();

        void init_draw_radiation_override( const tripoint_bub_ms &p, int rad );
        void void_radiation_override();

        void init_draw_terrain_override( const tripoint_bub_ms &p, const ter_id &id );
        void void_terrain_override();

        void init_draw_furniture_override( const tripoint_bub_ms &p, const furn_id &id );
        void void_furniture_override();

        void init_draw_graffiti_override( const tripoint_bub_ms &p, bool has );
        void void_graffiti_override();

        void init_draw_trap_override( const tripoint_bub_ms &p, const trap_id &id );
        void void_trap_override();

        void init_draw_field_override( const tripoint_bub_ms &p, const field_type_id &id );
        void void_field_override();

        void init_draw_item_override( const tripoint_bub_ms &p, const itype_id &id, const mtype_id &mid,
                                      bool hilite );
        void void_item_override();

        void init_draw_vpart_override( const tripoint_bub_ms &p, const vpart_id &id, int part_mod,
                                       const units::angle &veh_dir, bool hilite, const point_rel_ms &mount );
        void void_vpart_override();

        void init_draw_monster_override( const tripoint_bub_ms &p, const mtype_id &id, int count,
                                         bool more, Creature::Attitude att );
        void void_monster_override();

        bool has_draw_override( const tripoint_bub_ms &p ) const;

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
    protected:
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
        /**
         * Generic tile_loading_report, begin and end are iterators, id_func translates the iterator
         * to an id string (result of id_func must be convertible to string).
         */
        template<typename Iter, typename Func>
        void lr_generic( Iter begin, Iter end, Func id_func, TILE_CATEGORY category,
                         const std::string &prefix );

        void tile_loading_report_dups();

        /** Lighting */
        void init_light();

        /** Variables */
        const SDL_Renderer_Ptr &renderer;
        const GeometryRenderer_Ptr &geometry;
        tileset_cache &cache;

        // Variant pass is process-lifetime, owned alongside the renderer.
        // Consumers reach it via get_shared_variant_pass in sdltiles.h.
        std::shared_ptr<const tileset> tileset_ptr;
        // Borrowed only while draw() owns its stack-local query frame. The
        // restoration guard also handles nested draws and exceptional exits.
        tile_lookup_frame *lookup_frame_ = nullptr;
        // Synchronous preparation boundary; owns buffers/workers, never world data.
        std::unique_ptr<tile_preparation::frame> preparation_;
        // View-local working buffers; the map only supplies a change revision.
        map_view_cache_state draw_cache_state_;
        view_snapshot draw_points_cache_;
        // Terrain-only snapshots for visible wall faces above the observer.
        // Kept separate so no upper-level furniture/item/creature layers run.
        draw_points_cache_t upper_wall_points_;
        point_rel_ms prev_top_left_;
        point_rel_ms prev_bottom_right_;
        point prev_o_;
        bool prev_underwater_ = false;
        std::multimap<point, formatted_text> overlay_strings_cache_;
        color_block_overlay_container color_blocks_cache_;
        // Platform-owned sprite descriptors are populated during mod loading.
        // Keep the bound descriptor revision alongside the renderer revisions so
        // a cached atlas cannot outlive a descriptor change.
        uint64_t platform_sprite_sheet_generation_at_load = 0;

        // the scaled default sprite width and height. in non-isometric mode,
        // the basic tile width and height equal the default sprite width and
        // height, but in isometric mode, the basic tile height is always
        // `tile_width / 2`, and `tile_height` is only the default sprite height.
        int tile_height = 0;
        int tile_width = 0;
        // The scaled maximum extent of loaded sprites.
        half_open_rectangle<point> max_tile_extent;
        int zlevel_height = 0;
        // The number of visible tiles in a row or column
        // (see get_window_base_tile_counts for detail).
        int screentile_width = 0;
        int screentile_height = 0;

        int fog_alpha = 0;

        // During the layer loop, these point to the current tile's tint tracking
        // state. draw_sprite_at uses them to accumulate screen bounds and record
        // sprites for later silhouette replay. Only set on the mask path for
        // ortho tiles that need tinting; null otherwise.
        sprite_screen_bounds *m_cur_bounds = nullptr;
        small_literal_vector<tint_sprite_record, 4> *m_cur_tint_sprites = nullptr;
        // Tint of the tile being drawn on the shader tint path; null for
        // untinted tiles, UI overlays and the mask path
        const tile_tint *m_cur_tint = nullptr;
        // true while a z-level binds tint.frag for NORMAL sprites, so untinted
        // NORMAL sprites keep the same state and the batch holds
        bool m_zlev_tint_bound = false;

        // The cached draw point for the current tile, set by the layer loop
        // before each draw_* call, mirroring the m_cur_bounds pattern (pass
        // per-tile state to a layer function without changing the shared
        // layer-fn signature). The static-layer draw functions read the
        // terrain/furniture/trap/partial-construction/graffiti content captured
        // on its sprite variant in their normal visible branch instead of
        // reading the map live. A pointer to the outer tile_render_info (not the
        // nested sprite) so the type stays forward-declarable here — cata_tiles.h
        // must not include map.h (map.h includes this header). Null outside the
        // sprite branch of the layer loop.
        const tile_render_info *m_cur_tile = nullptr;
        // Immediate owner scratch; values still own their strings. Each root
        // draw binds its own buffer and restores any enclosing draw on unwind.
        tile_layer_view *layer_capture_ = nullptr;
        // Owner-only frame binding. Commands carry values; resource handles stay here.
        sprite_command_frame *command_frame_ = nullptr;

        // Set by draw_vpart around its draw_from_id_string call so the vehicle
        // part sprite gets recolored with the part's paint color; nullopt
        // otherwise. Consumed when building tile_render_params.
        std::optional<RGBColor> pending_part_tint_ = std::nullopt;
        std::optional<color_grading_mask> pending_color_grading_;
        bool pending_frozen_fallback_ = false;
        std::optional<double> pending_part_exact_angle_deg_ = std::nullopt;
        point pending_part_offset_ = point::zero;
        float pending_part_scale_x_ = 1.0f;
        float pending_part_scale_y_ = 1.0f;
        // Shape-exact gray overlay applied to the next drawn sprite (overmap ground
        // shown through open air); set by draw_om around the draw call so multitile
        // and fallback sprites inherit it, then cleared.
        std::optional<SDL_Color> pending_gray_overlay_ = std::nullopt;

        // Per-draw caches rebuilt once per draw() from g->all_creatures(). Let the
        // critter layers skip the per-tile creature_at hash lookup for the ~all
        // tiles that hold no creature:
        //   m_creature_positions - exact tiles, for draw_critter_at's early-out.
        //   m_creature_columns   - (x,y) columns containing any creature, for
        //     draw_critter_above: a creature only casts a downward shadow within
        //     its own column, so columns with no creature skip the upward z-scan.
        std::unordered_set<tripoint_bub_ms> m_creature_positions;
        std::unordered_set<point_bub_ms> m_creature_columns;

        // Active per-creature move glides, keyed by the creature's *destination*
        // absolute position (where it now sits, i.e. where draw_critter_at finds
        // it). progress runs 0->1: at 0 the sprite is offset back to its old tile,
        // at 1 it sits on the real (new) tile.
        struct creature_move_anim {
            effect_handle handle = 0;  // for cancel_effect(); zero until registered
            point delta_tiles;         // (old - new) tile delta, converted to pixels at draw time
            float progress = 0.0f;     // 0..1
            float per_ms = 0.0f;       // progress increment per millisecond
            move_anim_curve curve = move_anim_curve::smooth;
        };
        std::map<tripoint_abs_ms, creature_move_anim> m_creature_anims;
        // steady_clock timestamp (ms) of the last advance, for real-time stepping.
        std::optional<int64_t> m_creature_anim_last_ms;

        // Active per-creature "got hit" reactions, keyed by the creature's absolute
        // position. Either a vertical pop-and-fall (bounce) or a horizontal
        // knockback-and-return, sharing the offset injection and deferred-overlay
        // path with the move glide.
        struct creature_hit_anim {
            effect_handle handle = 0;  // for cancel_effect(); zero until registered
            float progress = 0.0f;     // 0..1
            float per_ms = 0.0f;       // progress increment per millisecond
            float magnitude_tiles = 0.5f; // peak displacement in tiles (damage-scaled)
            // Knockback direction (victim - attacker) in tiles. Zero -> vertical bounce.
            point dir_tiles;
        };
        std::map<tripoint_abs_ms, creature_hit_anim> m_creature_hit_anims;

        // Active per-creature attack lunges, keyed by the attacker's absolute
        // position: a quick lunge toward the struck target and back.
        struct creature_attack_anim {
            effect_handle handle = 0;  // for cancel_effect(); zero until registered
            float progress = 0.0f;     // 0..1
            float per_ms = 0.0f;       // progress increment per millisecond
            float dist_tiles = 0.5f;   // peak lunge distance in tiles
            point dir_tiles;           // lunge direction (target - attacker) in tiles
        };
        std::map<tripoint_abs_ms, creature_attack_anim> m_creature_attack_anims;

        // Gliding critters are drawn in a deferred overlay pass after the whole
        // z-level row loop, so their offset/parabola sprite sits on top of terrain
        // instead of being overdrawn by rows painted later (the "moving up gets
        // blocked by the ground" artifact).
        struct deferred_glide_critter {
            tripoint_bub_ms pos;
            lit_level ll = lit_level::BLANK;
            int height_3d = 0;
            std::array<bool, 5> invisible = {};
        };
        std::vector<deferred_glide_critter> m_deferred_glide_critters;
        // True during the main row loop: draw_critter_at records gliding critters
        // for the deferred pass instead of drawing them in place. False during the
        // deferred pass itself so they draw normally.
        bool m_collecting_glide_critters = false;
        std::vector<deferred_subtile_tile> m_deferred_subtile_tiles;
        std::vector<deferred_subtile_critter> m_deferred_subtile_critters;
        bool m_deferring_subtile_pass = false;
        subtile_vpart_pass pending_subtile_vpart_pass_ = subtile_vpart_pass::all;

        SDL_Texture_Ptr snow_texture;
        bool tried_snow_texture = false;

        // Scratch render target for the ortho silhouette mask tint path. Sized
        // to fit the largest batched sprite region; reused across tiles/frames.
        SDL_Texture_Ptr tint_mask_tex;
        int tint_mask_w = 0;
        int tint_mask_h = 0;
        void ensure_tint_mask_texture( int w, int h );

        // Render targets for the character-creation paper-doll preview. The work target is the
        // generous canvas the character is drawn into; its non-transparent pixels are read back to
        // find a tight bounding box, then copied into the cropped target that the caller displays.
        // Both reused across redraws, reallocated only when their required size changes.
        SDL_Texture_Ptr char_preview_work_tex;
        int char_preview_work_w = 0;
        int char_preview_work_h = 0;
        SDL_Texture_Ptr char_preview_tex;
        int char_preview_w = 0;
        int char_preview_h = 0;
        // this frame's lit sprites draw through the light map
        bool smooth_lighting_active = false;
        // lit sprites take each tile's own light, the same whether a sprite
        // stands or not
        bool lit_per_tile = false;
        // screen offset of the z level being drawn from the tile anchor
        int lit_ground_dy = 0;
        // height_3d of the z level being drawn, as lit_ground_dy in tileset pixels
        int lit_level_height_3d = 0;
        // cells this frame's light map holds
        smooth_lighting::lightmap_extent lit_extent;
        // changes are logged
        smooth_lighting::lighting_status lighting_status_ =
            smooth_lighting::lighting_status::classic_by_option;
        void note_lighting_status( smooth_lighting::lighting_status s );
        // light policy of sprites drawn now
        draw_light m_draw_light = draw_light::scene;
        // default light anchor of the sprite being drawn: the outermost
        // draw_from_id_string_internal call decides it from what it shows, and
        // its subtile and fallback calls reuse it
        bool m_anchor_decided = false;
        std::optional<smooth_lighting::light_anchor> m_shown_anchor;
        // test seam: draw_sprite_at records each sprite's id, light policy and
        // anchor
        std::vector<drawn_sprite_record> *test_draw_light_log = nullptr;
        const std::string *test_draw_id = nullptr;
        // fill and bind the shared light map for this frame's sprites when
        // LIGHTING_MODE asks for it; false leaves the classic variants
        bool begin_smooth_lighting( const visibility_variables &cache,
                                    const half_open_rectangle<point> &fill_area, int min_z, int max_z );
        // draw sprite at `dst`, rotated and flipped as SDL_RenderTextureRotated
        // would, as a quad with ground-relative vertices under the tile
        // anchored at `anchor`; a `standing` sprite takes its light along its
        // base line instead
        smooth_lighting::lit_quad_params prepare_lit_sprite( const texture &tex, const SDL_Rect &dst,
                smooth_lighting::quarter_turn turn,
                CataFlipMode flip, const tripoint_bub_ms &pos, const point &anchor,
                bool standing );

        bool in_animation = false;

        bool disable_occlusion = false;

        bool do_draw_explosion = false;
        bool do_draw_custom_explosion = false;
        bool do_draw_bullet = false;
        bool do_draw_hit = false;
        bool do_draw_line = false;
        bool do_draw_cursor = false;
        bool do_draw_highlight = false;
        bool do_draw_weather = false;
        bool do_draw_sct = false;
        bool do_draw_zones = false;
        bool do_draw_async_anim = false;

        tripoint_bub_ms exp_pos;
        int exp_rad = 0;

        std::map<tripoint_bub_ms, explosion_tile> custom_explosion_layer;
        std::map<tripoint_bub_ms, std::string> async_anim_layer;

        // Modern explosion light overlay state.
        // Active explosion light overlays. Each plays asynchronously: the blast
        // is registered when it fires and then advances by real elapsed time every
        // frame (like the creature glides), so the game keeps running and the
        // player can act immediately. Several can overlap (concurrent blasts in one
        // turn). progress runs 0..end_progress; finished entries are dropped.
        struct active_explosion_light {
            effect_handle handle = 0;  // for cancel_effect(); zero until registered
            std::map<tripoint_bub_ms, float> radial; // per-tile radial coord (0..1)
            explosion_light_str_id effect;
            tripoint_bub_ms center;
            float radius_tiles = 0.0f;
            float progress = 0.0f;
            float per_ms = 0.0f;       // progress increment per millisecond
            float end_progress = 1.0f; // progress value at which the blast is done
            // Whether the shockwave (if the recipe has one) is an expanding ring
            // centred on `center`. True for radial blasts (disc). False for
            // directional shapes (line/cone): the shockwave is built from
            // shock_shape + shock_target + shock_half_angle instead of a centred
            // circle. See draw_explosion_light_frame.
            bool circular_shockwave = true;
            // Directional shockwave geometry, used only when circular_shockwave is
            // false. shock_shape selects line vs cone; shock_target gives the
            // direction the front sweeps toward (from `center`); shock_half_angle
            // is the cone's half-width in radians (0 for line).
            shockwave_state::sw_shape shock_shape = shockwave_state::sw_shape::disc;
            tripoint_bub_ms shock_target;
            float shock_half_angle = 0.0f;
        };
        std::vector<active_explosion_light> m_explosion_lights;
        // steady_clock timestamp (ms) of the last advance, for real-time stepping.
        std::optional<int64_t> m_explosion_light_last_ms;
        // Same, for the sound-driven screen shake decay.
        std::optional<int64_t> m_screen_shake_last_ms;

        // Active asynchronous bullet animations. Each is registered when a shot
        // fires and advances by real elapsed time every frame (like the explosion
        // lights), so several concurrent shots overlap without blocking the turn.
        // Finished entries are dropped in advance_bullet_anims().
        struct active_bullet_anim {
            effect_handle handle = 0;  // for cancel_effect(); zero until registered
            std::vector<tripoint_bub_ms> points; // visible flight path tiles
            std::vector<std::string> sprites;    // per-point sprite id
            std::vector<int> rotations;          // per-point rotation
            bool as_line = false;                // whole-line vs moving-dot
            float head = 0.0f;                   // dot: float index along points
            float life = 0.0f;                   // line: progress 0..1 over its life
            float per_ms = 0.0f;                 // advance rate per ms
            // Countdown (ms) before this shot's animation starts. Staggers the
            // rounds of a full-auto burst (which all register in the same tick,
            // before any frame advances) so they fly in sequence with a staccato
            // rhythm instead of as one simultaneous wall of bullets. Counts down
            // in advance_bullet_anims(); the anim is invisible and frozen until it
            // hits zero.
            float start_delay_ms = 0.0f;
        };
        std::vector<active_bullet_anim> m_bullet_anims;
        // steady_clock timestamp (ms) of the last bullet-anim advance.
        std::optional<int64_t> m_bullet_anim_last_ms;

        // Active asynchronous SCT labels.  Each rises from its tile and fades
        // over real time.  Finished entries are dropped in advance_sct().
        std::vector<sct_effect> m_sct_effects;
        // steady_clock timestamp (ms) of the last SCT advance.
        std::optional<int64_t> m_sct_last_ms;

        // Active asynchronous highlight overlays.  Each fades over real time
        // and is dropped when its life expires or it leaves the reality bubble.
        struct highlight_effect {
            tripoint_bub_ms pos;
            float life_ms = 0.0f;          // remaining life
            effect_handle handle = 0;       // for cancel_effect()
        };
        std::vector<highlight_effect> m_highlights;
        // steady_clock timestamp (ms) of the last highlight advance.
        std::optional<int64_t> m_highlights_last_ms;

        // --- Handle infrastructure ---
        // Entry in the handle index: stores only the effect category so
        // cancel_effect() knows which container to search.
        struct handle_entry {
            effect_kind kind;
        };
        // Monotonically-increasing handle counter.  Zero means "no handle".
        effect_handle m_next_handle = 1;
        // Maps each allocated handle to its effect kind so cancel_effect()
        // can dispatch to the correct container.
        std::unordered_map<effect_handle, handle_entry> m_handle_index;

        std::vector<tripoint_bub_ms> bul_pos;
        std::vector<std::string> bul_id;
        std::vector<int> bul_rotation;

        struct hit_animation {
            weak_ptr_fast<Creature> creature_ptr;
            std::chrono::steady_clock::time_point timestamp;
        };
        std::deque<hit_animation> hit_animations;

        tripoint_bub_ms line_pos;
        bool is_target_line = false;
        std::vector<tripoint_bub_ms> line_trajectory;
        std::string line_endpoint_id;

        std::vector<tripoint_bub_ms> cursors;
        std::map<tripoint_bub_ms, point> cursor_subtiles;
        std::vector<tripoint_bub_ms> highlights;

        weather_printable anim_weather;
        std::string weather_name;

        tripoint_bub_ms zone_start;
        tripoint_bub_ms zone_end;
        tripoint_rel_ms zone_offset;

        // offset values, in tile coordinates, not pixels
        point o;
        // offset for drawing, in pixels.
        point op;

        std::map<tripoint_bub_ms, int> radiation_override;
        std::map<tripoint_bub_ms, ter_id> terrain_override;
        std::map<tripoint_bub_ms, furn_id> furniture_override;
        std::map<tripoint_bub_ms, bool> graffiti_override;
        std::map<tripoint_bub_ms, trap_id> trap_override;
        std::map<tripoint_bub_ms, field_type_id> field_override;
        // bool represents item highlight
        std::map<tripoint_bub_ms, std::tuple<itype_id, mtype_id, bool>> item_override;
        // int, angle, bool represents part_mod, veh_dir, and highlight respectively
        // point represents the mount direction
        std::map<tripoint_bub_ms, std::tuple<vpart_id, int, units::angle, bool, point_rel_ms>>
                vpart_override;
        // int represents spawn count
        std::map<tripoint_bub_ms, std::tuple<mtype_id, int, bool, Creature::Attitude>> monster_override;

    private:
        /**
         * Tracks active night vision goggle status for each draw call.
         * Allows usage of night vision tilesets during sprite rendering.
         */
        bool nv_goggles_activated = false;
        // Set during draw() when any tile with animated=true is rendered.
        bool has_animated_tiles_ = false;

        pimpl<pixel_minimap> minimap;

        struct tinted_tile_scratch;
        struct row_sprite_entry;

        // Decomposed draw() pipeline helpers (Batch A modularization).
        void setup_draw_viewport_and_memory( const tripoint_bub_ms &center, int width, int height,
                                             std::vector<half_open_rectangle<point>> &z_any_tile_range,
                                             const point &min_visible, const point &max_visible,
                                             point &screen_min, point &screen_max,
                                             bool underwater_view );
        void rebuild_draw_cache_grid( map &here, avatar &you, const visibility_variables &cache,
                                      const tripoint_bub_ms &center, int width, int height,
                                      int draw_min_z, const point &min_visible,
                                      const point &max_visible,
                                      const half_open_rectangle<point> &top_any_tile_range,
                                      bool underwater_view, visibility_type offscreen_type,
                                      const std::map<tripoint_bub_ms, int> &npc_attack_rating_map,
                                      int max_npc_effectiveness );
        void rebuild_draw_cache_column( map &here, avatar &you, const visibility_variables &cache,
                                        const std::vector<const level_cache *> &draw_levels,
                                        const tripoint_bub_ms &center, int draw_min_z,
                                        const point &min_visible, const point &max_visible,
                                        bool underwater_view, visibility_type offscreen_type,
                                        const std::map<tripoint_bub_ms, int> &npc_attack_rating_map,
                                        int max_npc_effectiveness, creature_tracker &creatures,
                                        const point &tile_pt, int row );
        void capture_debug_tile_overlays( map &here, const tripoint_bub_ms &pos,
                                          int center_z, const std::array<bool, 5> &invisible,
                                          const std::map<tripoint_bub_ms, int> &npc_attack_rating_map,
                                          int max_npc_effectiveness );
        void capture_tile_static_layers( map &here, const avatar &you, const tripoint_bub_ms &pos,
                                         const std::array<bool, 5> &invisible,
                                         tile_render_info &target_entry ) const;
        void refresh_dynamic_draw_cache( const tripoint_bub_ms &center, int draw_min_z,
                                         int min_row, int max_row );
        void refresh_dynamic_tile_entry( map &here, const avatar &you, tile_render_info &tri );
        tile_preparation::frame::lease acquire_and_run_tile_preparation(
            map &here, const tripoint_bub_ms &center, int cur_zlevel,
            const half_open_rectangle<point> &top_any_tile_range,
            const std::vector<half_open_rectangle<point>> &z_any_tile_range,
            bool tint_overlay );
        void draw_z_levels_and_overlays( map &here, const tripoint_bub_ms &center,
                                         int width, int height,
                                         const half_open_rectangle<point> &top_any_tile_range,
                                         const std::vector<half_open_rectangle<point>> &z_any_tile_range,
                                         sprite_command_frame &command_frame, bool &draw_aborted,
                                         std::optional<int> &invalid_silhouette_sprite );
        void draw_zlevel_rows( map &here, const tripoint_bub_ms &center, int cur_zlevel,
                               const half_open_rectangle<point> &cur_any_tile_range,
                               const level_cache &zlev_cache, bool zlev_has_color, bool iso,
                               bool shader_tint, bool captured_frame, bool do_draw_shadow,
                               std::size_t &preparation_index,
                               std::vector<row_sprite_entry> &row_sprites,
                               std::vector<tinted_tile_scratch> &row_tinted,
                               std::unordered_map<tripoint_abs_omt, snow_cover> &snow_cover_for_cell,
                               sprite_command_frame &command_frame, bool &draw_aborted,
                               std::optional<int> &invalid_silhouette_sprite );
        void draw_single_row_layers( map &here, const tripoint_bub_ms &center, int cur_zlevel,
                                     bool iso, bool shader_tint, bool do_draw_shadow,
                                     draw_points_cache_t::row_vec &points,
                                     std::vector<row_sprite_entry> &row_sprites,
                                     std::unordered_map<tripoint_abs_omt, snow_cover> &snow_cover_for_cell );
        void prepare_row_sprites_and_tints( draw_points_cache_t::row_vec &row_points,
                                            const level_cache &zlev_cache, int cur_zlevel,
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
        void draw_active_map_animations( const avatar &you, const tripoint_bub_ms &center,
                                         std::multimap<point, formatted_text> &overlay_strings );
        void draw_post_layer_animations( const avatar &you, const tripoint_bub_ms &center,
                                         const half_open_rectangle<point> &top_any_tile_range,
                                         std::multimap<point, formatted_text> &overlay_strings );

        // #1376 isometric upper wall face snapshot & paint pass (cata_tiles_distant.cpp)
        void capture_upper_wall_points( map &here, const visibility_variables &cache,
                                        const tripoint_bub_ms &center, int width, int height,
                                        const point &you_pos_xy, const point &min_visible,
                                        const point &max_visible,
                                        const half_open_rectangle<point> &top_any_tile_range );
        void capture_upper_wall_zlevel( map &here, const visibility_variables &cache,
                                        int zlevel, const half_open_rectangle<point> &range,
                                        const point &you_pos_xy, const point &min_visible,
                                        const point &max_visible );
        void draw_upper_wall_points_pass( map &here, int &cur_zlevel,
                                          const tripoint_bub_ms &center, int width, int height,
                                          const half_open_rectangle<point> &top_any_tile_range,
                                          sprite_command_frame &command_frame,
                                          bool &draw_aborted );

        // #1415 / snow_prs ground snow overlay (cata_tiles_snow_water.cpp)
        void draw_ground_snow_row( map &here, int cur_zlevel, int center_z, bool iso,
                                   const std::vector<row_sprite_entry> &row_sprites,
                                   std::unordered_map<tripoint_abs_omt, snow_cover> &snow_cover_for_cell );

        // Decomposed helpers for oversized cata_tiles methods.
        static unsigned sparse_layer_for( decltype( &cata_tiles::draw_furniture ) f );
        static std::vector<decltype( &cata_tiles::draw_furniture )> build_drawing_layers(
            const std::shared_ptr<const tileset> &tileset_ptr );
        int compute_occlusion_retract( const tripoint_bub_ms &pos, int retract ) const;
        bool try_draw_ascii_fallback( const std::string &id, const std::string &found_id,
                                      TILE_CATEGORY category, const tripoint_bub_ms &pos,
                                      int subtile, int rota, lit_level ll, int retract,
                                      bool nv_color_active, int &height_3d,
                                      const std::string &variant );
        bool finish_draw_matched_tile( map &here, const std::optional<tile_lookup_res> &res,
                                       const tile_type *tt, const std::string &found_id,
                                       TILE_CATEGORY category, const std::string &subcategory,
                                       const tripoint_bub_ms &pos, const point &screen_pos,
                                       int subtile, int rota, lit_level ll, int retract,
                                       bool nv_color_active, int &height_3d, const point &offset );
        const texture *resolve_lit_and_graded_sprite( int sprite_index,
                const tile_render_params &rp, cata_shader::variant_kind variant, bool shader_bound );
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
                                          const dynamic_tile_context &tile, bool &drawtop );
        bool draw_contextual_item_key( const std::string &terfurn_key, const tripoint_bub_ms &p,
                                       lit_level ll, int &height_3d,
                                       std::optional<std::vector<item_layer_view>> &layer_items,
                                       bool &drawtop );
        bool draw_uppermost_item_at( const tripoint_bub_ms &p, lit_level ll, int &height_3d,
                                     const std::array<bool, 5> &invisible, bool it_overridden,
                                     const std::map<tripoint_bub_ms, std::tuple<itype_id, mtype_id, bool>>::const_iterator &it_override,
                                     bool drawtop );
        bool render_character_preview_work_pass( const Character &ch, int work_w, int work_h,
                sprite_screen_bounds &bounds );
        bool apply_critter_animation_offset( const map &here, const tripoint_bub_ms &p,
                                             lit_level ll, int height_3d,
                                             const std::array<bool, 5> &invisible, point &off,
                                             bool &deferred );
        void compute_active_critter_offset( const map &here, const tripoint_bub_ms &p,
                                            point &off );
        void draw_sct_ascii_effect( const sct_effect &eff, const point &screen_p, int fg );
        std::optional<shockwave_state> build_explosion_shockwave( const active_explosion_light &blast,
                const explosion_light &eff, float tile_px ) const;
        void draw_explosion_radial_tiles( const active_explosion_light &blast,
                                          const explosion_light &eff );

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
