/**
* For item damage, durability, degradation, age, rot
*/

#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/character/body_part_set.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "item.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "domains/systems/enums.h"
#include "domains/items/fault.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/generic_factory.h"
#include "domains/game/init.h"
#include "domains/items/item_category.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_transformation.h"
#include "domains/items/itype.h"
#include "domains/map/map.h"
#include "domains/items/material.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/options.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/items/visitable.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/regional_climate.h"
#include "domains/systems/weighted_list.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_world_ops.h"
#include "sim/world/world_runtime.h"


static const item *get_most_rotten_component( const item &craft )
{
    const item *most_rotten = nullptr;
    for( const item_components::type_vector_pair &tvp : craft.components ) {
        if( !ccb::domains::items::goes_bad( tvp.second.front() ) || !tvp.second.front().is_comestible() ) {
            // they're all the same type, so this should be the same for all
            continue;
        }
        for( const item &it : tvp.second ) {
            if( !most_rotten ||
                ccb::domains::items::get_relative_rot( it ) > ccb::domains::items::get_relative_rot( *
                        ( most_rotten ) ) ) {
                most_rotten = &it;
            }
        }
    }
    return most_rotten;
}

static constexpr double ROT_SEED_MASS_MULT = 10.0;
// Against the seed multiplier above, the bad-mass-fraction floor only overtakes the
// weighted blend once the most rotten component is several times worse than the
// going-bad average, i.e. when it is near fully rotten (relative rot above 1.8).
static constexpr double PRESERVE_FLOOR_COEFF = 5.0;

namespace
{
struct component_rot_blend {
    double weighted_rot = 0.0;
    // Mass fraction of going-bad components among all spoiling components.
    double bad_mass_fraction = 0.0;
};
} // namespace

// Mass-weighted average relative rot of spoiling comestible components.  Components
// at or past the going-bad threshold contribute extra weight: microbes from a bad
// piece seed the whole batch, so dilution helps at large scale but a small batch
// with a bad piece stays nearly as bad as that piece.
static std::optional<component_rot_blend> get_mass_weighted_rot( const item &craft )
{
    component_rot_blend blend;
    double total_weight = 0.0;
    double bad_weight = 0.0;
    for( const item_components::type_vector_pair &tvp : craft.components ) {
        if( !ccb::domains::items::goes_bad( tvp.second.front() ) || !tvp.second.front().is_comestible() ) {
            // they're all the same type, so this should be the same for all
            continue;
        }
        for( const item &it : tvp.second ) {
            const double weight = units::to_milligram<int64_t>( it.weight() );
            if( weight <= 0.0 ) {
                continue;
            }
            const bool going_bad = ccb::domains::items::is_going_bad( it );
            const double seed_mult = going_bad ? ROT_SEED_MASS_MULT : 1.0;
            blend.weighted_rot += ccb::domains::items::get_relative_rot( it ) * weight * seed_mult;
            total_weight += weight * seed_mult;
            if( going_bad ) {
                bad_weight += weight;
            }
        }
    }
    if( total_weight <= 0.0 ) {
        return std::nullopt;
    }
    blend.weighted_rot /= total_weight;
    blend.bad_mass_fraction = bad_weight / total_weight;
    return blend;
}

double ccb::domains::items::max_components_relative_rot( const item &item_self )
{
    double max_rot = 0.0;
    for( const item_components::type_vector_pair &tvp : item_self.components ) {
        if( !ccb::domains::items::goes_bad( tvp.second.front() ) || !tvp.second.front().is_comestible() ) {
            // they're all the same type, so this should be the same for all
            continue;
        }
        for( const item &it : tvp.second ) {
            max_rot = std::max( max_rot, ccb::domains::items::get_relative_rot( it ) );
        }
    }
    return max_rot;
}

static time_duration get_shortest_lifespan_from_components( const item &craft )
{
    const item *shortest_lifespan_component = nullptr;
    time_duration shortest_lifespan = 0_turns;
    for( const item_components::type_vector_pair &tvp : craft.components ) {
        if( !ccb::domains::items::goes_bad( tvp.second.front() ) || !tvp.second.front().is_comestible() ) {
            // they're all the same type, so this should be the same for all
            continue;
        }
        for( const item &it : tvp.second ) {
            time_duration lifespan = ccb::domains::items::get_shelf_life( it ) - ccb::domains::items::get_rot(
                                         it );
            if( !shortest_lifespan_component || ( lifespan < shortest_lifespan ) ) {
                shortest_lifespan_component = &it;
                shortest_lifespan = ccb::domains::items::get_shelf_life( *( shortest_lifespan_component ) ) -
                                    ccb::domains::items::get_rot( *( shortest_lifespan_component ) );
            }
        }
    }
    return shortest_lifespan;
}

