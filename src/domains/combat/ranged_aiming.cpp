#include "domains/combat/ranged.h"

#include "combat_internal.h"

#include "domains/map/map_viewpoint.h"
#include "domains/combat/ranged_actions.h"
#include "domains/combat/sling.h"
#include "domains/items/fault.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include "domains/systems/coordinates.h"
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "domains/combat/ballistics.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h" // IWYU pragma: keep
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character_id.h"
#include "domains/systems/color.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/combat/dispersion.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/combat/explosion_light.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/items/gun_mode.h"
#include "domains/systems/input_enums.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_tname.h"
#include "domains/items/itype.h"
#include "domains/map/line.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/magic_type.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/systems/math_defines.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/movement/move_mode.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/character/pimpl.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/combat/projectile.h"
#include "domains/systems/ret_val.h"
#include "domains/creatures/riding_config.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/combat/vfx_emit.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/combat/weakpoint.h"
#include "domains/character/char_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/player_control.h"

static const ammo_effect_str_id ammo_effect_MAGIC( "MAGIC" );
static const efftype_id effect_quadruped_full( "quadruped_full" );
static const flag_id json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
static const skill_id skill_gun( "gun" );
using ccb::internal::combat_split::do_aim;

bool Creature::ignores_projectile_attacker( const Creature &attacker ) const
{
    return attitude_to( attacker ) != Attitude::HOSTILE;
}

std::optional<bool> Character::monster_ignores_this_attacker( const monster &mon ) const
{
    switch( mon.attitude( this ) ) {
        case MATT_FRIEND:
        case MATT_FPASSIVE:
        case MATT_IGNORE:
            return true;
        case MATT_FLEE:
        case MATT_FOLLOW:
        case MATT_ATTACK:
            return false;
        case MATT_NULL:
        case NUM_MONSTER_ATTITUDES:
            return true;
    }
    return true;
}

bool monster::ignores_projectile_attacker( const Creature &attacker ) const
{
    return attacker.monster_ignores_this_attacker( *this ).value_or(
               Creature::ignores_projectile_attacker( attacker ) );
}

bool npc::ignores_projectile_attacker( const Creature &attacker ) const
{
    if( attacker.world() != nullptr && attacker.world()->controls() != nullptr &&
        attacker.world()->controls()->controlled( attacker ) ) {
        switch( get_attitude() ) {
            case NPCATT_KILL:
            case NPCATT_FLEE:
            case NPCATT_FLEE_TEMP:
                return false;
            default:
                return true;
        }
    }
    return Creature::ignores_projectile_attacker( attacker );
}

double projectile_target_mobility_weight( const Creature &target, const map &here,
        const Creature *attacker )
{
    if( target.has_flag( mon_flag_IMMOBILE ) || target.has_flag( json_flag_CANNOT_MOVE ) ||
        target.has_effect_with_flag( json_flag_CANNOT_MOVE ) ) {
        return 1.0;
    }

    double target_weight = 0.0;
    target_weight += 0.1;

    if( attacker != nullptr && target.sees( here, *attacker ) ) {
        double awareness_weight = 0.25;
        if( target.ignores_projectile_attacker( *attacker ) ) {
            awareness_weight *= 0.5;
        }
        target_weight += awareness_weight;
    }

    const double target_speed = std::max( 1.0, static_cast<double>( target.get_speed() ) );
    const double attacker_speed = attacker != nullptr ?
                                  std::max( 1.0, static_cast<double>( attacker->get_speed() ) ) : 100.0;
    // Attacker speed improves the ability to respond to a moving target, but
    // with sharply diminishing returns.  Equal speeds produce 1.0; a 2x
    // attacker advantage produces 0.75, and a 5x advantage produces 0.6.
    const double speed_factor = 0.5 + 0.5 * target_speed / attacker_speed;
    target_weight *= speed_factor;

    return std::clamp( 1.0 + target_weight, 1.0, 2.5 );
}

double occupied_tile_fraction( creature_size target_size )
{
    switch( target_size ) {
        case creature_size::tiny:
            return 0.1;
        case creature_size::small:
            return 0.25;
        case creature_size::medium:
            return 0.5;
        case creature_size::large:
            return 0.75;
        case creature_size::huge:
            return 1.0;
        case creature_size::num_sizes:
            debugmsg( "ERROR: Invalid Creature size class." );
            break;
    }

    return 0.5;
}

