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

#include "cached_options.h"
#include "calendar.h"
#include "catacharset.h"
#include "color.h"
#include "coordinates.h"
#include "creature.h"
#include "enum_conversions.h"
#include "enums.h"
#include "event.h"
#include "event_field_transformations.h"
#include "field_type.h"
#include "generic_factory.h"
#include "hsv_color.h"
#include "iexamine_actors.h"
#include "init.h"
#include "item.h"
#include "item_group.h"
#include "json.h"
#include "lua_platform_bindings_values.h"
#include "lua_platform_handle.h"
#include "lua_platform_state.h"
#include "magic_enchantment.h"
#include "map_accessories.h"
#include "map_scale_constants.h"
#include "martialarts.h"
#include "mod_tileset.h"
#include "mod_tracker.h"
#include "mutation.h"
#include "output.h"
#include "overmap_ui.h"
#include "profession.h"
#include "regional_settings.h"
#include "shop_cons_rate.h"
#include "translation.h"
#include "units.h"

namespace cata::lua_platform
{

using namespace runtime_detail;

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
    if( !pimpl_->item_content.validate_finalized( error ) ) {
        return false;
    }
    for( const bash_damage_profile_registration &entry :
         pimpl_->bash_damage_profiles ) {
        if( !bash_damage_profile_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first bash damage profile '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    if( !pimpl_->creatures.validate_finalized( error ) ) {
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
    for( const construction_category_registration &entry :
         pimpl_->construction_categories ) {
        if( !construction_category_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first construction category '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const construction_group_registration &entry : pimpl_->construction_groups ) {
        if( !construction_group_str_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first construction group '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const vehicle_part_location_registration &entry :
         pimpl_->vehicle_part_locations ) {
        if( !vpart_location_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first vehicle part location '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const mood_face_registration &entry : pimpl_->mood_faces ) {
        if( !mood_face_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first mood face '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const damage_info_order_registration &entry : pimpl_->damage_info_orders ) {
        if( !damage_info_order_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first damage info order '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const vehicle_part_category_registration &entry :
         pimpl_->vehicle_part_categories ) {
        if( detail::vehicle_part_category_registry_find( entry.definition->id ) == nullptr ) {
            error = "Lua-first vehicle part category '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const named_color_registration &entry : pimpl_->named_colors ) {
        if( !detail::named_color_registry_contains( entry.definition->name ) ) {
            error = "Lua-first named color '" + entry.definition->name +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const rotatable_symbol_registration &entry : pimpl_->rotatable_symbols ) {
        if( detail::rotatable_symbol_registry_group(
                entry.definition->symbols.front() ).empty() ) {
            error = "Lua-first rotatable symbol '" + entry.definition->key +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const ascii_art_registration &entry : pimpl_->ascii_arts ) {
        if( !ascii_art_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first ASCII art '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const limb_score_registration &entry : pimpl_->limb_scores ) {
        if( !limb_score_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first limb score '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const hit_range_registration &entry : pimpl_->hit_ranges ) {
        const std::vector<std::int64_t> actual(
            Creature::dispersion_for_even_chance_of_good_hit.begin(),
            Creature::dispersion_for_even_chance_of_good_hit.end() );
        if( actual != entry.definition->even_good ) {
            error = "Lua-first hit range did not survive global finalization";
            return false;
        }
    }
    for( const overmap_land_use_code_registration &entry :
         pimpl_->overmap_land_use_codes ) {
        if( !overmap_land_use_code_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first overmap land-use code '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const overmap_vision_registration &entry : pimpl_->overmap_visions ) {
        if( !oter_vision_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first overmap vision '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const overmap_location_registration &entry : pimpl_->overmap_locations ) {
        if( !overmap_location_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first overmap location '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const map_extra_collection_registration &entry : pimpl_->map_extra_collections ) {
        if( !map_extra_collection_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first map-extra collection '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const vehicle_group_registration &entry : pimpl_->vehicle_groups ) {
        if( detail::vehicle_group_registry_find( entry.definition->id ) == nullptr ) {
            error = "Lua-first vehicle group '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const vehicle_placement_registration &entry : pimpl_->vehicle_placements ) {
        if( detail::vehicle_placement_registry_find( entry.definition->id ) == nullptr ) {
            error = "Lua-first vehicle placement '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const vehicle_spawn_registration &entry : pimpl_->vehicle_spawns ) {
        if( detail::vehicle_spawn_registry_find( entry.definition->id ) == nullptr ) {
            error = "Lua-first vehicle spawn '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const fault_group_registration &entry : pimpl_->fault_groups ) {
        if( !fault_group_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first fault group '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const explosion_light_registration &entry : pimpl_->explosion_lights ) {
        if( !explosion_light_str_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first explosion light '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const addiction_type_registration &entry : pimpl_->addiction_types ) {
        if( !addiction_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first addiction type '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const character_modifier_registration &entry : pimpl_->character_modifiers ) {
        if( !character_modifier_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first character modifier '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const start_location_registration &entry : pimpl_->start_locations ) {
        if( !start_location_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first start location '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const climbing_aid_registration &entry : pimpl_->climbing_aids ) {
        if( !climbing_aid_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first climbing aid '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const weather_type_registration &entry : pimpl_->weather_types ) {
        if( !weather_type_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first weather type '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const event_transformation_registration &entry : pimpl_->event_transformations ) {
        if( !string_id<event_transformation>( entry.definition->id ).is_valid() ) {
            error = "Lua-first event transformation '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const event_statistic_registration &entry : pimpl_->event_statistics ) {
        if( !event_statistic_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first event statistic '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const relic_procgen_registration &entry : pimpl_->relic_procgens ) {
        if( !relic_procgen_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first relic procgen '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    if( !pimpl_->character.validate_finalized( error ) ) {
        return false;
    }
    if( !pimpl_->presentation.validate_finalized( error ) ) {
        return false;
    }
    for( const attack_vector_registration &entry : pimpl_->attack_vectors ) {
        if( !attack_vector_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first attack vector '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const trap_registration &entry : pimpl_->traps ) {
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
    for( const construction_registration &entry : pimpl_->constructions ) {
        if( !construction_str_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first construction '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const furniture_registration &entry : pimpl_->furniture ) {
        if( !furn_str_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first furniture '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const terrain_registration &entry : pimpl_->terrain ) {
        if( !ter_str_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first terrain '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const gate_registration &entry : pimpl_->gates ) {
        if( !gate_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first gate '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const fault_registration &entry : pimpl_->faults ) {
        if( !fault_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first fault '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const fault_fix_registration &entry : pimpl_->fault_fixes ) {
        if( !fault_fix_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first fault fix '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const achievement_registration &entry : pimpl_->achievements ) {
        if( !detail::platform_achievement_is_valid( entry.definition->id ) ) {
            error = "Lua-first achievement '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const map_extra_registration &entry : pimpl_->map_extras ) {
        if( !map_extra_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first map extra '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const weather_generator_registration &entry :
         pimpl_->weather_generators ) {
        if( !weather_generator_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first weather generator '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const speed_description_registration &entry : pimpl_->speed_descriptions ) {
        if( !speed_description_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first speed description '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const harvest_drop_type_registration &entry : pimpl_->harvest_drop_types ) {
        if( !harvest_drop_type_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first harvest drop type '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const harvest_registration &entry : pimpl_->harvests ) {
        const harvest_id id( entry.definition->id );
        if( !id.is_valid() || id->entries().size() != entry.definition->entries.size() ) {
            error = "Lua-first harvest '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const clothing_mod_registration &entry : pimpl_->clothing_mods ) {
        if( !clothing_mod_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first clothing modification '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const terrain_transform_registration &entry : pimpl_->terrain_transforms ) {
        if( !ter_furn_transform_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first terrain transform '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const post_process_generator_registration &entry :
         pimpl_->post_process_generators ) {
        if( !pp_generator_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first post-process generator '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    if( !pimpl_->worldgen.validate_finalized( error ) ) {
        return false;
    }
    if( !pimpl_->world.validate_finalized( error ) ) {
        return false;
    }
    pimpl_->finalization_validated = true;
    error.clear();
    return true;
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
