#include "sim/world/world_runtime.h"
#include "scripting/lua_platform/creatures/creatures_internal.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/creatures/monster.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::creatures_service_detail
{

struct cast_spell_options {
    bool hit_self = false;
    bool targeted = false;
    int min_level = 0;
    std::optional<int> max_level;
    std::optional<std::string> message;
    std::optional<std::string> npc_message;
    std::optional<script_tripoint_coord> target;
};

static std::optional<std::string> combat_message_option(
    const sol::object &value, const std::string_view api_name,
    const std::string_view field )
{
    if( !combat_option_present( value ) ) {
        return std::nullopt;
    }
    if( value.get_type() != sol::type::string ) {
        throw std::invalid_argument(
            std::string( api_name ) + " option '" + std::string( field ) +
            "' must be a string" );
    }
    const std::string result = value.as<std::string>();
    if( result.size() > maximum_combat_string_bytes ||
        result.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            std::string( api_name ) + " option '" + std::string( field ) +
            "' is too long or contains NUL" );
    }
    return result;
}

static cast_spell_options read_cast_spell_options(
    const sol::optional<sol::table> &requested, const std::string_view api_name )
{
    cast_spell_options result;
    if( !requested ) {
        return result;
    }
    reject_unknown_combat_options(
    *requested, api_name, {
        "hit_self", "min_level", "max_level", "message", "npc_message",
        "target", "targeted"
    } );
    result.hit_self = combat_boolean_option(
                          combat_option( *requested, "hit_self" ), api_name,
                          "hit_self", result.hit_self );
    result.min_level = combat_integer_option(
                           combat_option( *requested, "min_level" ), api_name,
                           "min_level", result.min_level, 0, maximum_combat_radius );
    const sol::object max_level = combat_option( *requested, "max_level" );
    if( combat_option_present( max_level ) ) {
        const int value = combat_integer_option(
                              max_level, api_name, "max_level", -1, -1,
                              maximum_combat_radius );
        if( value >= 0 ) {
            result.max_level = value;
        }
    }
    result.message = combat_message_option(
                         combat_option( *requested, "message" ), api_name, "message" );
    result.npc_message = combat_message_option(
                             combat_option( *requested, "npc_message" ), api_name, "npc_message" );
    result.targeted = combat_boolean_option(
                          combat_option( *requested, "targeted" ), api_name,
                          "targeted", result.targeted );
    if( combat_option_present( combat_option( *requested, "target" ) ) ) {
        result.target = combat_coordinate_option(
                            combat_option( *requested, "target" ), api_name, "target" );
    }
    if( result.targeted && result.target ) {
        throw std::invalid_argument(
            std::string( api_name ) + " cannot combine target with targeted=true" );
    }
    if( result.max_level && *result.max_level < result.min_level ) {
        throw std::invalid_argument(
            std::string( api_name ) + " max_level cannot be below min_level" );
    }
    return result;
}

sol::table cast_spell_from_handle(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_spell,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    const spell_caster_kind caster_kind )
{
    const bool is_monster = caster_kind == spell_caster_kind::monster;
    const std::string api_name = is_monster ? "services.monsters.cast_spell" :
                                 "services.characters.cast_spell";
    require_id_kind( requested_spell, "spell", api_name );
    const cast_spell_options options = read_cast_spell_options( requested_options, api_name );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Creature *caster = is_monster ?
                       static_cast<Creature *>( resolve_exact_monster(
                                   handle, runtime_generation, world_generation, error ) ) :
                       static_cast<Creature *>( resolve_exact_character(
                                   handle, runtime_generation, world_generation, error ) );
    if( caster == nullptr ) {
        return make_game_error_result( state, *error );
    }
    fake_spell fake( spell_id( requested_spell.value() ), options.hit_self,
                     options.max_level );
    fake.level = options.min_level;
    if( options.message ) {
        fake.trigger_message = no_translation( *options.message );
    }
    if( options.npc_message ) {
        fake.npc_trigger_message = no_translation( *options.npc_message );
    }
    if( !fake.is_valid() ) {
        throw std::invalid_argument(
            api_name + " requires a valid spell id" );
    }
    spell native_spell = fake.get_spell( *caster, 0 );
    std::optional<tripoint_bub_ms> target;
    ccb::sim::WorldRuntime *const rt =
        caster->world() != nullptr ? caster->world() : runtime_generation.world_runtime();
    if( rt == nullptr || rt->active_map_context() == nullptr ) {
        return make_game_error_result( state, {
            "unavailable", "No active game map is available"
        } );
    }
    map &here = rt->current_map();
    if( options.targeted ) {
        target = native_spell.select_target( caster );
    } else {
        target = options.target ?
                 combat_bub_position( rt, *options.target ) :
                 caster->pos_bub( here );
    }
    sol::table value = state.create_table();
    value["spell"] = requested_spell;
    value["accepted"] = target.has_value();
    value["cancelled"] = options.targeted && !target;
    value["targeted"] = options.targeted;
    value["hit_self"] = options.hit_self;
    value["min_level"] = options.min_level;
    if( !target ) {
        value["target"] = sol::nil;
        if( options.max_level ) {
            value["max_level"] = *options.max_level;
        }
        return make_game_value_result(
                   state, sol::make_object( state, std::move( value ) ) );
    }
    const safe_reference<Creature> caster_ref = caster->get_safe_reference();
    native_spell.cast_all_effects( *caster, *target );
    if( Creature *remaining = caster_ref.get() ) {
        remaining->add_msg_player_or_npc( fake.trigger_message, fake.npc_trigger_message );
    }
    value["target"] = script_tripoint_coord::from_native(
                          coords::origin::abs, coords::scale::map_square,
                          here.get_abs( *target ).raw() );
    if( options.max_level ) {
        value["max_level"] = *options.max_level;
    }
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

struct creature_death_options {
    std::optional<bool> remove_corpse;
    std::optional<bool> suppress_message;
    std::optional<efftype_id> final_effect;
};

static creature_death_options read_creature_death_options(
    const sol::optional<sol::table> &requested, const std::string_view api_name,
    const bool allow_final_effect = false )
{
    creature_death_options result;
    if( !requested ) {
        return result;
    }
    reject_unknown_combat_options(
        *requested, api_name,
    { "remove_corpse", "suppress_message", "supress_message", "final_effect" } );
    const sol::object final_effect = combat_option( *requested, "final_effect" );
    if( combat_option_present( final_effect ) ) {
        if( !allow_final_effect || !final_effect.is<script_game_id>() ) {
            throw std::invalid_argument( "final_effect requires a GameId<effect> on services.characters.die" );
        }
        const script_game_id &effect = final_effect.as<script_game_id>();
        require_id_kind( effect, "effect", std::string( api_name ) );
        result.final_effect = efftype_id( effect.value() );
    }
    const sol::object remove_corpse = combat_option( *requested, "remove_corpse" );
    if( combat_option_present( remove_corpse ) ) {
        result.remove_corpse = combat_boolean_option(
                                   remove_corpse, api_name, "remove_corpse", false );
    }
    const sol::object suppress = combat_option( *requested, "suppress_message" );
    const sol::object legacy_suppress = combat_option( *requested, "supress_message" );
    if( combat_option_present( suppress ) &&
        combat_option_present( legacy_suppress ) &&
        combat_boolean_option( suppress, api_name, "suppress_message", false ) !=
        combat_boolean_option( legacy_suppress, api_name, "supress_message", false ) ) {
        throw std::invalid_argument(
            std::string( api_name ) + " received conflicting suppress_message options" );
    }
    if( combat_option_present( suppress ) ) {
        result.suppress_message = combat_boolean_option(
                                      suppress, api_name, "suppress_message", false );
    } else if( combat_option_present( legacy_suppress ) ) {
        result.suppress_message = combat_boolean_option(
                                      legacy_suppress, api_name, "supress_message", false );
    }
    return result;
}

sol::table die_character(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const creature_death_options options = read_creature_death_options(
            requested_options, "services.characters.die", true );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    character->configure_script_death_flags( options.remove_corpse, options.suppress_message );
    ccb::sim::WorldRuntime *const rt =
        character->world() != nullptr ? character->world() : runtime_generation.world_runtime();
    const shared_ptr_fast<Character> retained =
        rt != nullptr && rt->creatures() != nullptr ?
        rt->creatures()->shared_from( *character ) : shared_ptr_fast<Character>();
    if( !retained || rt->active_map_context() == nullptr ) {
        return make_game_error_result( state, {
            "inactive_character", "The death target is not owned by the active game"
        } );
    }
    const safe_reference<Creature> reference = character->get_safe_reference();
    const character_id identity = character->getID();
    const auto is_dead = []( const Character & who ) {
        return who.is_npc_dead_state();
    };
    const auto revalidate_character = [&]() -> Character * {
        Creature *remaining = reference.get();
        Character *live = remaining ? remaining->as_character() : nullptr;
        return ( live && live->getID() == identity ) ? live : nullptr;
    };
    const bool was_dead = is_dead( *character );
    map &here = rt->current_map();
    character->die( &here, nullptr );
    character = revalidate_character();
    if( !character ) {
        return make_game_error_result( state, {
            "stale_handle", "Death callback removed or replaced its character"
        } );
    }
    if( options.final_effect ) {
        // Story endings apply their permanent marker after the native death attempt.
        character->add_effect( *options.final_effect, 1_turns, true, 0, false );
        character = revalidate_character();
        if( !character ) {
            return make_game_error_result( state, {
                "stale_handle", "Final death effect removed or replaced its character"
            } );
        }
    }
    const bool dead = is_dead( *character );
    sol::table value = state.create_table();
    value["dead"] = dead;
    value["changed"] = !was_dead && dead;
    if( options.remove_corpse ) {
        value["remove_corpse"] = *options.remove_corpse;
    }
    if( options.suppress_message ) {
        value["suppress_message"] = *options.suppress_message;
    }
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table die_monster(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const creature_death_options options = read_creature_death_options(
            requested_options, "services.monsters.die" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    monster *entry = resolve_exact_monster( handle, runtime_generation, world_generation, error );
    if( !entry ) {
        return make_game_error_result( state, *error );
    }
    ccb::sim::WorldRuntime *const rt =
        entry->world() != nullptr ? entry->world() : runtime_generation.world_runtime();
    const shared_ptr_fast<monster> retained =
        rt != nullptr && rt->creatures() != nullptr ?
        rt->creatures()->shared_from( *entry ) : shared_ptr_fast<monster>();
    if( !retained || rt->active_map_context() == nullptr ) {
        return make_game_error_result( state, {
            "inactive_monster", "The death target is not owned by the active game"
        } );
    }
    if( options.remove_corpse ) {
        retained->death_drops = !*options.remove_corpse;
    }
    if( options.suppress_message ) {
        retained->quiet_death = *options.suppress_message;
    }
    const bool was_dead = retained->is_dead();
    map &here = rt->current_map();
    retained->die( &here, nullptr );
    sol::table value = state.create_table();
    value["dead"] = retained->is_dead();
    value["changed"] = !was_dead && retained->is_dead();
    if( options.remove_corpse ) {
        value["remove_corpse"] = *options.remove_corpse;
    }
    if( options.suppress_message ) {
        value["suppress_message"] = *options.suppress_message;
    }
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

sol::table prevent_death_character(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const bool was_dead = character->is_dead_state();
    character->prevent_death();
    sol::table value = state.create_table();
    value["prevented"] = true;
    value["was_dead"] = was_dead;
    value["alive"] = !character->is_dead_state();
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table recalculate_character_enchantments(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    character->recalculate_enchantment_cache();
    sol::table value = state.create_table();
    value["refreshed"] = true;
    value["character"] = handle;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

} // namespace cata::lua_platform::creatures_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM
