#include "domains/character/player_session_state.h"

#include <cmath>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_path.h"
#include "domains/character/character.h"
#include "domains/items/explored_item_memory.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_vision_ops.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/map/level_cache.h"
#include "domains/map/map_query_ops.h"
#include "domains/map/map_memory.h"
#include "domains/map/map_scale_constants.h"
#include "domains/missions/mission.h"
#include "domains/combat/ranged.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/timed_event.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vehicle.h"

namespace ccb::domains::character
{

bool should_show_map_memory( const Character &who )
{
    return you_know_where_you_are( who.world() );
}

bool save_map_memory( Character &who )
{
    return player_session( who ).player_map_memory->save( who.pos_abs(), who.world() );
}

void load_map_memory( Character &who )
{
    player_session( who ).player_map_memory->load( who.pos_abs(), who.world() );
}

void clear_map_memory( Character &who )
{
    player_session( who ).player_map_memory->clear();
    ccb::domains::items::clear_explored_item_memory( who );
    if( who.world() != nullptr && who.world()->active_map_context() != nullptr ) {
        ccb::domains::maps::invalidate_map_memory_cache( who.world()->current_map() );
    }
}

void use_guest_map_memory( Character &who, const cata_path &directory )
{
    player_session( who ).player_map_memory->set_private_store( directory );
}

void use_local_map_memory( Character &who )
{
    player_session( who ).player_map_memory->set_private_store( std::nullopt );
}

bool has_guest_map_memory( const Character &who )
{
    const PlayerSessionState *const ps = player_session_ptr( who );
    return ps != nullptr && ps->player_map_memory->has_private_store();
}

void prepare_map_memory_region( Character &who, const tripoint_abs_ms &p1,
                                const tripoint_abs_ms &p2 )
{
    player_session( who ).player_map_memory->prepare_region( p1, p2, who.world() );
}

const memorized_tile &get_memorized_tile( const Character &who, const tripoint_abs_ms &p )
{
    if( should_show_map_memory( who ) ) {
        if( const PlayerSessionState *const ps = player_session_ptr( who ) ) {
            return ps->player_map_memory->get_tile( p );
        }
    }
    return mm_submap::default_tile;
}

bool has_map_memory_in_region( const Character &who, const tripoint_abs_ms &p1,
                               const tripoint_abs_ms &p2 )
{
    const PlayerSessionState *const ps = player_session_ptr( who );
    return ps != nullptr && should_show_map_memory( who ) &&
           ps->player_map_memory->has_memory_in_region( p1, p2 );
}

void memorize_terrain( Character &who, const tripoint_abs_ms &p, const std::string_view id,
                       const int subtile, const int rotation )
{
    player_session( who ).player_map_memory->set_tile_terrain( p, id, subtile, rotation );
}

void memorize_decoration( Character &who, const tripoint_abs_ms &p, const std::string_view id,
                          const int subtile, const int rotation,
                          const std::vector<vehicle_part_sprite> &parts )
{
    player_session( who ).player_map_memory->set_tile_decoration( p, id, subtile, rotation, parts );
}

void memorize_symbol( Character &who, const tripoint_abs_ms &p, const char32_t symbol )
{
    player_session( who ).player_map_memory->set_tile_symbol( p, symbol );
}

void memorize_clear_decoration( Character &who, const tripoint_abs_ms &p,
                                const std::string_view prefix )
{
    player_session( who ).player_map_memory->clear_tile_decoration( p, prefix );
}

std::vector<point_of_interest> get_points_of_interest( const Character &who )
{
    const PlayerSessionState *const ps = player_session_ptr( who );
    return ps != nullptr ? ps->points_of_interest : std::vector<point_of_interest> {};
}

point_of_interest get_active_point_of_interest( const Character &who )
{
    const PlayerSessionState *const ps = player_session_ptr( who );
    return ps != nullptr ? ps->active_point_of_interest : point_of_interest{};
}

tripoint_abs_omt get_active_mission_target( const Character &who )
{
    if( who.identity().active_mission != nullptr ) {
        return who.identity().active_mission->get_target();
    }
    const PlayerSessionState *const ps = player_session_ptr( who );
    return ps != nullptr ? ps->active_point_of_interest.pos : tripoint_abs_omt::invalid;
}

void set_active_point_of_interest( Character &who,
                                   const point_of_interest &active_point_of_interest )
{
    PlayerSessionState &ps = player_session( who );
    for( const point_of_interest &iter : ps.points_of_interest ) {
        if( iter.pos == active_point_of_interest.pos &&
            iter.text == active_point_of_interest.text ) {
            ps.active_point_of_interest = active_point_of_interest;
            who.identity().active_mission = nullptr;
            return;
        }
    }
    debugmsg( "active point of interest %s is not in the points_of_interest list",
              active_point_of_interest.text.c_str() );
}

void add_point_of_interest( Character &who, const point_of_interest &new_point_of_interest )
{
    PlayerSessionState &ps = player_session( who );
    for( point_of_interest &existing : ps.points_of_interest ) {
        if( new_point_of_interest.pos == existing.pos ) {
            existing.text = new_point_of_interest.text;
            who.identity().active_mission = nullptr;
            ps.active_point_of_interest = new_point_of_interest;
            return;
        }
    }
    ps.points_of_interest.push_back( new_point_of_interest );
    who.identity().active_mission = nullptr;
    ps.active_point_of_interest = new_point_of_interest;
}

void delete_point_of_interest( Character &who, const tripoint_abs_omt pos )
{
    PlayerSessionState &ps = player_session( who );
    for( auto iter = ps.points_of_interest.begin(); iter != ps.points_of_interest.end(); ++iter ) {
        if( iter->pos == pos ) {
            ps.points_of_interest.erase( iter );
            if( ps.active_point_of_interest.pos == pos ) {
                ps.active_point_of_interest.pos = tripoint_abs_omt::invalid;
                if( !who.identity().active_missions.empty() ) {
                    who.identity().active_mission = who.identity().active_missions.front();
                }
            }
            return;
        }
    }
    debugmsg( "removed point of interest at %s was not in the points_of_interest list",
              pos.to_string().c_str() );
}

void add_snippet( Character &who, snippet_id snippet )
{
    if( has_seen_snippet( who, snippet ) ) {
        return;
    }
    player_session( who ).snippets_read.emplace( snippet );
}

bool has_seen_snippet( const Character &who, const snippet_id &snippet )
{
    const PlayerSessionState *const ps = player_session_ptr( who );
    return ps != nullptr && ps->snippets_read.count( snippet ) > 0;
}

const std::set<snippet_id> &get_snippets( const Character &who )
{
    return player_session( who ).snippets_read;
}

void refresh_grab_memory( Character &who, const bool erase )
{
    const auto update_memory =
    [&who]( const object_type gtype, const tripoint_rel_ms & gpoint, const bool erase_flag ) {
        const ccb::sim::WorldRuntime *const wr = who.world();
        if( gtype == object_type::NONE || wr == nullptr || wr->active_map_context() == nullptr ) {
            return;
        }
        map &m = wr->current_map();
        if( gtype == object_type::VEHICLE ) {
            if( const optional_vpart_position ovp = ccb::domains::maps::veh_at( m,
                                                    who.pos_bub( m ) + gpoint ) ) {
                for( const tripoint_abs_ms &target : ovp->vehicle().get_points() ) {
                    if( erase_flag ) {
                        memorize_clear_decoration( who, target, /* prefix = */ "vp_" );
                    }
                    ccb::domains::maps::memory_cache_dec_set_dirty( m, ccb::domains::maps::get_bub( m, target ), true );
                }
            }
        } else if( gtype != object_type::NONE ) {
            if( erase_flag ) {
                memorize_clear_decoration( who, ccb::domains::maps::get_abs( m, who.pos_bub( m ) + gpoint ) );
            }
            ccb::domains::maps::memory_cache_dec_set_dirty( m, who.pos_bub( m ) + gpoint, true );
        }
    };
    update_memory( who.get_grab_type(), who.body_state().grab_point, erase );
}

uint64_t aim_generation( const Character &who )
{
    const PlayerSessionState *const ps = player_session_ptr( who );
    return ps != nullptr ? ps->aim_cache_generation : 0;
}

void rebuild_aim_cache( const Character &who )
{
    const PlayerSessionState *const ps = player_session_ptr( who );
    if( ps == nullptr ) {
        return;
    }
    const ccb::sim::WorldRuntime *const wr = who.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();

    ps->aim_cache_dirty = false;
    const double pi = 2 * acos( 0.0 );
    const tripoint_bub_ms local_last_target = ccb::domains::maps::get_bub( here,
            who.mind().last_target_pos.value() );
    const tripoint_bub_ms pos = who.pos_bub( here );
    float base_angle = atan2f( local_last_target.y() - pos.y(),
                               local_last_target.x() - pos.x() );
    if( base_angle < 0 ) {
        base_angle += 2 * pi;
    }

    const item *weapon = who.get_wielded_item() ? &*who.get_wielded_item() : &null_item_reference();
    const float range = 3.0f - 2.8f * calc_steadiness( who, *weapon, local_last_target,
                        who.body_state().recoil );
    float upper_bound = base_angle + range;
    float lower_bound = base_angle - range;
    if( upper_bound > 2 * pi ) {
        upper_bound -= 2 * pi;
    }
    if( lower_bound < 0 ) {
        lower_bound += 2 * pi;
    }

    for( int smx = 0; smx < MAPSIZE_X; ++smx ) {
        for( int smy = 0; smy < MAPSIZE_Y; ++smy ) {
            float current_angle = atan2f( smy - pos.y(), smx - pos.x() );
            if( current_angle < 0 ) {
                current_angle += 2 * pi;
            }
            if( rl_dist( tripoint_bub_ms( smx, smy, pos.z() ), pos ) < 15 ) {
                ps->aim_cache[smx][smy] = false;
            } else if( lower_bound > upper_bound ) {
                ps->aim_cache[smx][smy] = !( current_angle >= lower_bound ||
                                             current_angle <= upper_bound );
            } else {
                ps->aim_cache[smx][smy] = !( current_angle >= lower_bound &&
                                             current_angle <= upper_bound );
            }
        }
    }
}

} // namespace ccb::domains::character

