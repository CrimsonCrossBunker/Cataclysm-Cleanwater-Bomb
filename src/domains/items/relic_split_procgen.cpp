#include "domains/items/relic.h"

#include <item.h>
#include "domains/systems/translation.h"
#include "domains/systems/weighted_list.h"
#include <algorithm>
#include <cstdlib>
#include <initializer_list>
#include <string>

#include "domains/systems/calendar.h"
#include "domains/items/relic_split_internal.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/json.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_thermal_ops.h"


namespace
{
generic_factory<relic_procgen_data> relic_procgen_data_factory( "relic_procgen_data" );
} // namespace

generic_factory<relic_procgen_data> &ccb::domains::registries::relic_procgen_registry()
{
    return relic_procgen_data_factory;
}

template<>
const relic_procgen_data &string_id<relic_procgen_data>::obj() const
{
    return relic_procgen_data_factory.obj( *this );
}

template<>
bool string_id<relic_procgen_data>::is_valid() const
{
    return relic_procgen_data_factory.is_valid( *this );
}

void relic_procgen_data::load_relic_procgen_data( const JsonObject &jo, const std::string &src )
{
    relic_procgen_data_factory.load( jo, src );
}

void relic_procgen_data::finalize_all()
{
    relic_procgen_data_factory.finalize();
}

void relic_procgen_data::check_consistency()
{
    relic_procgen_data_factory.check();
}

template<typename T>
void relic_procgen_data::enchantment_value_passive<T>::load( const JsonObject &jo )
{
    mandatory( jo, was_loaded, "type", type );
    optional( jo, was_loaded, "power_per_increment", power_per_increment, 1 );
    optional( jo, was_loaded, "increment", increment, 1 );
    optional( jo, was_loaded, "min_value", min_value, 0 );
    optional( jo, was_loaded, "max_value", max_value, 0 );
    optional( jo, was_loaded, "ench_has", ench_has );
}

template<typename T>
void relic_procgen_data::enchantment_value_passive<T>::deserialize( const JsonObject &jo )
{
    load( jo );
}

void relic_procgen_data::enchantment_active::load( const JsonObject &jo )
{
    mandatory( jo, was_loaded, "spell_id", activated_spell );
    optional( jo, was_loaded, "base_power", base_power, 0 );
    optional( jo, was_loaded, "power_per_increment", power_per_increment, 1 );
    optional( jo, was_loaded, "increment", increment, 1 );
    optional( jo, was_loaded, "min_level", min_level, 0 );
    optional( jo, was_loaded, "max_level", max_level, 0 );
    optional( jo, was_loaded, "ench_has", ench_has );
}

void relic_procgen_data::reset()
{
    relic_procgen_data_factory.reset();
}

void relic_procgen_data::enchantment_active::deserialize( const JsonObject &jobj )
{
    load( jobj );
}

void relic_procgen_data::load( const JsonObject &jo, std::string_view )
{
    for( const JsonObject jo_inner : jo.get_array( "passive_add_procgen_values" ) ) {
        int weight = 0;
        mandatory( jo_inner, was_loaded, "weight", weight );
        relic_procgen_data::enchantment_value_passive<float> val;
        val.load( jo_inner );

        passive_add_procgen_values.add( val, weight );
    }

    for( const JsonObject jo_inner : jo.get_array( "passive_mult_procgen_values" ) ) {
        int weight = 0;
        mandatory( jo_inner, was_loaded, "weight", weight );
        relic_procgen_data::enchantment_value_passive<float> val;
        val.load( jo_inner );

        passive_mult_procgen_values.add( val, weight );
    }

    for( const JsonObject jo_inner : jo.get_array( "type_weights" ) ) {
        int weight = 0;
        mandatory( jo_inner, was_loaded, "weight", weight );
        relic_procgen_data::type val = relic_procgen_data::type::last;
        mandatory( jo_inner, was_loaded, "value", val );

        type_weights.add( val, weight );
    }

    for( const JsonObject jo_inner : jo.get_array( "items" ) ) {
        int weight = 0;
        mandatory( jo_inner, was_loaded, "weight", weight );
        itype_id it;
        mandatory( jo_inner, was_loaded, "item", it );

        item_weights.add( it, weight );
    }

    for( const JsonObject jo_inner : jo.get_array( "active_procgen_values" ) ) {
        int weight = 0;
        mandatory( jo_inner, was_loaded, "weight", weight );
        relic_procgen_data::enchantment_active val;
        val.load( jo_inner );

        active_procgen_values.add( val, weight );
    }

    for( const JsonObject jo_inner : jo.get_array( "charge_types" ) ) {
        int weight = 0;
        mandatory( jo_inner, was_loaded, "weight", weight );
        relic_charge_template charge;
        charge.load( jo_inner );

        charge_values.add( charge, weight );
    }
}

