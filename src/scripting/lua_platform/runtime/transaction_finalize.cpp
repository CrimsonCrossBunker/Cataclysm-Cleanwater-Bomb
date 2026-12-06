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

namespace
{

template<typename IdType, typename RegVec>
bool check_id_survival( const RegVec &regs, const char *kind, std::string &error )
{
    return check_finalized_survival( regs, kind, error, []( const std::string & id ) {
        return IdType( id ).is_valid();
    } );
}

template<typename Impl>
bool validate_finalized_catalogs_and_visuals( const Impl &self, std::string &error )
{
    if( !check_id_survival<construction_category_id>(
            self.construction_categories, "construction category", error ) ||
        !check_id_survival<construction_group_str_id>(
            self.construction_groups, "construction group", error ) ||
        !check_id_survival<vpart_location_id>(
            self.vehicle_part_locations, "vehicle part location", error ) ||
        !check_id_survival<mood_face_id>( self.mood_faces, "mood face", error ) ||
        !check_id_survival<damage_info_order_id>(
            self.damage_info_orders, "damage info order", error ) ||
        !check_finalized_survival(
            self.vehicle_part_categories, "vehicle part category", error,
    []( const std::string & id ) {
        return detail::vehicle_part_category_registry_find( id ) != nullptr;
    } ) ) {
        return false;
    }
    for( const named_color_registration &entry : self.named_colors ) {
        if( !detail::named_color_registry_contains( entry.definition->name ) ) {
            error = "Lua-first named color '" + entry.definition->name +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const rotatable_symbol_registration &entry : self.rotatable_symbols ) {
        if( detail::rotatable_symbol_registry_group(
                entry.definition->symbols.front() ).empty() ) {
            error = "Lua-first rotatable symbol '" + entry.definition->key +
                    "' did not survive global finalization";
            return false;
        }
    }
    if( !check_id_survival<ascii_art_id>( self.ascii_arts, "ASCII art", error ) ||
        !check_id_survival<limb_score_id>( self.limb_scores, "limb score", error ) ) {
        return false;
    }
    for( const hit_range_registration &entry : self.hit_ranges ) {
        const std::vector<std::int64_t> actual(
            Creature::dispersion_for_even_chance_of_good_hit.begin(),
            Creature::dispersion_for_even_chance_of_good_hit.end() );
        if( actual != entry.definition->even_good ) {
            error = "Lua-first hit range did not survive global finalization";
            return false;
        }
    }
    return true;
}

template<typename Impl>
bool validate_finalized_world_and_effects( const Impl &self, std::string &error )
{
    return check_id_survival<overmap_land_use_code_id>(
               self.overmap_land_use_codes, "overmap land-use code", error ) &&
           check_id_survival<oter_vision_id>(
               self.overmap_visions, "overmap vision", error ) &&
           check_id_survival<overmap_location_id>(
               self.overmap_locations, "overmap location", error ) &&
           check_id_survival<map_extra_collection_id>(
               self.map_extra_collections, "map-extra collection", error ) &&
           check_finalized_survival(
               self.vehicle_groups, "vehicle group", error,
    []( const std::string & id ) {
        return detail::vehicle_group_registry_find( id ) != nullptr;
    } ) &&
    check_finalized_survival(
        self.vehicle_placements, "vehicle placement", error,
    []( const std::string & id ) {
        return detail::vehicle_placement_registry_find( id ) != nullptr;
    } ) &&
    check_finalized_survival(
        self.vehicle_spawns, "vehicle spawn", error,
    []( const std::string & id ) {
        return detail::vehicle_spawn_registry_find( id ) != nullptr;
    } ) &&
    check_id_survival<fault_group_id>( self.fault_groups, "fault group", error ) &&
    check_id_survival<explosion_light_str_id>(
        self.explosion_lights, "explosion light", error ) &&
    check_id_survival<addiction_id>( self.addiction_types, "addiction type", error ) &&
    check_id_survival<character_modifier_id>(
        self.character_modifiers, "character modifier", error ) &&
    check_id_survival<start_location_id>( self.start_locations, "start location", error ) &&
    check_id_survival<climbing_aid_id>( self.climbing_aids, "climbing aid", error ) &&
    check_id_survival<weather_type_id>( self.weather_types, "weather type", error ) &&
    check_id_survival<string_id<event_transformation>>(
        self.event_transformations, "event transformation", error ) &&
    check_id_survival<event_statistic_id>(
        self.event_statistics, "event statistic", error ) &&
    check_id_survival<relic_procgen_id>( self.relic_procgens, "relic procgen", error );
}

template<typename Impl>
bool validate_finalized_systems_and_harvests( const Impl &self, std::string &error )
{
    if( !check_id_survival<attack_vector_id>( self.attack_vectors, "attack vector", error ) ) {
        return false;
    }
    for( const trap_registration &entry : self.traps ) {
        if( !trap_str_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first trap '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
        const std::string &spell = entry.definition->spell;
        if( !spell.empty() && !spell_id( spell ).is_valid() ) {
            error = "Lua-first trap '" + entry.definition->id + "' references unknown spell '" +
                    spell + "'";
            return false;
        }
    }
    if( !check_id_survival<construction_str_id>( self.constructions, "construction", error ) ||
        !check_id_survival<furn_str_id>( self.furniture, "furniture", error ) ||
        !check_id_survival<ter_str_id>( self.terrain, "terrain", error ) ||
        !check_id_survival<gate_id>( self.gates, "gate", error ) ||
        !check_id_survival<fault_id>( self.faults, "fault", error ) ||
        !check_id_survival<fault_fix_id>( self.fault_fixes, "fault fix", error ) ||
        !check_finalized_survival(
            self.achievements, "achievement", error,
    []( const std::string & id ) {
        return detail::platform_achievement_is_valid( id );
    } ) ||
    !check_id_survival<map_extra_id>( self.map_extras, "map extra", error ) ||
    !check_id_survival<weather_generator_id>(
        self.weather_generators, "weather generator", error ) ||
    !check_id_survival<speed_description_id>(
        self.speed_descriptions, "speed description", error ) ||
    !check_id_survival<harvest_drop_type_id>(
        self.harvest_drop_types, "harvest drop type", error ) ) {
        return false;
    }
    for( const harvest_registration &entry : self.harvests ) {
        const harvest_id id( entry.definition->id );
        if( !id.is_valid() || id->entries().size() != entry.definition->entries.size() ) {
            error = "Lua-first harvest '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    return check_id_survival<clothing_mod_id>(
               self.clothing_mods, "clothing modification", error ) &&
           check_id_survival<ter_furn_transform_id>(
               self.terrain_transforms, "terrain transform", error ) &&
           check_id_survival<pp_generator_id>(
               self.post_process_generators, "post-process generator", error );
}

} // namespace

bool content_transaction::validate_finalized( std::string &error ) const
{
    if( !pimpl_->applied ) {
        error = "content transaction for '" + pimpl_->owner + "' is not applied";
        return false;
    }
    if( pimpl_->finalization_validated ) {
        error = "content finalization for '" + pimpl_->owner +
                "' was already validated";
        return false;
    }
    if( !pimpl_->item_content.validate_finalized( error ) ||
        !check_id_survival<bash_damage_profile_id>(
            pimpl_->bash_damage_profiles, "bash damage profile", error ) ||
        !pimpl_->creatures.validate_finalized( error ) ) {
        return false;
    }
    for( const monster_group_registration &entry : pimpl_->monster_groups ) {
        for( const monster_group_entry_definition_data &spawn : entry.definition->entries ) {
            if( !spawn.resolve_after_finalization ) {
                continue;
            }
            const bool is_monster = !spawn.monster.empty();
            const std::string &id = is_monster ? spawn.monster : spawn.group;
            if( is_monster ? !mtype_id( id ).is_valid() : !mongroup_id( id ).is_valid() ) {
                error = "monster group '" + entry.definition->id +
                        "' references id '" + id + "' missing after finalization";
                return false;
            }
        }
    }
    for( const overmap_location_registration &entry : pimpl_->overmap_locations ) {
        for( const std::string &terrain : entry.definition->terrains ) {
            if( !oter_type_str_id( terrain ).is_valid() ) {
                error = "overmap location '" + entry.definition->id +
                        "' references unknown terrain '" + terrain + "' after finalization";
                return false;
            }
        }
    }
    if( !validate_finalized_catalogs_and_visuals( *pimpl_, error ) ||
        !validate_finalized_world_and_effects( *pimpl_, error ) ||
        !pimpl_->character.validate_finalized( error ) ||
        !pimpl_->presentation.validate_finalized( error ) ||
        !validate_finalized_systems_and_harvests( *pimpl_, error ) ||
        !pimpl_->worldgen.validate_finalized( error ) ||
        !pimpl_->world.validate_finalized( error ) ) {
        return false;
    }
    pimpl_->finalization_validated = true;
    error.clear();
    return true;
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
