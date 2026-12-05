/**
* For item damage, durability, degradation, age, rot
*/

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "body_part_set.h"
#include "bodypart.h"
#include "cached_options.h"
#include "calendar.h"
#include "character.h"
#include "color.h"
#include "coordinates.h"
#include "damage.h"
#include "debug.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "enums.h"
#include "fault.h"
#include "fire.h"
#include "flag.h"
#include "flexbuffer_json.h"
#include "game_constants.h"
#include "generic_factory.h"
#include "init.h"
#include "item.h"
#include "item_category.h"
#include "item_components.h"
#include "item_contents.h"
#include "item_factory.h"
#include "item_pocket.h"
#include "item_transformation.h"
#include "itype.h"
#include "map.h"
#include "material.h"
#include "messages.h"
#include "mtype.h"
#include "options.h"
#include "recipe.h"
#include "rng.h"
#include "string_formatter.h"
#include "translations.h"
#include "type_id.h"
#include "units.h"
#include "value_ptr.h"
#include "visitable.h"
#include "weather.h"
#include "weather_gen.h"
#include "weighted_list.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_world_ops.h"
#include "sim/world/world_runtime.h"

static const item_category_id item_category_drugs( "drugs" );
static const item_category_id item_category_food( "food" );
static const item_category_id item_category_veh_parts( "veh_parts" );

namespace item_internal
{
static bool goes_bad_temp_cache = false;
static const item *goes_bad_temp_cache_for = nullptr;
static bool goes_bad_cache_fetch()
{
    return goes_bad_temp_cache;
}
static void goes_bad_cache_set( const item *i )
{
    goes_bad_temp_cache = ccb::domains::items::goes_bad( *(i) );
    goes_bad_temp_cache_for = i;
}
static void goes_bad_cache_unset()
{
    goes_bad_temp_cache = false;
    goes_bad_temp_cache_for = nullptr;
}
static bool goes_bad_cache_is_for( const item *i )
{
    return goes_bad_temp_cache_for == i;
}

namespace
{
struct scoped_goes_bad_cache {
    explicit scoped_goes_bad_cache( item *i ) {
        goes_bad_cache_set( i );
    }
    ~scoped_goes_bad_cache() {
        goes_bad_cache_unset();
    }
};
} // namespace
} // namespace item_internal

