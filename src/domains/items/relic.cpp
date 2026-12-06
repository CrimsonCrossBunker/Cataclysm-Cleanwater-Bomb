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
#include "domains/map/map.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_thermal_ops.h"


/*
 * A little helper function to tell if you can load one ammo into a gun.
 * Checks if you can load ammo directly into the gun, or if you can load it into a magazine in the gun.
 */
static bool item_can_not_load_ammo( const item &gun )
{
    return ( gun.is_magazine() && ccb::domains::items::remaining_ammo_capacity( gun ) == 0 ) ||
           ( !gun.is_magazine() && ccb::domains::items::magazine_current( gun ) == nullptr ) ||
           ( ccb::domains::items::magazine_current( gun ) != nullptr && ccb::domains::items::remaining_ammo_capacity( *(ccb::domains::items::magazine_current( gun )) ) == 0 );
}

namespace io
{
    // *INDENT-OFF*
    template<>
    std::string enum_to_string<relic_procgen_data::type>( relic_procgen_data::type data )
    {
        switch( data ) {
        case relic_procgen_data::type::active_enchantment: return "active_enchantment";
        case relic_procgen_data::type::hit_me: return "hit_me";
        case relic_procgen_data::type::hit_you: return "hit_you";
        case relic_procgen_data::type::passive_enchantment_add: return "passive_enchantment_add";
        case relic_procgen_data::type::passive_enchantment_mult: return "passive_enchantment_mult";
        case relic_procgen_data::type::last: break;
        }
        cata_fatal( "Invalid relic procgen data type" );
    }
    // *INDENT-ON*
template<>
std::string enum_to_string<relic_recharge_type>( relic_recharge_type type )
{
    // *INDENT-OFF*
    switch( type ) {
        case relic_recharge_type::NONE: return "none";
        case relic_recharge_type::PERIODIC: return "periodic";
        case relic_recharge_type::SOLAR_SUNNY: return "solar_sunny";
        case relic_recharge_type::LUNAR: return "lunar";
        case relic_recharge_type::FULL_MOON: return "full_moon";
        case relic_recharge_type::NEW_MOON: return "new_moon";
        case relic_recharge_type::SOLAR_CLOUDY: return "solar_cloudy";
        case relic_recharge_type::FOREST: return "forest";
        case relic_recharge_type::NUM: break;
    }
    // *INDENT-ON*
    cata_fatal( "Invalid relic recharge type" );
}

template<>
std::string enum_to_string<relic_has>( relic_has has )
{
    // *INDENT-OFF*
    switch (has) {
    case relic_has::WIELD: return "wield";
    case relic_has::WORN: return "worn";
    case relic_has::HELD: return "held";
    case relic_has::NUM: break;
    }
    // *INDENT-ON*
    cata_fatal( "Invalid relic recharge has condition" );
}
} // namespace io


relic::~relic() = default;

// me when
static relic_has ench_to_relic_has( enchantment::has from )
{
    switch( from ) {
        case enchantment::has::WIELD:
            return relic_has::WIELD;
        case enchantment::has::WORN:
            return relic_has::WORN;
        case enchantment::has::HELD:
            return relic_has::HELD;
        case enchantment::has::NUM_HAS:
            break;
    }
    return relic_has::NUM;
}

void relic::add_active_effect( const fake_spell &sp, enchantment::has req )
{
    active_effects.emplace_back( sp );
    activation_req = ench_to_relic_has( req );
}

void relic::add_passive_effect( const enchant_cache &nench )
{
    for( enchant_cache &ench : proc_passive_effects ) {
        if( ench.add( nench ) ) {
            return;
        }
    }
    proc_passive_effects.emplace_back( nench );
}

void relic::add_passive_effect( const enchantment &nench )
{
    defined_passive_effects.emplace_back( nench );
}

void relic_charge_template::deserialize( const JsonObject &jo )
{
    load( jo );
}

