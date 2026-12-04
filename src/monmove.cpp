// Monster movement code; essentially, the AI
#include "monster.h"
#include "sim/session/viewport_presentation_port.h" // IWYU pragma: associated

#include <bodypart.h>
#include <calendar.h>
#include <character_id.h>
#include <coordinates.h>
#include <creature.h>
#include <memory_fast.h>
#include <monster_goal_policy.h>
#include <safe_reference.h>
#include <algorithm>
#include <cfloat>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <string>

#include "behavior.h"
#include "bionics.h"
#include "cata_assert.h"
#include "cata_utility.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "domains/movement/movement_system.h"
#include "effect.h"
#include "enums.h"
#include "field.h"
#include "field_type.h"
#include "gates.h"
#include "line.h"
#include "lua_platform_hooks.h"
#include "map.h"
#include "map_iterator.h"
#include "map_movement_query.h"
#include "map_scale_constants.h"
#include "mapdata.h"
#include "mattack_common.h"
#include "messages.h"
#include "monfaction.h"
#include "mongroup.h"
#include "monster_destination_plan.h"
#include "monster_local_cache.h"
#include "monster_movement_plan.h"
#include "monster_oracle.h"
#include "monster_planning_reaction.h"
#include "avatar.h"
#include "monster_step_selection.h"
#include "monster_target_selection.h"
#include "mtype.h"
#include "npc.h"
#include "options.h"
#include "pathfinding.h"
#include "pimpl.h"
#include "player_control.h"
#include "point.h"
#include "profiling.h"
#include "rng.h"
#include "scent_map.h"
#include "sounds.h"
#include "string_formatter.h"
#include "tileray.h"
#include "translations.h"
#include "trap.h"
#include "type_id.h"
#include "units.h"
#include "vehicle.h"
#include "viewer.h"
#include "vpart_position.h"
#include "weather.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/game/world_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_collision.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "sim/creatures/ai_planner.h"
#include "sim/world/world_runtime.h"
#include "character.h"

namespace
{
map &target_map( const Creature &who )
{
    cata_assert( who.world() != nullptr && who.world()->active_map_context() != nullptr );
    return who.world()->current_map();
}
} // namespace

static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_cut( "cut" );

static const efftype_id effect_absorbed_acidic( "absorbed_acidic" );
static const efftype_id effect_absorbed_electric( "absorbed_electric" );
static const efftype_id effect_bouldering( "bouldering" );
static const efftype_id effect_countdown( "countdown" );
static const efftype_id effect_cramped_space( "cramped_space" );
static const efftype_id effect_docile( "docile" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_dragging( "dragging" );
static const efftype_id effect_grabbed( "grabbed" );
static const efftype_id effect_harnessed( "harnessed" );
static const efftype_id effect_immobilization( "immobilization" );
static const efftype_id effect_led_by_leash( "led_by_leash" );
static const efftype_id effect_monster_locked_on( "monster_locked_on" );
static const efftype_id effect_no_sight( "no_sight" );
static const efftype_id effect_operating( "operating" );
static const efftype_id effect_pacified( "pacified" );
static const efftype_id effect_psi_stunned( "psi_stunned" );
static const efftype_id effect_pushed( "pushed" );
static const efftype_id effect_stumbled_into_invisible( "stumbled_into_invisible" );
static const efftype_id effect_stunned( "stunned" );

static const field_type_str_id field_fd_last_known( "fd_last_known" );

static const flag_id json_flag_AQUATIC( "AQUATIC" );
static const flag_id json_flag_CANNOT_ATTACK( "CANNOT_ATTACK" );
static const flag_id json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
static const flag_id json_flag_FLIES( "FLIES" );
static const flag_id json_flag_GRAB( "GRAB" );
static const flag_id json_flag_GRAB_FILTER( "GRAB_FILTER" );

static const itype_id itype_gasoline( "gasoline" );
static const itype_id itype_napalm( "napalm" );
static const itype_id itype_pressurized_tank( "pressurized_tank" );

static const json_character_flag json_flag_SNOWWALKING( "SNOWWALKING" );

static const material_id material_iflesh( "iflesh" );

static const mfaction_str_id monfaction_player( "player" );

static const species_id species_FUNGUS( "FUNGUS" );
static const species_id species_ZOMBIE( "ZOMBIE" );

static const ter_str_id ter_t_lava( "t_lava" );
static const ter_str_id ter_t_pit( "t_pit" );
static const ter_str_id ter_t_pit_glass( "t_pit_glass" );
static const ter_str_id ter_t_pit_spiked( "t_pit_spiked" );

bool monster::is_immune_field( const field_type_id &fid ) const
{
    if( fid == fd_fungal_haze ) {
        return has_flag( mon_flag_NO_BREATHE ) || type->in_species( species_FUNGUS );
    }
    if( fid == fd_fungicidal_gas ) {
        return !type->in_species( species_FUNGUS );
    }
    if( fid == fd_insecticidal_gas ) {
        return !made_of( material_iflesh ) || has_flag( mon_flag_INSECTICIDEPROOF );
    }
    if( fid == fd_web ) {
        return has_flag( mon_flag_WEBWALK );
    }
    if( fid == fd_sludge || fid == fd_sap ) {
        return flies();
    }
    const field_type &ft = fid.obj();
    if( ft.has_fume ) {
        return has_flag( mon_flag_NO_BREATHE );
    }
    if( ft.has_acid ) {
        return has_flag( mon_flag_ACIDPROOF ) || flies() || has_effect( effect_absorbed_acidic );
    }
    if( ft.has_fire ) {
        return has_flag( mon_flag_FIREPROOF );
    }
    if( ft.has_elec ) {
        return has_flag( mon_flag_ELECTRIC ) || has_effect( effect_absorbed_electric );
    }
    if( ft.immune_mtypes.count( type->id ) > 0 ) {
        return true;
    }
    if( check_immunity_data( ft.immunity_data ) ) {
        return true;
    }
    // No specific immunity was found, so fall upwards
    return Creature::is_immune_field( fid );
}


static bool z_is_valid( int z )
{
    return z >= -OVERMAP_DEPTH && z <= OVERMAP_HEIGHT;
}

bool monster::will_move_to( map *here, const tripoint_bub_ms &p ) const
{
    const map_movement_query tile( *here, p );
    const field &fields = tile.fields();
    bool has_impassable_fields = false;
    for( const auto &pair : fields ) {
        has_impassable_fields |= pair.second.get_intensity_level().move_cost < 0;
        if( pair.first.obj().block_mtypes.count( type->id ) > 0 ) {
            return false;
        }
    }
    // Keep immunity checks after terrain passability, in the original field
    // order. Most tiles need neither a second scan nor an allocated ID vector.
    const auto immune_to_impassable_fields = [&]() {
        for( const auto &pair : fields ) {
            if( pair.second.get_intensity_level().move_cost < 0 &&
                !is_immune_field( pair.first ) ) {
                return false;
            }
        }
        return true;
    };

    if( tile.has_flag( ter_furn_flag::TFLAG_MON_AVOID_STRICT ) ) {
        return false;
    }

    if( !tile.passable_skip_fields() || tile.has_flag( ter_furn_flag::TFLAG_CLIMBABLE ) ||
        ( has_impassable_fields && !immune_to_impassable_fields() ) ) {
        if( digging() ) {
            if( !tile.has_flag( ter_furn_flag::TFLAG_BURROWABLE ) ) {
                return false;
            }
        } else if( !( can_climb() && tile.has_flag( ter_furn_flag::TFLAG_CLIMBABLE ) ) ) {
            return false;
        }
    }

    if( !tile.has_vehicle_floor() ) {
        if( !can_submerge() && !flies() && tile.has_flag( ter_furn_flag::TFLAG_DEEP_WATER ) ) {
            return false;
        }
    }

    // digging monster can ONLY move underground?
    if( digs() && !tile.has_flag( ter_furn_flag::TFLAG_DIGGABLE ) &&
        !tile.has_flag( ter_furn_flag::TFLAG_BURROWABLE ) ) {
        return false;
    }
    // one dimensional creatures can ONLY move in their home dimension
    if( has_flag( mon_flag_ONE_DIMENSIONAL_X ) && (
            !tile.has_flag( ter_furn_flag::TFLAG_ONE_DIMENSIONAL_X ) ||
            // In the off chance a multidimensional vehicle enters a one dimensional tile
            ( here->veh_at( p ) && !here->veh_at( pos_bub() ) )
        ) ) {
        return false;
    }

    if( has_flag( mon_flag_ONE_DIMENSIONAL_Y ) && (
            !tile.has_flag( ter_furn_flag::TFLAG_ONE_DIMENSIONAL_Y ) ||
            // In the off chance a multidimensional vehicle enters a one dimensional tile
            ( here->veh_at( p ) && !here->veh_at( pos_bub() ) )
        ) ) {
        return false;
    }
    if( has_flag( mon_flag_ONE_DIMENSIONAL_Z ) && (
            !tile.has_flag( ter_furn_flag::TFLAG_ONE_DIMENSIONAL_Z ) ||
            // In the off chance a multidimensional vehicle enters a one dimensional tile
            ( here->veh_at( p ) && !here->veh_at( pos_bub() ) )
        ) ) {
        return false;
    }

    if( has_flag( mon_flag_AQUATIC ) && (
            !( tile.has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) ||
               tile.has_flag( ter_furn_flag::TFLAG_SWIM_UNDER ) ) ||
            // AQUATIC (confined to water) monster avoid vehicles, unless they are already underneath one
            ( here->veh_at( p ) && !here->veh_at( pos_bub() ) )
        ) ) {
        return false;
    }

    ccb::sim::WorldRuntime *const rt = ( here != nullptr && here->world() != nullptr ) ? here->world() :
                                       world();
    cata_assert( rt != nullptr );
    if( has_flag( mon_flag_SUNDEATH ) && ccb::domains::game::is_in_sunlight( *rt, here, p ) ) {
        return false;
    }

    if( get_size() > creature_size::medium &&
        tile.has_terrain_flag( ter_furn_flag::TFLAG_SMALL_PASSAGE ) ) {
        return false; // if a large critter, can't move through tight passages
    }

    return true;
}
bool monster::will_move_to( const tripoint_bub_ms &p ) const
{
    map &here = target_map( *this );
    return monster::will_move_to( &here, p );
}
bool monster::know_danger_at( map *here, const tripoint_bub_ms &p ) const
{
    // Various avoiding behaviors.

    bool avoid_simple = has_flag( mon_flag_PATH_AVOID_DANGER );

    bool avoid_fire = avoid_simple || has_flag( mon_flag_PATH_AVOID_FIRE );
    bool avoid_fall = avoid_simple || has_flag( mon_flag_PATH_AVOID_FALL );
    bool avoid_sharp = avoid_simple || get_pathfinding_settings().avoid_sharp;

    bool avoid_dangerous_fields = get_pathfinding_settings().avoid_dangerous_fields;
    bool avoid_traps = get_pathfinding_settings().avoid_traps;

    // technically this will shortcut in evaluation from fire or fall
    // before hitting simple or complex but this is more explicit
    if( avoid_fire || avoid_fall || avoid_simple ||
        avoid_traps || avoid_dangerous_fields || avoid_sharp ) {
        const ter_id &target = here->ter( p );
        if( !ccb::domains::maps::has_vehicle_floor( *(here),  p ) ) {
            // Don't enter lava if we have any concept of heat being bad
            if( avoid_fire && target == ter_t_lava ) {
                return false;
            }

            if( avoid_fall ) {
                // Don't throw ourselves off cliffs if we have a concept of falling
                if( !ccb::domains::maps::has_floor_or_water( *(here),  p ) && !flies() ) {
                    return false;
                }

                // Don't enter open pits ever unless tiny, can fly or climb well
                if( !( type->size == creature_size::tiny || can_climb() ) &&
                    ( target == ter_t_pit || target == ter_t_pit_spiked || target == ter_t_pit_glass ) ) {
                    return false;
                }
            }

            // Some things are only avoided if we're not attacking
            const ccb::sim::WorldRuntime *const rt = world();
            cata_assert( rt != nullptr && rt->primary_character() != nullptr );
            const Character &player_character = rt->player();
            if( player_character.pos_abs() != get_dest() ||
                attitude( &player_character ) != MATT_ATTACK ) {
                // Sharp terrain is ignored while attacking
                if( avoid_sharp && here->has_flag( ter_furn_flag::TFLAG_SHARP, p ) &&
                    !( type->size == creature_size::tiny || flies() ||
                       get_armor_type( damage_cut, bodypart_id( "torso" ) ) >= 10 ) ) {
                    return false;
                }
            }

            // Don't step on any traps (if we can see)
            const trap &target_trap = here->tr_at( p );
            if( avoid_traps && has_flag( mon_flag_SEES ) &&
                !target_trap.is_benign() && ccb::domains::maps::has_floor_or_water( *(here),  p ) ) {
                return false;
            }
        }

        const field &target_field = here->field_at( p );
        // Higher awareness is needed for identifying these as threats.
        if( avoid_dangerous_fields && is_dangerous_fields( target_field ) ) {
            return false;
        }

        // Without avoid_complex, only fire and electricity are checked for field avoidance.
        if( avoid_fire && target_field.find_field( fd_fire ) && !is_immune_field( fd_fire ) ) {
            return false;
        }
        if( avoid_simple && target_field.find_field( fd_electricity ) &&
            !is_immune_field( fd_electricity ) ) {
            return false;
        }
    }

    return true;
}

bool monster::know_danger_at( const tripoint_bub_ms &p ) const
{
    return monster::know_danger_at( &target_map( *this ), p );
}

