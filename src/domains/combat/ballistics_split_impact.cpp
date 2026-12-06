#include "domains/combat/ballistics.h"

#include "domains/combat/weakpoint.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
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
#include "domains/combat/explosion_light.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/map/line.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/options.h"
#include "domains/character/player_control.h"
#include "domains/map/point.h"
#include "domains/combat/projectile.h"
#include "domains/combat/ranged.h"
#include "domains/systems/rng.h"
#include "sim/combat/combat_pipeline.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/sounds.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/combat/vfx_emit.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "sim/session/viewport_presentation_port.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"

#include "domains/combat/ballistics_split_internal.h"

static const ammo_effect_str_id ammo_effect_ACT_ON_RANGED_HIT( "ACT_ON_RANGED_HIT" );
static const ammo_effect_str_id ammo_effect_BOUNCE( "BOUNCE" );
static const ammo_effect_str_id ammo_effect_BURST( "BURST" );
static const ammo_effect_str_id ammo_effect_HEAVY_HIT( "HEAVY_HIT" );
static const ammo_effect_str_id ammo_effect_LASER( "LASER" );
static const ammo_effect_str_id ammo_effect_LIGHTNING( "LIGHTNING" );
static const ammo_effect_str_id ammo_effect_NO_EMBED( "NO_EMBED" );
static const ammo_effect_str_id ammo_effect_PLASMA( "PLASMA" );
static const ammo_effect_str_id ammo_effect_SHATTER_SELF( "SHATTER_SELF" );
static const ammo_effect_str_id ammo_effect_TANGLE( "TANGLE" );
static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_cut( "cut" );
static const damage_type_id damage_stab( "stab" );
static const itype_id itype_glass_shard( "glass_shard" );

const map &ccb::internal::ballistics_split::resolve_bubble_map( const map *here )
{
    if( here != nullptr && here->world() != nullptr ) {
        return here->bubble_map();
    }
    return *here;
}

void ccb::internal::ballistics_split::drop_or_embed_projectile( map *here, const dealt_projectile_attack &attack,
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
        const map &bubble_map = ccb::internal::ballistics_split::resolve_bubble_map( here );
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

size_t ccb::internal::ballistics_split::blood_trail_len( int damage )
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
void ccb::internal::ballistics_split::play_beam_vfx( const map &here, const tripoint_bub_ms &source, const tripoint_bub_ms &impact,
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
void ccb::internal::ballistics_split::play_tracer_vfx( const map &here, const tripoint_bub_ms &source, const tripoint_bub_ms &impact )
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
void ccb::internal::ballistics_split::play_impact_spark_vfx( const map &here, const tripoint_bub_ms &impact )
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

