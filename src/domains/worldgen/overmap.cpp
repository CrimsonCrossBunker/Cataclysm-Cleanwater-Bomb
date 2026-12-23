#include "domains/map/cube_direction.h" // IWYU pragma: associated
#include "domains/systems/all_enum_values.h"
#include "domains/worldgen/omdata.h" // IWYU pragma: associated
#include "domains/worldgen/overmap.h" // IWYU pragma: associated
#include "domains/game/world_ops.h"
#include "domains/worldgen/overmap_internal.h"
#include "domains/worldgen/overmap_ui.h"
#include "sim/world/world_runtime.h"
#include "domains/worldgen/weather_gen.h"

template struct pos_dir<tripoint_om_omt>;
template struct pos_dir<tripoint_rel_omt>;

////////////////
static const oter_id ot_null;

std::map<radio_type, std::string> radio_type_names =
{{ {radio_type::MESSAGE_BROADCAST, "broadcast"}, {radio_type::WEATHER_RADIO, "weather"} }};

// *** BEGIN overmap FUNCTIONS ***
overmap::overmap( overmapbuffer &omb, const point_abs_om &p ) : loc( p )
{
    bind_world( omb.world() );
    settings = omb.get_overmap_region( tripoint_abs_om( p, 0 ) );
    init_layers();
    hordes.set_location( loc );
}

overmap::overmap( ccb::sim::WorldRuntime *const wr, const region_settings_id &region,
                  const point_abs_om &p ) : loc( p )
{
    bind_world( wr );
    settings = region;
    init_layers();
    hordes.set_location( loc );
}

overmap::~overmap() = default;

oter_id overmap::get_default_terrain( int z ) const
{
    return settings->default_oter[OVERMAP_DEPTH + z].id();
}

void overmap::init_layers()
{
    const std::shared_ptr<map_data_summary> default_passable = std::make_shared<map_data_summary>(
                ~map_data_summary{}.passable, true );
    for( int k = 0; k < OVERMAP_LAYERS; ++k ) {
        const oter_id tid = get_default_terrain( k - OVERMAP_DEPTH );
        map_layer &l = layer[k];
        l.terrain.fill( tid );
        l.visible.fill( om_vision_level::unseen );
        l.explored.fill( false );
        // Verify this isn't copying!
        l.map_cache.fill( default_passable );
        l.has_custom_map_data = false;
    }
    invalidate_save_caches();
}

void overmap::ter_set( const tripoint_om_omt &p, const oter_id &id )
{
    if( !inbounds( p ) ) {
        /// TODO: Add a debug message reporting this, but currently there are way too many place that would trigger it.
        return;
    }

    oter_id &current_oter = layer[p.z() + OVERMAP_DEPTH].terrain[p.xy()];
    const oter_type_str_id &current_type_id = current_oter->get_type_id();
    const oter_type_str_id &incoming_type_id = id->get_type_id();
    const bool current_type_same = current_type_id == incoming_type_id;

    // Mapgen refinement can push multiple different roads over each other.
    // Roads require a predecessor. A road pushed over a road might cause a
    // road to be a predecessor to another road. That causes too many spawns
    // to happen. So when pushing a predecessor, if the predecessor to-be-pushed
    // is linear and the previous predecessor is linear, overwrite it.
    // This way only the 'last' rotation/variation generated is kept.
    if( id->has_flag( oter_flags::requires_predecessor ) ) {
        std::vector<oter_id> &om_predecessors = predecessors_[p];
        if( om_predecessors.empty() || ( !current_oter->is_linear() && !current_type_same ) ) {
            // If we need a predecessor, we must have a predecessor no matter what.
            // Or, if the oter to-be-pushed is not linear, push it only if the incoming oter is different.
            om_predecessors.push_back( current_oter );
        } else if( !current_type_same ) {
            // Current oter is linear, incoming oter is different from current.
            // If the last predecessor is the same type as the current type, overwrite.
            // Else push the current type.
            oter_id &last_predecessor = om_predecessors.back();
            if( last_predecessor->get_type_id() == current_type_id ) {
                last_predecessor = current_oter;
            } else {
                om_predecessors.push_back( current_oter );
            }
        }
        // We had a predecessor, and it was the same type as the incoming one
        // Don't push another copy.
        mark_predecessors_dirty();
    }
    // TODO: maaaaybe this can be set after underlying map data has been changed? IDK.
    set_passable( project_combine( loc, p ), id->get_type_id()->default_map_data );
    current_oter = id;
    mark_layer_terrain_dirty( p.z() + OVERMAP_DEPTH );
}

