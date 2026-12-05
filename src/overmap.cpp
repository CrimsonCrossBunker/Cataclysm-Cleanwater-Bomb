#include "cube_direction.h" // IWYU pragma: associated
#include "omdata.h" // IWYU pragma: associated
#include "overmap.h" // IWYU pragma: associated
#include "domains/character/char_movement_ops.h"
#include "domains/game/world_ops.h"
#include "domains/worldgen/overmap_internal.h"
#include "game.h"
#include "localized_comparator.h"
#include "overmap_ui.h"
#include "sim/world/world_runtime.h"
#include "uistate.h"
#include "weather_gen.h"
#include "weather_type.h"

template struct pos_dir<tripoint_om_omt>;
template struct pos_dir<tripoint_rel_omt>;

////////////////
static oter_id ot_null;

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

// STEP3-LEGACY-WRAPPER (LF-ONLY)
overmap::overmap( const point_abs_om &p ) : overmap( *g->runtime().overmaps(), p )
{
}

overmap::~overmap() = default;

oter_id overmap::get_default_terrain( int z ) const
{
    return settings->default_oter[OVERMAP_DEPTH + z].id();
}

// underlying bitset default constructs to all 0.
static map_data_summary impassable_omt{};
static map_data_summary passable_omt{ ~impassable_omt.passable, true };

void overmap::init_layers()
{
    for( int k = 0; k < OVERMAP_LAYERS; ++k ) {
        const oter_id tid = get_default_terrain( k - OVERMAP_DEPTH );
        map_layer &l = layer[k];
        l.terrain.fill( tid );
        l.visible.fill( om_vision_level::unseen );
        l.explored.fill( false );
        // Verify this isn't copying!
        l.map_cache.fill( std::shared_ptr<map_data_summary> { std::shared_ptr<void>(), &passable_omt } );
    }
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
    }
    // TODO: maaaaybe this can be set after underlying map data has been changed? IDK.
    set_passable( project_combine( loc, p ), id->get_type_id()->default_map_data );
    current_oter = id;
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
    return it->second;
}

std::vector<pp_resolved_generator> *overmap::pp_decisions( const tripoint_om_omt &p )
{
    auto it = pp_decisions_index.find( p );
    if( it == pp_decisions_index.end() ) {
        return nullptr;
    }
    return it->second;
}

std::string *overmap::join_used_at( const om_pos_dir &p )
{
    auto it = joins_used.find( p );
    if( it == joins_used.end() ) {
        return nullptr;
    }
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

    add_extra_note( p );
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
    return hordes.entity_at( p ) == nullptr;
}

std::shared_ptr<map_data_summary> overmap::get_omt_summary( const tripoint_om_omt &p )
{
    std::shared_ptr<map_data_summary> &ptr = layer[p.z() +
        OVERMAP_DEPTH].map_cache[p.xy()];
    if( !ptr ) {
        // Oh no we aren't populated???
        // Promote to error later.
        return std::shared_ptr<map_data_summary>();
    }
    return ptr;
}

void overmap::set_passable( const tripoint_om_ms &p, bool new_passable )
{
    point_om_omt omt_origin;
    tripoint_omt_ms index;
    std::tie( omt_origin, index ) = project_remain<coords::omt>( p );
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
}

// For internal use only, just overwrite the pointer.
void overmap::set_passable( const tripoint_abs_omt &p,
                            std::shared_ptr<map_data_summary> new_passable )
{
    point_abs_om overmap_coord;
    tripoint_om_omt omt_coord;
    std::tie( overmap_coord, omt_coord ) = project_remain<coords::om>( p );
    if( overmap_coord != loc ) {
        return;
    }
    layer[omt_coord.z() + OVERMAP_DEPTH].map_cache[omt_coord.xy()] = std::move( new_passable );
}

void overmap::set_passable( const tripoint_abs_omt &p,
                            string_id<map_data_summary> new_passable )
{
    point_abs_om overmap_coord;
    tripoint_om_omt omt_coord;
    std::tie( overmap_coord, omt_coord ) = project_remain<coords::om>( p );
    if( overmap_coord != loc ) {
        return;
    }
    std::shared_ptr<map_data_summary> &ptr = layer[omt_coord.z() +
        OVERMAP_DEPTH].map_cache[omt_coord.xy()];
    // overmap pinky promises to never write to this map_data_summary.
    // This is enforced by all writes to map_cache[] checking for placeholder == true.
    // If so, we CoW to a new map_data_summary then edit that.
    ptr = std::const_pointer_cast<map_data_summary>( map_data_placeholders::get_ptr(
            new_passable ) );
}