static const item *get_most_rotten_component( const item &craft )
{
    const item *most_rotten = nullptr;
    for( const item_components::type_vector_pair &tvp : craft.components ) {
        if( !ccb::domains::items::goes_bad( tvp.second.front() ) || !tvp.second.front().is_comestible() ) {
            // they're all the same type, so this should be the same for all
            continue;
        }
        for( const item &it : tvp.second ) {
            if( !most_rotten || ccb::domains::items::get_relative_rot( it ) > ccb::domains::items::get_relative_rot( *(most_rotten) ) ) {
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
            time_duration lifespan = ccb::domains::items::get_shelf_life( it ) - ccb::domains::items::get_rot( it );
            if( !shortest_lifespan_component || ( lifespan < shortest_lifespan ) ) {
                shortest_lifespan_component = &it;
                shortest_lifespan = ccb::domains::items::get_shelf_life( *(shortest_lifespan_component) ) -
                                    ccb::domains::items::get_rot( *(shortest_lifespan_component) );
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
            ccb::domains::items::set_rot( it,  std::max( 0_turns, ccb::domains::items::get_shelf_life( it ) - shortest_lifespan ) );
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
    const double max_rot = most_rotten ? ccb::domains::items::get_relative_rot( *(most_rotten) ) : 0.0;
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

float ccb::domains::items::damage_adjusted_melee_weapon_damage( const item &item_self,  float value, const damage_type_id &dt )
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

float ccb::domains::items::damage_adjusted_armor_resist( const item &item_self,  float value, const damage_type_id &dmg_type )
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
    item_self.runtime_state().damage_ = std::clamp( qty, item_self.runtime_state().degradation_, item_self.max_damage() );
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

std::string ccb::domains::items::get_fault_description( const item &item_self,  const fault_id &f_id )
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

namespace
{
constexpr float FAULT_RATE_UNBREAKABLE = 0.25f;
constexpr float FAULT_RATE_STURDY = 0.5f;
constexpr float FAULT_RATE_FRAGILE_MELEE = 1.25f;
constexpr float DURABLE_DAMAGE_MULT = 0.25f;

float fault_rate_multiplier( const item &it )
{
    float protective = 1.0f;
    float adverse = 1.0f;
    if( it.has_flag( flag_UNBREAKABLE ) || it.has_flag( flag_UNBREAKABLE_MELEE ) ) {
        protective = std::min( protective, FAULT_RATE_UNBREAKABLE );
    }
    if( it.has_flag( flag_STURDY ) || it.has_flag( flag_DURABLE_MELEE ) ||
        it.has_flag( flag_DURABLE ) ) {
        protective = std::min( protective, FAULT_RATE_STURDY );
    }
    if( it.has_flag( flag_FRAGILE_MELEE ) ) {
        adverse = std::max( adverse, FAULT_RATE_FRAGILE_MELEE );
    }
    return protective * adverse;
}
} // namespace

bool ccb::domains::items::set_fault( item &item_self,  const fault_id &f_id, bool force,
                                     const Character *holder,
                                     bool skip_rate_mult, const ccb::sim::WorldRuntime *world )
{
    const ccb::sim::WorldRuntime *effective_world = holder != nullptr ? holder->world() : world;
    if( !force && !ccb::domains::items::can_have_fault( item_self,  f_id ) ) {
        return false;
    }
    if( !skip_rate_mult ) {
        const float mult = fault_rate_multiplier( item_self );
        if( mult < 1.0f && !ccb::sim::random::ratio( effective_world, mult, 1.0 ) ) {
            return false;
        }
    }

    // if f_id fault blocks fault A, we should remove fault A before applying fault f_id
    // can't have chipped blade if the blade is gone
    for( const fault_id &f_blocked : f_id.obj().get_block_faults() ) {
        ccb::domains::items::remove_fault( item_self,  f_blocked );
    }

    if( holder != nullptr && holder->has_item( item_self ) ) {
        const std::string raw = f_id.obj().message();
        if( !raw.empty() ) {
            holder->add_msg_if_player( m_bad, string_format( raw, item_self.tname() ) );
        }
    }

    item_self.faults.insert( f_id );
    ccb::domains::items::mod_damage( item_self,  f_id->instant_damage(), holder );
    return true;
}

void ccb::domains::items::set_random_fault_of_type( item &item_self,  const std::string &fault_type,
        bool force,
        const Character *holder, bool skip_rate_mult, const ccb::sim::WorldRuntime *world )
{
    const ccb::sim::WorldRuntime *effective_world = holder != nullptr ? holder->world() : world;
    if( force ) {
        ccb::domains::items::set_fault( item_self,  random_entry( effective_world,
                                        faults::all_of_type( fault_type ) ), true, holder,
                                        skip_rate_mult, effective_world );
        return;
    }

    weighted_int_list<fault_id> faults_by_type;
    // Fresh items (damage_level 0, e.g. crafting defect rolls) draw from the full
    // pool; higher severities unlock as the item takes further damage.
    const int lvl = item_self.damage_level();
    fault_severity max_allowed = fault_severity::critical;
    if( lvl == 1 ) {
        max_allowed = fault_severity::minor;
    } else if( lvl == 2 ) {
        max_allowed = fault_severity::major;
    }
    for( const std::pair<fault_id, int> &f : item_self.type->faults ) {
        if( f.first.obj().type() == fault_type && ccb::domains::items::can_have_fault( item_self,  f.first ) &&
            f.first->severity() <= max_allowed ) {
            faults_by_type.add( f.first, f.second );
        }

    }

    if( !faults_by_type.empty() ) {
        ccb::domains::items::set_fault( item_self,
                                        *faults_by_type.pick( ccb::sim::random::bits( effective_world ) ), force, holder, skip_rate_mult );
    }

}

bool ccb::domains::items::remove_fault( item &item_self,  const fault_id &fault_id )
{
    size_t count = item_self.faults.size();
    item_self.faults.erase( fault_id );
    return count != item_self.faults.size();
}

void ccb::domains::items::remove_single_fault_of_type( item &item_self,  const std::string &fault_type )
{
    for( const fault_id f : item_self.faults ) {
        if( f.obj().type() == fault_type ) {
            item_self.faults.erase( f );
            return;
        }
    }
}

bool ccb::domains::items::goes_bad( const item &item_self )
{
    if( item_internal::goes_bad_cache_is_for( (&item_self) ) ) {
        return item_internal::goes_bad_cache_fetch();
    }
    if( item_self.has_flag( flag_PROCESSING ) ) {
        return false;
    }
    if( item_self.is_corpse() ) {
        // Corpses rot only if they are made of rotting materials
        // They also only rot if they are not dormant
        if( item_self.runtime_state().corpse_ptr()->has_flag( mon_flag_DORMANT ) ) {
            return false;
        }
        return ccb::domains::items::made_of_any( item_self,  materials::get_rotting() );
    }
    return item_self.is_comestible() && item_self.get_comestible()->spoils != 0_turns;
}

time_duration ccb::domains::items::get_shelf_life( const item &item_self )
{
    if( ccb::domains::items::goes_bad( item_self ) ) {
        if( item_self.is_comestible() ) {
            return item_self.get_comestible()->spoils;
        } else if( item_self.is_corpse() ) {
            return 24_hours;
        }
    }
    return 0_turns;
}

double ccb::domains::items::get_relative_rot( const item &item_self )
{
    if( ccb::domains::items::goes_bad( item_self ) ) {
        return item_self.runtime_state().rot / ccb::domains::items::get_shelf_life( item_self );
    }
    return 0;
}

void ccb::domains::items::set_relative_rot( item &item_self,  double val, const time_point &now )
{
    if( ccb::domains::items::goes_bad( item_self ) ) {
        item_self.runtime_state().rot = ccb::domains::items::get_shelf_life( item_self ) * val;
        // calc_rot uses last_temp_check (when it's not turn_zero) instead of bday.
        // this makes sure the rotting starts from now, not from bday.
        // if this item is the result of smoking or milling don't do this, we want to start from bday.
        if( !item_self.has_flag( flag_PROCESSING_RESULT ) ) {
            item_self.runtime_state().last_temp_check = now;
        }
    }
}

void ccb::domains::items::set_rot( item &item_self,  time_duration val )
{
    item_self.runtime_state().rot = val;
}

void ccb::domains::items::randomize_rot( item &item_self, const time_point &now,
        const ccb::sim::WorldRuntime *world )
{
    if( item_self.is_comestible() && item_self.get_comestible()->spoils > 0_turns ) {
        const time_duration age_from_zero = now - calendar::start_of_cataclysm;
        const time_duration cap = ccb::domains::items::get_shelf_life( item_self ) * 2;
        time_duration base_rot = std::min( age_from_zero, cap );
        const double x_input = rng_float( world,  0.0, 1.0 );
        const double k_rot = ( 1.0 - x_input ) / ( 1.0 + 2.0 * x_input );
        time_duration extra = ccb::domains::items::get_shelf_life( item_self ) * 0.25 * k_rot;
        ccb::domains::items::set_rot( item_self,  std::min( base_rot + extra, cap ) );
        // Applied historical rot up to now, future rot calculations should
        // continue from the current turn (unless this is a processing result).
        if( !item_self.has_flag( flag_PROCESSING_RESULT ) ) {
            item_self.runtime_state().last_temp_check = now;
        }
    }

    for( item_pocket *pocket : item_self.get_contents().get_container_pockets() ) {
        if( pocket->spoil_multiplier() > 0.0f ) {
            for( item *subitem : pocket->all_items_top() ) {
                ccb::domains::items::randomize_rot( *( subitem ), now, world );
            }
        }
    }
}

int ccb::domains::items::spoilage_sort_order( const item &item_self,
        const float base_spoil_multiplier )
{
    int bottom = std::numeric_limits<int>::max();

    bool any_goes_bad = false;
    time_duration min_spoil_time = calendar::INDEFINITELY_LONG_DURATION;
    item_self.visit_items( [&]( item * const node, item * const parent ) {
        if( node && ccb::domains::items::goes_bad( *( node ) ) ) {
            float spoil_multiplier = base_spoil_multiplier;
            if( parent ) {
                const item_pocket *const parent_pocket = ccb::domains::items::contained_where( *( parent ),
                        *node );
                if( parent_pocket ) {
                    spoil_multiplier *= parent_pocket->spoil_multiplier();
                }
            }
            if( spoil_multiplier > 0.0f ) {
                time_duration remaining_shelf_life = ccb::domains::items::get_shelf_life( *
                                                     ( node ) ) - node->runtime_state().rot;
                if( !any_goes_bad || min_spoil_time * spoil_multiplier > remaining_shelf_life ) {
                    any_goes_bad = true;
                    min_spoil_time = remaining_shelf_life / spoil_multiplier;
                }
            }
        }
        return VisitResponse::NEXT;
    } );
    if( any_goes_bad ) {
        return to_turns<int>( min_spoil_time );
    }

    if( item_self.get_comestible() ) {
        if( ccb::domains::items::get_category_shallow( item_self ).get_id() == item_category_food ) {
            return bottom - 3;
        } else if( ccb::domains::items::get_category_shallow( item_self ).get_id() == item_category_drugs ) {
            return bottom - 2;
        } else {
            return bottom - 1;
        }
    }
    return bottom;
}

/**
 * Food decay calculation.
 * Calculate how much food rots per hour, based on 3600 rot/hour at 65 F (18.3 C).
 * Rate of rot doubles every 16 F (~8.8888 C) increase in temperature
 * Rate of rot halves every 16 F decrease in temperature
 * Rot maxes out at 105 F
 * Above 105°F, rate of rot halve every 8°F (~4.4444°C) increase in temperature
 * Above 145°F (63°C), the rate of rot decreases to ~636 rot/hour
 * Rot stops below 32 F (0C)
 */
float ccb::domains::items::calc_hourly_rotpoints_at_temp( const item &item_self,  const units::temperature &temp )
{
    const units::temperature dropoff = units::from_fahrenheit( 38 ); // F, ~3 C
    const float max_rot_temp = 105; // F, ~41 C, Maximum rotting rate is at this temperature
    const float safe_temp = 145; // F, ~63 C, threshold above which rot is severely slowed

    // Cryogenic rot is much simpler, rot simply idicates how many turns the item might survive outside of cryogenic storage, so they rot as if temperature was 65F.
    if( item_self.has_flag( flag_CRYOGENIC_ROT ) && temp > units::from_fahrenheit( -320 ) ) {
        return 3600.f;
    }
    if( temp <= temperatures::freezing ) {
        return 0.f;
    } else if( temp < dropoff ) {
        // ditch our fancy equation and do a linear approach to 0 rot from 38 F (3 C) -> 32 F (0 C)
        return 600.f * std::exp2( -27.f / 16.f ) * ( units::to_fahrenheit( temp ) - units::to_fahrenheit(
                    temperatures::freezing ) );
    } else if( temp < units::from_fahrenheit( max_rot_temp ) ) {
        // Exponential progress from 38 F (3 C) to 105 F (41 C)
        // Max rot from 105 F (41 C) is approximately 20364.67 rot/hour
        return 3600.f * std::exp2( ( units::to_fahrenheit( temp ) - 65.f ) / 16.f );
    } else {
        // Exponential decay from 105 F to 145 F
        // Rate halves every 8 F (~4.44 C) above 105 F, min approach 636 rot/hour
        // Constant very slowly rot from 145 F (63 C) upwards.
        const float capped_temp = std::min( units::to_fahrenheit( temp ), safe_temp );
        return 3600.f * std::exp2( ( max_rot_temp - 65.f ) / 16.f
                                   - ( capped_temp - max_rot_temp ) / 8.f );
    }
}

void ccb::domains::items::calc_rot( item &item_self,  units::temperature temp, const float spoil_modifier,
                     const time_duration &time_delta )
{
    // Avoid needlessly calculating already rotten things.  Corpses should
    // always rot away and food rots away at twice the shelf life.  If the food
    // is in a sealed container they won't rot away, this avoids needlessly
    // calculating their rot in that case.
    if( !item_self.is_corpse() && ccb::domains::items::get_relative_rot( item_self ) > 2.0 ) {
        return;
    }

    if( item_self.has_own_flag( flag_FROZEN ) ) {
        return;
    }

    // rot modifier
    float factor = spoil_modifier;
    if( item_self.is_corpse() && item_self.has_flag( flag_FIELD_DRESS ) ) {
        factor *= 0.75;
    }
    if( item_self.has_own_flag( flag_MUSHY ) ) {
        factor *= 3.0;
    }
    // Food irradiation can quadruple the shelf life.
    // "Shelf life of ground beef patties treated by gamma radiation":
    // > Beef patties treated at 1.0 and 3.0 kGy [spoiled] by day 14 and 21, ...
    // > patties treated at 5.0 kGy did not spoil until 42 days.
    // > The nonirradiated control samples for both batches of ground beef spoiled within 7 days
    // We get 0.5, 0.33, and 0.167. 0.25 seems reasonable for irradiation
    if( item_self.has_own_flag( flag_IRRADIATED ) ) {
        factor *= 0.25;
    }

    if( item_self.has_own_flag( flag_COLD ) ) {
        temp = std::min( temperatures::fridge, temp );
    }

    item_self.runtime_state().rot += factor * time_delta / 1_seconds * ccb::domains::items::calc_hourly_rotpoints_at_temp( item_self,  temp ) * 1_turns /
           ( 1_hours / 1_seconds );
}

double ccb::domains::items::get_relative_rot_after( const item &item_self,  const units::temperature temp,
                                     const float spoil_modifier,
                                     const time_duration &time_delta )
{
    item simulated = item_self;
    ccb::domains::items::calc_rot( simulated,  temp, spoil_modifier, time_delta );
    return ccb::domains::items::get_relative_rot( simulated );
}

void ccb::domains::items::calc_rot_while_processing( item &item_self,  time_duration processing_duration )
{
    if( !item_self.has_own_flag( flag_PROCESSING ) ) {
        debugmsg( "calc_rot_while_processing called on non smoking item: %s", item_self.tname() );
        return;
    }

    // Apply no rot or temperature while smoking
    item_self.runtime_state().last_temp_check += processing_duration;
}

bool ccb::domains::items::process_decay_in_air( item &item_self,  map &here, Character *carrier, const tripoint_bub_ms &pos,
                                 int max_air_exposure_hours,
                                 time_duration time_delta )
{
    if( !item_self.has_own_flag( flag_FROZEN ) ) {
        double environment_multiplier = here.is_outside( pos ) ? 2.0 : 1.0;
        time_duration new_air_exposure = time_duration::from_seconds( item_self.item_counter ) + time_delta *
                                         rng_normal( here.world(),  0.9, 1.1 ) * environment_multiplier;
        if( new_air_exposure >= time_duration::from_hours( max_air_exposure_hours ) ) {
            item_self.type->transform_into.value().transform( carrier, item_self, true );
            return true;
        }
        item_self.item_counter = to_seconds<int>( new_air_exposure );
    }
    return false;
}

#if defined(_MSC_VER)
    // Deal with MSVC compiler bug (#17791, #17958)
    #pragma optimize( "", off )
#endif

bool ccb::domains::items::damage_type_can_damage_items( const item & /*item_self*/,  const damage_type_id &dmg_type )
{
    return dmg_type->physical;
}

template<typename bodypart_target>
float ccb::domains::items::resist( const item &item_self,  const damage_type_id &dmg_type,
                                   const bool to_self,
                                   const bodypart_target &bp,
                                   const int resist_value, const ccb::sim::WorldRuntime *world )
{
    if( item_self.is_null() ) {
        return 0.0f;
    }

    if( dmg_type.is_null() ) {
        return 0.0f;
    }

    if( !dmg_type.is_valid() ) {
        debugmsg( "Invalid damage type: %d", dmg_type.c_str() );
        return 0.0f;
    }

    // Implicit item damage immunity for damage types listed prior to bash
    // Acid/fire immunity would be handled in _environmental_resist, but there are more
    // dmg types that do not affect items such as PURE/COLD etc..
    if( to_self && !ccb::domains::items::damage_type_can_damage_items( item_self,  dmg_type ) ) {
        return std::numeric_limits<float>::max();
    }

    const bool bp_null = bp == bodypart_target();
    const std::vector<const part_material *> &armor_mats = ccb::domains::items::armor_made_of(
                item_self, bp );
    const float avg_thickness = bp_null ? ccb::domains::items::get_thickness(
                                    item_self ) : ccb::domains::items::get_thickness( item_self, bp );
    return ccb::domains::items::_resist( item_self,  dmg_type, to_self, resist_value, bp_null,
                                         armor_mats, avg_thickness, world );
}
template float ccb::domains::items::resist<bodypart_id>( const item &item_self,
        const damage_type_id &dmg_type,
        const bool to_self, const bodypart_id &bp, const int resist_value,
        const ccb::sim::WorldRuntime *world );
template float ccb::domains::items::resist<sub_bodypart_id>( const item &item_self,
        const damage_type_id &dmg_type,
        const bool to_self, const sub_bodypart_id &bp, const int resist_value,
        const ccb::sim::WorldRuntime *world );

float ccb::domains::items::_resist( const item &item_self,  const damage_type_id &dmg_type,
                                    bool to_self, int resist_value,
                                    const bool bp_null,
                                    const std::vector<const part_material *> &armor_mats,
                                    const float avg_thickness, const ccb::sim::WorldRuntime *world )
{
    if( dmg_type->env ) {
        return ccb::domains::items::_environmental_resist( item_self,  dmg_type, to_self, resist_value, bp_null, armor_mats );
    }

    std::optional<std::pair<damage_type_id, float>> derived;
    if( !dmg_type->derived_from.first.is_null() ) {
        derived = dmg_type->derived_from;
    }

    float resist = 0.0f;
    float mod = ccb::domains::items::get_clothing_mod_val_for_damage_type( item_self,  dmg_type );

    const float damage_scale = ccb::domains::items::damage_adjusted_armor_resist( item_self,  1.0f, dmg_type );

    if( !bp_null ) {
        // If we have armour portion materials for this body part, use that instead
        if( !armor_mats.empty() ) {
            for( const part_material *m : armor_mats ) {
                // only count the material if it's hit

                // if roll is -1 each material is rolled at this point individually
                int internal_roll;
                resist_value < 0 ? internal_roll = ccb::sim::random::range( world,  0,
                                                   99 ) : internal_roll = resist_value;
                if( internal_roll < m->cover ) {
                    float tmp_add = 0.f;
                    if( derived.has_value() && !m->id->has_dedicated_resist( dmg_type ) ) {
                        tmp_add = m->id->resist( derived->first ) * m->thickness * derived->second;
                    } else {
                        tmp_add = m->id->resist( dmg_type ) * m->thickness;
                    }
                    resist += tmp_add;
                }
            }
            return ( resist + mod ) * damage_scale;
        }
    }

    // base resistance
    const std::map<material_id, int> mats = item_self.made_of();
    if( !mats.empty() ) {
        const int total = item_self.type->mat_portion_total == 0 ? 1 : item_self.type->mat_portion_total;
        for( const auto &m : mats ) {
            float tmp_add = 0.f;
            if( derived.has_value() && !m.first->has_dedicated_resist( dmg_type ) ) {
                tmp_add = m.first->resist( derived->first ) * m.second * derived->second;
            } else {
                tmp_add = m.first->resist( dmg_type ) * m.second;
            }
            resist += tmp_add;
        }
        // Average based portion of materials
        resist /= total;
    }

    return ( resist * avg_thickness + mod ) * damage_scale;
}

float ccb::domains::items::_environmental_resist( const item &item_self,  const damage_type_id &dmg_type, const bool to_self,
                                   int base_env_resist,
                                   const bool bp_null,
                                   const std::vector<const part_material *> &armor_mats )
{
    if( to_self ) {
        // Currently no items are damaged by acid, and fire is handled elsewhere
        return std::numeric_limits<float>::max();
    }

    std::optional<std::pair<damage_type_id, float>> derived;
    if( !dmg_type->derived_from.first.is_null() ) {
        derived = dmg_type->derived_from;
    }

    float resist = 0.0f;
    float mod = ccb::domains::items::get_clothing_mod_val_for_damage_type( item_self,  dmg_type );

    if( !bp_null ) {
        // If we have armour portion materials for this body part, use that instead
        if( !armor_mats.empty() ) {
            for( const part_material *m : armor_mats ) {
                float tmp_add = 0.f;
                if( derived.has_value() && !m->id->has_dedicated_resist( dmg_type ) ) {
                    tmp_add = m->id->resist( derived->first ) * m->cover * 0.01f * derived->second;
                } else {
                    tmp_add = m->id->resist( dmg_type ) * m->cover * 0.01f;
                }
                resist += tmp_add;
            }
            const int env = ccb::domains::items::get_env_resist( item_self,  base_env_resist );
            if( env < 10 ) {
                resist *= env / 10.0f;
            }
        }
        return resist + mod;
    }

    const std::map<material_id, int> mats = item_self.made_of();
    if( !mats.empty() ) {
        const int total = item_self.type->mat_portion_total == 0 ? 1 : item_self.type->mat_portion_total;
        // Not sure why cut and bash get an armor thickness bonus but acid/fire doesn't,
        // but such is the way of the code.
        for( const auto &m : mats ) {
            float tmp_add = 0.f;
            if( derived.has_value() && !m.first->has_dedicated_resist( dmg_type ) ) {
                tmp_add = m.first->resist( derived->first ) * m.second * derived->second;
            } else {
                tmp_add = m.first->resist( dmg_type ) * m.second;
            }
            resist += tmp_add;
        }
        // Average based portion of materials
        resist /= total;
    }

    const int env = ccb::domains::items::get_env_resist( item_self,  base_env_resist );
    if( env < 10 ) {
        // Low env protection means it doesn't prevent acid seeping in.
        resist *= env / 10.0f;
    }

    return resist + mod;
}

#if defined(_MSC_VER)
    #pragma optimize( "", on )
#endif

int item::max_damage() const
{
    return type->damage_max();
}

float ccb::domains::items::get_relative_health( const item &item_self )
{
    const int max_dmg = item_self.max_damage();
    if( max_dmg == 0 ) { // count_by_charges items
        return 1.0f;
    }
    return 1.0f - static_cast<float>( item_self.damage() ) / max_dmg;
}

static int get_degrade_amount( const item &it, int dmgNow_, int dmgPrev )
{
    const int max_dmg = it.max_damage();
    const int degrade_increments = it.type->degrade_increments();
    if( max_dmg == 0 || degrade_increments == 0 ) {
        return 0; // count by charges
    }
    const int facNow_ = dmgNow_ == 0 ? -1 : ( dmgNow_ - 1 ) * 5 / max_dmg;
    const int facPrev = dmgPrev == 0 ? -1 : ( dmgPrev - 1 ) * 5 / max_dmg;

    return std::max( facNow_ - facPrev, 0 ) * max_dmg / degrade_increments;
}

bool ccb::domains::items::mod_damage( item &item_self,  int qty, const Character *holder )
{
    if( item_self.has_flag( flag_UNBREAKABLE ) ) {
        return false;
    }
    if( item_self.has_flag( flag_DURABLE ) && qty > 0 ) {
        qty = std::max( static_cast<int>( qty * DURABLE_DAMAGE_MULT ), 1 );
    }
    if( item_self.max_damage() == 0 ) {
        // Items with no damage range (ammo, liquid/gas comestibles) lose units
        // when damaged instead of accumulating damage. Stackable resources have
        // a real damage range and fall through to the normal damage path below,
        // so the whole stack shares a single damage value.
        item_self.charges -= std::min( item_self.type->stack_size * qty / itype::damage_scale, item_self.charges );
        const bool destroy = item_self.charges == 0;
        return destroy; // return destroy = true if no charges
    } else {
        const int dmg_before = item_self.runtime_state().damage_;
        const bool destroy = ( item_self.runtime_state().damage_ + qty ) > item_self.max_damage();
        ccb::domains::items::force_set_damage( item_self,  item_self.runtime_state().damage_ + qty );
        if( item_self.runtime_state().damage_ != dmg_before ) {
        }

        if( qty > 0 && !destroy &&
            ( ccb::domains::items::get_category_shallow( item_self ).get_id() != item_category_veh_parts ||
              options_manager::get_option<bool>(
                  holder != nullptr && holder->world() != nullptr ? holder->world()->options() :
                  DynamicDataLoader::get_instance().options(),
                  "VEHICLE_DEGRADATION_WHEN_DAMAGE" ) ) ) { // apply automatic degradation
            item_self.set_degradation( item_self.runtime_state().degradation_ + get_degrade_amount( item_self,
                    item_self.runtime_state().damage_, dmg_before ) );
        }

        // TODO: think about better way to telling the game what faults should be applied when
        if( qty > 0 ) {
            for( int i = 0; i < qty; i += itype::damage_scale ) {
                ccb::domains::items::set_random_fault_of_type( item_self,  "mechanical_damage", false, holder,
                        false,
                        holder != nullptr ? holder->world() : nullptr );
            }
        }

        return destroy;
    }
}

bool ccb::domains::items::inc_damage( item &item_self,  const Character *holder )
{
    return ccb::domains::items::mod_damage( item_self,  itype::damage_scale, holder );
}

int ccb::domains::items::repairable_levels( const item &item_self )
{
    const int levels = item_self.type->damage_level( item_self.runtime_state().damage_ ) - item_self.type->damage_level( item_self.runtime_state().degradation_ );

    return levels > 0
           ? levels                    // full integer levels of damage
           : item_self.damage() > item_self.degradation(); // partial level of damage can still be repaired
}

item::armor_status ccb::domains::items::damage_armor_durability( item &item_self,  damage_unit &du, damage_unit &premitigated,
        const bodypart_id &bp,
        double enchant_multiplier,
        const Character *holder )
{
    //Energy shields aren't damaged by attacks but do get their health variable reduced.  They are also only
    //damaged by the damage types they actually protect against.
    if( item_self.has_var( "ENERGY_SHIELD_HP" ) && ccb::domains::items::resist( item_self,  du.type, false, bp ) > 0.0f ) {
        double shield_hp = item_self.get_var( "ENERGY_SHIELD_HP", 0.0 );
        shield_hp -= premitigated.amount;
        item_self.set_var( "ENERGY_SHIELD_HP", shield_hp );
        if( shield_hp > 0 ) {
            return item::armor_status::UNDAMAGED;
        } else {
            //Shields deliberately ignore the enchantment multiplier, as the health mechanic wouldn't make sense otherwise.
            ccb::domains::items::mod_damage( item_self,  itype::damage_scale * 6, holder );
            return item::armor_status::DESTROYED;
        }
    }

    if( item_self.has_flag( flag_UNBREAKABLE ) || enchant_multiplier <= 0.0f ) {
        return item::armor_status::UNDAMAGED;
    }

    // We want armor's own resistance to this type, not the resistance it grants
    double armors_own_resist = ccb::domains::items::resist( item_self,  du.type, true, bp );
    if( armors_own_resist > 1000.0 ) {
        // This is some weird type that doesn't damage armors
        return item::armor_status::UNDAMAGED;
    }
    /*
    * Armor damage chance is calculated using the logistics function.
    *  No matter the damage dealt, an armor piece has at most 80% chance of being damaged.
    *  Chance of damage is 40% when the premitigation damage is equal to armor*1.333
    *  Sturdy items will not take damage if premitigation damage isn't higher than armor*1.333.
    *
    *  Non fragile items are considered to always have at least 10 points of armor, this is to prevent
    *  regular clothes from exploding into ribbons whenever you get punched.
    *
    *  Fragile items have a smaller growth rate for damage chance (k) and are more likely to be damaged
    *  even at low damage absorbed.
    */
    armors_own_resist = item_self.has_flag( flag_FRAGILE ) ? armors_own_resist * 0.6666 : std::max( 10.0,
                        armors_own_resist * 1.3333 );
    double k = item_self.has_flag( flag_FRAGILE ) ? 0.1 : 1.0;
    double damage_chance = 0.8 / ( 1.0 + std::exp( -k * ( premitigated.amount - armors_own_resist ) ) )
                           * enchant_multiplier;

    // Scale chance of article taking damage based on the number of parts it covers.
    // This represents large articles being able to take more punishment
    // before becoming ineffective or being destroyed
    if( !item_self.has_flag( flag_FRAGILE ) ) {
        damage_chance = damage_chance / ccb::domains::items::get_covered_body_parts( item_self ).count();
    }
    add_msg_debug( debugmode::DF_CREATURE, "Chance to degrade armor %s: %.2f%%",
                   item_self.tname(), damage_chance * 100.0 );
    if( item_self.has_flag( flag_STURDY ) && premitigated.amount < armors_own_resist ) {
        return item::armor_status::UNDAMAGED;
    } else if( ccb::sim::random::ratio( ( holder != nullptr ? holder->world() : nullptr ),
                                        damage_chance, 1.0 ) ) {
        return ccb::domains::items::mod_damage( item_self,  itype::damage_scale * enchant_multiplier,
                                                holder ) ? item::armor_status::DESTROYED :
               item::armor_status::DAMAGED;
    }
    return item::armor_status::UNDAMAGED;
}


item::armor_status ccb::domains::items::damage_armor_transforms( const item &item_self,
        damage_unit &du, double enchant_multiplier,
        const ccb::sim::WorldRuntime *world )
{
    if( enchant_multiplier <= 0.0f ) {
        return item::armor_status::UNDAMAGED;
    }

    // We want armor's own resistance to this type, not the resistance it grants
    const float armors_own_resist = ccb::domains::items::resist( item_self,  du.type, true,
                                    bodypart_id(), 0, world );

    // to avoid dumb chip damage plates shouldn't ever transform if they take less than
    // 20% of their protection in damage
    if( du.amount / armors_own_resist < 0.2f ) {
        return item::armor_status::UNDAMAGED;
    }

    // plates are rated to survive 3 shots at the caliber they protect
    // linearly scale off the scale value to find the chance it breaks
    float break_chance = 33.3f * ( du.amount / armors_own_resist ) * enchant_multiplier;

    float roll_to_break = rng_float( world,  0.0, 100.0 );

    if( roll_to_break < break_chance ) {
        //the plate is broken
        return item::armor_status::TRANSFORMED;
    }
    return item::armor_status::UNDAMAGED;
}

std::string ccb::domains::items::damage_indicator( const item &item_self )
{
    return cata::options::damage_indicators[item_self.damage_level()];
}

std::string ccb::domains::items::durability_indicator( const item &item_self,  bool include_intact )
{
    const std::string item_health_option = options_manager::get_option<std::string>(
            DynamicDataLoader::get_instance().options(), "ITEM_HEALTH" );
    const bool show_bars_only = item_health_option == "bars";
    const bool show_description_only = item_health_option == "descriptions";
    const bool show_both = item_health_option == "both";
    const bool show_bars = show_both || show_bars_only;
    const bool show_description = show_both || show_description_only;
    std::string bars;
    std::string description;
    if( show_bars ) {
        bars = ccb::domains::items::damage_indicator( item_self ) + ccb::domains::items::degradation_symbol( item_self ) + "\u00A0";
    }
    if( item_self.damage() < 0 ) {
        if( show_description ) {
            if( item_self.is_gun() ) {
                description = pgettext( "damage adjective", "accurized " );
            } else {
                description = pgettext( "damage adjective", "reinforced " );
            }
        }
        if( show_bars_only ) {
            return bars;
        }
        if( show_description_only ) {
            return description;
        }
        return bars + description;
    }
    if( item_self.has_flag( flag_CORPSE ) ) {
        if( item_self.damage() > 0 ) {
            switch( item_self.damage_level() ) {
                case 1:
                    return pgettext( "damage adjective", "bruised " );
                case 2:
                    return pgettext( "damage adjective", "damaged " );
                case 3:
                    return pgettext( "damage adjective", "mangled " );
                default:
                    return pgettext( "damage adjective", "pulped " );
            }
        }
    }
    if( show_bars_only ) {
        return bars;
    }
    description = string_format( "%s ", ccb::domains::items::get_base_material( item_self ).dmg_adj( item_self.damage_level() ) );
    if( description == " " ) {
        if( include_intact ) {
            description = _( "fully intact " );
        } else {
            description = "";
        }
    }
    if( show_description_only ) {
        return description;
    }
    return bars + description;
}

const std::set<itype_id> &ccb::domains::items::repaired_with( const item &item_self )
{
    static std::set<itype_id> no_repair;
    static std::set<itype_id> tools;
    tools.clear();

    std::copy_if( item_self.type->repair.begin(), item_self.type->repair.end(), std::inserter( tools, tools.begin() ),
    []( const itype_id & i ) {
        return !item_is_blacklisted( i );
    } );

    return item_self.has_flag( flag_NO_REPAIR ) ? no_repair : tools;
}

bool ccb::domains::items::can_repair_with( const item &item_self,  const material_id &mat_ident )
{
    auto mat = item_self.type->repairs_with.find( mat_ident );
    return mat != item_self.type->repairs_with.end();
}

bool item::is_broken() const
{
    constexpr uint64_t bit = static_cast<uint64_t>( hot_flag_bit::ITEM_BROKEN );
    if( combined_hot_flags() & bit ) {
        return true;
    }
    return ccb::domains::items::has_fault_flag( *this,  std::string( "ITEM_BROKEN" ) );
}

bool ccb::domains::items::is_broken_on_active( const item &item_self )
{
    constexpr uint64_t bit = static_cast<uint64_t>( hot_flag_bit::ITEM_BROKEN );
    if( item_self.combined_hot_flags() & bit ) {
        return true;
    }
    if( ccb::domains::items::has_fault_flag( item_self,  std::string( "ITEM_BROKEN" ) ) ) {
        return true;
    }
    return item_self.wetness && item_self.has_flag( flag_WATER_BREAK_ACTIVE );
}

std::set<fault_id> ccb::domains::items::faults_potential( const item &item_self )
{
    std::set<fault_id> res;
    for( const std::pair<fault_id, int> &fault_pair : item_self.type->faults ) {
        res.insert( fault_pair.first );
    }
    return res;
}

std::set<fault_id> ccb::domains::items::faults_potential_of_type( const item &item_self,  const std::string &fault_type )
{
    std::set<fault_id> res;
    for( const std::pair<fault_id, int> &some_fault : item_self.type->faults ) {
        if( some_fault.first->type() == fault_type ) {
            res.emplace( some_fault.first );
        }
    }
    return res;
}

float ccb::domains::items::simulate_burn( const item &item_self,  fire_data &frd,
        const ccb::sim::WorldRuntime *world )
{
    const std::map<material_id, int> &mats = item_self.made_of();
    float smoke_added = 0.0f;
    float time_added = 0.0f;
    float burn_added = 0.0f;
    const units::volume vol = ccb::domains::items::base_volume( item_self );
    const int effective_intensity = frd.contained ? 3 : frd.fire_intensity;
    for( const auto &m : mats ) {
        const mat_burn_data &bd = m.first->burn_data( effective_intensity );
        if( bd.immune ) {
            // Made to protect from fire
            return 0.0f;
        }

        // If fire is contained, burn rate is independent of volume
        if( frd.contained || bd.volume_per_turn == 0_ml ) {
            time_added += bd.fuel * m.second;
            smoke_added += bd.smoke * m.second;
            burn_added += bd.burn * m.second;
        } else {
            double volume_burn_rate = to_liter( bd.volume_per_turn ) / to_liter( vol );
            time_added += bd.fuel * volume_burn_rate * m.second;
            smoke_added += bd.smoke * volume_burn_rate * m.second;
            burn_added += bd.burn * volume_burn_rate * m.second;
        }
    }
    const int mat_total = item_self.type->mat_portion_total == 0 ? 1 : item_self.type->mat_portion_total;

    // Liquids that don't burn well smother fire well instead.
    // Compare current_phase directly instead of made_of( phase_id::LIQUID ):
    // simulate_burn is a hot path (per-item, per-turn during fires) and this
    // avoids an out-of-line call plus its is_null() check. current_phase is only
    // ever set from type->phase, so a null item can never be LIQUID and this
    // stays equivalent to made_of( phase_id::LIQUID ).
    if( item_self.runtime_state().current_phase == phase_id::LIQUID && time_added < 200 ) {
        time_added -= ccb::sim::random::range( world,  400.0 * to_liter( vol ), 1200.0 * to_liter( vol ) );
    } else if( mats.size() > 1 ) {
        // Average the materials
        time_added /= mat_total;
        smoke_added /= mat_total;
        burn_added /= mat_total;
    } else if( mats.empty() ) {
        // Non-liquid items with no specified materials will burn at moderate speed
        burn_added = 1;
    }

    // Fire will depend on amount of fuel if stackable
    if( item_self.count_by_charges() ) {
        int stack_burnt = std::max( 1, item_self.count() / item_self.type->stack_size );
        time_added *= stack_burnt;
        smoke_added *= stack_burnt;
        burn_added *= stack_burnt;
    }

    frd.fuel_produced += time_added;
    frd.smoke_produced += smoke_added;
    return burn_added;
}

bool ccb::domains::items::burn( item &item_self,  fire_data &frd, const time_point &now,
                                const ccb::sim::WorldRuntime *world )
{
    constexpr uint64_t unbreakable_bit = static_cast<uint64_t>( hot_flag_bit::UNBREAKABLE );
    if( item_self.combined_hot_flags() & unbreakable_bit ) {
        return false;
    }
    float burn_added = ccb::domains::items::simulate_burn( item_self,  frd, world );

    if( burn_added <= 0 ) {
        return false;
    }

    if( item_self.count_by_charges() ) {
        if( item_self.type->volume == 0_ml ) {
            item_self.charges = 0;
        } else {
            item_self.charges -= roll_remainder( world,  burn_added * 250_ml * item_self.type->stack_size /
                                       ( 3.0 * item_self.type->volume ) );
        }

        return item_self.charges <= 0;
    }

    if( item_self.is_corpse() ) {
        const mtype *mt = ccb::domains::items::get_mtype( item_self );
        if( item_self.active && mt != nullptr && item_self.burnt + burn_added > mt->hp &&
            !mt->burn_into.is_null() && mt->burn_into.is_valid() ) {
            item_self.runtime_state().ensure_corpse_data().corpse = &ccb::domains::items::get_mtype( item_self )->burn_into.obj();
            // Delay rezing
            ccb::domains::items::set_age( item_self,  0_turns, now );
            item_self.burnt = 0;
            return false;
        }
    } else if( ccb::domains::items::has_temperature( item_self ) ) {
        ccb::domains::items::heat_up( item_self );
    }

    item_self.get_contents().heat_up();

    item_self.burnt += roll_remainder( world,  burn_added );

    const int vol = ccb::domains::items::base_volume( item_self ) / 250_ml;
    return item_self.burnt >= vol * 3;
}

bool ccb::domains::items::flammable( const item &item_self,  int threshold )
{
    const std::map<material_id, int> &mats = item_self.made_of();
    if( mats.empty() ) {
        // Don't know how to burn down something made of nothing.
        return false;
    }

    int flammability = 0;
    units::volume volume_per_turn = 0_ml;
    for( const std::pair<const material_id, int> &m : mats ) {
        const mat_burn_data &bd = m.first->burn_data( 1 );
        if( bd.immune ) {
            // Made to protect from fire
            return false;
        }

        flammability += bd.fuel * m.second;
        volume_per_turn += bd.volume_per_turn * m.second;
    }
    const int total = item_self.type->mat_portion_total == 0 ? 1 : item_self.type->mat_portion_total;
    flammability /= total;
    volume_per_turn /= total;

    if( threshold == 0 || flammability <= 0 ) {
        return flammability > 0;
    }

    units::volume vol = ccb::domains::items::base_volume( item_self );
    if( volume_per_turn > 0_ml && volume_per_turn < vol ) {
        flammability = flammability * volume_per_turn / vol;
    } else {
        // If it burns well, it provides a bonus here
        flammability = flammability * vol / 250_ml;
    }

    return flammability > threshold;
}

bool ccb::domains::items::will_explode_in_fire( const item &item_self )
{
    if( item_self.type->explode_in_fire ) {
        return true;
    }

    if( item_self.type->ammo && ( item_self.type->ammo->special_cookoff || item_self.type->ammo->cookoff ) ) {
        return true;
    }

    return false;
}

bool ccb::domains::items::has_rotten_away( const item &item_self )
{
    if( item_self.is_corpse() && !ccb::domains::items::can_revive( item_self ) ) {
        return ccb::domains::items::get_rot( item_self ) > 10_days;
    } else {
        return ccb::domains::items::get_relative_rot( item_self ) > 2.0;
    }
}

void ccb::domains::items::apply_freezerburn( item &item_self )
{
    if( !item_self.has_flag( flag_FREEZERBURN ) ) {
        return;
    }
    item_self.set_flag( flag_MUSHY );
}

bool ccb::domains::items::process_temperature_rot( item &item_self,  float insulation, const tripoint_bub_ms &pos, map &here,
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
    if( now - item_self.runtime_state().last_temp_check < smallest_interval && units::to_joule_per_gram( item_self.specific_energy ) > 0 ) {
        return false;
    }

    ccb::sim::WorldRuntime *const wr = here.world();
    weather_manager *const wmgr = wr != nullptr ? wr->weather() : nullptr;
    units::temperature temp = wmgr != nullptr ? wmgr->get_temperature( pos ) : temperatures::normal;

    switch( flag ) {
        case temperature_flag::NORMAL:
            // Just use the temperature normally
            break;
        case temperature_flag::FRIDGE:
            temp = std::min( temp, temperatures::fridge );
            break;
        case temperature_flag::FREEZER:
            temp = std::min( temp, temperatures::freezer );
            break;
        case temperature_flag::HEATER:
            temp = std::max( temp, temperatures::normal );
            break;
        case temperature_flag::ROOT_CELLAR:
            if( wmgr != nullptr ) {
                temp = units::from_celsius( wmgr->get_cur_weather_gen().base_temperature );
            }
            break;
        default:
            debugmsg( "Temperature flag enum not valid.  Using current temperature." );
    }

    bool carried = carrier != nullptr;
    // body heat increases inventory temperature by 5 F (2.77 K) and insulation by 50%
    if( carried ) {
        insulation *= 1.5;
        temp += units::from_fahrenheit_delta( 5 );
    }

    time_point time = item_self.runtime_state().last_temp_check;
    item_internal::scoped_goes_bad_cache _cache( (&item_self) );
    const bool process_rot = ccb::domains::items::goes_bad( item_self ) && spoil_modifier != 0;
    const bool decays_in_air = !watertight_container && item_self.has_flag( flag_DECAYS_IN_AIR ) &&
                               item_self.type->transform_into;
    int64_t max_air_exposure_hours = decays_in_air ? ccb::domains::items::get_property_int64_t( item_self,  "max_air_exposure_hours" ) :
                                     0;

    if( now - time > 1_hours && wmgr != nullptr && wr != nullptr ) {
        // This code is for items that were left out of reality bubble for long time

        const weather_generator &wgen = wmgr->get_cur_weather_gen();
        const unsigned int seed = ccb::domains::game::get_seed( *wr );

        units::temperature_delta temp_mod;
        // Toilets and vending machines will try to get the heat radiation and convection during mapgen and segfault.
        if( wr->sim_world() != nullptr && !wr->sim_world()->new_game &&
            !wr->sim_world()->swapping_dimensions ) {
            temp_mod = get_heat_radiation( *wr, pos );
            temp_mod += get_convection_temperature( *wr, pos );
            temp_mod += ccb::domains::maps::get_temperature_mod( here,  pos );
        } else {
            temp_mod = units::from_kelvin_delta( 0 );
        }

        if( carried ) {
            temp_mod += units::from_fahrenheit_delta( 5 ); // body heat increases inventory temperature
        }

        // Process the past of this item in 1h chunks until there is less than 1h left.
        time_duration time_delta = 1_hours;

        while( now - time > 1_hours ) {
            time += time_delta;

            // Get the environment temperature
            // Use weather if above ground, use map temp if below
            units::temperature env_temperature;
            if( pos.z() >= 0 && flag != temperature_flag::ROOT_CELLAR ) {
                env_temperature = wgen.get_weather_temperature( here.get_abs( pos ), time, seed,
                                                                nullptr, wr );
            } else {
                env_temperature = units::from_celsius( wgen.base_temperature );
            }
            env_temperature += temp_mod;

            switch( flag ) {
                case temperature_flag::NORMAL:
                    // Just use the temperature normally
                    break;
                case temperature_flag::FRIDGE:
                    env_temperature = std::min( env_temperature, temperatures::fridge );
                    break;
                case temperature_flag::FREEZER:
                    env_temperature = std::min( env_temperature, temperatures::freezer );
                    break;
                case temperature_flag::HEATER:
                    env_temperature = std::max( env_temperature, temperatures::normal );
                    break;
                case temperature_flag::ROOT_CELLAR:
                    env_temperature = units::from_celsius( wgen.base_temperature );
                    break;
                default:
                    debugmsg( "Temperature flag enum not valid.  Using normal temperature." );
            }

            // Calculate item temperature from environment temperature
            // If the time was more than 2 d ago we do not care about item temperature.
            if( now - time < 2_days ) {
                ccb::domains::items::calc_temp( item_self,  env_temperature, insulation, time_delta );
            }
            item_self.runtime_state().last_temp_check = time;

            if( decays_in_air &&
                ccb::domains::items::process_decay_in_air( item_self,  here, carrier, pos, max_air_exposure_hours, time_delta ) ) {
                return false;
            }

            // Calculate item rot
            if( process_rot ) {
                ccb::domains::items::calc_rot( item_self,  env_temperature, spoil_modifier, time_delta );

                if( ccb::domains::items::has_rotten_away( item_self ) && carrier == nullptr ) {
                    // No need to track item that will be gone
                    return true;
                }
            }
        }
    }

    // Remaining <1 h from above
    // and items that are held near the player
    if( now - time > smallest_interval ) {
        ccb::domains::items::calc_temp( item_self,  temp, insulation, now - time );
        item_self.runtime_state().last_temp_check = now;

        if( decays_in_air &&
            ccb::domains::items::process_decay_in_air( item_self,  here, carrier, pos, max_air_exposure_hours, now - time ) ) {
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
