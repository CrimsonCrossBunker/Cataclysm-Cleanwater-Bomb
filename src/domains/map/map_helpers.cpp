#include "map_internal.h"
#include <chrono>
#include <cstdlib>
#include "domains/character/player_session_state.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/profiling.h"
#include "domains/game/init.h"
#include "domains/systems/options.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_part_sprite.h"
#include "domains/systems/rng.h"
#include "domains/character/character.h"
#include "domains/items/explored_item_memory.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_sleep.h"
#include "domains/map/clzones.h"

static const trap_str_id tr_unfinished_construction( "tr_unfinished_construction" );

namespace ccb::internal::map_split
{

void add_vehicle_to_list( level_cache &ch, vehicle *veh )
{
    ch.vehicle_list.insert( veh );
    if( veh != nullptr ) {
        ccb::domains::vehicles::sleep::sync_level_cache_vehicle_lists( ch, *veh );
    }
    if( !veh->loot_zones.empty() ) {
        ch.zone_vehicles.insert( veh );
        if( veh->world() != nullptr && veh->world()->zones() != nullptr ) {
            veh->world()->zones()->mark_vzones_dirty();
        }
    }
}

void update_tile_index( std::vector<tripoint_bub_ms> &locations,
                        const tripoint_bub_ms &p, bool present )
{
    if( !present ) {
        locations.erase( std::remove( locations.begin(), locations.end(), p ), locations.end() );
    } else if( std::find( locations.begin(), locations.end(), p ) == locations.end() ) {
        locations.push_back( p );
    }
}

bool is_replica_window( const map &terrain )
{
    const ccb::sim::WorldRuntime *const rt = terrain.world();
    return rt != nullptr && rt->mp_hooks() != nullptr &&
           rt->mp_hooks()->is_client_mode( *rt ) &&
           terrain.is_reality_bubble();
}

// Sim-side replicas of the per-tile memorise side effects that used to live in
// cata_tiles::draw_* under memorize_only=true.  Each writes player map memory
// for one category; orientation comes from the map:: helpers extracted in
// Stage 1.  The render-only override paths are intentionally omitted: the
// memorise pass always ran after all tile overrides were voided, so the
// override branches were dead there.

void memorize_terrain_at( map &here, Character &you, const tripoint_bub_ms &p,
                          const std::array<bool, 5> &invisible )
{
    const ter_id &t = here.ter( p );
    if( !t || invisible[0] ) {
        return;
    }
    const std::bitset<NUM_TERCONN> &connect_group = t.obj().connect_to_groups;
    const bool ter_dirty = ccb::domains::maps::memory_cache_ter_is_dirty( here, p );
    const bool opaque_connector =
        connect_group.any() &&
        here.access_cache( p.z() ).transparency_cache[p.x()][p.y()] <= LIGHT_TRANSPARENCY_SOLID;
    // Connecting opaque tiles (e.g., walls) can change orientation as hidden neighbors enter sight;
    // transparent connecting tiles and non-connecting tiles only need updates when dirtied.
    if( !ter_dirty && !opaque_connector ) {
        return;
    }
    const std::string &tname = t.id().str();
    int subtile = 0;
    int rotation = 0;
    const std::bitset<NUM_TERCONN> &rotate_group = t.obj().rotate_to_groups;
    if( connect_group.any() ) {
        ccb::domains::maps::get_connect_values( here, p, subtile, rotation, connect_group, rotate_group, {} );
    } else {
        ccb::domains::maps::get_terrain_orientation( here, p, rotation, subtile, {}, invisible,
                rotate_group );
    }
    ccb::domains::character::memorize_terrain( you, here.get_abs( p ), tname, subtile, rotation );
}

void memorize_furniture_at( map &here, Character &you, const tripoint_bub_ms &p,
                            const std::array<bool, 5> &invisible )
{
    const furn_id &f = here.furn( p );
    if( !f || invisible[0] ) {
        return;
    }
    const std::array<int, 4> neighborhood = {
        static_cast<int>( here.furn( p + point::south ) ),
        static_cast<int>( here.furn( p + point::east ) ),
        static_cast<int>( here.furn( p + point::west ) ),
        static_cast<int>( here.furn( p + point::north ) )
    };
    int subtile = 0;
    int rotation = 0;
    const std::bitset<NUM_TERCONN> &connect_group = f.obj().connect_to_groups;
    const std::bitset<NUM_TERCONN> &rotate_group = f.obj().rotate_to_groups;
    if( connect_group.any() ) {
        ccb::domains::maps::get_furn_connect_values( here, p, subtile, rotation, connect_group,
                rotate_group, {} );
    } else {
        ccb::domains::maps::get_tile_values_with_ter( here, p, f.to_i(), neighborhood, subtile, rotation,
                rotate_group );
    }
    const std::string &fname = f.id().str();
    if( !( you.get_grab_type() == object_type::FURNITURE &&
           p == you.pos_bub() + you.body_state().grab_point )
        && ccb::domains::maps::memory_cache_dec_is_dirty( here,  p ) ) {
        ccb::domains::character::memorize_decoration( you, here.get_abs( p ), fname, subtile, rotation );
    }
}

void memorize_trap_at( map &here, Character &you, const tripoint_bub_ms &p,
                       const std::array<bool, 5> &invisible )
{
    const trap &tr = here.tr_at( p );
    if( tr.is_null() || invisible[0] || !tr.can_see( p, you ) ) {
        return;
    }
    const std::array<int, 4> neighborhood = {
        static_cast<int>( here.tr_at( p + point::south ).loadid ),
        static_cast<int>( here.tr_at( p + point::east ).loadid ),
        static_cast<int>( here.tr_at( p + point::west ).loadid ),
        static_cast<int>( here.tr_at( p + point::north ).loadid )
    };
    int subtile = 0;
    int rotation = 0;
    ccb::domains::maps::get_tile_values( tr.loadid.to_i(), neighborhood, subtile, rotation, 0 );
    if( ccb::domains::maps::memory_cache_dec_is_dirty( here,  p ) ) {
        ccb::domains::character::memorize_decoration(
            you, here.get_abs( p ), tr.loadid.id().str(), subtile, rotation );
    }
}

void memorize_part_con_at( map &here, Character &you, const tripoint_bub_ms &p,
                           const std::array<bool, 5> &invisible )
{
    if( ccb::domains::maps::partial_con_at( here,  p ) != nullptr && !invisible[0] ) {
        if( ccb::domains::maps::memory_cache_dec_is_dirty( here,  p ) ) {
            ccb::domains::character::memorize_decoration(
                you, here.get_abs( p ), tr_unfinished_construction.str(), 0, 0 );
        }
    }
}

void memorize_vpart_at( map &here, Character &you, const tripoint_bub_ms &p,
                        const std::array<bool, 5> &invisible )
{
    const optional_vpart_position ovp = here.veh_at( p );
    if( !ovp || invisible[0] ) {
        return;
    }
    const vehicle &veh = ovp->vehicle();
    const tripoint_rel_ms mpos = ovp->mount_pos3();
    const vpart_display vd = veh.is_subtile()
                             ? veh.get_display_of_world_tile( veh.part( ovp->part_index() ).precalc[0] )
                             : ccb::domains::vehicles::interaction::get_display_of_tile( veh, mpos );
    if( vd.id.is_null() ) {
        return;
    }
    const int subtile = vd.is_open ? open_ : vd.is_broken ? broken : 0;
    const int rotation = angle_to_dir4( veh.face.dir() - 270_degrees );
    if( !veh.forward_velocity() && !veh.player_in_control( here, you )
        && !( you.get_grab_type() == object_type::VEHICLE
              && veh.get_points().count( ( you.pos_abs() + you.body_state().grab_point ) ) )
        && ccb::domains::maps::memory_cache_dec_is_dirty( here,  p ) ) {
        const std::vector<vehicle_part_sprite> parts = veh.is_subtile() ?
                veh.get_subtile_sprites( veh.part( ovp->part_index() ).precalc[0], !veh.is_passenger( you ) ) :
                std::vector<vehicle_part_sprite> {};
        ccb::domains::character::memorize_decoration(
            you, here.get_abs( p ), vd.get_tileset_id(), subtile, rotation, parts );
    }
}

namespace
{

void memorize_ascii_symbol_at( map &here, Character &you, const tripoint_bub_ms &p,
                               const const_maptile &curr_maptile )
{
    static constexpr std::array<int, 5> wild_syms = { '*', '0', '8', '&', '+' };
    const ter_t &curr_ter = curr_maptile.get_ter_t();
    const furn_id actual_furn = curr_maptile.get_furn();
    const std::optional<furn_id> vehicle_ladder_furn =
        !actual_furn ? ccb::domains::maps::vehicle_ladder_furniture_at( here, p ) : std::nullopt;
    const furn_t *curr_furn = vehicle_ladder_furn
                              ? &vehicle_ladder_furn->obj()
                              : &curr_maptile.get_furn_t();
    const trap &curr_trap = curr_maptile.get_trap().obj();
    const field &curr_field = curr_maptile.get_field();

    const time_point now = calendar::now( here.world() );
    int sym = curr_ter.has_flag( ter_furn_flag::TFLAG_AUTO_WALL_SYMBOL )
              ? ccb::domains::maps::determine_wall_corner( here, p )
              : curr_ter.symbol( now, here.world() );
    int memory_sym = sym;

    if( curr_furn->id ) {
        sym = curr_furn->symbol( now, here.world() );
        if( !vehicle_ladder_furn &&
            !( you.get_grab_type() == object_type::FURNITURE &&
               p == you.pos_bub() + you.body_state().grab_point ) ) {
            memory_sym = sym;
        }
    }
    if( curr_trap.can_see( p, you ) ) {
        if( curr_trap.sym == '%' ) {
            memory_sym = sym = wild_syms[ccb::sim::random::range( you.world(),  1, 5 ) - 1];
        } else {
            memory_sym = sym = curr_trap.sym;
        }
    }
    if( ccb::domains::maps::partial_con_at( here, p ) != nullptr ) {
        memory_sym = sym = tr_unfinished_construction->sym;
    }
    if( curr_field.field_count() > 0 ) {
        const field_type_id &fid = curr_field.displayed_field_type();
        const field_entry *fe = curr_field.find_field( fid );
        const std::string field_symbol = fid->get_symbol();
        if( field_symbol == "&" || fe == nullptr ) {
            // invisible field
        } else if( field_symbol == "*" ) {
            memory_sym = sym = wild_syms[ccb::sim::random::range( you.world(),  1, 5 ) - 1];
        } else if( ( field_symbol != "%" && fid.obj().priority > 1 ) ||
                   ( field_symbol != "%" && sym == '.' ) ) {
            memory_sym = sym = static_cast<uint8_t>( field_symbol[0] );
        }
    }

    int veh_part = 0;
    const vehicle *veh = ccb::domains::maps::veh_at_internal( here, p, veh_part );
    if( veh != nullptr ) {
        const vpart_display vd = ccb::domains::vehicles::interaction::get_display_of_tile(
                                     *veh, veh->part( veh_part ).mount_pos3() );
        sym = vd.symbol_curses;
        if( !veh->forward_velocity() && !veh->player_in_control( here, you ) &&
            !( you.get_grab_type() == object_type::VEHICLE &&
               veh->get_points().count( you.pos_abs() + you.body_state().grab_point ) ) ) {
            memory_sym = sym;
        }
    }

    if( ccb::domains::maps::memory_cache_ter_is_dirty( here, p ) ) {
        ccb::domains::character::memorize_symbol( you, here.get_abs( p ), memory_sym );
        ccb::domains::maps::memory_cache_ter_set_dirty( here, p, false );
    }
}

bool any_cache_visibility( const cata::mdarray<float, point_bub_ms> &values )
{
    for( int x = 0; x < MAPSIZE_X; ++x ) {
        for( int y = 0; y < MAPSIZE_Y; ++y ) {
            if( values[x][y] > 0.0f ) {
                return true;
            }
        }
    }
    return false;
}

bool needs_legacy_subtile_vpart_refresh( const map &here, const Character &you,
        const tripoint_bub_ms &p )
{
    const optional_vpart_position part = here.veh_at( p );
    if( !part || !part->vehicle().is_subtile() ) {
        return false;
    }
    const memorized_tile &memory =
        ccb::domains::character::get_memorized_tile( you, here.get_abs( p ) );
    return memory.get_vehicle_parts().empty() &&
           string_starts_with( memory.get_dec_id(), "vp_" );
}

double slow_turn_threshold_ms()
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

void commit_visible_tile_memory( map &here, Character &you, const tripoint_bub_ms &p,
                                 const std::array<bool, 5> &invisible, bool draw_tiles,
                                 bool dec_dirty, bool show_ascii_memory )
{
    if( !draw_tiles &&
        ( dec_dirty ||
          ( show_ascii_memory &&
            ccb::domains::character::get_memorized_tile(
                you, here.get_abs( p ) ).symbol == 0 ) ) ) {
        ccb::domains::maps::memory_cache_ter_set_dirty( here, p, true );
    }
    memorize_terrain_at( here, you, p, invisible );
    if( dec_dirty ) {
        ccb::domains::character::memorize_clear_decoration( you, here.get_abs( p ), "" );
        memorize_furniture_at( here, you, p, invisible );
        memorize_trap_at( here, you, p, invisible );
        memorize_part_con_at( here, you, p, invisible );
        memorize_vpart_at( here, you, p, invisible );
        ccb::domains::maps::memory_cache_dec_set_dirty( here, p, false );
    }
    if( draw_tiles ) {
        ccb::domains::maps::memory_cache_ter_set_dirty( here, p, false );
    } else if( ccb::domains::maps::memory_cache_ter_is_dirty( here, p ) ) {
        const const_maptile tile = ccb::domains::maps::maptile_at_internal( here, p );
        memorize_ascii_symbol_at( here, you, p, tile );
    }
}

bool memorize_level_memory( map &here, Character &you, const visibility_variables &cache,
                            const int z, const int mem_z,
                            const point &min_visible, const point &max_visible,
                            const bool observe_items )
{
    level_cache &ch = here.access_cache( mem_z );
    // A level with no direct or camera sight coverage cannot contain a new
    // visible memory. Clairvoyance remains a per-tile decision below.
    if( mem_z != z &&
        ( ( mem_z < z && cache.u_clairvoyance <= 0 && ch.visibility_cache_all_blank ) ||
          ( cache.u_clairvoyance <= 0 && !cache.clairvoyance_field &&
            ( ( ch.seen_cache_empty && ch.camera_cache_empty ) ||
              ( !any_cache_visibility( ch.seen_cache ) && !any_cache_visibility( ch.camera_cache ) ) ) ) ) ) {
        return false;
    }

    const bool draw_tiles = is_draw_tiles_mode();
    const bool has_vehicles = !ch.vehicle_list.empty();
    const bool show_ascii_memory = !draw_tiles &&
                                   ccb::domains::character::should_show_map_memory( you );
    bool any_memorized = false;

    const auto lighting_at = [&]( const tripoint_bub_ms & p ) -> lit_level {
        if( mem_z <= z )
        {
            return ch.visibility_cache[p.x()][p.y()];
        }
        // Upper levels have no freshly rebuilt visibility_cache. Match the
        // 3D renderer: cheap sight rejection, then apparent light on demand.
        if( ch.seen_cache[p.x()][p.y()] <= 0.0f &&
            ch.camera_cache[p.x()][p.y()] <= 0.0f &&
            cache.u_clairvoyance <= 0 && !cache.clairvoyance_field )
        {
            return lit_level::BLANK;
        }
        return ccb::domains::maps::apparent_light_at( here, p, cache );
    };
    const auto neighbour_invisible = [&]( const tripoint_bub_ms & np ) -> bool {
        return np.y() < min_visible.y || np.y() > max_visible.y ||
        np.x() < min_visible.x || np.x() > max_visible.x ||
        ccb::domains::maps::get_visibility( here, lighting_at( np ), cache ) !=
        visibility_type::CLEAR;
    };
    const auto memorize_visible_tile = [&]( const tripoint_bub_ms & p ) {
        const lit_level lighting = lighting_at( p );
        if( ccb::domains::maps::get_visibility( here, lighting, cache ) != visibility_type::CLEAR ) {
            return;
        }
        const size_t cache_idx = static_cast<size_t>( p.x() + p.y() * MAPSIZE_Y );
        if( observe_items && !ch.map_memory_cache_itm.test( cache_idx ) ) {
            ccb::domains::items::observe_explored_items_unchecked( you, here, p );
            ch.map_memory_cache_itm.set( cache_idx );
        }
        const bool ter_dirty = !ch.map_memory_cache_ter.test( cache_idx );
        bool dec_dirty = !ch.map_memory_cache_dec.test( cache_idx );
        if( has_vehicles && !dec_dirty && ch.get_veh_in_active_range() &&
            ch.get_veh_exists_at( p ) && needs_legacy_subtile_vpart_refresh( here, you, p ) ) {
            ccb::domains::maps::memory_cache_dec_set_dirty( here, p, true );
            dec_dirty = true;
        }
        if( draw_tiles && !ter_dirty && !dec_dirty ) {
            if( ch.transparency_cache[p.x()][p.y()] > LIGHT_TRANSPARENCY_SOLID ) {
                return;
            }
            const ter_id &t = here.ter( p );
            if( !t || t.obj().connect_to_groups.none() ) {
                return;
            }
        }
        any_memorized = true;
        std::array<bool, 5> invisible;
        invisible[0] = false;
        for( int i = 0; i < 4; i++ ) {
            invisible[1 + i] = neighbour_invisible( p + neighborhood[i] );
        }
        commit_visible_tile_memory( here, you, p, invisible, draw_tiles, dec_dirty,
                                    show_ascii_memory );
    };

    for( int mem_y = min_visible.y; mem_y <= max_visible.y; mem_y++ ) {
        for( int mem_x = min_visible.x; mem_x <= max_visible.x; mem_x++ ) {
            memorize_visible_tile( tripoint_bub_ms( mem_x, mem_y, mem_z ) );
        }
    }
    return any_memorized;
}

void prepare_explored_item_observation(
    map &here, const Character &you,
    const ccb::domains::maps::MapCacheState::MemoryUpdateKey &prev_key,
    const int observer_id, const tripoint_abs_ms &abs_pos,
    const bool observe_items, const bool cross_level_memory )
{
    if( prev_key.valid && prev_key.observer_id != observer_id ) {
        ccb::domains::maps::invalidate_map_memory_cache( here );
        return;
    }
    if( !observe_items ||
        ( prev_key.valid && prev_key.abs_pos == abs_pos && prev_key.observe_explored_items ) ) {
        return;
    }
    static const std::string container_flag( "CONTAINER" );
    const tripoint_bub_ms obs_pos = ccb::domains::maps::observer_position( here, you );
    const int min_dz = cross_level_memory ? -1 : 0;
    const int max_dz = cross_level_memory ? 1 : 0;
    for( int dz = min_dz; dz <= max_dz; ++dz ) {
        for( int dy = -1; dy <= 1; ++dy ) {
            for( int dx = -1; dx <= 1; ++dx ) {
                const tripoint_bub_ms np = obs_pos + tripoint( dx, dy, dz );
                if( here.inbounds( np ) &&
                    ( here.has_items( np ) ||
                      here.has_flag_ter_or_furn( container_flag, np ) ) ) {
                    ccb::domains::maps::memory_cache_itm_set_dirty( here, np, true );
                }
            }
        }
    }
}

uint64_t hash_combined_visibility_generation( map &here, const int lowest_vis_z,
        const int highest_mem_z )
{
    uint64_t combined_vis_gen = 0;
    for( int mem_z = lowest_vis_z; mem_z <= highest_mem_z; mem_z++ ) {
        const uint64_t zg = here.access_cache( mem_z ).visibility_generation;
        combined_vis_gen ^= zg + 0x9e3779b97f4a7c15ULL +
                            ( combined_vis_gen << 6 ) + ( combined_vis_gen >> 2 );
    }
    return combined_vis_gen;
}

} // namespace

} // namespace ccb::internal::map_split

