#include "domains/worldgen/overmap_internal.h"
#include "domains/worldgen/north_america_soil.h"
#include "domains/worldgen/overmap_speculative_prefetch.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/world/world_runtime.h"

#include "domains/game/world_ops.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"

static const oter_type_str_id oter_type_road( "road" );
void city_buildings::load( const JsonObject &jo, const std::string &src )
{
    // Just an alias
    overmap_specials::load( jo, src );
}

void overmap::place_special_forced( const overmap_special_id &special_id,
                                    const tripoint_om_omt &p,
                                    om_direction::type dir )
{
    // Dummy city for place_special's road-connection fallback.
    // "" avoids city() default ctor that eats RNG via SNIPPET.
    static const city invalid_city( "" );
    place_special( *special_id, p, dir, invalid_city, false, true );
}

om_direction::type overmap::random_special_rotation( const overmap_special &special,
        const tripoint_om_omt &p, const bool must_be_unexplored ) const
{
    std::vector<om_direction::type> rotations( om_direction::size );
    const auto first = rotations.begin();
    auto last = first;

    int top_score = 0; // Maximal number of existing connections (roads).
    // Try to find the most suitable rotation: satisfy as many connections
    // as possible with the existing terrain.
    for( om_direction::type r : om_direction::all ) {
        int score = special.score_rotation_at( *this, p, r );

        if( score >= top_score ) {
            if( score > top_score ) {
                top_score = score;
                last = first; // New top score. Forget previous rotations.
            }
            *last = r;
            ++last;
        }

        if( !special.is_rotatable() ) {
            break;
        }
    }
    // Pick first valid rotation at random.
    std::shuffle( first, last, ccb::sim::random::engine( world() ) );
    const bool check_road_overlap = north_america::active( world() ) &&
                                    ( settings->place_roads || settings->overmap_highway.has_value() ||
                                      ( settings->city_spec && settings->get_settings_city().city_size > 0 ) );
    const bool mapped_roads = settings->place_roads || settings->overmap_highway.has_value();
    const bool city_streets = settings->city_spec && settings->get_settings_city().city_size > 0;
    const point_abs_omt base = coords::project_to<coords::omt>( pos() );
    const overmap_special_placement_cache &cache = special.placement_cache();
    std::vector<overmap_special_locations> fallback_locs;
    const std::vector<overmap_special_locations> &fixed =
        cache.valid ? cache.req_locations : ( fallback_locs = special.required_locations() );
    const oter_id sample_road = cache.valid ? oter_id() : oter_type_road->get_linear( 5 );
    const auto rotation = std::find_if( first, last, [&]( om_direction::type elem ) {
        if( check_road_overlap ) {
            for( std::size_t i = 0; i < fixed.size(); ++i ) {
                const overmap_special_locations &loc = fixed[i];
                const bool is_z0 = cache.valid ? ( cache.loc_is_z0[i] != 0 ) : ( loc.p.z() == 0 );
                const bool allows_road = cache.valid ? ( cache.loc_allows_road[i] != 0 ) :
                                         loc.can_be_placed_on( sample_road );
                if( !is_z0 || allows_road ) {
                    continue;
                }
                const tripoint_om_omt tile = p + om_direction::rotate( loc.p, elem );
                if( cached_building_blocked_road( base + tile.xy().raw(),
                                                  mapped_roads, city_streets ) ) {
                    return false;
                }
            }
        }
        return can_place_special( special, p, elem, must_be_unexplored );
    } );

    return rotation != last ? *rotation : om_direction::type::invalid;
}

void overmap::log_unique_special( const overmap_special_id &id )
{
    if( contains_unique_special( id ) ) {
        debugmsg( "Overmap unique overmap special placed more than once: %s", id.str() );
    }
    if( spec_ctx_ != nullptr ) {
        spec_ctx_->log_unique_special( id );
    } else if( world() != nullptr && world()->overmaps() != nullptr ) {
        world()->overmaps()->log_unique_special( id );
    }
}

bool overmap::contains_unique_special( const overmap_special_id &id ) const
{
    if( gen_scratch_ != nullptr && gen_scratch_->placed_specials_valid ) {
        return gen_scratch_->placed_special_ids.count( id ) != 0;
    }
    return std::find_if( overmap_special_placements.begin(),
    overmap_special_placements.end(), [&id]( const auto & it ) {
        return it.second == id;
    } ) != overmap_special_placements.end();
}

