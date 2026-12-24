#include "domains/combat/ballistics.h"

#include "domains/combat/weakpoint.h"
#include <algorithm>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/crafting/crafting.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/combat/dispersion.h"
#include "domains/systems/enums.h"
#include "domains/combat/explosion.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/map/line.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/options.h"
#include "domains/character/player_control.h"
#include "domains/map/point.h"
#include "domains/combat/projectile.h"
#include "domains/combat/ranged.h"
#include "domains/systems/rng.h"
#include "domains/vehicles/vehicle_collision.h"
#include "sim/combat/combat_pipeline.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/sounds.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/combat/vfx_emit.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "sim/session/viewport_presentation_port.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"

#include "domains/combat/ballistics_internal.h"
#include "domains/character/character.h"
#include "domains/map/map.h"

static const ammo_effect_str_id ammo_effect_BOUNCE( "BOUNCE" );
static const ammo_effect_str_id ammo_effect_DRAW_AS_LINE( "DRAW_AS_LINE" );
static const ammo_effect_str_id ammo_effect_EXCESS_PEN( "EXCESS_PEN" );
static const ammo_effect_str_id ammo_effect_JET( "JET" );
static const ammo_effect_str_id ammo_effect_LASER( "LASER" );
static const ammo_effect_str_id ammo_effect_LIGHTNING( "LIGHTNING" );
static const ammo_effect_str_id ammo_effect_MAGIC( "MAGIC" );
static const ammo_effect_str_id ammo_effect_MUZZLE_SMOKE( "MUZZLE_SMOKE" );
static const ammo_effect_str_id ammo_effect_NO_ITEM_DAMAGE( "NO_ITEM_DAMAGE" );
static const ammo_effect_str_id ammo_effect_NO_OVERSHOOT( "NO_OVERSHOOT" );
static const ammo_effect_str_id ammo_effect_NO_PENETRATE_OBSTACLES( "NO_PENETRATE_OBSTACLES" );
static const ammo_effect_str_id ammo_effect_NULL_SOURCE( "NULL_SOURCE" );
static const ammo_effect_str_id ammo_effect_PLASMA( "PLASMA" );
static const ammo_effect_str_id ammo_effect_STOP_ON_CONTACT( "STOP_ON_CONTACT" );
static const ammo_effect_str_id ammo_effect_STREAM( "STREAM" );
static const ammo_effect_str_id ammo_effect_STREAM_BIG( "STREAM_BIG" );
static const ammo_effect_str_id ammo_effect_STREAM_TINY( "STREAM_TINY" );
static const ammo_effect_str_id ammo_effect_WIDE( "WIDE" );
static const json_character_flag json_flag_HARDTOHIT( "HARDTOHIT" );