void ccb::domains::maps::update_map_memory( map &map_self, Character &you )
{
    CATA_PROFILE_SCOPE();
    const double slow_ms = ccb::internal::map_split::slow_turn_threshold_ms();
    const auto mem_t0 = slow_ms > 0.0 ? std::chrono::steady_clock::now()
                        : std::chrono::steady_clock::time_point{};
    auto elapsed_from = [slow_ms]( const std::chrono::steady_clock::time_point start ) -> double {
        return slow_ms > 0.0
        ? std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - start ).count()
        : 0.0;
    };
    map &here = map_self;
    const int z = you.posz();
    static const std::string opt_render3d( "RENDER3D_EXPERIMENTAL" );
    const bool cross_level_memory = is_draw_tiles_mode() &&
                                    options_manager::get_option<bool>(
                                        ( here.world() != nullptr ? here.world()->options() :
                                          DynamicDataLoader::get_instance().options() ),
                                        opt_render3d ) &&
                                    here.supports_zlevels();

    auto stage_t0 = mem_t0;
    ccb::domains::maps::build_map_cache( here, z );
    const double build_cache_ms = elapsed_from( stage_t0 );
    if( slow_ms > 0.0 ) {
        stage_t0 = std::chrono::steady_clock::now();
    }
    here.update_visibility_cache( z );
    const double vis_cache_ms = elapsed_from( stage_t0 );

    const visibility_variables &cache = here.get_visibility_variables_cache();
    const tripoint_bub_ms you_pos = you.pos_bub( here );
    const tripoint_abs_ms you_abs = here.get_abs( you_pos );
    const int observer_id = you.getID().get_value();
    const bool observe_items = !you.is_npc() &&
                               ccb::domains::items::is_explored_item_search_enabled( you ) &&
                               !you.is_blind();
    ccb::internal::map_split::prepare_explored_item_observation(
        here, you, here.cache_state().last_memory_update_key_, observer_id, you_abs,
        observe_items, cross_level_memory );

    const point min_visible( you_pos.x() % SEEX, you_pos.y() % SEEY );
    const point max_visible( ( you_pos.x() % SEEX ) + ( MAPSIZE - 1 ) * SEEX,
                             ( you_pos.y() % SEEY ) + ( MAPSIZE - 1 ) * SEEY );
    const int lowest_vis_z = cross_level_memory ?
                             std::max( std::min( z, ccb::domains::maps::observer_position( here, you ).z() -
                                       ccb::domains::maps::observer_z_range( here, you ) ), here.min_z() ) :
                             z;
    const int highest_mem_z = cross_level_memory ? here.max_z() : z;
    const int memory_region_z = cross_level_memory ? 0 : z;

    const uint64_t combined_vis_gen =
        ccb::internal::map_split::hash_combined_visibility_generation(
            here, lowest_vis_z, highest_mem_z );
    const bool show_map_memory = ccb::domains::character::should_show_map_memory( you );
    const ccb::domains::maps::MapCacheState::MemoryUpdateKey mem_key{
        observer_id,
        you_abs,
        here.seen_generation(),
        combined_vis_gen,
        here.cache_state().memory_dirty_revision_,
        lowest_vis_z,
        highest_mem_z,
        is_draw_tiles_mode(),
        cross_level_memory,
        show_map_memory,
        observe_items,
        true
    };
    double prep_ms = 0.0;
    double loop_ms = 0.0;
    bool any_memorized = false;
    if( !( here.cache_state().last_memory_update_key_ == mem_key ) ) {
        if( slow_ms > 0.0 ) {
            stage_t0 = std::chrono::steady_clock::now();
        }
        ccb::domains::character::prepare_map_memory_region(
            you,
            here.get_abs( tripoint_bub_ms( min_visible.x, min_visible.y, memory_region_z ) ),
            here.get_abs( tripoint_bub_ms( max_visible.x, max_visible.y, memory_region_z ) ) );
        prep_ms = elapsed_from( stage_t0 );

        if( slow_ms > 0.0 ) {
            stage_t0 = std::chrono::steady_clock::now();
        }
        for( int mem_z = lowest_vis_z; mem_z <= highest_mem_z; mem_z++ ) {
            any_memorized |= ccb::internal::map_split::memorize_level_memory(
                                 here, you, cache, z, mem_z, min_visible, max_visible,
                                 observe_items );
        }
        loop_ms = elapsed_from( stage_t0 );
        here.cache_state().last_memory_update_key_ = mem_key;
        if( any_memorized ) {
            here.set_draw_points_cache_dirty();
        }
    }
    if( slow_ms > 0.0 ) {
        const double total_ms = elapsed_from( mem_t0 );
        if( total_ms >= slow_ms * 0.5 ) {
            DebugLog( D_WARNING, D_MAIN )
                    << "slow memory_detail: total_ms=" << total_ms
                    << " build_cache_ms=" << build_cache_ms
                    << " vis_cache_ms=" << vis_cache_ms
                    << " prep_ms=" << prep_ms
                    << " loop_ms=" << loop_ms;
        }
    }
}