void relic_charge_template::load( const JsonObject &jo )
{
    int tmp_power = 0;

    const JsonObject max_charge = jo.get_object( "max_charges" );
    max_charge.read( "range", max_charges );
    max_charge.read( "power", tmp_power );
    power_level += tmp_power;

    const JsonObject charge = jo.get_object( "charges" );
    charge.read( "range", init_charges );
    charge.read( "power", tmp_power );
    power_level += tmp_power;

    const JsonObject init_charge = jo.get_object( "charges_per_use" );
    init_charge.read( "range", charges_per_use );
    init_charge.read( "power", tmp_power );
    power_level += tmp_power;

    jo.read( "recharge_type", type );
    jo.read( "time", time );
}

relic_charge_info relic_charge_template::generate( const ccb::sim::WorldRuntime *world ) const
{
    relic_charge_info ret;
    ret.max_charges = ccb::sim::random::range( world,  max_charges.first, max_charges.second );
    ret.charges_per_use = ccb::sim::random::range( world,  charges_per_use.first,
                          charges_per_use.second );
    ret.charges = std::min( ccb::sim::random::range( world,  init_charges.first, init_charges.second ),
                            ret.max_charges );
    ret.activation_time = ccb::sim::random::range( world,  time.first, time.second );
    ret.type = type;
    ret.power = power_level;
    return ret;
}

void relic_charge_info::deserialize( const JsonObject &jo )
{
    load( jo );
}

void relic_charge_info::load( const JsonObject &jo )
{
    jo.read( "charges", charges );
    jo.read( "charges_per_use", charges_per_use );
    jo.read( "max_charges", max_charges );
    jo.read( "recharge_type", type );
    jo.read( "recharge_condition", has );
    jo.read( "regenerate_ammo", regenerate_ammo );
    jo.read( "activation_accumulator", activation_accumulator );
    jo.read( "time", activation_time );
}

void relic_charge_info::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "charges", charges );
    jsout.member( "charges_per_use", charges_per_use );
    jsout.member( "max_charges", max_charges );
    jsout.member( "regenerate_ammo", regenerate_ammo );
    jsout.member( "recharge_type", type );
    jsout.member( "recharge_condition", has );
    jsout.member( "activation_accumulator", activation_accumulator );
    jsout.member( "time", activation_time );
    jsout.end_object();
}

void relic_charge_info::accumulate_charge( item &parent )
{
    const bool time = activation_time == 0_seconds;
    const bool regen_ammo = regenerate_ammo && item_can_not_load_ammo( parent );
    const bool has_max_charges = !regenerate_ammo && charges >= max_charges && max_charges != 0;
    if( time || regen_ammo || has_max_charges ) {
        return;
    }

    activation_accumulator += 1_seconds;
    if( activation_accumulator >= activation_time ) {
        activation_accumulator -= activation_time;
        if( regenerate_ammo ) {
            item *current_magazine = &parent;
            if( ccb::domains::items::magazine_current( parent ) ) {
                current_magazine = ccb::domains::items::magazine_current( parent );
            }
            const itype_id current_ammo = current_magazine->ammo_current();
            if( current_ammo == itype_id::NULL_ID() ) {
                current_magazine->ammo_set( current_magazine->ammo_default(), 1 );
            } else {
                current_magazine->ammo_set( current_ammo, current_magazine->ammo_remaining( ) + 1 );
            }
        } else {
            charges++;
        }
    }
}

// me when
static enchantment::has relic_has_to_ench( relic_has to )
{
    switch( to ) {
        case relic_has::WIELD:
            return enchantment::has::WIELD;
        case relic_has::WORN:
            return enchantment::has::WORN;
        case relic_has::HELD:
            return enchantment::has::HELD;
        case relic_has::NUM:
            break;
    }
    return enchantment::has::NUM_HAS;
}

