#include "scripting/lua_platform/world_content/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

void world_content_transaction::impl::apply_vehicle_part_basic_fields(
    const vehicle_part_data &source, vpart_info &native )
{
    if( source.name ) {
        native.name_ = source.name->native();
    }
    if( source.description ) {
        native.description = source.description->native();
    }
    if( source.item ) {
        native.base_item = itype_id( *source.item );
    }
    if( source.remove_as ) {
        native.removed_item = itype_id( *source.remove_as );
    }
    if( source.location ) {
        native.location = vpart_location_id( *source.location );
    }
    if( source.looks_like ) {
        native.looks_like = *source.looks_like;
    }
    if( source.color ) {
        native.color = color_from_string( *source.color, report_color_error::no );
    }
    if( source.broken_color ) {
        native.color_broken = color_from_string( *source.broken_color, report_color_error::no );
    }
    if( source.fuel_type ) {
        native.fuel_type = itype_id( *source.fuel_type );
    }
    if( source.default_ammo ) {
        native.default_ammo = itype_id( *source.default_ammo );
    }
    if( source.durability ) {
        native.durability = *source.durability;
    }
    if( source.size_ml ) {
        native.size = units::from_milliliter( *source.size_ml );
    }
    if( source.folded_volume_ml ) {
        native.folded_volume = units::from_milliliter( *source.folded_volume_ml );
    }
    if( source.damage_modifier ) {
        native.dmg_mod = *source.damage_modifier;
    }
    if( source.power_watts ) {
        native.power = units::from_watt( static_cast<std::int64_t>( *source.power_watts ) );
    }
    if( source.epower_watts ) {
        native.epower = units::from_watt( static_cast<std::int64_t>( *source.epower_watts ) );
    }
    if( source.energy_consumption_watts ) {
        native.energy_consumption = units::from_watt(
                                        static_cast<std::int64_t>( *source.energy_consumption_watts ) );
    }
    if( source.bonus ) {
        native.bonus = *source.bonus;
    }
    if( source.light_color ) {
        native.light_color = {
            ( *source.light_color )[0] / 255.0f,
            ( *source.light_color )[1] / 255.0f,
            ( *source.light_color )[2] / 255.0f
        };
    }
    if( source.cargo_weight_modifier ) {
        native.cargo_weight_modifier = *source.cargo_weight_modifier;
    }
    if( source.cargo_spoil_multiplier ) {
        native.cargo_spoil_multiplier = *source.cargo_spoil_multiplier;
    }
    if( source.comfort ) {
        native.comfort = *source.comfort;
    }
    if( source.floor_bedding_warmth_celsius ) {
        native.floor_bedding_warmth = units::from_celsius_delta(
                                          *source.floor_bedding_warmth_celsius );
    }
    if( source.bonus_fire_warmth_feet_celsius ) {
        native.bonus_fire_warmth_feet = units::from_celsius_delta(
                                            *source.bonus_fire_warmth_feet_celsius );
    }
    if( source.default_tint_color ) {
        native.default_tint_color_string = *source.default_tint_color;
    }
}

void world_content_transaction::impl::apply_vehicle_part_collections_and_flags(
    const vehicle_part_data &source, vpart_info &native, std::string &error )
{
    if( source.emissions ) {
        native.emissions.clear();
        for( const std::string &emission : *source.emissions ) {
            native.emissions.emplace( emission );
        }
    }
    if( !detail::apply_platform_collection_patch(
            native.emissions,
            source.extend_emissions ? &*source.extend_emissions : nullptr,
            source.delete_emissions ? &*source.delete_emissions : nullptr,
    []( const std::string & value ) {
        return emit_id( value );
    },
    "vehicle part emissions", error ) ) {
        throw std::runtime_error( error );
    }
    if( source.exhaust ) {
        native.exhaust.clear();
        for( const std::string &ex : *source.exhaust ) {
            native.exhaust.emplace( ex );
        }
    }
    if( !detail::apply_platform_collection_patch(
            native.exhaust,
            source.extend_exhaust ? &*source.extend_exhaust : nullptr,
            source.delete_exhaust ? &*source.delete_exhaust : nullptr,
    []( const std::string & value ) {
        return emit_id( value );
    },
    "vehicle part exhaust", error ) ) {
        throw std::runtime_error( error );
    }
    if( source.categories ) {
        native.categories.clear();
        for( const std::string &category : *source.categories ) {
            native.categories.emplace( category );
        }
    }
    if( !detail::apply_platform_collection_patch(
            native.categories,
            source.extend_categories ? &*source.extend_categories : nullptr,
            source.delete_categories ? &*source.delete_categories : nullptr,
    []( const std::string & value ) {
        return value;
    },
    "vehicle part categories", error ) ) {
        throw std::runtime_error( error );
    }
    if( source.flags ) {
        native.flags.clear();
        for( const std::string &flag : *source.flags ) {
            native.flags.emplace( flag );
        }
    }
    if( !detail::apply_platform_collection_patch(
            native.flags,
            source.extend_flags ? &*source.extend_flags : nullptr,
            source.delete_flags ? &*source.delete_flags : nullptr,
    []( const std::string & value ) {
        return value;
    },
    "vehicle part flags", error ) ) {
        throw std::runtime_error( error );
    }
    native.bitflags.reset();
    for( const std::string &flag : native.flags ) {
        native.set_flag( flag );
    }
    native.has_activation_handler = !source.activation_handler.empty();
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
