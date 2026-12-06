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

#include "domains/character/body_part_set.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/items/item_degrade_split_internal.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "domains/systems/enums.h"
#include "domains/items/fault.h"
#include "domains/map/fire.h"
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
#include "domains/systems/weighted_list.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "sim/world/world_runtime.h"


static const item_category_id item_category_drugs( "drugs" );
static const item_category_id item_category_food( "food" );

namespace
{
constexpr float FAULT_RATE_UNBREAKABLE = 0.25f;
constexpr float FAULT_RATE_STURDY = 0.5f;
constexpr float FAULT_RATE_FRAGILE_MELEE = 1.25f;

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
        const time_duration age_from_zero = now - calendar::start_of_cataclysm_for( world );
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
