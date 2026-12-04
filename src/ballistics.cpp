#include "ballistics.h"

#include <weakpoint.h>
#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "character.h"
#include "coordinates.h"
#include "crafting.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "dispersion.h"
#include "enums.h"
#include "explosion.h"
#include "explosion_light.h"
#include "game.h"
#include "item.h"
#include "item_location.h"
#include "itype.h"
#include "line.h"
#include "map.h"
#include "map_scale_constants.h"
#include "mapdata.h"
#include "messages.h"
#include "monster.h"
#include "mtype.h"
#include "npc.h"
#include "options.h"
#include "player_control.h"
#include "point.h"
#include "projectile.h"
#include "ranged.h"
#include "rng.h"
#include "sim/combat/combat_pipeline.h"
#include "sim/world/world_runtime.h"
#include "sounds.h"
#include "translations.h"
#include "trap.h"
#include "type_id.h"
#include "units.h"
#include "vfx_emit.h"
#include "viewer.h"
#include "vpart_position.h"
#include "sim/session/viewport_presentation_port.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"

static const ammo_effect_str_id ammo_effect_ACT_ON_RANGED_HIT( "ACT_ON_RANGED_HIT" );
static const ammo_effect_str_id ammo_effect_BOUNCE( "BOUNCE" );
static const ammo_effect_str_id ammo_effect_BURST( "BURST" );
static const ammo_effect_str_id ammo_effect_DRAW_AS_LINE( "DRAW_AS_LINE" );
static const ammo_effect_str_id ammo_effect_EXCESS_PEN( "EXCESS_PEN" );
static const ammo_effect_str_id ammo_effect_HEAVY_HIT( "HEAVY_HIT" );
static const ammo_effect_str_id ammo_effect_JET( "JET" );
static const ammo_effect_str_id ammo_effect_LASER( "LASER" );
static const ammo_effect_str_id ammo_effect_LIGHTNING( "LIGHTNING" );
static const ammo_effect_str_id ammo_effect_MAGIC( "MAGIC" );
static const ammo_effect_str_id ammo_effect_MUZZLE_SMOKE( "MUZZLE_SMOKE" );
static const ammo_effect_str_id ammo_effect_NO_EMBED( "NO_EMBED" );
static const ammo_effect_str_id ammo_effect_NO_ITEM_DAMAGE( "NO_ITEM_DAMAGE" );
static const ammo_effect_str_id ammo_effect_NO_OVERSHOOT( "NO_OVERSHOOT" );
static const ammo_effect_str_id ammo_effect_NO_PENETRATE_OBSTACLES( "NO_PENETRATE_OBSTACLES" );
static const ammo_effect_str_id ammo_effect_NULL_SOURCE( "NULL_SOURCE" );
static const ammo_effect_str_id ammo_effect_PLASMA( "PLASMA" );
static const ammo_effect_str_id ammo_effect_SHATTER_SELF( "SHATTER_SELF" );
static const ammo_effect_str_id ammo_effect_STOP_ON_CONTACT( "STOP_ON_CONTACT" );
static const ammo_effect_str_id ammo_effect_STREAM( "STREAM" );
static const ammo_effect_str_id ammo_effect_STREAM_BIG( "STREAM_BIG" );
static const ammo_effect_str_id ammo_effect_STREAM_TINY( "STREAM_TINY" );
static const ammo_effect_str_id ammo_effect_TANGLE( "TANGLE" );
static const ammo_effect_str_id ammo_effect_WIDE( "WIDE" );

static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_cut( "cut" );
static const damage_type_id damage_stab( "stab" );

static const itype_id itype_glass_shard( "glass_shard" );

static const json_character_flag json_flag_HARDTOHIT( "HARDTOHIT" );

static const map &resolve_bubble_map( const map *here )
{
    if( here != nullptr && here->world() != nullptr ) {
        return here->bubble_map();
    }
    return *here;
}

