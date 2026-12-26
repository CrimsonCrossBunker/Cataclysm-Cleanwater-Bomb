#include "domains/worldgen/mapgen_internal.h"
#include "sim/session/viewport_presentation_port.h"

#include <algorithm>
#include <chrono>
#include <climits>
#include <cstdlib>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/cata_assert.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/generic_factory.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/map/map_extras.h"
#include "domains/worldgen/mapgen_functions.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/weighted_list.h"

namespace
{

class mapgen_basic_container
{
    private:
        std::vector<std::shared_ptr<mapgen_function>> mapgens_;
        std::vector<std::shared_ptr<mapgen_function>> mapgens_to_recalc_;
        weighted_int_list<std::shared_ptr<mapgen_function>> weights_;

    public:
        int add( const std::shared_ptr<mapgen_function> &ptr ) {
            cata_assert( ptr );
            if( std::find( mapgens_.begin(), mapgens_.end(), ptr ) != mapgens_.end() ) {
                debugmsg( "Adding duplicate mapgen to container!" );
            }
            mapgens_.push_back( ptr );
            return mapgens_.size() - 1;
        }
        bool generate( mapgendata &dat, const int hardcoded_weight ) {
            ccb::sim::WorldRuntime *const wr = dat.m.world();
            for( const std::shared_ptr<mapgen_function> &ptr : mapgens_to_recalc_ ) {
                dialogue d( ( wr != nullptr && wr->primary_avatar() != nullptr ) ?
                            talker::create( wr->primary_avatar() ) : std::make_unique<talker>(),
                            std::make_unique<talker>() );
                d.bind_world( wr );
                int const weight = ptr->weight.evaluate( d );
                if( weight >= 1 ) {
                    weights_.add_or_replace( ptr, weight );
                } else {
                    weights_.remove( ptr );
                }
            }

            if( hardcoded_weight > 0 &&
                ccb::sim::random::range( dat.m.world(),  1,
                                         weights_.get_weight() + hardcoded_weight ) > weights_.get_weight() ) {
                return false;
            }
            const std::shared_ptr<mapgen_function> *const ptr = weights_.pick( ccb::sim::random::bits(
                        dat.m.world() ) );
            if( !ptr ) {
                return false;
            }
            cata_assert( *ptr );
            ( *ptr )->generate( dat );
            return true;
        }
        void setup() {
            for( const std::shared_ptr<mapgen_function> &ptr : mapgens_ ) {
                if( ptr->weight.is_constant() ) {
                    int const weight = ptr->weight.constant();
                    if( weight < 1 ) {
                        continue;
                    }
                    weights_.add( ptr, weight );
                } else {
                    mapgens_to_recalc_.push_back( ptr );
                }

                ptr->setup();
            }
            mapgens_.clear();
        }
        void finalize_parameters() {
            for( auto &mapgen_function_ptr : weights_ ) {
                mapgen_function_ptr.first->finalize_parameters();
            }
        }
        void check_consistency(
            ccb::internal::mapgen_split::mapgen_check_cache *active_cache = nullptr ) const {
            for( const auto &mapgen_function_ptr : weights_ ) {
                mapgen_function_ptr.first->check_with_cache( active_cache );
            }
        }
        void check_consistency_with( const oter_t &ter ) const {
            for( const auto &mapgen_function_ptr : weights_ ) {
                mapgen_function_ptr.first->check_consistent_with( ter );
            }
        }

        mapgen_parameters get_mapgen_params( mapgen_parameter_scope scope,
                                             const std::string &context ) const {
            mapgen_parameters result;
            for( const std::pair<std::shared_ptr<mapgen_function>, int> &p : weights_ ) {
                result.check_and_merge( p.first->get_mapgen_params( scope ), context );
            }
            return result;
        }
};

class mapgen_factory
{
    private:
        std::map<std::string, mapgen_basic_container> mapgens_;

        static std::set<std::string> get_usages( const ccb::sim::WorldRuntime *const rt ) {
            std::set<std::string> result;
            for( const oter_t &elem : overmap_terrains::get_all() ) {
                result.insert( elem.get_mapgen_id() );
                result.insert( elem.id.str() );
            }
            for( const map_extra &elem : MapExtras::mapExtraFactory().get_all() ) {
                if( elem.generator_method == map_extra_method::mapgen ) {
                    result.insert( elem.generator_id );
                }
            }
            const std::vector<std::string> candidates( result.begin(), result.end() );
            const std::vector<std::string> script_usages =
                ccb::sim::scripting::domain_script_port( rt )
                .collect_native_mapgen_factory_usages( candidates );
            result.insert( script_usages.begin(), script_usages.end() );
            return result;
        }