bool monster::can_reach_to( const tripoint_bub_ms &p ) const
{
    map &here = target_map( *this );
    const tripoint_bub_ms &current_p = pos_bub();
    if( p.z() > posz() && z_is_valid( posz() ) ) {
        if( here.has_flag( ter_furn_flag::TFLAG_RAMP_UP, p + tripoint_rel_ms::below ) ) {
            return true;
        }
        if( ( !here.has_flag( ter_furn_flag::TFLAG_GOES_UP, current_p ) && ccb::domains::maps::has_floor( here,  p ) ) ||
            ( here.has_flag( ter_furn_flag::TFLAG_DIFFICULT_Z, current_p ) && !can_climb() ) ) {
            // can't go through the roof
            return false;
        }
    } else if( p.z() < posz() && z_is_valid( posz() ) ) {
        const tripoint_bub_ms above = p + tripoint::above;
        if( here.has_flag( ter_furn_flag::TFLAG_RAMP_DOWN, above ) ) {
            return true;
        }
        if( ( !here.has_flag( ter_furn_flag::TFLAG_GOES_DOWN, current_p ) &&
              ( ccb::domains::maps::has_floor( here,  above ) || ( !flies() && !ccb::domains::maps::has_floor_or_water( here,  above ) ) ) ) ||
            ( here.has_flag( ter_furn_flag::TFLAG_DIFFICULT_Z, current_p ) && !can_climb() ) ) {
            // can't go through the floor
            // Check floors for flying monsters movement
            return false;
        }
    }
    return true;
}

bool monster::can_move_to( const tripoint_bub_ms &p ) const
{
    return can_reach_to( p ) && will_move_to( p );
}

float monster::rate_target( Creature &c, float best, bool smart ) const
{
    return rate_target_impl( c, best, smart, false );
}

float monster::rate_target_impl( Creature &c, float best, bool smart, bool already_visible ) const
{
    const map &here = target_map( *this );

    const FastDistanceApproximation d = rl_dist_fast( pos_bub( here ), c.pos_bub( here ) );
    if( d <= 0 ) {
        return FLT_MAX;
    }

    // Check a very common and cheap case first
    if( !smart && d >= best ) {
        return FLT_MAX;
    }

    if( !already_visible && !sees( here, c ) ) {
        return FLT_MAX;
    }

    if( !smart ) {
        return static_cast<int>( d );
    }

    float power = c.power_rating();
    // Their attitude to us and not ours to them, so that bobcats won't get gunned down
    power = observed_monster_target_power( power,
                                           c.uses_hostile_monster_target_power_bonus() &&
                                           c.attitude_to( *this ) == Attitude::HOSTILE );

    if( power > 0 ) {
        return score_visible_monster_target( static_cast<int>( d ), power );
    }

    return FLT_MAX;
}

struct monster_plan {
    explicit monster_plan( const monster &mon );

    // Bots are more intelligent than most living stuff
    bool smart_planning;

    bool fleeing;
    bool docile;

    const bool angers_hostile_weak;
    const bool fears_hostile_weak;
    const bool placate_hostile_weak;
    const int angers_hostile_near;
    const int angers_hostile_seen;

    bool group_morale;
    bool swarms;

    // 8.6f is rating for tank drone 60 tiles away, moose 16 or boomer 33
    float dist;

    int max_sight_range;

    const int angers_mating_season;
    const int angers_cub_threatened;
    const int fears_hostile_near;
    const int fears_hostile_seen;

    Creature *target = nullptr;
};

monster_plan::monster_plan( const monster &mon ) :
    angers_hostile_weak( mon.type->has_anger_trigger( mon_trigger::HOSTILE_WEAK ) ),
    fears_hostile_weak( mon.type->has_fear_trigger( mon_trigger::HOSTILE_WEAK ) ),
    placate_hostile_weak( mon.type->has_placate_trigger( mon_trigger::HOSTILE_WEAK ) ),
    angers_hostile_near( mon.type->has_anger_trigger( mon_trigger::HOSTILE_CLOSE ) ? 5 : 0 ),
    angers_hostile_seen( mon.type->has_anger_trigger( mon_trigger::HOSTILE_SEEN ) ?
                         ccb::sim::random::range( mon.world(), 0, 2 ) : 0 ),
    angers_mating_season( mon.type->has_anger_trigger( mon_trigger::MATING_SEASON ) ? 3 : 0 ),
    angers_cub_threatened( mon.type->has_anger_trigger( mon_trigger::PLAYER_NEAR_BABY ) ? 8 : 0 ),
    fears_hostile_near( mon.type->has_fear_trigger( mon_trigger::HOSTILE_CLOSE ) ? 5 : 0 ),
    fears_hostile_seen( mon.type->has_fear_trigger( mon_trigger::HOSTILE_SEEN ) ?
                        ccb::sim::random::range( mon.world(), 0, 2 ) : 0 )
{
    smart_planning = mon.has_flag( mon_flag_PRIORITIZE_TARGETS );
    max_sight_range = std::max( mon.type->vision_day, mon.type->vision_night );
    dist = !smart_planning ? max_sight_range : 8.6f;
    fleeing = false;
    docile = mon.friendly != 0 && mon.has_effect( effect_docile );
    swarms = mon.has_flag( mon_flag_SWARMS );
    group_morale = mon.has_flag( mon_flag_GROUP_MORALE ) && mon.morale < mon.type->morale;
}

void monster::anger_hostile_seen( const monster_plan &mon_plan )
{
    if( mon_plan.fleeing ) {
        // runng away, too busy to be angry
        return;
    }

    // Decide that the player is too annoying, less likely than the other triggers
    const monster_planning_reaction reaction = react_to_hostile_sighting( { anger, morale },
            mon_plan.angers_hostile_seen, mon_plan.fleeing );
    if( reaction.draw_aggro &&
        ccb::sim::random::ratio( world(),  reaction.values.anger, reaction.denominator ) ) {
        if( mon_plan.target->world() != nullptr &&
            mon_plan.target == mon_plan.target->world()->primary_avatar() ) {
            add_msg_debug( debugmode::DF_MONSTER, "%s's character aggro triggered by seeing you", name() );
        } else {
            add_msg_debug( debugmode::DF_MONSTER, "%s's character aggro triggered by seeing %s", name(),
                           mon_plan.target->get_name() );
        }
        aggro_character = true;
    }
}

void monster::anger_mating_season( const monster_plan &mon_plan )
{
    if( mon_plan.angers_mating_season > 0 && anger <= 30 ) {
        if( mating_angry() ) {
            const monster_planning_reaction reaction = react_to_mating_season( { anger, morale },
                    mon_plan.angers_mating_season, true );
            anger = reaction.values.anger;
            if( reaction.draw_aggro && ccb::sim::random::ratio( world(),  anger, reaction.denominator ) ) {
                add_msg_debug( debugmode::DF_MONSTER, "%s's character aggro triggered by season", name() );
                aggro_character = true;
            }
        }
    }
}

void monster::anger_cub_threatened( monster_plan &mon_plan )
{
    if( mon_plan.angers_cub_threatened < 0 ) {
        // return early, not angered by cubs being threatened
        return;
    }

    // This monster protects no cubs of its own, so the per-tmp `is_baby` check
    // below (which depends only on THIS monster's baby_type, not on tmp) can
    // never be true: the loop body would touch nothing. Skip the whole O(M)
    // scan over all_monsters() — a no-op for the vast majority of monsters
    // (e.g. zombies), which turns a per-monster O(M) into O(M^2) in hordes.
    // Behaviour is bit-for-bit identical: no anger/morale/aggro writes, no
    // rate_target calls, no RNG consumed.
    if( type->baby_type.baby_monster.is_null() &&
        type->baby_type.baby_monster_group.is_null() ) {
        return;
    }

    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    for( monster &tmp : rt->creatures()->all_monsters() ) {
        bool is_baby = false;
        if( !type->baby_type.baby_monster.is_null() ) {
            is_baby = type->baby_type.baby_monster == tmp.type->id;
        }
        if( !type->baby_type.baby_monster_group.is_null() ) {
            is_baby = MonsterGroupManager::IsMonsterInGroup( type->baby_type.baby_monster_group, tmp.type->id );
        }
        if( is_baby ) {
            // baby nearby; is the player too close?
            mon_plan.dist = tmp.rate_target( *mon_plan.target, mon_plan.dist, mon_plan.smart_planning );
            if( mon_plan.dist <= 3 ) {
                //proximity to baby; monster gets furious and less likely to flee
                const monster_planning_values reaction = react_to_threatened_cub( { anger, morale },
                        mon_plan.angers_cub_threatened );
                anger = reaction.anger;
                morale = reaction.morale;
                add_msg_debug( debugmode::DF_MONSTER, "%s's character aggro triggered by threatening %s", name(),
                               tmp.name() );
                aggro_character = true;
            }
        }
    }
}

bool monster::mating_angry() const
{
    bool mating_angry = false;
    season_type season = season_of_year( calendar::now( world() ) );
    for( const std::string &elem : type->baby_flags ) {
        if( ( season == SUMMER && elem == "SUMMER" ) ||
            ( season == WINTER && elem == "WINTER" ) ||
            ( season == SPRING && elem == "SPRING" ) ||
            ( season == AUTUMN && elem == "AUTUMN" ) ) {
            mating_angry = true;
            break;
        }
    }
    return mating_angry;
}

static void plan_monster_npc_targets( monster &mon, const std::bitset<OVERMAP_LAYERS> &seen_levels,
                                      monster_plan &mon_plan, int &valid_targets )
{
    const ccb::sim::WorldRuntime *const rt = mon.world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    for( npc &who : rt->creatures()->all_npcs() ) {
        const mf_attitude faction_att = mon.faction.obj().attitude( who.get_monster_faction() );
        if( faction_att == MFA_NEUTRAL || faction_att == MFA_FRIENDLY ||
            !seen_levels.test( who.posz() + OVERMAP_DEPTH ) ) {
            continue;
        }
        const float rating = mon.rate_target( who, mon_plan.dist, mon_plan.smart_planning );
        const bool fleeing_from = mon.is_fleeing( who );
        monster_target_selection selection( { mon_plan.dist, valid_targets, mon_plan.fleeing },
                                            monster_target_kind::npc, rating, fleeing_from, faction_att == MFA_HATE );
        while( selection.request() != monster_target_request::none ) {
            bool accepted = false;
            switch( selection.request() ) {
                case monster_target_request::tie_attack:
                case monster_target_request::replacement_attack:
                    accepted = mon.attitude( &who ) == MATT_ATTACK;
                    break;
                case monster_target_request::tie_follow:
                    accepted = mon.attitude( &who ) == MATT_FOLLOW;
                    break;
                case monster_target_request::tie_draw:
                    accepted = ccb::sim::random::chance( who.world(),  selection.tie_chance() );
                    break;
                case monster_target_request::none:
                    break;
            }
            selection.answer( accepted );
        }
        const monster_target_choice choice = selection.result();
        if( choice.selected ) {
            mon_plan.target = &who;
        }
        mon_plan.dist = choice.state.best;
        valid_targets = choice.state.valid_targets;
        mon_plan.fleeing = choice.state.fleeing;
        if( rating <= 5 ) {
            const monster_planning_reaction near_reaction = react_to_near_hostile( { mon.anger, mon.morale },
                    mon_plan.angers_hostile_near, mon_plan.fears_hostile_near );
            mon.anger = near_reaction.values.anger;
            if( near_reaction.draw_aggro &&
                ccb::sim::random::ratio( who.world(),  mon.anger, near_reaction.denominator ) ) {
                add_msg_debug( debugmode::DF_MONSTER, "%s's character aggro triggered by proximity to %s",
                               mon.name(), who.identity().name );
                mon.aggro_character = true;
            }
            mon.morale = near_reaction.values.morale;
            mon.anger_mating_season( mon_plan );
        }
        const monster_planning_values seen_reaction = react_to_seen_hostile( { mon.anger, mon.morale },
                mon_plan.angers_hostile_seen, mon_plan.fears_hostile_seen, mon_plan.fleeing,
                valid_targets != 0 );
        mon.anger = seen_reaction.anger;
        if( !mon_plan.fleeing && valid_targets != 0 ) {
            mon.morale = seen_reaction.morale;
            mon.anger_hostile_seen( mon_plan );
        }
    }
}

