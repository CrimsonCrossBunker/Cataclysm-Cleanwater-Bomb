#include "scripting/lua_platform/rt_hooks/impl.h"
#include "domains/items/item_reload.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/creatures/monster.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/creatures/mounted_charge.h"
#include "domains/movement/move_mode.h"
#include "sim/world/world_runtime.h"
#include "domains/combat/weakpoint.h"
#include "domains/character/player_control.h"
#include "domains/character/char_movement_ops.h"

static const damage_type_id damage_bash( "bash" );

static const efftype_id effect_downed( "downed" );
static const efftype_id effect_martial_grapple( "martial_grapple" );

static const flag_id json_flag_DISABLE_FLIGHT( "DISABLE_FLIGHT" );
static const json_character_flag json_flag_CANNOT_ATTACK( "CANNOT_ATTACK" );
static const json_character_flag json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
static const json_character_flag json_flag_PHASE_MOVEMENT( "PHASE_MOVEMENT" );

static const skill_id skill_melee( "melee" );
static const skill_id skill_unarmed( "unarmed" );

static const trait_id trait_SHELL2( "SHELL2" );
static const trait_id trait_SHELL3( "SHELL3" );

namespace cata::lua_platform
{

using detail::apply_platform_hook_table;
using detail::callback_scope;
using detail::persistent_item_hint;
using detail::persistent_task_item_hint;
using detail::platform_callback_payload;
using detail::platform_callback_talker_to_lua;
using detail::platform_creature_handle;
using detail::platform_event_character;
using detail::platform_item_handle;
using detail::platform_talker_to_lua;
using detail::platform_vehicle_handle;
using detail::report_callback_error;

void invoke_martial_art_handler( const std::string_view martial_art_id,
                                 const std::string_view phase, const std::string_view mod_id,
                                 const std::string &handler_id, Character &character )
{
    const std::shared_ptr<runtime> owner = detail::find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        return;
    }
    const auto handler = owner->handlers.find( handler_id );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        detail::report_lua_error( *owner, handler_id, "martial_art",
                                  "Lua-first martial-art handler unavailable" );
        return;
    }
    sol::table payload = owner->lua->create_table();
    payload["martial_art_id"] = std::string( martial_art_id );
    payload["phase"] = std::string( phase );
    payload["character"] = platform_creature_handle( *owner, character );
    sol::protected_function callback = handler->second.callback;
    callback_scope scope( *owner, &character );
    const sol::protected_function_result result = detail::call_protected_with_traceback( callback,
            payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
    }
}

void invoke_technique_application_handler(
    const std::string_view technique_id, const std::string_view mod_id,
    const std::string_view handler_id, Character &attacker, Creature &target,
    const int repeat_index, const int repeat_count, const double total_damage,
    const std::string_view weapon_id )
{
    if( mod_id.empty() || handler_id.empty() ) {
        return;
    }
    const std::shared_ptr<runtime> owner = detail::find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        detail::report_lua_error( mod_id, handler_id, "technique_application",
                                  "Lua-first technique runtime unavailable",
                                  {}, attacker.world() );
        return;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        detail::report_lua_error( *owner, handler_id, "technique_application",
                                  "Lua-first technique handler unavailable" );
        return;
    }
    sol::table payload = owner->lua->create_table();
    payload["technique_id"] = std::string( technique_id );
    payload["attacker"] = platform_creature_handle( *owner, attacker );
    payload["target"] = platform_creature_handle( *owner, target );
    payload["repeat_index"] = repeat_index;
    payload["repeat_count"] = repeat_count;
    if( total_damage < 0 ) {
        payload["total_damage"] = sol::lua_nil;
    } else {
        payload["total_damage"] = total_damage;
    }
    if( weapon_id.empty() ) {
        payload["weapon_id"] = sol::lua_nil;
    } else {
        payload["weapon_id"] = std::string( weapon_id );
    }
    sol::protected_function callback = handler->second.callback;
    callback_scope scope( *owner, &attacker );
    const sol::protected_function_result result = detail::call_protected_with_traceback( callback,
            payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
    }
}



std::optional<double> invoke_technique_cooldown_handler(
    const std::string_view technique_id, const std::string_view mod_id,
    const std::string_view handler_id, const Character &character,
    const double base_cooldown_seconds )
{
    const std::shared_ptr<runtime> owner = detail::find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        return std::nullopt;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        return std::nullopt;
    }
    const item_location weapon = character.used_weapon();
    sol::table payload = owner->lua->create_table();
    payload["technique_id"] = std::string( technique_id );
    payload["character"] = platform_creature_handle( *owner, character );
    payload["weapon_id"] = weapon ? weapon->typeId().str() : std::string();
    payload["base_cooldown_seconds"] = base_cooldown_seconds;
    sol::protected_function callback = handler->second.callback;
    callback_scope scope( *owner );
    const sol::protected_function_result result = detail::call_protected_with_traceback( callback,
            payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
        return std::nullopt;
    }
    if( result.return_count() != 1 || result.get_type() != sol::type::number ) {
        detail::report_lua_error( *owner, handler_id, "technique_cooldown",
                                  "Lua-first technique cooldown must return one number" );
        return std::nullopt;
    }
    const double seconds = result.get<double>();
    if( !std::isfinite( seconds ) || seconds < 0.0 || seconds > to_seconds<double>( 1_days ) ) {
        detail::report_lua_error( *owner, handler_id, "technique_cooldown",
                                  "Lua-first technique cooldown must be within zero and one day" );
        return std::nullopt;
    }
    return seconds;
}

std::optional<double> invoke_mounted_charge_damage_handler(
    const std::string_view technique_id, const std::string_view mod_id,
    const std::string_view handler_id, const Character &character,
    const mounted_charge_profile &profile, const int completed_steps, const double mount_speed )
{
    const std::shared_ptr<runtime> owner = detail::find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        return std::nullopt;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        return std::nullopt;
    }

    sol::table payload = owner->lua->create_table();
    payload["technique_id"] = std::string( technique_id );
    payload["character"] = platform_creature_handle( *owner, character );
    const item_location weapon = character.used_weapon();
    payload["weapon_id"] = weapon ? weapon->typeId().str() : std::string();
    payload["completed_steps"] = completed_steps;
    payload["mount_speed"] = mount_speed;
    payload["running"] = character.is_running();
    payload["damage_type"] = profile.damage_type;
    payload["multiplier_per_step"] = profile.multiplier_per_step;
    payload["max_multiplier"] = profile.max_multiplier;

    sol::protected_function callback = handler->second.callback;
    callback_scope scope( *owner );
    const sol::protected_function_result result = detail::call_protected_with_traceback( callback,
            payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
        return std::nullopt;
    }
    if( result.return_count() != 1 || result.get_type() != sol::type::number ) {
        detail::report_lua_error( *owner, handler_id, "mounted_charge_damage",
                                  "Lua-first mounted charge damage handler must return exactly one number" );
        return std::nullopt;
    }
    const double multiplier = result.get<double>();
    if( !std::isfinite( multiplier ) ) {
        detail::report_lua_error( *owner, handler_id, "mounted_charge_damage",
                                  "Lua-first mounted charge damage handler must return a finite number" );
        return std::nullopt;
    }
    return std::clamp( multiplier, 1.0, static_cast<double>( profile.max_multiplier ) );
}

bool invoke_technique_combat_predicate(
    const std::string_view mod_id, const std::string_view handler_id,
    const Character &attacker, const Creature &target )
{
    const std::shared_ptr<runtime> owner = detail::find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        return false;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        detail::report_lua_error( *owner, handler_id, "combat_predicate",
                                  "Lua-first combat predicate unavailable" );
        return false;
    }
    const monster *const defender = target.as_monster();
    sol::table payload = owner->lua->create_table();
    payload["attacker"] = platform_creature_handle( *owner, attacker );
    payload["target"] = platform_creature_handle( *owner, target );
    payload["attacker_size"] = static_cast<int>( attacker.get_size() );
    payload["target_size"] = static_cast<int>( target.get_size() );
    payload["attacker_strength"] = attacker.get_str();
    payload["target_grab_strength"] = defender ? defender->get_grab_strength() : 0;
    payload["target_bodytype"] = std::string( target.creature_bodytype() );

    sol::protected_function callback = handler->second.callback;
    callback_scope scope( *owner );
    const sol::protected_function_result result = detail::call_protected_with_traceback( callback,
            payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
        return false;
    }
    if( result.return_count() != 1 || result.get_type() != sol::type::boolean ) {
        detail::report_lua_error( *owner, handler_id, "combat_predicate",
                                  "Lua-first combat predicate must return exactly one boolean" );
        return false;
    }
    return result.get<bool>();
}

static bool is_grabbed_player_actor( const Character &character )
{
    const bool player_actor = character.script_actor_kind() == "avatar" ||
                              character.has_native_player_control() ||
                              ( character.world() != nullptr &&
                                character.world()->controls() != nullptr &&
                                character.world()->controls()->controlled( character ) );
    return player_actor && character.get_grab_type() != object_type::NONE;
}

std::optional<bool> invoke_technique_condition_handler(
    const std::string_view technique_id, const std::string_view mod_id,
    const std::string_view handler_id, const Character &character,
    const std::string_view phase, const Creature *target )
{
    const std::shared_ptr<runtime> owner = detail::find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        return std::nullopt;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        detail::report_lua_error( *owner, handler_id, "technique_condition",
                                  "Lua-first technique condition unavailable" );
        return std::nullopt;
    }


    const item_location weapon = character.used_weapon();
    std::string mount_kind = "none";
    if( ccb::domains::character::get_steed_type( character ) == steed_type::ANIMAL ) {
        mount_kind = "animal";
    } else if( ccb::domains::character::get_steed_type( character ) == steed_type::MECH ) {
        mount_kind = "mech";
    }

    sol::table payload = owner->lua->create_table();
    payload["technique_id"] = std::string( technique_id );
    payload["phase"] = std::string( phase );
    payload["character"] = platform_creature_handle( *owner, character );
    payload["weapon_id"] = weapon ? weapon->typeId().str() : std::string();
    payload["moves"] = character.get_moves();
    payload["stamina"] = character.get_stamina();
    payload["mounted"] = character.is_mounted();
    payload["mount_kind"] = std::move( mount_kind );
    payload["activity_active"] = !character.mind().activity.is_null();
    payload["activity_id"] = character.mind().activity.is_null() ? std::string() :
                             character.mind().activity.id().str();
    payload["grabbed"] = is_grabbed_player_actor( character );
    payload["auto_moving"] = character.is_auto_moving();
    payload["hauling"] = character.is_hauling();
    payload["in_vehicle"] = character.body_state().in_vehicle;
    payload["controlling_vehicle"] = character.body_state().controlling_vehicle;
    payload["crouching"] = character.is_crouching();
    payload["prone"] = character.is_prone();
    payload["in_shell"] = character.has_active_mutation( trait_SHELL2 ) ||
                          character.has_active_mutation( trait_SHELL3 );
    payload["phase_movement"] = character.has_flag( json_flag_PHASE_MOVEMENT );
    payload["can_attack"] = !character.has_flag( json_flag_CANNOT_ATTACK );
    payload["can_move"] = !character.has_flag( json_flag_CANNOT_MOVE );
    if( target ) {
        sol::table selected = owner->lua->create_table();
        selected["creature"] = platform_creature_handle( *owner, *target );
        selected["kind"] = ( target->has_multi_part_anatomy() &&
                             target->script_actor_kind() != "avatar" ) ? "npc" :
                           target->monster_type_id().has_value() ? "monster" : "avatar";
        selected["hostile"] = target->attitude_to( character ) == Creature::Attitude::HOSTILE;
        selected["alive"] = !target->is_dead_state();
        selected["downed"] = target->is_on_ground() || target->has_effect( effect_downed );
        selected["flying"] = target->has_flag( mon_flag_FLIES ) &&
                             !target->has_effect_with_flag( json_flag_DISABLE_FLIGHT );
        selected["bodytype"] = std::string( target->creature_bodytype() );
        selected["armed"] = target->has_weapon();
        selected["adjacent"] = character.is_adjacent( target, false );
        selected["weight_kg"] = units::to_kilogram( target->get_weight() );
        selected["size_difference"] = static_cast<int>( target->get_size() ) -
                                      static_cast<int>( character.get_size() );
        selected["gripped"] = target->has_effect( effect_martial_grapple );
        selected["own_grip"] = target->has_effect( effect_martial_grapple ) &&
                               target->get_effect( effect_martial_grapple ).get_source().get_character_id() == character.getID();
        payload["target"] = selected;
    }

    sol::protected_function callback = handler->second.callback;
    callback_scope scope( *owner );
    const sol::protected_function_result result = detail::call_protected_with_traceback( callback,
            payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
        return std::nullopt;
    }
    if( result.return_count() != 1 || result.get_type() != sol::type::boolean ) {
        detail::report_lua_error( *owner, handler_id, "technique_condition",
                                  "Lua-first technique condition must return exactly one boolean" );
        return std::nullopt;
    }
    return result.get<bool>();
}

std::optional<technique_position_plan> invoke_technique_position_handler(
    const std::string_view technique_id, const std::string_view mod_id,
    const std::string_view handler_id, const Character &attacker,
    const tripoint_bub_ms &position, const std::string_view phase )
{
    const std::shared_ptr<runtime> owner = detail::find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        return std::nullopt;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        return std::nullopt;
    }
    const ccb::sim::WorldRuntime *const world =
        ( attacker.world() != nullptr && attacker.world()->active_map_context() != nullptr )
        ? attacker.world() : owner->world_runtime;
    map &here = world->current_map();
    sol::table payload = owner->lua->create_table();
    payload["technique_id"] = std::string( technique_id );
    payload["phase"] = std::string( phase );
    payload["strength"] = attacker.get_str();
    payload["melee_skill"] = static_cast<float>( attacker.get_skill_level( skill_melee ) );
    payload["unarmed_skill"] = static_cast<float>( attacker.get_skill_level( skill_unarmed ) );
    payload["armed"] = attacker.is_armed();
    payload["weapon_bash"] = attacker.is_armed() ?
                             ccb::domains::items::damage_melee( *( attacker.get_wielded_item() ),  damage_bash ) : 0;
    payload["terrain"] = here.ter( position ).id().str();
    payload["furniture"] = here.furn( position ).id().str();
    payload["window"] = here.has_flag( ter_furn_flag::TFLAG_WINDOW, position );
    payload["door"] = here.has_flag( ter_furn_flag::TFLAG_DOOR, position );
    payload["bashable"] = here.is_bashable_ter_furn( position );
    payload["passable"] = here.passable( position );
    payload["bash_strength"] = here.bash_strength( position );
    payload["bash_resistance"] = here.bash_resistance( position );
    sol::protected_function callback = handler->second.callback;
    callback_scope scope( *owner );
    const sol::protected_function_result result = detail::call_protected_with_traceback( callback,
            payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
        return std::nullopt;
    }
    if( result.return_count() != 1 || result.get_type() != sol::type::table ) {
        detail::report_lua_error( *owner, handler_id, "position_plan",
                                  "Lua-first position plan must return exactly one table" );
        return std::nullopt;
    }
    const sol::table value = result.get<sol::table>();
    const sol::object allowed = value.raw_get<sol::object>( "allowed" );
    if( allowed.get_type() != sol::type::boolean ) {
        detail::report_lua_error( *owner, handler_id, "position_plan",
                                  "Lua-first position plan requires boolean allowed" );
        return std::nullopt;
    }
    technique_position_plan plan;
    plan.allowed = allowed.as<bool>();
    if( !plan.allowed ) {
        return plan;
    }
    const auto read_cost = [&value]( const char *field, int minimum ) -> std::optional<int> {
        const sol::object entry = value.raw_get<sol::object>( field );
        if( entry.get_type() != sol::type::number )
        {
            return std::nullopt;
        }
        const double number = entry.as<double>();
        if( !std::isfinite( number ) || number < minimum || number > 1000000 ||
            std::floor( number ) != number )
        {
            return std::nullopt;
        }
        return static_cast<int>( number );
    };
    const std::optional<int> stamina = read_cost( "stamina_cost", 0 );
    const std::optional<int> moves = read_cost( "move_cost", 1 );
    const std::optional<int> bash = read_cost( "bash_power", 0 );
    if( !stamina || !moves || !bash ) {
        detail::report_lua_error( *owner, handler_id, "position_plan",
                                  "Lua-first position plan has invalid costs or bash power" );
        return std::nullopt;
    }
    plan.stamina_cost = *stamina;
    plan.move_cost = *moves;
    plan.bash_power = *bash;
    return plan;
}

std::optional<grapple_plan> invoke_technique_grapple_handler(
    const std::string_view technique_id, const std::string_view mod_id,
    const std::string_view handler_id, const Character &attacker, const Creature &target,
    const int power, const int base_stamina )
{
    const std::shared_ptr<runtime> owner = detail::find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        return std::nullopt;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        detail::report_lua_error( *owner, handler_id, "grapple_plan",
                                  "Lua-first grapple plan unavailable" );
        return std::nullopt;
    }
    sol::table payload = owner->lua->create_table();
    payload["technique_id"] = std::string( technique_id );
    payload["strength"] = attacker.get_str();
    payload["unarmed_skill"] = static_cast<float>( attacker.get_skill_level( skill_unarmed ) );
    payload["size_difference"] = static_cast<int>( target.get_size() ) -
                                 static_cast<int>( attacker.get_size() );
    payload["target_weight_kg"] = units::to_kilogram( target.get_weight() );
    payload["power"] = power;
    payload["base_stamina"] = base_stamina;

    sol::protected_function callback = handler->second.callback;
    callback_scope scope( *owner );
    const sol::protected_function_result result = detail::call_protected_with_traceback( callback,
            payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
        return std::nullopt;
    }
    if( result.return_count() != 1 || result.get_type() != sol::type::table ) {
        detail::report_lua_error( *owner, handler_id, "grapple_plan",
                                  "Lua-first grapple plan must return exactly one table" );
        return std::nullopt;
    }
    const sol::table value = result.get<sol::table>();
    const sol::object allowed = value.raw_get<sol::object>( "allowed" );
    if( allowed.get_type() != sol::type::boolean ) {
        detail::report_lua_error( *owner, handler_id, "grapple_plan",
                                  "Lua-first grapple plan requires boolean allowed" );
        return std::nullopt;
    }
    grapple_plan plan;
    plan.allowed = allowed.as<bool>();
    if( !plan.allowed ) {
        return plan;
    }
    const auto read_cost = [&value]( const char *field, const int minimum ) -> std::optional<int> {
        const sol::object entry = value.raw_get<sol::object>( field );
        if( entry.get_type() != sol::type::number )
        {
            return std::nullopt;
        }
        const double number = entry.as<double>();
        if( !std::isfinite( number ) || number < minimum ||
            number > std::numeric_limits<int>::max() || std::floor( number ) != number )
        {
            return std::nullopt;
        }
        return static_cast<int>( number );
    };
    const std::optional<int> stamina = read_cost( "stamina_cost", 0 );
    const std::optional<int> moves = read_cost( "move_cost", 1 );
    const std::optional<int> duration = read_cost( "duration_turns", 1 );
    const sol::object damage = value.raw_get<sol::object>( "damage" );
    if( !stamina || !moves || !duration || damage.get_type() != sol::type::number ||
        !std::isfinite( damage.as<double>() ) || damage.as<double>() < 0.0 ||
        damage.as<double>() > std::numeric_limits<float>::max() ) {
        detail::report_lua_error( *owner, handler_id, "grapple_plan",
                                  "Lua-first grapple plan has invalid costs, duration or damage" );
        return std::nullopt;
    }
    plan.stamina_cost = *stamina;
    plan.move_cost = *moves;
    plan.duration_turns = *duration;
    plan.damage = static_cast<float>( damage.as<double>() );
    return plan;
}

void invoke_item_consumption_handler(
    const std::string_view item_id, const std::string_view mod_id,
    const std::string_view handler_id, Character &character, item &consumed_item )
{
    if( mod_id.empty() || handler_id.empty() ) {
        return;
    }
    const std::shared_ptr<runtime> owner = detail::find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        detail::report_lua_error( mod_id, handler_id, "item_consumption",
                                  "Lua-first consumption runtime unavailable",
                                  {}, character.world() );
        return;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        detail::report_lua_error( *owner, handler_id, "item_consumption",
                                  "Lua-first consumption handler unavailable" );
        return;
    }
    sol::table payload = owner->lua->create_table();
    payload["item_id"] = std::string( item_id );
    payload["character"] = platform_creature_handle( *owner, character );
    payload["item"] = cata::lua_platform::game_handle::from_item(
    consumed_item, {
        "platform_item_consumption", consumed_item.uid().get_value(), 0, 0, 0, {}
    }, owner->handle_runtime(), detail::runtime_world_generation_storage() );
    sol::protected_function callback = handler->second.callback;
    callback_scope scope( *owner, &character );
    const sol::protected_function_result result = detail::call_protected_with_traceback( callback,
            payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
    }
}

void invoke_weakpoint_effect_handler(
    const std::string_view set_id, const std::string_view weakpoint_id,
    const std::string_view mod_id, const std::string_view handler_id,
    Creature &target, const int total_damage, const weakpoint_attack &attack )
{
    if( mod_id.empty() || handler_id.empty() ) {
        return;
    }
    const std::shared_ptr<runtime> owner = detail::find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        detail::report_lua_error( mod_id, handler_id, "weakpoint_effect",
                                  "Lua-first weakpoint runtime unavailable",
                                  {}, target.world() );
        return;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        detail::report_lua_error( *owner, handler_id, "weakpoint_effect",
                                  "Lua-first weakpoint handler unavailable" );
        return;
    }
    const auto attack_type_name = []( const weakpoint_attack::attack_type type ) {
        switch( type ) {
            case weakpoint_attack::attack_type::NONE:
                return "none";
            case weakpoint_attack::attack_type::MELEE_BASH:
                return "melee_bash";
            case weakpoint_attack::attack_type::MELEE_CUT:
                return "melee_cut";
            case weakpoint_attack::attack_type::MELEE_STAB:
                return "melee_stab";
            case weakpoint_attack::attack_type::PROJECTILE:
                return "projectile";
            case weakpoint_attack::attack_type::NUM:
                break;
        }
        return "unknown";
    };
    sol::table payload = owner->lua->create_table();
    payload["set_id"] = std::string( set_id );
    payload["weakpoint_id"] = std::string( weakpoint_id );
    payload["target"] = platform_creature_handle( *owner, target );
    payload["target_position"] = script_tripoint_coord::from_native(
                                     coords::origin::abs, coords::scale::map_square, target.pos_abs().raw() );
    if( attack.source != nullptr ) {
        payload["source"] = platform_creature_handle( *owner, *attack.source );
    } else {
        payload["source"] = sol::lua_nil;
    }
    if( attack.weapon != nullptr ) {
        payload["weapon_id"] = attack.weapon->typeId().str();
    } else {
        payload["weapon_id"] = sol::lua_nil;
    }
    payload["attack_type"] = attack_type_name( attack.type );
    payload["total_damage"] = total_damage;
    payload["is_thrown"] = attack.is_thrown;
    payload["accuracy"] = attack.accuracy;
    payload["is_critical"] = attack.is_crit;
    payload["weakpoint_skill"] = attack.wp_skill;
    // HP has already been reduced at this point; a lethal hit invalidates the
    // public creature handle before native weakpoint effects have finished.
    const auto struck = std::make_shared<safe_reference<Creature>>( target.get_safe_reference() );
    payload.set_function( "add_target_effect", [weak = std::weak_ptr<safe_reference<Creature>>
                               ( struck )](
                              const script_game_id & id, const script_time_duration & duration,
    sol::optional<bool> permanent ) {
        const auto reference = weak.lock();
        Creature *subject = reference ? reference->get() : nullptr;
        if( !subject ) {
            throw std::runtime_error( "weakpoint target effects require an active hit callback" );
        }
        if( id.kind() != "effect" || !id.is_valid() ) {
            throw std::invalid_argument( "weakpoint target effect requires a valid effect id" );
        }
        if( duration.turns() < std::numeric_limits<int>::min() ||
            duration.turns() > std::numeric_limits<int>::max() ) {
            throw std::invalid_argument( "weakpoint effect duration exceeds the native turn range" );
        }
        subject->add_effect( efftype_id( id.value() ), time_duration::from_turns(
                                 static_cast<int>( duration.turns() ) ), permanent.value_or( false ) );
    } );
    sol::protected_function callback = handler->second.callback;
    callback_scope scope( *owner );
    const sol::protected_function_result result = detail::call_protected_with_traceback( callback,
            payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
    }
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