namespace ccb::internal::overmap_split
{

bool allows_atlas_military_base( const ccb::sim::WorldRuntime *world,
                                 const overmap_special &special )
{
    return north_america::active( world ) && special.id.str() == "mil_base";
}

bool can_place_on_atlas_wilderness_lot( const overmap &om,
                                        const overmap_special_locations &elem,
                                        const tripoint_om_omt &rp, const oter_id &tid )
{
    if( !north_america::active( om.world() ) || rp.z() != 0 ||
        om.overmap_special_placements.count( rp ) != 0 ) {
        return false;
    }
    const std::string &type_id = tid->get_type_id().str();
    if( type_id == "farmland_straight" ) {
        static const oter_str_id oter_field( "field" );
        return elem.can_be_placed_on( oter_field.id() );
    }
    if( type_id == "special_forest_thick" ) {
        static const oter_str_id oter_forest_thick( "forest_thick" );
        return elem.can_be_placed_on( oter_forest_thick.id() );
    }
    return false;
}

} // namespace ccb::internal::overmap_split

namespace
{
using ccb::internal::overmap_split::allows_atlas_military_base;
using ccb::internal::overmap_split::can_place_on_atlas_wilderness_lot;

bool overlaps_safe_worldgen_zone( const overmap &om, overmapbuffer *omb,
                                  const point_abs_omt &base, const tripoint_om_omt &p,
                                  int spawn_radius )
{
    const overmap_gen_scratch *const scratch = om.gen_scratch();
    const bool use_safe_set = scratch != nullptr;
    if( use_safe_set ) {
        const int z_idx = p.z() + OVERMAP_DEPTH;
        if( z_idx >= 0 && z_idx < OVERMAP_LAYERS &&
            ( scratch->safe_worldgen_z_mask & ( 1U << static_cast<unsigned>( z_idx ) ) ) != 0 &&
            scratch->safe_worldgen_bits[z_idx] ) {
            const auto &bits = *scratch->safe_worldgen_bits[z_idx];
            const int x0 = std::max( 0, p.x() - spawn_radius );
            const int x1 = std::min( OMAPX - 1, p.x() + spawn_radius );
            const int y0 = std::max( 0, p.y() - spawn_radius );
            const int y1 = std::min( OMAPY - 1, p.y() + spawn_radius );
            for( int y = y0; y <= y1; ++y ) {
                const int row = y * OMAPX;
                for( int x = x0; x <= x1; ++x ) {
                    if( bits.test( static_cast<std::size_t>( row + x ) ) ) {
                        return true;
                    }
                }
            }
        }
        if( p.x() - spawn_radius >= 0 && p.x() + spawn_radius < OMAPX &&
            p.y() - spawn_radius >= 0 && p.y() + spawn_radius < OMAPY ) {
            return false;
        }
        if( om.speculative_ctx() != nullptr &&
            om.speculative_ctx()->neighbor_safe_worldgen_tiles.empty() ) {
            return false;
        }
    }
    for( int x = p.x() - spawn_radius; x <= p.x() + spawn_radius; x++ ) {
        for( int y = p.y() - spawn_radius; y <= p.y() + spawn_radius; y++ ) {
            if( x >= 0 && x < OMAPX && y >= 0 && y < OMAPY ) {
                if( use_safe_set ) {
                    continue;
                }
                const auto it = om.overmap_special_placements.find( tripoint_om_omt{ x, y, p.z() } );
                if( it != om.overmap_special_placements.end() &&
                    it->second.obj().has_flag( "SAFE_AT_WORLDGEN" ) ) {
                    return true;
                }
                continue;
            }
            const tripoint_abs_omt target = tripoint_abs_omt{ base, p.z() } + point_rel_omt{ x, y };
            if( om.speculative_ctx() != nullptr ) {
                if( om.speculative_ctx()->is_neighbor_safe_worldgen_tile( target ) ) {
                    return true;
                }
                continue;
            }
            if( omb == nullptr ||
                !omb->get_existing( coords::project_to<coords::om>( target.xy() ) ) ) {
                continue;
            }
            const std::optional<overmap_special_id> spec = omb->overmap_special_at( target );
            if( spec.has_value() && spec.value().obj().has_flag( "SAFE_AT_WORLDGEN" ) ) {
                return true;
            }
        }
    }
    return false;
}

bool can_place_special_loc( const overmap &om, point_abs_omt base,
                            const tripoint_om_omt &p, om_direction::type dir,
                            bool must_be_unexplored, int margin, bool na_active,
                            bool dry_footprint, bool exclude_urban, int urban_clearance,
                            const overmap_special_locations &elem, bool allows_road,
                            bool is_z0 )
{
    const tripoint_om_omt rp = p + om_direction::rotate( elem.p, dir );
    if( !overmap::inbounds( rp, margin ) ) {
        return false;
    }
    if( must_be_unexplored &&
        ( om.is_omt_generated( rp ) || om.overmap_special_placements.count( rp ) != 0 ) ) {
        return false;
    }
    const oter_id &tid = om.ter( rp );
    if( om.is_atlas_road_reserved( rp ) && !allows_road ) {
        return false;
    }
    if( exclude_urban && is_z0 &&
        north_america::in_urban_footprint( base + rp.xy().raw(), urban_clearance ) ) {
        return false;
    }
    if( dry_footprint && is_z0 &&
        !north_america::dry_building_site( om.world(), base + rp.xy().raw() ) ) {
        return false;
    }
    // Only fall back to default off-surface terrain when a fixed special tile inherited
    // surface defaults rather than declaring an explicit z-level constraint (e.g. ocean_bed).
    if( elem.can_be_placed_on( tid ) ||
        can_place_on_atlas_wilderness_lot( om, elem, rp, tid ) ||
        ( elem.allow_default_terrain && rp.z() != 0 &&
          tid == om.get_settings().default_oter[OVERMAP_DEPTH + rp.z()].id() ) ) {
        return true;
    }
    if( rp.z() == 0 && na_active && !om.overmap_special_placements.count( rp ) ) {
        const oter_id canon = north_america::canonical_wilderness_terrain( tid );
        return canon != tid && canon.is_valid() && elem.can_be_placed_on( canon );
    }
    return false;
}

bool compute_dry_footprint_fallback( const std::vector<overmap_special_locations> &locs )
{
    static const oter_str_id oter_river_center( "river_center" );
    static const oter_str_id oter_lake_shore( "lake_shore" );
    static const oter_str_id oter_lake_surface( "lake_surface" );
    static const oter_str_id oter_ocean_shore( "ocean_shore" );
    static const oter_str_id oter_ocean_surface( "ocean_surface" );
    return std::none_of( locs.begin(), locs.end(), []( const overmap_special_locations & elem ) {
        return elem.p.z() == 0 && ( elem.can_be_placed_on( oter_river_center.id() ) ||
                                    elem.can_be_placed_on( oter_lake_shore.id() ) ||
                                    elem.can_be_placed_on( oter_lake_surface.id() ) ||
                                    elem.can_be_placed_on( oter_ocean_shore.id() ) ||
                                    elem.can_be_placed_on( oter_ocean_surface.id() ) );
    } );
}

} // namespace

