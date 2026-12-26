#include "domains/savegame/async_save_writer.h"
#include "domains/systems/overmapbuffer.h"

#include "domains/systems/cata_path.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/creatures/monster_uid.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <string>
#include <tuple>

#include "domains/camp/basecamp.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/worldgen/city.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/systems/debug.h"
#include "domains/systems/filesystem.h"
#include "domains/creatures/horde_entity.h"
#include "domains/map/line.h"
#include "domains/systems/mapgendata.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/systems/mod_manager.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npc_lifetime.h"
#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_speculative_prefetch.h"
#include "domains/systems/path_info.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/game/world_ops.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/game/worldfactory.h"

enum class ot_match_type : int;
#include "domains/systems/overmapbuffer_internal.h"
#include "domains/npc/npc.h"

using ccb::internal::overmapbuffer_split::omt_to_sm_copy;

overmapbuffer::overmapbuffer()
    : last_requested_overmap( nullptr )
    , speculative_state_( ccb::internal::overmap_speculative::create_speculative_state() )
{
}

overmapbuffer::~overmapbuffer()
{
    drain_speculative_overmaps();
}

const city_reference city_reference::invalid{ nullptr, tripoint_abs_sm(), -1 };

namespace
{
double overmap_get_slow_threshold_ms()
{
    static const double threshold = []() {
        const char *const raw = std::getenv( "CCB_SLOW_TURN_MS" );
        char *end = nullptr;
        const double val = ( raw != nullptr && raw[0] != '\0' ) ? std::strtod( raw, &end ) : 0.0;
        return ( end != raw && val > 0.0 ) ? val : 0.0;
    }
    ();
    return threshold;
}
} // namespace

int city_reference::get_distance_from_bounds() const
{
    cata_assert( city != nullptr );
    return distance - omt_to_sm_copy( city->size );
}

int camp_reference::get_distance_from_bounds() const
{
    cata_assert( camp != nullptr );
    return distance - omt_to_sm_copy( 4 );
}

std::string overmapbuffer::terrain_filename( const point_abs_om &p )
{
    return string_format( "o.%d.%d", p.x(), p.y() );
}

cata_path overmapbuffer::player_filename( const ccb::sim::WorldRuntime *world,
        const point_abs_om &p )
{
    return PATH_INFO::current_dimension_player_save_path( world ) +
           string_format( ".seen.%d.%d", p.x(), p.y() );
}

overmap &overmapbuffer::get( const point_abs_om &p )
{
    // Fast path: cache hit (no lock needed — pointer value is stable once set,
    // and overmap objects are never deleted until clear())
    if( last_requested_overmap != nullptr && last_requested_overmap->pos() == p ) {
        return *last_requested_overmap;
    }

    // Try shared (read) lock first
    {
        ccb::sim::OpaqueSharedLock lk( overmaps_mutex_ );
        const auto it = overmaps.find( p );
        if( it != overmaps.end() ) {
            return *( last_requested_overmap = it->second.get() );
        }
    }

    const double slow_ms = overmap_get_slow_threshold_ms();
    const std::chrono::steady_clock::time_point t0 =
        slow_ms > 0.0 ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};

    std::unique_ptr<overmap> spec_om;
    overmap_speculative_ctx spec_ctx;
    const bool took_spec = ccb::internal::overmap_speculative::try_take_speculative_overmap_impl(
                               *this, speculative_state_, p, spec_om, spec_ctx );

    // Cache miss: upgrade to exclusive (write) lock
    overmap *new_om_ptr = nullptr;
    bool from_speculative = false;
    {
        ccb::sim::OpaqueUniqueLock lk( overmaps_mutex_ );
        // Double-check: another thread may have inserted while upgrading
        const auto it = overmaps.find( p );
        if( it != overmaps.end() ) {
            return *( last_requested_overmap = it->second.get() );
        }

        if( took_spec && spec_om && spec_ctx.worldgen_state_gen == worldgen_state_gen_ ) {
            std::unique_ptr<overmap> &slot = overmaps[ p ];
            slot = std::move( spec_om );
            new_om_ptr = slot.get();
            global_state.overmap_count++;
            worldgen_state_gen_++;
            last_requested_overmap = new_om_ptr;
            from_speculative = true;
        } else {
            overmap &new_om = *( overmaps[ p ] = std::make_unique<overmap>( *this, p ) );
            new_om.bind_world( world() );
            global_state.overmap_count++;
            worldgen_state_gen_++;
            new_om_ptr = &new_om;
            last_requested_overmap = &new_om;
        }
    }

    if( from_speculative ) {
        ccb::internal::overmap_speculative::apply_speculative_commit_state( *this, spec_ctx );
    } else {
        new_om_ptr->populate();
    }
    fix_mongroups( *new_om_ptr );
    fix_npcs( *new_om_ptr );
    if( slow_ms > 0.0 ) {
        const double ms = std::chrono::duration<double, std::milli>(
                              std::chrono::steady_clock::now() - t0 ).count();
        if( ms >= slow_ms ) {
            DebugLog( D_WARNING, D_MAIN )
                    << "slow overmap_get: om=" << p.to_string() << " ms=" << ms;
        }
    }
    return *new_om_ptr;
}