bool overmap::platform_terrain_set_preflight( const tripoint_om_omt &p,
        const oter_id &id, std::string &error )
{
    if( !inbounds( p ) ) {
        error = "Platform terrain publication target is outside the loaded overmap";
        return false;
    }
    if( !id.is_valid() ) {
        error = "Platform terrain publication has an invalid terrain";
        return false;
    }

    // ter_set() updates passability in-place.  A placeholder summary would
    // require a copy allocation after the map transaction, which is not a
    // no-fail terminal operation, so reject it before mapgen instead.
    std::shared_ptr<map_data_summary> &summary =
        layer[p.z() + OVERMAP_DEPTH].map_cache[p.xy()];
    if( !summary ) {
        error = "Platform terrain publication has no authoritative passability summary";
        return false;
    }
    if( summary->placeholder ) {
        error = "Platform terrain publication would allocate a passability summary";
        return false;
    }

    const oter_id &current = layer[p.z() + OVERMAP_DEPTH].terrain[p.xy()];
    if( !current.is_valid() ) {
        error = "Platform terrain publication has no authoritative current terrain";
        return false;
    }
    // ter_set() also mutates the predecessor history for these terrains.  The
    // Platform transaction has no post-commit allocation or hidden history
    // mutation, so reject that side-effecting class rather than pretending a
    // scalar terrain restore is a complete rollback.
    if( current->has_flag( oter_flags::requires_predecessor ) ||
        id->has_flag( oter_flags::requires_predecessor ) ) {
        error = "Platform terrain publication has an unsafe predecessor side effect";
        return false;
    }
    error.clear();
    return true;
}

const oter_id &overmap::ter( const tripoint_om_omt &p ) const
{
    if( !inbounds( p ) ) {
        /// TODO: Add a debug message reporting this, but currently there are way too many place that would trigger it.
        return ot_null;
    }

    return ter_unsafe( p );
}

const oter_id &overmap::ter_unsafe( const tripoint_om_omt &p ) const
{
    return layer[p.z() + OVERMAP_DEPTH].terrain[p.xy()];
}

std::optional<mapgen_arguments> *overmap::mapgen_args( const tripoint_om_omt &p )
{
    auto it = mapgen_args_index.find( p );
    if( it == mapgen_args_index.end() ) {
        return nullptr;
    }
    mark_mapgen_args_dirty();
    return it->second;
}

std::vector<pp_resolved_generator> *overmap::pp_decisions( const tripoint_om_omt &p )
{
    auto it = pp_decisions_index.find( p );
    if( it == pp_decisions_index.end() ) {
        return nullptr;
    }
    mark_pp_decisions_dirty();
    return it->second;
}

std::string *overmap::join_used_at( const om_pos_dir &p )
{
    auto it = joins_used.find( p );
    if( it == joins_used.end() ) {
        return nullptr;
    }
    mark_specials_dirty();
    return &it->second;
}

std::vector<oter_id> overmap::predecessors( const tripoint_om_omt &p )
{
    auto it = predecessors_.find( p );
    if( it == predecessors_.end() ) {
        return {};
    }
    return it->second;
}

