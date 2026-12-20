#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_SDL_CATA_TILES_EFFECTS_H
#define CATA_SRC_LEGACY_FRONTENDS_SDL_CATA_TILES_EFFECTS_H

// IWYU pragma: private, include "legacy_frontends/sdl/cata_tiles.h"

#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>

#include "domains/creatures/creature.h"
#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/sct_effect.h"
#include "domains/systems/transient_effect.h"
#include "domains/systems/transient_visual_layer.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/worldgen/weather.h"
#include "legacy_frontends/sdl/animation.h"
#include "legacy_frontends/sdl/shockwave.h"

class nc_color;
namespace ccb::session
{
struct RenderFrameHeader;
} // namespace ccb::session

class cata_tiles_effects
{
        friend class cata_tiles_test_helper;
        friend struct renderer_recovery_test_support;

    public:
        // Interpolation curve for per-tile creature move glides.
        enum class move_anim_curve : int {
            smooth = 0,   // ease-in-out horizontal glide
            parabola,     // smooth horizontal + symmetric half-tile vertical hop
            leap,         // backward bob + long hang over origin, then short quick fall
        };

        // Explosion layers
        void init_explosion( const tripoint_bub_ms &p, int radius );
        void void_explosion();

        void init_custom_explosion_layer( const std::map<tripoint_bub_ms, explosion_tile> &layer );
        void void_custom_explosion();

        // Asynchronous explosion light overlays (blended colour cover per tile
        // driven by a 0..end_progress real-time sweep; may overlap).
        effect_handle init_explosion_light( const std::map<tripoint_bub_ms, float> &intensity,
                                            const explosion_light_str_id &effect,
                                            const tripoint_bub_ms &center, float radius_tiles,
                                            float per_ms, float end_progress,
                                            bool circular_shockwave = true,
                                            shockwave_state::sw_shape shock_shape =
                                                shockwave_state::sw_shape::disc,
                                            const tripoint_bub_ms &shock_target = tripoint_bub_ms(),
                                            float shock_half_angle = 0.0f );
        void advance_explosion_lights();
        bool has_explosion_light_anim() const {
            return !m_explosion_lights.empty();
        }
        void void_explosion_light();

        // Asynchronous bullet animations (ANIMATION_PROJECTILES_ASYNC).
        effect_handle init_bullet_anim( const std::vector<tripoint_bub_ms> &points,
                                        const std::vector<std::string> &sprites,
                                        const std::vector<int> &rotations,
                                        bool as_line, float per_ms );
        void advance_bullet_anims();
        bool has_bullet_anim() const {
            return !m_bullet_anims.empty();
        }
        void void_bullet_anim();

        // Asynchronous SCT (Scrolling Combat Text).
        effect_handle init_sct( const tripoint_bub_ms &pos, const std::string &text, nc_color color,
                                float duration_ms = 800.0f );
        void advance_sct();
        bool has_sct() const {
            return !m_sct_effects.empty();
        }

        // Unified real-time advance for all transient effects and screen shake.
        void advance_all_transient_effects( const ccb::session::RenderFrameHeader *hdr = nullptr );
        void advance_screen_shake_frame();
        static int64_t capped_frame_dt_ms( std::optional<int64_t> &last_ms );

        void init_draw_bullet( const tripoint_bub_ms &p, std::string name, int rotation = 0 );
        void init_draw_bullets( const std::vector<tripoint_bub_ms> &ps,
                                const std::vector<std::string> &names, const std::vector<int> &rotations );
        void void_bullet();

        void init_draw_hit( std::uint64_t creature_stable_id, const tripoint_abs_ms &abs_pos,
                            float damage_fraction = 1.0f, const point &dir_tiles = point::zero,
                            bool dead = false, bool is_avatar = false );
        void void_hit();
        bool expire_hit_animations();

        // Creature move, hit, and attack animations.
        effect_handle start_creature_move_anim( const tripoint_abs_ms &from_abs,
                                                const tripoint_abs_ms &to_abs, bool is_player );
        void advance_creature_move_anims( const ccb::session::RenderFrameHeader *hdr = nullptr );
        bool has_creature_move_anim() const {
            return !m_creature_anims.empty();
        }
        effect_handle start_creature_hit_anim( const tripoint_abs_ms &pos_abs, float damage_fraction,
                                               const point &dir_tiles, bool is_player );
        bool has_creature_hit_anim() const {
            return !m_creature_hit_anims.empty();
        }
        effect_handle start_creature_attack_anim( const tripoint_abs_ms &pos_abs,
                const point &dir_tiles, bool is_player );
        bool has_creature_attack_anim() const {
            return !m_creature_attack_anims.empty();
        }
        bool has_creature_anim() const {
            return has_creature_move_anim() || has_creature_hit_anim() ||
                   has_creature_attack_anim() || has_sct() || has_highlight();
        }

        void init_draw_line( const tripoint_bub_ms &p, std::vector<tripoint_bub_ms> trajectory,
                             std::string line_end_name, bool target_line );
        void void_line();

        void void_cursor();
        void void_highlight();

        // Asynchronous highlight overlays.
        effect_handle add_highlight( const tripoint_bub_ms &pos, float duration_ms = 500.0f );
        void advance_highlights();
        bool has_highlight() const {
            return !m_highlights.empty();
        }

        // Transient-effect handle management.
        effect_handle alloc_handle( effect_kind kind );
        void cancel_effect( effect_handle h );
        bool any_tile_in_bubble( const std::vector<tripoint_bub_ms> &tiles ) const;

        void init_draw_weather( weather_printable weather, std::string name );
        void void_weather();

        void init_draw_sct();
        void void_sct();

        void init_draw_zones( const tripoint_bub_ms &start, const tripoint_bub_ms &end,
                              const tripoint_rel_ms &offset );
        void void_zones();

        void init_draw_async_anim( const tripoint_bub_ms &p, const std::string &tile_id );
        bool void_async_anim();
        bool has_pending_hit_or_async_anim() const {
            return !hit_animations.empty() || do_draw_async_anim || !async_anim_layer.empty();
        }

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

        bool has_any_draw_override() const;
        bool has_draw_override( const tripoint_bub_ms &p ) const;
        void set_disable_occlusion( bool val );

    protected:
        // Active per-creature move glides keyed by destination absolute position.
        struct creature_move_anim {
            effect_handle handle = 0;  // for cancel_effect(); zero until registered
            point delta_tiles;         // (old - new) tile delta, converted to pixels at draw time
            float progress = 0.0f;     // 0..1
            float per_ms = 0.0f;       // progress increment per millisecond
            move_anim_curve curve = move_anim_curve::smooth;
        };
        std::map<tripoint_abs_ms, creature_move_anim> m_creature_anims;
        std::optional<int64_t> m_creature_anim_last_ms;

        // Active per-creature hit reactions keyed by absolute position.
        struct creature_hit_anim {
            effect_handle handle = 0;
            float progress = 0.0f;
            float per_ms = 0.0f;
            float magnitude_tiles = 0.5f;
            point dir_tiles;
        };
        std::map<tripoint_abs_ms, creature_hit_anim> m_creature_hit_anims;

        // Active per-creature attack lunges keyed by attacker absolute position.
        struct creature_attack_anim {
            effect_handle handle = 0;
            float progress = 0.0f;
            float per_ms = 0.0f;
            float dist_tiles = 0.5f;
            point dir_tiles;
        };
        std::map<tripoint_abs_ms, creature_attack_anim> m_creature_attack_anims;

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

        struct active_explosion_light {
            effect_handle handle = 0;
            std::map<tripoint_bub_ms, float> radial;
            explosion_light_str_id effect;
            tripoint_bub_ms center;
            float radius_tiles = 0.0f;
            float progress = 0.0f;
            float per_ms = 0.0f;
            float end_progress = 1.0f;
            bool circular_shockwave = true;
            shockwave_state::sw_shape shock_shape = shockwave_state::sw_shape::disc;
            tripoint_bub_ms shock_target;
            float shock_half_angle = 0.0f;
        };
        std::vector<active_explosion_light> m_explosion_lights;
        std::optional<int64_t> m_explosion_light_last_ms;
        std::optional<int64_t> m_screen_shake_last_ms;

        struct active_bullet_anim {
            effect_handle handle = 0;
            std::vector<tripoint_bub_ms> points;
            std::vector<std::string> sprites;
            std::vector<int> rotations;
            bool as_line = false;
            float head = 0.0f;
            float life = 0.0f;
            float per_ms = 0.0f;
            float start_delay_ms = 0.0f;
        };
        std::vector<active_bullet_anim> m_bullet_anims;
        std::optional<int64_t> m_bullet_anim_last_ms;

        std::vector<sct_effect> m_sct_effects;
        std::optional<int64_t> m_sct_last_ms;

        struct highlight_effect {
            tripoint_bub_ms pos;
            float life_ms = 0.0f;
            effect_handle handle = 0;
        };
        std::vector<highlight_effect> m_highlights;
        std::optional<int64_t> m_highlights_last_ms;

        struct handle_entry {
            effect_kind kind;
        };
        effect_handle m_next_handle = 1;
        std::unordered_map<effect_handle, handle_entry> m_handle_index;

        std::vector<tripoint_bub_ms> bul_pos;
        std::vector<std::string> bul_id;
        std::vector<int> bul_rotation;

        struct hit_animation {
            std::uint64_t creature_stable_id = 0;
            tripoint_abs_ms fallback_abs_pos;
            int64_t timestamp_ms = 0;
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

        std::map<tripoint_bub_ms, int> radiation_override;
        std::map<tripoint_bub_ms, ter_id> terrain_override;
        std::map<tripoint_bub_ms, furn_id> furniture_override;
        std::map<tripoint_bub_ms, bool> graffiti_override;
        std::map<tripoint_bub_ms, trap_id> trap_override;
        std::map<tripoint_bub_ms, field_type_id> field_override;
        // bool represents item highlight
        std::map<tripoint_bub_ms, std::tuple<itype_id, mtype_id, bool>> item_override;
        // int, angle, bool represents part_mod, veh_dir, and highlight respectively;
        // point represents the mount direction
        std::map<tripoint_bub_ms, std::tuple<vpart_id, int, units::angle, bool, point_rel_ms>>
                vpart_override;
        // int represents spawn count
        std::map<tripoint_bub_ms, std::tuple<mtype_id, int, bool, Creature::Attitude>> monster_override;
};

#endif // CATA_SRC_LEGACY_FRONTENDS_SDL_CATA_TILES_EFFECTS_H
