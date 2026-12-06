#include "domains/crafting/construction.h"

#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>
#include <memory>
#include <numeric>
#include <optional>
#include <queue>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/character_action_guard.h"
#include "domains/crafting/build_reqs.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/color.h"
#include "domains/crafting/construction_category.h"
#include "domains/crafting/construction_group.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/crafting.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/map/finite_water.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/generic_factory.h"
#include "domains/items/item_group.h"
#include "domains/items/iteminfo_query.h"
#include "domains/iuse/iuse.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mtype.h"
#include "domains/worldgen/north_america_soil.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/character/skill.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation_cache.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/veh_type.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"


#include "domains/crafting/crafting_internal.h"

static const trait_id trait_DEBUG_HS( "DEBUG_HS" );

namespace ccb::internal::crafting_split
{

bool has_pre_terrain( const map &here, const construction &con, const tripoint_bub_ms &p )
{
    if( con.pre_terrain.empty() ) {
        return true;
    }

    if( con.pre_is_furniture ) {
        furn_id f = here.furn( p );
        for( const auto &pre_terrain : con.pre_terrain ) {
            if( f == furn_id( pre_terrain ) ) {
                return true;
            }
        }
    } else {
        const ter_id t = here.ter( p );
        const ter_id ordinary = north_america::canonical_soil( t );
        for( const auto &pre_terrain : con.pre_terrain ) {
            const ter_id required( pre_terrain );
            if( t == required || ordinary == required ) {
                return true;
            }
        }
    }
    return false;
}

bool has_pre_terrain( const map &here, const Character &you, const construction &con )
{
    if( con.pre_terrain.empty() ) {
        return true;
    }

    tripoint_bub_ms avatar_pos = you.pos_bub();
    for( const tripoint_bub_ms &p : here.points_in_radius( avatar_pos, 1 ) ) {
        if( p != avatar_pos && has_pre_terrain( here, con, p ) ) {
            return true;
        }
    }
    return false;
}

void load_available_constructions( Character &player_character,
                                   std::vector<construction_group_str_id> &available,
                                   std::map<construction_category_id, std::vector<construction_group_str_id>> &cat_available,
                                   int filter_mode )
{
    cat_available.clear();
    available.clear();

    if( player_character.world() == nullptr || !player_character.world()->active_map_context() ) {
        return;
    }
    const map &here = player_character.world()->current_map();
    for( const construction &it : get_constructions() ) {
        if( !it.on_display || it.is_blacklisted() ) {
            continue;
        }
        bool ok = false;
        // filter_mode: 0 = all,
        // 1 = ready (skills & materials satisfied, but location not satisfied),
        // 2 = buildable here (skills & materials satisfied and location satisfied)
        if( filter_mode == 0 ) {
            ok = true;
        } else if( filter_mode == 1 ) {
            ok = ::player_can_build( player_character, player_character.crafting_inventory(), it, true ) &&
                 !can_construct( here, player_character, it );
        } else if( filter_mode == 2 ) {
            ok = ::player_can_build( player_character, player_character.crafting_inventory(), it, true ) &&
                 can_construct( here, player_character, it );
        }
        if( !ok ) {
            continue;
        }
        bool already_have_it = false;
        for( auto &avail_it : available ) {
            if( avail_it == it.group ) {
                already_have_it = true;
                break;
            }
        }
        if( !already_have_it ) {
            available.push_back( it.group );
            cat_available[it.category].push_back( it.group );
        }
    }
}

std::vector<const construction *> player_can_build_valid_constructions( Character &you,
        const temp_crafting_inventory &inv,
        const construction_group_str_id &group )
{
    std::vector<const construction *> result;

    // check all with the same group to see if player can build any
    // if so, it will be added to the result
    std::vector<const construction *> cons = constructions_by_group( group );
    for( const construction * &con : cons ) {
        if( ::player_can_build( you, inv, *con ) ) {
            result.push_back( con );
        }
    }
    return result;
}

bool player_can_build( Character &you, const temp_crafting_inventory &inv,
                       const construction_group_str_id &group )
{
    // check all with the same group to see if player can build any
    std::vector<const construction *> cons = constructions_by_group( group );
    for( const construction * &con : cons ) {
        if( ::player_can_build( you, inv, *con ) ) {
            return true;
        }
    }
    return false;
}

bool player_can_see_to_build( Character &you, const construction_group_str_id &group )
{
    if( you.fine_detail_vision_mod() < 4 || you.has_trait( trait_DEBUG_HS ) ) {
        return true;
    }
    std::vector<const construction *> cons = constructions_by_group( group );
    for( const construction * &con : cons ) {
        if( con->dark_craftable ) {
            return true;
        }
    }
    return false;
}

bool can_construct( const map &here, const Character &you, const construction &con )
{
    tripoint_bub_ms avatar_pos = you.pos_bub();
    for( const tripoint_bub_ms &p : here.points_in_radius( avatar_pos, 1 ) ) {
        if( p != avatar_pos && ::can_construct( here, con, p ) ) {
            return true;
        }
    }
    return false;
}

std::pair<std::map<tripoint_bub_ms, const construction *>, std::vector<const construction * >>
valid_constructions_near_player( const std::vector<construction_group_str_id> &groups,
                                 const temp_crafting_inventory &total_inv, Character &player_character )
{
    std::pair<std::map<tripoint_bub_ms, const construction *>, std::vector<const construction * >> ret;
    std::map<tripoint_bub_ms, const construction *> &valid = ret.first;
    std::vector<const construction *> &cons = ret.second;
    if( player_character.world() == nullptr || !player_character.world()->active_map_context() ) {
        return ret;
    }
    const map &here = player_character.world()->current_map();
    for( construction_group_str_id const &group : groups ) {
        std::vector<const construction *> const temp = constructions_by_group( group );
        for( const tripoint_bub_ms &p : here.points_in_radius( player_character.pos_bub(), 1 ) ) {
            for( const auto *con : temp ) {
                if( p != player_character.pos_bub() && ::can_construct( here, *con, p ) &&
                    ::player_can_build( player_character, total_inv, *con, true ) ) {
                    valid[ p ] = con;
                }
            }
        }
        std::move( temp.begin(), temp.end(), std::back_inserter( cons ) );
    }
    return ret;
}

std::optional<ter_id> excavated_pit_floor( const map &here, const tripoint_bub_ms &p )
{
    const tripoint_bub_ms below = p + tripoint::below;
    if( !here.supports_zlevels() || p.z() <= -OVERMAP_DEPTH || !here.inbounds( below ) ) {
        return std::nullopt;
    }

    const ter_id &terrain = here.ter( below );
    // Opening into an existing room, shaft or liquid must preserve that space.
    if( terrain->movecost > 0 ) {
        return terrain;
    }
    if( !terrain->has_flag( ter_furn_flag::TFLAG_NATURAL_UNDERGROUND ) || !terrain->bash ) {
        return std::nullopt;
    }
    const ter_str_id &floor = terrain->bash->ter_set_bashed_from_above;
    if( !floor.is_valid() || floor.is_null() || floor->movecost <= 0 ) {
        return std::nullopt;
    }
    return floor.id();
}

} // namespace ccb::internal::crafting_split