static void plan_monster_reachable_and_swarm( monster &mon, map &here,
        const std::bitset<OVERMAP_LAYERS> &seen_levels, monster_plan &mon_plan,
        int &valid_targets, int &turns_since_target )
{
    constexpr int max_turns_for_rate_limiting = 1800;
    constexpr double max_turns_to_skip = 600.0;
    const float rate_limiting_factor =
        1.0 - logarithmic_range( 0, max_turns_for_rate_limiting, turns_since_target );
    const int turns_to_skip = max_turns_to_skip * rate_limiting_factor;
    const ccb::sim::WorldRuntime *const rt = mon.world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    creature_tracker &tracker = *rt->creatures();
    if( mon.friendly == 0 && ( turns_to_skip == 0 || turns_since_target % turns_to_skip == 0 ) ) {
        tracker.for_each_reachable( mon, [&mon]( const mfaction_id & other ) {
            const mf_attitude faction_att = mon.faction->attitude( other );
            return !( faction_att == MFA_NEUTRAL || faction_att == MFA_FRIENDLY );
        },
        [&mon, &seen_levels, &mon_plan, &valid_targets]( Creature * other ) {
            if( !seen_levels.test( other->posz() + OVERMAP_DEPTH ) ) {
                return;
            }
            if( other->script_actor_kind() != "monster" ) {
                return;
            }
            const float rating = mon.rate_target( *other, mon_plan.dist, mon_plan.smart_planning );
            monster_target_selection selection( { mon_plan.dist, valid_targets, mon_plan.fleeing },
                                                monster_target_kind::reachable_monster, rating );
            if( selection.request() == monster_target_request::tie_draw ) {
                selection.answer( ccb::sim::random::chance( mon.world(),  selection.tie_chance() ) );
            }
            const monster_target_choice choice = selection.result();
            if( choice.selected ) {
                mon_plan.target = other;
            }
            mon_plan.dist = choice.state.best;
            valid_targets = choice.state.valid_targets;
            if( rating <= 5 ) {
                const monster_planning_reaction near_reaction = react_to_near_hostile( { mon.anger, mon.morale },
                        mon_plan.angers_hostile_near, mon_plan.fears_hostile_near );
                mon.anger = near_reaction.values.anger;
                mon.morale = near_reaction.values.morale;
            }
            const monster_planning_values seen_reaction = react_to_seen_hostile( { mon.anger, mon.morale },
                    mon_plan.angers_hostile_seen, mon_plan.fears_hostile_seen, mon_plan.fleeing,
                    valid_targets != 0 );
            mon.anger = seen_reaction.anger;
            if( !mon_plan.fleeing && valid_targets != 0 ) {
                mon.morale = seen_reaction.morale;
            }
        } );
    }

    if( !mon_plan.target ) {
        const std::set<tripoint_bub_ms> target_vehicles =
            ccb::domains::maps::get_moving_vehicle_targets( here, mon, MAX_VIEW_DISTANCE );
        if( !target_vehicles.empty() && !mon.get_pathfinding_settings().avoid_dangerous_fields ) {
            const tripoint_bub_ms target_pt = random_entry( here.world(),  target_vehicles );
            const optional_vpart_position vp = here.veh_at( target_pt );
            Character *driver = vp ? vp->vehicle().get_driver( here ) : nullptr;
            if( driver ) {
                mon_plan.target = driver;
                mon_plan.dist = mon.rate_target( *driver, mon_plan.dist, mon_plan.smart_planning );
            }
        }
    }

    turns_since_target = mon_plan.target == nullptr
                         ? std::min( turns_since_target + 1, max_turns_for_rate_limiting )
                         : 0;

    const mfaction_id actual_faction = mon.friendly == 0 ? mon.faction : monfaction_player;
    mon_plan.swarms = mon_plan.swarms && mon_plan.target == nullptr;
    if( mon_plan.group_morale || mon_plan.swarms ) {
        tracker.for_each_reachable( mon, [actual_faction]( const mfaction_id & other ) {
            return actual_faction == other;
        },
        [&mon, &seen_levels, &mon_plan]( Creature * other ) {
            if( !seen_levels.test( other->posz() + OVERMAP_DEPTH ) ) {
                return;
            }
            if( other->script_actor_kind() != "monster" ) {
                return;
            }
            const float rating = mon.rate_target( *other, mon_plan.dist, mon_plan.smart_planning );
            mon.morale = morale_after_group_observation( mon.morale, rating, mon_plan.group_morale );
            const monster_swarm_action swarm_action = choose_monster_swarm_action( rating,
                    mon_plan.dist, mon.wandf, mon_plan.swarms );
            if( mon_plan.swarms ) {
                if( swarm_action == monster_swarm_action::disperse ) {
                    mon.wander_pos = mon.pos_abs();
                    while( mon.wander_pos == mon.pos_abs() ) {
                        mon.wander_pos += point( ccb::sim::random::range( mon.world(),  -3, 3 ),
                                                 ccb::sim::random::range( mon.world(),  -3, 3 ) );
                    }
                    mon.wandf = 2;
                    mon_plan.target = nullptr;
                } else if( swarm_action == monster_swarm_action::follow_ally ) {
                    mon_plan.target = other;
                    mon_plan.dist = rating;
                }
            }
        } );
    }
}

static void commit_monster_plan_goal( monster &mon, map &here, Character &player_character,
                                      const monster_plan &mon_plan,
                                      const std::vector<tripoint_abs_ms> &patrol_route,
                                      int &next_patrol_point )
{
    const auto follow_goal = [&]( Creature & target ) {
        monster_destination_plan goal( mon, target, here );
        return goal.commit( propose_monster_destination( goal.view() ), here );
    };
    const auto point_goal = [&]( const tripoint_abs_ms & destination, monster_point_goal kind ) {
        monster_destination_plan goal( mon, here, destination, kind );
        return goal.commit( propose_monster_destination( goal.view() ), here );
    };

    if( mon.has_effect( effect_dragging ) ) {
        if( mon.type->has_special_attack( "OPERATE" ) ) {
            bool found_path_to_couch = false;
            tripoint_bub_ms tmp( mon.pos_bub() + point( 12, 12 ) );
            tripoint_bub_ms couch_loc;
            for( const tripoint_bub_ms &couch_pos :
                 ccb::domains::maps::find_furnitures_with_flag_in_radius(
                     here, mon.pos_bub(), 10, ter_furn_flag::TFLAG_AUTODOC_COUCH ) ) {
                if( here.clear_path( mon.pos_bub(), couch_pos, 10, 0, 100 ) &&
                    rl_dist( mon.pos_bub(), couch_pos ) < rl_dist( mon.pos_bub(), tmp ) ) {
                    tmp = couch_pos;
                    found_path_to_couch = true;
                    couch_loc = couch_pos;
                }
            }
            if( !found_path_to_couch ) {
                mon.anger = 0;
                mon.remove_effect( effect_dragging );
            } else {
                point_goal( here.get_abs( couch_loc ), monster_point_goal::furniture );
            }
        }
    } else if( mon_plan.target != nullptr ) {
        const Creature::Attitude att_to_target = mon.attitude_to( *mon_plan.target );
        monster_destination_plan destination_plan( mon, *mon_plan.target, here,
                att_to_target == Creature::Attitude::HOSTILE, mon_plan.fleeing );
        const auto destination = propose_monster_destination( destination_plan.view() );
        if( !destination_plan.commit( destination, here ) ) {
            return;
        }
        if( ( mon_plan.angers_hostile_weak || mon_plan.fears_hostile_weak ||
              mon_plan.placate_hostile_weak ) &&
            att_to_target != Creature::Attitude::FRIENDLY ) {
            const int hp_per = mon_plan.target->hp_percentage();
            const monster_planning_reaction reaction = react_to_weak_target( { mon.anger, mon.morale },
                    hp_per, mon_plan.angers_hostile_weak, mon_plan.fears_hostile_weak,
                    mon_plan.placate_hostile_weak );
            mon.anger = reaction.values.anger;
            mon.morale = reaction.values.morale;
            if( reaction.draw_aggro &&
                ccb::sim::random::ratio( player_character.world(),  mon.anger, reaction.denominator ) ) {
                add_msg_debug( debugmode::DF_MONSTER, "%s's character aggro triggered by %s's weakness",
                               mon.name(), mon_plan.target->disp_name() );
                mon.aggro_character = true;
            }
        }
    } else if( !patrol_route.empty() ) {
        tripoint_abs_ms next_stop = patrol_route.at( next_patrol_point );
        if( patrol_route.size() > 1 && rl_dist( next_stop, mon.pos_abs() ) < 2 ) {
            next_patrol_point = choose_monster_patrol_index( next_patrol_point, patrol_route.size(), true );
            next_stop = patrol_route.at( next_patrol_point );
        }
        point_goal( next_stop, monster_point_goal::patrol );
    } else if( mon.friendly != 0 && mon.has_effect( effect_led_by_leash ) &&
               mon.pos_abs().z() == mon.get_dest().z() ) {
        if( !follow_goal( player_character ) ) {
            return;
        }
        if( mon.friendly > 0 && ccb::sim::random::chance( player_character.world(),  3 ) ) {
            mon.friendly--;
        }
    } else if( mon.friendly > 0 && ccb::sim::random::chance( player_character.world(),  3 ) ) {
        mon.friendly--;
    } else if( mon.is_pet_follow() && mon.sees( here, player_character ) &&
               ( mon.pos_abs().z() == player_character.pos_abs().z() ||
                 mon.pos_abs().z() == mon.get_dest().z() ) ) {
        follow_goal( player_character );
    }
}

void monster::plan()
{
    CATA_PROFILE_SCOPE();
    monster_plan mon_plan( *this );

    map &here = target_map( *this );
    const std::bitset<OVERMAP_LAYERS> seen_levels =
        ccb::domains::maps::get_inter_level_visibility( here, posz() );
    const monster_attitude mood = attitude();
    ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr && rt->creatures() != nullptr );
    Character &player_character = rt->player();
    if( has_flag( mon_flag_LOCKS_ON ) &&
        sees( here, player_character.pos_bub( here ), true ) ) {
        add_effect( effect_monster_locked_on, 2_minutes );
    }

    if( friendly == 0 && seen_levels.test( player_character.posz() + OVERMAP_DEPTH ) &&
        sees( here, player_character ) ) {
        mon_plan.dist = rate_target_impl( player_character, mon_plan.dist, mon_plan.smart_planning, true );
        mon_plan.fleeing = mon_plan.fleeing || is_fleeing( player_character );
        mon_plan.target = &player_character;
        anger = react_to_seen_hostile( { anger, morale }, mon_plan.angers_hostile_seen, 0,
                                       mon_plan.fleeing, true ).anger;
        anger_hostile_seen( mon_plan );
        if( mon_plan.dist <= 5 ) {
            const monster_planning_reaction near_reaction = react_to_near_hostile( { anger, morale },
                    mon_plan.angers_hostile_near, mon_plan.fears_hostile_near );
            anger = near_reaction.values.anger;
            if( near_reaction.draw_aggro &&
                ccb::sim::random::ratio( player_character.world(),  anger, near_reaction.denominator ) ) {
                add_msg_debug( debugmode::DF_MONSTER, "%s's character aggro triggered by proximity", name() );
                aggro_character = true;
            }
            morale = near_reaction.values.morale;
            anger_mating_season( mon_plan );
        }
        anger_cub_threatened( mon_plan );
    } else if( friendly != 0 && !mon_plan.docile ) {
        const auto consider = [&]( monster & tmp ) {
            if( tmp.friendly == 0 && tmp.attitude_to( *this ) == Attitude::HOSTILE &&
                seen_levels.test( tmp.posz() + OVERMAP_DEPTH ) ) {
                const float rating = rate_target( tmp, mon_plan.dist, mon_plan.smart_planning );
                const monster_target_choice choice = monster_target_selection(
                    { mon_plan.dist, 0, mon_plan.fleeing },
                    monster_target_kind::friendly_monster, rating ).result();
                if( choice.selected ) {
                    mon_plan.target = &tmp;
                }
                mon_plan.dist = choice.state.best;
            }
        };
        std::vector<shared_ptr_fast<monster>> candidates;
        if( rt->creatures()->nearby_monster_targets(
                here.get_abs( ccb::domains::maps::observer_position( here, *this ) ), candidates ) ) {
            for( const auto &candidate : candidates ) {
                if( !candidate->is_dead() ) {
                    consider( *candidate );
                }
            }
        } else {
            for( monster &tmp : rt->creatures()->all_monsters() ) {
                consider( tmp );
            }
        }
    }

    if( mon_plan.docile ) {
        if( friendly != 0 && mon_plan.target != nullptr ) {
            monster_destination_plan goal_plan( *this, *mon_plan.target, here );
            goal_plan.commit( propose_monster_destination( goal_plan.view() ), here );
        }
        return;
    }

    int valid_targets = ( mon_plan.target == nullptr ) ? 0 : 1;
    plan_monster_npc_targets( *this, seen_levels, mon_plan, valid_targets );
    mon_plan.fleeing = mon_plan.fleeing || ( mood == MATT_FLEE );
    plan_monster_reachable_and_swarm( *this, here, seen_levels, mon_plan, valid_targets,
                                      turns_since_target );

    if( type->has_special_attack( "OPERATE" ) && has_effect( effect_operating ) ) {
        friendly = 100;
        for( Creature *critter : ccb::domains::maps::get_creatures_in_radius( here, pos_bub(), 6 ) ) {
            anger = critter->in_species( species_ZOMBIE ) ? 100 : 0;
        }
    }

    commit_monster_plan_goal( *this, here, player_character, mon_plan, patrol_route, next_patrol_point );
}

/**
 * Returns true if the given square presents a possibility of drowning for the monster: it's deep water, it's liquid,
 * the monster can drown, and there is no boardable vehicle part present.
 */
bool monster::is_aquatic_danger( const tripoint_bub_ms &at_pos ) const
{
    map &here = target_map( *this );
    return here.has_flag_ter( ter_furn_flag::TFLAG_DEEP_WATER, at_pos ) &&
           here.has_flag( ter_furn_flag::TFLAG_LIQUID, at_pos ) &&
           can_drown() && !here.veh_at( at_pos ).part_with_feature( "BOARDABLE", false );
}

bool monster::die_if_drowning( const tripoint_bub_ms &at_pos, const int chance )
{
    map &here = target_map( *this );

    if( is_aquatic_danger( at_pos ) && ccb::sim::random::chance( here.world(),  chance ) ) {
        add_msg_if_player_sees( here.world(), at_pos, _( "The %s drowns!" ), name() );
        die( &here, nullptr );
        return true;
    }
    return false;
}