static void drop_or_embed_projectile( map *here, const dealt_projectile_attack &attack,
                                      projectile &proj_arg, bool is_thrown )
{
    const projectile &proj = attack.proj;
    const item &drop_item = proj.get_drop();
    const auto &effects = proj.proj_effects;
    if( drop_item.is_null() ) {
        return;
    }

    const tripoint_bub_ms &pt = attack.end_point;

    if( effects.count( ammo_effect_SHATTER_SELF ) ) {
        // Drop the contents, not the thrown item
        add_msg_if_player_sees( here != nullptr ? here->world() : nullptr, pt,
                                _( "The %s shatters!" ), drop_item.tname() );

        // copies the drop item to spill the contents
        {
            item tmp_drop( drop_item );
            ccb::domains::items::spill_contents( tmp_drop, here, pt );
        }

        // TODO: Non-glass breaking
        // TODO: Wine glass breaking vs. entire sheet of glass breaking
        // TODO: Refine logic to allow for overlapping maps.
        if( here->is_reality_bubble() ) {
            sounds::sound( here->world(), pt, 16, sounds::sound_t::combat, _( "glass breaking!" ),
                           false, "bullet_hit", "hit_glass" );
        }

        const units::mass shard_mass = itype_glass_shard->weight;
        const int max_nb_of_shards = floor( to_gram( drop_item.type->weight ) / to_gram( shard_mass ) );
        const int nb_of_dropped_shard = std::max( 0,
                                        ccb::sim::random::range( ( here != nullptr ? here->world() : nullptr ),  max_nb_of_shards / 2,
                                                max_nb_of_shards - 1 ) );

        for( int i = 0; i < nb_of_dropped_shard; ++i ) {
            item shard( itype_glass_shard );
            //actual dropping of shards
            here->add_item_or_charges( pt, shard );
        }

        return;
    }

    if( effects.count( ammo_effect_BURST ) ) {
        // Drop the contents, not the thrown item.
        const map &bubble_map = resolve_bubble_map( here );
        add_msg_if_player_sees( bubble_map.world() != nullptr ? bubble_map.world() :
                                ( here != nullptr ? here->world() : nullptr ),
                                bubble_map.get_bub( here->get_abs( pt ) ), _( "The %s bursts!" ),
                                drop_item.tname() );

        // copies the drop item to spill the contents
        {
            item tmp_drop( drop_item );
            ccb::domains::items::spill_contents( tmp_drop, here, pt );
        }

        // TODO: Sound
        return;
    }

    const int recovery_chance = is_thrown ? drop_item.type->thrown_recovery_chance : 100;
    const bool recovered = recovery_chance == 100 ||
                           ( recovery_chance > 0 &&
                             ccb::sim::random::ratio( ( here != nullptr ? here->world() : nullptr ),  recovery_chance, 100 ) );
    if( !recovered ) {
        item tmp_drop( drop_item );
        ccb::domains::items::spill_contents( tmp_drop, here, pt );
    }

    // Copy the item
    item dropped_item = drop_item;

    monster *mon = dynamic_cast<monster *>( attack.last_hit_critter );

    // We can only embed in monsters
    bool mon_there = mon != nullptr && !mon->is_dead_state();
    // And if we actually want to embed
    bool embed = recovered && mon_there && effects.count( ammo_effect_NO_EMBED ) == 0 &&
                 effects.count( ammo_effect_TANGLE ) == 0;
    // Don't embed in small creatures
    if( embed ) {
        const creature_size critter_size = mon->get_size();
        const units::volume vol = dropped_item.volume();
        embed = embed && ( critter_size > creature_size::tiny || vol < 250_ml );
        embed = embed && ( critter_size > creature_size::small || vol < 500_ml );
        // And if we deal enough damage
        // Item volume bumps up the required damage too
        // FIXME: Hardcoded damage types
        embed = embed &&
                ( attack.dealt_dam.type_damage( damage_cut ) / 2 ) +
                attack.dealt_dam.type_damage( damage_stab ) >
                attack.dealt_dam.type_damage( damage_bash ) +
                vol * 3 / 250_ml + ccb::sim::random::range( ( here != nullptr ? here->world() : nullptr ),  0, 5 );
    }

    if( embed ) {
        if( proj_arg.proj_effects.count( ammo_effect_BOUNCE ) ) {
            proj_arg.proj_effects.erase( ammo_effect_BOUNCE );
        }
        mon->add_item( dropped_item );
        add_msg_if_player_sees( mon->world() != nullptr ? mon->world() :
                                ( here != nullptr ? here->world() : nullptr ),
                                pt, _( "The %1$s embeds in %2$s!" ),
                                dropped_item.tname(), mon->disp_name() );
    } else {
        bool do_drop = recovered;
        // monsters that are able to be tied up will store the item another way
        // see monexamine.cpp tie_or_untie()
        // if they aren't friendly they will try and break out of the net/bolas/lasso
        // players and NPCs just get the downed effect, and item is dropped.
        // TODO: storing the item on player until they recover from downed
        if( effects.count( ammo_effect_TANGLE ) && mon_there ) {
            do_drop = false;
        }
        if( recovered && effects.count( ammo_effect_ACT_ON_RANGED_HIT ) ) {
            // Don't drop if it exploded
            do_drop = !ccb::domains::items::activate_thrown( dropped_item,  attack.end_point );
        }

        if( here != nullptr ) {
            if( do_drop ) {
                craft_relocated( here->add_item_or_charges_ret_loc( attack.end_point, dropped_item ) );
            }

            if( effects.count( ammo_effect_HEAVY_HIT ) ) {
                if( here->has_flag( ter_furn_flag::TFLAG_LIQUID, pt ) ) {
                    sounds::sound( here->world(), pt, 10, sounds::sound_t::combat, _( "splash!" ),
                                   false, "bullet_hit", "hit_water" );
                } else {
                    sounds::sound( here->world(), pt, 8, sounds::sound_t::combat, _( "thud." ),
                                   false, "bullet_hit", "hit_wall" );
                }
            }

            const trap &tr = here->tr_at( pt );
            if( tr.triggered_by_item( dropped_item ) ) {
                tr.trigger( *here, pt, dropped_item );
            }
        }
    }
}