void overmap::set_seen( const tripoint_om_omt &p, om_vision_level val, bool force )
{
    if( !inbounds( p ) ) {
        return;
    }

    if( !force && seen( p ) >= val ) {
        return;
    }

    layer[p.z() + OVERMAP_DEPTH].visible[p.xy()] = val;
    mark_view_dirty();

    if( !layer[p.z() + OVERMAP_DEPTH].extras.empty() ) {
        add_extra_note( p );
    }
}

void overmap::reveal_all( om_vision_level val, bool force )
{
    for( int k = -OVERMAP_DEPTH; k <= OVERMAP_HEIGHT; ++k ) {
        map_layer &cur_layer = layer[k + OVERMAP_DEPTH];
        std::vector<point_om_omt> revealed_extras;
        if( !cur_layer.extras.empty() ) {
            revealed_extras.reserve( cur_layer.extras.size() );
            for( const om_map_extra &ex : cur_layer.extras ) {
                const tripoint_om_omt p( ex.p, k );
                if( inbounds( p ) && ( force || cur_layer.visible[ex.p] < val ) ) {
                    revealed_extras.push_back( ex.p );
                }
            }
        }
        for( int i = 0; i < OMAPX; ++i ) {
            for( int j = 0; j < OMAPY; ++j ) {
                const point_om_omt xy( i, j );
                om_vision_level &cell = cur_layer.visible[xy];
                if( force || cell < val ) {
                    cell = val;
                }
            }
        }
        for( const point_om_omt &xy : revealed_extras ) {
            add_extra_note( tripoint_om_omt( xy, k ) );
        }
    }
    mark_view_dirty();
}

om_vision_level overmap::seen( const tripoint_om_omt &p ) const
{
    if( !inbounds( p ) ) {
        return om_vision_level::unseen;
    }
    return layer[p.z() + OVERMAP_DEPTH].visible[p.xy()];
}

bool &overmap::explored( const tripoint_om_omt &p )
{
    if( !inbounds( p ) ) {
        nullbool = false;
        return nullbool;
    }
    mark_view_dirty();
    return layer[p.z() + OVERMAP_DEPTH].explored[p.xy()];
}

bool overmap::is_explored( const tripoint_om_omt &p ) const
{
    if( !inbounds( p ) ) {
        return false;
    }
    return layer[p.z() + OVERMAP_DEPTH].explored[p.xy()];
}

bool overmap::passable( const tripoint_om_ms &p )
{
    point_om_omt omt_origin;
    tripoint_omt_ms index;
    std::tie( omt_origin, index ) = project_remain<coords::omt>( p );
    if( !inbounds( tripoint_om_omt( omt_origin, p.z() ) ) ) {
        return false;
    }
    std::shared_ptr<map_data_summary> &ptr = layer[index.z() +
            OVERMAP_DEPTH].map_cache[omt_origin];
    if( !ptr ) {
        // Oh no we aren't populated???
        // Promote to error later.
        return false;
    }
    if( !ptr->passable[index.y() * 24 + index.x()] ) {
        return false;
    }
    return !hordes.has_entity_at( p );
}

std::shared_ptr<const map_data_summary> overmap::get_omt_summary( const tripoint_om_omt &p ) const
{
    if( !inbounds( p ) ) {
        return nullptr;
    }
    const std::shared_ptr<map_data_summary> &ptr = layer[p.z() +
            OVERMAP_DEPTH].map_cache[p.xy()];
    if( !ptr ) {
        // Oh no we aren't populated???
        // Promote to error later.
        return std::shared_ptr<const map_data_summary>();
    }
    return ptr;
}

