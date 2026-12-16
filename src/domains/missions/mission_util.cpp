#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/cata_assert.h"
#include "domains/character/character_action_guard.h"
#include "domains/worldgen/city.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/enums.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/game/init.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/map/line.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/worldgen/mapgen_functions.h"
#include "domains/missions/mission.h"
#include "domains/npc/npc.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"

namespace
{
constexpr int local_mission_range = 20000 / ( 2 * SEEX );
} // namespace

static tripoint_abs_omt reveal_destination( const std::string &type, const Character &who )
{
    const ccb::sim::WorldRuntime *const wr = who.world();
    cata_assert( wr != nullptr && wr->overmaps() != nullptr );
    overmapbuffer &omb = *wr->overmaps();
    const tripoint_abs_omt your_pos = who.pos_abs_omt();
    const tripoint_abs_omt center_pos =
        omb.find_random( your_pos, type, ccb::sim::random::range( who.world(),  40, 80 ), false );

    if( !center_pos.is_invalid() ) {
        omb.reveal( center_pos, 2 );
        return center_pos;
    }

    return tripoint_abs_omt::invalid;
}

static void reveal_route( mission *miss, const tripoint_abs_omt &destination, const Character &who )
{
    const ccb::sim::WorldRuntime *const wr =
        who.world() != nullptr ? who.world() : ( miss != nullptr ? miss->world() : nullptr );
    const npc *p = wr != nullptr && wr->creatures() != nullptr && miss != nullptr ?
                   wr->creatures()->find_npc( miss->get_npc_id() ) : nullptr;
    if( p == nullptr ) {
        debugmsg( "couldn't find an NPC!" );
        return;
    }

    const tripoint_abs_omt source = who.pos_abs_omt();
    cata_assert( wr->overmaps() != nullptr );
    overmapbuffer &omb = *wr->overmaps();

    const tripoint_abs_omt source_road = omb.find_closest( source, "road", 3, false );
    const tripoint_abs_omt dest_road = omb.find_closest( destination, "road", 3, false );

    if( omb.reveal_route( source_road, dest_road ) ) {
        who.add_msg_if_player( _( "%s also marks the road that leads to it…" ), p->get_name() );
    }
}

static void reveal_target( mission *miss, const std::string &omter_id, const Character &who )
{
    const ccb::sim::WorldRuntime *const wr =
        who.world() != nullptr ? who.world() : ( miss != nullptr ? miss->world() : nullptr );
    const npc *p = wr != nullptr && wr->creatures() != nullptr && miss != nullptr ?
                   wr->creatures()->find_npc( miss->get_npc_id() ) : nullptr;
    if( p == nullptr ) {
        debugmsg( "couldn't find an NPC!" );
        return;
    }

    const tripoint_abs_omt destination = reveal_destination( omter_id, who );
    if( !destination.is_invalid() ) {
        cata_assert( wr->overmaps() != nullptr );
        overmapbuffer &omb = *wr->overmaps();
        const oter_id oter = omb.ter( destination );
        who.add_msg_if_player( _( "%s has marked the only %s known to them on your map." ), p->get_name(),
                               oter->get_name( om_vision_level::full ) );
        miss->set_target( destination );
        if( ccb::sim::random::chance( who.world(),  3 ) ) {
            reveal_route( miss, destination, who );
        }
    }
}

static void reveal_any_target( mission *miss, const std::vector<std::string> &omter_ids,
                               const Character &who )
{
    reveal_target( miss, random_entry( who.world(),  omter_ids ), who );
}

bool mission_util::reveal_road( const tripoint_abs_omt &source, const tripoint_abs_omt &dest,
                                overmapbuffer &omb )
{
    const tripoint_abs_omt source_road = omb.find_closest( source, "road", 3, false );
    const tripoint_abs_omt dest_road = omb.find_closest( dest, "road", 3, false );
    return omb.reveal_route( source_road, dest_road );
}

/**
 * Given a (valid!) city reference, select a random house within the city borders.
 * @return global overmap terrain coordinates of the house.
 */
static tripoint_abs_omt random_house_in_city( const city_reference &cref, overmapbuffer &omb )
{
    const tripoint_abs_omt city_center_omt =
        project_to<coords::omt>( cref.abs_sm_pos );
    std::vector<tripoint_abs_omt> valid;
    for( const tripoint_abs_omt &p : points_in_radius( city_center_omt, cref.city->size ) ) {
        if( omb.check_ot( "house", ot_match_type::prefix, p ) ) {
            valid.push_back( p );
        }
    }
    return random_entry( omb.world(),  valid,
                         city_center_omt ); // center of the city is a good fallback
}

tripoint_abs_omt mission_util::random_house_in_closest_city( const Character &player_character )
{
    const tripoint_abs_sm center = player_character.pos_abs_sm();
    const ccb::sim::WorldRuntime *const wr = player_character.world();
    cata_assert( wr != nullptr && wr->overmaps() != nullptr );
    overmapbuffer &omb = *wr->overmaps();
    const city_reference cref = omb.closest_city( center );
    if( !cref || rl_dist( player_character.pos_abs_omt(),
                          project_to<coords::omt>( cref.abs_sm_pos ) ) > local_mission_range ) {
        debugmsg( "could not find closest city" );
        return player_character.pos_abs_omt();
    }
    const tripoint_abs_omt house = random_house_in_city( cref, omb );
    return rl_dist( player_character.pos_abs_omt(), house ) <= local_mission_range ?
           house : project_to<coords::omt>( cref.abs_sm_pos );
}

/**
 * Set target of mission to closest overmap terrain of that type,
 * reveal the area around it (uses reveal with reveal_rad),
 * and returns the mission target.
*/
tripoint_abs_omt mission_util::target_om_ter(
    tripoint_abs_omt origin, const std::string &omter, int reveal_rad, mission *miss, bool must_see,
    int target_z )
{
    const ccb::sim::WorldRuntime *const wr = miss != nullptr ? miss->world() : nullptr;
    cata_assert( wr != nullptr && wr->overmaps() != nullptr );
    overmapbuffer &omb = *wr->overmaps();
    origin.z() = target_z;
    const tripoint_abs_omt place = omb.find_closest( origin, omter, 0, must_see );
    if( !place.is_invalid() && reveal_rad >= 0 ) {
        omb.reveal( place, reveal_rad );
    }
    miss->set_target( place );
    return place;
}

tripoint_abs_omt mission_util::target_om_ter_random( const std::string &omter, int reveal_rad,
        mission *miss, bool must_see, int range, tripoint_abs_omt loc )
{
    const ccb::sim::WorldRuntime *const wr = miss != nullptr ? miss->world() : nullptr;
    cata_assert( wr != nullptr && wr->primary_character() != nullptr && wr->overmaps() != nullptr );
    Character &player_character = wr->player();
    if( loc.is_invalid() ) {
        loc = player_character.pos_abs_omt();
    }

    overmapbuffer &omb = *wr->overmaps();
    auto places = omb.find_all( loc, omter, range, must_see );
    if( places.empty() ) {
        return player_character.pos_abs_omt();
    }
    const overmap *loc_om = omb.get_existing_om_global( loc ).om;
    cata_assert( loc_om );

    std::vector<tripoint_abs_omt> places_om;
    for( auto &i : places ) {
        if( loc_om == omb.get_existing_om_global( i ).om ) {
            places_om.push_back( i );
        }
    }

    const tripoint_abs_omt place = random_entry( player_character.world(),  places_om );
    if( reveal_rad >= 0 ) {
        omb.reveal( place, reveal_rad );
    }
    miss->set_target( place );
    return place;
}

