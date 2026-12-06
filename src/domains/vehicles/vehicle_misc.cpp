#include "domains/vehicles/vehicle.h"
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
#include "domains/map/clzones.h"
#include "domains/systems/color.h"
#include "domains/systems/colony.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/npc/faction.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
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
#include "sim/world/world_runtime.h"


// Methods for setting/getting misc key/value pairs.
void vehicle::set_value( const std::string &key, diag_value value )
{
    values[ key ] = std::move( value );
}

void vehicle::remove_value( const std::string &key )
{
    values.erase( key );
}

diag_value const &vehicle::get_value( const std::string &key ) const
{
    return global_variables::_common_get_value( key, values );
}

diag_value const *vehicle::maybe_get_value( const std::string &key ) const
{
    return global_variables::_common_maybe_get_value( key, values );
}

void vehicle::clear_values()
{
    values.clear();
}

void vehicle::add_chat_topic( const std::string &topic )
{
    chat_topics.emplace_back( topic );
}

void vehicle::recalculate_enchantment_cache()
{
    enchantment_cache.clear();

    for( const auto &elem : effects ) {
        for( const enchantment_id &ench_id : elem.first->enchantments ) {
            const enchantment &ench = ench_id.obj();
            if( ench.is_active( *this, true ) ) {
                enchantment_cache.force_add( ench, *this );
            }
        }
    }

    for( vehicle_part &part : parts ) {
        if( part.removed ) {
            continue;
        }
        for( const enchantment_id &ench_id : part.info().enchantments ) {
            const enchantment &ench = ench_id.obj();
            if( ench.is_active( *this, part.enabled ) && ench.is_vehicle_relevant() ) {
                enchantment_cache.force_add( ench, *this );
            }
        }
    }
}

void vehicle::add_effect( const effect_source &source, const efftype_id &eff_id,
                          const time_duration &dur, bool permanent, int intensity )
{
    if( !eff_id.is_valid() ) {
        debugmsg( "Invalid effect, ID: %s", eff_id.c_str() );
        return;
    }
    const effect_type &type = eff_id.obj();

    // Then check if the effect is blocked by another
    for( auto &elem : effects ) {
        for( const auto &blocked_effect : elem.second.get_blocks_effects() ) {
            if( blocked_effect == eff_id ) {
                // The effect is blocked by another, return
                return;
            }
        }
    }

    bool found = false;
    // Check if we already have it
    auto found_effect = effects.find( eff_id );
    if( found_effect != effects.end() ) {
        found = true;
        effect &e = found_effect->second;
        // If we do, mod the duration, factoring in the mod value
        e.mod_duration( dur * e.get_dur_add_perc() / 100 );
    }

    if( !found ) {
        // If we don't already have it then add a new one

        // Now we can make the new effect for application
        effect e( effect_source( source ), &type, dur, bodypart_str_id::NULL_ID(), permanent, intensity,
                  calendar::now( world() ) );

        effects[eff_id] = e;
    }
}

void vehicle::process_effects()
{
    // id's of all effects to be removed.
    std::vector<efftype_id> rem_ids;

    // Decay/removal of effects
    for( auto &elem : effects ) {
        // Add any effects that others remove to the removal list
        for( const auto &removed_effect : elem.second.get_removes_effects() ) {
            rem_ids.push_back( removed_effect );
        }
        std::vector<bodypart_id> empty_bp;
        effect &e = elem.second;

        // Run decay effects, marking effects for removal as necessary.
        e.decay( rem_ids, empty_bp, calendar::now( world() ), false );
    }

    // Actually remove effects. This should be the last thing done in process_effects().
    for( efftype_id &id : rem_ids ) {
        remove_effect( id );
    }
}

bool vehicle::has_visible_effect()
{
    for( const auto &elem : effects ) {
        if( elem.first->is_show_in_info() ) {
            return true;
        }
    }
    return false;
}

std::vector<std::reference_wrapper<const effect>> vehicle::get_effects() const
{
    std::vector<std::reference_wrapper<const effect>> effs;
    effs.reserve( effects.size() );
    for( const std::pair<const efftype_id, effect> &_it : effects ) {
        effs.emplace_back( _it.second );
    }
    return effs;
}

void vehicle::remove_effect( const efftype_id &eff_id )
{
    effects.erase( eff_id );
}

bool vehicle::has_effect( const efftype_id &eff_id ) const
{
    return effects.count( eff_id );
}