double Character::ranged_stance_factor() const
{
    if( is_crouching() || ( has_effect( effect_quadruped_full ) && is_running() ) ) {
        return 0.6;
    } else if( is_prone() ) {
        return 0.25;
    }
    return 1.0;
}

double Creature::ranged_target_size() const
{
    const double stance_factor = ranged_stance_factor();
    if( has_flag( mon_flag_HARDTOSHOOT ) ) {
        switch( get_size() ) {
            case creature_size::tiny:
            case creature_size::small:
                return stance_factor * occupied_tile_fraction( creature_size::tiny );
            case creature_size::medium:
                return stance_factor * occupied_tile_fraction( creature_size::small );
            case creature_size::large:
                return stance_factor * occupied_tile_fraction( creature_size::medium );
            case creature_size::huge:
                return stance_factor * occupied_tile_fraction( creature_size::large );
            case creature_size::num_sizes:
                debugmsg( "ERROR: Invalid Creature size class." );
                break;
        }
    }
    return stance_factor * occupied_tile_fraction( get_size() );
}

int range_with_even_chance_of_good_hit( int dispersion )
{
    int even_chance_range = 0;
    while( static_cast<unsigned>( even_chance_range ) <
           Creature::dispersion_for_even_chance_of_good_hit.size() &&
           dispersion < Creature::dispersion_for_even_chance_of_good_hit[ even_chance_range ] ) {
        even_chance_range++;
    }
    return even_chance_range;
}


static double target_size_in_moa( int range, double size )
{
    return atan2( size, range ) * 60 * 180 / M_PI;
}

Target_attributes::Target_attributes( const ccb::sim::WorldRuntime *const world,
                                      tripoint_bub_ms src, tripoint_bub_ms target )
{
    Creature *target_critter =
        world != nullptr && world->creatures() != nullptr ?
        world->creatures()->creature_at( target ) : nullptr;
    Creature *shooter =
        world != nullptr && world->creatures() != nullptr ?
        world->creatures()->creature_at( src ) : nullptr;
    const Creature *owner = shooter != nullptr ? shooter : target_critter;
    const map *const here_ptr =
        owner != nullptr && owner->world() != nullptr && owner->world()->active_map_context() != nullptr ?
        &owner->active_map() :
        ( world != nullptr && world->active_map_context() != nullptr ? &world->current_map() : nullptr );
    range = rl_dist( src, target );
    if( here_ptr == nullptr ) {
        size = target_critter != nullptr ? target_critter->ranged_target_size() : 0.5;
        size_in_moa = target_size_in_moa( range, size );
        light = 0.0f;
        visible = true;
        return;
    }
    const map &here = *here_ptr;
    size = target_critter != nullptr ?
           target_critter->ranged_target_size() :
           here.ranged_target_size( target );
    size_in_moa = target_size_in_moa( range, size ) ;
    light = here.ambient_light_at( target );
    visible = shooter != nullptr ? shooter->sees( here, target ) : false;
}

Target_attributes::Target_attributes( int rng, double target_size, float light_target,
                                      bool can_see )
{
    range = rng;
    size = target_size;
    size_in_moa = target_size_in_moa( range, size );
    light = light_target;
    visible = can_see;
}