void relic_procgen_data::check() const
{
    const std::vector<spell_type> &spells = spell_type::get_all();
    for( const weighted_int_list<enchantment_active> &l : {
             passive_hit_you, passive_hit_me, active_procgen_values
         } ) {
        for( const std::pair<enchantment_active, int> &e : l ) {
            auto it = std::find_if( spells.begin(), spells.end(), [&]( const auto & st ) {
                return st.id == e.first.activated_spell;
            } );
            if( it == spells.end() ) {
                debugmsg( "Invalid spell id %s in active_procgen_values for preset %s",
                          e.first.activated_spell.str(), id.str() );
            }
        }
    }
}

void relic_procgen_data::generation_rules::load( const JsonObject &jo )
{
    mandatory( jo, was_loaded, "power_level", power_level );
    mandatory( jo, was_loaded, "max_attributes", max_attributes );
    optional( jo, was_loaded, "max_negative_power", max_negative_power, 0 );
    optional( jo, was_loaded, "resonant", resonant, false );
}

void relic_procgen_data::generation_rules::deserialize( const JsonObject &jo )
{
    load( jo );
}

void relic_procgen_data::deserialize( const JsonObject &jobj )
{
    load( jobj );
}

int relic_procgen_data::power_level( const enchant_cache &ench ) const
{
    int power = 0;

    for( const std::pair<relic_procgen_data::enchantment_value_passive<float>, int>
         &add_val_passive : passive_add_procgen_values ) {
        float val = ench.get_value_add( add_val_passive.first.type );
        if( val != 0 ) {
            power += static_cast<float>( add_val_passive.first.power_per_increment ) /
                     static_cast<float>( add_val_passive.first.increment ) * val;
        }
    }

    for( const std::pair<relic_procgen_data::enchantment_value_passive<float>, int>
         &mult_val_passive : passive_mult_procgen_values ) {
        float val = ench.get_value_multiply( mult_val_passive.first.type );
        if( val != 0.0f ) {
            power += mult_val_passive.first.power_per_increment / mult_val_passive.first.increment * val;
        }
    }

    return power;
}

int relic_procgen_data::power_level( const fake_spell &sp ) const
{
    for( const std::pair<relic_procgen_data::enchantment_active, int> &vals :
         active_procgen_values ) {
        if( vals.first.activated_spell == sp.id ) {
            return vals.first.calc_power( sp.level );
        }
    }
    return 0;
}

item relic_procgen_data::create_item( const relic_procgen_data::generation_rules &rules,
                                      const time_point &now,
                                      const ccb::sim::WorldRuntime *world ) const
{
    const itype_id *it_id = item_weights.pick( ccb::sim::random::bits( world ) );
    if( it_id == nullptr ) {
        debugmsg( "ERROR: %s procgen data does not have items", id.c_str() );
        return null_item_reference();
    }

    item it( *it_id, now );

    ccb::domains::items::overwrite_relic( it,  generate( rules, *it_id, world ) );

    return it;
}

namespace
{

void apply_generated_passive_effect( const relic_procgen_data &data,
                                     const relic_procgen_data::generation_rules &rules,
                                     enchant_cache &ench, enchantment::has ench_has,
                                     bool is_armor, int &negative_attribute_power,
                                     int &num_attributes, relic &ret )
{
    const int power = data.power_level( ench );
    if( power < 0 ) {
        if( rules.max_negative_power > negative_attribute_power ) {
            return;
        }
        negative_attribute_power += power;
    }
    if( ench_has ) {
        ench.set_has( ench_has );
    } else if( is_armor ) {
        ench.set_has( enchantment::has::WORN );
    } else {
        ench.set_has( enchantment::has::HELD );
    }
    num_attributes++;
    ret.add_passive_effect( ench );
}

} // namespace

relic relic_procgen_data::generate( const relic_procgen_data::generation_rules &rules,
                                    const itype_id &it_id,
                                    const ccb::sim::WorldRuntime *world ) const
{
    relic ret;
    int num_attributes = 0;
    int negative_attribute_power = 0;
    const bool is_armor = item( it_id ).is_armor();

    while( rules.max_attributes > num_attributes && rules.power_level > ret.power_level( id ) ) {
        switch( *type_weights.pick( ccb::sim::random::bits( world ) ) ) {
            case relic_procgen_data::type::active_enchantment: {
                const relic_procgen_data::enchantment_active *active = active_procgen_values.pick(
                            ccb::sim::random::bits( world ) );
                if( active != nullptr ) {
                    fake_spell active_sp;
                    active_sp.id = active->activated_spell;
                    active_sp.level = ccb::sim::random::range( world,  active->min_level, active->max_level );
                    int power = power_level( active_sp );
                    if( power < 0 ) {
                        if( rules.max_negative_power > negative_attribute_power ) {
                            break;
                        }
                        negative_attribute_power += power;
                    }
                    num_attributes++;
                    ret.add_active_effect( active_sp, active->ench_has );
                }
                break;
            }
            case relic_procgen_data::type::passive_enchantment_add: {
                const relic_procgen_data::enchantment_value_passive<float> *add = passive_add_procgen_values.pick(
                            ccb::sim::random::bits( world ) );
                if( add != nullptr ) {
                    float value = rng_float( world,  add->min_value, add->max_value );
                    if( value == 0 ) {
                        break;
                    }
                    enchant_cache ench;
                    ench.add_value_add( add->type, value );
                    apply_generated_passive_effect( *this, rules, ench, add->ench_has, is_armor,
                                                    negative_attribute_power, num_attributes, ret );
                }
                break;
            }
            case relic_procgen_data::type::passive_enchantment_mult: {
                const relic_procgen_data::enchantment_value_passive<float> *mult =
                    passive_mult_procgen_values.pick( ccb::sim::random::bits( world ) );
                if( mult != nullptr ) {
                    enchant_cache ench;
                    float value = rng_float( world,  mult->min_value, mult->max_value );
                    ench.add_value_mult( mult->type, value );
                    apply_generated_passive_effect( *this, rules, ench, mult->ench_has, is_armor,
                                                    negative_attribute_power, num_attributes, ret );
                }
                break;
            }
            case relic_procgen_data::type::hit_me: {
                const relic_procgen_data::enchantment_active *active = passive_hit_me.pick( ccb::sim::random::bits(
                            world ) );
                if( active != nullptr ) {
                    fake_spell active_sp;
                    active_sp.id = active->activated_spell;
                    active_sp.level = ccb::sim::random::range( world,  active->min_level, active->max_level );
                    enchant_cache ench;
                    ench.add_hit_me( active_sp );
                    apply_generated_passive_effect( *this, rules, ench, active->ench_has, is_armor,
                                                    negative_attribute_power, num_attributes, ret );
                }
                break;
            }
            case relic_procgen_data::type::hit_you: {
                const relic_procgen_data::enchantment_active *active = passive_hit_you.pick( ccb::sim::random::bits(
                            world ) );
                if( active != nullptr ) {
                    fake_spell active_sp;
                    active_sp.id = active->activated_spell;
                    active_sp.level = ccb::sim::random::range( world,  active->min_level, active->max_level );
                    enchant_cache ench;
                    ench.add_hit_you( active_sp );
                    apply_generated_passive_effect( *this, rules, ench, active->ench_has, is_armor,
                                                    negative_attribute_power, num_attributes, ret );
                }
                break;
            }
            case relic_procgen_data::type::last: {
                debugmsg( "ERROR: invalid relic procgen type" );
                break;
            }
        }
    }

    if( ret.has_activation() ) {
        const relic_charge_template *charge = charge_values.pick( ccb::sim::random::bits( world ) );
        if( charge != nullptr ) {
            ret.overwrite_charge( charge->generate() );
        }
    }

    //add an optional enchantment of the value of ret's power (the artifact being created) - resonance is equal to its power (min zero)
    if( rules.resonant ) {
        enchant_cache resonance;
        int value = std::max( 0, ret.power_level( id ) );
        resonance.add_value_add( enchant_vals::mod::ARTIFACT_RESONANCE, value );
        resonance.set_has( enchantment::has::HELD );
        ret.add_passive_effect( resonance );
    }
    return ret;
}

const std::vector<relic_procgen_data> &relic_procgen_data::get_all()
{
    return relic_procgen_data_factory.get_all();
}