void vehicle::add_tag( const std::string &tag )
{
    tags.insert( tag );
}

bool vehicle::has_tag( const std::string &tag ) const
{
    return tags.count( tag ) > 0;
}

std::string vehicle::disp_name() const
{
    return string_format( _( "the %s" ), name );
}

vpart_display::vpart_display()
    : id( vpart_id::NULL_ID() )
    , variant( vpart_id::NULL_ID()->variants.begin()->second ) {}

vpart_display::vpart_display( const vehicle_part &vp )
    : id( vp.info().id )
    , variant( vp.info().variants.at( vp.variant ) )
    , carried_furn( vp.get_base().get_var( "tied_down_furniture" ) ) {}

std::string vpart_display::get_tileset_id() const
{
    std::string res;
    const size_t variant_size = variant.id.size();
    res.reserve( 4 + id.str().size() + variant_size );
    res.append( "vp_" );
    res.append( id.str() );
    if( variant_size > 0 ) {
        res.append( 1, vehicles::variant_separator );
        res.append( variant.id );
    }
    return res;
}

vpart_display ccb::domains::vehicles::interaction::get_display_of_tile(
    const vehicle &veh_self, const tripoint_rel_ms &dp, const bool rotate,
    const bool include_fake, const bool below_roof, const bool roof )
{
    const int part_idx = veh_self.part_displayed_at( dp, include_fake, below_roof, roof );
    if( part_idx == -1 ) {
        if( veh_self.parts_at_relative( dp, true, include_fake ).empty() ) {
            debugmsg( "no display part at mount (%d, %d)", dp.x(), dp.y() );
        }
        return {};
    }

    const vehicle_part &vp = veh_self.part( part_idx );
    if( vp.hidden ) {
        return {};
    }
    const vpart_info &vpi = vp.info();

    auto variant_it = vpi.variants.find( vp.variant );
    if( variant_it == vpi.variants.end() ) {
        // shouldn't happen but just in case...
        variant_it = vpi.variants.begin();
        const std::string fallback_variant = variant_it->first;
        debugmsg( "part '%s' uses non-existent variant '%s' setting to '%s'",
                  vpi.id.str(), vp.variant, fallback_variant );
        vehicle_part &vp_cast = const_cast<vehicle_part &>( vp );
        vp_cast.variant = fallback_variant;
    }
    const vpart_variant &vv = variant_it->second;

    vpart_display ret( vp );
    ret.is_broken = vp.is_broken();
    ret.is_open = vp.open && vpi.has_flag( VPFLAG_OPENABLE );
    ret.color = ret.is_broken ? vpi.color_broken : vpi.color;

    if( ret.is_open ) { // open door (or similar OPENABLE part)
        ret.symbol = '\'';
        ret.symbol_curses = '\'';
    } else {
        const units::angle direction = rotate ? 270_degrees - veh_self.face.dir() : 0_degrees;
        ret.symbol = vv.get_symbol( direction, ret.is_broken );
        ret.symbol_curses = vpart_variant::get_symbol_curses( ret.symbol );
    }

    // curtain color override
    const int curtains = veh_self.part_with_feature( dp, VPFLAG_CURTAIN, true );
    if( curtains >= 0 ) {
        const vehicle_part &vp_curtain = veh_self.parts[curtains];
        if( !vp_curtain.open && veh_self.part_with_feature( dp, VPFLAG_WINDOW, true ) >= 0 ) {
            ret.color = vp_curtain.info().color;
        }
    }

    // armor color override
    if( options_manager::get_option<bool>( veh_self.world() != nullptr ? veh_self.world()->options() :
                                           nullptr, "VEHICLE_ARMOR_COLOR" ) ) {
        const int parm = veh_self.part_with_feature( dp, VPFLAG_ARMOR, true );
        if( parm != -1 ) {
            const vehicle_part &vp_armor = veh_self.parts[parm];
            ret.color = vp_armor.info().color;
        }
    }

    // blood color override
    if( vp.blood > 200 ) {
        ret.color = c_red;
    } else if( vp.blood > 0 ) {
        ret.color = c_light_red;
    }

    // if cargo has items color is inverted
    const int cargo_part = veh_self.part_with_feature( dp, VPFLAG_CARGO, true );
    if( cargo_part >= 0 && !veh_self.get_items( veh_self.part( cargo_part ) ).empty() ) {
        ret.has_cargo = true;
        ret.color = invert_color( ret.color );
    }

    return ret;
}