void relic::load( const JsonObject &jo )
{
    relic_has act_req = relic_has::NUM;
    if( jo.has_member( "activation_requirement" ) ) {
        jo.read( "activation_requirement", act_req );
    }
    if( jo.has_array( "active_effects" ) ) {
        for( JsonObject jobj : jo.get_array( "active_effects" ) ) {
            fake_spell sp;
            sp.load( jobj );
            add_active_effect( sp, relic_has_to_ench( act_req ) );
        }
    }
    if( jo.has_array( "passive_effects" ) ) {
        for( JsonObject jobj : jo.get_array( "passive_effects" ) ) {
            enchant_cache ench;
            ench.load( jobj );
            if( !ench.id.is_empty() ) {
                // for enchantments by id we need to wait till finalize to cast them to objects
                // for now stash them
                passive_enchant_ids.push_back( ench.id );
            } else {
                add_passive_effect( ench );
            }
        }
    }
    jo.read( "charge_info", charge );
    if( jo.has_member( "charges_per_activation" ) ) {
        charge.charges_per_use = jo.get_int( "charges_per_activation", 1 );
    }
    jo.read( "artifact_name", item_name_override );
    moves = jo.get_int( "moves", 100 );
}

void relic::finalize()
{
    // add the enchantments that we couldn't earlier in the load
    for( const enchantment_id &ench : passive_enchant_ids ) {
        if( ench->item_instance ) {
            add_passive_effect( enchant_cache::from_item_definition( ench.obj() ) );
        } else {
            add_passive_effect( ench.obj() );
        }
    }
    passive_enchant_ids.clear();
}

void relic::deserialize( const JsonObject &jobj )
{
    load( jobj );
}

void relic::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "moves", moves );
    // item_name_override is not saved, in case the original json text changes:
    // in such case names read back from a save would no longer be properly translated.

    if( !proc_passive_effects.empty() ) {
        jsout.member( "passive_effects" );
        jsout.start_array();
        for( const enchant_cache &ench : proc_passive_effects ) {
            ench.serialize( jsout );
        }
        jsout.end_array();
    }

    if( !active_effects.empty() ) {
        jsout.member( "active_effects" );
        jsout.start_array();
        for( const fake_spell &sp : active_effects ) {
            sp.serialize( jsout );
        }
        jsout.end_array();
    }

    jsout.member( "activation_requirement", activation_req );
    jsout.member( "charge_info", charge );

    jsout.end_object();
}

bool relic::can_activate( const item &parent, const Creature &caster ) const
{
    return satisfies_has( activation_req, &parent, dynamic_cast<const Character *>( &caster ) );
}

int relic::activate( Creature &caster, const tripoint_bub_ms &target )
{
    if( charge.charges_per_use != 0 && charges() - charge.charges_per_use < 0 ) {
        caster.add_msg_if_player( m_bad, _( "This artifact lacks the charges to activate." ) );
        return 0;
    }
    caster.mod_moves( -moves );
    for( const fake_spell &sp : active_effects ) {
        spell casting = sp.get_spell( caster, sp.level );
        casting.cast_all_effects( caster, target );
        caster.add_msg_if_player( casting.message(), casting.name() );
    }
    charge.charges -= charge.charges_per_use;
    return charge.charges_per_use;
}

int relic::charges() const
{
    return charge.charges;
}

int relic::charges_per_use() const
{
    return charge.charges_per_use;
}

int relic::max_charges() const
{
    return charge.max_charges;
}

bool relic::has_recharge() const
{
    return charge.type != relic_recharge_type::NONE;
}

// checks if the relic is in the appropriate location to be able to recharge from the weather.
// does not check the weather type, that job is relegated to the switch in relic::try_recharge()
static bool can_recharge_solar( const item &it, Character *carrier, const tripoint_bub_ms &pos,
                                const time_point &now )
{
    const ccb::sim::WorldRuntime *const wr = carrier != nullptr ? carrier->world() : nullptr;
    if( wr == nullptr || wr->active_map_context() == nullptr ) {
        return false;
    }
    const map &here = wr->current_map();
    return here.is_outside( pos ) && is_day( wr, now ) &&
           ( carrier == nullptr ||
             carrier->is_worn( it ) || carrier->is_wielding( it ) );
}