bool overmap::can_place_special( const overmap_special &special, const tripoint_om_omt &p,
                                 om_direction::type dir, const bool must_be_unexplored, int margin ) const
{
    cata_assert( dir != om_direction::type::invalid );

    if( !special.id ) {
        return false;
    }
    const overmap_special_placement_cache &cache = special.placement_cache();
    const bool globally_unique = cache.valid ? cache.globally_unique :
                                 special.has_flag( "GLOBALLY_UNIQUE" );
    const bool overmap_unique = cache.valid ? cache.overmap_unique :
                                special.has_flag( "OVERMAP_UNIQUE" );
    const bool allows_mil = north_america::active( world() ) &&
                            ( cache.valid ? cache.is_mil_base : special.id.str() == "mil_base" );
    overmapbuffer *const omb =
        ( spec_ctx_ == nullptr && world() != nullptr ) ? world()->overmaps() : nullptr;
    const bool globally_placed = spec_ctx_ != nullptr ?
                                 spec_ctx_->contains_unique_special( special.id ) :
                                 ( omb != nullptr && omb->contains_unique_special( special.id ) );
    if( ( globally_unique && !allows_mil && globally_placed ) ||
        ( overmap_unique && contains_unique_special( special.id ) ) ) {
        return false;
    }

    const point_abs_omt base = coords::project_to<coords::omt>( this->pos() );
    const bool na_active = north_america::active( world() );
    const bool requires_rail = cache.valid ? cache.requires_rail_connection :
                               special.requires_rail_connection();
    if( requires_rail && ( na_active || !settings->place_railroads ) ) {
        return false;
    }
    std::vector<overmap_special_locations> fallback_locs;
    const std::vector<overmap_special_locations> &fixed_terrains =
        cache.valid ? cache.req_locations : ( fallback_locs = special.required_locations() );
    // Explicit waterfront locations opt into shoreline overlap (docks, marinas, etc.).
    const bool dry_footprint = na_active &&
                               ( cache.valid ? cache.dry_footprint :
                                 compute_dry_footprint_fallback( fixed_terrains ) );
    const overmap_special_placement_constraints &constraints = special.get_constraints();
    // Keep wilderness/exurban specials (and their outer spawns) clear of North American cities,
    // since place_specials() runs before build_atlas_neighborhoods() fills urban blocks.
    const bool exclude_urban = dry_footprint &&
                               ( cache.valid ? cache.exclude_urban :
                                 ( special.has_flag( "WILDERNESS" ) ||
                                   ( constraints.city_distance.min >= 5 &&
                                     constraints.city_distance.max > std::max( OMAPX, OMAPY ) ) ) );
    const int urban_clearance = cache.valid ? cache.urban_clearance :
                                ( special.has_flag( "WILDERNESS" ) ?
                                  std::clamp( constraints.city_distance.min, 2, 6 ) : 4 );
    static const oter_str_id oter_road_nesw( "road_nesw" );
    for( std::size_t i = 0; i < fixed_terrains.size(); ++i ) {
        const overmap_special_locations &elem = fixed_terrains[i];
        const bool allows_road = cache.valid ? ( cache.loc_allows_road[i] != 0 ) :
                                 elem.can_be_placed_on( oter_road_nesw.id() );
        const bool is_z0 = cache.valid ? ( cache.loc_is_z0[i] != 0 ) : ( elem.p.z() == 0 );
        if( !can_place_special_loc( *this, base, p, dir, must_be_unexplored, margin, na_active,
                                    dry_footprint, exclude_urban, urban_clearance, elem,
                                    allows_road, is_z0 ) ) {
            return false;
        }
    }
    if( !ccb::internal::overmap_split::rural_special_site_suitable(
            *this, special, base, p, dir ) ) {
        return false;
    }

    if( spec_ctx_ == nullptr ) {
        const tripoint_abs_omt absolute_position =
            tripoint_abs_omt{ base, p.z() } + point_rel_omt{ p.x(), p.y() };
        const city &nearest_city = get_nearest_city( p );
        const std::optional<bool> lua_condition =
            ccb::sim::scripting::domain_script_port( world() )
            .invoke_overmap_special_condition_handler(
                special.id.str(), ccb::sim::scripting::to_domain_point3( absolute_position ),
                static_cast<int>( dir ),
                nearest_city.name, nearest_city.size, nearest_city.population );
        if( lua_condition && !*lua_condition ) {
            return false;
        }
    }

    // Don't spawn monster areas over locations designated as safe.
    // We're using the maximum radius rather than the generated one, as the latter hasn't been
    // produced yet, and it also provides some extra breathing room margin in most cases.
    const overmap_special_spawns &spawns = special.get_monster_spawns();
    if( spawns.group && overlaps_safe_worldgen_zone( *this, omb, base, p, spawns.radius.max ) ) {
        return false;
    }

    return true;
}