void overmap::set_passable( const tripoint_abs_omt &p, const std::bitset<24 * 24> &new_passable )
{
    point_abs_om overmap_coord;
    tripoint_om_omt omt_coord;
    std::tie( overmap_coord, omt_coord ) = project_remain<coords::om>( p );
    if( overmap_coord != loc ) {
        return;
    }
    std::shared_ptr<map_data_summary> &ptr = layer[omt_coord.z() +
        OVERMAP_DEPTH].map_cache[omt_coord.xy()];
    if( !ptr ) {
        // Oh no we aren't populated???
        // Promote to error later.
        return;
    }
    ptr = std::make_shared<map_data_summary>( new_passable );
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
    static city invalid_city;
    return invalid_city;
}

const city &overmap::get_invalid_city() const
{
    static city invalid_city;
    return invalid_city;
}

tripoint_om_omt overmap::find_random_omt( const std::pair<std::string, ot_match_type> &target,
        std::optional<city> target_city, bool outskirts ) const
{
    const auto abs_origin = project_to<coords::omt>( pos() );
    const bool atlas = outskirts && north_america::active( world() );
    const bool check_nearest_city = target_city.has_value();
    std::vector<tripoint_om_omt> valid;
    for( int i = 0; i < OMAPX; i++ ) {
        for( int j = 0; j < OMAPY; j++ ) {
            const point raw( i, j );
            if( ( atlas && north_america::in_urban_footprint( abs_origin + raw ) ) ||
            ( outskirts && std::any_of( cities.begin(), cities.end(), [&]( const city & c ) {
            return square_dist( c.pos.raw(), raw ) < c.size + 12;
            } ) ) ) {
                continue;
            }
            for( int k = -OVERMAP_DEPTH; k <= OVERMAP_HEIGHT; k++ ) {
                const tripoint_om_omt p( i, j, k );
                if( is_ot_match( target.first, ter( p ), target.second ) &&
                    ( !check_nearest_city || get_nearest_city( p ) == *target_city ) ) {
                    valid.push_back( p );
                }
            }
        }
    }
    return random_entry( world(),  valid, tripoint_om_omt::invalid );
}