// checks if the relic is in the appropriate location to be able to recharge from the weather.
// does not check the weather type, that job is relegated to the switch in relic::try_recharge()
static bool can_recharge_lunar( const item &it, Character *carrier, const tripoint_bub_ms &pos,
                                const time_point &now )
{
    const ccb::sim::WorldRuntime *const wr = carrier != nullptr ? carrier->world() : nullptr;
    if( wr == nullptr || wr->active_map_context() == nullptr ) {
        return false;
    }
    const map &here = wr->current_map();
    return here.is_outside( pos ) && is_night( wr, now ) &&
           ( carrier == nullptr ||
             carrier->is_worn( it ) || carrier->is_wielding( it ) );
}

// checks if the relic is in the appropriate location to be able to recharge from being in a forest.
static bool can_recharge_forest( Character *carrier, const tripoint_bub_ms &pos )
{
    const ccb::sim::WorldRuntime *const wr = carrier != nullptr ? carrier->world() : nullptr;
    if( wr == nullptr || wr->active_map_context() == nullptr || wr->overmaps() == nullptr ) {
        return false;
    }
    const map &here = wr->current_map();
    overmapbuffer &omb = *wr->overmaps();
    const tripoint_abs_omt omt_were_at = project_to<coords::omt>( here.get_abs( pos ) );
    return here.is_outside( pos ) && omb.ter( omt_were_at )->is_wooded() &&
           !omb.is_in_city( omt_were_at );
}

void relic::try_recharge( item &parent, Character *carrier, const tripoint_bub_ms &pos,
                          const time_point &now )
{
    if( charge.regenerate_ammo && item_can_not_load_ammo( parent ) ) {
        return;
    }
    if( !charge.regenerate_ammo && charge.charges >= charge.max_charges ) {
        return;
    }
    if( !can_recharge( parent, carrier ) ) {
        return;
    }

    switch( charge.type ) {
        case relic_recharge_type::NONE: {
            return;
        }
        case relic_recharge_type::PERIODIC: {
            charge.accumulate_charge( parent );
            return;
        }
        case relic_recharge_type::SOLAR_SUNNY: {
            const ccb::sim::WorldRuntime *const wr = carrier != nullptr ? carrier->world() : nullptr;
            if( can_recharge_solar( parent, carrier, pos, now ) && wr != nullptr &&
                wr->weather() != nullptr && wr->weather()->weather_id->light_modifier >= 0 ) {
                charge.accumulate_charge( parent );
            }
            return;
        }
        case relic_recharge_type::LUNAR : {
            const ccb::sim::WorldRuntime *const wr = carrier != nullptr ? carrier->world() : nullptr;
            if( can_recharge_lunar( parent, carrier, pos, now ) &&
                get_moon_phase( wr, now ) >= MOON_NEW &&
                get_moon_phase( wr, now ) <= MOON_WANING_CRESCENT ) {
                charge.accumulate_charge( parent );
            }
            return;
        }
        case relic_recharge_type::FULL_MOON : {
            const ccb::sim::WorldRuntime *const wr = carrier != nullptr ? carrier->world() : nullptr;
            if( can_recharge_lunar( parent, carrier, pos, now ) &&
                get_moon_phase( wr, now ) == MOON_FULL ) {
                charge.accumulate_charge( parent );
            }
            return;
        }
        case relic_recharge_type::NEW_MOON : {
            const ccb::sim::WorldRuntime *const wr = carrier != nullptr ? carrier->world() : nullptr;
            if( can_recharge_lunar( parent, carrier, pos, now ) &&
                get_moon_phase( wr, now ) == MOON_NEW ) {
                charge.accumulate_charge( parent );
            }
            return;
        }
        case relic_recharge_type::SOLAR_CLOUDY: {
            const ccb::sim::WorldRuntime *const wr = carrier != nullptr ? carrier->world() : nullptr;
            if( can_recharge_solar( parent, carrier, pos, now ) && wr != nullptr &&
                wr->weather() != nullptr && wr->weather()->weather_id->light_modifier < 0 ) {
                charge.accumulate_charge( parent );
            }
            return;
        }
        case relic_recharge_type::FOREST: {
            if( can_recharge_forest( carrier, pos ) ) {
                charge.accumulate_charge( parent );
            }
            return;
        }
        case relic_recharge_type::NUM: {
            debugmsg( "Attempted to recharge relic with invalid recharge type" );
            return;
        }
    }
}

