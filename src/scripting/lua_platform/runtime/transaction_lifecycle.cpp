#include "scripting/lua_platform/runtime/transaction_impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <initializer_list>
#include <limits>
#include <locale>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_field_transformations.h"
#include "domains/map/field_type.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/hsv_color.h"
#include "domains/iexamine/iexamine_actors.h"
#include "domains/game/init.h"
#include "domains/items/item_group.h"
#include "domains/systems/json.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_state.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_accessories.h"
#include "domains/map/map_scale_constants.h"
#include "domains/character/martialarts.h"
#include "domains/worldgen/mod_tileset.h"
#include "domains/systems/mod_tracker.h"
#include "domains/character/mutation.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/profession.h"
#include "domains/worldgen/regional_settings.h"
#include "domains/systems/shop_cons_rate.h"
#include "domains/systems/translation.h"
#include "domains/systems/units.h"

namespace cata::lua_platform
{

using namespace runtime_detail;

content_transaction::content_transaction( std::string owner, std::size_t generation ) :
    pimpl_( std::make_unique<impl>( std::move( owner ), generation ) )
{
}

content_transaction::~content_transaction() = default;

void content_transaction::commit( ccb::sim::WorldRuntime *const world )
{
    if( !pimpl_->applied ) {
        return;
    }
    if( world != nullptr && pimpl_->applied_var_world_ == nullptr ) {
        for( const detail::platform_migration_data &entry : pimpl_->migration_undo ) {
            if( entry.kind == "var" ) {
                detail::insert_platform_var_migration( world, entry );
            }
        }
    }
    pimpl_->world.commit();
    pimpl_->item_content.commit();
    pimpl_->creatures.commit();
    pimpl_->character.commit();
    pimpl_->terrain_transform_undo.clear();
    pimpl_->post_process_generator_undo.clear();
    pimpl_->bash_damage_profile_undo.clear();
    pimpl_->scenario_undo.clear();
    pimpl_->vehicle_color_palette_undo.clear();
    pimpl_->monster_group_undo.clear();
    pimpl_->overmap_connection_undo.clear();
    pimpl_->speed_description_undo.clear();
    pimpl_->harvest_drop_type_undo.clear();
    pimpl_->harvest_undo.clear();
    pimpl_->construction_category_undo.clear();
    pimpl_->construction_group_undo.clear();
    pimpl_->vehicle_part_location_undo.clear();
    pimpl_->mood_face_undo.clear();
    pimpl_->damage_info_order_undo.clear();
    pimpl_->vehicle_part_category_undo.clear();
    pimpl_->named_color_undo.reset();
    pimpl_->rotatable_symbol_undo.reset();
    pimpl_->ascii_art_undo.clear();
    pimpl_->limb_score_undo.clear();
    pimpl_->hit_range_undo.reset();
    pimpl_->clothing_mod_undo.clear();
    pimpl_->overmap_land_use_code_undo.clear();
    pimpl_->overmap_vision_undo.clear();
    pimpl_->overmap_location_undo.clear();
    pimpl_->map_extra_collection_undo.clear();
    pimpl_->vehicle_group_undo.clear();
    pimpl_->vehicle_placement_undo.clear();
    pimpl_->vehicle_spawn_undo.clear();
    pimpl_->fault_group_undo.clear();
    pimpl_->explosion_light_undo.clear();
    pimpl_->addiction_type_undo.clear();
    pimpl_->character_modifier_undo.clear();
    pimpl_->start_location_undo.clear();
    pimpl_->climbing_aid_undo.clear();
    pimpl_->weather_type_undo.clear();
    pimpl_->event_transformation_undo.clear();
    pimpl_->event_statistic_undo.clear();
    pimpl_->relic_procgen_undo.clear();
    pimpl_->presentation.commit();
    pimpl_->attack_vector_undo.clear();
    pimpl_->trap_undo.clear();
    pimpl_->construction_undo.clear();
    pimpl_->construction_requirement_undo.clear();
    pimpl_->furniture_undo.clear();
    pimpl_->terrain_undo.clear();
    pimpl_->gate_undo.clear();
    pimpl_->fault_undo.clear();
    pimpl_->fault_fix_undo.clear();
    pimpl_->dream_undo = 0;
    pimpl_->achievement_undo.clear();
    pimpl_->blacklist_undo.clear();
    pimpl_->monster_filter_undo.reset();
    pimpl_->item_blacklist_undo.reset();
    pimpl_->scenario_blacklist_undo.reset();
    pimpl_->map_extra_undo.clear();
    pimpl_->weather_generator_undo.clear();
    pimpl_->migration_undo.clear();
    pimpl_->applied_var_world_ = nullptr;
    pimpl_->shopkeeper_undo.clear();
    pimpl_->trait_group_undo.clear();
    pimpl_->monster_adjustment_undo = 0;
    pimpl_->worldgen.commit();
    pimpl_->token->lifecycle = runtime_detail::handle_lifecycle::committed;
}

void content_transaction::seal()
{
    if( !pimpl_->applied ) {
        return;
    }
    pimpl_->world.seal();
    pimpl_->item_content.seal();
    pimpl_->creatures.seal();
    pimpl_->character.seal();
    pimpl_->presentation.seal();
    pimpl_->worldgen.seal();
    if( pimpl_->token->lifecycle == runtime_detail::handle_lifecycle::building ) {
        pimpl_->token->lifecycle = runtime_detail::handle_lifecycle::committed;
    }
}

void content_transaction::discard()
{
    rollback();
    pimpl_->world.discard();
    pimpl_->item_content.discard();
    pimpl_->creatures.discard();
    pimpl_->character.discard();
    pimpl_->presentation.discard();
    pimpl_->worldgen.discard();
    pimpl_->token->lifecycle = runtime_detail::handle_lifecycle::discarded;
}

bool content_transaction::was_applied() const
{
    return pimpl_->applied;
}

bool content_transaction::find_item_handler(
    const std::string_view item_id, const std::string_view phase,
    std::string &handler_id ) const
{
    return pimpl_->item_content.find_item_handler( item_id, phase, handler_id );
}

bool content_transaction::find_damage_handler(
    const std::string_view damage_id, const std::string_view phase,
    std::string &handler_id ) const
{
    return pimpl_->item_content.find_damage_handler( damage_id, phase, handler_id );
}

bool content_transaction::find_ammo_effect_handler(
    const std::string_view ammo_effect_id, std::string &handler_id ) const
{
    return pimpl_->item_content.find_ammo_effect_handler(
               ammo_effect_id, handler_id );
}

bool content_transaction::find_plant_lifecycle_handler(
    const std::string_view target, const std::string_view target_id,
    const std::string_view phase, std::string &handler_id ) const
{
    return pimpl_->item_content.find_plant_lifecycle_handler(
               target, target_id, phase, handler_id );
}


bool content_transaction::find_addiction_type_handler(
    const std::string_view addiction_type_id, std::string &handler_id ) const
{
    const auto found = std::find_if(
                           pimpl_->addiction_types.rbegin(), pimpl_->addiction_types.rend(),
    [addiction_type_id]( const runtime_detail::addiction_type_registration & entry ) {
        return entry.definition->id == addiction_type_id;
    } );
    if( found == pimpl_->addiction_types.rend() ) {
        return false;
    }
    handler_id = found->definition->tick_handler;
    return true;
}

bool content_transaction::find_character_modifier_handler(
    const std::string_view modifier_id, std::string &handler_id ) const
{
    const auto found = std::find_if(
                           pimpl_->character_modifiers.rbegin(), pimpl_->character_modifiers.rend(),
    [modifier_id]( const runtime_detail::character_modifier_registration & entry ) {
        return entry.definition->id == modifier_id;
    } );
    if( found == pimpl_->character_modifiers.rend() ) {
        return false;
    }
    handler_id = found->definition->evaluator_handler;
    return true;
}

bool content_transaction::find_weather_type_handler(
    const std::string_view weather_type_id_value, std::string &handler_id ) const
{
    const auto found = std::find_if(
                           pimpl_->weather_types.rbegin(), pimpl_->weather_types.rend(),
    [weather_type_id_value]( const runtime_detail::weather_type_registration & entry ) {
        return entry.definition->id == weather_type_id_value;
    } );
    if( found == pimpl_->weather_types.rend() ) {
        return false;
    }
    handler_id = found->definition->condition_handler;
    return true;
}

bool content_transaction::find_weather_debug_handler(
    const std::string_view weather_type_id_value, const bool entering, std::string &handler_id ) const
{
    const auto found = std::find_if(
                           pimpl_->weather_types.rbegin(), pimpl_->weather_types.rend(),
    [weather_type_id_value]( const runtime_detail::weather_type_registration & entry ) {
        return entry.definition->id == weather_type_id_value;
    } );
    if( found == pimpl_->weather_types.rend() ) {
        return false;
    }
    handler_id = entering ? found->definition->debug_enter_handler :
                 found->definition->debug_leave_handler;
    return true;
}

bool content_transaction::find_end_screen_handler(
    const std::string_view end_screen_id_value, std::string &handler_id ) const
{
    return pimpl_->presentation.find_end_screen_handler(
               end_screen_id_value, handler_id );
}

bool content_transaction::find_activity_type_handler(
    const std::string_view activity_type_id_value, const std::string_view phase,
    std::string &handler_id ) const
{
    return pimpl_->presentation.find_activity_type_handler(
               activity_type_id_value, phase, handler_id );
}

bool content_transaction::find_snippet_handler(
    const std::string_view snippet_id_value, std::string &category_id,
    std::string &handler_id ) const
{
    return pimpl_->presentation.find_snippet_handler(
               snippet_id_value, category_id, handler_id );
}


bool content_transaction::find_magic_type_handler( const std::string_view magic_type_id,
        const std::string_view phase, std::string &handler_id ) const
{
    return pimpl_->character.find_magic_type_handler(
               magic_type_id, phase, handler_id );
}

bool content_transaction::find_emission_handler(
    const std::string_view emission_id, std::string &handler_id ) const
{
    return pimpl_->creatures.find_emission_handler( emission_id, handler_id );
}

bool content_transaction::find_overmap_terrain_handler(
    const std::string_view terrain_id, const std::string_view phase,
    std::string &handler_id ) const
{
    return pimpl_->world.find_overmap_terrain_handler(
               std::string( terrain_id ), std::string( phase ), handler_id );
}

bool content_transaction::find_overmap_special_handler(
    const std::string_view special_id, const std::string_view phase,
    std::string &handler_id ) const
{
    return pimpl_->world.find_overmap_special_handler(
               std::string( special_id ), std::string( phase ), handler_id );
}

bool content_transaction::has_overmap_special_handlers() const
{
    return pimpl_->world.has_overmap_special_handlers();
}

bool content_transaction::find_vehicle_part_handler(
    const std::string_view part_id, const std::string_view phase,
    std::string &handler_id ) const
{
    return pimpl_->world.find_vehicle_part_handler(
               std::string( part_id ), std::string( phase ), handler_id );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
