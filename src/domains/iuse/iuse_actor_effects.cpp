#include "domains/iuse/iuse_actor.h"

#include <cstdint>

#include "domains/items/item_activation.h"
#include "domains/items/item_source.h"

#include "domains/systems/color.h"
#include "domains/iuse/iuse.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/translation.h"
#include "domains/systems/units.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <iterator>
#include <limits>
#include <list>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/crafting/smoking_rack.h"
#include "activities/repair_activity.h"
#include "domains/character/character_id.h"
#include "domains/crafting/clothing_mod.h"
#include "domains/map/clzones.h"
#include "domains/dialogue/condition.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/crafting.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/combat/explosion.h"
#include "domains/combat/explosion_light.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/items/game_inventory.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/hsv_color.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_healing.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_transformation.h"
#include "domains/items/itype.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/worldgen/north_america.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/items/material.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/combat/projectile.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/combat/vfx_emit.h"
#include "domains/items/visitable.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"

#include "domains/iuse/iuse_internal.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "sim/world/world_runtime.h"

static const efftype_id effect_masked_scent( "masked_scent" );
static const itype_id itype_syringe( "syringe" );
static const trait_id trait_LIGHTWEIGHT( "LIGHTWEIGHT" );
static const trait_id trait_TOLERANCE( "TOLERANCE" );


std::unique_ptr<iuse_actor> consume_drug_iuse::clone() const
{
    return std::make_unique<consume_drug_iuse>( *this );
}

namespace iuse
{

void effect_data::deserialize( const JsonObject &jo )
{
    mandatory( jo, false, "id", id );
    optional( jo, false, "duration", duration, 0_seconds );
    optional( jo, false, "bp", bp, bodypart_str_id::NULL_ID() );
    optional( jo, false, "permanent", permanent, false );
    optional( jo, false, "intensity", intensity, 0 );
}

} // namespace iuse

namespace
{
class drug_vitamin_reader : public generic_typed_reader<drug_vitamin_reader>
{
    public:
        std::pair<vitamin_id, std::pair<int, int>> get_next( const JsonValue &jv ) const {
            if( !jv.test_array() ) {
                jv.throw_error( "invalid format" );
            }
            JsonArray ja = jv.get_array();
            if( ja.size() != 2 && ja.size() != 3 ) {
                ja.throw_error( "Too few/many elements" );
            }
            int lo = ja.get_int( 1 );
            int hi = ja.size() == 3 ? ja.get_int( 2 ) : lo;
            return std::pair<vitamin_id, std::pair<int, int>>( ja.get_string( 0 ), std::make_pair( lo, hi ) );
        }
};
} // namespace

void consume_drug_iuse::load( const JsonObject &obj, const std::string & )
{
    optional( obj, false, "activation_message", activation_message );
    optional( obj, false, "charges_needed", charges_needed );
    optional( obj, false, "tools_needed", tools_needed );

    optional( obj, false, "effects", effects );
    optional( obj, false, "damage_over_time", damage_over_time );
    optional( obj, false, "stat_adjustments", stat_adjustments );
    optional( obj, false, "fields_produced", fields_produced );
    optional( obj, false, "moves", moves, 100 );
    optional( obj, false, "used_up_item", used_up_item, itype_id::NULL_ID() );

    optional( obj, false, "vitamins", vitamins, drug_vitamin_reader{} );
}

void consume_drug_iuse::info( const item &it, std::vector<iteminfo> &dump ) const
{
    const Character *const who = ( it.runtime_state().world != nullptr &&
                                   it.runtime_state().world->primary_avatar() != nullptr )
                                 ? &it.runtime_state().world->u() : nullptr;
    info_for_character( it, dump, who );
}

void consume_drug_iuse::info_for_character( const item &, std::vector<iteminfo> &dump,
        const Character *who ) const
{
    const std::string vits = enumerate_as_string( vitamins.begin(), vitamins.end(),
    [who]( const decltype( vitamins )::value_type & v ) {
        const time_duration rate = who != nullptr ? who->vitamin_rate( v.first ) : v.first->rate();
        if( rate <= 0_turns ) {
            return std::string();
        }

        const int lo = v.second.first;
        const int hi = v.second.second;

        if( v.first->type() == vitamin_type::VITAMIN ) {
            return string_format( lo == hi ? "%s (%i%%)" : "%s (%i-%i%%)", v.first.obj().name(), lo, hi );
        }
        return string_format( lo == hi ? "%s (%i U)" : "%s (%i-%i U)", v.first.obj().name(), lo, hi );
    } );

    if( !vits.empty() ) {
        dump.emplace_back( "TOOL", _( "Vitamins (RDA) and Compounds (U): " ), vits );
    }

    if( tools_needed.count( itype_syringe ) ) {
        dump.emplace_back( "TOOL", _( "You need a <info>syringe</info> to inject this drug." ) );
    }
}

