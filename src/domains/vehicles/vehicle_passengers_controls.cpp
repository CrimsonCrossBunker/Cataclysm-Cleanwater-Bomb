#include "domains/vehicles/vehicle_control.h"
#include "domains/character/character_action_guard.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"

#include "domains/systems/calendar.h"
#include "domains/character/effect.h"
#include "domains/items/item_location.h"
#include "domains/items/item_stack.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vehicle_uid.h"
#include <optional>
#include <set>
#include <unordered_set>

#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/map/clzones.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/npc/faction.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/hsv_color.h"
#include "domains/items/item_components.h"
#include "domains/items/item_group.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "activities/player_activity.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/map/submap.h"
#include "domains/dialogue/talker_vehicle.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_palette.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"


#include "domains/vehicles/vehicle_internal.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"

using namespace ccb::internal::vehicle_split;

static const efftype_id effect_pet( "pet" );
static const efftype_id effect_tied( "tied" );

static const proficiency_id proficiency_prof_athlete_basic( "prof_athlete_basic" );
static const proficiency_id proficiency_prof_athlete_expert( "prof_athlete_expert" );
static const proficiency_id proficiency_prof_athlete_master( "prof_athlete_master" );
static const proficiency_id proficiency_prof_boat_pilot( "prof_boat_pilot" );
static const proficiency_id proficiency_prof_driver( "prof_driver" );
static const skill_id skill_swimming( "swimming" );

bool vehicle::player_in_control( const map &here, const Character &p ) const
{
    // Debug switch to prevent vehicles from skidding
    // without having to place the player in them.
    if( tags.count( "IN_CONTROL_OVERRIDE" ) ) {
        return true;
    }

    const optional_vpart_position vp = here.veh_at( p.pos_bub() );
    if( vp && &vp->vehicle() == this && p.body_state().controlling_vehicle ) {
        const int passenger_part = find_passenger_part( p );
        const bool has_animal_ctrl =
            ( vp->part_with_feature( "CONTROL_ANIMAL", true ).has_value() ||
              ( passenger_part >= 0 && part_with_feature( parts[passenger_part].mount_pos3(),
                      "CONTROL_ANIMAL", true ) >= 0 ) ) &&
            ccb::domains::vehicles::fuel::has_engine_type( *this,  fuel_type_animal, false ) &&
            ccb::domains::vehicles::fuel::get_harnessed_animal( *this,  here );
        const bool has_controls =
            vp->avail_part_with_feature( VPFLAG_CONTROLS ).has_value() ||
            ( passenger_part >= 0 && avail_part_with_feature( passenger_part, VPFLAG_CONTROLS ) >= 0 );
        if( has_animal_ctrl || has_controls ) {
            return true;
        }
    }

    return remote_controlled( p );
}

bool vehicle::player_is_driving_this_veh( map *here ) const
{
    // Unfortunate code duplication for tests
    // Debug switch to prevent vehicles from skidding
    // without having to place the player in them.
    if( tags.count( "IN_CONTROL_OVERRIDE" ) ) {
        return true;
    }

    Character *const player_character = world() != nullptr ? world()->primary_character() :
                                        ( here != nullptr && here->world() != nullptr ? here->world()->primary_character() : nullptr );
    // Check if the player is controlling *this* vehicle
    return player_character != nullptr && player_in_control( *here,  *player_character );
}

bool vehicle::remote_controlled( const Character &p ) const
{
    map &here = p.active_map();
    return resolve_remote_vehicle( p, here ) == this;
}

std::vector<int> vehicle::boarded_parts() const
{
    std::vector<int> res;
    for( int idx = 0; idx < static_cast<int>( parts.size() ); ++idx ) {
        const vehicle_part &vp = parts[idx];
        if( !vp.removed && !vp.is_fake && vp.is_available() &&
            vp.has_flag( vp_flag::passenger_flag ) ) {
            res.push_back( idx );
        }
    }
    return res;
}

std::vector<rider_data> vehicle::get_riders() const
{
    std::vector<rider_data> res;
    std::unordered_set<const Creature *> seen_riders;
    for( const int idx : boarded_parts() ) {
        Character *psg = get_passenger( idx );
        if( psg != nullptr && seen_riders.insert( psg ).second ) {
            rider_data r;
            r.prt = idx;
            r.psg = psg;
            res.emplace_back( r );
        }
    }
    creature_tracker *const creatures = world() != nullptr ? world()->creatures() : nullptr;
    if( creatures == nullptr ) {
        return res;
    }
    for( const vpart_reference &vp : get_avail_parts( VPFLAG_BOARDABLE ) ) {
        Creature *rider = creatures->creature_at( vp.pos_abs() );
        if( rider == nullptr || !seen_riders.insert( rider ).second ) {
            continue;
        }
        if( monster *const mon = rider->as_monster() ) {
            const bool allied_rider = mon->friendly != 0 || mon->has_effect( effect_pet ) ||
                                      mon->has_effect( effect_harnessed ) ||
                                      mon->has_effect( effect_tied );
            if( !allied_rider ) {
                continue;
            }
        }
        rider_data r;
        r.prt = vp.part_index();
        r.psg = rider;
        res.emplace_back( r );
    }
    return res;
}

bool vehicle::is_passenger( Character &c ) const
{
    if( !c.body_state().in_vehicle ) {
        return false;
    }
    std::vector<int> psg_parts = boarded_parts();
    for( const int &psg_part : psg_parts ) {
        if( get_passenger( psg_part ) == &c ) {
            return true;
        }
    }
    return false;
}