static bool shelf_life_less_than_each_component( const item &craft )
{
    for( const item_components::type_vector_pair &tvp : craft.components ) {
        if( !ccb::domains::items::goes_bad( tvp.second.front() ) || !tvp.second.front().is_comestible() ) {
            // they're all the same type, so this should be the same for all
            continue;
        }
        for( const item &it : tvp.second ) {
            if( ccb::domains::items::get_shelf_life( it ) < ccb::domains::items::get_shelf_life( craft ) ) {
                return false;
            }
        }
    }
    return true;
}

// Rot inheritance modes:
// 1) Shortest remaining lifespan of the components, used when the result has a lower
//    maximum shelf life than all of its components: a short-lived mix goes bad with
//    its worst part.
// 2) Relative rot of the most rotten component, used otherwise: heavily rotten
//    components can never be turned into fresh long-shelf-life products.
// Cooked results (heated result or non-raw result) blend component rot by mass
// instead, floored at PRESERVE_FLOOR_COEFF times the most rotten component's rot
// scaled by the bad mass fraction: a small batch with a bad piece stays nearly as
// bad as that piece, while large batches dilute it.  The floor only overtakes the
// weighted blend for near fully rotten components, i.e. once the most rotten
// component exceeds the seed multiplier / floor coefficient times the going-bad
// average.
// An explicit "rot_inherit" recipe setting overrides the automatic choice;
// "fresh" skips inheritance entirely so the in-progress craft does not rot.
void ccb::domains::items::inherit_rot_from_components( item & /*item_self*/,  item &it )
{
    rot_inherit_mode mode = rot_inherit_mode::MAX;
    if( it.is_craft() && it.runtime_state().craft_data_ && it.runtime_state().craft_data_->making ) {
        mode = it.runtime_state().craft_data_->making->get_rot_inherit();
    }
    if( mode == rot_inherit_mode::FRESH ) {
        return;
    }

    if( mode == rot_inherit_mode::SHORTEST ) {
        const time_duration shortest_lifespan = get_shortest_lifespan_from_components( it );
        if( shortest_lifespan > 0_turns ) {
            ccb::domains::items::set_rot( it,  std::max( 0_turns,
                                          ccb::domains::items::get_shelf_life( it ) - shortest_lifespan ) );
            return;
        }
        // Fallthrough: all components are rotten
    } else if( mode == rot_inherit_mode::DEFAULT &&
               shelf_life_less_than_each_component( it ) ) {
        const time_duration shortest_lifespan = get_shortest_lifespan_from_components( it );
        if( shortest_lifespan > 0_turns && shortest_lifespan < ccb::domains::items::get_shelf_life( it ) ) {
            ccb::domains::items::set_rot( it,  ccb::domains::items::get_shelf_life( it ) - shortest_lifespan );
            return;
        }
        // Fallthrough: shortest_lifespan <= 0_turns (all components are rotten)
    }

    if( mode == rot_inherit_mode::DEFAULT && it.is_craft() && it.runtime_state().craft_data_ &&
        it.runtime_state().craft_data_->making && !it.runtime_state().craft_data_->disassembly ) {
        const recipe &making = *it.runtime_state().craft_data_->making;
        if( making.hot_result() || making.removes_raw() ) {
            mode = rot_inherit_mode::PRESERVE_BLEND;
        }
    }

    const item *most_rotten = get_most_rotten_component( it );
    const double max_rot = most_rotten ? ccb::domains::items::get_relative_rot( *
                           ( most_rotten ) ) : 0.0;
    switch( mode ) {
        case rot_inherit_mode::SHORTEST:
        case rot_inherit_mode::MAX:
        default:
            if( most_rotten ) {
                ccb::domains::items::set_relative_rot( it,  max_rot, ccb::domains::items::birthday( it ) );
            }
            break;
        case rot_inherit_mode::WEIGHTED:
        case rot_inherit_mode::PRESERVE_BLEND: {
            const std::optional<component_rot_blend> blend = get_mass_weighted_rot( it );
            if( blend ) {
                const double blended = mode == rot_inherit_mode::PRESERVE_BLEND ?
                                       std::max( blend->weighted_rot,
                                                 PRESERVE_FLOOR_COEFF * max_rot *
                                                 blend->bad_mass_fraction ) :
                                       blend->weighted_rot;
                ccb::domains::items::set_relative_rot( it,  blended, ccb::domains::items::birthday( it ) );
            } else if( most_rotten ) {
                ccb::domains::items::set_relative_rot( it,  max_rot, ccb::domains::items::birthday( it ) );
            }
            break;
        }
        case rot_inherit_mode::FRESH:
            break;
    }
}

