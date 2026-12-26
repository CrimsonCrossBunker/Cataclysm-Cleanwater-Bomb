#include "scripting/lua_platform/npcs/npcs_internal.h"
#include "domains/npc/npc.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::npcs_detail
{

namespace
{

void validate_npc_name( const std::string_view name )
{
    if( name.empty() ) {
        throw std::invalid_argument(
            "services.npcs.rename name cannot be empty" );
    }
    if( name.size() > maximum_npc_name_bytes ) {
        throw std::invalid_argument(
            "services.npcs.rename name exceeds 256 bytes" );
    }
    if( std::any_of(
    name.begin(), name.end(), []( const unsigned char ch ) {
    return ch < 0x20U || ch == 0x7fU;
} ) ) {
        throw std::invalid_argument(
            "services.npcs.rename name cannot contain control characters" );
    }
}

sol::table rename_npc(
    sol::this_state lua, const game_handle &handle,
    const std::string &requested_name,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    validate_npc_name( requested_name );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = resolve_exact_npc(
                     handle, runtime_generation,
                     world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::string before = entry->identity().name;
    entry->identity().name = requested_name;
    sol::table value = state.create_table();
    value["before"] = before;
    value["after"] = entry->identity().name;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

std::optional<npc_attitude> parse_attitude(
    const std::string_view requested )
{
    static const std::vector<std::pair<std::string_view, npc_attitude>>
    values = {
        { "NPCATT_NULL", NPCATT_NULL },
        { "null", NPCATT_NULL },
        { "NPCATT_TALK", NPCATT_TALK },
        { "talk", NPCATT_TALK },
        { "NPCATT_FOLLOW", NPCATT_FOLLOW },
        { "follow", NPCATT_FOLLOW },
        { "NPCATT_LEAD", NPCATT_LEAD },
        { "lead", NPCATT_LEAD },
        { "NPCATT_WAIT", NPCATT_WAIT },
        { "wait", NPCATT_WAIT },
        { "NPCATT_MUG", NPCATT_MUG },
        { "mug", NPCATT_MUG },
        { "NPCATT_WAIT_FOR_LEAVE", NPCATT_WAIT_FOR_LEAVE },
        { "wait_for_leave", NPCATT_WAIT_FOR_LEAVE },
        { "NPCATT_KILL", NPCATT_KILL },
        { "kill", NPCATT_KILL },
        { "NPCATT_FLEE", NPCATT_FLEE },
        { "flee", NPCATT_FLEE },
        { "NPCATT_HEAL", NPCATT_HEAL },
        { "heal", NPCATT_HEAL },
        { "NPCATT_ACTIVITY", NPCATT_ACTIVITY },
        { "activity", NPCATT_ACTIVITY },
        { "NPCATT_FLEE_TEMP", NPCATT_FLEE_TEMP },
        { "flee_temp", NPCATT_FLEE_TEMP },
        { "NPCATT_RECOVER_GOODS", NPCATT_RECOVER_GOODS },
        { "recover_goods", NPCATT_RECOVER_GOODS }
    };
    const auto found = std::find_if(
                           values.begin(), values.end(),
    [requested]( const auto & entry ) {
        return entry.first == requested;
    } );
    if( found == values.end() ) {
        return std::nullopt;
    }
    return found->second;
}

sol::table set_npc_attitude(
    sol::this_state lua, const game_handle &handle,
    const std::string_view requested_attitude,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const std::optional<npc_attitude> attitude =
        parse_attitude( requested_attitude );
    if( !attitude ) {
        throw std::invalid_argument(
            "services.npcs.set_attitude received an unknown attitude" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = resolve_exact_npc(
                     handle, runtime_generation,
                     world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const npc_attitude before =
        entry->get_attitude();
    entry->set_attitude( *attitude );
    sol::table value = state.create_table();
    value["before"] = npc_attitude_id( before );
    value["after"] =
        npc_attitude_id(
            entry->get_attitude() );
    value["changed"] =
        before != entry->get_attitude();
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

struct opinion_deltas {
    std::optional<int> trust;
    std::optional<int> fear;
    std::optional<int> value;
    std::optional<int> anger;
    std::optional<int> owed;
    std::optional<int> sold;
};

opinion_deltas read_opinion_deltas(
    const sol::table &requested )
{
    opinion_deltas result;
    for( const auto &entry : requested ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.npcs.modify_opinion option keys must be strings" );
        }
        const std::string key =
            entry.first.as<std::string>();
        if( key != "trust" && key != "fear" &&
            key != "value" && key != "anger" &&
            key != "owed" && key != "sold" ) {
            throw std::invalid_argument(
                "services.npcs.modify_opinion received unknown option '" +
                key + "'" );
        }
        if( !entry.second.is<int>() ) {
            throw std::invalid_argument(
                "services.npcs.modify_opinion option '" + key +
                "' must be an integer" );
        }
        const int delta = entry.second.as<int>();
        if( delta < -maximum_opinion_delta ||
            delta > maximum_opinion_delta ) {
            throw std::invalid_argument(
                "services.npcs.modify_opinion option '" + key +
                "' must be within -1000000..1000000" );
        }
        if( key == "trust" ) {
            result.trust = delta;
        } else if( key == "fear" ) {
            result.fear = delta;
        } else if( key == "value" ) {
            result.value = delta;
        } else if( key == "anger" ) {
            result.anger = delta;
        } else if( key == "owed" ) {
            result.owed = delta;
        } else {
            result.sold = delta;
        }
    }
    if( !result.trust && !result.fear &&
        !result.value && !result.anger &&
        !result.owed && !result.sold ) {
        throw std::invalid_argument(
            "services.npcs.modify_opinion requires at least one delta" );
    }
    return result;
}

int adjusted_opinion_value(
    const int current, const int delta,
    const bool nonnegative )
{
    const std::int64_t adjusted =
        static_cast<std::int64_t>( current ) +
        static_cast<std::int64_t>( delta );
    const std::int64_t minimum =
        nonnegative ? 0 :
        std::numeric_limits<int>::min();
    return static_cast<int>(
               std::clamp<std::int64_t>(
                   adjusted, minimum,
                   std::numeric_limits<int>::max() ) );
}

sol::table modify_npc_opinion(
    sol::this_state lua, const game_handle &handle,
    const sol::table &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const opinion_deltas deltas =
        read_opinion_deltas( requested );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = resolve_exact_npc(
                     handle, runtime_generation,
                     world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    sol::table before =
        snapshot_opinion(
            state, entry->op_of_u );
    entry = resolve_exact_npc(
                handle, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( deltas.trust ) {
        entry->op_of_u.trust =
            adjusted_opinion_value(
                entry->op_of_u.trust,
                *deltas.trust, false );
    }
    if( deltas.fear ) {
        entry->op_of_u.fear =
            adjusted_opinion_value(
                entry->op_of_u.fear,
                *deltas.fear, false );
    }
    if( deltas.value ) {
        entry->op_of_u.value =
            adjusted_opinion_value(
                entry->op_of_u.value,
                *deltas.value, false );
    }
    if( deltas.anger ) {
        entry->op_of_u.anger =
            adjusted_opinion_value(
                entry->op_of_u.anger,
                *deltas.anger, false );
    }
    if( deltas.owed ) {
        entry->op_of_u.owed =
            adjusted_opinion_value(
                entry->op_of_u.owed,
                *deltas.owed, false );
    }
    if( deltas.sold ) {
        entry->op_of_u.sold =
            adjusted_opinion_value(
                entry->op_of_u.sold,
                *deltas.sold, true );
    }
    const npc_opinion after = entry->op_of_u;
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["after"] = snapshot_opinion( state, after );
    value["effective"] = snapshot_opinion( state, after );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table add_npc_debt(
    sol::this_state lua, const game_handle &handle, const int amount,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name = "services.npcs.add_debt";
    if( amount < -maximum_opinion_delta ||
        amount > maximum_opinion_delta ) {
        throw std::invalid_argument(
            "services.npcs.add_debt amount must be within -1000000..1000000" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = resolve_exact_npc(
                     handle, runtime_generation,
                     world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const int before = entry->op_of_u.owed;
    const std::int64_t adjusted =
        static_cast<std::int64_t>( before ) + amount;
    if( adjusted < std::numeric_limits<int>::min() ||
        adjusted > std::numeric_limits<int>::max() ) {
        return make_game_error_result( state, {
            "numeric_overflow",
            std::string( api_name ) + " would overflow native debt"
        } );
    }
    entry->op_of_u.owed = static_cast<int>( adjusted );
    sol::table value = state.create_table();
    value["amount"] = amount;
    value["before"] = before;
    value["after"] = entry->op_of_u.owed;
    value["changed"] = before != entry->op_of_u.owed;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table add_npc_faction_rep(
    sol::this_state lua, const game_handle &handle, const int amount,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( amount < -maximum_opinion_delta ||
        amount > maximum_opinion_delta ) {
        throw std::invalid_argument(
            "services.npcs.add_faction_rep amount must be within -1000000..1000000" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = resolve_exact_npc(
                     handle, runtime_generation,
                     world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    faction *fac = entry->get_faction();
    if( fac == nullptr ) {
        return make_game_error_result( state, {
            "missing_faction", "The NPC has no faction"
        } );
    }
    auto checked_add = [amount]( const int before ) -> std::optional<int> {
        const std::int64_t after =
        static_cast<std::int64_t>( before ) + amount;
        if( after < std::numeric_limits<int>::min() ||
            after > std::numeric_limits<int>::max() )
        {
            return std::nullopt;
        }
        return static_cast<int>( after );
    };
    const std::optional<int> likes_after = checked_add( fac->likes_u );
    const std::optional<int> respects_after = checked_add( fac->respects_u );
    const std::optional<int> trusts_after = checked_add( fac->trusts_u );
    if( !likes_after || !respects_after || !trusts_after ) {
        return make_game_error_result( state, {
            "numeric_overflow", "The faction reputation update would overflow"
        } );
    }
    const int likes_before = fac->likes_u;
    const int respects_before = fac->respects_u;
    const int trusts_before = fac->trusts_u;
    if( !fac->lone_wolf_faction ) {
        fac->likes_u = *likes_after;
        fac->respects_u = *respects_after;
        fac->trusts_u = *trusts_after;
    }
    sol::table value = state.create_table();
    value["amount"] = amount;
    value["changed"] = !fac->lone_wolf_faction && amount != 0;
    value["before"] = state.create_table_with(
                          "likes", likes_before,
                          "respects", respects_before,
                          "trusts", trusts_before );
    value["after"] = state.create_table_with(
                         "likes", fac->likes_u,
                         "respects", fac->respects_u,
                         "trusts", fac->trusts_u );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table set_npc_class(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_class,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name = "services.npcs.set_class";
    require_npc_domain_id( requested_class, "npc_class", api_name );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = resolve_exact_npc(
                     handle, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const npc_class_id before = entry->myclass;
    entry->myclass = npc_class_id( requested_class.value() );
    sol::table value = state.create_table();
    value["before"] = script_game_id( "npc_class", before.str() );
    value["after"] = script_game_id( "npc_class", entry->myclass.str() );
    value["changed"] = before != entry->myclass;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table set_npc_faction(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_faction,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name = "services.npcs.set_faction";
    require_npc_domain_id( requested_faction, "faction", api_name );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = resolve_exact_npc(
                     handle, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const faction_id before = entry->get_fac_id();
    entry->set_fac( faction_id( requested_faction.value() ) );
    const faction_id after = entry->get_fac_id();
    sol::table value = state.create_table();
    value["before"] = script_game_id( "faction", before.str() );
    value["after"] = script_game_id( "faction", after.str() );
    value["changed"] = before != after;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

void validate_npc_topic( const std::string_view topic )
{
    if( topic.empty() || topic.size() > maximum_npc_topic_bytes ||
    std::any_of( topic.begin(), topic.end(), []( const unsigned char ch ) {
    return ch < 0x20U || ch == 0x7fU;
} ) ) {
        throw std::invalid_argument(
            "services.npcs.set_first_topic requires 1 to 256 non-control bytes" );
    }
}

sol::table set_npc_first_topic(
    sol::this_state lua, const game_handle &handle,
    const std::string &requested_topic,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    validate_npc_topic( requested_topic );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = resolve_exact_npc(
                     handle, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::string before = entry->chatbin.first_topic;
    entry->chatbin.first_topic = requested_topic;
    sol::table value = state.create_table();
    value["before"] = before;
    value["after"] = entry->chatbin.first_topic;
    value["changed"] = before != entry->chatbin.first_topic;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table set_npc_radio_representative(
    sol::this_state lua, const game_handle &handle,
    const game_handle &avatar_handle, const bool enabled,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    const std::function<void()> &require_write )
{
    require_write();
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = nullptr;
    Character *owner = nullptr;
    if( !resolve_exact_npc_with_avatar_owner(
            handle, avatar_handle, runtime_generation, world_generation,
            entry, owner, error ) ) {
        return make_game_error_result( state, *error );
    }
    const bool before = entry->faction_representative;
    entry->faction_representative = enabled;
    if( enabled ) {
        owner->identity().faction_representatives.insert( entry->getID() );
    } else {
        owner->identity().faction_representatives.erase( entry->getID() );
    }
    sol::table value = state.create_table();
    value["before"] = before;
    value["after"] = entry->faction_representative;
    value["changed"] = before != entry->faction_representative;
    value["avatar_id"] = owner->getID().get_value();
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

} // namespace

void register_npc_identity_services(
    sol::table &npcs,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_write )
{
    npcs.set_function(
        "rename",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const std::string & name ) {
        require_write();
        return rename_npc(
                   lua_state, handle, name,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    npcs.set_function(
        "set_attitude",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const std::string_view attitude ) {
        require_write();
        return set_npc_attitude(
                   lua_state, handle, attitude,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    npcs.set_function(
        "modify_opinion",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const sol::table & deltas ) {
        require_write();
        return modify_npc_opinion(
                   lua_state, handle, deltas,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    npcs.set_function(
        "add_debt",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const int amount ) {
        require_write();
        return add_npc_debt(
                   lua_state, handle, amount,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    npcs.set_function(
        "add_faction_rep",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const int amount ) {
        require_write();
        return add_npc_faction_rep(
                   lua_state, handle, amount,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    npcs.set_function(
        "set_class",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & npc_class ) {
        require_write();
        return set_npc_class(
                   lua_state, handle, npc_class,
                   current_runtime_generation(), current_world_generation() );
    } );
    npcs.set_function(
        "set_faction",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & faction ) {
        require_write();
        return set_npc_faction(
                   lua_state, handle, faction,
                   current_runtime_generation(), current_world_generation() );
    } );
    npcs.set_function(
        "set_first_topic",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const std::string & topic ) {
        require_write();
        return set_npc_first_topic(
                   lua_state, handle, topic,
                   current_runtime_generation(), current_world_generation() );
    } );
    npcs.set_function(
        "set_radio_representative",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
            const game_handle & avatar_handle,
    const bool enabled ) {
        return set_npc_radio_representative(
                   lua_state, handle, avatar_handle, enabled,
                   current_runtime_generation(), current_world_generation(),
                   require_write );
    } );
}

} // namespace cata::lua_platform::npcs_detail

#endif // CATA_ENABLE_LUA_PLATFORM