mission_target_params mission_util::parse_mission_om_target( const JsonObject &jo )
{
    mission_target_params p;
    optional( jo, false, "om_terrain", p.overmap_terrain );
    if( jo.has_member( "om_terrain_match_type" ) ) {
        p.overmap_terrain_match_type = jo.get_enum_value<ot_match_type>( "om_terrain_match_type" );
    }
    if( jo.get_bool( "origin_npc", false ) ) {
        p.origin_u = false;
    }
    optional( jo, false, "om_terrain_replace", p.replaceable_overmap_terrain );
    optional( jo, false, "om_special", p.overmap_special );
    optional( jo, false, "reveal_radius", p.reveal_radius );
    if( jo.has_member( "must_see" ) ) {
        p.must_see = jo.get_bool( "must_see" );
    }
    if( jo.has_member( "cant_see" ) ) {
        p.cant_see = jo.get_bool( "cant_see" );
    }
    if( jo.has_member( "exclude_seen" ) ) {
        p.random = jo.get_bool( "exclude" );
    }
    if( jo.has_member( "random" ) ) {
        p.random = jo.get_bool( "random" );
    }
    if( !p.random && jo.has_member( "search_range" ) ) {
        jo.throw_error_at( "search_range",
                           "There's no reason to change max search range if your search isn't random." );
    }
    optional( jo, false, "search_range", p.search_range, OMAPX * 3 );
    optional( jo, false, "min_distance", p.min_distance );

    if( jo.has_member( "offset_x" ) || jo.has_member( "offset_y" ) || jo.has_member( "offset_z" ) ) {
        tripoint_rel_omt offset;
        if( jo.has_member( "offset_x" ) ) {
            offset.x() = jo.get_int( "offset_x" );
        }
        if( jo.has_member( "offset_y" ) ) {
            offset.y() = jo.get_int( "offset_y" );
        }
        if( jo.has_member( "offset_z" ) ) {
            offset.z() = jo.get_int( "offset_z" );
        }
        p.offset = offset;
    }
    optional( jo, false, "z", p.z );
    optional( jo, false, "var", p.target_var );
    return p;
}

void mission_util::set_reveal( const std::string &terrain,
                               std::vector<std::function<void( mission *, Character & )>> &funcs )
{
    auto mission_func = [ terrain ]( mission * miss, Character & who ) {
        reveal_target( miss, terrain, who );
    };
    funcs.emplace_back( std::move( mission_func ) );
}

void mission_util::set_reveal_any( const JsonArray &ja,
                                   std::vector<std::function<void( mission *, Character & )>> &funcs )
{
    std::vector<std::string> terrains;
    for( const std::string terrain : ja ) {
        terrains.push_back( terrain );
    }
    auto mission_func = [ terrains = std::move( terrains ) ]( mission * miss, Character & who ) {
        reveal_any_target( miss, terrains, who );
    };
    funcs.emplace_back( std::move( mission_func ) );
}

void mission_util::set_assign_om_target( const JsonObject &jo,
        std::vector<std::function<void( mission *, Character & )>> &funcs )
{
    mission_target_params p = parse_mission_om_target( jo );
    auto mission_func = [p = std::move( p )]( mission * miss, Character & who ) mutable {
        p.mission_pointer = miss;
        dialogue d( talker::create( who ), nullptr );
        assign_mission_target( p, d );
    };
    funcs.emplace_back( std::move( mission_func ) );
}

bool mission_util::set_update_mapgen( const JsonObject &jo,
                                      std::vector<std::function<void( mission *, Character & )>> &funcs )
{
    bool defer = false;
    mapgen_update_func update_map = add_mapgen_update_func( jo, defer );
    if( defer ) {
        jo.allow_omitted_members();
        return false;
    }

    if( jo.has_member( "om_terrain" ) ) {
        const std::string om_terrain = jo.get_string( "om_terrain" );
        auto mission_func = [update_map = std::move( update_map ), om_terrain]( mission * miss,
            Character & who ) {
            const ccb::sim::WorldRuntime *const wr =
                who.world() != nullptr ? who.world() : ( miss != nullptr ? miss->world() : nullptr );
            cata_assert( wr != nullptr && wr->overmaps() != nullptr );
            overmapbuffer &omb = *wr->overmaps();
            tripoint_abs_omt origin = miss->has_target() ? miss->get_target() : who.pos_abs_omt();
            origin.z() = 0;
            tripoint_abs_omt update_pos3 =
                omb.find_closest( origin, om_terrain, local_mission_range, false );
            if( !update_pos3.is_invalid() && rl_dist( origin, update_pos3 ) > local_mission_range ) {
                update_pos3 = tripoint_abs_omt::invalid;
            }
            if( !update_pos3.is_invalid() ) {
                omb.reveal( update_pos3, 1 );
                update_map( update_pos3, miss );
            }
        };
        funcs.emplace_back( std::move( mission_func ) );
    } else {
        auto mission_func = [update_map = std::move( update_map )]( mission * miss, Character & ) {
            if( miss->has_target() ) {
                update_map( miss->get_target(), miss );
            }
        };
        funcs.emplace_back( std::move( mission_func ) );
    }
    return true;
}