void overmap::clear_overmap_special_placements()
{
    overmap_special_placements.clear();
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
    return is_ot_match( otype, oter, match_type );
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

namespace
{

const oter_str_id oter_forest_disp( "forest" );
const oter_str_id oter_unexplored_disp( "unexplored" );
const oter_type_str_id oter_type_forest_trail_disp( "forest_trail" );
const trait_id trait_DEBUG_CLAIRVOYANCE_disp( "DEBUG_CLAIRVOYANCE" );

bool get_scent_glyph( const ccb::sim::WorldRuntime &rt, const tripoint_abs_omt &pos,
                      nc_color &ter_color, std::string &ter_sym )
{
    if( rt.overmaps() == nullptr ) {
        return false;
    }
    scent_trace possible_scent = rt.overmaps()->scent_at( pos );
    if( possible_scent.creation_time != calendar::before_time_starts ) {
        color_manager &color_list = get_all_colors();
        int i = 0;
        time_duration scent_age = calendar::now( rt ) - possible_scent.creation_time;
        while( i < num_colors && scent_age > 0_turns ) {
            i++;
            scent_age /= 10;
        }
        ter_color = color_list.get( static_cast<color_id>( i ) );
        int scent_strength = possible_scent.initial_strength;
        char c = '0';
        while( c <= '9' && scent_strength > 0 ) {
            c++;
            scent_strength /= 10;
        }
        ter_sym = std::string( 1, c );
        return true;
    }
    return false;
}

std::pair<std::string, nc_color> oter_horde_symbol_and_color( const int horde_size )
{
    if( horde_size < 5 ) {
        return { "z", c_light_green };
    } else if( horde_size < 13 ) {
        return { "Z", c_light_green };
    } else if( horde_size < 27 ) {
        return { "z", c_green };
    } else if( horde_size < 47 ) {
        return { "Z", c_green };
    } else if( horde_size < 73 ) {
        return { "z", c_yellow };
    } else if( horde_size < 106 ) {
        return { "Z", c_yellow };
    } else if( horde_size < 147 ) {
        return { "z", c_light_red };
    } else if( horde_size < 195 ) {
        return { "Z", c_light_red };
    } else if( horde_size < 251 ) {
        return { "z", c_red };
    }
    return { "Z", c_red };
}

} // namespace

namespace overmap_ui
{

// {note symbol, note color, offset to text}
std::tuple<char, nc_color, size_t> get_note_display_info( std::string_view note )
{
    std::tuple<char, nc_color, size_t> result {'N', c_yellow, 0};
    bool set_color  = false;
    bool set_symbol = false;

    size_t pos = 0;
    for( int i = 0; i < 2; ++i ) {
        pos = note.find_first_not_of( " :;", pos, 3 );
        if( pos == std::string::npos ) {
            return result;
        }

        const size_t end = note.find_first_of( " :;", pos, 3 );
        if( end == std::string::npos ) {
            return result;
        }

        if( !set_symbol && note[end] == ':' ) {
            std::get<0>( result ) = note[end - 1];
            std::get<2>( result ) = end + 1;
            set_symbol = true;
        } else if( !set_color && note[end] == ';' ) {
            std::get<1>( result ) = get_note_color( note.substr( pos, end - pos ) );
            std::get<2>( result ) = end + 1;
            set_color = true;
        }

        pos = end + 1;
    }

    return result;
}

weather_type_id get_weather_at_point( ccb::sim::WorldRuntime *const rt,
                                       const tripoint_abs_omt &pos )
{
    if( rt == nullptr || rt->overmaps() == nullptr ) {
        return WEATHER_NULL;
    }
    const time_point now = calendar::now( rt );
    const tripoint_abs_ms abs_ms_pos = project_to<coords::ms>( pos );
    const weather_generator_id &wgen = rt->overmaps()->get_settings( pos ).weather;
    return wgen->get_weather_conditions( rt, abs_ms_pos, now,
                                         ccb::domains::game::get_seed( *rt ) );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
weather_type_id get_weather_at_point( const tripoint_abs_omt &pos )
{
    // Weather calculation is a bit expensive, so it's cached here.
    static std::map<tripoint_abs_omt, weather_type_id> weather_cache;
    static time_point last_weather_display = calendar::before_time_starts;
    ccb::sim::WorldRuntime *const rt = g != nullptr ? &g->runtime() : nullptr;
    const time_point now = calendar::now( rt );
    if( last_weather_display != now ) {
        last_weather_display = now;
        weather_cache.clear();
    }
    auto iter = weather_cache.find( pos );
    if( iter == weather_cache.end() ) {
        if( rt == nullptr || rt->overmaps() == nullptr ) {
            return WEATHER_NULL;
        }
        iter = weather_cache.insert( std::make_pair( pos,
                                     get_weather_at_point( rt, pos ) ) ).first;
    }
    return iter->second;
}

bool get_and_assign_los( int &los, avatar &player_character, const tripoint_abs_omt &omp,
                         const int &sight_points )
{
    if( los == -1 ) {
        los = ccb::domains::character::overmap_los( player_character, omp, sight_points );
    }
    return los;
}

} // namespace overmap_ui

oter_vision::blended_omt oter_vision::get_blended_omt_info( overmapbuffer &omb,
        const tripoint_abs_omt &omp, om_vision_level vision )
{
    std::vector<std::pair<oter_id, om_vision_level>> neighbors;
    const auto add_to_neighbors = [&omb, &vision, &neighbors, &omp]( const tripoint_abs_omt & next ) {
        if( next == omp ) {
            return;
        }
        om_vision_level local_vision = omb.seen( next );
        if( local_vision == om_vision_level::unseen ) {
            return;
        }
        oter_id ter = omb.ter( next );
        if( ter->blends_adjacent( vision ) ) {
            return;
        }
        neighbors.emplace_back( ter, vision );
    };
    for( const tripoint_abs_omt &next : tripoint_range<tripoint_abs_omt>( omp + point::north_west,
            omp + point::south_east ) ) {
        add_to_neighbors( next );
    }
    if( neighbors.empty() ) {
        for( const tripoint_abs_omt &next : tripoint_range<tripoint_abs_omt>( omp + point( -2, -2 ),
                omp + point( 2, 2 ) ) ) {
            add_to_neighbors( next );
        }
    }
    if( neighbors.empty() ) {
        oter_vision::blended_omt ret;
        ret.id = oter_unexplored_disp;
        ret.sym = oter_unexplored_disp->get_symbol( om_vision_level::full );
        ret.color = oter_unexplored_disp->get_color( om_vision_level::full );
        ret.name = oter_unexplored_disp->get_name( om_vision_level::full );
        return ret;
    }
    std::vector<std::pair<size_t, int>> counts;
    for( size_t i = 0; i < neighbors.size(); ++i ) {
        const auto refers_to_same = [i, &neighbors]( const std::pair<size_t, int> &entry ) {
            return neighbors[entry.first] == neighbors[i];
        };
        auto it = std::find_if( counts.begin(), counts.end(), refers_to_same );
        if( it == counts.end() ) {
            counts.emplace_back( i, 1 );
            continue;
        }
        it->second += 1;
    }
    const auto sort_counts = [&neighbors]( const std::pair<size_t, int> &l,
    const std::pair<size_t, int> &r ) {
        if( l.second != r.second ) {
            return l.second > r.second;
        }
        const std::pair<oter_id, om_vision_level> left = neighbors[l.first];
        const std::pair<oter_id, om_vision_level> right = neighbors[r.first];
        return localized_compare( left.first->get_name( left.second ),
                                  right.first->get_name( right.second ) );
    };
    std::sort( counts.begin(), counts.end(), sort_counts );
    oter_vision::blended_omt ret;
    size_t idx = counts[0].first;
    ret.id = neighbors[idx].first;
    ret.sym = ret.id->get_symbol( neighbors[idx].second );
    ret.color = ret.id->get_color( neighbors[idx].second );
    ret.name = ret.id->get_name( neighbors[idx].second );
    return ret;
}

std::pair<std::string, nc_color> oter_display_lru::get_symbol_and_color( const oter_id &cur_ter,
        om_vision_level vision )
{
    std::pair<std::string, nc_color> ret = {"?", c_red};
    oter_t const *info = nullptr;
    for( const auto &c : cache ) {
        if( c.first == cur_ter ) {
            info = c.second;
            break;
        }
    }
    if( !info ) {
        info = &cur_ter.obj();
        cache[cache_next] = std::make_pair( cur_ter, info );
        cache_next = ( cache_next + 1 ) % cache_size;
    }
    if( info ) {
        ret.second = info->get_color( vision, uistate.overmap_show_land_use_codes );
        ret.first = info->get_symbol( vision, uistate.overmap_show_land_use_codes );
    }
    return ret;
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
oter_vision::blended_omt oter_vision::get_blended_omt_info( const tripoint_abs_omt &omp,
        om_vision_level vision )
{
    return get_blended_omt_info( *g->runtime().overmaps(), omp, vision );
}

std::pair<std::string, nc_color> oter_symbol_and_color( ccb::sim::WorldRuntime &rt,
        const tripoint_abs_omt &omp, oter_display_args &args, const oter_display_options &opts,
        oter_display_lru *lru )
{
    std::pair<std::string, nc_color> ret;
    overmapbuffer &omb = *rt.overmaps();

    oter_id cur_ter = oter_str_id::NULL_ID();
    avatar &player_character = rt.u();
    std::vector<point_abs_omt> plist;
    const bool blink = opts.blink || ccb::domains::game::overmap_only_auto_travel( rt );

    if( blink && !opts.mission_inbounds && opts.mission_target ) {
        plist = line_to( opts.center.xy(), opts.mission_target->xy() );
    }

    if( args.vision != om_vision_level::unseen ) {
        cur_ter = omb.ter( omp );
    }

    const bool debug_horde = uistate.overmap_debug_mongroup ||
                             player_character.has_trait( trait_DEBUG_CLAIRVOYANCE_disp );
    const bool can_see_horde = overmap_ui::get_and_assign_los( args.los, player_character, omp,
        opts.sight_points ) || debug_horde ;
    const bool show_hordes = blink && opts.showhordes && can_see_horde;
    const int horde_size = show_hordes ? omb.get_horde_size( omp,
        horde_map_flavors::active | horde_map_flavors::idle ) : 0;

    if( blink && opts.show_pc && !opts.hilite_pc && omp == player_character.pos_abs_omt() ) {
        ret.second = player_character.symbol_color();
        ret.first = "@";
    } else if( opts.show_weather && ( uistate.overmap_debug_weather ||
                                      overmap_ui::get_and_assign_los( args.los_sky, player_character, omp, opts.sight_points * 2 ) ) ) {
        const weather_type_id type = overmap_ui::get_weather_at_point( &rt, omp );
        ret.second = type->map_color;
        ret.first = type->get_symbol();
    } else if( opts.debug_scent && get_scent_glyph( rt, omp, ret.second, ret.first ) ) {
        // get_scent_glyph has changed ret.second and ret.first if omp has a scent
    } else if( blink &&
               ccb::domains::game::overmap_distance_limit_line( rt, omp ) ) {
        ret.second = c_light_red;
        ret.first = "X";
    } else if( blink && omb.is_marked_dangerous( omp ) ) {
        ret.second = c_red;
        ret.first = "X";
    } else if( ( blink || opts.hilite_mission ) && opts.mission_inbounds && opts.mission_target &&
               ( !opts.hilite_mission || omp.z() != opts.mission_target->z() ) &&
               omp.xy() == opts.mission_target->xy() ) {
        ret.second = c_red;
        ret.first = "*";
        if( opts.mission_target->z() > opts.center.z() ) {
            ret.first = "^";
        } else if( opts.mission_target->z() < opts.center.z() ) {
            ret.first = "v";
        }
    } else if( !opts.mission_inbounds && !opts.drawn_mission && args.edge_tile &&
               std::find( plist.begin(), plist.end(), omp.xy() ) != plist.end() ) {
        ret.first = "*";
        ret.second = c_red;
        opts.drawn_mission = true;
    } else if( blink && uistate.overmap_show_map_notes && omb.has_note( omp ) ) {
        std::tie( ret.first, ret.second,
                  std::ignore ) = overmap_ui::get_note_display_info( omb.note( omp ) );
    } else if( args.vision == om_vision_level::unseen ) {
        ret.second = oter_unexplored_disp.obj().get_color( om_vision_level::full );
        ret.first = oter_unexplored_disp.obj().get_symbol( om_vision_level::full );
    } else if( blink && opts.npc_color.count( omp ) != 0 ) {
        ret.second = opts.npc_color.at( omp ).color;
        ret.first = "@";
    } else if( blink && opts.player_path_route.find( omp.xy() ) != opts.player_path_route.end() ) {
        ret.second = c_blue;
        const int player_path_z = opts.player_path_route.at( omp.xy() );
        ret.first = player_path_z == omp.z() ? "!" : ( player_path_z > omp.z() ? "^" : "v" );
    } else if( blink && opts.npc_path_route.find( omp ) != opts.npc_path_route.end() ) {
        ret.second = c_red;
        ret.first = "!";
    } else if( blink && opts.show_map_revealed &&
               player_character.progression().map_revealed_omts.find( omp ) != player_character.progression().map_revealed_omts.end() ) {
        ret.second = c_magenta;
        ret.first = "&";
    } else if( horde_size >= HORDE_VISIBILITY_SIZE ) {
        ret = oter_horde_symbol_and_color( horde_size );
    } else if( blink && omb.has_vehicle( omp ) ) {
        ret.second = c_cyan;
        ret.first = omb.get_vehicle_ter_sym( omp );
    } else if( !opts.sZoneName.empty() && opts.tripointZone.xy() == omp.xy() ) {
        ret.second = c_yellow;
        ret.first = "Z";
    } else if( cur_ter->blends_adjacent( args.vision ) ) {
        oter_vision::blended_omt here = oter_vision::get_blended_omt_info( omb, omp, args.vision );
        ret.first = here.sym;
        ret.second = here.color;
    } else if( !uistate.overmap_show_forest_trails && cur_ter &&
               ( cur_ter->get_type_id() == oter_type_forest_trail_disp ) ) {
        ret = lru ? lru->get_symbol_and_color( oter_forest_disp.id(),
        args.vision ) : std::pair<std::string, nc_color> {
            oter_forest_disp->get_symbol( args.vision, uistate.overmap_show_land_use_codes ),
            oter_forest_disp->get_color( args.vision, uistate.overmap_show_land_use_codes )
        };
        if( opts.show_explored && omb.is_explored( omp ) ) {
            ret.second = c_dark_gray;
        }
    } else {
        ret = lru ? lru->get_symbol_and_color( cur_ter, args.vision ) : std::pair<std::string, nc_color> {
            cur_ter->get_symbol( args.vision, uistate.overmap_show_land_use_codes ),
            cur_ter->get_color( args.vision, uistate.overmap_show_land_use_codes )
        };
        if( opts.show_explored && omb.is_explored( omp ) ) {
            ret.second = c_dark_gray;
        }
    }

    if( opts.hilite_mission && opts.mission_target && *opts.mission_target == omp ) {
        ret.second = red_background( ret.second );
    }
    if( opts.hilite_pc && opts.show_pc && opts.center.xy() == omp.xy() ) {
        ret.second = hilite( ret.second );
    }

    return ret;
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::pair<std::string, nc_color> oter_symbol_and_color( const tripoint_abs_omt &omp,
        oter_display_args &args, const oter_display_options &opts, oter_display_lru *lru )
{
    return oter_symbol_and_color( g->runtime(), omp, args, opts, lru );
}