bool consume_drug_iuse::is_immediate_consumption() const
{
    return true;
}

std::optional<int> consume_drug_iuse::use( Character *p, item &it, map *here,
        const tripoint_bub_ms & ) const
{
    auto need_these = tools_needed;

    // Check prerequisites first.
    for( const auto &tool : need_these ) {
        if( !p->has_amount( tool.first, 1 ) ) {
            p->add_msg_player_or_say( _( "You need %1$s to consume %2$s!" ),
                                      _( "I need a %1$s to consume %2$s!" ),
                                      item::nname( tool.first ),
                                      it.type_name( 1 ) );
            return std::nullopt;
        }
    }
    for( const auto &consumable : charges_needed ) {
        // Amount == -1 means need one, but don't consume it.
        if( !p->has_charges( consumable.first, ( consumable.second == -1 ) ?
                             1 : consumable.second ) ) {
            p->add_msg_player_or_say( _( "You need %1$s to consume %2$s!" ),
                                      _( "I need a %1$s to consume %2$s!" ),
                                      item::nname( consumable.first ),
                                      it.type_name( 1 ) );
            return std::nullopt;
        }
    }
    // Apply the various effects.
    for( const iuse::effect_data &eff : effects ) {
        time_duration dur = eff.duration;
        if( p->has_trait( trait_TOLERANCE ) ) {
            dur *= .8;
        } else if( p->has_trait( trait_LIGHTWEIGHT ) ) {
            dur *= 1.2;
        }
        p->add_effect( eff.id, dur, eff.bp, eff.permanent, eff.intensity );
    }
    //Apply the various damage_over_time
    for( const damage_over_time_data &Dot : damage_over_time ) {
        p->add_damage_over_time( Dot );
    }
    for( const auto &stat_adjustment : stat_adjustments ) {
        p->mod_stat( stat_adjustment.first, stat_adjustment.second );
    }
    for( const auto &field : fields_produced ) {
        const field_type_id fid = field_type_id( field.first );
        for( int i = 0; i < 3; i++ ) {
            point_rel_ms offset( ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  -2, 2 ),
                                 ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  -2, 2 ) );
            here->add_field( p->pos_bub( *here ) + offset, fid, field.second );
        }
    }

    for( const auto &v : vitamins ) {
        const int lo = v.first->RDA_to_default( v.second.first );
        const int high = v.first->RDA_to_default( v.second.second );

        // have to update the daily estimate with the vitamins from the drug as well
        p->metabolism().daily_vitamins[v.first].first += lo;

        p->vitamin_mod( v.first, ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  lo,
                        high ) );
    }

    // Output message.
    p->add_msg_if_player( activation_message.translated(), it.type_name( 1 ) );
    // Consume charges.
    for( const auto &consumable : charges_needed ) {
        if( consumable.second != -1 ) {
            p->use_charges( consumable.first, consumable.second );
        }
    }

    if( !used_up_item.is_null() ) {
        item used_up( used_up_item, ccb::domains::items::birthday( it ) );
        // TODO: Use map aware 'i_add_or_drop' when available
        p->i_add_or_drop( used_up );
    }

    // Uses the moves specified by iuse_actor's definition
    p->mod_moves( -moves );
    return 1;
}

void weigh_self_actor::info( const item &, std::vector<iteminfo> &dump ) const
{
    dump.emplace_back( "DESCRIPTION",
                       _( "Use this item to weigh yourself.  Includes everything you are wearing." ) );
}

std::optional<int> weigh_self_actor::use( Character *p, item &, map *,
        const tripoint_bub_ms & ) const
{
    if( p->is_mounted() ) {
        p->add_msg_if_player( m_info, _( "You cannot weigh yourself while mounted." ) );
        return std::nullopt;
    }
    // this is a weight, either in kgs or in lbs.
    double weight = convert_weight( p->get_weight() );
    if( weight > convert_weight( max_weight ) ) {
        const std::string msg = string_format( _( "ERROR: Max weight of %.0f %s exceeded" ),
                                               convert_weight( max_weight ), weight_units() );
        ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_info, "%s", msg );
    } else {
        p->set_value( "last_weighting_weight_kg",
                      units::to_kilogram( ccb::domains::character::bodyweight_with_bionic( *( p ) ) ) );
        p->set_value( "last_weighting_time", to_turn<int>( calendar::now( p->world() ) ) );

        const std::string msg = string_format( "%.0f %s", weight, weight_units() );
        ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_info, "%s", msg );
    }
    return 0;
}