// General movement.
// Currently, priority goes:
// 1) Special Attack
// 2) Sight-based tracking
// 3) Scent-based tracking
// 4) Sound-based tracking
static bool resolve_monster_move_destination( monster &mon, map &here,
        creature_tracker &creatures, std::vector<tripoint_bub_ms> &path,
        const std::function<bool()> &can_pf,
        const std::function<void()> &reset_pf_cd, const std::function<void()> &inc_pf_cd,
        tripoint_bub_ms &destination, bool &pathed )
{
    bool moved = false;
    bool try_to_move = false;
    for( const tripoint_bub_ms &dest : here.points_in_radius( mon.pos_bub(), 1, 1 ) ) {
        if( dest != mon.pos_bub() && mon.can_move_to( dest ) &&
            creatures.creature_at( dest, true ) == nullptr ) {
            try_to_move = true;
            break;
        }
    }

    tripoint_bub_ms local_dest = here.get_bub( mon.get_dest() );
    if( try_to_move ) {
        bool move_without_target = false;
        if( mon.is_wandering() && mon.has_intelligence() && mon.can_see() ) {
            if( mon.has_flag( mon_flag_SMELLS ) ) {
                mon.unset_dest();
                const tripoint_bub_ms tmp = tripoint_bub_ms( mon.scent_move() );
                if( tmp.x() != -1 ) {
                    local_dest = tmp;
                    move_without_target = true;
                }
            }
            if( !move_without_target && mon.wandf > 0 && mon.friendly == 0 ) {
                mon.unset_dest();
                if( mon.wander_pos != mon.pos_abs() ) {
                    local_dest = here.get_bub( mon.wander_pos );
                    move_without_target = true;
                }
            }
        }
        if( !mon.is_wandering() || move_without_target ) {
            while( !path.empty() && path.front() == mon.pos_bub() ) {
                path.erase( path.begin() );
            }
            const pathfinding_settings &pf_settings = mon.get_pathfinding_settings();
            if( pf_settings.max_dist >= rl_dist( mon.pos_abs(), mon.get_dest() ) &&
                ( path.empty() || rl_dist( mon.pos_bub(), path.front() ) >= 2 || path.back() != local_dest ) ) {
                if( can_pf() ) {
                    path = ccb::domains::maps::route( here, mon, pathfinding_target::point( local_dest ) );
                    if( path.empty() ) {
                        inc_pf_cd();
                    }
                } else {
                    path = ccb::domains::maps::straight_route( here, mon.pos_bub(), local_dest );
                    if( !path.empty() && std::any_of( path.begin(), path.end(), mon.get_path_avoid() ) ) {
                        path.clear();
                    }
                }
                if( !path.empty() ) {
                    reset_pf_cd();
                }
            }
            if( !path.empty() && path.back() == local_dest ) {
                destination = path.front();
                moved = true;
                pathed = true;
            } else {
                destination = local_dest;
                moved = true;
            }
        }
    }
    if( !moved && mon.has_flag( mon_flag_SMELLS ) ) {
        mon.unset_dest();
        const tripoint_bub_ms tmp = tripoint_bub_ms( mon.scent_move() );
        if( tmp.x() != -1 ) {
            destination = tmp;
            moved = true;
        }
    }
    if( mon.wandf > 0 && !moved && mon.friendly == 0 ) {
        mon.unset_dest();
        if( mon.wander_pos != mon.pos_abs() ) {
            destination = here.get_bub( mon.wander_pos );
            moved = true;
        }
    }
    return moved;
}

static bool can_monster_z_step( const monster &mon, const map &here,
                                const tripoint_bub_ms &candidate, const bool via_ramp )
{
    bool can_z_move = ccb::domains::maps::valid_move( here, mon.pos_bub(), candidate, false, true,
                      via_ramp );
    if( candidate.z() > mon.pos_abs().z() && !( via_ramp || mon.flies() ) &&
        !( here.has_flag( ter_furn_flag::TFLAG_GOES_UP, mon.pos_bub() ) &&
           !here.has_flag( ter_furn_flag::TFLAG_DIFFICULT_Z, mon.pos_bub() ) ) ) {
        if( !mon.can_climb() || !ccb::domains::maps::has_floor_or_support( here, candidate ) ) {
            if( !here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, mon.pos_bub() ) ||
                !here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, candidate ) ) {
                can_z_move = false;
            }
        }
    }
    if( !can_z_move &&
        mon.pos_bub().x() / ( SEEX * 2 ) == candidate.x() / ( SEEX * 2 ) &&
        mon.pos_bub().y() / ( SEEY * 2 ) == candidate.y() / ( SEEY * 2 ) ) {
        const tripoint_bub_ms upper = candidate.z() > mon.pos_abs().z() ? candidate : mon.pos_bub();
        const tripoint_bub_ms lower = candidate.z() > mon.pos_abs().z() ? mon.pos_bub() : candidate;
        if( here.has_flag( ter_furn_flag::TFLAG_GOES_DOWN, upper ) &&
            here.has_flag( ter_furn_flag::TFLAG_GOES_UP, lower ) ) {
            can_z_move = true;
        }
    }
    return can_z_move;
}

static monster_step_selection select_monster_move_step( monster &mon, map &here,
        creature_tracker &creatures, const tripoint_bub_ms &destination,
        const bool pathed, const bool can_open_doors )
{
    monster_step_selection selection;
    const bool staggers = mon.has_flag( mon_flag_STUMBLES );
    const bool can_bash = !mon.type->bash_skill.empty();
    const auto consider = [&]( const monster_step_candidate & candidate ) {
        const monster_step_proposal proposal =
            propose_monster_step( selection, candidate, staggers, pathed );
        const bool selected = proposal.select_without_draw ||
                              ( proposal.needs_draw &&
                                ccb::sim::random::ratio( here.world(),  proposal.numerator, proposal.next.switch_chance ) );
        selection = resolve_monster_step( proposal, selected );
        return selected && proposal.stop_if_selected;
    };

    const float distance_to_target = trig_dist( mon.pos_bub(), destination );
    const tripoint_bub_ms loc = mon.pos_bub();
    std::vector<tripoint_bub_ms> options = squares_closer_to( loc, destination );
    if( destination.z() < loc.z() ) {
        options.insert( options.begin(), tripoint_bub_ms( loc.x(), loc.y(), loc.z() - 1 ) );
    }
    for( tripoint_bub_ms &candidate : options ) {
        if( !here.inbounds( candidate ) ) {
            continue;
        }
        bool via_ramp = false;
        int ramp_pos = 0;
        if( here.has_flag( ter_furn_flag::TFLAG_RAMP_UP, candidate ) ) {
            via_ramp = true;
            ramp_pos -= 1;
            candidate += tripoint_rel_ms::above;
        } else if( here.has_flag( ter_furn_flag::TFLAG_RAMP_DOWN, candidate ) ) {
            via_ramp = true;
            ramp_pos += 1;
            candidate += tripoint_rel_ms::below;
        }
        const tripoint_abs_ms candidate_abs = here.get_abs( candidate );
        const bool is_z_move = candidate.z() != mon.pos_abs().z();
        if( is_z_move && !can_monster_z_step( mon, here, candidate, via_ramp ) ) {
            continue;
        }

        bool bad_choice = false;
        const Creature *target = creatures.creature_at( candidate, mon.is_hallucination() );
        if( target != nullptr ) {
            if( mon.is_hallucination() != target->is_hallucination() &&
                !( ( target->world() != nullptr && target->world()->controls() != nullptr ) ?
                   target->world()->controls()->controlled( *target ) :
                   ( target->world() != nullptr && target == target->world()->primary_avatar() ) ) ) {
                continue;
            }
            const Creature::Attitude att = mon.attitude_to( *target );
            if( att == Creature::Attitude::HOSTILE &&
                ( !is_z_move || here.on_matching_stairs( mon.pos_bub(), candidate ) ) ) {
                consider( { candidate_abs, monster_step_kind::attack } );
                break;
            }
            if( att == Creature::Attitude::FRIENDLY &&
                ( target->has_multi_part_anatomy() ||
                  target->has_flag( mon_flag_QUEEN ) ) ) {
                continue;
            }
            if( !mon.has_flag( mon_flag_ATTACKMON ) && !mon.has_flag( mon_flag_PUSH_MON ) ) {
                continue;
            }
            bad_choice = true;
        }

        if( can_open_doors &&
            ccb::domains::movement::default_movement_system().probe_monster_door(
                mon, here, candidate ) != ccb::domains::movement::monster_door_probe::none ) {
            consider( { candidate_abs, monster_step_kind::door } );
            continue;
        }
        mon.shove_vehicle( destination, tripoint_bub_ms( candidate ) );
        if( !pathed && !mon.can_move_to( candidate ) ) {
            if( !can_bash || mon.has_flag( json_flag_CANNOT_ATTACK ) ) {
                continue;
            }
            if( !mon.provocative_sound && mon.is_wandering() &&
                destination == here.get_bub( mon.wander_pos ) ) {
                continue;
            }
            const int estimate = ccb::domains::maps::bash_rating( here, mon.bash_estimate(), candidate );
            if( estimate <= 0 ) {
                continue;
            }
            if( estimate < 5 ) {
                bad_choice = true;
            }
        }
        const float progress = distance_to_target -
                               trig_dist( tripoint_bub_ms( candidate.xy(), candidate.z() + ramp_pos ),
                                          destination );
        if( consider( { candidate_abs, monster_step_kind::weighted, progress, bad_choice } ) ) {
            break;
        }
    }
    return selection;
}

static void run_monster_turn_specials(
    monster &mon, std::map<std::string, mon_special_attack, std::less<>> &special_attacks,
    const bool pacified )
{
    behavior::monster_oracle_t oracle( &mon );
    behavior::tree goals;
    goals.add( mon.type->get_goals() );
    const std::string action = goals.tick( &oracle );
    const auto attack = mon.type->special_attacks.find( action );
    if( attack != mon.type->special_attacks.end() && attack->second->call( mon ) &&
        special_attacks.count( action ) != 0 ) {
        mon.reset_special( action );
    }

    if( mon.has_flag( json_flag_CANNOT_ATTACK ) ) {
        return;
    }
    for( const auto &sp_type : mon.type->special_attacks ) {
        const auto local_iter = special_attacks.find( sp_type.first );
        if( local_iter == special_attacks.end() || !local_iter->second.enabled ) {
            continue;
        }
        if( local_iter->second.cooldown == 0 && !pacified && !mon.is_hallucination() &&
            sp_type.second->call( mon ) && special_attacks.count( sp_type.first ) != 0 ) {
            mon.reset_special( sp_type.first );
        }
    }
}

static void populate_monster_idle_attitude_snapshot(
    const monster &mon, const map &here, const Character &player_character,
    const std::vector<tripoint_abs_ms> &patrol_route,
    ccb::sim::creatures::MonsterPerceptionSnapshot &snap )
{
    monster_attitude current_attitude = mon.attitude( nullptr );
    if( !mon.is_wandering() ) {
        if( mon.get_dest() == player_character.pos_abs() ) {
            current_attitude = mon.attitude( &player_character );
        } else {
            const ccb::sim::WorldRuntime *const rt = mon.world();
            cata_assert( rt != nullptr && rt->creatures() != nullptr );
            for( const npc &guy : rt->creatures()->all_npcs() ) {
                if( mon.get_dest() == guy.pos_abs() ) {
                    current_attitude = mon.attitude( &guy );
                }
            }
        }
    }
    if( mon.is_pet_follow() || ( mon.friendly != 0 && mon.has_effect( effect_led_by_leash ) ) ) {
        const int dist = rl_dist( mon.pos_abs(), mon.get_dest() );
        snap.pet_or_leashed_close_to_player =
            ( dist <= 1 || ( dist <= 2 && !mon.has_effect( effect_led_by_leash ) &&
                             mon.sees( here, player_character ) ) ) &&
            mon.get_dest() == player_character.pos_abs() &&
            mon.pos_abs().z() == player_character.pos_abs().z();
    } else {
        snap.idle_attitude_or_within_tracking =
            ( current_attitude == MATT_IGNORE && patrol_route.empty() ) ||
            ( ( current_attitude == MATT_FOLLOW ||
                ( mon.has_flag( mon_flag_KEEP_DISTANCE ) && current_attitude != MATT_FLEE ) ) &&
              rl_dist( mon.pos_abs(), mon.get_dest() ) <= mon.type->tracking_distance );
    }
}

static void update_monster_move_facing( monster &mon, const tripoint_bub_ms &destination )
{
    const point_rel_ms new_d( destination.xy() - mon.pos_bub().xy() );
    if( !ccb::sim::session::is_tileset_isometric() ) {
        if( new_d.x() < 0 ) {
            mon.facing = FacingDirection::LEFT;
        } else if( new_d.x() > 0 ) {
            mon.facing = FacingDirection::RIGHT;
        }
        return;
    }
    if( new_d.y() <= 0 && new_d.x() <= 0 ) {
        mon.facing = FacingDirection::LEFT;
    }
    if( new_d.x() >= 0 && new_d.y() >= 0 ) {
        mon.facing = FacingDirection::RIGHT;
    }
}