int item::damage() const
{
    return runtime_state_.damage_;
}

int item::degradation() const
{
    int ret = runtime_state_.degradation_;
    for( fault_id f : faults ) {
        ret += f.obj().degradation_mod();
    }
    return ret;
}

void ccb::domains::items::rand_degradation( item &item_self,
        const ccb::sim::WorldRuntime *world )
{
    if( item_self.type->degrade_increments() == 0 ) {
        return; // likely count_by_charges
    }
    item_self.set_degradation( ccb::sim::random::range( world,  0,
                               item_self.damage() ) * 50.0f / item_self.type->degrade_increments() );
}

int item::damage_level( bool precise ) const
{
    return precise ? runtime_state_.damage_ : type->damage_level( runtime_state_.damage_ );
}

bool ccb::domains::items::activation_success( const item &item_self,
        const ccb::sim::WorldRuntime *world )
{
    // Should be itype::damage_max_ - 1, but for some reason it's private.
    return ccb::sim::random::range( world,  0, 3999 ) - item_self.runtime_state().damage_ >= 0;
}

float ccb::domains::items::damage_adjusted_melee_weapon_damage( const item &item_self,  float value,
        const damage_type_id &dt )
{
    if( item_self.max_damage() == 0 ) {
        return value; // items without a damage range don't have partial damage
    }

    for( fault_id fault : item_self.faults ) {
        for( const std::tuple<int, float, damage_type_id> &damage_mod : fault.obj().melee_damage_mod() ) {
            const damage_type_id dmg_type_of_fault = std::get<2>( damage_mod );
            if( dt == dmg_type_of_fault ) {
                const int damage_added = std::get<0>( damage_mod );
                const float damage_mult = std::get<1>( damage_mod );
                value = ( value + damage_added ) * damage_mult;
            }
        }
    }

    return std::max( 0.0f, value * ( 1.0f - 0.1f * std::max( 0, item_self.damage_level() - 1 ) ) );
}

float ccb::domains::items::damage_adjusted_gun_damage( const item &item_self,  float value )
{
    if( item_self.max_damage() == 0 ) {
        return value; // items without a damage range don't have partial damage
    }
    return value - 2 * std::max( 0, item_self.damage_level() - 1 );
}

float ccb::domains::items::damage_adjusted_armor_resist( const item &item_self,  float value,
        const damage_type_id &dmg_type )
{
    if( item_self.max_damage() == 0 ) {
        return value; // items without a damage range don't have partial damage
    }

    for( fault_id fault : item_self.faults ) {
        for( const std::tuple<int, float, damage_type_id> &damage_mod : fault.obj().armor_mod() ) {
            const damage_type_id dmg_type_of_fault = std::get<2>( damage_mod );
            if( dmg_type == dmg_type_of_fault ) {
                const int damage_added = std::get<0>( damage_mod );
                const float damage_mult = std::get<1>( damage_mod );
                value = ( value + damage_added ) * damage_mult;
            }
        }
    }

    return std::max( 0.0f, value * ( 1.0f - std::max( 0, item_self.damage_level() - 1 ) * 0.125f ) );
}

void item::set_damage( int qty )
{
    const int target_damage = std::clamp( qty, runtime_state_.degradation_, max_damage() );
    const int delta = target_damage - runtime_state_.damage_;
    ccb::domains::items::mod_damage( *this,  delta );
}

void ccb::domains::items::force_set_damage( item &item_self,  int qty )
{
    item_self.runtime_state().damage_ = std::clamp( qty, item_self.runtime_state().degradation_,
                                        item_self.max_damage() );
}

