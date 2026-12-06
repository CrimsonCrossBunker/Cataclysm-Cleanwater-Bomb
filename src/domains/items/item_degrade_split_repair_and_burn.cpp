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


static const item_category_id item_category_veh_parts( "veh_parts" );

namespace
{
constexpr float DURABLE_DAMAGE_MULT = 0.25f;
} // namespace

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