void monster::move()
{
    map &here = target_map( *this );
    add_msg_debug( debugmode::DF_MONMOVE, "Monster %s starting monmove::move, remaining moves %d",
                   name(), moves );
    if( wandf > 0 ) {
        wandf--;
    }
    if( is_hallucination() && ccb::sim::random::chance( here.world(),  25 ) ) {
        die( &here, nullptr );
        return;
    }
    ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr && rt->creatures() != nullptr );
    Character &player_character = rt->player();
    const tripoint_abs_ms drag_to = pos_abs();
    const bool pacified = has_effect( effect_pacified );

    run_monster_turn_specials( *this, special_attacks, pacified );

    Character *dragged_foe = find_dragged_foe();
    nursebot_operate( dragged_foe );
    gravity_check();
    if( is_dead() || die_if_drowning( pos_bub(), 10 ) || moves < 0 ) {
        return;
    }

    ccb::sim::creatures::MonsterPerceptionSnapshot snap;
    snap.monster_uid = static_cast<std::uint64_t>( std::max<int64_t>( 0, uid().get_value() ) );
    snap.self_pos = { pos_abs().x(), pos_abs().y(), pos_abs().z() };
    snap.moves = moves;
    snap.dead = is_dead();
    snap.move_effects_ok = move_effects( false );
    snap.immobile_or_cannot_move = has_flag( mon_flag_IMMOBILE ) ||
                                   has_flag( mon_flag_RIDEABLE_MECH ) ||
                                   has_flag( json_flag_CANNOT_MOVE );
    snap.immobilized_effect = has_effect( effect_immobilization );
    snap.stunned = has_effect( effect_stunned ) || has_effect( effect_psi_stunned );

    auto gate = ccb::sim::creatures::plan_monster_turn_gate( snap );
    if( gate.directive == ccb::sim::creatures::MonsterPlanDirective::wait_zero_moves ) {
        moves = 0;
        return;
    }
    if( gate.directive == ccb::sim::creatures::MonsterPlanDirective::stumble_involuntary ) {
        stumble_involuntary();
        moves = 0;
        return;
    }

    if( friendly > 0 ) {
        --friendly;
    }
    const optional_vpart_position ovp = here.veh_at( pos_bub() );
    if( has_effect( effect_harnessed ) ) {
        if( !ovp.part_with_feature( "ANIMAL_CTRL", true ) ) {
            remove_effect( effect_harnessed );
        } else {
            snap.harnessed_in_vehicle = true;
        }
    }
    const std::optional<vpart_reference> vp_boardable = ovp.part_with_feature( "BOARDABLE", true );
    if( vp_boardable && friendly != 0 ) {
        const vehicle &veh = vp_boardable->vehicle();
        if( veh.is_moving() && veh.get_monster( here, vp_boardable->part_index() ) ) {
            snap.friendly_in_moving_vehicle = true;
        }
    }
    if( snap.harnessed_in_vehicle || snap.friendly_in_moving_vehicle ) {
        gate = ccb::sim::creatures::plan_monster_turn_gate( snap );
        if( gate.directive == ccb::sim::creatures::MonsterPlanDirective::wait_zero_moves ) {
            moves = 0;
            return;
        }
    }

    populate_monster_idle_attitude_snapshot( *this, here, player_character, patrol_route, snap );
    gate = ccb::sim::creatures::plan_monster_turn_gate( snap );
    if( gate.directive == ccb::sim::creatures::MonsterPlanDirective::stumble_voluntary ) {
        moves = 0;
        stumble_voluntary();
        return;
    }

    creature_tracker &creatures = *rt->creatures();
    tripoint_bub_ms destination;
    bool pathed = false;
    bool moved = resolve_monster_move_destination(
    *this, here, creatures, path, [this]() {
        return can_pathfind();
    }, [this]() {
        reset_pathfinding_cd();
    }, [this]() {
        increment_pathfinding_cd();
    }, destination, pathed );

    update_monster_move_facing( *this, destination );

    tripoint_abs_ms next_step;
    const bool can_open_doors = has_flag( mon_flag_CAN_OPEN_DOORS ) && !is_hallucination();
    if( moved ) {
        const monster_step_selection selection =
            select_monster_move_step( *this, here, creatures, destination, pathed, can_open_doors );
        moved = selection.selected;
        next_step = selection.destination;
    }
    if( moved ) {
        const ccb::protocol::WorldCommand move_cmd = ccb::sim::creatures::make_ai_walk_command(
                    ccb::protocol::ActorRef::from_monster( snap.monster_uid ),
                    snap.self_pos, { next_step.x(), next_step.y(), next_step.z() } );
        static_cast<void>( move_cmd );
        const monster_movement_result result =
            ccb::domains::movement::default_movement_system().execute_monster_step(
                *this, here, next_step, destination, pacified, can_open_doors, drag_to, dragged_foe );
        if( result == monster_movement_result::stale ||
            result == monster_movement_result::cancelled ) {
            return;
        }
    } else {
        moves = 0;
        stumble_voluntary();
        path.clear();
    }
    if( has_effect( effect_led_by_leash ) && rl_dist( pos_abs(), player_character.pos_abs() ) > 2 ) {
        remove_effect( effect_led_by_leash );
        ccb::sim::messages::push( player_character.world(),  m_info, _( "You lose hold of a leash." ) );
    }
}

Character *monster::find_dragged_foe()
{
    // Make sure they're actually dragging someone.
    if( !dragged_foe_id.is_valid() || !has_effect( effect_dragging ) ) {
        dragged_foe_id = character_id();
        return nullptr;
    }

    // Dragged critters may die or otherwise become invalid, which is why we look
    // them up each time. Luckily, monsters dragging critters is relatively rare,
    // so this check should happen infrequently.
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    Character *dragged_foe = rt->creatures()->critter_by_id<Character>( dragged_foe_id );

    if( dragged_foe == nullptr ) {
        // Target no longer valid.
        dragged_foe_id = character_id();
        remove_effect( effect_dragging );
    }

    return dragged_foe;
}

// Nursebot surgery code
void monster::nursebot_operate( Character *dragged_foe )
{
    // No dragged foe, nothing to do.
    if( dragged_foe == nullptr || !has_dest() ) {
        return;
    }

    // Nothing to do if they can't operate, or they don't think they're dragging.
    if( !( type->has_special_attack( "OPERATE" ) && has_effect( effect_dragging ) ) ) {
        return;
    }

    ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr && rt->primary_character() != nullptr );
    creature_tracker &creatures = *rt->creatures();
    map &here = target_map( *this );
    if( rl_dist( pos_abs(), get_dest() ) == 1 &&
        !here.has_flag_furn( ter_furn_flag::TFLAG_AUTODOC_COUCH, here.get_bub( get_dest() ) ) &&
        !has_effect( effect_operating ) ) {
        if( dragged_foe->has_effect( effect_grabbed ) && !has_effect( effect_countdown ) &&
            ( creatures.creature_at( get_dest() ) == nullptr ||
              creatures.creature_at( get_dest() ) == dragged_foe ) ) {
            ccb::sim::messages::push( here.world(),  m_bad,
                                      _( "The %1$s slowly but firmly puts %2$s down onto the Autodoc couch." ), name(),
                                      dragged_foe->disp_name() );

            dragged_foe->move_to( get_dest() );

            // There's still time to get away
            add_effect( effect_countdown, 2_turns );
            ccb::sim::messages::push( here.world(),  m_bad,
                                      _( "The %s produces a syringe full of some translucent liquid." ), name() );
        } else if( creatures.creature_at( get_dest() ) != nullptr && has_effect( effect_dragging ) ) {
            sounds::sound( here.world(), pos_bub(), 8, sounds::sound_t::electronic_speech,
                           string_format(
                               _( "a soft robotic voice say, \"Please step away from the Autodoc, this patient needs immediate care.\"" ) ) );
            // TODO: Make it able to push NPC/player
            push_to( here.get_bub( get_dest() ), 4, 0 );
        }
    }
    if( get_effect_dur( effect_countdown ) == 1_turns && !has_effect( effect_operating ) ) {
        if( dragged_foe->has_effect( effect_grabbed ) ) {

            const bionic_collection &collec = *dragged_foe->body_state().my_bionics;
            cata_assert( !collec.empty() );
            const int index = ccb::sim::random::range( here.world(),  0, collec.size() - 1 );
            const bionic *const target_cbm = &collec[index];
            const bionic &real_target =
                target_cbm->is_included()
                ? **dragged_foe->find_bionic_by_uid( target_cbm->get_parent_uid() )
                : *target_cbm;

            //8 intelligence*4 + 8 first aid*4 + 3 computer *3 + 4 electronic*1 = 77
            const float adjusted_skill = static_cast<float>( 77 ) - std::min( static_cast<float>( 40 ),
                                         static_cast<float>( 77 ) - static_cast<float>( 77 ) / static_cast<float>( 10.0 ) );

            dragged_foe->cancel_activity();
            ccb::domains::character::uninstall_bionic( rt->player(), real_target, *this, *dragged_foe,
                    adjusted_skill );

            // Remove target grab
            for( const effect &eff : dragged_foe->get_effects_with_flag( json_flag_GRAB ) ) {
                dragged_foe->remove_effect( eff.get_id() );
            }
            // And our own grab filters
            for( const effect &eff : get_effects_with_flag( json_flag_GRAB_FILTER ) ) {
                remove_effect( eff.get_id() );
            }
            dragged_foe_id = character_id();

        }
    }
}

// footsteps will determine how loud a monster's normal movement is
// and create a sound in the monsters location when they move
void monster::footsteps( const tripoint_bub_ms &p )
{
    if( is_hallucination() ) {
        return;
    }

    if( made_footstep ) {
        return;
    }
    made_footstep = true;
    int volume = 6; // same as player's footsteps
    if( flies() || has_flag( mon_flag_SILENTMOVES ) ) {
        volume = 0;    // Flying monsters don't have footsteps!
    }
    if( digging() ) {
        volume = 10;
    }
    switch( type->size ) {
        case creature_size::tiny:
            volume = 0; // No sound for the tinies
            break;
        case creature_size::small:
            volume /= 3;
            break;
        case creature_size::medium:
            break;
        case creature_size::large:
            volume *= 1.5;
            break;
        case creature_size::huge:
            volume *= 2;
            break;
        default:
            break;
    }
    if( has_flag( mon_flag_LOUDMOVES ) ) {
        volume += 6;
    } else if( has_flag( mon_flag_QUIETMOVES ) ) {
        volume -= 3;
    }
    if( volume == 0 ) {
        return;
    }
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    int dist = rl_dist( p, rt->player().pos_bub() );
    sounds::add_footstep( rt, p, volume, dist, this, type->get_footsteps() );
}

tripoint_bub_ms monster::scent_move()
{
    map &here = target_map( *this );
    // TODO: Remove when scentmap is 3D
    if( std::abs( posz() - here.get_abs_sub().z() ) > SCENT_MAP_Z_REACH ) {
        return { -1, -1, INT_MIN };
    }
    ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->scent() != nullptr && rt->primary_character() != nullptr );
    scent_map &scents = *rt->scent();
    bool in_range = scents.inbounds( pos_bub() );
    if( !in_range ) {
        return { -1, -1, INT_MIN };
    }

    const std::set<scenttype_id> &tracked_scents = type->scents_tracked;
    const std::set<scenttype_id> &ignored_scents = type->scents_ignored;

    std::vector<tripoint_bub_ms> sdirection;
    std::vector<tripoint_bub_ms> smoves;

    int bestsmell = 10; // Squares with smell 0 are not eligible targets.
    int smell_threshold = 200; // Squares at or above this level are ineligible.
    if( has_flag( mon_flag_KEENNOSE ) ) {
        bestsmell = 1;
        smell_threshold = 400;
    }

    Character &player_character = rt->player();
    const bool fleeing = is_fleeing( player_character );
    int scent_here = scents.get_unsafe( pos_bub() );
    if( fleeing ) {
        bestsmell = scent_here;
    }

    tripoint_bub_ms next( -1, -1, posz() );
    // Scent is too weak, can't follow it.
    if( scent_here == 0 ) {
        return next;
    }
    // Check for the scent type being compatible.
    const scenttype_id &type_scent = scents.get_type();
    bool right_scent = false;
    // is the monster tracking this scent
    if( !tracked_scents.empty() ) {
        right_scent = tracked_scents.find( type_scent ) != tracked_scents.end();
    }
    //is this scent recognised by the monster species
    if( !type_scent.is_empty() ) {
        const std::set<species_id> &receptive_species = type_scent->receptive_species;
        const std::set<species_id> &monster_species = type->species;
        std::vector<species_id> v_intersection;
        std::set_intersection( receptive_species.begin(), receptive_species.end(), monster_species.begin(),
                               monster_species.end(), std::back_inserter( v_intersection ) );
        if( !v_intersection.empty() ) {
            right_scent = true;
        }
    }
    // is the monster actually ignoring this scent
    if( !ignored_scents.empty() && ( ignored_scents.find( type_scent ) != ignored_scents.end() ) ) {
        right_scent = false;
    }
    if( !right_scent ) {
        return { -1, -1, INT_MIN };
    }

    const bool can_bash = !type->bash_skill.empty();
    if( !fleeing && scent_here > smell_threshold ) {
        // Smell too strong to track, wander around
        sdirection.push_back( pos_bub() );
    } else {
        // Get direction of scent
        for( const tripoint_bub_ms &dest : here.points_in_radius( pos_bub(), 1, SCENT_MAP_Z_REACH ) ) {
            int smell = scents.get( dest );

            if( ( !fleeing && smell < bestsmell ) || ( fleeing && smell > bestsmell ) ) {
                continue;
            }
            if( ( !fleeing && smell > bestsmell ) || ( fleeing && smell < bestsmell ) ) {
                sdirection.clear();
                sdirection.push_back( dest );
                bestsmell = smell;
            } else if( ( !fleeing && smell == bestsmell ) || ( fleeing && smell == bestsmell ) ) {
                sdirection.push_back( dest );
            }
        }
    }

    monster_local_cache<bool, 2, SCENT_MAP_Z_REACH> movement_cache;
    std::optional<std::map<damage_type_id, int>> estimate;
    const tripoint_bub_ms origin = pos_bub();
    for( const tripoint_bub_ms &direction : sdirection ) {
        // Retain duplicate destinations: they weight the random choice.
        for( const tripoint_bub_ms &dest : here.points_in_radius( direction, 1 ) ) {
            const tripoint_rel_ms offset = dest - origin;
            if( movement_cache.get( offset.raw(), [&]() {
            if( !ccb::domains::maps::valid_move( here,  origin, dest, can_bash, true ) ) {
                    return false;
                }
                if( can_move_to( dest ) || dest == player_character.pos_bub() ) {
                    return true;
                }
                if( !can_bash ) {
                    return false;
                }
                if( !estimate ) {
                    estimate = bash_estimate();
                }
                return ccb::domains::maps::bash_rating( here,  *estimate, dest ) > 0;
            } ) ) {
                smoves.push_back( dest );
            }
        }
    }

    return random_entry( player_character.world(),  smoves, next );
}

static int calc_monster_filtered_fieldcost( const monster &mon, const field &fld )
{
    int cost = 0;
    for( const std::pair<const int_id<field_type>, field_entry> &pair : fld ) {
        if( !mon.is_immune_field( pair.first ) ) {
            const int mc = pair.second.get_intensity_level().move_cost;
            if( mc >= 0 ) {
                cost += mc;
            } else {
                debugmsg( "%s cannot pass through field %s. monster::calc_movecost expects to be called with valid destination.",
                          mon.get_name(), pair.first->get_name() );
                return -1;
            }
        }
    }
    return cost;
}

