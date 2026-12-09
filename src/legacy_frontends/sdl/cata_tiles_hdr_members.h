#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_SDL_CATA_TILES_HDR_MEMBERS_H
#define CATA_SRC_LEGACY_FRONTENDS_SDL_CATA_TILES_HDR_MEMBERS_H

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

#endif // CATA_SRC_LEGACY_FRONTENDS_SDL_CATA_TILES_HDR_MEMBERS_H