static size_t blood_trail_len( int damage )
{
    if( damage > 50 ) {
        return 3;
    } else if( damage > 20 ) {
        return 2;
    } else if( damage > 0 ) {
        return 1;
    }
    return 0;
}

projectile_attack_aim projectile_attack_roll( const dispersion_sources &dispersion, double range,
        double target_size, const ccb::sim::WorldRuntime *world )
{
    projectile_attack_aim aim;

    // dispersion is a measure of the dispersion of shots due to the gun + shooter characteristics
    // i.e. it is independent of any particular shot

    // shot_dispersion is the actual dispersion for this particular shot, i.e.
    // the error angle between where the shot was aimed and where this one actually went
    // NB: some cases pass dispersion == 0 for a "never misses" shot e.g. bio_magnet,
    aim.dispersion = dispersion.roll( world );
    add_msg_debug( debugmode::DF_RANGED, "Dispersion rolled / max possible : %f / %f; %f / %f degrees",
                   aim.dispersion, dispersion.max(), aim.dispersion / 60.0, dispersion.max() / 60.0 );

    // an isosceles triangle is formed by the intended and actual target tiles
    aim.missed_by_tiles = iso_tangent( range, units::from_arcmin( aim.dispersion ) );
    // fraction we missed a monster target by (0.0 = perfect hit, 1.0 = miss)
    if( target_size > 0.0 ) {
        aim.missed_by = std::min( 1.0, aim.missed_by_tiles / target_size );
    } else {
        // Special case 0 size targets, just to be safe from 0.0/0.0 NaNs
        aim.missed_by = 1.0;
    }

    return aim;
}

// Combat VFX helpers (light overlay). All no-op in tests / curses via play_vfx,
// and gated on player visibility so an off-screen shooter isn't given away.

// A line streak swept from source to impact. Genuine energy weapons
// (LASER / PLASMA / LIGHTNING) get a bright coloured beam; anything else drawn as
// a line — non-energy DRAW_AS_LINE ammo, or ordinary bullets under the
// BULLETS_AS_LASERS option — gets the faint warm-white tracer, not a red beam.
static void play_beam_vfx( const map &here, const tripoint_bub_ms &source, const tripoint_bub_ms &impact,
                           const std::set<ammo_effect_str_id> &fx )
{
    explosion_light_str_id recipe = explosion_lights::bullet_tracer;
    if( fx.count( ammo_effect_LASER ) ) {
        recipe = explosion_lights::beam_laser;
    } else if( fx.count( ammo_effect_PLASMA ) ) {
        recipe = explosion_lights::beam_plasma;
    } else if( fx.count( ammo_effect_LIGHTNING ) ) {
        recipe = explosion_lights::beam_lightning;
    }
    const viewer *const player_view = here.world() != nullptr ? here.world()->player_view() : nullptr;
    // Draw if either endpoint is visible — a beam crossing the screen reads even
    // when one end is in shadow.
    if( player_view == nullptr || ( !player_view->sees( here, source ) && !player_view->sees( here, impact ) ) ) {
        return;
    }
    vfx_emit e;
    e.shape = vfx_shape::line;
    e.origin = source;
    e.target = impact;
    e.radius = 1; // 1-tile-wide beam spine
    e.range = std::max( 1, rl_dist( source, impact ) );
    e.light = recipe;
    explosion_handler::play_vfx( e, here );
}