bool relic::satisfies_has( relic_has req, const item *parent, const Character *carrier )
{
    if( ( parent == nullptr || carrier == nullptr ) && req != relic_has::NUM ) {
        return false;
    }

    switch( req ) {
        case relic_has::HELD: {
            return carrier->has_item( *parent );
        }
        case relic_has::WORN: {
            return carrier->is_worn( *parent ) || carrier->is_wielding( *parent );
        }
        case relic_has::WIELD: {
            return carrier->is_wielding( *parent );
        }
        case relic_has::NUM:
            break;
    }

    return true;
}

bool relic::can_recharge( item &parent, Character *carrier ) const
{
    return satisfies_has( charge.has, &parent, carrier );
}

void relic::overwrite_charge( const relic_charge_info &info )
{
    charge = info;
}

std::string relic::name() const
{
    return item_name_override.translated();
}

void relic::restore_template_behaviors( const relic &prototype )
{
    for( enchant_cache &saved : proc_passive_effects ) {
        for( const enchant_cache &current : prototype.proc_passive_effects ) {
            if( saved.stacks_with( current ) ) {
                saved.restore_template_behavior( current );
                break;
            }
        }
    }
}

std::vector<enchant_cache> relic::get_proc_enchantments() const
{
    return proc_passive_effects;
}

std::vector<enchantment> relic::get_defined_enchantments() const
{
    return defined_passive_effects;
}

int relic::power_level( const relic_procgen_id &ruleset ) const
{
    int total_power_level = 0;
    for( const enchant_cache &ench : proc_passive_effects ) {
        total_power_level += ruleset->power_level( ench );
    }
    for( const fake_spell &sp : active_effects ) {
        total_power_level += ruleset->power_level( sp );
    }
    total_power_level += charge.power;
    return total_power_level;
}

bool relic::has_activation() const
{
    return !active_effects.empty();
}

bool operator==( const relic &source_relic, const relic &target_relic )
{
    bool is_the_same = true;
    is_the_same &= ( source_relic.charges() == target_relic.charges() );
    is_the_same &= ( source_relic.charges_per_use() == target_relic.charges_per_use() );
    is_the_same &= ( source_relic.has_activation() == target_relic.has_activation() );
    is_the_same &= ( source_relic.has_recharge() == target_relic.has_recharge() );
    is_the_same &= ( source_relic.max_charges() == target_relic.max_charges() );
    is_the_same &= ( source_relic.name() == target_relic.name() );

    is_the_same &= ( source_relic.get_proc_enchantments().size() ==
                     target_relic.get_proc_enchantments().size() );
    is_the_same &= ( source_relic.get_defined_enchantments().size() ==
                     target_relic.get_defined_enchantments().size() );
    if( is_the_same ) {
        for( std::size_t i = 0; i < source_relic.get_proc_enchantments().size(); i++ ) {
            is_the_same &= source_relic.get_proc_enchantments()[i] == target_relic.get_proc_enchantments()[i];
        }
    }
    return is_the_same;
}

