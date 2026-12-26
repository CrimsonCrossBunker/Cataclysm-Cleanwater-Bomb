#include "scripting/lua_platform/items/items_internal.h"
#include "domains/systems/debug.h"
#include "domains/items/item_reload.h"
#include "domains/character/character_types.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM



namespace cata::lua_platform::items_service_detail
{

static int item_relation_limit(
    const sol::optional<int> &requested )
{
    const int result =
        requested.value_or( default_item_relation_limit );
    if( result < 0 ) {
        throw std::invalid_argument(
            "services.items.snapshot relation_limit cannot be negative" );
    }
    return std::min( result, maximum_item_relation_limit );
}

std::string bounded_item_text( const std::string &text )
{
    if( utf8_width( text ) <= maximum_item_text_width ) {
        return text;
    }
    return utf8_truncate( text, maximum_item_text_width );
}

static script_unit_value mass_value( const units::mass &value )
{
    return script_unit_value::from_canonical_integer(
               "mass", "milligram",
               units::to_milligram( value ) );
}

static script_unit_value volume_value( const units::volume &value )
{
    return script_unit_value::from_canonical_integer(
               "volume", "milliliter",
               units::to_milliliter( value ) );
}

static script_unit_value money_value( const int cents )
{
    return script_unit_value::from_canonical_integer(
               "money", "cent", cents );
}

static script_unit_value energy_value( const units::energy &value )
{
    return script_unit_value::from_canonical_integer(
               "energy", "millijoule", value.value() );
}

static sol::table typed_string_id_page(
    sol::state_view lua, std::vector<std::string> ids,
    const std::string &kind, const int limit )
{
    std::sort( ids.begin(), ids.end() );
    ids.erase(
        std::unique( ids.begin(), ids.end() ), ids.end() );
    const std::size_t returned = std::min(
                                     ids.size(),
                                     static_cast<std::size_t>( limit ) );
    sol::table items = lua.create_table(
                           static_cast<int>( returned ), 0 );
    for( std::size_t index = 0; index < returned; ++index ) {
        items[index + 1] =
            script_game_id( kind, ids[index] );
    }
    sol::table result = lua.create_table();
    result["items"] = std::move( items );
    result["total"] = ids.size();
    result["returned"] = returned;
    result["limit"] = limit;
    result["truncated"] = returned < ids.size();
    return result;
}

static sol::table item_classification(
    sol::state_view lua, const item &entry )
{
    sol::table result = lua.create_table();
    result["null"] = entry.is_null();
    result["money"] = ccb::domains::items::is_money( entry );
    result["gun"] = entry.is_gun();
    result["firearm"] = ccb::domains::items::is_firearm( entry );
    result["gunmod"] = entry.is_gunmod();
    result["bionic"] = ccb::domains::items::is_bionic( entry );
    result["ammo_belt"] = ccb::domains::items::is_ammo_belt( entry );
    result["holster"] = ccb::domains::items::is_holster( entry );
    result["ammo"] = entry.is_ammo();
    result["magazine"] = entry.is_magazine();
    result["comestible"] = entry.is_comestible();
    result["food"] = entry.is_food();
    result["medication"] = entry.is_medication();
    result["brewable"] = entry.is_brewable();
    result["food_container"] = ccb::domains::items::is_food_container( entry );
    result["ammo_container"] = ccb::domains::items::is_ammo_container( entry );
    result["corpse"] = entry.is_corpse();
    result["armor"] = entry.is_armor();
    result["book"] = entry.is_book();
    result["map"] = ccb::domains::items::is_map( entry );
    result["container"] = entry.is_container();
    result["watertight_container"] =
        ccb::domains::items::is_watertight_container( entry );
    result["container_empty"] =
        ccb::domains::items::is_container_empty( entry );
    result["engine"] = ccb::domains::items::is_engine( entry );
    result["wheel"] = ccb::domains::items::is_wheel( entry );
    result["fuel"] = ccb::domains::items::is_fuel( entry );
    result["toolmod"] = ccb::domains::items::is_toolmod( entry );
    result["irremovable"] = ccb::domains::items::is_irremovable( entry );
    result["salvageable"] = ccb::domains::items::is_salvageable( entry );
    result["craft"] = entry.is_craft();
    result["emissive"] = entry.is_emissive();
    result["deployable"] = ccb::domains::items::is_deployable( entry );
    result["tool"] = entry.is_tool();
    result["transformable"] = ccb::domains::items::is_transformable( entry );
    result["relic"] = entry.is_relic();
    result["seed"] = entry.is_seed();
    result["dangerous"] = ccb::domains::items::is_dangerous( entry );
    result["tainted"] = ccb::domains::items::is_tainted( entry );
    result["soft"] = ccb::domains::items::is_soft( entry );
    result["reloadable"] = ccb::domains::items::is_reloadable( entry );
    result["sided"] = ccb::domains::items::is_sided( entry );
    result["power_armor"] = ccb::domains::items::is_power_armor( entry );
    result["upgrade"] = ccb::domains::items::is_upgrade( entry );
    return result;
}

static void populate_item_nutrition_condition_resources(
    sol::state_view lua, const item &entry, sol::table &result )
{
    if( entry.get_comestible() ) {
        const nutrients effective =
            default_character_compute_effective_nutrients( entry );
        sol::table nutrition = lua.create_table();
        nutrition["calories"] = effective.kcal();
        nutrition["fun"] = ccb::domains::items::get_comestible_fun( entry );
        sol::table vitamins = lua.create_table();
        for( const auto &vitamin : effective.vitamins() ) {
            vitamins[vitamin.first.str()] = vitamin.second;
        }
        nutrition["vitamins"] = std::move( vitamins );
        result["nutrition"] = std::move( nutrition );
    } else {
        result["nutrition"] = sol::nil;
    }

    sol::table condition = lua.create_table();
    condition["damage"] = entry.damage();
    condition["degradation"] = entry.degradation();
    condition["burnt"] = entry.burnt;
    if( ccb::domains::items::base_volume( entry ) > 0_ml ) {
        const int volume_units = ccb::domains::items::base_volume( entry ) / 250_ml;
        const int threshold = std::max( volume_units * 3, 1 );
        condition["burnt_percent"] =
            static_cast<double>( entry.burnt ) * 100.0 /
            static_cast<double>( threshold );
    } else {
        condition["burnt_percent"] = sol::nil;
    }
    condition["damage_level"] = entry.damage_level();
    condition["max_damage"] = entry.max_damage();
    condition["relative_health"] =
        ccb::domains::items::get_relative_health( entry );
    result["condition"] = std::move( condition );

    sol::table resources = lua.create_table();
    resources["ammo_remaining"] =
        entry.ammo_remaining();
    resources["ammo_capacity_remaining"] =
        ccb::domains::items::remaining_ammo_capacity( entry );
    resources["ammo_required"] =
        ccb::domains::items::ammo_required( entry );
    resources["chargeable"] =
        ccb::domains::items::is_chargeable( entry );
    const itype_id current_ammo = entry.ammo_current();
    if( !current_ammo.is_null() ) {
        resources["ammo"] = script_game_id(
                                "item", current_ammo.str() );
    }
    resources["uses_energy"] = ccb::domains::items::uses_energy( entry );
    if( ccb::domains::items::uses_energy( entry ) ) {
        resources["energy"] = energy_value(
                                  ccb::domains::items::energy_remaining( entry,
                                          nullptr, true ) );
    }
    result["resources"] = std::move( resources );
}

static std::string item_faction_owner_name(
    const item &entry, const faction_id &fac_id,
    const ccb::sim::WorldRuntime *const world )
{
    faction_manager *const factions = world != nullptr ? world->factions() : nullptr;
    const faction *const fac = factions != nullptr ? factions->get( fac_id ) : nullptr;
    if( fac == nullptr ) {
        debugmsg( "item::get_owner_name() item %s has no valid nor null faction id",
                  entry.tname() );
        return "no owner";
    }
    return fac->get_name();
}

static void populate_item_relations_and_owners(
    sol::state_view lua, const item &entry, const int relation_limit,
    const ccb::sim::WorldRuntime *world, sol::table &result )
{
    std::vector<std::string> materials;
    materials.reserve( entry.made_of().size() );
    for( const auto &material : entry.made_of() ) {
        materials.push_back( material.first.str() );
    }
    result["materials"] = typed_string_id_page(
                              lua, std::move( materials ),
                              "material", relation_limit );

    std::vector<std::string> type_flags;
    type_flags.reserve( entry.type->get_flags().size() );
    for( const flag_id &flag : entry.type->get_flags() ) {
        type_flags.push_back( flag.str() );
    }
    result["type_flags"] = typed_string_id_page(
                               lua, std::move( type_flags ),
                               "json_flag", relation_limit );

    std::vector<std::string> own_flags;
    own_flags.reserve( entry.get_flags().size() );
    for( const flag_id &flag : entry.get_flags() ) {
        own_flags.push_back( flag.str() );
    }
    result["own_flags"] = typed_string_id_page(
                              lua, std::move( own_flags ),
                              "json_flag", relation_limit );

    std::vector<std::string> faults;
    faults.reserve( entry.faults.size() );
    for( const fault_id &fault : entry.faults ) {
        faults.push_back( fault.str() );
    }
    result["faults"] = typed_string_id_page(
                           lua, std::move( faults ),
                           "fault", relation_limit );

    const std::set<matec_id> entry_techniques =
        ccb::domains::items::get_techniques( entry );
    std::vector<std::string> techniques;
    techniques.reserve( entry_techniques.size() );
    for( const matec_id &technique : entry_techniques ) {
        techniques.push_back( technique.str() );
    }
    result["techniques"] = typed_string_id_page(
                               lua, std::move( techniques ),
                               "martial_art_technique",
                               relation_limit );

    const faction_id owner = entry.get_owner();
    if( !owner.is_null() ) {
        sol::table owner_value = lua.create_table();
        owner_value["id"] =
            script_game_id( "faction", owner.str() );
        owner_value["name"] =
            bounded_item_text( item_faction_owner_name( entry, owner, world ) );
        result["owner"] = std::move( owner_value );
    }
    const faction_id old_owner = entry.get_old_owner();
    if( !old_owner.is_null() ) {
        sol::table owner_value = lua.create_table();
        owner_value["id"] =
            script_game_id( "faction", old_owner.str() );
        owner_value["name"] =
            bounded_item_text( item_faction_owner_name( entry, old_owner, world ) );
        result["old_owner"] = std::move( owner_value );
    }
}

sol::table snapshot_item(
    sol::state_view lua, const item &entry,
    const int relation_limit, const ccb::sim::WorldRuntime *world )
{
    sol::table result = lua.create_table();
    result["uid"] = entry.uid().get_value();
    result["id"] = script_game_id(
                       "item", entry.typeId().str() );
    result["name"] = bounded_item_text( entry.tname() );
    result["color_grading_mask"] = color_grading_mask_to_lua(
                                       lua, entry.get_color_grading_mask() );
    result["display_name"] =
        bounded_item_text( entry.display_name() );
    result["type_name"] =
        bounded_item_text( entry.type_name() );
    result["description"] = bounded_item_text(
                                entry.type->description.translated( 1 ) );

    const item_category &category =
        ccb::domains::items::get_category_shallow( entry );
    sol::table category_value = lua.create_table();
    category_value["id"] = category.get_id().str();
    category_value["name"] = category.name_header();
    result["category"] = std::move( category_value );

    result["charges"] = entry.charges;
    result["count_by_charges"] =
        entry.count_by_charges();
    result["stackable"] = ccb::domains::items::is_stackable( entry );
    result["infinite_charges"] =
        ccb::domains::items::has_infinite_charges( entry );
    result["active"] = entry.is_active();
    result["favorite"] = entry.is_favorite;
    result["weight"] = mass_value( entry.weight() );
    result["weight_without_contents"] =
        mass_value( entry.weight( false ) );
    result["volume"] = volume_value( entry.volume() );
    result["price_pre_cataclysm"] =
        money_value( ccb::domains::items::price( entry, false ) );
    result["price_post_cataclysm"] =
        money_value( ccb::domains::items::price( entry, true ) );
    result["birthday"] =
        script_time_point::from_native( ccb::domains::items::birthday( entry ) );
    result["rot"] =
        script_time_duration::from_native( ccb::domains::items::get_rot( entry ) );
    result["relative_rot"] = ccb::domains::items::get_relative_rot( entry );
    result["goes_bad"] = ccb::domains::items::goes_bad( entry );
    result["fresh"] = ccb::domains::items::is_fresh( entry );
    result["going_bad"] = ccb::domains::items::is_going_bad( entry );
    result["rotten"] = ccb::domains::items::rotten( entry );
    result["conductive"] = ccb::domains::items::conductive( entry );
    result["irradiation"] = entry.irradiation;

    populate_item_nutrition_condition_resources( lua, entry, result );

    result["classification"] =
        item_classification( lua, entry );
    result["contents_count"] =
        ccb::domains::items::num_item_stacks( entry );
    result["pocket_count"] =
        entry.get_contents().size();
    result["relation_limit"] = relation_limit;

    populate_item_relations_and_owners( lua, entry, relation_limit, world, result );
    return result;
}

sol::table item_snapshot_result(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<int> &requested_relation_limit,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const int relation_limit =
        item_relation_limit( requested_relation_limit );
    sol::state_view state( lua );
    const native_handle_result<item> resolved =
        handle.resolve_item(
            runtime_generation, world_generation );
    if( !resolved ) {
        return make_game_error_result(
                   state, *resolved.error );
    }
    return make_game_value_result(
               state, sol::make_object(
                   state, snapshot_item(
                       state, *resolved.value,
                       relation_limit,
                       runtime_generation.world_runtime() ) ) );
}

void require_id_kind(
    const script_game_id &id, const std::string &kind,
    const std::string &api_name )
{
    if( id.kind() != kind ) {
        throw std::invalid_argument(
            api_name + " requires GameId<" + kind + ">" );
    }
    if( !id.is_valid() ) {
        throw std::invalid_argument(
            api_name + " requires a valid GameId<" + kind + ">" );
    }
}

int item_type_food_fun( const script_game_id &requested_id )
{
    require_id_kind(
        requested_id, "item", "services.items.food_fun" );
    const itype_id id( requested_id.value() );
    return id->comestible ? id->comestible->get_fun() : 0;
}

sol::table possible_items_from_group(
    sol::this_state lua, const script_game_id &requested_group,
    const sol::optional<sol::table> &options )
{
    constexpr std::string_view api_name =
        "services.items.possible_from_group";
    require_id_kind(
        requested_group, "item_group", std::string( api_name ) );
    bool native_order = false;
    if( options ) {
        for( const auto &field : *options ) {
            if( field.first.get_type() != sol::type::string ||
                field.first.as<std::string>() != "order" ||
                field.second.get_type() != sol::type::string ) {
                throw std::invalid_argument(
                    std::string( api_name ) + " expects an order string option" );
            }
            const std::string order = field.second.as<std::string>();
            if( order != "id" && order != "native" ) {
                throw std::invalid_argument(
                    std::string( api_name ) + " order must be id or native" );
            }
            native_order = order == "native";
        }
    }
    std::vector<std::string> ids;
    for( const itype *entry : item_group::every_possible_item_from(
             item_group_id( requested_group.value() ) ) ) {
        if( entry != nullptr ) {
            ids.push_back( entry->get_id().str() );
        }
    }
    if( !native_order ) {
        std::sort( ids.begin(), ids.end() );
        ids.erase( std::unique( ids.begin(), ids.end() ), ids.end() );
    }

    sol::state_view state( lua );
    sol::table items = state.create_table(
                           static_cast<int>( ids.size() ), 0 );
    for( std::size_t index = 0; index < ids.size(); ++index ) {
        items[index + 1] = script_game_id( "item", ids[index] );
    }
    sol::table value = state.create_table();
    value["group"] = requested_group;
    value["items"] = std::move( items );
    value["total"] = ids.size();
    return value;
}

} // namespace cata::lua_platform::items_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM
