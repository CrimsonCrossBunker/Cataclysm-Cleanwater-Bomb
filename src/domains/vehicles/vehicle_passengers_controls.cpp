#include "domains/vehicles/vehicle_control.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"

#include "domains/items/active_item_cache.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/character/effect.h"
#include "domains/systems/global_vars.h"
#include "domains/items/item_location.h"
#include "domains/items/item_stack.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/point.h"
#include "domains/systems/safe_reference.h"
#include "domains/dialogue/talker.h"
#include "domains/map/tileray.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle_uid.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdlib>
#include <list>
#include <memory>
#include <numeric>
#include <optional>
#include <queue>
#include <set>
#include <sstream>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_bitset.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/map/clzones.h"
#include "domains/systems/colony.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/npc/faction.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/hsv_color.h"
#include "domains/items/item_components.h"
#include "domains/items/item_group.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/items/material.h"
#include "domains/systems/math_defines.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/messages.h"
#include "domains/systems/mod_manager.h"
#include "domains/creatures/monster.h"
#include "domains/movement/move_mode.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/submap.h"
#include "domains/dialogue/talker_vehicle.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_palette.h"
#include "domains/vehicles/vehicle_part_location.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/weather_type.h"


#include "domains/vehicles/vehicle_internal.h"
#include "domains/map/map_vehicle_ops.h"

using namespace ccb::internal::vehicle_split;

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
    if( vp && &vp->vehicle() == this &&
        p.body_state().controlling_vehicle &&
        ( ( part_with_feature( vp->mount_pos3(), "CONTROL_ANIMAL", true ) >= 0 &&
            ccb::domains::vehicles::fuel::has_engine_type( *this,  fuel_type_animal, false ) && ccb::domains::vehicles::fuel::get_harnessed_animal( *this,  here ) ) ||
          ( avail_part_with_feature( vp->part_index(), VPFLAG_CONTROLS ) >= 0 ) )
      ) {
        return true;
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
    for( const vpart_reference &vp : get_avail_parts( VPFLAG_BOARDABLE ) ) {
        if( vp.part().has_flag( vp_flag::passenger_flag ) ) {
            res.push_back( static_cast<int>( vp.part_index() ) );
        }
    }
    return res;
}

std::vector<rider_data> vehicle::get_riders() const
{
    std::vector<rider_data> res;
    creature_tracker *const creatures = world() != nullptr ? world()->creatures() : nullptr;
    if( creatures == nullptr ) {
        return res;
    }
    for( const vpart_reference &vp : get_avail_parts( VPFLAG_BOARDABLE ) ) {
        Creature *rider = creatures->creature_at( vp.pos_abs() );
        if( rider ) {
            rider_data r;
            r.prt = vp.part_index();
            r.psg = rider;
            res.emplace_back( r );
        }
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
    you = part_with_feature( you, VPFLAG_BOARDABLE, false );
    if( you >= 0 && parts[you].has_flag( vp_flag::passenger_flag ) &&
        world() != nullptr && world()->creatures() != nullptr ) {
        return world()->creatures()->critter_by_id<Character>( parts[you].passenger_id );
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