// checks around the selected point to see if the special can be placed there
std::vector<tripoint_om_omt> overmap::place_special(
    const overmap_special &special, const tripoint_om_omt &p, om_direction::type dir,
    const city &cit, const bool must_be_unexplored, const bool force, int margin )
{
    cata_assert( dir != om_direction::type::invalid );
    if( !force ) {
        cata_assert( can_place_special( special, p, dir, must_be_unexplored, margin ) );
    }

    if( special.has_flag( "GLOBALLY_UNIQUE" ) &&
        !ccb::internal::overmap_split::allows_atlas_military_base( world(), special ) ) {
        if( spec_ctx_ != nullptr ) {
            spec_ctx_->add_unique_special( special.id );
        } else if( world() != nullptr && world()->overmaps() != nullptr ) {
            world()->overmaps()->add_unique_special( special.id );
        }
        // Debug output if you want to know where all globally unique locations are
        //       point_abs_omt location = coords::project_to<coords::omt>(this->pos()) + p.xy().raw();
        //        DebugLog(DL_ALL, DC_ALL) << "Globally Unique " << special.id.c_str() << " added at " << location.to_string_writable();
    } else if( special.has_flag( "OVERMAP_UNIQUE" ) ) {
        log_unique_special( special.id );
    }
    // CITY_UNIQUE is handled in place_building()

    const bool is_safe_zone = special.has_flag( "SAFE_AT_WORLDGEN" );

    std::optional<mapgen_arguments> *mapgen_args_p = &*mapgen_arg_storage.emplace();
    special_placement_result result = special.place( *this, p, dir, cit, must_be_unexplored );
    for( const std::pair<om_pos_dir, std::string> &join : result.joins_used ) {
        joins_used[join.first] = join.second;
    }
    if( gen_scratch_ != nullptr && gen_scratch_->placed_specials_valid ) {
        gen_scratch_->placed_special_ids.insert( special.id );
    }
    for( const tripoint_om_omt &location : result.omts_used ) {
        overmap_special_placements[location] = special.id;
        mapgen_args_index[location] = mapgen_args_p;
        if( is_safe_zone ) {
            safe_at_worldgen.emplace( location );
            if( gen_scratch_ != nullptr ) {
                gen_scratch_->mark_safe_worldgen( location );
            }
        }
    }

    // Collect unique pp_generators referenced by any OMT of this special.
    std::set<pp_generator_id> special_pp_gens;
    for( const tripoint_om_omt &location : result.omts_used ) {
        for( const pp_generator_id &gen_id : ter( location )->get_post_process_generators() ) {
            special_pp_gens.insert( gen_id );
        }
    }
    if( !special_pp_gens.empty() ) {
        std::vector<pp_resolved_generator> decisions;
        for( const pp_generator_id &gen_id : special_pp_gens ) {
            const pp_generator &gen = gen_id.obj();
            pp_resolved_generator resolved;
            resolved.generator = gen_id;
            std::map<sub_generator_type, uint8_t> type_counts;
            for( const pp_sub_generator &sg : gen.sub_generators() ) {
                const uint8_t ord = type_counts[sg.type];
                if( sg.scope == pp_sub_generator_scope::overmap_special ) {
                    pp_sub_decision dec;
                    dec.type = sg.type;
                    dec.ordinal = ord;
                    dec.st = pp_sub_decision::status::not_evaluated;
                    dec.seed = ccb::sim::random::bits( world() );
                    resolved.sub_decisions.push_back( dec );
                }
                type_counts[sg.type]++;
            }
            if( !resolved.sub_decisions.empty() ) {
                decisions.push_back( std::move( resolved ) );
            }
        }
        if( !decisions.empty() ) {
            std::vector<pp_resolved_generator> *decisions_p =
                &*pp_decision_storage.emplace( std::move( decisions ) );
            for( const tripoint_om_omt &location : result.omts_used ) {
                pp_decisions_index[location] = decisions_p;
            }
        }
    }

    // Place spawns.
    const overmap_special_spawns &spawns = special.get_monster_spawns();
    if( spawns.group ) {
        const int pop = ccb::sim::random::range( world(),  spawns.population.min, spawns.population.max );
        const int rad = ccb::sim::random::range( world(),  spawns.radius.min, spawns.radius.max );
        spawn_mon_group(
            mongroup( spawns.group, project_to<coords::sm>( project_combine( pos(), p ) ), pop ),
            rad );
    }
    // If it's a safe zone, remove existing spawns
    if( is_safe_zone ) {
        for( auto it = zg.begin(); it != zg.end(); ) {
            tripoint_om_omt pos = project_to<coords::omt>( it->second.rel_pos() );
            if( safe_at_worldgen.find( pos ) != safe_at_worldgen.end() ) {
                zg.erase( it++ );
                mark_mongroups_dirty();
            } else {
                ++it;
            }
        }
    }

    mark_static_meta_dirty();
    return result.omts_used;
}