void overmapbuffer::create_custom_overmap( const point_abs_om &p, overmap_special_batch &specials )
{
    if( last_requested_overmap != nullptr ) {
        auto om_iter = overmaps.find( p );
        if( om_iter != overmaps.end() && om_iter->second.get() == last_requested_overmap ) {
            last_requested_overmap = nullptr;
        }
    }
    overmap &new_om = *( overmaps[ p ] = std::make_unique<overmap>( *this, p ) );
    new_om.bind_world( world() );
    global_state.overmap_count++;
    worldgen_state_gen_++;
    new_om.populate( specials );
}

void overmapbuffer::fix_mongroups( overmap &new_overmap )
{
    for( auto it = new_overmap.zg.begin(); it != new_overmap.zg.end(); ) {
        mongroup &mg = it->second;
        // spawn related code simply sets population to 0 when they have been
        // transformed into spawn points on a submap, the group can then be removed
        if( mg.empty() ) {
            new_overmap.zg.erase( it++ );
            new_overmap.mark_mongroups_dirty();
            continue;
        }
        // Inside the bounds of the overmap?
        point_abs_om omp;
        point_om_sm sm_rem;
        std::tie( omp, sm_rem ) = project_remain<coords::om>( mg.abs_pos.xy() );
        if( omp == new_overmap.pos() ) {
            ++it;
            continue;
        }
        if( !has( omp ) ) {
            // Don't generate new overmaps, as this can be called from the
            // overmap-generating code.
            ++it;
            continue;
        }
        overmap &om = get( omp );
        om.spawn_mon_group( mg, 1 );
        new_overmap.zg.erase( it++ );
        new_overmap.mark_mongroups_dirty();
    }
}

void overmapbuffer::fix_nemesis( overmap &new_overmap )
{
    for( std::multimap<tripoint_om_sm, mongroup>::iterator it = new_overmap.zg.begin();
         it != new_overmap.zg.end(); ) {
        mongroup &mg = it->second;

        //if it's not the nemesis, continue
        if( mg.behaviour != mongroup::horde_behaviour::nemesis ) {
            ++it;
            continue;
        }

        point_abs_om omp;
        point_om_sm sm_rem;
        std::tie( omp, sm_rem ) = project_remain<coords::om>( mg.abs_pos.xy() );
        //if the nemesis's abs coordinates put it in this overmap, it belongs here
        if( omp == new_overmap.pos() ) {
            ++it;
            continue;
        }

        //otherwise, place it in the overmap that corresponds to its abs_sm coords
        overmap &om = get( omp );
        om.spawn_mon_group( mg, 1 );
        new_overmap.zg.erase( it++ );
        new_overmap.mark_mongroups_dirty();
    }
}

void overmapbuffer::fix_npcs( overmap &new_overmap )
{
    // First step: move all npcs that are located outside of the given overmap
    // into a separate container. After that loop, new_overmap.npcs is no
    // accessed anymore!
    decltype( overmap::npcs ) to_relocate;
    for( auto it = new_overmap.npcs.begin(); it != new_overmap.npcs.end(); ) {
        npc &np = **it;
        const tripoint_abs_omt npc_omt_pos = np.pos_abs_omt();
        const point_abs_om npc_om_pos = project_to<coords::om>( npc_omt_pos.xy() );
        if( npc_om_pos == new_overmap.pos() ) {
            // NPC is still in the same overmap (common case), nothing to do
            ++it;
            continue;
        }
        to_relocate.push_back( *it );
        it = new_overmap.npcs.erase( it );
    }
    // Second step: put them back where they belong. This step involves loading
    // new overmaps (via `get`), which does in turn call this function for the
    // newly loaded overmaps. This in turn may move NPCs from the second overmap
    // back into the first overmap. This messes up the iteration of it. The
    // iteration is therefore done in a separate step above (which does *not*
    // involve loading new overmaps).
    for( auto &ptr : to_relocate ) {
        npc &np = *ptr;
        const tripoint_abs_omt npc_omt_pos = np.pos_abs_omt();
        const point_abs_om npc_om_pos = project_to<coords::om>( npc_omt_pos.xy() );
        const point_abs_om loc = new_overmap.pos();
        if( !has( npc_om_pos ) ) {
            // This can't really happen without save editing
            // Just move the NPC back into the bounds of new_overmap, as close
            // as possible to where they were supposed to be.
            debugmsg( "NPC %s is out of bounds at %s, on non-generated overmap %s",
                      np.get_name(), npc_omt_pos.to_string(), loc.to_string() );
            // bounding box for new_overmap in omt coords
            const half_open_rectangle<point_abs_omt> om_bounds( project_to<coords::omt>( loc ),
                    project_to<coords::omt>( loc + point( 1, 1 ) ) ); // NOLINT(cata-use-named-point-constants)
            const tripoint_abs_omt adjusted_omt_pos( clamp( npc_omt_pos.xy(), om_bounds ),  npc_omt_pos.z() );
            np.spawn_at_omt( adjusted_omt_pos );
            new_overmap.npcs.push_back( ptr );
            platform_register_npc( ptr );
            continue;
        }

        // Simplest case: just move the pointer
        get( npc_om_pos ).insert_npc( ptr );
    }
}

void overmapbuffer::reset()
{
    drain_speculative_overmaps();
    north_america::drain_overmap_prefetch( world() );
    ( void )ccb::domains::savegame::flush_async_saves( world() );
    platform_npc_index_.clear();
    platform_authoritative_missing_npcs_.clear();
    overmaps.clear();
    global_state.highway_intersections.clear();
    worldgen_state_gen_++;
    last_requested_overmap = nullptr;
}

void overmapbuffer::clear()
{
    drain_speculative_overmaps();
    north_america::drain_overmap_prefetch( world() );
    ( void )ccb::domains::savegame::flush_async_saves( world() );
    platform_npc_index_.clear();
    platform_authoritative_missing_npcs_.clear();
    overmaps.clear();
    known_non_existing.clear();
    global_state.clear();
    worldgen_state_gen_++;
    last_requested_overmap = nullptr;
}

void overmap_global_state::clear()
{
    placed_unique_specials.clear();
    unique_special_count.clear();
    unique_special_decks.clear();
    highway_intersections.clear();
    placed_regions.clear();
    tracked_pets.clear();
    overmap_count = 0;
    major_river_count = 0;
}

void overmapbuffer::update_tracked_pet( monster &pet, const Character &observer,
                                        bool claim_ownership )
{
    pet.ensure_uid();
    const int64_t uid = pet.uid().get_value();
    if( pet.friendly != -1 || pet.is_dead() || !pet.has_flag( mon_flag_PET_MOUNTABLE ) ||
        pet.get_value( "hide_overmap_marker" ).str() == "yes" ) {
        remove_tracked_pet( uid );
        return;
    }
    std::vector<overmap_tracked_pet> &pets = global_state.tracked_pets;
    const auto found = std::find_if( pets.begin(), pets.end(),
    [uid]( const overmap_tracked_pet & entry ) {
        return entry.uid == uid;
    } );
    if( found == pets.end() ) {
        pets.push_back( { uid, observer.getID(), pet.pos_abs_omt(), pet.get_name() } );
    } else {
        if( claim_ownership ) {
            found->owner = observer.getID();
        }
        found->position = pet.pos_abs_omt();
        found->name = pet.get_name();
    }
}

void overmapbuffer::remove_tracked_pet( int64_t uid )
{
    std::vector<overmap_tracked_pet> &pets = global_state.tracked_pets;
    pets.erase( std::remove_if( pets.begin(), pets.end(), [uid]( const overmap_tracked_pet & entry ) {
        return entry.uid == uid;
    } ), pets.end() );
}

bool overmapbuffer::has_tracked_pet( const tripoint_abs_omt &p ) const
{
    const ccb::sim::WorldRuntime *const rt = world();
    if( rt == nullptr || rt->primary_character() == nullptr ) {
        return false;
    }
    const character_id owner = rt->primary_character()->getID();
    return std::any_of( global_state.tracked_pets.begin(), global_state.tracked_pets.end(),
    [&p, owner]( const overmap_tracked_pet & entry ) {
        return entry.owner == owner && entry.position == p;
    } );
}