static bool calc_monster_tile_movecost( const monster &mon, const map &here,
                                        const tripoint_bub_ms &from, const tripoint_bub_ms &to,
                                        const tripoint_bub_ms &where, const bool force,
                                        int &cost )
{
    if( mon.flies() &&
        !( mon.swims() && here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_SWIMMABLE, where ) ) ) {
        cost += 2;
        return true;
    }
    const furn_t &furniture = here.furn( where ).obj();
    const ter_t &terrain = here.ter( where ).obj();
    const field &fld = here.field_at( where );
    const optional_vpart_position vp = here.veh_at( where );
    vehicle *const veh = vp ? &vp->vehicle() : nullptr;
    const int part = veh ? vp->part_index() : -1;

    if( veh != nullptr && !mon.has_flag( json_flag_AQUATIC ) ) {
        const vpart_position vpos( const_cast<vehicle &>( *veh ), part );
        const int veh_movecost = vpos.get_movecost();
        const int fieldcost = calc_monster_filtered_fieldcost( mon, fld );
        if( ( veh_movecost <= 0 || fieldcost < 0 ) && where == from ) {
            debugmsg( "%s cannot move to %s. monster::calc_movecost expects to be called with valid destination.",
                      mon.get_name(), veh_movecost ? veh->disp_name() : fld.displayed_field_type().id().str() );
            return false;
        }
        cost += veh_movecost + fieldcost;
        return true;
    }

    if( terrain.movecost < 0 && where == to ) {
        debugmsg( "%s cannot enter unwalkable terrain %s. monster::calc_movecost expects to be called with valid destination.",
                  mon.get_name(), terrain.name() );
        return false;
    }
    if( mon.is_aquatic_danger( where ) && where == to ) {
        debugmsg( "%s cannot swim or move in %s. monster::calc_movecost expects to be called with valid destination.",
                  mon.get_name(), veh ? veh->disp_name() : terrain.name() );
        return false;
    }
    if( terrain.has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) ||
        terrain.has_flag( ter_furn_flag::TFLAG_SWIM_UNDER ) ) {
        if( mon.swims() ) {
            cost += mon.get_swim_mod();
            return true;
        }
        cost += terrain.movecost;
    } else if( mon.has_flag( mon_flag_AQUATIC ) && !force && where == to ) {
        debugmsg( "Aquatic %s cannot enter non-swimmable %s. monster::calc_movecost expects to be called with valid destination.",
                  mon.get_name(), veh ? veh->disp_name() : terrain.name() );
        return false;
    } else if( mon.digging() && terrain.has_flag( ter_furn_flag::TFLAG_DIGGABLE ) ) {
        cost += mon.get_dig_mod();
        return true;
    } else if( terrain.has_flag( ter_furn_flag::TFLAG_CLIMBABLE ) ||
               ( from.z() != to.z() && terrain.has_flag( ter_furn_flag::TFLAG_DIFFICULT_Z ) ) ) {
        if( mon.climbs() ) {
            cost += terrain.movecost * mon.get_climb_mod();
        } else if( force || where == from ) {
            cost += terrain.movecost;
            return true;
        } else {
            debugmsg( "%s cannot climb over %s. monster::calc_movecost expects to be called with valid destination.",
                      mon.get_name(), terrain.name() );
            return false;
        }
    } else {
        cost += terrain.movecost;
    }

    if( furniture.id ) {
        if( furniture.movecost <= 0 ) {
            add_msg_debug( debugmode::DF_MONMOVE, "%s cannot move over furn at: (%i, %i, %i): %s, movemod:%i",
                           mon.name(), where.x(), where.y(), where.z(), furniture.name(), furniture.movecost );
        } else if( furniture.has_flag( ter_furn_flag::TFLAG_CLIMBABLE ) ||
                   ( from.z() != to.z() && terrain.has_flag( ter_furn_flag::TFLAG_DIFFICULT_Z ) ) ) {
            if( mon.climbs() || force ) {
                cost += furniture.movecost * mon.get_climb_mod();
            } else if( where == to ) {
                cost += furniture.movecost;
            } else {
                debugmsg( "%s cannot climb over %s. monster::calc_movecost expects to be called with valid destination.",
                          mon.get_name(), furniture.name() );
                return false;
            }
        } else if( furniture.has_flag( "BRIDGE" ) ) {
            cost = furniture.movecost + 2;
        } else {
            cost += furniture.movecost;
        }
    }
    const int fieldcost = calc_monster_filtered_fieldcost( mon, fld );
    if( fieldcost < 0 && !force ) {
        return false;
    }
    cost += fieldcost;
    return true;
}

int monster::calc_movecost( const map &here, const tripoint_bub_ms &from,
                            const tripoint_bub_ms &to, const bool force ) const
{
    std::map<tripoint_bub_ms, int> tilecosts = { { from, 0 }, { to, 0 } };
    for( auto &[where, cost] : tilecosts ) {
        if( !calc_monster_tile_movecost( *this, here, from, to, where, force, cost ) ) {
            return 0;
        }
    }
    int movecost = std::max( tilecosts[from] + tilecosts[to], 1 ) * 25;
    if( !has_flag( json_flag_FLIES ) && !has_flag( json_flag_SNOWWALKING ) ) {
        const ccb::sim::WorldRuntime *const rt = world() != nullptr ? world() : here.world();
        cata_assert( rt != nullptr && rt->weather() != nullptr );
        movecost += snow_move_penalty( rt->weather()->get_snow_cover( here, to ) );
    }
    return movecost;
}

/*
 * Return points of an area extending 1 tile to either side and
 * (maxdepth) tiles behind basher.
 */
static std::vector<tripoint_bub_ms> get_bashing_zone( const tripoint_bub_ms &bashee,
        const tripoint_bub_ms &basher,
        int maxdepth )
{
    std::vector<tripoint_bub_ms> direction;
    direction.reserve( 2 );
    direction.push_back( bashee );
    direction.push_back( basher );
    // Draw a line from the target through the attacker.
    std::vector<tripoint_bub_ms> path = continue_line( direction, maxdepth );
    // Remove the target.
    path.insert( path.begin(), basher );
    std::vector<tripoint_bub_ms> zone;
    // Go ahead and reserve enough room for all the points since
    // we know how many it will be.
    zone.reserve( 3 * maxdepth );
    tripoint_bub_ms previous = bashee;
    for( const tripoint_bub_ms &p : path ) {
        std::vector<point_bub_ms> swath = squares_in_direction( previous.xy(), p.xy() );
        for( const point_bub_ms &q : swath ) {
            zone.emplace_back( q, bashee.z() );
        }

        previous = p;
    }
    return zone;
}

bool monster::bash_at( const tripoint_bub_ms &p )
{
    map &here = target_map( *this );

    if( p.z() != posz() ) {
        // TODO: Remove this
        return false;
    }

    //Hallucinations can't bash stuff.
    if( is_hallucination() ) {
        return false;
    }

    // Don't bash if a friendly monster is standing there
    const ccb::sim::WorldRuntime *const rt = world() != nullptr ? world() : here.world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    monster *target = rt->creatures()->creature_at<monster>( p );
    if( target != nullptr && attitude_to( *target ) == Attitude::FRIENDLY ) {
        return false;
    }

    // Note: Cramped space preventing movement is currently 'turned off', so the chance for them bashing is purposefully low
    // This variable remains for maintenance purposes and the 1-in-1000 chance to prevent clang from complaining.
    const bool cramped = will_be_cramped_in_vehicle_tile( here, here.get_abs( p ) );
    bool try_bash = !can_move_to( p ) ||
                    ccb::sim::random::chance( ( target != nullptr ? target->world() : nullptr ),  3 ) || ( cramped &&
                            ccb::sim::random::chance( ( target != nullptr ? target->world() : nullptr ),  1000 ) );
    if( !try_bash ) {
        return false;
    }

    if( type->bash_skill.empty() ) {
        return false;
    }

    if( !( ccb::domains::maps::is_bashable_furn( here,  p ) || here.veh_at( p ).obstacle_at_part() ) ) {
        // if the only thing here is road or flat, rarely bash it
        bool flat_ground = here.has_flag( ter_furn_flag::TFLAG_ROAD, p ) ||
                           here.has_flag( ter_furn_flag::TFLAG_FLAT, p );
        if( !ccb::domains::maps::is_bashable_ter( here,  p ) || ( flat_ground &&
                !ccb::sim::random::chance( ( target != nullptr ? target->world() : nullptr ),  50 ) ) ) {
            return false;
        }
    }

    std::map<damage_type_id, int> bashskill = group_bash_skill( p );
    ccb::domains::maps::bash( here,  p, bashskill );
    mod_moves( -get_speed() );
    return true;
}

std::map<damage_type_id, int> monster::bash_estimate() const
{
    std::map<damage_type_id, int> estimate = bash_skill();
    if( has_flag( mon_flag_GROUP_BASH ) ) {
        // Right now just give them a boost so they try to bash a lot of stuff.
        // TODO: base it on number of nearby friendlies.
        for( std::pair<const damage_type_id, int> &pr : estimate ) {
            pr.second *= 2;
        }
    }
    return estimate;
}

std::map<damage_type_id, int> monster::bash_skill() const
{
    return type->bash_skill;
}

static void add_map( std::map<damage_type_id, int> &to, const std::map<damage_type_id, int> &from,
                     double divisor )
{
    for( const std::pair<const damage_type_id, int> &dam : from ) {
        auto ret = to.emplace( dam.first, static_cast<int>( dam.second / divisor ) );
        // add to existing, emplace had no effect
        if( !ret.second ) {
            ret.first->second += dam.second / divisor;
        }
    }
}

std::map<damage_type_id, int> monster::group_bash_skill( const tripoint_bub_ms &target )
{
    if( !has_flag( mon_flag_GROUP_BASH ) ) {
        return bash_skill();
    }
    std::map<damage_type_id, int> ret;

    // pileup = more bash skill, but only help bashing mob directly in front of target
    const int max_helper_depth = 5;
    const std::vector<tripoint_bub_ms> bzone = get_bashing_zone( target, pos_bub(), max_helper_depth );

    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    creature_tracker &creatures = *rt->creatures();
    monster_local_cache < monster *, max_helper_depth + 1, 0 > helper_cache;
    const tripoint_bub_ms origin = pos_bub();
    for( const tripoint_bub_ms &candidate : bzone ) {
        monster *mon = nullptr;
        const auto visit = [&]( const tripoint_bub_ms & in_path ) {
            const tripoint_rel_ms offset = in_path - origin;
            mon = helper_cache.get( offset.raw(), [&]() -> monster * {
                monster *helper = creatures.creature_at<monster>( in_path );
                return helper && helper->has_flag( mon_flag_GROUP_BASH ) &&
                !helper->is_hallucination() ? helper : nullptr;
            } );
            return mon != nullptr;
        };
        // Match line_to's equal-endpoint case and traversal order without a vector.
        if( target == candidate ) {
            visit( target );
        } else {
            bresenham( target, candidate, 0, 0, visit );
        }
        if( !mon ) {
            continue;
        }
        add_map( ret, mon->type->bash_skill, rl_dist( candidate, target ) );
    }

    return ret;
}

bool monster::attack_at( const tripoint_bub_ms &p )
{
    const map &here = target_map( *this );

    // Aquatic monsters that are underwater should not be able to attack
    // through the surface above them, except they may attack other monsters
    // that are also underwater (fish fighting under the ice).
    ccb::sim::WorldRuntime *const rt = world() != nullptr ? world() : here.world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    creature_tracker &creatures = *rt->creatures();

    if( is_underwater() && here.has_flag( ter_furn_flag::TFLAG_SWIM_UNDER, pos_bub() ) ) {
        monster *target_mon = creatures.creature_at<monster>( p );
        if( !( target_mon != nullptr && target_mon->is_underwater() ) ) {
            return false;
        }
    }

    if( has_flag( mon_flag_PACIFIST ) || has_flag( json_flag_CANNOT_ATTACK ) ) {
        return false;
    }

    cata_assert( rt->primary_character() != nullptr );
    Character &player_character = rt->player();
    const bool sees_player = sees( here, player_character );
    // Targeting player location
    if( p == player_character.pos_bub() &&
        ( p.z() == pos_bub().z() || here.on_matching_stairs( pos_bub(), p ) ) ) {
        if( sees_player ) {
            return melee_attack( player_character );
        } else {
            // Creature stumbles into a player it cannot see, briefly becoming aware of their location
            return stumble_invis( player_character );
        }
    }

    if( monster *mon_ = creatures.creature_at<monster>( p, is_hallucination() ) ) {
        monster &mon = *mon_;

        // Don't attack yourself.
        if( &mon == this ) {
            return false;
        }

        // With no melee dice, we can't attack, but we had to process until here
        // because hallucinations require no melee dice to destroy.
        if( type->melee_dice <= 0 ) {
            return false;
        }

        Creature::Attitude attitude = attitude_to( mon );
        // mon_flag_ATTACKMON == hulk behavior, whack everything in your way
        if( attitude == Attitude::HOSTILE || has_flag( mon_flag_ATTACKMON ) ) {
            const int hp_before = mon.get_hp();
            const bool attacked = melee_attack( mon );
            if( attacked && rt->player_view() != nullptr && rt->player_view()->sees( here, p ) ) {
                const int dam_dealt = std::max( 0, hp_before - mon.get_hp() );
                ccb::sim::session::draw_hit_mon(
                    { p.x(), p.y(), p.z() }, mon, mon.is_dead(), dam_dealt, this );
            }
            return attacked;
        }

        return false;
    }

    npc *const guy = creatures.creature_at<npc>( p, is_hallucination() );
    if( guy && type->melee_dice > 0 ) {
        // For now we're always attacking NPCs that are getting into our
        // way. This is consistent with how it worked previously, but
        // later on not hitting allied NPCs would be cool.
        guy->on_attacked( *this ); // allow NPC hallucination to be one shot by monsters
        return melee_attack( *guy );
    }

    // Attack last known position despite empty
    if( has_effect( effect_stumbled_into_invisible ) &&
        ccb::domains::maps::has_field_at( here,  p, field_fd_last_known ) && !sees_player &&
        attitude_to( player_character ) == Attitude::HOSTILE ) {
        return attack_air( tripoint_bub_ms( p ) );
    }

    // Nothing to attack.
    return false;
}

static tripoint_bub_ms find_closest_stair( const map &here, const tripoint_bub_ms &near_this,
        const ter_furn_flag stair_type )
{
    std::optional<tripoint_bub_ms> candidate = find_point_closest_first( near_this, 0, 10, [&here,
    stair_type]( const tripoint_bub_ms & candidate ) {
        return here.has_flag( stair_type, candidate );
    } );

    if( candidate != std::nullopt ) {
        return *candidate;
    }
    // we didn't find it
    return near_this;
}