void overmap::set_passable( const tripoint_om_ms &p, bool new_passable )
{
    point_om_omt omt_origin;
    tripoint_omt_ms index;
    std::tie( omt_origin, index ) = project_remain<coords::omt>( p );
    if( !inbounds( tripoint_om_omt( omt_origin, p.z() ) ) ) {
        return;
    }
    std::shared_ptr<map_data_summary> &ptr = layer[index.z() +
            OVERMAP_DEPTH].map_cache[omt_origin];
    if( !ptr ) {
        // Oh no we aren't populated???
        // Promote to error later.
        return;
    }
    if( ptr->placeholder ) {
        // Copy the placeholder data.
        ptr = std::make_shared<map_data_summary>( ptr->passable );
    }
    ptr->passable[index.y() * 24 + index.x()] = new_passable;
    layer[index.z() + OVERMAP_DEPTH].has_custom_map_data = true;
    mark_map_data_dirty();
}

// For internal use only, just overwrite the pointer.
void overmap::set_passable( const tripoint_abs_omt &p,
                            std::shared_ptr<map_data_summary> new_passable )
{
    point_abs_om overmap_coord;
    tripoint_om_omt omt_coord;
    std::tie( overmap_coord, omt_coord ) = project_remain<coords::om>( p );
    if( overmap_coord != loc || !inbounds( omt_coord ) ) {
        return;
    }
    if( new_passable && !new_passable->placeholder ) {
        layer[omt_coord.z() + OVERMAP_DEPTH].has_custom_map_data = true;
    }
    layer[omt_coord.z() + OVERMAP_DEPTH].map_cache[omt_coord.xy()] = std::move( new_passable );
    mark_map_data_dirty();
}

void overmap::set_passable( const tripoint_abs_omt &p,
                            string_id<map_data_summary> new_passable )
{
    point_abs_om overmap_coord;
    tripoint_om_omt omt_coord;
    std::tie( overmap_coord, omt_coord ) = project_remain<coords::om>( p );
    if( overmap_coord != loc || !inbounds( omt_coord ) ) {
        return;
    }
    std::shared_ptr<map_data_summary> &ptr = layer[omt_coord.z() +
            OVERMAP_DEPTH].map_cache[omt_coord.xy()];
    // overmap pinky promises to never write to this map_data_summary.
    // This is enforced by all writes to map_cache[] checking for placeholder == true.
    // If so, we CoW to a new map_data_summary then edit that.
    ptr = std::const_pointer_cast<map_data_summary>( map_data_placeholders::get_ptr(
                new_passable ) );
    mark_map_data_dirty();
}

void overmap::set_passable( const tripoint_abs_omt &p, const std::bitset<24 * 24> &new_passable )
{
    point_abs_om overmap_coord;
    tripoint_om_omt omt_coord;
    std::tie( overmap_coord, omt_coord ) = project_remain<coords::om>( p );
    if( overmap_coord != loc || !inbounds( omt_coord ) ) {
        return;
    }
    std::shared_ptr<map_data_summary> &ptr = layer[omt_coord.z() +
            OVERMAP_DEPTH].map_cache[omt_coord.xy()];
    if( !ptr ) {
        // Oh no we aren't populated???
        // Promote to error later.
        return;
    }
    layer[omt_coord.z() + OVERMAP_DEPTH].has_custom_map_data = true;
    ptr = std::make_shared<map_data_summary>( new_passable );
    mark_map_data_dirty();
}

bool overmap::inbounds( const tripoint_abs_ms &p )
{
    point_abs_om overmap_coord;
    tripoint_om_omt omt_within_overmap;
    std::tie( overmap_coord, omt_within_overmap ) =
        project_remain<coords::om>( project_to<coords::omt> ( p ) );
    return overmap_coord == loc;
}

bool overmap::inbounds( const tripoint_om_omt &p, int clearance )
{
    static constexpr tripoint_om_omt overmap_boundary_min( 0, 0, -OVERMAP_DEPTH );
    static constexpr tripoint_om_omt overmap_boundary_max( OMAPX, OMAPY, OVERMAP_HEIGHT + 1 );

    static constexpr half_open_cuboid<tripoint_om_omt> overmap_boundaries(
        overmap_boundary_min, overmap_boundary_max );
    half_open_cuboid<tripoint_om_omt> stricter_boundaries = overmap_boundaries;
    stricter_boundaries.shrink( tripoint( clearance, clearance, 0 ) );

    return stricter_boundaries.contains( p );
}