std::vector<overmap_tracked_pet> overmapbuffer::get_tracked_pets( const tripoint_abs_omt &p ) const
{
    std::vector<overmap_tracked_pet> result;
    const ccb::sim::WorldRuntime *const rt = world();
    if( rt == nullptr || rt->primary_character() == nullptr ) {
        return result;
    }
    const character_id owner = rt->primary_character()->getID();
    for( const overmap_tracked_pet &entry : global_state.tracked_pets ) {
        if( entry.owner == owner && entry.position == p ) {
            result.push_back( entry );
        }
    }
    return result;
}

const region_settings &overmapbuffer::get_settings( const tripoint_abs_omt &p )
{
    return *get_overmap_region( project_to<coords::om>( p ) );
}

void overmapbuffer::add_note( const tripoint_abs_omt &p, const std::string &message )
{
    overmap_with_local_coords om_loc = get_om_global( p );
    om_loc.om->add_note( om_loc.local, message );
}

void overmapbuffer::delete_note( const tripoint_abs_omt &p )
{
    if( has_note( p ) ) {
        overmap_with_local_coords om_loc = get_om_global( p );
        om_loc.om->delete_note( om_loc.local );
    }
}

void overmapbuffer::mark_note_dangerous( const tripoint_abs_omt &p, int radius, bool is_dangerous )
{
    if( has_note( p ) ) {
        overmap_with_local_coords om_loc = get_om_global( p );
        om_loc.om->mark_note_dangerous( om_loc.local, radius, is_dangerous );
    }
}

void overmapbuffer::add_extra( const tripoint_abs_omt &p, const map_extra_id &id )
{
    overmap_with_local_coords om_loc = get_om_global( p );
    om_loc.om->add_extra( om_loc.local, id );
}

void overmapbuffer::add_extra_note( const tripoint_abs_omt &p, const bool force_add )
{
    overmap_with_local_coords om_loc = get_om_global( p );
    om_loc.om->add_extra_note( om_loc.local, force_add );
}

void overmapbuffer::delete_extra( const tripoint_abs_omt &p )
{
    if( has_extra( p ) ) {
        overmap_with_local_coords om_loc = get_om_global( p );
        om_loc.om->delete_extra( om_loc.local );
    }
}

overmap *overmapbuffer::get_existing( const point_abs_om &p )
{
    if( last_requested_overmap && last_requested_overmap->pos() == p ) {
        return last_requested_overmap;
    }
    const auto it = overmaps.find( p );
    if( it != overmaps.end() ) {
        return last_requested_overmap = it->second.get();
    }
    if( known_non_existing.count( p ) > 0 ) {
        // This overmap does not exist on disk (this has already been
        // checked in a previous call of this function).
        return nullptr;
    }

    cata_path path;

    const std::string terfilename = overmapbuffer::terrain_filename( p );
    const std::filesystem::path terfilename_path = std::filesystem::u8path( terfilename );

    ccb::sim::WorldRuntime *const rt = world();
    const WORLD *const cur_world = rt != nullptr ? rt->current_world() : nullptr;
    if( cur_world != nullptr && cur_world->has_compression_enabled() ) {
        assure_dir_exist( PATH_INFO::current_dimension_save_path( rt ) / zzip_overmap_directory );
        path = PATH_INFO::current_dimension_save_path( rt ) / zzip_overmap_directory / terfilename_path
               +
               zzip_suffix;
    } else {
        assure_dir_exist( PATH_INFO::current_dimension_save_path( rt ) );
        path = PATH_INFO::current_dimension_save_path( rt ) / terfilename_path;
    }

    if( file_exist( path ) ) {
        // File exists, load it normally (the get function
        // indirectly call overmap::open to do so).
        return &get( p );
    }
    // File does not exist (or not readable which is essentially
    // the same for our usage). A second call of this function with
    // the same coordinates will not check the file system, and
    // return early.
    // If the overmap had been created in the mean time, the previous
    // loop would have found and returned it.
    known_non_existing.insert( p );
    return nullptr;
}

bool overmapbuffer::has( const point_abs_om &p )
{
    return get_existing( p ) != nullptr;
}

overmap_with_local_coords
overmapbuffer::get_om_global( const point_abs_omt &p )
{
    return get_om_global( tripoint_abs_omt( p, 0 ) );
}

