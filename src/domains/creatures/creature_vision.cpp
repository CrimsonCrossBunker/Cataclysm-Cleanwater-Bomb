#include "domains/creatures/creature.h"
#include "domains/creatures/creature_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/map/field.h"
#include "domains/map/level_cache.h"
#include "domains/map/lightmap.h"
#include "domains/map/line.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/creatures/mattack_common.h"
#include "domains/systems/mdarray.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/output_text.h"
#include "domains/character/player_control.h"
#include "domains/npc/npc_perception_cache.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_subtile.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_movement_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_vision_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/map/map.h"
#include "domains/npc/npc.h"

namespace
{
map &target_map( const Creature &who )
{
    cata_assert( who.world() != nullptr && who.world()->active_map_context() != nullptr );
    return who.world()->current_map();
}
} // namespace

static const efftype_id effect_all_fours( "all_fours" );
static const efftype_id effect_eff_mind_seeing_bonus_10( "eff_mind_seeing_bonus_10" );
static const efftype_id effect_eff_mind_seeing_bonus_20( "eff_mind_seeing_bonus_20" );
static const efftype_id effect_eff_mind_seeing_bonus_30( "eff_mind_seeing_bonus_30" );
static const efftype_id effect_eff_mind_seeing_bonus_5( "eff_mind_seeing_bonus_5" );
static const efftype_id effect_eff_monster_immune_to_telepathy( "eff_monster_immune_to_telepathy" );
static const efftype_id effect_lying_down( "lying_down" );
static const efftype_id effect_monster_locked_on( "monster_locked_on" );
static const efftype_id effect_no_sight( "no_sight" );
static const efftype_id effect_npc_suspend( "npc_suspend" );
static const efftype_id effect_sleep( "sleep" );
static const efftype_id effect_stumbled_into_invisible( "stumbled_into_invisible" );
static const efftype_id effect_telepathic_ignorance( "telepathic_ignorance" );
static const efftype_id effect_telepathic_ignorance_self( "telepathic_ignorance_self" );
static const field_type_str_id field_fd_last_known( "fd_last_known" );
static const json_character_flag json_flag_INVISIBLE( "INVISIBLE" );
static const json_character_flag json_flag_SUPPRESS_INVISIBILITY( "SUPPRESS_INVISIBILITY" );
static const json_character_flag json_flag_TEEPSHIELD( "TEEPSHIELD" );
static const json_character_flag json_flag_TRUE_SEEING( "TRUE_SEEING" );

bool Creature::cant_do_underwater( bool msg ) const
{
    if( is_underwater() ) {
        if( msg ) {
            add_msg_player_or_npc( m_info, _( "You can't do that while underwater." ),
                                   _( "<npcname> can't do that while underwater." ) );
        }
        return true;
    }
    return false;
}

bool Creature::is_underwater() const
{
    return underwater;
}

bool Creature::is_likely_underwater( const map &here ) const
{
    return is_underwater() ||
           ( has_flag( mon_flag_AQUATIC ) &&
             ( here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, pos_bub( here ) ) ||
               here.has_flag( ter_furn_flag::TFLAG_SWIM_UNDER, pos_bub( here ) ) ) );
}

bool Creature::hallucination_die( map *here, Creature *killer )
{
    const bool h = is_hallucination();
    if( h ) {
        die( here, killer );
    }
    return h;
}

// Detects whether a target is sapient or not (or barely sapient, since ferals count)
bool Creature::has_mind() const
{
    return false;
}

bool Creature::is_ranged_attacker() const
{
    return has_flag( mon_flag_RANGED_ATTACKER );
}

bool monster::is_ranged_attacker() const
{
    if( Creature::is_ranged_attacker() ) {
        return true;
    }
    for( const std::pair<const std::string, mtype_special_attack> &attack :
         type->special_attacks ) {
        if( attack.second->id == "gun" ) {
            return true;
        }
    }
    return false;
}

