#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_SDL_CATA_TILES_HDR_ANIM_H
#define CATA_SRC_LEGACY_FRONTENDS_SDL_CATA_TILES_HDR_ANIM_H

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

#endif // CATA_SRC_LEGACY_FRONTENDS_SDL_CATA_TILES_HDR_ANIM_H