overmap_with_local_coords
overmapbuffer::get_om_global( const tripoint_abs_omt &p )
{
    point_abs_om om_pos;
    point_om_omt local;
    std::tie( om_pos, local ) = project_remain<coords::om>( p.xy() );
    overmap *om = &get( om_pos );
    return { om, tripoint_om_omt( local, p.z() ) };
}

overmap_with_local_coords
overmapbuffer::get_existing_om_global( const point_abs_omt &p )
{
    return get_existing_om_global( tripoint_abs_omt( p, 0 ) );
}

overmap_with_local_coords
overmapbuffer::get_existing_om_global( const tripoint_abs_omt &p )
{
    point_abs_om om_pos;
    point_om_omt local;
    std::tie( om_pos, local ) = project_remain<coords::om>( p.xy() );
    overmap *om = get_existing( om_pos );
    if( om == nullptr ) {
        return overmap_with_local_coords{ nullptr, tripoint_om_omt() };
    }

    return overmap_with_local_coords{ om, tripoint_om_omt( local, p.z() ) };
}

bool overmapbuffer::is_omt_generated( const tripoint_abs_omt &loc )
{
    if( overmap_with_local_coords om_loc = get_existing_om_global( loc ) ) {
        return om_loc.om->is_omt_generated( om_loc.local );
    }

    // If the overmap doesn't exist, then for sure the local mapgen
    // hasn't happened.
    return false;
}

bool overmapbuffer::has_note( const tripoint_abs_omt &p )
{
    if( const overmap_with_local_coords om_loc = get_existing_om_global( p ) ) {
        return om_loc.om->has_note( om_loc.local );
    }
    return false;
}

bool overmapbuffer::is_marked_dangerous( const tripoint_abs_omt &p )
{
    if( const overmap_with_local_coords om_loc = get_existing_om_global( p ) ) {
        return om_loc.om->is_marked_dangerous( om_loc.local );
    }
    return false;
}

const std::string &overmapbuffer::note( const tripoint_abs_omt &p )
{
    if( const overmap_with_local_coords om_loc = get_existing_om_global( p ) ) {
        return om_loc.om->note( om_loc.local );
    }
    static const std::string empty_string;
    return empty_string;
}

int overmapbuffer::note_danger_radius( const tripoint_abs_omt &p )
{
    if( const overmap_with_local_coords om_loc = get_existing_om_global( p ) ) {
        return om_loc.om->note_danger_radius( om_loc.local );
    }
    return -1;
}

bool overmapbuffer::has_extra( const tripoint_abs_omt &p )
{
    if( const overmap_with_local_coords om_loc = get_existing_om_global( p ) ) {
        return om_loc.om->has_extra( om_loc.local );
    }
    return false;
}

const map_extra_id &overmapbuffer::extra( const tripoint_abs_omt &p )
{
    if( const overmap_with_local_coords om_loc = get_existing_om_global( p ) ) {
        return om_loc.om->extra( om_loc.local );
    }
    static const map_extra_id id;
    return id;
}

bool overmapbuffer::is_explored( const tripoint_abs_omt &p )
{
    if( const overmap_with_local_coords om_loc = get_existing_om_global( p ) ) {
        return om_loc.om->is_explored( om_loc.local );
    }
    return false;
}

void overmapbuffer::toggle_explored( const tripoint_abs_omt &p )
{
    const overmap_with_local_coords om_loc = get_om_global( p );
    om_loc.om->explored( om_loc.local ) = !om_loc.om->explored( om_loc.local );
}

bool overmapbuffer::distance_limit( const int distance, const tripoint_abs_omt &origin_pos,
                                    const tripoint_abs_omt &picked_pos )
{
    return rl_dist( origin_pos, picked_pos ) <= distance;
}

bool overmapbuffer::distance_limit_line( const int distance, const tripoint_abs_omt &origin_pos,
        const tripoint_abs_omt &picked_pos )
{
    return rl_dist( origin_pos, picked_pos ) == distance;
}

bool overmapbuffer::has_horde( const tripoint_abs_omt &p )
{
    for( mongroup * const &m : monsters_at( p ) ) {
        if( m->horde ) {
            return true;
        }
    }

    return false;
}

int overmapbuffer::get_horde_size( const tripoint_abs_omt &p, int filter )
{
    int horde_size = 0;
    std::vector<std::unordered_map<tripoint_abs_ms, horde_entity>*> hordes = hordes_at( p, filter );
    for( std::unordered_map<tripoint_abs_ms, horde_entity> *horde_group : hordes ) {
        horde_size += horde_group->size();
    }

    return horde_size;
}