bool Creature::digging() const
{
    return false;
}

bool Creature::is_dangerous_fields( const field &fld ) const
{
    // Else check each field to see if it's dangerous to us
    for( const auto &dfield : fld ) {
        if( is_dangerous_field( dfield.second ) && !is_immune_field( dfield.first ) ) {
            return true;
        }
    }
    // No fields were found to be dangerous, so the field set isn't dangerous
    return false;
}

bool Creature::is_dangerous_field( const field_entry &entry ) const
{
    // If it's dangerous and we're not immune return true, else return false
    return entry.is_dangerous() && !is_immune_field( entry.get_field_type() );
}

bool Creature::is_immune_fields( const std::vector<field_type_id> &fields ) const
{
    for( const field_type_id fi : fields ) {
        if( !is_immune_field( fi ) ) {
            return false;
        }
    }
    return true;
}

static bool creature_sees_through_cover( const Creature &observer, const map &here,
        const tripoint_bub_ms &pos, const Character &ch, const tripoint_bub_ms &critter_pos,
        const int target_range )
{
    if( !( ch.is_crouching() || ch.has_effect( effect_all_fours ) || ch.is_prone() ||
           pos.z() != ch.posz() ) ) {
        return !ccb::domains::character::is_invisible( ch );
    }
    const int coverage = std::max( ccb::domains::maps::obstacle_coverage( here, pos, critter_pos ),
                                   ccb::domains::maps::ledge_coverage( here, observer, critter_pos ) );
    if( coverage < 30 ) {
        return !ccb::domains::character::is_invisible( ch );
    }
    float size_modifier = 1.0f;
    switch( ch.get_size() ) {
        case creature_size::tiny:
            size_modifier = 2.0f;
            break;
        case creature_size::small:
            size_modifier = 1.4f;
            break;
        case creature_size::medium:
            break;
        case creature_size::large:
            size_modifier = 0.6f;
            break;
        case creature_size::huge:
            size_modifier = 0.15f;
            break;
        case creature_size::num_sizes:
            debugmsg( "ERROR: Creature has invalid size class." );
            break;
    }
    int profile = 120 / size_modifier;
    if( ch.is_crouching() || ch.has_effect( effect_all_fours ) ) {
        profile *= 0.5;
    } else if( ch.is_prone() ) {
        profile *= 0.275;
    }
    if( coverage < profile ) {
        const int vision_modifier = std::max( 30 * ( 1 - coverage / profile ), 1 );
        return target_range <= vision_modifier && !ccb::domains::character::is_invisible( ch );
    }
    return false;
}

static bool creature_hidden_by_environment( const Creature &observer, const map &here,
        const tripoint_bub_ms &pos, const Creature &critter, const tripoint_bub_ms &critter_pos,
        const int target_range )
{
    const bool adjacent_3d = std::abs( pos.x() - critter_pos.x() ) <= 1 &&
                             std::abs( pos.y() - critter_pos.y() ) <= 1 &&
                             std::abs( pos.z() - critter.posz() ) <= 1;
    return ( target_range > 2 && critter.digging() &&
             here.has_flag( ter_furn_flag::TFLAG_DIGGABLE, critter_pos ) ) ||
           ( critter.has_flag( mon_flag_CAMOUFLAGE ) && target_range > observer.get_eff_per() ) ||
           ( critter.has_flag( mon_flag_WATER_CAMOUFLAGE ) &&
             target_range > observer.get_eff_per() &&
             ( critter.is_likely_underwater( here ) ||
               here.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, critter_pos ) ||
               ( here.has_flag( ter_furn_flag::TFLAG_SHALLOW_WATER, critter_pos ) &&
                 critter.get_size() < creature_size::medium ) ) ) ||
           ( critter.has_flag( mon_flag_NIGHT_INVISIBILITY ) &&
             here.light_at( critter_pos ) <= lit_level::LOW ) ||
           ( !observer.is_likely_underwater( here ) && critter.is_likely_underwater( here ) &&
             ccb::internal::creature_split::majority_rule( critter.has_flag( mon_flag_WATER_CAMOUFLAGE ),
                     here.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, critter_pos ),
                     pos.z() != critter.posz() ) ) ||
           ( here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_HIDE_PLACE, critter_pos ) &&
             !adjacent_3d ) ||
           ( here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_SMALL_HIDE, critter_pos ) &&
             critter.has_flag( mon_flag_SMALL_HIDER ) && !adjacent_3d );
}