void item::set_degradation( int qty )
{
    if( type->degrade_increments() > 0 ) {
        runtime_state_.degradation_ = std::clamp( qty, 0, max_damage() );
    } else {
        runtime_state_.degradation_ = 0;
    }
    // maybe should use set_damage() instead, but we trust damage is set before the degradation
    ccb::domains::items::force_set_damage( *this,  runtime_state_.damage_ );
}

std::string ccb::domains::items::degradation_symbol( const item &item_self )
{
    const int inc = item_self.max_damage() / 5;
    const int dgr_lvl = item_self.degradation() / ( inc > 0 ? inc : 1 );
    std::string dgr_symbol;

    switch( dgr_lvl ) {
        case 0:
            dgr_symbol = colorize( "\u2588", c_light_green );
            break;
        case 1:
            dgr_symbol = colorize( "\u2587", c_yellow );
            break;
        case 2:
            dgr_symbol = colorize( "\u2585", c_magenta );
            break;
        case 3:
            dgr_symbol = colorize( "\u2583", c_light_red );
            break;
        default:
            dgr_symbol = colorize( "\u2581", c_red );
            break;
    }
    return item_self.type->degrade_increments() == 0 ? "" : dgr_symbol;
}

bool ccb::domains::items::has_fault( const item &item_self,  const fault_id &fault )
{
    return item_self.faults.count( fault );
}

bool ccb::domains::items::has_fault_of_type( const item &item_self,  const std::string &fault_type )
{
    for( const fault_id &f : item_self.faults ) {
        if( f.obj().type() == fault_type ) {
            return true;
        }
    }
    return false;
}

bool ccb::domains::items::has_fault_flag( const item &item_self,  const std::string &searched_flag )
{
    for( const fault_id &fault : item_self.faults ) {
        if( fault->has_flag( searched_flag ) ) {
            return true;
        }
    }
    return false;
}

std::string ccb::domains::items::get_fault_description( const item &item_self,
        const fault_id &f_id )
{
    return string_format( f_id.obj().description(), item_self.type->nname( 1 ) );
}

bool ccb::domains::items::can_have_fault( item &item_self,  const fault_id &f_id )
{
    // f_id fault is not defined in itype
    if( item_self.type->faults.get_specific_weight( f_id ) == 0 ) {
        return false;
    }

    // f_id is blocked by some another fault
    for( const fault_id &faults_of_item : item_self.faults ) {
        for( const fault_id &blocked_fault : faults_of_item.obj().get_block_faults() ) {
            if( f_id == blocked_fault ) {
                return false;
            }
        }
    }

    return true;
}

bool ccb::domains::items::process_decay_in_air( item &item_self,  map &here, Character *carrier,
        const tripoint_bub_ms &pos,
        int max_air_exposure_hours,
        time_duration time_delta )
{
    if( !item_self.has_own_flag( flag_FROZEN ) ) {
        double environment_multiplier = here.is_outside( pos ) ? 2.0 : 1.0;
        time_duration new_air_exposure = time_duration::from_seconds( item_self.item_counter ) + time_delta
                                         *
                                         rng_normal( here.world(),  0.9, 1.1 ) * environment_multiplier;
        if( new_air_exposure >= time_duration::from_hours( max_air_exposure_hours ) ) {
            item_self.type->transform_into.value().transform( carrier, item_self, true );
            return true;
        }
        item_self.item_counter = to_seconds<int>( new_air_exposure );
    }
    return false;
}

static units::temperature adjust_temperature_for_flag( units::temperature temp,
        const temperature_flag flag, const units::temperature base_temp, const bool warn_unknown )
{
    switch( flag ) {
        case temperature_flag::NORMAL:
            return temp;
        case temperature_flag::FRIDGE:
            return std::min( temp, temperatures::fridge );
        case temperature_flag::FREEZER:
            return std::min( temp, temperatures::freezer );
        case temperature_flag::HEATER:
            return std::max( temp, temperatures::normal );
        case temperature_flag::ROOT_CELLAR:
            return base_temp;
        default:
            debugmsg( warn_unknown ? "Temperature flag enum not valid.  Using normal temperature." :
                      "Temperature flag enum not valid.  Using current temperature." );
            return temp;
    }
}

