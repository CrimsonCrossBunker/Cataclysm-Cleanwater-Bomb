#include "domains/worldgen/overmap_internal.h"
#include "domains/worldgen/north_america_soil.h"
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
    const std::vector<overmap_special_locations> fixed = special.required_locations();
    const oter_id sample_road = oter_type_road->get_linear( 5 );
    const auto rotation = std::find_if( first, last, [&]( om_direction::type elem ) {
        if( check_road_overlap && std::any_of( fixed.begin(), fixed.end(),
                                               [&]( const overmap_special_locations & loc ) {
            if( loc.p.z() != 0 || loc.can_be_placed_on( sample_road ) ) {
                return false;
            }
            const tripoint_om_omt tile = p + om_direction::rotate( loc.p, elem );
            return north_america::building_blocked_road_at( world(), base + tile.xy().raw(),
                    mapped_roads, city_streets );
        } ) ) {
            return false;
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
    if( world() != nullptr && world()->overmaps() != nullptr ) {
        world()->overmaps()->log_unique_special( id );
    }
}

bool overmap::contains_unique_special( const overmap_special_id &id ) const
{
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
        return elem.can_be_placed_on( oter_id( "field" ) );
    }
    if( type_id == "special_forest_thick" ) {
        return elem.can_be_placed_on( oter_id( "forest_thick" ) );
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
    for( int x = p.x() - spawn_radius; x <= p.x() + spawn_radius; x++ ) {
        for( int y = p.y() - spawn_radius; y <= p.y() + spawn_radius; y++ ) {
            if( x >= 0 && x < OMAPX && y >= 0 && y < OMAPY ) {
                const auto it = om.overmap_special_placements.find( tripoint_om_omt{ x, y, p.z() } );
                if( it != om.overmap_special_placements.end() &&
                    it->second.obj().has_flag( "SAFE_AT_WORLDGEN" ) ) {
                    return true;
                }
                continue;
            }
            const tripoint_abs_omt target = tripoint_abs_omt{ base, p.z() } + point_rel_omt{ x, y };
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

struct atlas_special_site_rules {
    bool allowed = true;
    bool dry_footprint = false;
    bool exclude_urban = false;
    int urban_clearance = 4;
};

template<typename WorldPtr>
atlas_special_site_rules compute_atlas_special_site_rules(
    const WorldPtr world_ptr, const overmap_special &special,
    const std::vector<overmap_special_locations> &fixed_terrains,
    const point_abs_omt &base, const tripoint_om_omt &p )
{
    atlas_special_site_rules rules;
    if( north_america::active( world_ptr ) && p.z() == 0 && special.has_flag( "FARM" ) ) {
        const point_abs_ms center = project_to<coords::ms>( base + p.xy().raw() ) +
                                    point( SEEX, SEEY );
        if( north_america::cropland_coverage_at( center ) == 0 ) {
            rules.allowed = false;
            return rules;
        }
    }
    // Explicit waterfront locations opt into shoreline overlap (docks, marinas, etc.).
    rules.dry_footprint = north_america::active( world_ptr ) &&
                          std::none_of( fixed_terrains.begin(), fixed_terrains.end(),
                                        []( const overmap_special_locations & elem ) {
        return elem.p.z() == 0 && ( elem.can_be_placed_on( oter_id( "river_center" ) ) ||
                                    elem.can_be_placed_on( oter_id( "lake_shore" ) ) ||
                                    elem.can_be_placed_on( oter_id( "lake_surface" ) ) ||
                                    elem.can_be_placed_on( oter_id( "ocean_shore" ) ) ||
                                    elem.can_be_placed_on( oter_id( "ocean_surface" ) ) );
    } );
    // Keep wilderness/exurban specials (and their outer spawns) clear of North American cities,
    // since place_specials() runs before build_atlas_neighborhoods() fills urban blocks.
    const overmap_special_placement_constraints &constraints = special.get_constraints();
    rules.exclude_urban = rules.dry_footprint &&
                          ( special.has_flag( "WILDERNESS" ) ||
                            ( constraints.city_distance.min >= 5 &&
                              constraints.city_distance.max > std::max( OMAPX, OMAPY ) ) );
    rules.urban_clearance = special.has_flag( "WILDERNESS" ) ?
                            std::clamp( constraints.city_distance.min, 2, 6 ) : 4;
    return rules;
}
} // namespace

bool overmap::can_place_special( const overmap_special &special, const tripoint_om_omt &p,
                                 om_direction::type dir, const bool must_be_unexplored, int margin ) const
{
    cata_assert( dir != om_direction::type::invalid );

    if( !special.id ) {
        return false;
    }
    overmapbuffer *const omb = world() != nullptr ? world()->overmaps() : nullptr;
    if( ( special.has_flag( "GLOBALLY_UNIQUE" ) && !allows_atlas_military_base( world(), special ) &&
          omb != nullptr && omb->contains_unique_special( special.id ) ) ||
        ( special.has_flag( "OVERMAP_UNIQUE" ) && contains_unique_special( special.id ) ) ) {
        return false;
    }

    const point_abs_omt base = coords::project_to<coords::omt>( this->pos() );
    const std::vector<overmap_special_locations> fixed_terrains = special.required_locations();
    const atlas_special_site_rules site_rules = compute_atlas_special_site_rules(
            world(), special, fixed_terrains, base, p );
    if( !site_rules.allowed ) {
        return false;
    }

    const bool terrain_ok = std::all_of( fixed_terrains.begin(), fixed_terrains.end(),
                                         [&]( const overmap_special_locations & elem ) {
        const tripoint_om_omt rp = p + om_direction::rotate( elem.p, dir );

        if( !inbounds( rp, margin ) ) {
            return false;
        }

        if( must_be_unexplored ) {
            // If this must be unexplored, check if we've already got a submap generated
            // or an existing overmap special placed on this tile.
            if( is_omt_generated( rp ) || overmap_special_placements.count( rp ) != 0 ) {
                return false;
            }
        }

        const oter_id &tid = ter( rp );

        if( is_atlas_road_reserved( rp ) && !elem.can_be_placed_on( oter_id( "road_nesw" ) ) ) {
            return false;
        }

        if( site_rules.exclude_urban && rp.z() == 0 &&
            north_america::in_urban_footprint( base + rp.xy().raw(), site_rules.urban_clearance ) ) {
            return false;
        }

        if( site_rules.dry_footprint && rp.z() == 0 &&
            !north_america::dry_building_site( world(), base + rp.xy().raw() ) ) {
            return false;
        }

        // Only fall back to default off-surface terrain when a fixed special tile inherited
        // surface defaults rather than declaring an explicit z-level constraint (e.g. ocean_bed).
        return elem.can_be_placed_on( tid ) ||
               can_place_on_atlas_wilderness_lot( *this, elem, rp, tid ) ||
               ( elem.allow_default_terrain && rp.z() != 0 &&
                 tid == get_default_terrain( rp.z() ) );
    } );
    if( !terrain_ok ) {
        return false;
    }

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

    if( special.has_flag( "GLOBALLY_UNIQUE" ) && !allows_atlas_military_base( world(), special ) ) {
        if( world() != nullptr && world()->overmaps() != nullptr ) {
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
    for( const tripoint_om_omt &location : result.omts_used ) {
        overmap_special_placements[location] = special.id;
        mapgen_args_index[location] = mapgen_args_p;
        if( is_safe_zone ) {
            safe_at_worldgen.emplace( location );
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
            } else {
                ++it;
            }
        }
    }

    return result.omts_used;
}