    public:
        void reset() {
            mapgens_.clear();
        }
        void setup() {
            for( std::pair<const std::string, mapgen_basic_container> &omw : mapgens_ ) {
                omw.second.setup();
                ccb::sim::session::pump_input_events();
            }
            mapgens_.erase( "null" );
        }
        void finalize_parameters() {
            for( std::pair<const std::string, mapgen_basic_container> &omw : mapgens_ ) {
                omw.second.finalize_parameters();
            }
        }
        void check_consistency(
            const ccb::sim::WorldRuntime *const rt,
            ccb::internal::mapgen_split::mapgen_check_cache *active_cache = nullptr ) const {
            const std::set<std::string> usages = get_usages( rt );
            for( const std::pair<const std::string, mapgen_basic_container> &omw : mapgens_ ) {
                omw.second.check_consistency( active_cache );
                if( usages.count( omw.first ) == 0 ) {
                    debugmsg( "Mapgen %s is not used by anything!", omw.first );
                }
            }
        }
        bool has( const std::string &key ) const {
            return mapgens_.count( key ) != 0;
        }
        const mapgen_basic_container *find( const std::string &key ) const {
            auto it = mapgens_.find( key );
            if( it == mapgens_.end() ) {
                return nullptr;
            } else {
                return &it->second;
            }
        }
        int add( const std::string &key, const std::shared_ptr<mapgen_function> &ptr ) {
            return mapgens_[key].add( ptr );
        }
        bool generate( mapgendata &dat, const std::string &key, const int hardcoded_weight = 0 ) {
            const auto iter = mapgens_.find( key );
            if( iter == mapgens_.end() ) {
                return false;
            }
            return iter->second.generate( dat, hardcoded_weight );
        }

        mapgen_parameters get_map_special_params( const std::string &key ) const {
            const auto iter = mapgens_.find( key );
            if( iter == mapgens_.end() ) {
                return mapgen_parameters();
            }
            return iter->second.get_mapgen_params( mapgen_parameter_scope::overmap_special,
                                                   // NOLINTNEXTLINE(cata-translate-string-literal)
                                                   string_format( "map special %s", key ) );
        }
};

mapgen_factory oter_mapgen;

void load_nested_mapgen( JsonObject &&jio, const nested_mapgen_id &id_base )
{
    if( jio.has_object( "object" ) ) {
        int weight = jio.get_int( "weight", 1000 );
        JsonObject jo = jio.get_object( "object" );
        nested_mapgens[id_base].add(
            std::make_shared<mapgen_function_json_nested>(
                std::move( jo ), "nested mapgen " + id_base.str() ),
            weight );
    } else {
        debugmsg( "Nested mapgen: Invalid mapgen function (missing \"object\" object)", id_base.c_str() );
    }
}

void load_update_mapgen( JsonObject &&jio, const update_mapgen_id &id_base )
{
    if( jio.has_object( "object" ) ) {
        JsonObject jo = jio.get_object( "object" );
        update_mapgens[id_base].add(
            std::make_unique<update_mapgen_function_json>(
                std::move( jo ), "update mapgen " + id_base.str() ) );
    } else {
        debugmsg( "Update mapgen: Invalid mapgen function (missing \"object\" object)",
                  id_base.c_str() );
    }
}

} // namespace

std::map<nested_mapgen_id, nested_mapgen> nested_mapgens;
std::map<update_mapgen_id, update_mapgen> update_mapgens;

template<>
bool string_id<nested_mapgen>::is_valid() const
{
    return str() == "null" || nested_mapgens.find( *this ) != nested_mapgens.end();
}

template<>
const nested_mapgen &string_id<nested_mapgen>::obj() const
{
    auto it = nested_mapgens.find( *this );
    if( it == nested_mapgens.end() ) {
        debugmsg( "Using invalid nested_mapgen_id %s", str() );
        static const nested_mapgen null_mapgen;
        return null_mapgen;
    }
    return it->second;
}

template<>
bool string_id<update_mapgen>::is_valid() const
{
    return str() == "null" || update_mapgens.find( *this ) != update_mapgens.end();
}

template<>
const update_mapgen &string_id<update_mapgen>::obj() const
{
    auto it = update_mapgens.find( *this );
    if( it == update_mapgens.end() ) {
        debugmsg( "Using invalid nested_mapgen_id %s", str() );
        static const update_mapgen null_mapgen;
        return null_mapgen;
    }
    return it->second;
}

std::unordered_set<point_rel_ms> nested_mapgen::all_placement_coords() const
{
    std::unordered_set<point_rel_ms> result;
    for( const std::pair<std::shared_ptr<mapgen_function_json_nested>, int> &o : funcs_ ) {
        o.first->add_placement_coords_to( result );
    }
    return result;
}