static void log_monster_water_transition( const monster &mon, const map &here,
        const tripoint_bub_ms &pos, const tripoint_bub_ms &destination,
        const bool was_water, const bool will_be_water )
{
    const ccb::sim::WorldRuntime *const rt = mon.world() != nullptr ? mon.world() : here.world();
    if( !options_manager::get_option<bool>( rt != nullptr ? rt->options() : nullptr,
                                            "LOG_MONSTER_MOVEMENT" ) ) {
        return;
    }
    if( was_water && mon.flies() ) {
        if( ccb::sim::random::chance( here.world(),  4 ) ) {
            add_msg_if_player_sees( mon, m_warning, _( "A %1$s flies over the %2$s!" ),
                                    mon.name(), here.tername( pos ) );
        }
    } else if( was_water && !will_be_water ) {
        add_msg_if_player_sees( mon, m_warning,
                                pgettext( "monster movement", "A %1$s %2$s from the %3$s!" ),
                                mon.name(), mon.swims() || mon.has_flag( mon_flag_AQUATIC )
                                ? _( "leaps" ) : _( "emerges" ), here.tername( pos ) );
    } else if( !was_water && will_be_water ) {
        add_msg_if_player_sees( mon, m_warning,
                                pgettext( "monster movement", "A %1$s %2$s into the %3$s!" ),
                                mon.name(), mon.swims() || mon.has_flag( mon_flag_AQUATIC )
                                ? _( "dives" ) : _( "sinks" ), here.tername( destination ) );
    }
}

static void apply_monster_move_trails( monster &mon, map &here, const tripoint_bub_ms &pos,
                                       const tripoint_bub_ms &destination )
{
    if( mon.digging() && here.has_flag( ter_furn_flag::TFLAG_DIGGABLE, pos ) ) {
        int factor = 4;
        switch( mon.type->size ) {
            case creature_size::medium:
                factor = 4;
                break;
            case creature_size::large:
                factor = 3;
                break;
            case creature_size::huge:
                factor = 2;
                break;
            case creature_size::num_sizes:
                debugmsg( "ERROR: Invalid Creature size class." );
                factor = 0;
                break;
            default:
                factor = 4;
                break;
        }
        here.add_field( pos, fd_churned_earth, 2 );
        for( const tripoint_bub_ms &dest : here.points_in_radius( pos, 1, 0 ) ) {
            if( here.has_flag( ter_furn_flag::TFLAG_DIGGABLE, dest ) &&
                ccb::sim::random::chance( here.world(),  factor ) ) {
                here.add_field( dest, fd_churned_earth, 2 );
            }
        }
    }
    if( mon.has_flag( mon_flag_ACIDTRAIL ) ) {
        here.add_field( pos, fd_acid, 3 );
    }
    if( mon.has_flag( mon_flag_SHORTACIDTRAIL ) && ccb::sim::random::chance( here.world(),  5 ) ) {
        here.add_field( pos, fd_acid, 3 );
    }
    if( mon.has_flag( mon_flag_SLUDGETRAIL ) ) {
        for( const tripoint_bub_ms &sludge_p : here.points_in_radius( pos, 1 ) ) {
            const int fstr = 3 - ( std::abs( sludge_p.x() - pos.x() ) + std::abs( sludge_p.y() - pos.y() ) );
            if( fstr >= 2 ) {
                here.add_field( sludge_p, fd_sludge, fstr );
            }
        }
    }
    if( mon.has_flag( mon_flag_SMALLSLUDGETRAIL ) && ccb::sim::random::chance( here.world(),  2 ) ) {
        here.add_field( pos, fd_sludge, 1 );
    }
    if( !here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, destination ) ) {
        if( mon.has_flag( mon_flag_DRIPS_NAPALM ) && ccb::sim::random::chance( here.world(),  10 ) &&
            mon.ammo[itype_pressurized_tank] > 0 ) {
            here.add_item_or_charges( pos, item( itype_napalm, calendar::now( mon.world() ), 50 ) );
            mon.ammo[itype_pressurized_tank] -= 50;
        }
        if( mon.has_flag( mon_flag_DRIPS_GASOLINE ) && ccb::sim::random::chance( here.world(),  5 ) ) {
            here.add_item_or_charges( pos, item( itype_gasoline ) );
        }
    }
}

bool monster::move_to( const tripoint_bub_ms &p, bool force, bool step_on_critter,
                       const float stagger_adjustment )
{
    map &here = target_map( *this );
    const tripoint_bub_ms pos = pos_bub( here );

    const ccb::sim::WorldRuntime *const rt = world() != nullptr ? world() : here.world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    if( cata::lua_platform::has_native_hook( "on_monster_try_move" ) ) {
        const safe_reference<map> context = here.get_context_reference();
        const cata::lua_platform::native_callback_arguments payload = {
            { "monster", static_cast<const Creature *>( this ) },
            { "from", cata::lua_platform::native_callback_point { "bub_ms", tripoint_rel_ms( pos.x(), pos.y(), pos.z() ) } },
            { "to", cata::lua_platform::native_callback_point { "bub_ms", tripoint_rel_ms( p.x(), p.y(), p.z() ) } },
            { "force", force }
        };
        if( !cata::lua_platform::dispatch_native_hook( "on_monster_try_move", payload ) ||
            context.get() != &here ||
            !rt->creatures()->is_present( this ) ) {
            return false;
        }
    }

    const bool on_ground = !digging() && !flies();
    const bool z_move = p.z() != pos.z();
    const bool going_up = p.z() > pos.z();
    tripoint_bub_ms destination( p );
    if( going_up && here.has_flag( ter_furn_flag::TFLAG_GOES_UP, pos ) ) {
        destination = find_closest_stair( here, tripoint_bub_ms( p ), ter_furn_flag::TFLAG_GOES_DOWN );
    } else if( z_move && !going_up && here.has_flag( ter_furn_flag::TFLAG_GOES_DOWN, pos ) ) {
        destination = find_closest_stair( here, tripoint_bub_ms( p ), ter_furn_flag::TFLAG_GOES_UP );
    }

    Creature *critter = rt->creatures()->creature_at( destination, is_hallucination() );
    if( !force && ( !can_move_to( destination ) || ( critter != nullptr && !step_on_critter ) ) ) {
        return false;
    }

    const float cost = stagger_adjustment *
                       static_cast<float>( calc_movecost( here, pos, destination, force ) );
    if( cost <= 0.0f ) {
        return false;
    }
    mod_moves( -static_cast<int>( std::ceil( cost ) ) );

    const bool was_water = is_likely_underwater( here );
    const bool will_be_water =
        on_ground && (
            has_flag( mon_flag_AQUATIC ) || ( can_submerge() && !here.veh_at( destination ) ) ||
            ( swims() && here.has_flag( ter_furn_flag::TFLAG_SWIM_UNDER, destination ) )
        ) && ( here.is_divable( destination ) ||
               here.has_flag( ter_furn_flag::TFLAG_SWIM_UNDER, destination ) ||
               ( has_flag( mon_flag_AQUATIC ) &&
                 here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, destination ) ) );
    log_monster_water_transition( *this, here, pos, destination, was_water, will_be_water );

    if( const optional_vpart_position vp_orig = here.veh_at( pos_abs() ) ) {
        ccb::domains::vehicles::kinematics::invalidate_mass( vp_orig->vehicle() );
    }
    setpos( here, destination );
    footsteps( destination );
    underwater = will_be_water;
    if( const optional_vpart_position vp_dest = here.veh_at( destination ) ) {
        ccb::domains::vehicles::kinematics::invalidate_mass( vp_dest->vehicle() );
        if( will_be_cramped_in_vehicle_tile( here, here.get_abs( p ) ) ) {
            add_effect( effect_cramped_space, 2_turns, true );
        }
    }
    if( is_hallucination() ) {
        return true;
    }

    if( here.has_flag( ter_furn_flag::TFLAG_UNSTABLE, destination ) &&
        on_ground && !ccb::domains::maps::has_vehicle_floor( here, destination ) ) {
        add_effect( effect_bouldering, 1_turns, true );
    } else if( has_effect( effect_bouldering ) ) {
        remove_effect( effect_bouldering );
    }
    if( here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_NO_SIGHT, destination ) && on_ground ) {
        add_effect( effect_no_sight, 1_turns, true );
    } else if( has_effect( effect_no_sight ) ) {
        remove_effect( effect_no_sight );
    }

    if( !ccb::domains::maps::has_vehicle_floor( here, destination ) ) {
        if( type->size != creature_size::tiny && on_ground ) {
            const int sharp_damage = ccb::sim::random::range( here.world(),  1, 10 );
            const int rough_damage = ccb::sim::random::range( here.world(),  1, 2 );
            if( here.has_flag( ter_furn_flag::TFLAG_SHARP, pos ) &&
                !ccb::sim::random::chance( here.world(),  4 ) &&
                get_armor_type( damage_cut, bodypart_id( "torso" ) ) < sharp_damage &&
                get_hp() > sharp_damage ) {
                ccb::domains::maps::bash( here, pos, sharp_damage );
                apply_damage( nullptr, bodypart_id( "torso" ), sharp_damage );
            }
            if( here.has_flag( ter_furn_flag::TFLAG_ROUGH, pos ) &&
                ccb::sim::random::chance( here.world(),  6 ) &&
                get_armor_type( damage_cut, bodypart_id( "torso" ) ) < rough_damage &&
                get_hp() > rough_damage ) {
                apply_damage( nullptr, bodypart_id( "torso" ), rough_damage );
            }
        }
        ccb::domains::maps::creature_on_trap( here, *this );
        if( is_dead() ) {
            return true;
        }
    }
    if( !will_be_water && ( digs() || can_dig() ) ) {
        underwater = here.has_flag( ter_furn_flag::TFLAG_DIGGABLE, pos );
    }
    apply_monster_move_trails( *this, here, pos, destination );
    return true;
}

bool monster::push_to( const tripoint_bub_ms &p, const int boost, const size_t depth )
{
    map &here = target_map( *this );

    if( is_hallucination() ) {
        // Don't let hallucinations push, not even other hallucinations
        return false;
    }

    if( !has_flag( mon_flag_PUSH_MON ) || depth > 2 || has_effect( effect_pushed ) ||
        has_flag( json_flag_CANNOT_ATTACK ) ) {
        return false;
    }

    ccb::sim::WorldRuntime *const rt = world() != nullptr ? world() : here.world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    creature_tracker &creatures = *rt->creatures();
    // TODO: Generalize this to Creature
    monster *const critter = creatures.creature_at<monster>( p );
    if( critter == nullptr || critter == this ||
        p == pos_bub() || critter->movement_impaired() ) {
        return false;
    }

    if( !can_move_to( p ) ) {
        return false;
    }

    if( critter->is_hallucination() ) {
        // Kill the hallu, but return false so that the regular move_to is uses instead
        critter->die( &here, nullptr );
        return false;
    }

    // Stability roll of the pushed critter
    const int defend = critter->stability_roll();
    // Stability roll of the pushing zed
    const int attack = stability_roll() + boost;
    if( defend > attack ) {
        return false;
    }

    const int movecost_from = 50 * here.move_cost( p );
    const int movecost_attacker = std::max( movecost_from, 200 - 10 * ( attack - defend ) );
    const tripoint_rel_ms dir = p - pos_bub();

    // Mark self as pushed to simplify recursive pushing
    add_effect( effect_pushed, 1_turns );

    for( size_t i = 0; i < 6; i++ ) {
        const point_rel_ms d( ccb::sim::random::range( here.world(),  -1, 1 ),
                              ccb::sim::random::range( here.world(),  -1, 1 ) );
        if( d.x() == 0 && d.y() == 0 ) {
            continue;
        }

        // Pushing forward is easier than pushing aside
        const int direction_penalty = std::abs( d.x() - dir.x() ) + std::abs( d.y() - dir.y() );
        if( direction_penalty > 2 ) {
            continue;
        }

        tripoint_bub_ms dest( p + d );
        const int dest_movecost_from = 50 * here.move_cost( dest );

        // Pushing into cars/windows etc. is harder
        const int movecost_penalty = here.move_cost( dest ) - 2;
        if( movecost_penalty <= -2 ) {
            // Can't push into unpassable terrain
            continue;
        }

        int roll = attack - ( defend + direction_penalty + movecost_penalty );
        if( roll < 0 ) {
            continue;
        }

        Creature *critter_recur = creatures.creature_at( dest );
        if( !( critter_recur == nullptr || critter_recur->is_hallucination() ) ) {
            // Try to push recursively
            if( !critter_recur->can_be_recursively_pushed() ) {
                continue;
            }

            if( critter->push_to( dest, roll, depth + 1 ) ) {
                // The tile isn't necessarily free, need to check
                if( !creatures.creature_at( p ) ) {
                    move_to( p );
                }

                mod_moves( -movecost_attacker );

                // Don't knock down a creature that successfully
                // pushed another creature, just reduce moves
                critter->mod_moves( -dest_movecost_from );
                return true;
            } else {
                return false;
            }
        }

        critter_recur = creatures.creature_at( dest );
        if( critter_recur != nullptr ) {
            if( critter_recur->is_hallucination() ) {
                critter_recur->die( &here, nullptr );
            }
        } else if( !critter->has_flag( mon_flag_IMMOBILE ) ) {
            critter->setpos( here, dest );
            move_to( p );
            mod_moves( -movecost_attacker );
            critter->add_effect( effect_downed, time_duration::from_turns( movecost_from / 100 + 1 ) );
        }
        return true;
    }

    // Try to trample over a much weaker zed (or one with worse rolls)
    // Don't allow trampling with boost
    if( boost > 0 || attack < 2 * defend ) {
        return false;
    }

    ccb::domains::game::swap_critters( *rt, *critter, *this );
    critter->add_effect( effect_stunned, ccb::sim::random::range( here.world(),  0_turns, 2_turns ) );
    cata_assert( rt->primary_character() != nullptr );
    Character &player_character = rt->player();
    // Only print the message when near player or it can get spammy
    if( rl_dist( player_character.pos_bub(), pos_bub() ) < 4 ) {
        add_msg_if_player_sees( *critter, m_warning, _( "The %1$s tramples %2$s." ),
                                name(), critter->disp_name() );
    }

    mod_moves( -movecost_attacker );
    if( movecost_from > 100 ) {
        critter->add_effect( effect_downed, time_duration::from_turns( movecost_from / 100 + 1 ) );
    } else {
        critter->mod_moves( -movecost_from );
    }

    return true;
}

