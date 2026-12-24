#include "scripting/lua_platform/rt_services/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/achievement.h"
#include "domains/character/character.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/recipe_categories.h"
#include "domains/items/item_location.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_values.h"
#include "domains/map/map.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/type_id.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/units.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_health_ops.h"

static const efftype_id effect_sleep( "sleep" );

namespace cata::lua_platform::rt_services_detail
{

namespace
{

void install_inventory_and_achievement_extras( sol::table &services,
        const service_install_context &ctx )
{
    const auto &runtime_generation = ctx.runtime_generation;
    const auto &world_generation = ctx.world_generation;
    const auto &require_read = ctx.require_read;
    const auto &require_write = ctx.require_write;
    sol::table inventory = services["inventory"];
    inventory.set_function( "wielded", [require_read, runtime_generation,
                                                      world_generation]( sol::this_state state,
    const cata::lua_platform::game_handle & handle ) {
        require_read();
        sol::state_view lua_state( state );
        std::optional<cata::lua_platform::game_handle_error> error;
        Character *character = cata::lua_platform::resolve_exact_character(
                                   handle, runtime_generation(), world_generation(), error );
        if( character == nullptr ) {
            return cata::lua_platform::make_game_error_result( lua_state, *error );
        }
        item_location wielded = character->get_wielded_item();
        if( !wielded ) {
            return cata::lua_platform::make_game_value_result(
                       lua_state, sol::make_object( lua_state, sol::lua_nil ) );
        }
        const tripoint_abs_ms position = character->pos_abs();
        cata::lua_platform::game_handle_locator locator;
        locator.scope = "character_wielded";
        locator.stable_id = wielded->uid().get_value();
        locator.x = position.x();
        locator.y = position.y();
        locator.z = position.z();
        return cata::lua_platform::make_game_value_result(
                   lua_state, sol::make_object(
                       lua_state, cata::lua_platform::game_handle::from_item(
                           *wielded, std::move( locator ), runtime_generation(),
                           world_generation() ) ) );
    } );
    inventory.set_function( "is_wearing", [require_read, runtime_generation,
                                                         world_generation]( sol::this_state state,
                                                   const cata::lua_platform::game_handle & handle,
    const cata::lua_platform::script_game_id & id ) {
        require_read();
        if( id.kind() != "item" ) {
            throw std::invalid_argument(
                "services.inventory.is_wearing requires a GameId<item>" );
        }
        sol::state_view lua_state( state );
        std::optional<cata::lua_platform::game_handle_error> error;
        Character *character = cata::lua_platform::resolve_exact_character(
                                   handle, runtime_generation(), world_generation(), error );
        if( character == nullptr ) {
            return cata::lua_platform::make_game_error_result( lua_state, *error );
        }
        const itype_id native_id( id.value() );
        return cata::lua_platform::make_game_value_result(
                   lua_state, sol::make_object( lua_state, character->is_wearing( native_id ) ) );
    } );
    services["inventory"] = std::move( inventory );

    const std::weak_ptr<runtime> &weak = ctx.weak;
    sol::table achievements = services["achievements"];
    achievements.set_function( "complete", [weak, require_write](
    sol::this_state state, const cata::lua_platform::script_game_id & id ) {
        require_write();
        if( id.kind() != "achievement" || !id.is_valid() ) {
            throw std::invalid_argument(
                "services.achievements.complete requires a valid GameId<achievement>" );
        }
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner || owner->world_runtime == nullptr ||
            owner->world_runtime->achievements() == nullptr ) {
            throw std::runtime_error( "services.achievements.complete requires an active game" );
        }
        const achievement_id native_id( id.value() );
        achievements_tracker &tracker = *owner->world_runtime->achievements();
        const std::vector<const achievement *> valid = tracker.valid_achievements();
        const auto found = std::find_if( valid.begin(), valid.end(), [&native_id](
        const achievement * entry ) {
            return entry != nullptr && entry->id == native_id;
        } );
        bool changed = false;
        if( found != valid.end() &&
            tracker.is_completed( native_id ) == achievement_completion::pending ) {
            tracker.report_achievement( *found, achievement_completion::completed );
            changed = true;
        }
        sol::state_view lua_state( state );
        return cata::lua_platform::make_game_value_result(
                   lua_state, sol::make_object( lua_state, changed ) );
    } );
    services["achievements"] = std::move( achievements );
}

void install_recipe_basic_extras( sol::table &recipes, const service_install_context &ctx )
{
    const auto &runtime_generation = ctx.runtime_generation;
    const auto &world_generation = ctx.world_generation;
    const auto &require_read = ctx.require_read;
    const auto &require_write = ctx.require_write;
    recipes.set_function( "knows", [require_read, runtime_generation, world_generation](
                              sol::this_state state, const cata::lua_platform::game_handle & handle,
    const cata::lua_platform::script_game_id & id ) {
        require_read();
        if( id.kind() != "recipe" || !id.is_valid() ) {
            throw std::invalid_argument(
                "services.recipes.knows requires a valid GameId<recipe>" );
        }
        sol::state_view lua_state( state );
        std::optional<cata::lua_platform::game_handle_error> error;
        Character *character = cata::lua_platform::resolve_exact_character(
                                   handle, runtime_generation(), world_generation(), error );
        if( character == nullptr ) {
            return cata::lua_platform::make_game_error_result( lua_state, *error );
        }
        const bool known = character->knows_recipe( &recipe_id( id.value() ).obj() );
        return cata::lua_platform::make_game_value_result(
                   lua_state, sol::make_object( lua_state, known ) );
    } );
    recipes.set_function( "learn", [require_write, runtime_generation, world_generation](
                              sol::this_state state, const cata::lua_platform::game_handle & handle,
    const cata::lua_platform::script_game_id & id ) {
        require_write();
        if( id.kind() != "recipe" || !id.is_valid() ) {
            throw std::invalid_argument(
                "services.recipes.learn requires a valid GameId<recipe>" );
        }
        sol::state_view lua_state( state );
        std::optional<cata::lua_platform::game_handle_error> error;
        Character *character = cata::lua_platform::resolve_exact_character(
                                   handle, runtime_generation(), world_generation(), error );
        if( character == nullptr ) {
            return cata::lua_platform::make_game_error_result( lua_state, *error );
        }
        const recipe *target = &recipe_id( id.value() ).obj();
        const bool before = character->knows_recipe( target );
        character->learn_recipe( target );
        const bool known = character->knows_recipe( target );
        sol::table value = lua_state.create_table();
        value["changed"] = known != before;
        value["known"] = known;
        return cata::lua_platform::make_game_value_result(
                   lua_state, sol::make_object( lua_state, std::move( value ) ) );
    } );
    recipes.set_function( "forget", [require_write, runtime_generation, world_generation](
                              sol::this_state state, const cata::lua_platform::game_handle & handle,
    const cata::lua_platform::script_game_id & id ) {
        require_write();
        if( id.kind() != "recipe" || !id.is_valid() ) {
            throw std::invalid_argument(
                "services.recipes.forget requires a valid GameId<recipe>" );
        }
        sol::state_view lua_state( state );
        std::optional<cata::lua_platform::game_handle_error> error;
        Character *character = cata::lua_platform::resolve_exact_character(
                                   handle, runtime_generation(), world_generation(), error );
        if( character == nullptr ) {
            return cata::lua_platform::make_game_error_result( lua_state, *error );
        }
        const recipe *target = &recipe_id( id.value() ).obj();
        const bool before = character->knows_recipe( target );
        ccb::domains::character::forget_recipe( *character,  target );
        const bool known = character->knows_recipe( target );
        sol::table value = lua_state.create_table();
        value["changed"] = known != before;
        value["known"] = known;
        return cata::lua_platform::make_game_value_result(
                   lua_state, sol::make_object( lua_state, std::move( value ) ) );
    } );
}

void install_recipe_forget_category( sol::table &recipes, const service_install_context &ctx )
{
    const auto &runtime_generation = ctx.runtime_generation;
    const auto &world_generation = ctx.world_generation;
    const auto &require_write = ctx.require_write;
    recipes.set_function( "forget_category", [require_write, runtime_generation,
                                         world_generation]( sol::this_state state,
                                  const cata::lua_platform::game_handle & handle,
                                  const cata::lua_platform::script_game_id & category,
    const sol::optional<std::string> &subcategory ) {
        require_write();
        if( category.kind() != "crafting_category" || !category.is_valid() ) {
            throw std::invalid_argument(
                "services.recipes.forget_category requires a valid "
                "GameId<crafting_category>" );
        }
        const std::string native_subcategory = subcategory.value_or( std::string() );
        if( native_subcategory.size() > 256 ||
            native_subcategory.find( '\0' ) != std::string::npos ) {
            throw std::invalid_argument(
                "services.recipes.forget_category subcategory exceeds its native limit" );
        }
        sol::state_view lua_state( state );
        std::optional<cata::lua_platform::game_handle_error> error;
        Character *character = cata::lua_platform::resolve_exact_character(
                                   handle, runtime_generation(), world_generation(), error );
        if( character == nullptr ) {
            return cata::lua_platform::make_game_error_result( lua_state, *error );
        }
        const recipe_subset &known_recipes = ccb::domains::character::get_learned_recipes( *character );
        const std::size_t known_before = known_recipes.size();
        const std::vector<const recipe *> recipes_to_forget =
            recipes_from_cat( known_recipes, crafting_category_id( category.value() ),
                              native_subcategory, character->world() ).first;
        for( const recipe *entry : recipes_to_forget ) {
            ccb::domains::character::forget_recipe( *character,  entry );
        }
        const std::size_t known_after = ccb::domains::character::get_learned_recipes( *character ).size();
        const std::size_t forgotten_count = known_before > known_after ?
                                            known_before - known_after : 0;
        sol::table value = lua_state.create_table();
        value["changed"] = forgotten_count > 0;
        value["forgotten_count"] = forgotten_count;
        value["known_before"] = known_before;
        value["known_after"] = known_after;
        value["category"] = cata::lua_platform::script_game_id(
                                "crafting_category", category.value() );
        if( subcategory ) {
            value["subcategory"] = *subcategory;
        } else {
            value["subcategory"] = sol::nil;
        }
        return cata::lua_platform::make_game_value_result(
                   lua_state, sol::make_object( lua_state, std::move( value ) ) );
    } );
}

} // namespace