Character *vehicle::get_passenger( int you ) const
{
    const int orig_you = you;
    if( orig_you < 0 || orig_you >= static_cast<int>( parts.size() ) ||
        world() == nullptr || world()->creatures() == nullptr ) {
        return nullptr;
    }
    if( !parts[orig_you].removed && parts[orig_you].has_flag( vp_flag::passenger_flag ) ) {
        return world()->creatures()->critter_by_id<Character>( parts[orig_you].passenger_id );
    }
    you = part_with_feature( orig_you, VPFLAG_BOARDABLE, false );
    if( you >= 0 && parts[you].has_flag( vp_flag::passenger_flag ) ) {
        return world()->creatures()->critter_by_id<Character>( parts[you].passenger_id );
    }
    if( is_subtile() ) {
        for( const int idx : parts_at_relative( parts[orig_you].mount_pos3(), true, false ) ) {
            if( idx >= 0 && idx < static_cast<int>( parts.size() ) &&
                !parts[idx].removed && parts[idx].has_flag( vp_flag::passenger_flag ) ) {
                return world()->creatures()->critter_by_id<Character>( parts[idx].passenger_id );
            }
        }
        // When querying a specific standable/boardable mount (e.g. co-driver seat),
        // never bleed a passenger seated at a different mount sharing the same world tile.
        if( you >= 0 || can_stand_on_part( orig_you ) ) {
            return nullptr;
        }
        for( const int idx : parts_at_world_tile( parts[orig_you].precalc[0] ) ) {
            if( idx >= 0 && idx < static_cast<int>( parts.size() ) &&
                !parts[idx].removed && parts[idx].has_flag( vp_flag::passenger_flag ) ) {
                return world()->creatures()->critter_by_id<Character>( parts[idx].passenger_id );
            }
        }
    }
    return nullptr;
}

bool vehicle::has_driver( map &here ) const
{
    return get_driver( here );
}

Character *vehicle::get_driver( map &here ) const
{
    for( const int vp : boarded_parts() ) {
        Character *occupant = get_passenger( vp );
        if( occupant && occupant->body_state().controlling_vehicle && !occupant->is_dead_state() &&
            player_in_control( here, *occupant ) ) {
            return occupant;
        }
    }
    // Controls can be installed without a seat. Resolve their occupants through
    // the spatial index instead of treating the local player as an implicit driver or
    // scanning every character for every parked vehicle.
    for( const char *feature : {
             "CONTROLS", "CONTROL_ANIMAL"
         } ) {
        for( const vpart_reference &control : get_avail_parts( feature ) ) {
            Character *occupant = ( world() != nullptr && world()->creatures() != nullptr ) ?
                                  world()->creatures()->creature_at<Character>( control.pos_bub( here ) ) : nullptr;
            if( occupant && occupant->body_state().controlling_vehicle && !occupant->is_dead_state() &&
                player_in_control( here, *occupant ) ) {
                return occupant;
            }
        }
    }
    return nullptr;
}

monster *vehicle::get_monster( const map &here, int p ) const
{
    p = part_with_feature( p, VPFLAG_BOARDABLE, false );
    if( p >= 0 ) {
        return ( world() != nullptr && world()->creatures() != nullptr ) ?
               world()->creatures()->creature_at<monster>( bub_part_pos( here, p ), true ) : nullptr;
    }
    return nullptr;
}

void practice_pilot_proficiencies( Character &p, bool &boating )
{
    if( !p.has_proficiency( proficiency_prof_driver ) && !boating ) {
        p.practice_proficiency( proficiency_prof_driver, 1_seconds );
    }
    if( !p.has_proficiency( proficiency_prof_boat_pilot ) && boating ) {
        p.practice_proficiency( proficiency_prof_boat_pilot, 1_seconds );
    }
}

void practice_athletic_proficiency( Character &p )
{
    const character_action_guard lifetime( p );
    // Perform athletics practice
    p.practice( skill_swimming, 1 );
    if( !lifetime ) {
        return;
    }

    // We are already a master athlete, practice has no effect
    if( p.has_proficiency( proficiency_prof_athlete_master ) ) {
        return;
    }

    // We have no athletic experience
    if( !p.has_proficiency( proficiency_prof_athlete_basic ) ) {
        p.practice_proficiency( proficiency_prof_athlete_basic, 1_seconds );
        return;
    }
    // We know athletics, but aren't an expert yet
    else if( !p.has_proficiency( proficiency_prof_athlete_expert ) ) {
        p.practice_proficiency( proficiency_prof_athlete_expert, 1_seconds );
        return;
    }
    // We're an expert, so lets practice to become a master athlete
    else {
        p.practice_proficiency( proficiency_prof_athlete_master, 1_seconds );
        return;
    }
}

void vehicle::unboard_all( map &here ) const
{
    std::vector < int > bp = boarded_parts();
    for( const int &i : bp ) {
        ccb::domains::maps::unboard_vehicle( here,  bub_part_pos( here, i ) );
    }
}

int vehicle::get_passenger_count( bool hostile ) const
{
    int count = 0;
    const Character *const player_character = world() != nullptr ? world()->primary_avatar() : nullptr;
    if( player_character == nullptr ) {
        return count;
    }
    for( const rider_data &rd : get_riders() ) {
        if( rd.psg->script_actor_kind() == "npc" &&
            ( rd.psg->attitude_perceived_by( *player_character ) == Creature::Attitude::HOSTILE ) ==
            hostile ) {
            count++;
        }
        if( rd.psg->monster_type_id().has_value() &&
            rd.psg->is_hostile_monster_to( *player_character ) == hostile ) {
            count++;
        }
    }
    return count;
}