bool Character::is_map_memory_valid() const
{
    const auto *const ps = mind_.player_session_ptr();
    return ps != nullptr && ps->player_map_memory->is_valid();
}

bool Character::has_memory_at( const tripoint_abs_ms &p ) const
{
    if( mind_.player_session == nullptr ) {
        return false;
    }
    const memorized_tile &mt = ccb::domains::character::get_memorized_tile( *this, p );
    return !mt.get_ter_id().empty() || !mt.get_dec_id().empty();
}

bool Character::is_tile_memorized( const tripoint_abs_ms &p ) const
{
    if( mind_.player_session == nullptr ) {
        return false;
    }
    return ccb::domains::character::get_memorized_tile( *this, p ) != mm_submap::default_tile;
}

void Character::record_seen_snippet( const snippet_id &snippet )
{
    if( mind_.player_session != nullptr ) {
        ccb::domains::character::add_snippet( *this, snippet );
    }
}

bool Character::cant_see( const tripoint_bub_ms &p ) const
{
    const auto *const ps = mind_.player_session_ptr();
    if( ps == nullptr || !mind_.last_target_pos.has_value() ) {
        return false;
    }
    if( ps->aim_cache_dirty ) {
        ccb::domains::character::rebuild_aim_cache( *this );
    }
    return ps->aim_cache[p.x()][p.y()];
}

void Character::mark_aim_cache_dirty()
{
    if( auto *const ps = mind_.player_session_ptr() ) {
        ps->aim_cache_dirty = true;
        ps->aim_cache_generation = next_cache_generation();
    }
}