void install_services_world_extras( sol::table &services,
                                    const service_install_context &ctx )
{
    install_inventory_and_achievement_extras( services, ctx );
    sol::table recipes = services["recipes"];
    install_recipe_basic_extras( recipes, ctx );
    install_recipe_forget_category( recipes, ctx );
    services["recipes"] = std::move( recipes );
}

void install_services_sound_extras( sol::table &services,
                                    const service_install_context &ctx )
{
    const std::weak_ptr<runtime> &weak = ctx.weak;
    const auto &require_write = ctx.require_write;
    const auto play_audible_sound = [weak, require_write](
                                        std::string_view id, std::string_view variant,
                                        const sol::optional<int> &requested_volume,
    const bool from_outdoors, const bool native_direction ) {
        require_write();
        if( id.empty() || id.size() > 128 || id.find( '\0' ) != std::string::npos ||
            variant.empty() || variant.size() > 128 ||
            variant.find( '\0' ) != std::string::npos ) {
            throw std::invalid_argument(
                "services.sound audible playback requires bounded sound and variant ids" );
        }
        const int requested = requested_volume.value_or( 80 );
        if( requested < 0 || requested > 128 ) {
            throw std::invalid_argument(
                "services.sound audible playback volume must be within 0..128" );
        }
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner || owner->world_runtime == nullptr ||
            owner->world_runtime->primary_avatar() == nullptr ) {
            throw std::runtime_error( "services.sound requires an active world runtime" );
        }
        Character &player = owner->world_runtime->u();
        if( player.has_effect( effect_sleep ) || player.is_deaf() ) {
            return false;
        }
        int volume = requested;
        if( from_outdoors ) {
            if( owner->world_runtime->active_map_context() == nullptr ) {
                throw std::runtime_error( "services.sound requires an active map context" );
            }
            const map &here = owner->world_runtime->current_map();
            const int depth = std::max( 0, -here.get_abs_sub().z() );
            if( depth > 0 ) {
                const double hearing = std::max(
                                           0.01, static_cast<double>( ccb::domains::character::hearing_ability( player ) ) );
                const int denominator = std::max(
                                            1, static_cast<int>( std::ceil(
                                                        2.0 * depth / hearing ) ) );
                std::uniform_int_distribution<int> gate( 1, denominator );
                if( gate( owner->random_engine ) != 1 ) {
                    return false;
                }
                if( !requested_volume ) {
                    volume = std::clamp(
                                 static_cast<int>( std::round( 80.0 * hearing ) ),
                                 0, 128 );
                }
            }
        }
        if( native_direction ) {
            sfx::play_variant_sound( owner->world_runtime, id, variant, volume,
                                     random_direction( owner->world_runtime ) );
        } else {
            std::uniform_real_distribution<double> direction( 0.0, 360.0 );
            sfx::play_variant_sound(
                owner->world_runtime, id, variant, volume,
                units::from_degrees( direction( owner->random_engine ) ) );
        }
        return true;
    };
    sol::table platform_sound = services["sound"];
    platform_sound.set_function( "play_if_audible", [play_audible_sound](
                                     std::string_view id, std::string_view variant,
    const sol::optional<int> &volume, const sol::optional<bool> &native_direction ) {
        return play_audible_sound( id, variant, volume, false, native_direction.value_or( false ) );
    } );
    platform_sound.set_function( "play_from_outdoors", [play_audible_sound](
                                     std::string_view id, std::string_view variant,
    const sol::optional<int> &volume ) {
        return play_audible_sound( id, variant, volume, true, false );
    } );
    services["sound"] = std::move( platform_sound );

}

} // namespace cata::lua_platform::rt_services_detail

#endif // CATA_ENABLE_LUA_PLATFORM
