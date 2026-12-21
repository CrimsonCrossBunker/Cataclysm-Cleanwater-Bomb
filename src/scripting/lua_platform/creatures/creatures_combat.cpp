#include "scripting/lua_platform/creatures/creatures_internal.h"
#include "domains/items/item_reload.h"
#include "domains/combat/ranged.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_sim_ops.h"
#include "domains/systems/rng.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/character.h"
#include "domains/map/map.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

using namespace creatures_service_detail;

namespace creatures_service_detail
{

bool combat_option_present( const sol::object &value )
{
    return value.valid() && value.get_type() != sol::type::lua_nil;
}

sol::object combat_option( const sol::table &options, const std::string_view name )
{
    return options.raw_get<sol::object>( std::string( name ) );
}

void reject_unknown_combat_options(
    const sol::table &options, const std::string_view api_name,
    const std::initializer_list<std::string_view> allowed )
{
    for( const auto &entry : options ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                std::string( api_name ) + " option keys must be strings" );
        }
        const std::string key = entry.first.as<std::string>();
        if( std::find( allowed.begin(), allowed.end(), key ) == allowed.end() ) {
            throw std::invalid_argument(
                std::string( api_name ) + " received unknown option '" + key + "'" );
        }
    }
}

double combat_number_option(
    const sol::object &value, const std::string_view api_name,
    const std::string_view field, const double fallback,
    const double minimum, const double maximum )
{
    if( !combat_option_present( value ) ) {
        return fallback;
    }
    if( value.get_type() != sol::type::number ) {
        throw std::invalid_argument(
            std::string( api_name ) + " option '" + std::string( field ) +
            "' must be a finite number" );
    }
    const double result = value.as<double>();
    if( !std::isfinite( result ) || result < minimum || result > maximum ) {
        throw std::invalid_argument(
            std::string( api_name ) + " option '" + std::string( field ) +
            "' is outside its bounded range" );
    }
    return result;
}

int combat_integer_option(
    const sol::object &value, const std::string_view api_name,
    const std::string_view field, const int fallback,
    const int minimum, const int maximum )
{
    const double number = combat_number_option(
                              value, api_name, field, fallback, minimum, maximum );
    if( std::trunc( number ) != number ) {
        throw std::invalid_argument(
            std::string( api_name ) + " option '" + std::string( field ) +
            "' must be an integer" );
    }
    return static_cast<int>( number );
}

bool combat_boolean_option(
    const sol::object &value, const std::string_view api_name,
    const std::string_view field, const bool fallback )
{
    if( !combat_option_present( value ) ) {
        return fallback;
    }
    if( !value.is<bool>() ) {
        throw std::invalid_argument(
            std::string( api_name ) + " option '" + std::string( field ) +
            "' must be boolean" );
    }
    return value.as<bool>();
}

script_tripoint_coord combat_coordinate_option(
    const sol::object &value, const std::string_view api_name,
    const std::string_view field )
{
    if( !combat_option_present( value ) ||
        !value.is<script_tripoint_coord>() ) {
        throw std::invalid_argument(
            std::string( api_name ) + " option '" + std::string( field ) +
            "' must be an absolute map-square TripointCoord" );
    }
    const script_tripoint_coord coordinate = value.as<script_tripoint_coord>();
    if( coordinate.native_origin() != coords::origin::abs ||
        coordinate.native_scale() != coords::scale::map_square ) {
        throw std::invalid_argument(
            std::string( api_name ) + " option '" + std::string( field ) +
            "' must be an absolute map-square TripointCoord" );
    }
    return coordinate;
}

tripoint_bub_ms combat_bub_position( const ccb::sim::WorldRuntime *world,
                                     const script_tripoint_coord &coordinate )
{
    return world->current_map().get_bub( tripoint_abs_ms( coordinate.to_native() ) );
}

struct character_attack_options {
    bool allow_special = true;
    bool allow_unarmed = true;
    int forced_movecost = -1;
};

struct character_technique_options {
    bool critical = false;
    bool dodge_counter = false;
    bool block_counter = false;
    std::vector<matec_id> blacklist;
};

std::vector<matec_id> read_technique_blacklist_impl( const sol::object &value,
        const std::string_view api_name )
{
    if( !combat_option_present( value ) ) {
        return {};
    }
    if( !value.is<sol::table>() ) {
        throw std::invalid_argument(
            std::string( api_name ) + " blacklist must be an array" );
    }
    const sol::table entries = value.as<sol::table>();
    std::vector<matec_id> result;
    result.reserve( entries.size() );
    for( std::size_t index = 1; index <= entries.size(); ++index ) {
        const sol::object entry = entries.raw_get<sol::object>( index );
        std::string id;
        if( entry.get_type() == sol::type::string ) {
            id = entry.as<std::string>();
        } else if( entry.is<script_game_id>() ) {
            const script_game_id &typed_id = entry.as<script_game_id>();
            if( typed_id.kind() != "martial_art_technique" ) {
                throw std::invalid_argument(
                    std::string( api_name ) + " blacklist GameIds must have "
                    "kind 'martial_art_technique'" );
            }
            id = typed_id.value();
        } else {
            throw std::invalid_argument(
                std::string( api_name ) + " blacklist must be a "
                "dense array of technique ids" );
        }
        // Native selection only compares these raw IDs to its candidates.
        // Empty, unknown, NUL-containing and long strings need no lookup.
        result.emplace_back( id );
    }
    return result;
}

static character_technique_options read_character_technique_options(
    const sol::optional<sol::table> &requested )
{
    character_technique_options result;
    if( !requested ) {
        return result;
    }
    constexpr std::string_view api_name = "services.characters.choose_technique";
    reject_unknown_combat_options(
        *requested, api_name,
    { "critical", "dodge_counter", "block_counter", "blacklist" } );
    result.critical = combat_boolean_option(
                          combat_option( *requested, "critical" ),
                          api_name, "critical", result.critical );
    result.dodge_counter = combat_boolean_option(
                               combat_option( *requested, "dodge_counter" ),
                               api_name, "dodge_counter", result.dodge_counter );
    result.block_counter = combat_boolean_option(
                               combat_option( *requested, "block_counter" ),
                               api_name, "block_counter", result.block_counter );
    result.blacklist = read_technique_blacklist_impl(
                           combat_option( *requested, "blacklist" ), api_name );
    return result;
}

static character_attack_options read_character_attack_options(
    const sol::optional<sol::table> &requested )
{
    character_attack_options result;
    if( !requested ) {
        return result;
    }
    constexpr std::string_view api_name = "services.characters.attack";
    reject_unknown_combat_options(
        *requested, api_name,
    { "allow_special", "allow_unarmed", "forced_movecost" } );
    result.allow_special = combat_boolean_option(
                               combat_option( *requested, "allow_special" ),
                               api_name, "allow_special", result.allow_special );
    result.allow_unarmed = combat_boolean_option(
                               combat_option( *requested, "allow_unarmed" ),
                               api_name, "allow_unarmed", result.allow_unarmed );
    result.forced_movecost = combat_integer_option(
                                 combat_option( *requested, "forced_movecost" ),
                                 api_name, "forced_movecost", result.forced_movecost,
                                 -1, maximum_combat_number );
    return result;
}

sol::table attack_character(
    sol::this_state lua, const game_handle &attacker_handle,
    const game_handle &target_handle, const std::string &technique,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( technique.size() > maximum_combat_string_bytes ||
        technique.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            "services.characters.attack technique is too long or contains NUL" );
    }
    if( !technique.empty() && !matec_id( technique ).is_valid() ) {
        throw std::invalid_argument(
            "services.characters.attack requires a valid martial-art technique id" );
    }
    const character_attack_options options = read_character_attack_options(
            requested_options );
    sol::state_view state( lua );
    std::optional<game_handle_error> attacker_error;
    Character *attacker = resolve_exact_character(
                              attacker_handle, runtime_generation,
                              world_generation, attacker_error );
    if( attacker == nullptr ) {
        return make_game_error_result( state, *attacker_error );
    }
    const native_handle_result<Creature> target = target_handle.resolve_creature(
            runtime_generation, world_generation );
    if( !target ) {
        return make_game_error_result( state, *target.error );
    }
    const bool accepted = attacker->melee_attack(
                              *target.value, options.allow_special,
                              matec_id( technique ), options.allow_unarmed,
                              options.forced_movecost );
    sol::table value = state.create_table();
    value["accepted"] = accepted;
    value["technique"] = technique;
    value["attacker"] = attacker_handle;
    value["target"] = target_handle;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table choose_character_technique(
    sol::this_state lua, const game_handle &attacker_handle,
    const game_handle &target_handle,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const character_technique_options options =
        read_character_technique_options( requested_options );
    sol::state_view state( lua );
    std::optional<game_handle_error> attacker_error;
    const Character *attacker = resolve_exact_character(
                                    attacker_handle, runtime_generation,
                                    world_generation, attacker_error );
    if( attacker == nullptr ) {
        return make_game_error_result( state, *attacker_error );
    }
    const native_handle_result<Creature> target = target_handle.resolve_creature(
            runtime_generation, world_generation );
    if( !target ) {
        return make_game_error_result( state, *target.error );
    }
    const auto [technique, attack_vector, contact_area] =
        ccb::domains::character::pick_technique( *attacker, 
            *target.value, attacker->used_weapon(), options.critical,
            options.dodge_counter, options.block_counter, options.blacklist );

    sol::table value = state.create_table();
    const bool found = !technique.is_empty() && technique != tec_none;
    value["found"] = found;
    value["accepted"] = found;
    value["technique"] = script_game_id(
                             "martial_art_technique", technique.str() );
    value["attack_vector"] = script_game_id(
                                 "attack_vector", attack_vector.str() );
    value["contact_area"] = script_game_id(
                                "sub_body_part", contact_area.str() );
    value["attacker"] = attacker_handle;
    value["target"] = target_handle;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table ranged_attack_character(
    sol::this_state lua, const game_handle &attacker_handle,
    const game_handle &target_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> attacker_error;
    Character *attacker = resolve_exact_character(
                              attacker_handle, runtime_generation,
                              world_generation, attacker_error );
    if( attacker == nullptr ) {
        return make_game_error_result( state, *attacker_error );
    }
    const native_handle_result<Creature> target = target_handle.resolve_creature(
            runtime_generation, world_generation );
    if( !target ) {
        return make_game_error_result( state, *target.error );
    }

    int shots = 0;
    bool attempted = false;
    item_location wielded = attacker->get_wielded_item();
    if( wielded && wielded->is_gun() ) {
        const gun_mode mode = ccb::domains::items::gun_current_mode( *( wielded ) );
        const int available = mode.shots_available( calendar::now( attacker->world() ) );
        if( available > 0 &&
            ccb::domains::items::ammo_sufficient( *( wielded ),  attacker, available * 2 ) ) {
            ccb::sim::WorldRuntime *const rt =
                attacker->world() != nullptr ? attacker->world() :
                runtime_generation.world_runtime();
            if( rt == nullptr || rt->active_map_context() == nullptr ) {
                return make_game_error_result( state, {
                    "unavailable", "No active game map is available"
                } );
            }
            attempted = true;
            map &here = rt->current_map();
            shots = attacker->fire_gun( here, target.value->pos_bub(), mode );
        }
    }
    sol::table value = state.create_table();
    value["attempted"] = attempted;
    value["fired"] = shots;
    value["attacker"] = attacker_handle;
    value["target"] = target_handle;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

struct character_knockback_options {
    int force = 0;
    int stun = 0;
    int dam_mult = 0;
    std::optional<script_tripoint_coord> target;
    std::optional<script_tripoint_coord> direction;
};

static character_knockback_options read_character_knockback_options(
    const sol::optional<sol::table> &requested )
{
    character_knockback_options result;
    if( !requested ) {
        return result;
    }
    constexpr std::string_view api_name = "services.characters.knockback";
    reject_unknown_combat_options(
        *requested, api_name,
    { "force", "stun", "dam_mult", "target", "direction" } );
    result.force = combat_integer_option(
                       combat_option( *requested, "force" ), api_name, "force",
                       result.force, -maximum_combat_radius, maximum_combat_radius );
    result.stun = combat_integer_option(
                      combat_option( *requested, "stun" ), api_name, "stun",
                      result.stun, -maximum_combat_radius, maximum_combat_radius );
    result.dam_mult = combat_integer_option(
                          combat_option( *requested, "dam_mult" ), api_name, "dam_mult",
                          result.dam_mult, -maximum_combat_radius,
                          maximum_combat_radius );
    if( combat_option_present( combat_option( *requested, "target" ) ) ) {
        result.target = combat_coordinate_option(
                            combat_option( *requested, "target" ), api_name, "target" );
    }
    if( combat_option_present( combat_option( *requested, "direction" ) ) ) {
        result.direction = combat_coordinate_option(
                               combat_option( *requested, "direction" ),
                               api_name, "direction" );
    }
    return result;
}

sol::table knockback_character(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const character_knockback_options options =
        read_character_knockback_options( requested_options );
    sol::state_view state( lua );
    const native_handle_result<Creature> resolved =
        handle.resolve_creature( runtime_generation, world_generation );
    if( !resolved ) {
        return make_game_error_result( state, *resolved.error );
    }
    Creature *const creature = resolved.value;
    ccb::sim::WorldRuntime *const rt =
        creature->world() != nullptr ? creature->world() : runtime_generation.world_runtime();
    if( rt == nullptr || rt->active_map_context() == nullptr || rt->sim_ops() == nullptr ) {
        return make_game_error_result( state, {
            "unavailable", "services.characters.knockback requires an active game"
        } );
    }
    map &here = rt->current_map();
    const tripoint_bub_ms actor_position = creature->pos_bub( here );
    const tripoint_bub_ms target = options.target ?
                                   combat_bub_position( rt, *options.target ) : actor_position;
    tripoint_bub_ms direction = options.direction ?
                                combat_bub_position( rt, *options.direction ) : actor_position;
    if( direction == target ) {
        point random_direction( ccb::sim::random::range( here.world(),  -1, 1 ),
                                ccb::sim::random::range( here.world(),  -1, 1 ) );
        while( random_direction == point::zero ) {
            random_direction = point( ccb::sim::random::range( here.world(),  -1, 1 ),
                                      ccb::sim::random::range( here.world(),  -1, 1 ) );
        }
        direction += random_direction;
    }
    rt->sim_ops()->knockback( { direction.x(), direction.y(), direction.z() },
                              { target.x(), target.y(), target.z() },
                              options.force, options.stun, options.dam_mult );
    sol::table value = state.create_table();
    value["target"] = script_tripoint_coord::from_native(
                          coords::origin::abs, coords::scale::map_square,
                          here.get_abs( target ).raw() );
    value["direction"] = script_tripoint_coord::from_native(
                             coords::origin::abs, coords::scale::map_square,
                             here.get_abs( direction ).raw() );
    value["force"] = options.force;
    value["stun"] = options.stun;
    value["dam_mult"] = options.dam_mult;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

struct character_explosion_options {
    double power = 0.0;
    double distance_factor = 0.75;
    int max_noise = 90000000;
    bool fire = false;
    int casing_mass = 0;
    double fragment_mass = 0.005;
    int recovery = 0;
    std::string drop = "null";
    bool emp_blast = false;
    bool scrambler_blast = false;
    bool flashbang = false;
    bool flashbang_avatar_is_immune = false;
    int flashbang_radius = 8;
    std::optional<script_tripoint_coord> target;
};

static void read_character_shrapnel_options(
    const sol::object &requested, character_explosion_options &result )
{
    if( !combat_option_present( requested ) ) {
        return;
    }
    constexpr std::string_view api_name = "services.characters.explosion";
    if( requested.get_type() == sol::type::number ) {
        result.casing_mass = combat_integer_option(
                                 requested, api_name, "shrapnel", result.casing_mass,
                                 0, maximum_combat_noise );
        return;
    }
    if( !requested.is<sol::table>() ) {
        throw std::invalid_argument(
            "services.characters.explosion option 'shrapnel' must be a table" );
    }
    const sol::table shrapnel = requested.as<sol::table>();
    reject_unknown_combat_options(
        shrapnel, api_name,
    { "casing_mass", "fragment_mass", "recovery", "drop" } );
    result.casing_mass = combat_integer_option(
                             combat_option( shrapnel, "casing_mass" ), api_name,
                             "casing_mass", result.casing_mass, 0,
                             maximum_combat_noise );
    result.fragment_mass = combat_number_option(
                               combat_option( shrapnel, "fragment_mass" ), api_name,
                               "fragment_mass", result.fragment_mass, 0.0,
                               maximum_combat_multiplier );
    result.recovery = combat_integer_option(
                          combat_option( shrapnel, "recovery" ), api_name,
                          "recovery", result.recovery, 0, 100 );
    const sol::object drop = combat_option( shrapnel, "drop" );
    if( combat_option_present( drop ) ) {
        if( drop.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.characters.explosion option 'drop' must be a string" );
        }
        result.drop = drop.as<std::string>();
        if( result.drop.size() > maximum_combat_string_bytes ||
            result.drop.find( '\0' ) != std::string::npos ) {
            throw std::invalid_argument(
                "services.characters.explosion option 'drop' is too long" );
        }
    }
}

static character_explosion_options read_character_explosion_options(
    const sol::optional<sol::table> &requested )
{
    character_explosion_options result;
    if( !requested ) {
        return result;
    }
    constexpr std::string_view api_name = "services.characters.explosion";
    reject_unknown_combat_options(
    *requested, api_name, {
        "power", "distance_factor", "max_noise", "fire", "target", "shrapnel",
        "emp_blast", "scrambler_blast", "flashbang",
        "flashbang_avatar_is_immune", "flashbang_radius"
    } );
    result.power = combat_number_option(
                       combat_option( *requested, "power" ), api_name, "power",
                       result.power, -maximum_combat_number, maximum_combat_number );
    result.distance_factor = combat_number_option(
                                 combat_option( *requested, "distance_factor" ),
                                 api_name, "distance_factor", result.distance_factor,
                                 0.0, maximum_combat_multiplier );
    result.max_noise = combat_integer_option(
                           combat_option( *requested, "max_noise" ), api_name,
                           "max_noise", result.max_noise, 0, maximum_combat_noise );
    result.fire = combat_boolean_option(
                      combat_option( *requested, "fire" ), api_name, "fire", result.fire );
    if( combat_option_present( combat_option( *requested, "target" ) ) ) {
        result.target = combat_coordinate_option(
                            combat_option( *requested, "target" ), api_name, "target" );
    }
    read_character_shrapnel_options(
        combat_option( *requested, "shrapnel" ), result );
    result.emp_blast = combat_boolean_option(
                           combat_option( *requested, "emp_blast" ), api_name,
                           "emp_blast", result.emp_blast );
    result.scrambler_blast = combat_boolean_option(
                                 combat_option( *requested, "scrambler_blast" ),
                                 api_name, "scrambler_blast", result.scrambler_blast );
    result.flashbang = combat_boolean_option(
                           combat_option( *requested, "flashbang" ), api_name,
                           "flashbang", result.flashbang );
    result.flashbang_avatar_is_immune = combat_boolean_option(
                                            combat_option( *requested, "flashbang_avatar_is_immune" ), api_name,
                                            "flashbang_avatar_is_immune", result.flashbang_avatar_is_immune );
    result.flashbang_radius = combat_integer_option(
                                  combat_option( *requested, "flashbang_radius" ),
                                  api_name, "flashbang_radius", result.flashbang_radius,
                                  0, maximum_combat_radius );
    return result;
}

sol::table explosion_character(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const character_explosion_options options =
        read_character_explosion_options( requested_options );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const itype_id drop( options.drop );
    if( options.drop != "null" && !drop.is_valid() ) {
        throw std::invalid_argument(
            "services.characters.explosion shrapnel drop must be a valid item id or null" );
    }
    ccb::sim::WorldRuntime *const rt =
        character->world() != nullptr ? character->world() : runtime_generation.world_runtime();
    if( rt == nullptr || rt->active_map_context() == nullptr ) {
        return make_game_error_result( state, {
            "unavailable", "No active game map is available"
        } );
    }
    map &here = rt->current_map();
    const tripoint_bub_ms target = options.target ?
                                   combat_bub_position( rt, *options.target ) :
                                   character->pos_bub( here );
    explosion_data data;
    data.power = static_cast<float>( options.power );
    data.distance_factor = static_cast<float>( options.distance_factor );
    data.max_noise = options.max_noise;
    data.fire = options.fire;
    data.shrapnel = shrapnel_data(
                        options.casing_mass,
                        static_cast<float>( options.fragment_mass ),
                        options.recovery, drop );
    explosion_handler::explosion( character, &here, target, data );
    if( options.emp_blast ) {
        explosion_handler::emp_blast( *rt, target );
    }
    if( options.scrambler_blast ) {
        explosion_handler::scrambler_blast( *rt, target );
    }
    if( options.flashbang ) {
        explosion_handler::flashbang(
            *rt, target,
            options.flashbang_avatar_is_immune && rt->primary_character() != nullptr ?
            &rt->player() : nullptr,
            options.flashbang_radius );
    }
    sol::table value = state.create_table();
    value["queued"] = true;
    value["target"] = script_tripoint_coord::from_native(
                          coords::origin::abs, coords::scale::map_square,
                          here.get_abs( target ).raw() );
    value["power"] = options.power;
    value["distance_factor"] = options.distance_factor;
    value["fire"] = options.fire;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table emit_character(
    sol::this_state lua, const game_handle &handle,
    const std::string &emission, const sol::optional<double> &requested_chance,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( emission.empty() || emission.size() > maximum_combat_string_bytes ||
        emission.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            "services.characters.emit emission must be a bounded string" );
    }
    const double chance = requested_chance.value_or( 1.0 );
    if( !std::isfinite( chance ) || chance < 0.0 ||
        chance > maximum_combat_multiplier ) {
        throw std::invalid_argument(
            "services.characters.emit chance must be finite and within 0..1000" );
    }
    const emit_id requested( emission );
    if( !requested.is_valid() ) {
        throw std::invalid_argument(
            "services.characters.emit requires a valid emission id" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    ccb::sim::WorldRuntime *const rt =
        character->world() != nullptr ? character->world() : runtime_generation.world_runtime();
    if( rt == nullptr || rt->active_map_context() == nullptr ) {
        return make_game_error_result( state, {
            "unavailable", "No active game map is available"
        } );
    }
    map &here = rt->current_map();
    here.emit_field( character->pos_bub( here ), requested,
                     static_cast<float>( chance ) );
    sol::table value = state.create_table();
    value["emission"] = emission;
    value["chance"] = chance;
    value["position"] = script_tripoint_coord::from_native(
                            coords::origin::abs, coords::scale::map_square,
                            character->pos_abs().raw() );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

} // namespace creatures_service_detail

std::vector<matec_id> detail::read_technique_blacklist( const sol::object &value,
        const std::string_view api_name )
{
    return read_technique_blacklist_impl( value, api_name );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