namespace
{

struct ballistics_shot_context {
    bool do_animation = false;
    bool stream = false;
    char bullet = '*';
    bool no_item_damage = false;
    bool do_draw_line = false;
    bool async_anim = false;
    bool null_source = false;
    bool is_bullet = false;
    bool no_overshoot = false;
    double range = 0.0;
    double extend_to_range = 0.0;
    std::string custom_bullet_sprite;
    tripoint_bub_ms target;
    std::vector<tripoint_bub_ms> trajectory;
    ccb::sim::combat::HitRoll hit_roll;
    vehicle *cabin_vehicle = nullptr;
    const Character *cabin_shooter = nullptr;
};

projectile_attack_aim compute_ballistics_aim( const projectile &proj_arg, const map &here,
        creature_tracker &creatures, const tripoint_bub_ms &source,
        const tripoint_bub_ms &target_arg, const dispersion_sources &dispersion,
        Creature *origin, const weakpoint_attack &wp_attack,
        double &range_out, double &target_size_out )
{
    range_out = rl_dist( source, target_arg );
    Creature *target_critter = creatures.creature_at( target_arg );
    bool hard_to_hit_bypass = false;

    if( target_critter != nullptr ) {
        if( target_critter->has_flag( mon_flag_HARDTOSHOOT ) ||
            target_critter->is_hard_to_hit_character() ) {
            hard_to_hit_bypass = proj_arg.proj_effects.count( ammo_effect_WIDE ) ||
                                 ccb::sim::random::ratio( here.world(),  proj_arg.count + proj_arg.shot_spread * 2, 1000 );
            if( hard_to_hit_bypass ) {
                target_size_out = target_critter->has_multi_part_anatomy() ? target_critter->ranged_target_size() :
                                  occupied_tile_fraction( target_critter->get_size() );
                add_msg_debug( debugmode::DF_RANGED,
                               "Shot spread or WIDE ammo effect negates HARDTOSHOOT/HARDTOHIT.  Target size %.2f",
                               target_size_out );
            } else {
                target_size_out = target_critter->ranged_target_size();
                add_msg_debug( debugmode::DF_RANGED,
                               "HARDTOSHOOT/HARDTOHIT targets are harder to hit.  Target size: %.2f",
                               target_size_out );
            }
        } else {
            target_size_out = target_critter->ranged_target_size();
            add_msg_debug( debugmode::DF_RANGED, "Target creature size: %.2f", target_size_out );
        }
    } else {
        target_size_out = here.ranged_target_size( target_arg );
        add_msg_debug( debugmode::DF_RANGED, "Target size for tile: %.2f", target_size_out );
    }

    dispersion_sources shot_dispersion = dispersion;
    if( target_critter != nullptr && !wp_attack.is_thrown &&
        !proj_arg.proj_effects.count( ammo_effect_MAGIC ) ) {
        const double target_weight = projectile_target_mobility_weight( *target_critter, here, origin );
        shot_dispersion.add_multiplier( target_weight );
        add_msg_debug( debugmode::DF_RANGED, "Target mobility/awareness dispersion multiplier: %.3f",
                       target_weight );
    }

    projectile_attack_aim aim = projectile_attack_roll( shot_dispersion, range_out, target_size_out,
                                here.world() );
    if( target_critter != nullptr && target_critter->is_hard_to_hit_character() &&
        !hard_to_hit_bypass ) {
        projectile_attack_aim lucky_aim = projectile_attack_roll( shot_dispersion, range_out,
                                          target_size_out,
                                          here.world() );
        if( ccb::sim::combat::HitRoll::apply_hard_to_hit_reroll( aim.missed_by, lucky_aim.missed_by ) >
            aim.missed_by ) {
            aim = lucky_aim;
        }
    }
    return aim;
}

ballistics_shot_context build_ballistics_trace( const projectile &proj_arg, map *here,
        creature_tracker &creatures, const tripoint_bub_ms &source,
        const tripoint_bub_ms &target_arg, const projectile_attack_aim &aim,
        const double initial_range, const double target_size,
        const weakpoint_attack &wp_attack )
{
    ballistics_shot_context ctx;
    const auto &proj_effects = proj_arg.proj_effects;
    const auto *opts = here != nullptr && here->world() != nullptr ? here->world()->options() : nullptr;
    ctx.do_animation = options_manager::get_option<bool>( opts, "ANIMATION_PROJECTILES" );
    ctx.stream = proj_effects.count( ammo_effect_STREAM ) > 0 ||
                 proj_effects.count( ammo_effect_STREAM_TINY ) > 0 ||
                 proj_effects.count( ammo_effect_STREAM_BIG ) > 0 ||
                 proj_effects.count( ammo_effect_JET ) > 0;
    ctx.bullet = ctx.stream ? '#' : '*';
    ctx.no_item_damage = proj_effects.count( ammo_effect_NO_ITEM_DAMAGE ) > 0;
    ctx.do_draw_line = proj_effects.count( ammo_effect_DRAW_AS_LINE ) > 0 ||
                       options_manager::get_option<bool>( opts, "BULLETS_AS_LASERS" );
    ctx.async_anim = ctx.do_animation && options_manager::get_option<bool>( opts,
                     "ANIMATION_PROJECTILES_ASYNC" );
    ctx.null_source = proj_effects.count( ammo_effect_NULL_SOURCE ) > 0;
    ctx.is_bullet = proj_arg.speed >= 200 &&
                    !proj_effects.count( ammo_effect_NO_PENETRATE_OBSTACLES );
    ctx.hit_roll = ccb::sim::combat::HitRoll::from_ballistics(
                       aim.missed_by, aim.missed_by_tiles, aim.dispersion, target_size, wp_attack.is_thrown );

    const item &drop = proj_arg.get_drop();
    const std::string item_id = drop.is_null() ? std::string() : drop.typeId().str();
    std::string ammo_id;
    if( wp_attack.weapon ) {
        const itype_id ammo_type = wp_attack.weapon->ammo_current();
        if( !ammo_type.is_null() ) {
            ammo_id = ammo_type.str();
        }
    }
    ctx.custom_bullet_sprite = ccb::sim::session::find_bullet_sprite_id(
                                   item_id, wp_attack.is_thrown, ammo_id );

    ctx.no_overshoot = proj_effects.count( ammo_effect_NO_OVERSHOOT ) ||
                       ( !wp_attack.sweeping &&
                         creatures.creature_at( here->get_abs( target_arg ) ) == nullptr &&
                         here->passable( target_arg ) );
    ctx.range = initial_range;
    ctx.extend_to_range = ctx.no_overshoot ? ctx.range : proj_arg.range;
    ctx.target = target_arg;

    if( aim.missed_by_tiles >= 1.0 ) {
        const double dx = target_arg.x() - source.x();
        const double dy = target_arg.y() - source.y();
        units::angle rad = units::atan2( dy, dx );
        const units::angle dispersion_angle =
            std::min( units::from_arcmin( aim.dispersion ), 30_degrees );
        rad += ( ccb::sim::random::chance( ( here != nullptr ? here->world() : nullptr ),
                                           2 ) ? 1 : -1 ) * dispersion_angle;

        const int offset = ccb::sim::combat::BallisticsTrace::clamped_miss_range_offset(
                               ctx.range, aim.missed_by_tiles );
        int new_range = ctx.no_overshoot ?
                        ctx.range + ccb::sim::random::range( ( here != nullptr ? here->world() : nullptr ),  -offset,
                                offset ) :
                        ccb::sim::random::range( ( here != nullptr ? here->world() : nullptr ),  ctx.range - offset,
                                proj_arg.range );
        new_range = std::max( new_range, 1 );

        ctx.target.x() = std::clamp( source.x() + roll_remainder( ( here != nullptr ? here->world() :
                                     nullptr ),  new_range * cos( rad ) ), 0, MAPSIZE_X - 1 );
        ctx.target.y() = std::clamp( source.y() + roll_remainder( ( here != nullptr ? here->world() :
                                     nullptr ),  new_range * sin( rad ) ), 0, MAPSIZE_Y - 1 );
        if( ctx.target == source ) {
            ctx.target.x() = source.x() + sgn( dx );
            ctx.target.y() = source.y() + sgn( dy );
        }
        ctx.range = trig_dist( source, ctx.target );
        ctx.extend_to_range = ctx.range;

        const map &bubble_map = ccb::internal::ballistics_split::resolve_bubble_map( here );
        if( bubble_map.inbounds( here->get_abs( ctx.target ) ) ) {
            const tripoint_bub_ms bub_target = bubble_map.get_bub( here->get_abs( ctx.target ) );
            sfx::play_variant_sound( here->world(), "bullet_hit", "hit_wall",
                                     sfx::get_heard_volume( here->world(), bub_target ),
                                     sfx::get_heard_angle( here->world(), bub_target ) );
        }
    }

    ctx.trajectory = ccb::domains::maps::find_clear_path( *here, source, ctx.target );
    add_msg_debug( debugmode::DF_RANGED,
                   "missed_by_tiles: %.2f; missed_by: %.2f; target (orig/hit): %s/%s",
                   aim.missed_by_tiles, aim.missed_by, target_arg.to_string_writable(),
                   ctx.target.to_string_writable() );
    ctx.trajectory.insert( ctx.trajectory.begin(), source );

    static emit_id muzzle_smoke( "emit_smaller_smoke_plume" );
    if( proj_effects.count( ammo_effect_MUZZLE_SMOKE ) ) {
        here->emit_field( ctx.trajectory.front(), muzzle_smoke );
    }
    if( !ctx.no_overshoot && ctx.range < ctx.extend_to_range ) {
        std::vector<tripoint_bub_ms> ext = continue_line( ctx.trajectory, ctx.extend_to_range - ctx.range );
        ctx.trajectory.reserve( ctx.trajectory.size() + ext.size() );
        ctx.trajectory.insert( ctx.trajectory.end(), ext.begin(), ext.end() );
    }
    return ctx;
}

void apply_pellet_shot_spread( const ballistics_shot_context &ctx, const projectile &proj,
                               map *here, const tripoint_bub_ms &source,
                               const tripoint_bub_ms &target_arg, const tripoint_bub_ms &first_p,
                               tripoint_bub_ms &target_c, std::vector<tripoint_bub_ms> &t_copy,
                               double &spread )
{
    if( proj.shot_spread <= 0 ) {
        return;
    }
    double sample = rng_normal( ( here != nullptr ? here->world() : nullptr ),  -proj.shot_spread,
                                proj.shot_spread );
    sample = sample >= 0 ? sample : -sample;
    const units::angle arc = std::min( units::from_arcmin( sample ), 30_degrees );
    spread = tan( arc / 2 ) * 2.0;
    const double max_spread = spread * ( t_copy.size() - 1 );
    if( max_spread >= 1.0 ) {
        const double dx = target_c.x() - source.x();
        const double dy = target_c.y() - source.y();
        units::angle d = units::atan2( dy, dx );
        d += ( ccb::sim::random::chance( ( here != nullptr ? here->world() : nullptr ),
                                         2 ) ? 1 : -1 ) * arc;
        target_c.x() = std::clamp( source.x() + roll_remainder( ( here != nullptr ? here->world() :
                                   nullptr ),  ctx.range * cos( d ) ), 0, MAPSIZE_X - 1 );
        target_c.y() = std::clamp( source.y() + roll_remainder( ( here != nullptr ? here->world() :
                                   nullptr ),  ctx.range * sin( d ) ), 0, MAPSIZE_Y - 1 );
        if( target_c == source ) {
            target_c.x() = source.x() + sgn( dx );
            target_c.y() = source.y() + sgn( dy );
        }
        t_copy = ccb::domains::maps::find_clear_path( *here, first_p, target_c );
        t_copy.insert( t_copy.begin(), first_p );
        t_copy.insert( t_copy.begin(), source );
        if( !ctx.no_overshoot && ctx.range < ctx.extend_to_range ) {
            std::vector<tripoint_bub_ms> ext = continue_line( t_copy, ctx.extend_to_range - ctx.range );
            t_copy.reserve( t_copy.size() + ext.size() );
            t_copy.insert( t_copy.end(), ext.begin(), ext.end() );
        }
    }
    add_msg_debug( debugmode::DF_RANGED,
                   "shot_spread: %d; spread roll/max_spread: %.2f/%.2f; target (orig/hit): %s/%s",
                   proj.shot_spread, spread, max_spread,
                   target_arg.to_string_writable(), target_c.to_string_writable() );
}

void rescale_projectile_damage( projectile &proj, const double scale, const bool first,
                                const int distance, double &point_blank_rescale )
{
    if( proj.count > 1 ) {
        proj.shot_impact.mult_damage( scale );
        if( first && distance <= 1 ) {
            point_blank_rescale = scale;
        }
    } else {
        proj.impact.mult_damage( scale );
    }
}

void resolve_projectile_creature_hit( const ballistics_shot_context &ctx,
                                      dealt_projectile_attack &attack, projectile &proj,
                                      map *here, Creature *origin, Creature &critter,
                                      const tripoint_bub_ms &tp, const tripoint_bub_ms &target_arg,
                                      const std::vector<tripoint_bub_ms> &t_copy,
                                      const double cur_missed_by, const bool print_messages,
                                      const weakpoint_attack &wp_attack, const size_t step_idx,
                                      bool &has_momentum, size_t &stop_idx )
{
    critter.deal_projectile_attack( here, ctx.null_source ? nullptr : origin, attack,
                                    cur_missed_by, print_messages, wp_attack );

    if( origin != nullptr ) {
        critter.on_attacked( *origin, tp == target_arg );
    }

    if( attack.last_hit_critter == nullptr ) {
        return;
    }
    const field_type_id blood_type = critter.bloodType();
    if( blood_type ) {
        const size_t bt_len = ccb::internal::ballistics_split::blood_trail_len(
                                  attack.dealt_dam.total_damage() );
        if( bt_len > 0 ) {
            const tripoint_bub_ms &dest = move_along_line( tp, t_copy, bt_len );
            ccb::domains::maps::add_splatter_trail( *here, blood_type, tp, dest );
        }
    }
    if( here->is_reality_bubble() ) {
        sfx::do_projectile_hit( *attack.last_hit_critter );
    }
    if( proj.proj_effects.count( ammo_effect_EXCESS_PEN ) &&
        attack.dealt_dam.total_damage() >= attack.last_hit_critter->get_hp_max() ) {
        const double size_mult = ccb::sim::combat::BallisticsTrace::excess_penetration_scale(
                                     static_cast<int>( attack.last_hit_critter->get_size() ) );
        proj.shot_impact.mult_damage( size_mult, true );
    } else {
        has_momentum = false;
        stop_idx = step_idx;
    }
}

void render_projectile_flight_and_vfx( const ballistics_shot_context &ctx, map *here,
                                       const tripoint_bub_ms &source, const tripoint_bub_ms &tp,
                                       std::vector<tripoint_bub_ms> &t_copy, const size_t traj_len,
                                       const size_t stop_idx, const projectile &proj,
                                       const weakpoint_attack &wp_attack )
{
    if( ctx.do_animation && ctx.do_draw_line && traj_len > 2 ) {
        const size_t draw_len = ccb::sim::combat::BallisticsTrace::clipped_draw_length( traj_len,
                                stop_idx );
        t_copy.erase( t_copy.begin() );
        t_copy.resize( draw_len );
        std::vector<ccb::protocol::world_coord> t_wc;
        t_wc.reserve( t_copy.size() );
        for( const tripoint_bub_ms &pt : t_copy ) {
            t_wc.push_back( { pt.x(), pt.y(), pt.z() } );
        }
        if( ctx.async_anim ) {
            ccb::sim::session::draw_bullet_async( t_wc, ctx.bullet, true, ctx.custom_bullet_sprite );
        } else {
            ccb::sim::session::draw_bullet_line( t_wc, ctx.bullet, ctx.custom_bullet_sprite );
        }
    } else if( ctx.async_anim && !ctx.do_draw_line && here->is_reality_bubble() ) {
        const size_t draw_len = std::min( traj_len, stop_idx );
        const size_t end_idx = std::min( t_copy.size(), draw_len + 1 );
        if( end_idx > 1 ) {
            std::vector<ccb::protocol::world_coord> dot_wc;
            dot_wc.reserve( end_idx - 1 );
            for( size_t idx = 1; idx < end_idx; ++idx ) {
                dot_wc.push_back( { t_copy[idx].x(), t_copy[idx].y(), t_copy[idx].z() } );
            }
            ccb::sim::session::draw_bullet_async( dot_wc, ctx.bullet, false, ctx.custom_bullet_sprite );
        }
    }

    if( ctx.do_animation && !wp_attack.is_thrown && here->is_reality_bubble() ) {
        const bool energy_beam = proj.proj_effects.count( ammo_effect_LASER ) > 0 ||
                                 proj.proj_effects.count( ammo_effect_PLASMA ) > 0 ||
                                 proj.proj_effects.count( ammo_effect_LIGHTNING ) > 0;
        if( ctx.do_draw_line || energy_beam ) {
            ccb::internal::ballistics_split::play_beam_vfx( *here, source, tp, proj.proj_effects );
        } else if( ctx.is_bullet ) {
            ccb::internal::ballistics_split::play_tracer_vfx( *here, source, tp );
        }
        ccb::internal::ballistics_split::play_impact_spark_vfx( *here, tp );
    }
}

bool step_cabin_window_penetration( map *here, const tripoint_bub_ms &source,
                                    const tripoint_bub_ms &tp, projectile &proj,
                                    vehicle *cabin_vehicle,
                                    const std::vector<int> &cabin_windows,
                                    size_t &next_cabin_window,
                                    bool &crossed_cabin_window )
{
    crossed_cabin_window = false;
    while( cabin_vehicle != nullptr && next_cabin_window < cabin_windows.size() ) {
        const int window = cabin_windows[next_cabin_window];
        const tripoint_bub_ms window_pos = cabin_vehicle->bub_part_pos( *here, window );
        if( rl_dist( source, window_pos ) > rl_dist( source, tp ) ) {
            break;
        }
        ++next_cabin_window;
        vehicle_part &glass = cabin_vehicle->part( window );
        if( !glass.is_available() || glass.open ) {
            continue;
        }
        crossed_cabin_window = true;
        damage_instance &impact = proj.multishot ? proj.shot_impact : proj.impact;
        const float initial = impact.total_damage();
        float remaining = initial;
        const damage_unit *primary = nullptr;
        for( const damage_unit &unit : impact ) {
            const float resistance = glass.info().damage_reduction.at( unit.type );
            remaining -= std::max( 0.0f, resistance - unit.res_pen );
            if( !primary || unit.amount > primary->amount ) {
                primary = &unit;
            }
        }
        if( primary && initial > 0 ) {
            ccb::domains::vehicles::collision::damage_direct(
                *cabin_vehicle, *here, glass, static_cast<int>( initial ), primary->type );
        }
        impact.mult_damage( initial > 0 ? std::max( 0.0f, remaining ) / initial : 0.0f );
        if( remaining <= 0 ) {
            return false;
        }
    }
    return true;
}

void maybe_draw_step_tracer( const ballistics_shot_context &ctx, const map *here,
                             const tripoint_bub_ms &tp, const size_t step_idx,
                             int &projectile_skip_current_frame,
                             int &projectile_skip_calculation )
{
    if( !ctx.do_animation || ctx.do_draw_line || ctx.async_anim ) {
        return;
    }
    if( projectile_skip_current_frame < projectile_skip_calculation ) {
        projectile_skip_current_frame++;
        return;
    }
    if( here->is_reality_bubble() ) {
        std::vector<ccb::protocol::world_coord> traj_wc;
        traj_wc.reserve( ctx.trajectory.size() );
        for( const tripoint_bub_ms &pt : ctx.trajectory ) {
            traj_wc.push_back( { pt.x(), pt.y(), pt.z() } );
        }
        ccb::sim::session::draw_bullet(
        { tp.x(), tp.y(), tp.z() }, static_cast<int>( step_idx ),
        traj_wc, ctx.bullet, ctx.custom_bullet_sprite );
    }
    projectile_skip_current_frame = 0;
    const float projectile_skip_multiplier = 0.1f;
    projectile_skip_calculation =
        std::max( static_cast<size_t>( ctx.range ), step_idx ) * projectile_skip_multiplier;
}

bool step_pellet_tile_impact( const ballistics_shot_context &ctx, dealt_projectile_attack &attack,
                              projectile &proj, map *here, creature_tracker &creatures,
                              const tripoint_bub_ms &target_arg, const tripoint_bub_ms &target_c,
                              const tripoint_bub_ms &tp, const projectile_attack_aim &aim,
                              Creature *origin, const vehicle *in_veh,
                              const bool crossed_cabin_window,
                              const weakpoint_attack &wp_attack,
                              const std::vector<tripoint_bub_ms> &t_copy, const size_t step_idx,
                              const int distance, const double spread, const bool first,
                              bool &print_messages, bool &multishot, double &point_blank_rescale,
                              bool &has_momentum, size_t &stop_idx )
{
    const auto &proj_effects = proj.proj_effects;
    const bool contact_obstacle = proj_effects.count( ammo_effect_STOP_ON_CONTACT ) &&
                                  here->impassable( tp );
    Creature *critter = creatures.creature_at( tp );
    if( origin == critter ) {
        critter = nullptr;
    }
    if( wp_attack.protect_friendlies && origin && critter &&
        ( origin->attitude_to( *critter ) != Creature::Attitude::HOSTILE ||
          critter->attitude_to( *origin ) == Creature::Attitude::FRIENDLY ) ) {
        stop_idx = step_idx;
        return false;
    }
    if( critter != nullptr && critter->digging() && distance > 1 ) {
        critter = nullptr;
    }
    attack.last_hit_critter = nullptr;
    double cur_missed_by = ccb::sim::combat::BallisticsTrace::effective_missed_by(
                               aim.missed_by, spread, distance );
    if( critter != nullptr && tp != target_arg ) {
        cur_missed_by = std::max( rng_float( ( here != nullptr ? here->world() : nullptr ),  0.1,
                                             1.5 - aim.missed_by ) /
                                  critter->ranged_target_size(), 0.4 );
    }
    if( first && proj.count > 1 && distance > 1 ) {
        multishot = true;
        proj.multishot = true;
        print_messages = false;
    }
    if( critter != nullptr && cur_missed_by < 1.0 ) {
        if( critter->is_underwater() &&
            here->has_flag( ter_furn_flag::TFLAG_SWIM_UNDER, critter->pos_bub() ) &&
            !here->has_flag( ter_furn_flag::TFLAG_THIN_ICE, critter->pos_bub() ) ) {
            const double it = ccb::domains::maps::shoot( *here, tp, proj, !ctx.no_item_damage &&
                              tp == target_c );
            if( it > 0 ) {
                rescale_projectile_damage( proj, it, first, distance, point_blank_rescale );
            }
            if( origin != nullptr ) {
                origin->add_msg_if_player( m_info, _( "Your shot is blocked by the surface." ) );
            }
            return true;
        }
        const ccb::sim::WorldRuntime *const rt = critter->world() != nullptr ? critter->world() :
                ( here != nullptr ? here->world() : nullptr );
        if( in_veh != nullptr && veh_pointer_or_null( here->veh_at( tp ) ) == in_veh &&
            rt != nullptr && rt->controls() != nullptr && rt->controls()->controlled( *critter ) ) {
            return true;
        }
        if( critter->attitude_to( *origin ) == Creature::Attitude::FRIENDLY &&
            origin->check_avoid_friendly_fire() ) {
            return true;
        }
        resolve_projectile_creature_hit(
            ctx, attack, proj, here, origin, *critter, tp, target_arg, t_copy,
            cur_missed_by, print_messages, wp_attack, step_idx, has_momentum, stop_idx );
    } else if( ( in_veh != nullptr && veh_pointer_or_null( here->veh_at( tp ) ) == in_veh ) ||
               ( crossed_cabin_window && veh_pointer_or_null( here->veh_at( tp ) ) == ctx.cabin_vehicle ) ) {
        // Do not damage shooter's own vehicle
    } else {
        const double it = ccb::domains::maps::shoot( *here, tp, proj, !ctx.no_item_damage &&
                          tp == target_c );
        if( it > 0 ) {
            rescale_projectile_damage( proj, it, first, distance, point_blank_rescale );
        } else {
            has_momentum = false;
            stop_idx = step_idx;
        }
    }
    if( proj_effects.count( ammo_effect_STOP_ON_CONTACT ) &&
        ( contact_obstacle || ( critter && !critter->is_underwater() ) ) ) {
        has_momentum = false;
        stop_idx = step_idx;
    }
    return true;
}

void run_single_pellet_trace( const ballistics_shot_context &ctx, const projectile &proj_arg,
                              dealt_projectile_attack &attack, map *here,
                              creature_tracker &creatures,
                              const tripoint_bub_ms &source, const tripoint_bub_ms &target_arg,
                              const projectile_attack_aim &aim, Creature *origin,
                              const vehicle *in_veh, const weakpoint_attack &wp_attack,
                              const tripoint_bub_ms &first_p, const bool first,
                              bool &print_messages, bool &multishot, double &point_blank_rescale )
{
    projectile &proj = attack.proj;
    tripoint_bub_ms &tp = attack.end_point;
    tripoint_bub_ms prev_point = source;
    proj = proj_arg;
    proj.multishot = multishot;
    tripoint_bub_ms target_c = ctx.target;
    std::vector<tripoint_bub_ms> t_copy = ctx.trajectory;
    double spread = 0.0;

    apply_pellet_shot_spread( ctx, proj, here, source, target_arg, first_p, target_c, t_copy, spread );

    const auto boundary = std::find_if( t_copy.begin(), t_copy.end(), [here](
    const tripoint_bub_ms & point ) {
        return !here->inbounds( point );
    } );
    t_copy.erase( boundary, t_copy.end() );
    size_t traj_len = t_copy.size();
    while( traj_len > 0 && rl_dist( source, t_copy[traj_len - 1] ) > proj_arg.range ) {
        --traj_len;
    }

    const float projectile_skip_multiplier = 0.1f;
    int projectile_skip_calculation = ctx.range * projectile_skip_multiplier;
    int projectile_skip_current_frame = ccb::sim::random::range( ( here != nullptr ? here->world() :
                                        nullptr ),  0, projectile_skip_calculation );
    bool has_momentum = true;
    size_t stop_idx = traj_len > 0 ? traj_len - 1 : 0;
    std::vector<int> cabin_windows = ctx.cabin_vehicle
                                     ? ctx.cabin_vehicle->cabin_windows_on_ray( *here, *ctx.cabin_shooter, target_c )
                                     : std::vector<int>();
    size_t next_cabin_window = 0;

    for( size_t i = 1; i < traj_len && ( has_momentum || ctx.stream ); ++i ) {
        tp = t_copy[i];
        const int distance = rl_dist( source, tp );
        if( !first && distance <= 1 ) {
            prev_point = tp;
            proj.shot_impact.mult_damage( point_blank_rescale );
            continue;
        }
        if( tp.z() != prev_point.z() ) {
            tripoint_bub_ms floor1 = prev_point;
            tripoint_bub_ms floor2 = tp;
            if( floor1.z() < floor2.z() ) {
                floor1 += tripoint::above;
            } else {
                floor2 += tripoint::above;
            }
            if( ccb::domains::maps::has_floor_or_water( *here, floor1 ) &&
                ccb::domains::maps::has_floor_or_water( *here, floor2 ) ) {
                tp = prev_point;
                traj_len = --i;
                break;
            }
        }
        if( first ) {
            maybe_draw_step_tracer( ctx, here, tp, i,
                                    projectile_skip_current_frame, projectile_skip_calculation );
        }
        if( in_veh != nullptr ) {
            const optional_vpart_position other = here->veh_at( tp );
            if( in_veh == veh_pointer_or_null( other ) && other->is_inside() ) {
                continue;
            }
        }
        bool crossed_cabin_window = false;
        if( !step_cabin_window_penetration( here, source, tp, proj, ctx.cabin_vehicle,
                                            cabin_windows, next_cabin_window, crossed_cabin_window ) ) {
            has_momentum = false;
            stop_idx = i;
            break;
        }
        if( !step_pellet_tile_impact(
                ctx, attack, proj, here, creatures, target_arg, target_c, tp, aim, origin, in_veh,
                crossed_cabin_window, wp_attack, t_copy, i, distance, spread, first, print_messages,
                multishot, point_blank_rescale, has_momentum, stop_idx ) ) {
            break;
        }
        if( ( !has_momentum || traj_len == size_t( 2 ) ) && proj.count > 1 && distance <= 1 ) {
            proj.count = 1;
        }
        if( ( !has_momentum || !ctx.is_bullet ) && here->impassable( tp ) ) {
            traj_len = i;
            break;
        }
        prev_point = tp;
    }

    if( here->impassable( tp ) ) {
        tp = prev_point;
    }
    if( first ) {
        render_projectile_flight_and_vfx( ctx, here, source, tp, t_copy, traj_len, stop_idx, proj,
                                          wp_attack );
    }
    ccb::internal::ballistics_split::drop_or_embed_projectile( here, attack, proj,
            wp_attack.is_thrown );
    apply_ammo_effects( here->world(), ctx.null_source ? nullptr : origin, tp, proj.proj_effects,
                        attack.dealt_dam.total_damage() );
    const explosion_data &expl = proj.get_custom_explosion();
    if( expl.power > 0.0f ) {
        explosion_handler::explosion( ctx.null_source ? nullptr : origin, here, tp, expl );
    }
}

void handle_projectile_bounce( dealt_projectile_attack &attack, const projectile &proj,
                               map *here, const tripoint_bub_ms &tp,
                               const dispersion_sources &dispersion, Creature *origin,
                               const vehicle *in_veh )
{
    if( !proj.proj_effects.count( ammo_effect_BOUNCE ) ||
        here == nullptr || here->world() == nullptr || here->world()->creatures() == nullptr ) {
        return;
    }
    Creature *mon_ptr = here->world()->creatures()->get_creature_if( [&]( const Creature & z ) {
        if( &z == origin ) {
            return false;
        }
        if( rl_dist( z.pos_bub( *here ), tp ) <= 4 && here->sees( z.pos_bub( *here ), tp, -1 ) ) {
            for( const auto &it : attack.targets_hit ) {
                if( &z == it.first ) {
                    return false;
                }
            }
            return true;
        }
        return false;
    } );
    if( mon_ptr ) {
        Creature &z = *mon_ptr;
        attack.targets_hit[&z].first += 0;
        ccb::sim::messages::push( ( here != nullptr ? here->world() : nullptr ),
                                  _( "The attack bounced to %s!" ), z.get_name() );
        projectile_attack( attack, proj, here, tp, z.pos_bub(), dispersion, origin, in_veh );
        if( here->is_reality_bubble() ) {
            sfx::play_variant_sound( here->world(), "fire_gun", "bio_lightning_tail",
                                     sfx::get_heard_volume( here->world(), z.pos_bub() ),
                                     sfx::get_heard_angle( here->world(), z.pos_bub() ) );
        }
    }
}

} // namespace