// A faint tracer streak along a normal bullet's flight path.
static void play_tracer_vfx( const map &here, const tripoint_bub_ms &source, const tripoint_bub_ms &impact )
{
    const viewer *const player_view = here.world() != nullptr ? here.world()->player_view() : nullptr;
    if( player_view == nullptr || ( !player_view->sees( here, source ) && !player_view->sees( here, impact ) ) ) {
        return;
    }
    vfx_emit e;
    e.shape = vfx_shape::line;
    e.origin = source;
    e.target = impact;
    e.radius = 1;
    e.range = std::max( 1, rl_dist( source, impact ) );
    e.light = explosion_lights::bullet_tracer;
    explosion_handler::play_vfx( e, here );
}

// A small spark of light at the projectile's impact tile (any tile: hit, wall,
// ground or clean miss).
static void play_impact_spark_vfx( const map &here, const tripoint_bub_ms &impact )
{
    const viewer *const player_view = here.world() != nullptr ? here.world()->player_view() : nullptr;
    if( player_view == nullptr || !player_view->sees( here, impact ) ) {
        return;
    }
    vfx_emit e;
    e.shape = vfx_shape::point;
    e.origin = impact;
    e.target = impact;
    e.light = explosion_lights::impact_spark;
    explosion_handler::play_vfx( e, here );
}

void projectile_attack( dealt_projectile_attack &attack, const projectile &proj_arg,
                        const tripoint_bub_ms &source, const tripoint_bub_ms &target_arg,
                        const dispersion_sources &dispersion, Creature *origin, const vehicle *in_veh,
                        const weakpoint_attack &wp_attack )
{
    map *const here =
        ( origin != nullptr && origin->world() != nullptr &&
          origin->world()->active_map_context() != nullptr ) ?
        &origin->world()->current_map() :
        // STEP3-LEGACY-WRAPPER (LF-ONLY): tests/{coverage,projectile,projectile_boundary}_test.cpp
        ( g != nullptr ? &g->runtime().current_map() : nullptr );
    projectile_attack( attack, proj_arg, here, source, target_arg, dispersion,
                       origin, in_veh, wp_attack );
}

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

        const map &bubble_map = resolve_bubble_map( here );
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
        const size_t bt_len = blood_trail_len( attack.dealt_dam.total_damage() );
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
        const size_t draw_len = ccb::sim::combat::BallisticsTrace::clipped_draw_length( traj_len, stop_idx );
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
            play_beam_vfx( *here, source, tp, proj.proj_effects );
        } else if( ctx.is_bullet ) {
            play_tracer_vfx( *here, source, tp );
        }
        play_impact_spark_vfx( *here, tp );
    }
}

void publish_projectile_combat_event( const ballistics_shot_context &ctx,
                                      const dealt_projectile_attack &attack,
                                      const map *here, const tripoint_bub_ms &source,
                                      const tripoint_bub_ms &tp, const Creature *origin,
                                      const weakpoint_attack &wp_attack )
{
    if( ccb::sim::combat::default_combat_event_bus().subscriber_count() == 0 ) {
        return;
    }
    ccb::sim::combat::CombatEvent ev;
    ev.kind = attack.last_hit_critter != nullptr
              ? ccb::sim::combat::CombatEventKind::attack_hit
              : ccb::sim::combat::CombatEventKind::projectile_impact;
    ev.hit = ctx.hit_roll;
    ev.commit.kind = wp_attack.is_thrown
                     ? ccb::sim::combat::CombatKind::thrown
                     : ccb::sim::combat::CombatKind::ranged;
    if( origin != nullptr ) {
        if( const std::optional<int> attacker_id = origin->character_stable_id() ) {
            ev.commit.attacker = ccb::protocol::entity_ref::from_character( *attacker_id );
        }
    }
    const tripoint_abs_ms src_abs = here->get_abs( source );
    const tripoint_abs_ms imp_abs = here->get_abs( tp );
    ev.commit.origin = { src_abs.x(), src_abs.y(), src_abs.z() };
    ev.commit.impact_pos = { imp_abs.x(), imp_abs.y(), imp_abs.z() };
    ev.commit.dealt_damage = attack.dealt_dam.total_damage();
    ev.commit.headshot = attack.headshot;
    ev.commit.target_killed = attack.last_hit_critter != nullptr &&
                              attack.last_hit_critter->is_dead_state();
    ccb::sim::combat::default_combat_event_bus().publish( ev );
}