namespace
{

bool process_historical_temperature_rot( item &item_self, float insulation,
        const tripoint_bub_ms &pos, map &here, Character *carrier,
        const temperature_flag flag, float spoil_modifier,
        bool process_rot, bool decays_in_air, int64_t max_air_exposure_hours,
        const time_point now, const time_point thermal_history_start,
        bool carried, time_point &time )
{
    ccb::sim::WorldRuntime *const wr = here.world();
    weather_manager *const wmgr = wr != nullptr ? wr->weather() : nullptr;
    if( wmgr == nullptr || wr == nullptr ) {
        return false;
    }
    const weather_generator &wgen = wmgr->get_cur_weather_gen();
    const unsigned int seed = ccb::domains::game::get_seed( *wr );
    const tripoint_abs_ms location = here.get_abs( pos );
    const std::optional<regional_climate::normals> local_climate = wgen.climate_at( wr, location );

    units::temperature_delta temp_mod = units::from_kelvin_delta( 0 );
    // Toilets and vending machines will try to get the heat radiation and convection during mapgen and segfault.
    if( wr->sim_world() != nullptr && !wr->sim_world()->new_game &&
        !wr->sim_world()->swapping_dimensions ) {
        temp_mod = get_heat_radiation( *wr, pos );
        temp_mod += get_convection_temperature( *wr, pos );
        temp_mod += ccb::domains::maps::get_temperature_mod( here, pos );
    }
    if( carried ) {
        temp_mod += units::from_fahrenheit_delta( 5 ); // body heat increases inventory temperature
    }

    while( now - time > 1_hours ) {
        const bool historical = time < thermal_history_start;
        time_duration time_delta = 1_hours;
        time_point sample_time = time + time_delta;
        if( historical ) {
            // Sample fixed six-hour bands so items share regional weather work.
            constexpr time_duration band = 6_hours;
            const time_duration into_band = ( ( time - calendar::turn_zero ) % band + band ) % band;
            const time_point band_start = time - into_band;
            time_delta = std::min( band - into_band, thermal_history_start - time );
            sample_time = band_start + band / 2;
        }
        time += time_delta;

        units::temperature env_temperature;
        if( pos.z() >= 0 && flag != temperature_flag::ROOT_CELLAR ) {
            env_temperature = historical ? wmgr->get_historical_temperature( location, sample_time ) :
                              wgen.get_weather_temperature( location, sample_time, seed,
                                      &local_climate, wr );
        } else {
            env_temperature = units::from_celsius( wgen.base_temperature );
        }
        env_temperature += temp_mod;
        env_temperature = adjust_temperature_for_flag(
                              env_temperature, flag,
                              units::from_celsius( wgen.base_temperature ), true );

        if( !historical ) {
            ccb::domains::items::calc_temp( item_self, env_temperature, insulation, time_delta );
        }
        item_self.runtime_state().last_temp_check = time;

        if( decays_in_air &&
            ccb::domains::items::process_decay_in_air( item_self, here, carrier, pos,
                    max_air_exposure_hours, time_delta ) ) {
            return true;
        }

        if( process_rot ) {
            ccb::domains::items::calc_rot( item_self, env_temperature, spoil_modifier, time_delta );
            if( ccb::domains::items::has_rotten_away( item_self ) && carrier == nullptr ) {
                return true;
            }
        }
    }
    return false;
}

} // namespace