bool Character::is_hard_to_hit_character() const
{
    return has_flag( json_flag_HARDTOHIT );
}

void projectile_attack( dealt_projectile_attack &attack, const projectile &proj_arg,
                        map *here, const tripoint_bub_ms &source, const tripoint_bub_ms &target_arg,
                        const dispersion_sources &dispersion, Creature *origin, const vehicle *in_veh,
                        const weakpoint_attack &wp_attack )
{
    if( here == nullptr || here->world() == nullptr || here->world()->creatures() == nullptr ) {
        return;
    }
    creature_tracker &creatures = *here->world()->creatures();
    double initial_range = 0.0;
    double target_size = 1.0;
    const projectile_attack_aim aim = compute_ballistics_aim( proj_arg, *here, creatures, source,
                                      target_arg, dispersion, origin, wp_attack, initial_range, target_size );
    attack.proj = proj_arg;
    attack.last_hit_critter = nullptr;
    attack.dealt_dam = dealt_damage_instance();
    attack.end_point = source;
    attack.missed_by = aim.missed_by;
    if( source == target_arg ) {
        debugmsg( "Projectile_attack targeted own square." );
        return;
    }
    ballistics_shot_context ctx = build_ballistics_trace( proj_arg, here, creatures, source,
                                  target_arg, aim, initial_range, target_size, wp_attack );
    const Character *cabin_shooter = origin ? origin->as_character() : nullptr;
    if( !in_veh && cabin_shooter && cabin_shooter->body_state().in_vehicle &&
        cabin_shooter->pos_bub( *here ) == source ) {
        ctx.cabin_shooter = cabin_shooter;
        ctx.cabin_vehicle = veh_pointer_or_null( here->veh_at( source ) );
    }
    bool first = true;
    bool print_messages = true;
    bool multishot = false;
    double point_blank_rescale = 1.0;
    const tripoint_bub_ms first_p = ctx.trajectory[1];
    for( int j = 0; j < attack.proj.count; ++j ) {
        run_single_pellet_trace( ctx, proj_arg, attack, here, creatures, source, target_arg, aim,
                                 origin, in_veh, wp_attack, first_p, first, print_messages,
                                 multishot, point_blank_rescale );
        first = false;
    }
    handle_projectile_bounce( attack, attack.proj, here, attack.end_point, dispersion, origin, in_veh );
}
