#include "scripting/lua_platform/items/items_internal.h"
#include "domains/items/item_reload.h"
#include "domains/combat/ranged.h"
#include "sim/world/world_runtime.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"
#include "domains/character/character.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM



namespace cata::lua_platform::items_service_detail
{

sol::table inventory_resources(
    sol::this_state lua, const game_handle &character_handle,
    const script_game_id &type, const std::int64_t quantity,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_id_kind(
        type, "item", "services.inventory.resources" );
    if( quantity < 0 ||
        quantity > maximum_inventory_resource_quantity ) {
        throw std::invalid_argument(
            "services.inventory.resources quantity is outside its limit" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               character_handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }

    const itype_id native( type.value() );
    const int requested = static_cast<int>( quantity );
    sol::table value = state.create_table();
    value["id"] = type;
    value["quantity"] = requested;
    value["amount"] = character->amount_of(
                          native, false,
                          maximum_inventory_resource_quantity );
    value["charges"] = character->charges_of(
                           native,
                           maximum_inventory_resource_quantity );
    value["has_amount"] = character->has_amount(
                              native, requested, false );
    value["has_charges"] = character->has_charges(
                               native, requested );
    value["has_tools"] = character->has_tools(
                             native, requested );
    value["has_components"] =
        character->has_components(
            native, requested );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table inventory_has_items(
    sol::this_state lua, const game_handle &character_handle,
    const script_game_id &type, const std::int64_t count,
    const std::int64_t charges,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name = "services.inventory.has_items";
    require_id_kind( type, "item", std::string( api_name ) );
    if( count < 0 || count > maximum_inventory_resource_quantity ||
        charges < 0 || charges > maximum_inventory_resource_quantity ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " count and charges must be within 0..1000000000" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               character_handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }

    const itype_id native( type.value() );
    const int requested_count = static_cast<int>( count );
    const int requested_charges = static_cast<int>( charges );
    const talker_character_const actor( character );
    bool matches = false;
    if( requested_charges == 0 && item::count_by_charges( native ) ) {
        matches = actor.has_charges( native, requested_count, true );
    } else if( requested_charges > 0 && requested_count == 0 ) {
        matches = actor.has_charges( native, requested_charges, true );
    } else {
        const bool enough_charges = requested_charges == 0 ||
                                    actor.has_charges(
                                        native, requested_charges, true );
        matches = enough_charges &&
                  actor.has_amount( native, requested_count );
    }
    return make_game_value_result(
               state, sol::make_object( state, matches ) );
}

sol::table inventory_has_items_sum(
    sol::this_state lua, const game_handle &character_handle,
    const sol::table &requested_entries,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name = "services.inventory.has_items_sum";
    const std::size_t entry_count = requested_entries.size();
    if( entry_count == 0 || entry_count > maximum_inventory_sum_entries ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires 1..128 weighted item entries" );
    }
    struct weighted_entry {
        script_game_id id;
        double desired = 0.0;
    };
    std::vector<weighted_entry> entries;
    entries.reserve( entry_count );
    for( std::size_t index = 1; index <= entry_count; ++index ) {
        const sol::object row_object = requested_entries[index];
        if( !row_object.is<sol::table>() ) {
            throw std::invalid_argument(
                std::string( api_name ) +
                " entries must be a dense table array" );
        }
        const sol::table row = row_object.as<sol::table>();
        const sol::object id_object = row["item"];
        const sol::object amount_object = row["amount"];
        if( !id_object.is<script_game_id>() ||
            amount_object.get_type() != sol::type::number ) {
            throw std::invalid_argument(
                std::string( api_name ) +
                " entries require item and numeric amount fields" );
        }
        const script_game_id &id = id_object.as<script_game_id>();
        require_id_kind( id, "item", std::string( api_name ) );
        const double desired = amount_object.as<double>();
        if( !std::isfinite( desired ) || desired <= 0.0 ||
            desired > maximum_inventory_resource_quantity ) {
            throw std::invalid_argument(
                std::string( api_name ) +
                " amount must be finite and within (0, 1000000000]" );
        }
        entries.push_back( { id, desired } );
    }

    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               character_handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    temp_crafting_inventory available_inventory = character->crafting_inventory(
            character->pos_bub(), pickup_range );
    ccb::sim::WorldRuntime *const rt =
        character->world() != nullptr ? character->world() : runtime_generation.world_runtime();
    if( rt == nullptr || rt->active_map_context() == nullptr ) {
        return make_game_error_result( state, {
            "unavailable", "No active game map is available"
        } );
    }
    map &here = rt->current_map();
    std::set<vehicle *> vehicles_found;
    for( const wrapped_vehicle &wv : here.get_vehicles() ) {
        if( wv.v->owner == character->get_faction_id() ) {
            for( const tripoint_abs_ms &veh_pt : wv.v->get_points() ) {
                if( optional_vpart_position vp = here.veh_at( veh_pt ) ) {
                    vp->form_inventory( here, available_inventory, vehicles_found );
                }
            }
        }
    }
    double coverage = 0.0;
    for( const weighted_entry &entry : entries ) {
        const itype_id native( entry.id.value() );
        const double count_present = available_inventory.amount_of( native );
        const double charges_present = available_inventory.charges_of( native );
        coverage += std::max( count_present, charges_present ) / entry.desired;
        if( coverage >= 1.0 ) {
            return make_game_value_result(
                       state, sol::make_object( state, true ) );
        }
    }
    return make_game_value_result(
               state, sol::make_object( state, false ) );
}

sol::table inventory_has_software(
    sol::this_state lua, const game_handle &character_handle,
    const script_game_id &software,
    const sol::optional<std::int64_t> &requested_minimum_charges,
    const sol::optional<script_game_id> &requested_device,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name =
        "services.inventory.has_software";
    require_id_kind( software, "item", std::string( api_name ) );
    if( requested_device ) {
        require_id_kind(
            *requested_device, "item", std::string( api_name ) );
    }
    const std::int64_t minimum_charges =
        requested_minimum_charges.value_or( 0 );
    if( minimum_charges < 0 ||
        minimum_charges > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " minimum_charges must be within 0..INT_MAX" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               character_handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const itype_id device = requested_device ?
                            itype_id( requested_device->value() ) :
                            itype_id::NULL_ID();
    const bool present = ccb::domains::character::has_software( *character, 
                             itype_id( software.value() ),
                             static_cast<int>( minimum_charges ), device );
    return make_game_value_result(
               state, sol::make_object( state, present ) );
}

sol::table inventory_has_worn_flag(
    sol::this_state lua, const game_handle &character_handle,
    const script_game_id &requested_flag,
    const sol::optional<script_game_id> &requested_body_part,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name =
        "services.inventory.has_worn_flag";
    require_id_kind(
        requested_flag, "json_flag", std::string( api_name ) );
    if( requested_body_part ) {
        require_id_kind(
            *requested_body_part, "body_part",
            std::string( api_name ) );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               character_handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const flag_id flag( requested_flag.value() );
    const bool present = requested_body_part ?
                         character->worn_with_flag(
                             flag, bodypart_str_id(
                                 requested_body_part->value() ).id() ) :
                         character->worn_with_flag( flag );
    return make_game_value_result(
               state, sol::make_object( state, present ) );
}

sol::table inventory_is_wearing(
    sol::this_state lua, const game_handle &character_handle,
    const script_game_id &requested_item,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_id_kind(
        requested_item, "item", "services.inventory.is_wearing" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               character_handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    return make_game_value_result(
               state, sol::make_object(
                   state, character->is_wearing(
                       itype_id( requested_item.value() ) ) ) );
}

sol::table inventory_has_item_flag(
    sol::this_state lua, const game_handle &character_handle,
    const script_game_id &requested_flag,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_id_kind(
        requested_flag, "json_flag",
        "services.inventory.has_item_flag" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               character_handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    return make_game_value_result(
               state, sol::make_object(
                   state, character->has_item_with_flag(
                       flag_id( requested_flag.value() ) ) ) );
}

sol::table inventory_has_item_type_flag(
    sol::this_state lua, const game_handle &character_handle,
    const script_game_id &requested_flag,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( requested_flag.kind() != "json_flag" ) {
        throw std::invalid_argument(
            "services.inventory.has_item_type_flag requires GameId<json_flag>" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               character_handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    // Native item-flag conditions use cache_has_item_with(), which matches
    // flags declared on item types and treats an invalid flag ID as no filter.
    return make_game_value_result(
               state, sol::make_object(
                   state, character->cache_has_item_with(
                       flag_id( requested_flag.value() ) ) ) );
}

sol::table inventory_category_count(
    sol::this_state lua, const game_handle &character_handle,
    const script_game_id &requested_category,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_id_kind(
        requested_category, "item_category",
        "services.inventory.category_count" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               character_handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const item_category_id category(
        requested_category.value() );
    const std::vector<item *> matches = character->items_with(
    [&category]( const item & entry ) {
        return ccb::domains::items::get_category_shallow( entry ).get_id() == category;
    } );
    return make_game_value_result(
               state, sol::make_object(
                   state, matches.size() ) );
}

static std::optional<aggregate_type> item_radiation_aggregate(
    const std::string_view requested )
{
    if( requested == "first" ) {
        return aggregate_type::FIRST;
    }
    if( requested == "last" ) {
        return aggregate_type::LAST;
    }
    if( requested == "min" ) {
        return aggregate_type::MIN;
    }
    if( requested == "max" ) {
        return aggregate_type::MAX;
    }
    if( requested == "sum" ) {
        return aggregate_type::SUM;
    }
    if( requested == "average" ) {
        return aggregate_type::AVERAGE;
    }
    return std::nullopt;
}

sol::table inventory_item_radiation(
    sol::this_state lua, const game_handle &character_handle,
    const script_game_id &requested_flag,
    const sol::optional<std::string> &requested_aggregate,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_id_kind(
        requested_flag, "json_flag",
        "services.inventory.item_radiation" );
    const std::string aggregate_name =
        requested_aggregate.value_or( "min" );
    const std::optional<aggregate_type> aggregate_kind =
        item_radiation_aggregate( aggregate_name );
    if( !aggregate_kind ) {
        throw std::invalid_argument(
            "services.inventory.item_radiation aggregate must be first, last, min, max, sum, or average" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               character_handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const flag_id flag( requested_flag.value() );
    std::vector<int> values;
    for( item *entry : character->items_with(
    [&flag]( const item & candidate ) {
    return candidate.has_flag( flag );
    } ) ) {
        if( entry != nullptr &&
            ( character->is_worn( *entry ) ||
              character->is_wielding( *entry ) ) ) {
            values.push_back( entry->irradiation );
        }
    }
    sol::table value = state.create_table();
    value["value"] = aggregate( values, *aggregate_kind );
    value["count"] = values.size();
    value["aggregate"] = aggregate_name;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table inventory_wielded_matches(
    sol::this_state lua, const game_handle &character_handle,
    const script_game_id &criterion,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name =
        "services.inventory.wielded_matches";
    const std::string &kind = criterion.kind();
    if( kind != "json_flag" && kind != "weapon_category" &&
        kind != "skill" && kind != "ammunition" && kind != "material" ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires GameId<json_flag|weapon_category|skill|ammunition|material>" );
    }
    if( !criterion.is_valid() ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires a valid criterion GameId" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               character_handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const item_location wielded =
        character->get_wielded_item();
    bool matches = false;
    if( wielded ) {
        const item &entry = *wielded;
        if( kind == "json_flag" ) {
            matches = entry.has_flag(
                          flag_id( criterion.value() ) );
        } else if( kind == "material" ) {
            matches = entry.made_of( material_id( criterion.value() ) ) > 0;
        } else if( kind == "weapon_category" ) {
            matches = entry.typeId()->weapon_category.count(
                          weapon_category_id( criterion.value() ) ) > 0;
        } else if( kind == "skill" ) {
            const skill_id used_skill = entry.is_gun() ?
                                        ccb::domains::items::gun_skill( entry ) :
                                        ccb::domains::items::melee_skill( entry );
            matches = used_skill == skill_id( criterion.value() );
        } else {
            matches = entry.ammo_types().count(
                          ammotype( criterion.value() ) ) > 0;
        }
    }
    return make_game_value_result(
               state, sol::make_object( state, matches ) );
}

sol::table inventory_has_stolen_from(
    sol::this_state lua, const game_handle &holder_handle,
    const game_handle &owner_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *holder = resolve_exact_character(
                            holder_handle, runtime_generation,
                            world_generation, error );
    if( holder == nullptr ) {
        return make_game_error_result( state, *error );
    }
    Character *owner = resolve_exact_character(
                           owner_handle, runtime_generation,
                           world_generation, error );
    if( owner == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::vector<item *> items = holder->inv_dump();
    const bool present = std::any_of(
                             items.begin(), items.end(),
    [owner]( const item * entry ) {
        return entry != nullptr && ccb::domains::items::is_old_owner( *(entry),  *owner, true );
    } );
    return make_game_value_result(
               state, sol::make_object( state, present ) );
}

sol::table inventory_weapon_state(
    sol::this_state lua, const game_handle &character_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               character_handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const item_location wielded = character->get_wielded_item();
    const bool armed = !character->unarmed_attack() && wielded;
    bool can_stow = false;
    bool can_drop = false;
    if( armed ) {
        const std::optional<bionic *> bionic_weapon =
            character->find_bionic_by_uid(
                ccb::domains::character::get_weapon_bionic_uid( *character ) );
        can_stow = bionic_weapon &&
                   ccb::domains::character::can_deactivate_bionic( *character, 
                       **bionic_weapon ).success();
        if( !can_stow ) {
            can_stow = character->can_pickVolume( *wielded );
        }
        can_drop = !wielded->has_flag( flag_NO_UNWIELD );
    }
    sol::table value = state.create_table();
    value["armed"] = armed;
    value["can_stow"] = can_stow;
    value["can_drop"] = can_drop;
    if( wielded ) {
        value["id"] = script_game_id(
                          "item", wielded->typeId().str() );
        value["uid"] = wielded->uid().get_value();
    }
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

} // namespace cata::lua_platform::items_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM
