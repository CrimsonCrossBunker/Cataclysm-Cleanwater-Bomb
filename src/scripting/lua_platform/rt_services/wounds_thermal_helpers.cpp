#include "scripting/lua_platform/rt_services/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/character/char_thermal_wounds_ops.h"
#include "domains/character/character.h"
#include "domains/creatures/creature.h"
#include "domains/systems/type_id.h"
#include "domains/character/wound.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_values.h"
#include "domains/character/char_health_ops.h"

namespace cata::lua_platform::rt_services_detail
{

namespace
{
Character *resolve_wound_character(
    sol::state_view lua_state, const game_handle &handle,
    const service_install_context &ctx, const char *method_name, sol::table &error_out )
{
    const native_handle_result<Creature> resolved =
        handle.resolve_creature( ctx.runtime_generation(), ctx.world_generation() );
    if( !resolved ) {
        error_out = make_game_error_result( lua_state, *resolved.error );
        return nullptr;
    }
    Character *character = resolved.value->as_character();
    if( character == nullptr ) {
        error_out = make_game_error_result( lua_state, {
            "wrong_target", std::string( method_name ) + " requires a character handle"
        } );
        return nullptr;
    }
    return character;
}

void require_wound_id( const script_game_id &wound_id, const char *method_name )
{
    if( wound_id.kind() != "wound" || !wound_id.is_valid() ) {
        throw std::invalid_argument( std::string( method_name ) + " requires a valid GameId<wound>" );
    }
}

void require_bp_id( const script_game_id &bp_id, const char *method_name )
{
    if( bp_id.kind() != "body_part" || !bp_id.is_valid() ) {
        throw std::invalid_argument(
            std::string( method_name ) + " requires a valid GameId<body_part>" );
    }
}
} // namespace

sol::table make_wound_snapshot( sol::state_view lua_state, const bodypart &part )
{
    sol::table snapshot = lua_state.create_table();
    const std::vector<wound> &native_wounds = part.get_wounds();
    for( std::size_t index = 0; index < native_wounds.size(); ++index ) {
        const wound &entry = native_wounds[index];
        double healing_fraction = static_cast<double>( entry.healing_percentage() );
        if( !std::isfinite( healing_fraction ) ) {
            healing_fraction = 0.0;
        }
        healing_fraction = std::clamp( healing_fraction, 0.0, 1.0 );
        sol::table value = lua_state.create_table();
        value["id"] = script_game_id( "wound", entry.type.str() );
        value["base_pain"] = entry.get_base_pain();
        value["current_pain"] = entry.get_pain();
        value["healing_time"] = script_time_duration::from_native( entry.get_healing_time() );
        value["healing_progress"] =
            script_time_duration::from_native( entry.get_healing_progress() );
        value["healing_fraction"] = healing_fraction;
        snapshot[index + 1] = std::move( value );
    }
    return snapshot;
}

sol::table add_thermal_wound_result( sol::state_view lua_state, Character &character,
                                     const bodypart &contact, const wound_type_id &wound_id )
{
    const bodypart_id main = ccb::domains::character::thermal_wound_part( character, contact.get_id() );
    const bodypart &storage = main == bodypart_str_id::NULL_ID() ? contact :
                              *character.get_part( main );
    sol::table before = make_wound_snapshot( lua_state, storage );
    const bool already_present = storage.has_wound( wound_id );
    ccb::domains::character::apply_wound( character,  contact.get_id(), wound_id );
    sol::table value = lua_state.create_table();
    // The thermal policy changes storage only by installing a previously absent tier.
    value["changed"] = !already_present && storage.has_wound( wound_id );
    value["before"] = std::move( before );
    value["after"] = make_wound_snapshot( lua_state, storage );
    return make_game_value_result( lua_state, sol::make_object( lua_state, std::move( value ) ) );
}

sol::table wound_count_service( sol::this_state state, const game_handle &handle,
                                const script_game_id &wound_id,
                                const sol::optional<script_game_id> &body_part_id,
                                const service_install_context &ctx )
{
    require_wound_id( wound_id, "services.wounds.count" );
    if( body_part_id ) {
        require_bp_id( *body_part_id, "services.wounds.count" );
    }
    sol::state_view lua_state( state );
    sol::table target_error;
    Character *character = resolve_wound_character(
                               lua_state, handle, ctx, "services.wounds.count", target_error );
    if( character == nullptr ) {
        return target_error;
    }
    const wound_type_id type( wound_id.value() );
    const auto count_on_part = [&type]( const bodypart & part ) {
        const std::vector<wound> &wounds = part.get_wounds();
        return static_cast<int>( std::count_if( wounds.begin(), wounds.end(),
        [&type]( const wound & injury ) {
            return injury.type == type;
        } ) );
    };
    const std::map<bodypart_str_id, bodypart> &body = character->get_body();
    if( body_part_id ) {
        const auto found = body.find( bodypart_str_id( body_part_id->value() ) );
        const int count = found == body.end() ? 0 : count_on_part( found->second );
        return make_game_value_result( lua_state, sol::make_object( lua_state, count ) );
    }
    int total = 0;
    for( const auto &entry : body ) {
        total += count_on_part( entry.second );
    }
    return make_game_value_result( lua_state, sol::make_object( lua_state, total ) );
}

sol::table wound_remove_all_parts_service( sol::this_state state, const game_handle &handle,
        const script_game_id &wound_id,
        const sol::optional<script_game_id> &body_part_id,
        const service_install_context &ctx )
{
    require_wound_id( wound_id, "services.wounds.remove_all_parts" );
    if( body_part_id ) {
        require_bp_id( *body_part_id, "services.wounds.remove_all_parts" );
    }
    sol::state_view lua_state( state );
    sol::table target_error;
    Character *character = resolve_wound_character(
                               lua_state, handle, ctx, "services.wounds.remove_all_parts",
                               target_error );
    if( character == nullptr ) {
        return target_error;
    }
    const wound_type_id native_wound_id( wound_id.value() );
    bool removed_any = false;
    const auto remove_from = [&removed_any, &native_wound_id]( bodypart & target ) {
        const std::size_t before = target.get_wounds().size();
        target.remove_all_wounds_of_type( native_wound_id );
        removed_any = removed_any || target.get_wounds().size() != before;
    };
    if( body_part_id ) {
        if( bodypart *part = character->get_part( bodypart_str_id( body_part_id->value() ).id() ) ) {
            remove_from( *part );
        }
    } else {
        for( const auto &entry : character->get_body() ) {
            remove_from( *character->get_part( entry.first ) );
        }
    }
    if( removed_any && bodypart::is_thermal_wound( native_wound_id ) ) {
        character->on_stat_change( "perceived_pain", character->get_perceived_pain() );
    }
    return make_game_value_result( lua_state, sol::make_object( lua_state, removed_any ) );
}

sol::table wound_save_thermal_snapshot_service( sol::this_state state, const game_handle &handle,
        const std::string &slot, const sol::optional<bool> &include_hp,
        const service_install_context &ctx )
{
    sol::state_view lua_state( state );
    sol::table target_error;
    Character *character = resolve_wound_character(
                               lua_state, handle, ctx, "services.wounds.save_thermal_snapshot",
                               target_error );
    if( character == nullptr ) {
        return target_error;
    }
    ccb::domains::character::save_thermal_wounds( *character, slot, include_hp.value_or( false ) );
    return make_game_value_result( lua_state, sol::make_object( lua_state, true ) );
}

sol::table wound_restore_thermal_snapshot_service( sol::this_state state, const game_handle &handle,
        const std::string &slot, const sol::optional<sol::table> &options,
        const service_install_context &ctx )
{
    bool keep_snapshot = false;
    bool discard_if_missing = false;
    ccb::domains::character::thermal_rewind_details details;
    if( options ) {
        keep_snapshot = options->get_or( "keep_snapshot", false );
        discard_if_missing = options->get_or( "discard_last_damage_if_missing", false );
        if( const sol::optional<sol::table> fb = options->get<sol::optional<sol::table>>(
                    "fallback_hit" ) ) {
            const std::string part_name = fb->get_or<std::string>( "part", "" );
            details.fallback_hit = {
                bodypart_str_id( part_name ),
                static_cast<int>( std::lround( fb->get_or( "amount", 0.0 ) ) ),
                static_cast<int>( std::lround( fb->get_or( "pain", 0.0 ) ) )
            };
        }
    }
    sol::state_view lua_state( state );
    sol::table target_error;
    Character *character = resolve_wound_character(
                               lua_state, handle, ctx, "services.wounds.restore_thermal_snapshot",
                               target_error );
    if( character == nullptr ) {
        return target_error;
    }
    const bool restored = ccb::domains::character::restore_thermal_wounds(
                              *character, slot, keep_snapshot, &details );
    if( !restored && discard_if_missing ) {
        ccb::domains::character::forget_recent_damage( *character );
    }
    sol::table result = lua_state.create_table();
    result["restored"] = restored;
    result["has_hp_baseline"] = details.has_hp_baseline;
    return make_game_value_result( lua_state, sol::make_object( lua_state, std::move( result ) ) );
}

sol::table wound_record_last_damage_service( sol::this_state state, const game_handle &handle,
        const script_game_id &body_part_id, const int amount, const sol::optional<int> &pain,
        const service_install_context &ctx )
{
    if( body_part_id.kind() != "body_part" ) {
        throw std::invalid_argument(
            "services.wounds.record_last_damage requires a GameId<body_part>" );
    }
    sol::state_view lua_state( state );
    sol::table target_error;
    Character *character = resolve_wound_character(
                               lua_state, handle, ctx, "services.wounds.record_last_damage",
                               target_error );
    if( character == nullptr ) {
        return target_error;
    }
    const bodypart_str_id recipient = ccb::domains::character::record_scripted_damage(
                                          *character, bodypart_str_id( body_part_id.value() ),
                                          amount, pain.value_or( 0 ) );
    return make_game_value_result( lua_state, sol::make_object( lua_state, recipient.str() ) );
}

sol::table wound_revert_last_damage_service( sol::this_state state, const game_handle &handle,
        const bool revert, const service_install_context &ctx )
{
    sol::state_view lua_state( state );
    sol::table target_error;
    Character *character = resolve_wound_character(
                               lua_state, handle, ctx, "services.wounds.revert_last_damage",
                               target_error );
    if( character == nullptr ) {
        return target_error;
    }
    sol::table result = lua_state.create_table();
    if( !revert ) {
        ccb::domains::character::forget_recent_damage( *character );
        result["recorded"] = false;
        result["amount"] = 0;
        result["pain"] = 0;
        result["body_part"] = bodypart_str_id::NULL_ID().str();
        result["burn_reverted"] = false;
        return make_game_value_result( lua_state, sol::make_object( lua_state, std::move( result ) ) );
    }
    const std::optional<ccb::domains::character::recent_damage> hit =
        ccb::domains::character::take_recent_damage( *character );
    result["recorded"] = hit.has_value();
    result["amount"] = hit ? hit->amount : 0;
    result["pain"] = hit ? hit->pain : 0;
    result["body_part"] = hit ? hit->part.str() : bodypart_str_id::NULL_ID().str();
    result["burn_reverted"] = hit && hit->burn_reverted;
    return make_game_value_result( lua_state, sol::make_object( lua_state, std::move( result ) ) );
}

} // namespace cata::lua_platform::rt_services_detail

#endif // CATA_ENABLE_LUA_PLATFORM