bool overmapbuffer::has_camp( const tripoint_abs_omt &p )
{
    if( p.z() ) {
        return false;
    }

    const auto camp = find_camp( p.xy() );
    return !!camp;
}

bool overmapbuffer::has_vehicle( const tripoint_abs_omt &p )
{
    const overmap_with_local_coords om_loc = get_existing_om_global( p );
    if( !om_loc ) {
        return false;
    }

    for( const auto &v : om_loc.om->vehicles ) {
        if( v.second.p.xy() == om_loc.local.xy() ) {
            return true;
        }
    }

    return false;
}

std::vector<om_vehicle> overmapbuffer::get_vehicle( const tripoint_abs_omt &p )
{
    std::vector<om_vehicle> result;
    const overmap_with_local_coords om_loc = get_existing_om_global( p );
    if( !om_loc ) {
        return result;
    }
    for( const auto &ov : om_loc.om->vehicles ) {
        if( ov.second.p.xy() == om_loc.local.xy() ) {
            result.push_back( ov.second );
        }
    }
    return result;
}

std::string overmapbuffer::get_vehicle_ter_sym( const tripoint_abs_omt &omt )
{
    std::string ter_sym;
    std::vector<om_vehicle> vehicles = get_vehicle( omt );
    int distance = std::max( OVERMAP_DEPTH, OVERMAP_HEIGHT ) + 1;
    for( om_vehicle vehicle : vehicles ) {
        int temp_distance = std::abs( vehicle.p.z() - omt.z() );
        if( temp_distance < distance ) {
            distance = temp_distance;
            if( vehicle.p.z() == omt.z() ) {
                return "c"; // Break to always show vehicles on current level first
            } else if( vehicle.p.z() > omt.z() ) {
                ter_sym = "^";
            } else {
                ter_sym = "v";
            }
        }
    }

    return ter_sym;
}

std::string overmapbuffer::get_vehicle_tile_id( const tripoint_abs_omt &omt )
{
    std::string tile_id;
    std::vector<om_vehicle> vehicles = get_vehicle( omt );
    int distance = std::max( OVERMAP_DEPTH, OVERMAP_HEIGHT ) + 1;
    for( om_vehicle vehicle : vehicles ) {
        int temp_distance = std::abs( vehicle.p.z() - omt.z() );
        if( temp_distance < distance ) {
            distance = temp_distance;
            if( vehicle.p.z() == omt.z() ) {
                return "overmap_remembered_vehicle"; // Break to always show vehicles on current level first
            } else if( vehicle.p.z() > omt.z() ) {
                tile_id = "overmap_remembered_vehicle_above";
            } else {
                tile_id = "overmap_remembered_vehicle_below";
            }
        }
    }

    return tile_id;
}

bool overmapbuffer::passable( const tripoint_abs_ms &p )
{
    point_abs_om loc;
    tripoint_om_ms offset;
    std::tie( loc, offset ) = project_remain<coords::om>( p );
    overmap *om = get_existing( loc );
    if( om == nullptr ) {
        return false;
    }
    return om->passable( offset );
}

std::shared_ptr<const map_data_summary> overmapbuffer::get_omt_summary( const tripoint_abs_omt &p )
{
    point_abs_om loc;
    tripoint_om_omt offset;
    std::tie( loc, offset ) = project_remain<coords::om>( p );
    overmap *om = get_existing( loc );
    if( om == nullptr ) {
        return {};
    }
    return om->get_omt_summary( offset );
}

void overmapbuffer::set_passable( const tripoint_abs_ms &p, bool new_passable )
{
    point_abs_om loc;
    tripoint_om_ms offset;
    std::tie( loc, offset ) = project_remain<coords::om>( p );
    overmap *om = get_existing( loc );
    if( om == nullptr ) {
        return;
    }
    om->set_passable( offset, new_passable );
}

void overmapbuffer::set_passable( const tripoint_abs_omt &p,
                                  const std::bitset<24 * 24> &new_passable )
{
    const tripoint_abs_om loc = project_to<coords::om>( p );
    overmap *om = get_existing( loc.xy() );
    if( om == nullptr ) {
        return;
    }
    om->set_passable( p, new_passable );
}

void overmapbuffer::signal_hordes( const tripoint_abs_sm &center, const int sig_power )
{
    for( overmap *&om : get_overmaps_near( center, sig_power ) ) {
        om->signal_hordes( project_to<coords::ms>( center ), sig_power );
    }
}