bool step_pellet_tile_impact( const ballistics_shot_context &ctx, dealt_projectile_attack &attack,
                              projectile &proj, map *here, creature_tracker &creatures,
                              const tripoint_bub_ms &target_arg, const tripoint_bub_ms &target_c,
                              const tripoint_bub_ms &tp, const projectile_attack_aim &aim,
                              Creature *origin, const vehicle *in_veh,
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
            const double it = ccb::domains::maps::shoot( *here, tp, proj, !ctx.no_item_damage && tp == target_c );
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
    } else if( in_veh != nullptr && veh_pointer_or_null( here->veh_at( tp ) ) == in_veh ) {
        // Do not damage shooter's own vehicle
    } else {
        const double it = ccb::domains::maps::shoot( *here, tp, proj, !ctx.no_item_damage && tp == target_c );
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
        if( first && ctx.do_animation && !ctx.do_draw_line && !ctx.async_anim ) {
            if( projectile_skip_current_frame >= projectile_skip_calculation ) {
                if( here->is_reality_bubble() ) {
                    std::vector<ccb::protocol::world_coord> traj_wc;
                    traj_wc.reserve( ctx.trajectory.size() );
                    for( const tripoint_bub_ms &pt : ctx.trajectory ) {
                        traj_wc.push_back( { pt.x(), pt.y(), pt.z() } );
                    }
                    ccb::sim::session::draw_bullet(
                        { tp.x(), tp.y(), tp.z() }, static_cast<int>( i ),
                        traj_wc, ctx.bullet, ctx.custom_bullet_sprite );
                }
                projectile_skip_current_frame = 0;
                projectile_skip_calculation =
                    std::max( static_cast<size_t>( ctx.range ), i ) * projectile_skip_multiplier;
            } else {
                projectile_skip_current_frame++;
            }
        }
        if( in_veh != nullptr ) {
            const optional_vpart_position other = here->veh_at( tp );
            if( in_veh == veh_pointer_or_null( other ) && other->is_inside() ) {
                continue;
            }
        }
        if( !step_pellet_tile_impact(
                ctx, attack, proj, here, creatures, target_arg, target_c, tp, aim, origin, in_veh,
                wp_attack, t_copy, i, distance, spread, first, print_messages, multishot,
                point_blank_rescale, has_momentum, stop_idx ) ) {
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
        render_projectile_flight_and_vfx( ctx, here, source, tp, t_copy, traj_len, stop_idx, proj, wp_attack );
    }
    drop_or_embed_projectile( here, attack, proj, wp_attack.is_thrown );
    apply_ammo_effects( here->world(), ctx.null_source ? nullptr : origin, tp, proj.proj_effects,
                        attack.dealt_dam.total_damage() );
    const explosion_data &expl = proj.get_custom_explosion();
    if( expl.power > 0.0f ) {
        explosion_handler::explosion( ctx.null_source ? nullptr : origin, here, tp, expl );
    }
    publish_projectile_combat_event( ctx, attack, here, source, tp, origin, wp_attack );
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
    const projectile_attack_aim aim = compute_ballistics_aim(
                                          proj_arg, *here, creatures, source, target_arg,
                                          dispersion, origin, wp_attack, initial_range, target_size );

    attack.proj = proj_arg;
    attack.last_hit_critter = nullptr;
    attack.dealt_dam = dealt_damage_instance();
    attack.end_point = source;
    attack.missed_by = aim.missed_by;

    if( source == target_arg ) {
        debugmsg( "Projectile_attack targeted own square." );
        return;
    }

    const ballistics_shot_context ctx = build_ballistics_trace(
                                            proj_arg, here, creatures, source, target_arg, aim,
                                            initial_range, target_size, wp_attack );

    bool first = true;
    bool print_messages = true;
    bool multishot = false;
    double point_blank_rescale = 1.0;
    const tripoint_bub_ms first_p = ctx.trajectory[1];
    for( int j = 0; j < attack.proj.count; ++j ) {
        run_single_pellet_trace(
            ctx, proj_arg, attack, here, creatures, source, target_arg, aim, origin, in_veh,
            wp_attack, first_p, first, print_messages, multishot, point_blank_rescale );
        first = false;
    }

    handle_projectile_bounce( attack, attack.proj, here, attack.end_point, dispersion, origin, in_veh );
}