const scent_trace &overmap::scent_at( const tripoint_abs_omt &loc ) const
{
    static const scent_trace null_scent;
    const auto &scent_found = scents.find( loc );
    if( scent_found != scents.end() ) {
        return scent_found->second;
    }
    return null_scent;
}

void overmap::set_scent( const tripoint_abs_omt &loc, const scent_trace &new_scent )
{
    // TODO: increase strength of scent trace when applied repeatedly in a short timespan.
    scents[loc] = new_scent;
}

std::vector<point_abs_omt> overmap::find_terrain( std::string_view term, int zlevel ) const
{
    std::vector<point_abs_omt> found;
    for( int x = 0; x < OMAPX; x++ ) {
        for( int y = 0; y < OMAPY; y++ ) {
            tripoint_om_omt p( x, y, zlevel );
            om_vision_level vision = seen( p );
            if( vision != om_vision_level::unseen &&
                lcmatch( ter( p )->get_name( vision ), term ) ) {
                found.push_back( project_combine( pos(), p.xy() ) );
            }
        }
    }
    return found;
}

const city &overmap::get_nearest_city( const tripoint_om_omt &p ) const
{
    int distance = 999;
    const city *res = nullptr;
    for( const city &elem : cities ) {
        const int dist = elem.get_distance_from( p );
        if( dist < distance ) {
            distance = dist;
            res = &elem;
        }
    }
    if( res != nullptr ) {
        return *res;
    }
    static const city invalid_city;
    return invalid_city;
}

const city &overmap::get_invalid_city() const
{
    static const city invalid_city;
    return invalid_city;
}

tripoint_om_omt overmap::find_random_omt( const std::pair<std::string, ot_match_type> &target,
        std::optional<city> target_city ) const
{
    const bool check_nearest_city = target_city.has_value();
    std::vector<tripoint_om_omt> valid;
    for( int i = 0; i < OMAPX; i++ ) {
        for( int j = 0; j < OMAPY; j++ ) {
            for( int k = -OVERMAP_DEPTH; k <= OVERMAP_HEIGHT; k++ ) {
                const tripoint_om_omt p( i, j, k );
                if( check_ot( target.first, target.second, p ) &&
                    ( !check_nearest_city || get_nearest_city( p ) == *target_city ) ) {
                    valid.push_back( p );
                }
            }
        }
    }
    return random_entry( world(), valid, tripoint_om_omt::invalid );
}

void overmap::clear_overmap_special_placements()
{
    overmap_special_placements.clear();
    safe_at_worldgen.clear();
    if( gen_scratch_ != nullptr ) {
        gen_scratch_->placed_special_ids.clear();
        gen_scratch_->placed_specials_valid = true;
        gen_scratch_->rebuild_safe_worldgen( safe_at_worldgen );
    }
    mapgen_args_index.clear();
    mapgen_arg_storage.clear();
    omt_stack_arguments_map.clear();
    pp_decisions_index.clear();
    pp_decision_storage.clear();
    joins_used.clear();
    mark_static_meta_dirty();
}

void overmap::release_special_tile( const tripoint_om_omt &p )
{
    overmap_special_placements.erase( p );
    if( gen_scratch_ != nullptr ) {
        gen_scratch_->placed_specials_valid = false;
    }
    mapgen_args_index.erase( p );
    pp_decisions_index.erase( p );
    safe_at_worldgen.erase( p );
    if( gen_scratch_ != nullptr ) {
        gen_scratch_->rebuild_safe_worldgen( safe_at_worldgen );
    }
    for( const cube_direction dir : all_enum_values<cube_direction>() ) {
        joins_used.erase( om_pos_dir{ p, dir } );
    }
    mark_static_meta_dirty();
}