void nested_mapgen::add( const std::shared_ptr<mapgen_function_json_nested> &p, int weight )
{
    funcs_.add( p, weight );
}

void nested_mapgen::remove( const std::shared_ptr<mapgen_function_json_nested> &p )
{
    funcs_.remove( p );
}

void update_mapgen::add( std::unique_ptr<update_mapgen_function_json> &&p )
{
    funcs_.push_back( std::move( p ) );
}

void update_mapgen::remove( const update_mapgen_function_json *p )
{
    const auto found = std::find_if( funcs_.begin(), funcs_.end(),
    [p]( const auto & entry ) {
        return entry.get() == p;
    } );
    if( found != funcs_.end() ) {
        funcs_.erase( found );
    }
}

void calculate_mapgen_weights()
{
    static const bool profile_startup = std::getenv( "CCB_STARTUP_PROFILE" ) != nullptr;
    using clock = std::chrono::steady_clock;
    const auto elapsed_since = []( const clock::time_point t ) {
        return std::chrono::duration<double, std::milli>( clock::now() - t ).count();
    };
    const clock::time_point t_oter = profile_startup ? clock::now() : clock::time_point{};
    oter_mapgen.setup();
    const double ms_oter = profile_startup ? elapsed_since( t_oter ) : 0.0;

    const clock::time_point t_nested = profile_startup ? clock::now() : clock::time_point{};
    for( auto &pr : nested_mapgens ) {
        for( const std::pair<std::shared_ptr<mapgen_function_json_nested>, int> &ptr :
             pr.second.funcs() ) {
            ptr.first->setup();
            ccb::sim::session::pump_input_events();
        }
    }
    const double ms_nested = profile_startup ? elapsed_since( t_nested ) : 0.0;

    const clock::time_point t_update = profile_startup ? clock::now() : clock::time_point{};
    for( auto &pr : update_mapgens ) {
        for( const auto &ptr : pr.second.funcs() ) {
            ptr->setup();
            ccb::sim::session::pump_input_events();
        }
    }
    const double ms_update = profile_startup ? elapsed_since( t_update ) : 0.0;

    const clock::time_point t_params = profile_startup ? clock::now() : clock::time_point{};
    oter_mapgen.finalize_parameters();
    for( auto &pr : nested_mapgens ) {
        for( const std::pair<std::shared_ptr<mapgen_function_json_nested>, int> &ptr :
             pr.second.funcs() ) {
            ptr.first->finalize_parameters();
            ccb::sim::session::pump_input_events();
        }
    }
    for( auto &pr : update_mapgens ) {
        for( const auto &ptr : pr.second.funcs() ) {
            ptr->finalize_parameters();
            ccb::sim::session::pump_input_events();
        }
    }
    if( profile_startup ) {
        const double ms_params = elapsed_since( t_params );
        DebugLog( D_INFO, D_MAIN )
                << "[startup_profile] Finalizing/Mapgen weights subphases: oter_setup="
                << ms_oter << "ms nested_setup=" << ms_nested << "ms update_setup=" << ms_update
                << "ms finalize_params=" << ms_params << "ms";
    }
}

void check_mapgen_definitions( const ccb::sim::WorldRuntime *const rt )
{
    ccb::internal::mapgen_split::mapgen_check_cache check_cache;
    oter_mapgen.check_consistency( rt, &check_cache );
    for( const auto &oter_definition : nested_mapgens ) {
        for( const auto &mapgen_function_ptr : oter_definition.second.funcs() ) {
            mapgen_function_ptr.first->check( &check_cache );
        }
    }
    for( const auto &oter_definition : update_mapgens ) {
        for( const auto &mapgen_function_ptr : oter_definition.second.funcs() ) {
            mapgen_function_ptr->check( &check_cache );
        }
    }
}


std::shared_ptr<mapgen_function>
load_mapgen_function( const JsonObject &jio, const std::string &id_base,
                      const point_rel_omt &offset,
                      const point_rel_omt &total )
{
    dbl_or_var weight;
    optional( jio, false, "weight", weight, dbl_or_var( 1000 ) );
    if( weight.min.is_constant() && ( weight.min.constant() < 0 ||
                                      weight.min.constant() >= INT_MAX ) ) {
        jio.throw_error_at( "weight", "min value out of bounds (0 - max int)" );
    }
    if( weight.max && weight.max->is_constant() && ( weight.max->constant() < 0 ||
            weight.max->constant() >= INT_MAX ) ) {
        jio.throw_error_at( "weight", "max value out of bounds (0 - max int)" );
    }
    if( jio.has_string( "builtin" ) ) {
        if( const building_gen_pointer ptr = get_mapgen_cfunction( jio.get_string( "builtin" ) ) ) {
            return std::make_shared<mapgen_function_builtin>( ptr, std::move( weight ) );
        } else {
            jio.throw_error_at( "builtin", "function does not exist" );
        }
    } else if( !jio.has_object( "object" ) ) {
        jio.throw_error( R"(mapgen must define key "object" or "builtin")" );
    }
    JsonObject jo = jio.get_object( "object" );
    return std::make_shared<mapgen_function_json>( std::move( jo ), std::move( weight ),
            "mapgen " + id_base, offset, total );
}