bool ccb::domains::items::process_temperature_rot( item &item_self,  float insulation,
        const tripoint_bub_ms &pos, map &here,
        Character *carrier, const temperature_flag flag, float spoil_modifier, bool watertight_container )
{
    const time_point now = calendar::now( here.world() );

    // if player debug menu'd the time backward it breaks stuff, just reset the
    // last_temp_check in this case
    if( now - item_self.runtime_state().last_temp_check < 0_turns ) {
        ccb::domains::items::reset_temp_check( item_self, now );
        return false;
    }

    // process temperature and rot at most once every 100_turns (10 min)
    // note we're also gated by item::processing_speed
    time_duration smallest_interval = 10_minutes;
    if( now - item_self.runtime_state().last_temp_check < smallest_interval &&
        units::to_joule_per_gram( item_self.specific_energy ) > 0 ) {
        return false;
    }

    ccb::sim::WorldRuntime *const wr = here.world();
    weather_manager *const wmgr = wr != nullptr ? wr->weather() : nullptr;
    units::temperature temp = wmgr != nullptr ? wmgr->get_temperature( pos ) : temperatures::normal;
    const units::temperature root_cellar_temp =
        wmgr != nullptr ? units::from_celsius( wmgr->get_cur_weather_gen().base_temperature ) : temp;
    temp = adjust_temperature_for_flag( temp, flag, root_cellar_temp, false );

    bool carried = carrier != nullptr;
    // body heat increases inventory temperature by 5 F (2.77 K) and insulation by 50%
    if( carried ) {
        insulation *= 1.5;
        temp += units::from_fahrenheit_delta( 5 );
    }

    time_point time = item_self.runtime_state().last_temp_check;
    const bool process_rot = ccb::domains::items::goes_bad( item_self ) && spoil_modifier != 0;
    const bool decays_in_air = !watertight_container && item_self.has_flag( flag_DECAYS_IN_AIR ) &&
                               item_self.type->transform_into;
    int64_t max_air_exposure_hours = decays_in_air ? ccb::domains::items::get_property_int64_t(
                                         item_self,  "max_air_exposure_hours" ) :
                                     0;

    const time_point thermal_history_start = now - 2_days;
    if( time < thermal_history_start && !process_rot && !decays_in_air ) {
        // Older temperature samples only affect spoilage and air exposure.
        time = thermal_history_start;
        item_self.runtime_state().last_temp_check = time;
    }

    if( now - time > 1_hours ) {
        // This code is for items that were left out of reality bubble for long time
        if( process_historical_temperature_rot(
                item_self, insulation, pos, here, carrier, flag, spoil_modifier,
                process_rot, decays_in_air, max_air_exposure_hours, now,
                thermal_history_start, carried, time ) ) {
            return !decays_in_air || ccb::domains::items::has_rotten_away( item_self );
        }
        if( decays_in_air && item_self.runtime_state().last_temp_check == time &&
            now - time > 1_hours ) {
            return false;
        }
    }

    // Remaining <1 h from above
    // and items that are held near the player
    if( now - time > smallest_interval ) {
        ccb::domains::items::calc_temp( item_self,  temp, insulation, now - time );
        item_self.runtime_state().last_temp_check = now;

        if( decays_in_air &&
            ccb::domains::items::process_decay_in_air( item_self,  here, carrier, pos, max_air_exposure_hours,
                    now - time ) ) {
            return false;
        }

        if( process_rot ) {
            ccb::domains::items::calc_rot( item_self,  temp, spoil_modifier, now - time );
            return ccb::domains::items::has_rotten_away( item_self ) && carrier == nullptr;
        }
    }

    // Just now created items will get here.
    if( units::to_joule_per_gram( item_self.specific_energy ) < 0 ) {
        ccb::domains::items::set_item_temperature( item_self,  temp );
        ccb::domains::items::reset_temp_check( item_self, now );
    }
    return false;
}

bool item::is_filthy() const
{
    return has_flag( flag_FILTHY );
}

time_duration ccb::domains::items::age( const item &item_self, const time_point &now )
{
    return now - ccb::domains::items::birthday( item_self );
}

void ccb::domains::items::set_age( item &item_self,  const time_duration &age,
                                   const time_point &now )
{
    ccb::domains::items::set_birthday( item_self,  now - age );
}

time_point ccb::domains::items::birthday( const item &item_self )
{
    return item_self.runtime_state().bday;
}

void ccb::domains::items::set_birthday( item &item_self,  const time_point &bday )
{
    item_self.runtime_state().bday = std::max( calendar::turn_zero, bday );
}

void rot_spawn_data::load( const JsonObject &jo, bool was_loaded )
{
    optional( jo, was_loaded, "monster", rot_spawn_monster, mtype_id::NULL_ID() );
    optional( jo, was_loaded, "group", rot_spawn_group, mongroup_id::NULL_ID() );
    optional( jo, was_loaded, "chance", rot_spawn_chance );
    optional( jo, was_loaded, "amount", rot_spawn_monster_amount, { 1, 1 } );
}

bool rot_spawn_data::handle_extend( const JsonValue &jv )
{
    JsonObject jo = jv.get_object();
    load( jo, true );
    return true;
}

void rot_spawn_data::deserialize( const JsonObject &jo )
{
    load( jo, false );
}