void weigh_self_actor::load( const JsonObject &jo, const std::string & )
{
    mandatory( jo, false, "max_weight", max_weight );
}

std::unique_ptr<iuse_actor> weigh_self_actor::clone() const
{
    return std::make_unique<weigh_self_actor>( *this );
}

void change_scent_iuse::load( const JsonObject &obj, const std::string & )
{
    scenttypeid = scenttype_id( obj.get_string( "scent_typeid" ) );
    optional( obj, false, "effects", effects );
    optional( obj, false, "moves", moves, 100 );
    optional( obj, false, "charges_to_use", charges_to_use, 1 );
    optional( obj, false, "scent_mod", scent_mod, 0 );
    optional( obj, false, "duration", duration );
    optional( obj, false, "waterproof", waterproof, false );
}

void change_scent_iuse::finalize( const itype_id &my_item_type )
{
    if( !scenttypeid.is_valid() ) {
        debugmsg( "Item %s has invalid scent_typeid '%s'", my_item_type.c_str(),
                  scenttypeid.c_str() );
    }
}

std::optional<int> change_scent_iuse::use( Character *p, item &it, map *,
        const tripoint_bub_ms & ) const
{
    p->set_value( "prev_scent", ccb::domains::character::get_type_of_scent( *(p) ).c_str() );
    if( waterproof ) {
        p->set_value( "waterproof_scent", "true" );
    }
    p->add_effect( effect_masked_scent, duration, false, scent_mod );
    ccb::domains::character::set_type_of_scent( *(p),  scenttypeid );
    p->mod_moves( -moves );
    ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_info,
                              _( "You use the %s to mask your scent" ), it.tname() );

    // Apply the various effects.
    for( const iuse::effect_data &eff : effects ) {
        p->add_effect( eff.id, eff.duration, eff.bp, eff.permanent, eff.intensity );
    }
    return charges_to_use;
}

std::unique_ptr<iuse_actor> change_scent_iuse::clone() const
{
    return std::make_unique<change_scent_iuse>( *this );
}

std::unique_ptr<iuse_actor> effect_on_conditions_actor::clone() const
{
    return std::make_unique<effect_on_conditions_actor>( *this );
}

void effect_on_conditions_actor::load( const JsonObject &obj, const std::string & )
{
    optional( obj, false, "consume", consume, false );
    optional( obj, false, "description", description );
    optional( obj, false, "menu_text", menu_text );
    optional( obj, false, "need_worn", need_worn, false );
    optional( obj, false, "need_wielding", need_wielding, false );
    if( obj.has_member( "effect_on_conditions" ) ) {
        static_cast<void>( obj.get_member( "effect_on_conditions" ) );
    }
}

std::string effect_on_conditions_actor::get_name() const
{
    if( !menu_text.empty() ) {
        return menu_text.translated();
    }
    return iuse_actor::get_name();
}

void effect_on_conditions_actor::info( const item &, std::vector<iteminfo> &dump ) const
{
    dump.emplace_back( "DESCRIPTION", description.translated() );
}

std::optional<int> effect_on_conditions_actor::use( Character *p, item &it,
        map *, const tripoint_bub_ms & ) const
{
    if( it.type->comestible ) {
        debugmsg( "Comestibles are not properly consumed via effect_on_conditions and effect_on_conditions should not be used on items of type comestible until/unless this is resolved.  Rather than a use_action, use the consumption_effect_on_conditions JSON parameter on the comestible" );
        return 0;
    }

    if( need_worn && !p->is_worn( it ) ) {
        p->add_msg_if_player( m_info, _( "You need to wear the %1$s before activating it." ), it.tname() );
        return std::nullopt;
    }
    if( need_wielding && !p->is_wielding( it ) ) {
        p->add_msg_if_player( m_info, _( "You need to wield the %1$s before activating it." ), it.tname() );
        return std::nullopt;
    }
    if( consume ) {
        if( p && !p->has_item( it ) ) {
            return 0;
        }
        return 1;
    }
    return 0;
}