/**
 * Wander in a random direction, without stepping into water (if not a swimmer)
 * or into dangerious tiles (if has AVOID_DANGER flag)
 */
void monster::stumble_voluntary()
{
    add_msg_debug( debugmode::DF_MONMOVE, "%s starting monmove::stumble", name() );
    stumble_base( true );
}

/**
 * Forced stumble in a random direction
 */
void monster::stumble_involuntary()
{
    add_msg_debug( debugmode::DF_MONMOVE, "%s starting monmove::stumble_involuntary", name() );
    stumble_base( false );
}


/**
 * Stumble in a random direction
 */
void monster::stumble_base( const bool is_voluntary )
{
    // Only move every 10 turns.
    if( !ccb::sim::random::chance( world(),  10 ) ) {
        return;
    }

    map &here = target_map( *this );
    std::vector<tripoint_bub_ms> valid_stumbles;
    valid_stumbles.reserve( 11 );
    const bool avoid_water = has_flag( mon_flag_NO_BREATHE ) && !swims() &&
                             !has_flag( mon_flag_AQUATIC );
    for( const tripoint_bub_ms &dest : here.points_in_radius( pos_bub(), 1 ) ) {
        if( dest != pos_bub() ) {
            if( here.has_flag( ter_furn_flag::TFLAG_RAMP_DOWN, dest ) ) {
                valid_stumbles.emplace_back( dest + tripoint::below );
            } else if( here.has_flag( ter_furn_flag::TFLAG_RAMP_UP, dest ) ) {
                valid_stumbles.emplace_back( dest + tripoint::above );
            } else {
                valid_stumbles.push_back( dest );
            }
        }
    }

    // The same-z radius scan above cannot produce straight-up or straight-down
    // candidates; add them here, gated by stair / climb / swim / fly rules.
    if( is_voluntary ) {
        // Supported fliers can take off, aloft fliers prefer to settle and
        // don't get a stumble path upward.
        const bool flier_supported = flies() && ccb::domains::maps::has_floor_or_water( here,  pos_bub() );
        const bool flier_aloft = flies() && !ccb::domains::maps::has_floor_or_water( here,  pos_bub() );
        const tripoint_bub_ms below( pos_bub() + tripoint::below );
        if( ccb::domains::maps::valid_move( here,  pos_bub(), below, false, true ) ) {
            valid_stumbles.push_back( below );
            if( flier_aloft ) {
                valid_stumbles.push_back( below );
            }
        }
        const tripoint_bub_ms above( pos_bub() + tripoint::above );
        const bool stair_up = here.has_flag( ter_furn_flag::TFLAG_GOES_UP, pos_bub() ) &&
                              !here.has_flag( ter_furn_flag::TFLAG_DIFFICULT_Z, pos_bub() );
        const bool ladder_up = here.has_flag( ter_furn_flag::TFLAG_DIFFICULT_Z, pos_bub() ) &&
                               can_climb() &&
                               ccb::domains::maps::has_floor_or_support( here,  above );
        const bool swim_up = swims() &&
                             here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, pos_bub() ) &&
                             here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, above );
        if( ( flier_supported || stair_up || ladder_up || swim_up ) &&
            ccb::domains::maps::valid_move( here,  pos_bub(), above, false, flies() ) ) {
            valid_stumbles.push_back( above );
        }
    }

    const ccb::sim::WorldRuntime *const rt = world() != nullptr ? world() : here.world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    creature_tracker &creatures = *rt->creatures();
    while( !valid_stumbles.empty() && !is_dead() ) {
        const tripoint_bub_ms dest = random_entry_removed( here.world(),  valid_stumbles );

        // Stop zombies and other non-breathing monsters wandering INTO water
        // (Unless they can swim/are aquatic)
        // But let them wander OUT of water if they are there.
        const bool avoiding_stepping_into_water = avoid_water &&
                here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, dest ) &&
                !here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, pos_bub() );


        // If the stumble is voluntary (just moving around), don't step into water or known danger tiles
        // If monster is made to stumble, they might walk into them even if they wouldn't normally
        const bool safe_for_voluntary_step = !is_voluntary || ( !avoiding_stepping_into_water &&
                                             know_danger_at( &here, dest ) );


        if( can_move_to( dest ) &&
            safe_for_voluntary_step &&
            ( creatures.creature_at( dest, is_hallucination() ) == nullptr ) ) {
            if( move_to( dest, true, false ) ) {
                break;
            }
        }
    }
}

void monster::knock_back_to( const tripoint_bub_ms &to )
{
    map &here = target_map( *this );

    if( to == pos_bub( here ) ) {
        return; // No effect
    }

    if( hallucination_die( &here, nullptr ) ) {
        return;
    }

    const ccb::sim::WorldRuntime *const rt = world() != nullptr ? world() : here.world();
    cata_assert( rt != nullptr && rt->player_view() != nullptr && rt->creatures() != nullptr );
    const viewer &player_view = *rt->player_view();
    bool u_see = player_view.sees( here, to );

    creature_tracker &creatures = *rt->creatures();
    // First, see if we hit another monster
    if( monster *const z = creatures.creature_at<monster>( to ) ) {
        apply_damage( z, bodypart_id( "torso" ), static_cast<float>( z->type->size ) );
        add_effect( effect_stunned, 1_turns );
        if( type->size > 1 + z->type->size ) {
            z->knock_back_from( pos_bub() ); // Chain reaction!
            z->apply_damage( this, bodypart_id( "torso" ), static_cast<float>( type->size ) );
            z->add_effect( effect_stunned, 1_turns );
        } else if( type->size > z->type->size ) {
            z->apply_damage( this, bodypart_id( "torso" ), static_cast<float>( type->size ) );
            z->add_effect( effect_stunned, 1_turns );
        }
        z->check_dead_state( &here );

        if( u_see ) {
            ccb::sim::messages::push( here.world(),  _( "The %1$s bounces off a %2$s!" ), name(), z->name() );
        }

        return;
    }

    if( npc *const p = creatures.creature_at<npc>( to ) ) {
        apply_damage( p, bodypart_id( "torso" ), 3 );
        add_effect( effect_stunned, 1_turns );
        p->deal_damage( this, bodypart_id( "torso" ),
                        damage_instance( damage_bash, static_cast<float>( type->size ) ) );
        if( u_see ) {
            ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),
                                      _( "The %1$s bounces off %2$s!" ), name(), p->get_name() );
        }

        p->check_dead_state( &here );
        return;
    }

    // If we're still in the function at this point, we're actually moving a tile!
    // die_if_drowning will kill the monster if necessary, but if the deep water
    // tile is on a vehicle, we should check for swimmers out of water
    if( !die_if_drowning( to ) && has_flag( mon_flag_AQUATIC ) ) {
        die( &here, nullptr );
        if( u_see ) {
            ccb::sim::messages::push( world(),  _( "The %s flops around and dies!" ), name() );
        }
    }

    // It's some kind of wall.
    if( here.impassable( to ) ) {
        const int dam = static_cast<int>( type->size );
        apply_damage( nullptr, bodypart_id( "torso" ), dam );
        add_effect( effect_stunned, 2_turns );
        if( u_see ) {
            ccb::sim::messages::push( world(),  _( "The %1$s bounces off a %2$s and takes %3$d damage." ),
                                      name(),
                                      ccb::domains::maps::obstacle_name( here,  to ), dam );
        }

    } else { // It's no wall
        setpos( here, to );
    }
    check_dead_state( &here );
}

/* will_reach() is used for determining whether we'll get to stairs (and
 * potentially other locations of interest).  It is generally permissive.
 * TODO: Pathfinding;
         Make sure that non-smashing monsters won't "teleport" through windows
         Injure monsters if they're gonna be walking through pits or whatever
 */
bool monster::will_reach( const point_bub_ms &p )
{
    const map &here = target_map( *this );
    const tripoint_bub_ms t = { p, posz() };

    const ccb::sim::WorldRuntime *const rt = world() != nullptr ? world() : here.world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    monster_attitude att = attitude( &rt->player() );
    if( att != MATT_FOLLOW && att != MATT_ATTACK && att != MATT_FRIEND ) {
        return false;
    }

    if( digs() || has_flag( mon_flag_AQUATIC ) ) {
        return false;
    }

    if( ( has_flag( mon_flag_IMMOBILE ) || has_flag( mon_flag_RIDEABLE_MECH ) ||
          has_flag( json_flag_CANNOT_MOVE ) ) &&
        ( pos_bub().xy() != p ) ) {
        return false;
    }

    const std::vector<tripoint_bub_ms> path = ccb::domains::maps::route( here,  *this,
        pathfinding_target::point( t ) );
    if( path.empty() ) {
        return false;
    }

    cata_assert( rt->scent() != nullptr );
    const scent_map &scents = *rt->scent();
    if( has_flag( mon_flag_SMELLS ) &&
        scents.get( pos_bub() ) > 0 &&
        scents.get( { p, posz() } ) > scents.get( pos_bub() ) ) {
        return true;
    }

    if( can_hear() && wandf > 0 && rl_dist( here.get_bub( wander_pos ).xy(), p ) <= 2 &&
        rl_dist( pos_abs().xy(), wander_pos.xy() ) <= wandf ) {
        return true;
    }

    if( can_see() && sees( here, tripoint_bub_ms( p, posz() ) ) ) {
        return true;
    }

    return false;
}

int monster::turns_to_reach( const point_bub_ms &p )
{
    map &here = target_map( *this );
    const tripoint_bub_ms t = { p, posz() };
    // HACK: This function is a(n old) temporary hack that should soon be removed
    const std::vector<tripoint_bub_ms> path = ccb::domains::maps::route( here,  *this, pathfinding_target::point( t ) );
    if( path.empty() ) {
        return 999;
    }

    double turns = 0.;
    for( size_t i = 0; i < path.size(); i++ ) {
        const tripoint_bub_ms &next = path[i];
        if( here.impassable( next ) ) {
            // No bashing through, it looks stupid when you go back and find
            // the doors intact.
            return 999;
        } else if( i == 0 ) {
            turns += static_cast<double>( calc_movecost( here, pos_bub(), next ) ) / get_speed();
        } else {
            turns += static_cast<double>( calc_movecost( here, path[i - 1], next ) ) / get_speed();
        }
    }

    return static_cast<int>( turns + .9 ); // Halve (to get turns) and round up
}

void monster::shove_vehicle( const tripoint_bub_ms &remote_destination,
                             const tripoint_bub_ms &nearby_destination )
{
    map &here = target_map( *this );
    if( this->has_flag( mon_flag_PUSH_VEH ) && !is_hallucination() ) {
        optional_vpart_position vp = here.veh_at( nearby_destination );
        if( vp ) {
            vehicle &veh = vp->vehicle();
            const units::mass veh_mass = veh.total_mass( here );
            int shove_moves_minimal = 0;
            int shove_veh_mass_moves_factor = 0;
            int shove_velocity = 0;
            float shove_damage_min = 0.00F;
            float shove_damage_max = 0.00F;
            switch( this->get_size() ) {
                case creature_size::tiny:
                case creature_size::small:
                    break;
                case creature_size::medium:
                    if( veh_mass < 500_kilogram ) {
                        shove_moves_minimal = 150;
                        shove_veh_mass_moves_factor = 20;
                        shove_velocity = 500;
                        shove_damage_min = 0.00F;
                        shove_damage_max = 0.01F;
                    }
                    break;
                case creature_size::large:
                    if( veh_mass < 1000_kilogram ) {
                        shove_moves_minimal = 100;
                        shove_veh_mass_moves_factor = 8;
                        shove_velocity = 1000;
                        shove_damage_min = 0.00F;
                        shove_damage_max = 0.03F;
                    }
                    break;
                case creature_size::huge:
                    if( veh_mass < 2000_kilogram ) {
                        shove_moves_minimal = 50;
                        shove_veh_mass_moves_factor = 4;
                        shove_velocity = 1500;
                        shove_damage_min = 0.00F;
                        shove_damage_max = 0.05F;
                    }
                    break;
                default:
                    break;
            }
            if( shove_velocity > 0 ) {
                //~ %1$s - monster name, %2$s - vehicle name
                add_msg_if_player_sees( world(), this->pos_bub(), m_bad,
                                        _( "%1$s shoves %2$s out of their way!" ),
                                        this->disp_name(),
                                        veh.disp_name() );
                int shove_moves = shove_veh_mass_moves_factor * veh_mass / 10_kilogram;
                shove_moves = std::max( shove_moves, shove_moves_minimal );
                this->mod_moves( -shove_moves );
                const tripoint_rel_ms destination_delta( remote_destination - nearby_destination );
                const tripoint_rel_ms shove_destination( clamp( destination_delta.x(), -1, 1 ),
                        clamp( destination_delta.y(), -1, 1 ),
                        clamp( destination_delta.z(), -1, 1 ) );
                veh.skidding = true;
                veh.velocity = shove_velocity;
                if( shove_destination != tripoint_rel_ms::zero ) {
                    if( shove_destination.z() != 0 ) {
                        veh.vertical_velocity = shove_destination.z() < 0 ? -shove_velocity : +shove_velocity;
                    }
                    ccb::domains::maps::move_vehicle( here,  veh, shove_destination, veh.face );
                }
                veh.move = tileray( destination_delta.xy() );
                ccb::domains::vehicles::collision::smash( veh,  here, shove_damage_min, shove_damage_max, 0.10F );
            }
        }
    }
}
