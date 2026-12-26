#include "sim/world/world_runtime.h"
#include "scripting/lua_platform/creatures/creatures_internal.h"
#include "domains/systems/memorial_logger.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character.h"
#include "domains/map/map.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::creatures_service_detail
{

namespace
{

void register_character_basic_actions(
    sol::table &characters,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    characters.set_function(
        "avatar",
        [current_runtime_generation, current_world_generation,
                                require_read]() {
        require_read();
        const game_handle_runtime runtime = current_runtime_generation();
        ccb::sim::WorldRuntime *const rt = runtime.world_runtime();
        if( rt == nullptr || rt->primary_avatar() == nullptr ) {
            throw std::runtime_error( "services.characters.avatar requires an active world" );
        }
        return make_creature_handle(
                   rt->u(), runtime,
                   current_world_generation() );
    } );
    characters.set_function(
        "add_msg_if_player",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
            const std::string & translated_format,
    const std::string & argument ) {
        require_write();
        sol::state_view state( lua_state );
        if( translated_format.size() > maximum_character_message_bytes ||
            argument.size() > maximum_character_message_bytes ) {
            return make_game_error_result( state, {
                "message_too_long",
                "services.characters.add_msg_if_player format and argument must each be at most 8192 bytes"
            } );
        }
        if( translated_format.find( '\0' ) != std::string::npos ||
            argument.find( '\0' ) != std::string::npos ) {
            return make_game_error_result( state, {
                "invalid_message",
                "services.characters.add_msg_if_player format and argument cannot contain NUL"
            } );
        }
        std::optional<game_handle_error> error;
        Character *character = resolve_exact_character(
                                   handle, current_runtime_generation(),
                                   current_world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        character->add_msg_if_player( translated_format, argument );
        return make_game_value_result(
                   state, sol::make_object( state, true ) );
    } );
    characters.set_function(
        "is_in_vehicle",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & handle ) {
        require_read();
        sol::state_view state( lua_state );
        std::optional<game_handle_error> error;
        const Character *character = resolve_exact_character(
                                         handle, current_runtime_generation(),
                                         current_world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        // Native talker_character_const::is_in_vehicle checks this map
        // occupancy directly.  Character::in_vehicle is only a cached
        // passenger flag and is not equivalent.
        ccb::sim::WorldRuntime *const rt =
            character->world() != nullptr ? character->world() :
            current_runtime_generation().world_runtime();
        if( rt == nullptr || rt->active_map_context() == nullptr ) {
            return make_game_error_result( state, {
                "unavailable", "No active game map is available"
            } );
        }
        const map &here = rt->current_map();
        return make_game_value_result(
                   state, sol::make_object(
                       state, here.veh_at( character->pos_bub() ).has_value() ) );
    } );
    characters.set_function(
        "drop_weapon",
        [current_runtime_generation, current_world_generation,
                                     require_write]( sol::this_state lua_state,
    const game_handle & handle ) {
        require_write();
        sol::state_view state( lua_state );
        std::optional<game_handle_error> error;
        Character *character = resolve_exact_character(
                                   handle, current_runtime_generation(),
                                   current_world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        ccb::sim::WorldRuntime *const rt =
            character->world() != nullptr ? character->world() :
            current_runtime_generation().world_runtime();
        if( rt == nullptr || rt->primary_character() == nullptr ||
            character != &rt->player() ) {
            return make_game_error_result( state, {
                "wrong_target",
                "services.characters.drop_weapon requires the current player Character"
            } );
        }
        item_location wielded = character->get_wielded_item();
        const bool dropped = static_cast<bool>( wielded );
        if( wielded ) {
            retire_item_handle_identity( *wielded );
        }
        // Share the legacy effect's immediate deliberate map drop, including
        // its empty-weapon path and item-drop notification semantics.
        talk_function::drop_player_weapon( *character );
        if( dropped ) {
            character->invalidate_crafting_inventory();
            bump_item_query_mutation_epoch();
        }
        sol::table value = state.create_table();
        value["dropped"] = dropped;
        return make_game_value_result(
                   state, sol::make_object( state, std::move( value ) ) );
    } );
}

void register_character_social_and_lookup(
    sol::table &characters,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    characters.set_function(
        "intimidation",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & handle ) {
        require_read();
        sol::state_view state( lua_state );
        std::optional<game_handle_error> error;
        const Character *character = resolve_exact_character(
                                         handle, current_runtime_generation(),
                                         current_world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        return make_game_value_result( state, sol::make_object( state,
                                       ccb::domains::character::intimidation( *character ) ) );
    } );
    characters.set_function(
        "kill_experience",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & handle ) {
        require_read();
        sol::state_view state( lua_state );
        std::optional<game_handle_error> error;
        Character *character = resolve_exact_character( handle, current_runtime_generation(),
                               current_world_generation(), error );
        if( !character ) {
            return make_game_error_result( state, *error );
        }
        return make_game_value_result( state,
                                       sol::make_object( state, talker::create( character )->get_kill_xp() ) );
    } );
    characters.set_function(
        "open_topic",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const std::string & topic ) {
        require_write();
        if( topic.empty() ) {
            throw std::invalid_argument( "services.characters.open_topic requires a topic" );
        }
        sol::state_view state( lua_state );
        std::optional<game_handle_error> error;
        Character *character = resolve_exact_character( handle, current_runtime_generation(),
                               current_world_generation(), error );
        if( !character ) {
            return make_game_error_result( state, *error );
        }
        const bool opened = character->script_actor_kind() == "avatar";
        ccb::sim::WorldRuntime *const rt =
            character->world() != nullptr ? character->world() :
            current_runtime_generation().world_runtime();
        if( opened && rt != nullptr && rt->primary_avatar() != nullptr &&
            rt->sim_ops() != nullptr ) {
            rt->sim_ops()->talk_to_topics( rt->u(), { topic } );
        }
        return make_game_value_result( state, sol::make_object( state, opened ) );
    } );
    characters.set_function(
        "snapshot",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const sol::optional<int> &body_part_limit ) {
        require_read();
        return character_snapshot_result(
                   lua_state, handle, body_part_limit,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    characters.set_function(
        "by_id",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const std::int64_t id ) {
        require_read();
        return character_by_id(
                   lua_state, id, current_runtime_generation(),
                   current_world_generation() );
    } );
    characters.set_function(
        "nearby",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state,
            const game_handle & observer,
    const sol::optional<sol::table> &options ) {
        require_read();
        return nearby_characters(
                   lua_state, observer, options, current_runtime_generation(),
                   current_world_generation() );
    } );
    characters.set_function(
        "count_nearby",
        [current_runtime_generation,
         current_world_generation,
         require_read](
            sol::this_state lua_state,
            const script_tripoint_coord & origin,
            const sol::optional<game_handle> &observer,
    const sol::optional<sol::table> &options ) {
        require_read();
        return count_nearby_characters(
                   lua_state, origin, observer, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
}

void register_character_combat_queries(
    sol::table &characters,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read )
{
    characters.set_function(
        "training_offers",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state,
            const game_handle & trainer,
    const game_handle & student ) {
        require_read();
        return character_training_offers(
                   lua_state, trainer, student,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    characters.set_function(
        "can_see_location",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state,
            const game_handle & observer,
    const script_tripoint_coord & position ) {
        require_read();
        return character_can_see_location(
                   lua_state, observer, position,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    characters.set_function(
        "armor",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
            const script_game_id & damage_type,
    const script_game_id & body_part ) {
        require_read();
        return character_armor(
                   lua_state, handle, damage_type, body_part,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    characters.set_function(
        "coverage",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & body_part ) {
        require_read();
        return character_coverage(
                   lua_state, handle, body_part,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    characters.set_function(
        "limb_score",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
            const script_game_id & score,
    const sol::optional<std::string> &body_part_type ) {
        require_read();
        return character_limb_score(
                   lua_state, handle, score, body_part_type,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    characters.set_function(
        "consumption_count",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
            const sol::optional<script_game_id> &item,
    const sol::optional<script_time_duration> &window ) {
        require_read();
        return character_consumption_count(
                   lua_state, handle, item, window,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    characters.set_function(
        "enchantment_value",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
            const std::string & key,
    const sol::optional<double> &base ) {
        require_read();
        return character_enchantment_value(
                   lua_state, handle, key, base,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
}

void register_character_stat_mutations(
    sol::table &characters,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_write )
{
    characters.set_function(
        "adjust",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const sol::table & adjustments ) {
        require_write();
        return adjust_character(
                   lua_state, handle, adjustments,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    characters.set_function(
        "set_demographics",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const sol::table & updates ) {
        require_write();
        return set_character_demographics(
                   lua_state, handle, updates,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    characters.set_function(
        "set_attributes",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const sol::table & values ) {
        require_write();
        return change_character_attributes(
                   lua_state, handle, values, false,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    characters.set_function(
        "modify_attributes",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const sol::table & deltas ) {
        require_write();
        return change_character_attributes(
                   lua_state, handle, deltas, true,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    characters.set_function(
        "set_kill_xp",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const std::int64_t value ) {
        require_write();
        return change_character_kill_xp(
                   lua_state, handle, value, false,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    characters.set_function(
        "modify_kill_xp",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const std::int64_t delta ) {
        require_write();
        return change_character_kill_xp(
                   lua_state, handle, delta, true,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
}

void register_character_health_and_memorial(
    sol::table &characters,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_write )
{
    characters.set_function(
        "heal",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & body_part, const int amount ) {
        require_write();
        return heal_character(
                   lua_state, handle, body_part, amount,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    characters.set_function(
        "heal_all",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle, const int amount ) {
        require_write();
        sol::state_view state( lua_state );
        std::optional<game_handle_error> error;
        Character *character = resolve_exact_character(
                                   handle, current_runtime_generation(), current_world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        character->healall( amount );
        return make_game_value_result( state, sol::make_object( state, true ) );
    } );
    characters.set_function(
        "hurt_all",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle, const int amount ) {
        require_write();
        sol::state_view state( lua_state );
        std::optional<game_handle_error> error;
        Character *character = resolve_exact_character(
                                   handle, current_runtime_generation(), current_world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        character->hurtall( amount, nullptr );
        return make_game_value_result( state, sol::make_object( state, true ) );
    } );
    characters.set_function(
        "add_memorial",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle, const std::string & male,
    const std::string & female ) {
        require_write();
        sol::state_view state( lua_state );
        std::optional<game_handle_error> error;
        const Character *character = resolve_exact_character(
                                         handle, current_runtime_generation(), current_world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        const bool is_avatar = character->script_actor_kind() == "avatar";
        ccb::sim::WorldRuntime *const rt =
            character->world() != nullptr ? character->world() :
            current_runtime_generation().world_runtime();
        if( is_avatar && rt != nullptr && rt->memorial() != nullptr ) {
            rt->memorial()->add( male, female );
        }
        return make_game_value_result( state, sol::make_object( state, is_avatar ) );
    } );
}

void register_character_gender_services(
    sol::table &characters,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    characters.set_function(
        "get_gender",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & handle ) {
        require_read();
        return get_character_gender(
                   lua_state, handle, current_runtime_generation(),
                   current_world_generation() );
    } );
    characters.set_function(
        "set_gender",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle, const std::string & gender ) {
        require_write();
        return set_character_gender(
                   lua_state, handle, gender, current_runtime_generation(),
                   current_world_generation() );
    } );
}

} // namespace

void register_character_query_services(
    sol::table &characters,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    register_character_basic_actions(
        characters, current_runtime_generation, current_world_generation,
        require_read, require_write );
    register_character_social_and_lookup(
        characters, current_runtime_generation, current_world_generation,
        require_read, require_write );
    register_character_gender_services(
        characters, current_runtime_generation, current_world_generation,
        require_read, require_write );
    register_character_combat_queries(
        characters, current_runtime_generation, current_world_generation,
        require_read );
    register_character_stat_mutations(
        characters, current_runtime_generation, current_world_generation,
        require_write );
    register_character_health_and_memorial(
        characters, current_runtime_generation, current_world_generation,
        require_write );
}

} // namespace cata::lua_platform::creatures_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM
