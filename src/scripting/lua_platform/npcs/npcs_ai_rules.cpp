#include "scripting/lua_platform/npcs/npcs_internal.h"
#include "domains/npc/npc.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

static const efftype_id effect_asked_for_item( "asked_for_item" );
static const efftype_id effect_asked_personal_info( "asked_personal_info" );
static const efftype_id effect_asked_to_follow( "asked_to_follow" );
static const efftype_id effect_asked_to_lead( "asked_to_lead" );
static const efftype_id effect_asked_to_train( "asked_to_train" );

namespace cata::lua_platform::npcs_detail
{

namespace
{

template<typename Mapping>
sol::table npc_rule_names( sol::state_view lua, const Mapping &mapping )
{
    std::vector<std::string> names;
    names.reserve( mapping.size() );
    for( const auto &rule : mapping ) {
        names.push_back( rule.first );
    }
    std::sort( names.begin(), names.end() );
    sol::table result = lua.create_table(
                            static_cast<int>( names.size() ), 0 );
    for( std::size_t index = 0; index < names.size(); ++index ) {
        result[index + 1] = names[index];
    }
    return result;
}

sol::table npc_ai_rule_catalog( sol::this_state lua )
{
    sol::state_view state( lua );
    sol::table result = state.create_table();
    result["aim"] = npc_rule_names( state, aim_rule_strs );
    result["engagement"] = npc_rule_names(
                               state, combat_engagement_strs );
    result["cbm_recharge"] = npc_rule_names(
                                 state, cbm_recharge_strs );
    result["cbm_reserve"] = npc_rule_names(
                                state, cbm_reserve_strs );
    result["allies"] = npc_rule_names( state, ally_rule_strs );
    return result;
}

sol::table set_npc_ai_policy(
    sol::this_state lua, const game_handle &handle,
    const std::string &family, const std::string &rule,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = resolve_exact_npc(
                     handle, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const npc_ai_rules_snapshot before_snapshot = capture_ai_rules( *entry );
    sol::table before = snapshot_ai_rules( state, before_snapshot );
    entry = resolve_exact_npc(
                handle, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( family == "aim" ) {
        const auto found = aim_rule_strs.find( rule );
        if( found == aim_rule_strs.end() ) {
            throw std::invalid_argument(
                "services.npcs.set_ai_policy received an unknown aim rule" );
        }
        entry->rules.aim = found->second;
        entry->invalidate_range_cache();
    } else if( family == "engagement" ) {
        const auto found = combat_engagement_strs.find( rule );
        if( found == combat_engagement_strs.end() ) {
            throw std::invalid_argument(
                "services.npcs.set_ai_policy received an unknown engagement rule" );
        }
        entry->rules.engagement = found->second;
        entry->invalidate_range_cache();
        entry->wield_better_weapon();
    } else if( family == "cbm_recharge" ) {
        const auto found = cbm_recharge_strs.find( rule );
        if( found == cbm_recharge_strs.end() ) {
            throw std::invalid_argument(
                "services.npcs.set_ai_policy received an unknown CBM recharge rule" );
        }
        entry->rules.cbm_recharge = found->second;
    } else if( family == "cbm_reserve" ) {
        const auto found = cbm_reserve_strs.find( rule );
        if( found == cbm_reserve_strs.end() ) {
            throw std::invalid_argument(
                "services.npcs.set_ai_policy received an unknown CBM reserve rule" );
        }
        entry->rules.cbm_reserve = found->second;
    } else {
        throw std::invalid_argument(
            "services.npcs.set_ai_policy family must be aim, engagement, "
            "cbm_recharge, or cbm_reserve" );
    }
    const npc_ai_rules_snapshot after = capture_ai_rules( *entry );
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["after"] = snapshot_ai_rules( state, after );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table set_npc_ally_rule(
    sol::this_state lua, const game_handle &handle,
    const std::string &rule, const sol::optional<bool> &requested_enabled,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const auto found = ally_rule_strs.find( rule );
    if( found == ally_rule_strs.end() ) {
        throw std::invalid_argument(
            "services.npcs.set_ally_rule received an unknown ally rule" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = resolve_exact_npc(
                     handle, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const ally_rule native_rule = found->second.rule;
    const bool before = entry->rules.has_flag( native_rule, false );
    // Native talker_npc::toggle_ai_rule uses toggle_flag(), which chooses the
    // new base flag from has_flag() including any active override.  Explicit
    // true/false requests still set or clear only the underlying base flag.
    const bool base_enabled = requested_enabled.value_or(
                                  !entry->rules.has_flag( native_rule ) );
    if( base_enabled ) {
        entry->rules.set_flag( native_rule );
    } else {
        entry->rules.clear_flag( native_rule );
    }
    const bool after = entry->rules.has_flag( native_rule, false );
    entry->invalidate_range_cache();
    entry->wield_better_weapon();
    sol::table value = state.create_table();
    value["rule"] = rule;
    value["before"] = before;
    value["after"] = after;
    value["changed"] = before != after;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table set_npc_ally_override(
    sol::this_state lua, const game_handle &handle,
    const std::string &rule, const std::string &state_name,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const auto found = ally_rule_strs.find( rule );
    if( found == ally_rule_strs.end() ) {
        throw std::invalid_argument(
            "services.npcs.set_ally_override received an unknown ally rule" );
    }
    if( state_name != "inherit" && state_name != "allow" &&
        state_name != "deny" ) {
        throw std::invalid_argument(
            "services.npcs.set_ally_override state must be inherit, allow, or deny" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = resolve_exact_npc(
                     handle, runtime_generation,
                     world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const npc_ai_rules_snapshot before_snapshot = capture_ai_rules( *entry );
    sol::table before = snapshot_ai_rules( state, before_snapshot );
    entry = resolve_exact_npc(
                handle, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const ally_rule native_rule = found->second.rule;
    if( state_name == "inherit" ) {
        entry->rules.disable_override( native_rule );
        entry->rules.clear_override( native_rule );
    } else {
        entry->rules.set_specific_override_state(
            native_rule, state_name == "allow" );
    }
    entry->invalidate_range_cache();
    const npc_ai_rules_snapshot after_rules = capture_ai_rules( *entry );
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["after"] = snapshot_ai_rules( state, after_rules );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table copy_npc_ai_rules(
    sol::this_state lua, const game_handle &target_handle,
    const game_handle &source_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> target_error;
    npc *target = resolve_exact_npc(
                      target_handle, runtime_generation,
                      world_generation, target_error );
    if( target == nullptr ) {
        return make_game_error_result( state, *target_error );
    }
    std::optional<game_handle_error> source_error;
    npc *source = resolve_exact_npc(
                      source_handle, runtime_generation,
                      world_generation, source_error );
    if( source == nullptr ) {
        return make_game_error_result( state, *source_error );
    }
    const npc_ai_rules_snapshot before_snapshot = capture_ai_rules( *target );
    sol::table before = snapshot_ai_rules( state, before_snapshot );
    target = resolve_exact_npc(
                 target_handle, runtime_generation,
                 world_generation, target_error );
    if( target == nullptr ) {
        return make_game_error_result( state, *target_error );
    }
    source = resolve_exact_npc(
                 source_handle, runtime_generation,
                 world_generation, source_error );
    if( source == nullptr ) {
        return make_game_error_result( state, *source_error );
    }
    if( target != source ) {
        target->rules = source->rules;
    }
    const npc_ai_rules_snapshot after = capture_ai_rules( *target );
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["after"] = snapshot_ai_rules( state, after );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table make_npc_thankful(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = resolve_exact_npc(
                     handle, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const npc_attitude attitude_before = entry->get_attitude();
    const std::string topic_before = entry->chatbin.first_topic;
    // Preserve negative values in the native signed personality fields.
    // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
    const int aggression_before = entry->personality.aggression;
    if( attitude_before == NPCATT_MUG ||
        attitude_before == NPCATT_WAIT_FOR_LEAVE ||
        attitude_before == NPCATT_FLEE || attitude_before == NPCATT_KILL ||
        attitude_before == NPCATT_FLEE_TEMP ) {
        entry->set_attitude( NPCATT_NULL );
    }
    if( entry->chatbin.first_topic != entry->chatbin.talk_friend ) {
        entry->chatbin.first_topic = entry->chatbin.talk_stranger_friendly;
    }
    entry->personality.aggression = std::clamp<int8_t>(
                                        entry->personality.aggression - 1,
                                        NPC_PERSONALITY_MIN,
                                        NPC_PERSONALITY_MAX );
    sol::table value = state.create_table();
    value["attitude_before"] = npc_attitude_id( attitude_before );
    value["attitude_after"] = npc_attitude_id( entry->get_attitude() );
    value["topic_before"] = topic_before;
    value["topic_after"] = entry->chatbin.first_topic;
    value["aggression_before"] = aggression_before;
    value["aggression_after"] = entry->personality.aggression;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

struct npc_refusal {
    efftype_id effect;
    time_duration duration;
};

npc_refusal npc_refusal_for( const std::string_view request )
{
    if( request == "follow" ) {
        return { effect_asked_to_follow, 6_hours };
    }
    if( request == "lead" ) {
        return { effect_asked_to_lead, 6_hours };
    }
    if( request == "equipment" ) {
        return { effect_asked_for_item, 1_hours };
    }
    if( request == "training" ) {
        return { effect_asked_to_train, 6_hours };
    }
    if( request == "personal_info" ) {
        return { effect_asked_personal_info, 3_hours };
    }
    throw std::invalid_argument(
        "services.npcs.record_refusal request must be follow, lead, equipment, training, or personal_info" );
}

sol::table record_npc_refusal(
    sol::this_state lua, const game_handle &handle,
    const std::string &request,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const npc_refusal refusal = npc_refusal_for( request );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = resolve_exact_npc(
                     handle, runtime_generation,
                     world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const bool already_active = entry->has_effect( refusal.effect );
    entry->add_effect( refusal.effect, refusal.duration );
    sol::table value = state.create_table();
    value["request"] = request;
    value["effect"] = script_game_id(
                          "effect", refusal.effect.str() );
    value["duration"] = script_time_duration::from_native(
                            refusal.duration );
    value["already_active"] = already_active;
    value["active"] = entry->has_effect( refusal.effect );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

} // namespace

void register_npc_ai_rule_services(
    sol::table &npcs,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    npcs.set_function(
        "ai_rule_catalog",
    [require_read]( sol::this_state lua_state ) {
        require_read();
        return npc_ai_rule_catalog( lua_state );
    } );
    npcs.set_function(
        "set_ai_policy",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const std::string & family, const std::string & rule ) {
        require_write();
        return set_npc_ai_policy(
                   lua_state, handle, family, rule,
                   current_runtime_generation(), current_world_generation() );
    } );
    npcs.set_function(
        "set_ally_rule",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const std::string & rule, const sol::optional<bool> &enabled ) {
        require_write();
        return set_npc_ally_rule(
                   lua_state, handle, rule, enabled,
                   current_runtime_generation(), current_world_generation() );
    } );
    npcs.set_function(
        "set_ally_override",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const std::string & rule, const std::string & state ) {
        require_write();
        return set_npc_ally_override(
                   lua_state, handle, rule, state,
                   current_runtime_generation(), current_world_generation() );
    } );
    npcs.set_function(
        "copy_ai_rules",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & target,
    const game_handle & source ) {
        require_write();
        return copy_npc_ai_rules(
                   lua_state, target, source,
                   current_runtime_generation(), current_world_generation() );
    } );
    npcs.set_function(
        "make_thankful",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle ) {
        require_write();
        return make_npc_thankful(
                   lua_state, handle,
                   current_runtime_generation(), current_world_generation() );
    } );
    npcs.set_function(
        "record_refusal",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const std::string & request ) {
        require_write();
        return record_npc_refusal(
                   lua_state, handle, request,
                   current_runtime_generation(), current_world_generation() );
    } );
}

} // namespace cata::lua_platform::npcs_detail

#endif // CATA_ENABLE_LUA_PLATFORM