static bool observer_has_true_seeing(
    const Creature &observer, ccb::domains::npcs::NpcTurnPerceptionCache *const pc )
{
    if( pc != nullptr ) {
        std::optional<bool> *slot = nullptr;
        if( &observer == pc->player_ptr ) {
            slot = &pc->player_has_true_seeing;
        } else if( ccb::domains::npcs::NpcSnapshotEntry *const entry =
                       pc->find_npc( observer.as_npc() ) ) {
            slot = &entry->has_true_seeing;
        }
        if( slot != nullptr ) {
            if( !slot->has_value() ) {
                *slot = observer.has_flag( json_flag_TRUE_SEEING ) ||
                        observer.has_flag( mon_flag_TRUESIGHT );
            }
            return **slot;
        }
    }
    return observer.has_flag( json_flag_TRUE_SEEING ) ||
           observer.has_flag( mon_flag_TRUESIGHT );
}

static bool target_character_is_visible(
    const Character *const c, ccb::domains::npcs::NpcTurnPerceptionCache *const pc )
{
    if( c == nullptr ) {
        return true;
    }
    if( pc != nullptr ) {
        std::optional<bool> *slot = nullptr;
        if( c == pc->player_ptr ) {
            slot = &pc->player_is_invisible;
        } else if( ccb::domains::npcs::NpcSnapshotEntry *const entry =
                       pc->find_npc( c->as_npc() ) ) {
            slot = &entry->cached_is_invisible;
        }
        if( slot != nullptr ) {
            if( !slot->has_value() ) {
                *slot = ccb::domains::character::is_invisible( *c );
            }
            return ! **slot;
        }
    }
    return !ccb::domains::character::is_invisible( *c );
}

static bool turret_sees_from_vehicle_edge(
    Creature &turret, map &here, vehicle *const in_veh, const Creature &target_critter )
{
    if( !turret.is_fake() || in_veh == nullptr ) {
        return false;
    }
    // Avoid the turret's own deck and frames blocking its targeting NPC by
    // checking visibility from the vehicle edge in the turret's horizontal plane.
    const tripoint_bub_ms turret_pos = turret.pos_bub( here );
    const tripoint_bub_ms projected_target( target_critter.pos_bub( here ).xy(), turret_pos.z() );
    std::vector<tripoint_bub_ms> path_to_target = line_to( turret_pos, projected_target );
    path_to_target.insert( path_to_target.begin(), turret_pos );
    while( !path_to_target.empty() ) {
        const optional_vpart_position vp = here.veh_at( path_to_target.back() );
        vehicle *const veh = vp ? &vp->vehicle() : nullptr;
        if( in_veh == veh ) {
            break;
        }
        path_to_target.pop_back();
    }
    if( path_to_target.empty() ) {
        return false;
    }
    const tripoint_bub_ms old_pos = turret_pos;
    turret.setpos( here, path_to_target.back() );
    const bool sees_from_bound = turret.sees( here, target_critter );
    turret.setpos( here, old_pos );
    return sees_from_bound;
}