void overmap::release_orphaned_special_metadata()
{
    bool changed = false;
    for( auto it = mapgen_args_index.begin(); it != mapgen_args_index.end(); ) {
        if( !overmap_special_placements.count( it->first ) ) {
            it = mapgen_args_index.erase( it );
            changed = true;
        } else {
            ++it;
        }
    }
    for( auto it = pp_decisions_index.begin(); it != pp_decisions_index.end(); ) {
        if( !overmap_special_placements.count( it->first ) ) {
            it = pp_decisions_index.erase( it );
            changed = true;
        } else {
            ++it;
        }
    }
    bool safe_changed = false;
    for( auto it = safe_at_worldgen.begin(); it != safe_at_worldgen.end(); ) {
        if( !overmap_special_placements.count( *it ) ) {
            it = safe_at_worldgen.erase( it );
            safe_changed = true;
        } else {
            ++it;
        }
    }
    if( safe_changed && gen_scratch_ != nullptr ) {
        gen_scratch_->rebuild_safe_worldgen( safe_at_worldgen );
    }
    for( auto it = joins_used.begin(); it != joins_used.end(); ) {
        if( !overmap_special_placements.count( it->first.p ) ) {
            it = joins_used.erase( it );
            changed = true;
        } else {
            ++it;
        }
    }
    if( changed ) {
        mark_static_meta_dirty();
    }
}

void overmap::clear_connections_out()
{
    connections_out.clear();
}

bool overmap::check_ot( const std::string &otype, ot_match_type match_type,
                        const tripoint_om_omt &p ) const
{
    /// TODO: this check should be done by the caller. Probably.
    if( !inbounds( p ) ) {
        return false;
    }
    const oter_id &oter = ter( p );
    if( is_ot_match( otype, oter, match_type ) ) {
        return true;
    }
    if( p.z() == 0 && match_type != ot_match_type::exact &&
        north_america::active( world() ) && !overmap_special_placements.count( p ) ) {
        const oter_id base = north_america::canonical_wilderness_terrain( oter );
        return base != oter && base.is_valid() && is_ot_match( otype, base, match_type );
    }
    return false;
}

bool overmap::check_overmap_special_type( const overmap_special_id &id,
        const tripoint_om_omt &location ) const
{
    // Try and find the special associated with this location.
    auto found_id = overmap_special_placements.find( location );

    // There was no special here, so bail.
    if( found_id == overmap_special_placements.end() ) {
        return false;
    }

    // Return whether the found special was a match with our requested id.
    return found_id->second == id;
}

std::optional<overmap_special_id> overmap::overmap_special_at( const tripoint_om_omt &p ) const
{
    auto it = overmap_special_placements.find( p );

    if( it == overmap_special_placements.end() ) {
        return std::nullopt;
    }

    return it->second;
}

bool overmap::is_river_node( const point_om_omt &p ) const
{
    return !!get_river_node_at( p );
}

const overmap_river_node *overmap::get_river_node_at( const point_om_omt &p ) const
{
    for( const overmap_river_node &n : rivers ) {
        if( n.river_start == p || n.river_end == p ) {
            return &n;
        }
    }
    return nullptr;
}

point_abs_omt overmap::global_base_point() const
{
    return project_to<coords::omt>( loc );
}

bool overmap::is_omt_generated( const tripoint_om_omt &loc ) const
{
    if( !inbounds( loc ) ) {
        return false;
    }

    // Location is local to this overmap, but we need global submap coordinates
    // for the mapbuffer lookup.
    tripoint_abs_sm global_sm_loc =
        project_to<coords::sm>( project_combine( pos(), loc ) );

    mapbuffer *const mb = world() != nullptr ? world()->submaps() : nullptr;
    return mb != nullptr && mb->submap_exists( global_sm_loc );
}