void load_and_add_mapgen_function( const JsonObject &jio, const std::string &id_base,
                                   const point_rel_omt &offset, const point_rel_omt &total )
{
    std::shared_ptr<mapgen_function> f = load_mapgen_function( jio, id_base, offset, total );
    if( f ) {
        oter_mapgen.add( id_base, f );
    }
}

namespace
{
void load_om_terrain_array( const JsonObject &jo, const JsonArray &ja,
                            const point_rel_omt &point_one )
{
    if( ja.test_array() ) {
        point_rel_omt offset;
        point_rel_omt total( ja.get_array( 0 ).size(), ja.size() );
        for( JsonArray row_items : ja ) {
            for( const std::string mapgenid : row_items ) {
                load_and_add_mapgen_function( jo, mapgenid, offset, total );
                offset.x()++;
            }
            offset.y()++;
            offset.x() = 0;
        }
        return;
    }
    std::vector<std::string> mapgenid_list;
    for( const std::string line : ja ) {
        mapgenid_list.push_back( line );
    }
    if( mapgenid_list.empty() ) {
        return;
    }
    const std::string mapgenid = mapgenid_list[0];
    const auto mgfunc = load_mapgen_function( jo, mapgenid, point_rel_omt::zero, point_one );
    if( !mgfunc ) {
        return;
    }
    for( const auto &i : mapgenid_list ) {
        oter_mapgen.add( i, mgfunc );
    }
}
} // namespace

void load_mapgen( const JsonObject &jo )
{
    // NOLINTNEXTLINE(cata-use-named-point-constants)
    static constexpr point_rel_omt point_one( 1, 1 );

    if( jo.has_array( "om_terrain" ) ) {
        load_om_terrain_array( jo, jo.get_array( "om_terrain" ), point_one );
    } else if( jo.has_string( "om_terrain" ) ) {
        load_and_add_mapgen_function( jo, jo.get_string( "om_terrain" ), point_rel_omt::zero, point_one );
    } else if( jo.has_string( "nested_mapgen_id" ) ) {
        std::string id_base = jo.get_string( "nested_mapgen_id" );
        JsonObject jo_copy = jo;
        jo_copy.copy_visited_members( jo );
        jo.allow_omitted_members();
        load_nested_mapgen( std::move( jo_copy ), nested_mapgen_id( id_base ) );
    } else if( jo.has_string( "update_mapgen_id" ) ) {
        std::string id_base = jo.get_string( "update_mapgen_id" );
        JsonObject jo_copy = jo;
        jo_copy.copy_visited_members( jo );
        jo.allow_omitted_members();
        load_update_mapgen( std::move( jo_copy ), update_mapgen_id( id_base ) );
    } else {
        debugmsg( "mapgen entry requires \"om_terrain\" or \"nested_mapgen_id\"(string, array of strings, or array of array of strings)\n%s\n",
                  jo.str() );
    }
}

void reset_mapgens()
{
    oter_mapgen.reset();
    nested_mapgens.clear();
    update_mapgens.clear();
}

void check_mapgen_consistent_with( const std::string &key, const oter_t &ter )
{
    if( const mapgen_basic_container *container = oter_mapgen.find( key ) ) {
        container->check_consistency_with( ter );
    }
}

bool run_mapgen_func( const std::string &mapgen_id, mapgendata &dat )
{
    return oter_mapgen.generate( dat, mapgen_id );
}

mapgen_parameters get_map_special_params( const std::string &mapgen_id )
{
    return oter_mapgen.get_map_special_params( mapgen_id );
}

int register_mapgen_function( const std::string &key )
{
    if( const building_gen_pointer ptr = get_mapgen_cfunction( key ) ) {
        return oter_mapgen.add( key, std::make_shared<mapgen_function_builtin>( ptr ) );
    }
    return -1;
}

bool has_mapgen_for( const std::string &key )
{
    return oter_mapgen.has( key );
}

bool has_update_mapgen_for( const update_mapgen_id &key )
{
    return update_mapgens.count( key );
}