bool Creature::sees( const map &here, const Creature &critter ) const
{
    const tripoint_bub_ms pos = ccb::domains::maps::observer_position( here, *this );
    const tripoint_bub_ms critter_pos = critter.pos_bub( here );
    if( &critter == this ) {
        return true;
    }
    if( std::abs( pos.z() - critter.posz() ) > ccb::domains::maps::observer_z_range( here, *this ) ) {
        return false;
    }
    const int target_range = rl_dist( pos, critter_pos );
    if( target_range > MAX_VIEW_DISTANCE ) {
        return false;
    }
    if( critter.has_flag( mon_flag_ALWAYS_VISIBLE ) || ( ( has_flag( mon_flag_ALWAYS_SEES_YOU ) ||
            has_effect( effect_monster_locked_on ) ) &&
            ( ( critter.world() != nullptr && critter.world()->controls() != nullptr ) ?
              critter.world()->controls()->controlled( critter ) :
              ( critter.world() != nullptr && &critter == critter.world()->primary_character() ) ) ) ) {
        return true;
    }
    if( has_flag( mon_flag_ALL_SEEING ) ) {
        const int all_seeing_range = all_seeing_vision_range();
        if( all_seeing_range >= 0 ) {
            return target_range <= all_seeing_range;
        }
    }
    if( has_flag( mon_flag_MIND_SEEING ) ) {
        const bool seen_by_mindseers = critter.has_mind() && !critter.has_flag( json_flag_TEEPSHIELD ) &&
                                       !critter.has_effect( effect_eff_monster_immune_to_telepathy ) &&
                                       !critter.has_flag( mon_flag_TEEP_IMMUNE );
        if( seen_by_mindseers ) {
            const int mindsight_bonus_range =
                ( has_effect( effect_eff_mind_seeing_bonus_5 ) * 5 ) +
                ( has_effect( effect_eff_mind_seeing_bonus_10 ) * 10 ) +
                ( has_effect( effect_eff_mind_seeing_bonus_20 ) * 20 ) +
                ( has_effect( effect_eff_mind_seeing_bonus_30 ) * 30 );
            return target_range <= 5 + mindsight_bonus_range;
        }
    }
    if( critter.is_hallucination() &&
        ( ( world() != nullptr && world()->controls() != nullptr ) ?
          !world()->controls()->controlled( *this ) :
          ( world() == nullptr || this != world()->primary_character() ) ) ) {
        return false;
    }
    const ccb::sim::WorldRuntime *const rt = critter.world() != nullptr ? critter.world() :
            ( world() != nullptr ? world() : here.world() );
    ccb::domains::npcs::NpcTurnPerceptionCache *const pc =
        ccb::domains::npcs::get_active_npc_perception_cache( rt );
    if( observer_has_true_seeing( *this, pc ) &&
        ( critter.has_flag( mon_flag_CAMOUFLAGE ) || critter.has_effect_with_flag( json_flag_INVISIBLE ) ||
          critter.has_flag( mon_flag_NIGHT_INVISIBILITY ) ||
          critter.has_flag( mon_flag_PERMANENT_INVISIBILITY ) ) ) {
        return true;
    }
    if( has_effect( effect_stumbled_into_invisible ) &&
        ccb::domains::maps::has_field_at( here, critter_pos, field_fd_last_known ) &&
        ( ( critter.world() != nullptr && critter.world()->controls() != nullptr ) ?
          critter.world()->controls()->controlled( critter ) :
          ( critter.world() != nullptr && &critter == critter.world()->primary_character() ) ) ) {
        return true;
    }
    if( ( critter.has_effect_with_flag( json_flag_INVISIBLE ) ||
          critter.has_flag( mon_flag_PERMANENT_INVISIBILITY ) ) &&
        !critter.has_effect_with_flag( json_flag_SUPPRESS_INVISIBILITY ) ) {
        return false;
    }
    if( has_flag( mon_flag_INFRARED_VISION ) && critter.is_warm() ) {
        const int ir_range = all_seeing_vision_range();
        if( ir_range >= 0 ) {
            return target_range <= ir_range && here.sees( pos, critter_pos, target_range );
        }
    }

    const Character *ch = critter.as_character();
    if( !is_likely_underwater( here ) && critter.is_underwater() &&
        here.has_flag( ter_furn_flag::TFLAG_SWIM_UNDER, critter_pos ) ) {
        return false;
    }
    if( target_range <= 1 ) {
        if( pos.z() == critter.posz() &&
            ccb::domains::vehicles::subtile::has_subtile_opaque_barrier(
                here, pos, critter_pos, as_character(), ch ) ) {
            return false;
        }
        return ( pos.z() == critter.posz() || here.sees( pos, critter_pos, 1 ) ) &&
               target_character_is_visible( ch, pc );
    }
    if( !sees( here, critter_pos, rt != nullptr && &critter == rt->primary_character() ) ) {
        return false;
    }
    if( has_effect( effect_telepathic_ignorance ) &&
        critter.has_effect( effect_telepathic_ignorance_self ) ) {
        return false;
    }
    if( creature_hidden_by_environment( *this, here, pos, critter, critter_pos, target_range ) ) {
        return false;
    }
    if( ch != nullptr ) {
        return creature_sees_through_cover( *this, here, pos, *ch, critter_pos, target_range );
    }
    return true;
}

bool Creature::sees( const map &here, const tripoint_bub_ms &t, bool is_avatar,
                     int range_mod ) const
{
    const tripoint_bub_ms pos = ccb::domains::maps::observer_position( here,  *this );
    if( std::abs( pos.z() - t.z() ) > ccb::domains::maps::observer_z_range( here,  *this ) ) {
        return false;
    }
    const float ambient = here.ambient_light_at( t );
    const int range_cur = sight_range( ambient );
    const int range_day = ( ambient == default_daylight_level() )
                          ? range_cur : sight_range( default_daylight_level() );
    const int range_night = ( ambient == 0.0f ) ? range_cur : sight_range( 0 );
    const int range_max = std::max( range_day, range_night );
    const int range_min = std::min( range_cur, range_max );
    const int wanted_range = rl_dist( pos, t );
    const float natural_light = here.get_cache_ref( t.z() ).natural_light_level_cache;
    if( wanted_range <= range_min ||
        ( wanted_range <= range_max && ambient > natural_light ) ) {
        int range = 0;
        if( ambient > natural_light ) {
            range = MAX_VIEW_DISTANCE;
        } else {
            range = range_min;
        }
        if( has_effect( effect_no_sight ) ) {
            range = 1;
        }
        if( range_mod > 0 ) {
            range = std::min( range, range_mod );
        }
        if( is_avatar ) {
            // Special case monster -> player visibility, forcing it to be symmetric with player vision.
            const ccb::sim::WorldRuntime *const rt = world() != nullptr ? world() : here.world();
            cata_assert( rt != nullptr && rt->primary_character() != nullptr );
            const float player_visibility_factor =
                ccb::domains::character::visibility( rt->player() ) / 100.0f;
            int adj_range = std::floor( range * player_visibility_factor );
            return adj_range >= wanted_range &&
                   here.get_cache_ref( pos.z() ).seen_cache[pos.x()][pos.y()] > LIGHT_TRANSPARENCY_SOLID;
        } else {
            return here.sees( pos, t, range );
        }
    } else {
        return false;
    }
}

Creature *Creature::auto_find_hostile_target( int range, int &boo_hoo, int area )
{
    map &here = target_map( *this );
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr && rt->creatures() != nullptr );

    Creature *target = nullptr;
    Character &player_character = rt->player();
    tripoint_bub_ms player_pos = player_character.pos_bub();
    constexpr int hostile_adj = 2; // Priority bonus for hostile targets
    const int iff_dist = ( range + area ) * 3 / 2 + 6; // iff check triggers at this distance
    // iff safety margin (degrees). less accuracy, more paranoia
    units::angle iff_hangle = units::from_degrees( 15 + area );
    float best_target_rating = -1.0f; // bigger is better
    units::angle u_angle = {};         // player angle relative to turret
    boo_hoo = 0;         // how many targets were passed due to IFF. Tragically.
    bool self_area_iff = false; // Need to check if the target is near the vehicle we're a part of
    bool area_iff = false;      // Need to check distance from target to player
    bool angle_iff = sees( here, player_character ); // Need to check if player is in cone to target
    int pldist = rl_dist( pos_bub( here ), player_pos );
    vehicle *in_veh = is_fake() ? veh_pointer_or_null( here.veh_at( pos_bub( here ) ) ) : nullptr;
    if( pldist < iff_dist && angle_iff ) {
        area_iff = area > 0;
        // The shot starts at the mount. A player on that tile has no bearing
        // from the turret and cannot block shots leaving it.
        // Players inside the same vehicle are also protected from roof fire.
        const optional_vpart_position vp = here.veh_at( player_pos );
        if( in_veh && veh_pointer_or_null( vp ) == in_veh && ( pldist == 0 || vp->is_inside() ) ) {
            angle_iff = false; // No angle IFF, but possibly area IFF
        } else if( pldist < 3 ) {
            // granularity increases with proximity
            iff_hangle = ( pldist == 2 ? 30_degrees : 60_degrees );
        }
        u_angle = coord_to_angle( pos_bub( here ), player_pos );
    }

    if( area > 0 && in_veh != nullptr ) {
        self_area_iff = true;
    }

    std::vector<Creature *> targets = rt->creatures()->get_creatures_if( [&](
    const Creature & critter ) {
        return critter.is_turret_hostile_target( player_character );
    } );
    for( Creature *&m : targets ) {
        if( !sees( here, *m ) && !turret_sees_from_vehicle_edge( *this, here, in_veh, *m ) ) {
            continue;
        }
        int dist = rl_dist( pos_abs(), m->pos_abs() ) + 1; // rl_dist can be 0
        if( dist > range + 1 || dist < area ) {
            // Too near or too far
            continue;
        }
        // Prioritize big, armed and hostile stuff
        float mon_rating = m->power_rating();
        float target_rating = mon_rating / dist;
        if( mon_rating + hostile_adj <= 0 ) {
            // We wouldn't attack it even if it was hostile
            continue;
        }

        if( in_veh != nullptr && veh_pointer_or_null( here.veh_at( m->pos_bub( here ) ) ) == in_veh ) {
            // No shooting stuff on vehicle we're a part of
            continue;
        }
        if( area_iff && rl_dist( player_pos, m->pos_bub( here ) ) <= area ) {
            // Player in AoE
            boo_hoo++;
            continue;
        }
        // Hostility check can be expensive, but we need to inform the player of boo_hoo
        // only when the target is actually "hostile enough"
        bool maybe_boo = false;
        if( angle_iff ) {
            units::angle tangle = coord_to_angle( pos_abs(), m->pos_abs() );
            units::angle diff = units::abs( u_angle - tangle );
            // Player is in the angle and not too far behind the target
            if( ( diff + iff_hangle > 360_degrees || diff < iff_hangle ) &&
                ( dist * 3 / 2 + 6 > pldist ) ) {
                maybe_boo = true;
            }
        }
        if( !maybe_boo && ( ( mon_rating + hostile_adj ) / dist <= best_target_rating ) ) {
            // "Would we skip the target even if it was hostile?"
            // Helps avoid (possibly expensive) attitude calculation
            continue;
        }
        if( m->attitude_to( player_character ) == Attitude::HOSTILE ) {
            target_rating = ( mon_rating + hostile_adj ) / dist;
            if( maybe_boo ) {
                boo_hoo++;
                continue;
            }
        }
        if( target_rating <= best_target_rating || target_rating <= 0 ) {
            continue; // Handle this late so that boo_hoo++ can happen
        }
        // Expensive check for proximity to vehicle
        if( self_area_iff && ccb::internal::creature_split::overlaps_vehicle( in_veh->get_points(),
                m->pos_abs(), area ) ) {
            continue;
        }

        target = m;
        best_target_rating = target_rating;
    }
    return target;
}