double aim_turning_recoil( const Character &you, const tripoint_bub_ms &src,
                           const std::optional < tripoint_bub_ms > &last_aim_pos,
                           const tripoint_bub_ms &dst )
{
    const double curr_recoil = you.body_state().recoil;
    const tripoint_bub_ms curr_recoil_pos = last_aim_pos.value_or( src );

    if( curr_recoil_pos == dst ) {
        // We're aiming at that point right now, no penalty
        return curr_recoil;
    } else if( curr_recoil_pos == src ) {
        // The player wasn't aiming anywhere, max it out
        return MAX_RECOIL;
    } else {
        // Raise it proportionally to how much
        // the player has to turn from previous aiming point
        // the player loses their aim more quickly if less skilled, normalizing at 5 skill.
        /** @EFFECT_GUN increases the penalty for reorienting aim while below 5 */
        const double skill_penalty = std::max( 0.0, 5.0 - you.get_skill_level( skill_gun ) );
        const double recoil_per_degree = skill_penalty * MAX_RECOIL / 180.0;
        const units::angle angle_curr = coord_to_angle( src, curr_recoil_pos );
        const units::angle angle_desired = coord_to_angle( src, dst );
        const units::angle phi = normalize( angle_curr - angle_desired );
        const units::angle angle = std::min( phi, 360.0_degrees - phi );
        const double angle_ratio = clamp( to_degrees( angle ) / 180.0, 0.0, 1.0 );
        const double angle_penalty = to_degrees( angle ) * recoil_per_degree;

        const double displacement = last_aim_pos ? rl_dist_exact( *last_aim_pos, dst ) : 0.0;
        const double old_range = last_aim_pos ? rl_dist_exact( src, *last_aim_pos ) : 0.0;
        const double new_range = rl_dist_exact( src, dst );
        const double max_range = std::max( { 1.0, old_range, new_range } );
        const double displacement_ratio = clamp( displacement / max_range, 0.0, 1.0 );

        const point_rel_ms aim_vec = curr_recoil_pos.xy() - src.xy();
        const point_rel_ms move_vec = dst.xy() - curr_recoil_pos.xy();
        const double aim_length = std::hypot( aim_vec.x(), aim_vec.y() );
        const double move_length = std::hypot( move_vec.x(), move_vec.y() );
        double lateral_ratio = 1.0;
        if( aim_length > 0.0 && move_length > 0.0 ) {
            const double dot_product = static_cast < double >( aim_vec.x() * move_vec.x() +
                aim_vec.y() * move_vec.y() );
            const double cos_theta = clamp( dot_product / ( aim_length * move_length ),
                                            -1.0, 1.0 );
            lateral_ratio = std::sqrt( std::max( 0.0, 1.0 - cos_theta * cos_theta ) );
        }
        const double directional_factor = 0.1 + 0.9 * lateral_ratio;
        const double displacement_penalty =
            displacement_ratio * ( MAX_RECOIL - curr_recoil ) * 0.25 * directional_factor;

        const double raw_predicted_recoil = curr_recoil + angle_penalty + displacement_penalty;
        const double reset_factor = 0.5 + 0.4 * angle_ratio;
        const double recoil_cap = curr_recoil + ( MAX_RECOIL - curr_recoil ) * reset_factor;
        return std::min( { MAX_RECOIL, raw_predicted_recoil, recoil_cap } );
    }
}

static bool aim_gun_until_recoil( Character &you, const item &weapon,
                                  const tripoint_bub_ms &dst, int aim_threshold,
                                  bool require_aim_move )
{
    const double sight_dispersion = ccb::domains::character::most_accurate_aiming_method_limit( you,  weapon );
    const Target_attributes target( you.world(), you.pos_bub(), dst );
    const double min_recoil = calculate_aim_cap( you, dst );
    const auto aimed = [&]() {
        // Aim to the requested threshold or the best the sights and target allow.
        return you.body_state().recoil <= aim_threshold || you.body_state().recoil - sight_dispersion <= min_recoil;
    };
    if( require_aim_move ) {
        do_aim( you, weapon, target, min_recoil );
    }
    while( you.get_moves() > 0 && !aimed() ) {
        do_aim( you, weapon, target, min_recoil );
    }
    return aimed() || ( !( you.world() != nullptr && you.world()->creatures() != nullptr &&
                           you.world()->creatures()->creature_at( dst ) ) &&
                        you.body_state().recoil <= min_recoil );
}

bool aim_gun_until_threshold( Character &you, const item &weapon,
                              const tripoint_bub_ms &dst, int threshold )
{
    return aim_gun_until_recoil( you, weapon, dst, threshold, false );
}

bool aim_gun_until_threshold( Character &you, const item &weapon,
                              const tripoint_bub_ms &dst, const std::string &action )
{
    const auto aim_types = ccb::domains::character::get_aim_types( you,  weapon );
    auto it = aim_types.begin();
    for( it = aim_types.begin(); it != aim_types.end(); it++ ) {
        if( action == it->action ) {
            break;
        }
    }
    if( it == aim_types.end() ) {
        debugmsg( "Could not find a valid aim_type for %s", action.c_str() );
        return false;
    }
    return aim_gun_until_recoil( you, weapon, dst, it->threshold, true );
}