bool mission_util::load_funcs( const JsonObject &jo,
                               std::vector<std::function<void( mission *, Character & )>> &funcs )
{
    if( jo.has_string( "reveal_om_ter" ) ) {
        const std::string target_terrain = jo.get_string( "reveal_om_ter" );
        set_reveal( target_terrain, funcs );
    } else if( jo.has_member( "reveal_om_ter" ) ) {
        set_reveal_any( jo.get_array( "reveal_om_ter" ), funcs );
    } else if( jo.has_member( "assign_mission_target" ) ) {
        JsonObject mission_target = jo.get_object( "assign_mission_target" );
        set_assign_om_target( mission_target, funcs );
    }

    if( jo.has_object( "update_mapgen" ) ) {
        JsonObject update_mapgen = jo.get_object( "update_mapgen" );
        if( !set_update_mapgen( update_mapgen, funcs ) ) {
            return false;
        }
    } else {
        for( JsonObject update_mapgen : jo.get_array( "update_mapgen" ) ) {
            if( !set_update_mapgen( update_mapgen, funcs ) ) {
                return false;
            }
        }
    }

    return true;
}

// The factory can defer a Lua mission until a copy-from parent has loaded.
// Keep its native operations available until the factory finishes resolving them.
namespace
{
struct ordered_mission_phase {
    talk_effect_t actions;
    ccb::domains::registries::MissionPhaseHandlers handlers;
};
} // namespace

namespace ccb::domains::registries
{
struct staged_mission_actions_buffer {
    std::vector<ordered_mission_phase> storage;
};
} // namespace ccb::domains::registries

namespace
{
std::vector<ordered_mission_phase> &staged_mission_actions_store()
{
    DynamicDataLoader &loader = DynamicDataLoader::get_instance();
    if( !loader.staged_mission_actions_buffer_ptr() ) {
        loader.set_staged_mission_actions_buffer_ptr(
            std::make_shared<ccb::domains::registries::staged_mission_actions_buffer>() );
    }
    return loader.staged_mission_actions_buffer_ptr()->storage;
}
} // namespace

std::size_t ccb::domains::registries::stage_mission_actions( talk_effect_t actions,
        MissionPhaseHandlers handlers )
{
    std::vector<ordered_mission_phase> &storage = staged_mission_actions_store();
    storage.push_back( { std::move( actions ), std::move( handlers ) } );
    return storage.size() - 1;
}

void ccb::domains::registries::clear_staged_mission_actions()
{
    staged_mission_actions_store().clear();
}

bool mission_type::parse_funcs( const JsonObject &jo, std::string_view src,
                                [[maybe_unused]] std::string_view phase,
                                std::function<void( mission *, Character & )> &phase_func )
{
    std::vector<std::function<void( mission *, Character & )>> map_actions;
    if( !mission_util::load_funcs( jo, map_actions ) ) {
        return false;
    }
    std::vector<std::function<void( mission *, Character &, ::dialogue & )>> steps;
    const auto append_effect = [&]( talk_effect_fun_t effect ) {
        const auto &rewards = effect.get_likely_rewards();
        likely_rewards.insert( likely_rewards.end(), rewards.begin(), rewards.end() );
        steps.emplace_back( [effect = std::move( effect )]( mission *, Character &, ::dialogue & d ) {
            effect( d );
        } );
    };
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    const auto append_handler = [&]( const std::string & handler ) {
        steps.emplace_back( [owner = std::string( src ), phase_name = std::string( phase ), handler](
                                mission * miss, Character & who, ::dialogue & ) {
            ccb::sim::scripting::active_domain_script_port( who.world() )
                .invoke_mission_phase_handler(
                    owner, miss->get_type().id.str(), phase_name, handler, miss, who );
        } );
    };
    const auto append_handlers = [&]( const char *field ) {
        if( const auto callback = jo.get_member_opt( field ) ) {
            if( callback->has_source_file() ) {
                callback->throw_error( "mission callback metadata is reserved for ordered Lua definitions" );
            }
            for( const std::string &handler : jo.get_as_string_array( field ) ) {
                append_handler( handler );
            }
        }
    };
    append_handlers( "//ccb_lua_mission_before_rewards" );
#endif
    const talk_effect_t talk_effects( jo, "effect", src );
    for( const talk_effect_fun_t &effect : talk_effects.effects ) {
        append_effect( effect );
    }
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    if( const auto actions = jo.get_member_opt( "//ccb_lua_mission_actions" ) ) {
        if( actions->has_source_file() ) {
            actions->throw_error( "mission action metadata is reserved for ordered Lua definitions" );
        }
        const ordered_mission_phase &staged =
            staged_mission_actions_store().at( actions->get_uint64() );
        auto effect = staged.actions.effects.begin();
        for( const auto &[index, handler] : staged.handlers ) {
            const auto before = staged.actions.effects.begin() + index;
            for( ; effect != before; ++effect ) {
                append_effect( *effect );
            }
            append_handler( handler );
        }
        for( ; effect != staged.actions.effects.end(); ++effect ) {
            append_effect( *effect );
        }
    }
    append_handlers( "//ccb_lua_mission_handler" );
#endif
    for( auto &map_action : map_actions ) {
        steps.emplace_back( [run = std::move( map_action )]( mission * miss, Character & who,
            ::dialogue & ) {
            run( miss, who );
        } );
    }
    phase_func = [steps = std::move( steps )]( mission * miss, Character & who ) {
        const int mission_id = miss->get_id();
        const std::size_t generation = miss->identity_generation();
        const character_id assigned_owner = miss->get_assigned_player_id();
        const bool was_active = miss->in_progress();
        const character_action_guard owner( who );
        const ccb::sim::WorldRuntime *const wr =
            ( miss != nullptr && miss->world() != nullptr ) ? miss->world() : who.world();
        npc *beta_npc = wr != nullptr && wr->creatures() != nullptr ?
                        wr->creatures()->find_npc( miss->get_npc_id() ) : nullptr;
        std::optional<character_action_guard> giver;
        if( beta_npc ) {
            // A giver's death is itself a native mission-failure trigger.
            // Retain that dead instance for the phase's beta dialogue without
            // suppressing the surviving owner's failure effects.
            giver.emplace( *beta_npc, beta_npc->is_dead() );
        }
        const auto live = [&]() {
            const ccb::sim::WorldRuntime *const rt =
                ( miss != nullptr && miss->world() != nullptr ) ? miss->world() : who.world();
            auto *const missions = rt != nullptr ? rt->missions() : nullptr;
            return owner && ( !giver || *giver ) && ( missions != nullptr &&
                    missions->find( mission_id, true ) == miss ) &&
                   miss->identity_generation() == generation && miss->get_assigned_player_id() == assigned_owner &&
                   miss->in_progress() == was_active;
        };
        ::dialogue d( talker::create( who ),
                      beta_npc == nullptr ? nullptr : talker::create( beta_npc ) );
        for( const auto &step : steps ) {
            if( !live() ) {
                return;
            }
            step( miss, who, d );
        }
    };
    return true;
}