/*
 * State check functions
 */

bool Creature::is_warm() const
{
    return true;
}

bool Creature::in_species( const species_id & ) const
{
    return false;
}

bool Creature::is_fake() const
{
    return fake;
}

void Creature::set_fake( const bool fake_value )
{
    fake = fake_value;
}

bool Creature::in_sleep_state() const
{
    return has_effect( effect_sleep ) || has_effect( effect_lying_down ) ||
           has_effect( effect_npc_suspend );
}

/*
 * Killer-related things
 */
Creature *Creature::get_killer() const
{
    return killer;
}

void Creature::set_killer( Creature *const killer )
{
    // Only the first killer will be stored, calling set_killer again with a different
    // killer would mean it's called on a dead creature and therefore ignored.
    if( killer != nullptr && !killer->is_fake() && this->killer == nullptr ) {
        this->killer = killer;
    }
}

void Creature::clear_killer()
{
    killer = nullptr;
}

void Creature::set_summon_time( const time_duration &length )
{
    lifespan_end = calendar::now( world() ) + length;
}

time_point Creature::get_summon_time()
{
    if( !lifespan_end.has_value() ) {
        return calendar::turn_zero;
    }

    return lifespan_end.value();
}

void Creature::decrement_summon_timer()
{
    if( !lifespan_end ) {
        return;
    }
    if( lifespan_end.value() <= calendar::now( world() ) ) {
        die( &target_map( *this ), nullptr );
    }
}

Creature *Creature::get_summoner() const
{
    if( !summoner ) {
        return nullptr;
    }
    const ccb::sim::WorldRuntime *const rt = world();
    if( rt == nullptr ) {
        return nullptr;
    }
    Character *const player_character = rt->primary_character();
    if( player_character != nullptr && summoner.value() == player_character->getID() ) {
        return player_character;
    } else if( rt->creatures() != nullptr ) {
        return rt->creatures()->find_npc( summoner.value() );
    }
    return nullptr;
}

void Creature::set_summoner( Creature *const summoner )
{
    if( summoner != nullptr ) {
        if( const std::optional<character_id> cid = summoner->summoner_character_id() ) {
            this->summoner = *cid;
        }
    }
}

int monster::all_seeing_vision_range() const
{
    return std::max( type->vision_day, type->vision_night );
}

bool monster::is_turret_hostile_target( const Character &owner ) const
{
    return attitude( &owner ) == MATT_ATTACK;
}

std::optional<character_id> Character::summoner_character_id() const
{
    return getID();
}

void Creature::set_summoner( character_id summoner )
{
    this->summoner = summoner;
}

std::string Creature::attitude_raw_string( Attitude att )
{
    switch( att ) {
        case Attitude::HOSTILE:
            return "hostile";
        case Attitude::NEUTRAL:
            return "neutral";
        case Attitude::FRIENDLY:
            return "friendly";
        default:
            return "other";
    }
}

const std::pair<translation, nc_color> &Creature::get_attitude_ui_data( Attitude att )
{
    using pair_t = std::pair<translation, nc_color>;
    static const std::array<pair_t, 5> strings {
        {
            pair_t {to_translation( "Hostile" ), c_red},
            pair_t {to_translation( "Neutral" ), h_white},
            pair_t {to_translation( "Friendly" ), c_green},
            pair_t {to_translation( "Any" ), c_yellow},
            pair_t {to_translation( "BUG: Behavior unnamed.  (Creature::get_attitude_ui_data)" ), h_red}
        }
    };

    if( static_cast<int>( att ) < 0 || static_cast<int>( att ) >= static_cast<int>( strings.size() ) ) {
        return strings.back();
    }

    return strings[static_cast<int>( att )];
}

std::string Creature::replace_with_npc_name( std::string input ) const
{
    replace_substring( input, "<npcname>", disp_name(), true );
    return input;
}
