#include "domains/worldgen/mapgen_internal.h"

#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "domains/systems/catacharset.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/generic_factory.h"
#include "core/map_fwd.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"

jmapgen_int::jmapgen_int( const JsonObject &jo, std::string_view tag )
{
    if( jo.has_array( tag ) ) {
        JsonArray sparray = jo.get_array( tag );
        if( sparray.empty() || sparray.size() > 2 ) {
            jo.throw_error_at( tag, "invalid data: must be an array of 1 or 2 values" );
        }
        int tmpval = sparray.get_int( 0 );
        if( tmpval >= std::numeric_limits<int16_t>::max() ) {
            jo.throw_error_at( tag, string_format( "Value %d too large", tmpval ) );
        }
        val = tmpval;
        if( sparray.size() == 2 ) {
            int tmpvalmax = sparray.get_int( 1 );
            if( tmpvalmax >= std::numeric_limits<int16_t>::max() ) {
                jo.throw_error_at( tag, string_format( "Value %d too large", tmpvalmax ) );
            }
            valmax = tmpvalmax;
        } else {
            valmax = val;
        }
    } else {
        val = valmax = jo.get_int( tag );
    }
}

jmapgen_int::jmapgen_int( const JsonObject &jo, std::string_view tag, const int &def_val,
                          const int &def_valmax )
    : val( def_val )
    , valmax( def_valmax )
{
    if( jo.has_array( tag ) ) {
        JsonArray sparray = jo.get_array( tag );
        if( sparray.size() > 2 ) {
            jo.throw_error_at( tag, "invalid data: must be an array of 1 or 2 values" );
        }
        if( !sparray.empty() ) {
            int tmpval = sparray.get_int( 0 );
            if( tmpval >= std::numeric_limits<int16_t>::max() ) {
                jo.throw_error_at( tag, string_format( "Value %d too large", tmpval ) );
            }
            val = tmpval;
        }
        if( sparray.size() >= 2 ) {
            int tmpvalmax = sparray.get_int( 1 );
            if( tmpvalmax >= std::numeric_limits<int16_t>::max() ) {
                jo.throw_error_at( tag, string_format( "Value %d too large", tmpvalmax ) );
            }
            valmax = tmpvalmax;
        }
    } else if( jo.has_member( tag ) ) {
        int tmpval = jo.get_int( tag );
        if( tmpval >= std::numeric_limits<int16_t>::max() ) {
            jo.throw_error_at( tag, string_format( "Value %d too large", tmpval ) );
        }
        val = valmax = tmpval;
    }
}

int jmapgen_int::get( const ccb::sim::WorldRuntime *world ) const
{
    return val == valmax ? val : ccb::sim::random::range( world,  val, valmax );
}

jmapgen_place::jmapgen_place( const JsonObject &jsi )
    : x( jsi, "x" )
    , y( jsi, "y" )
    , z( jsi, "z", 0, 0 )
    , repeat( jsi, "repeat", 1, 1 )
{
}

void jmapgen_place::offset( const tripoint_rel_ms &offset )
{
    x.val -= offset.x();
    x.valmax -= offset.x();
    y.val -= offset.y();
    y.valmax -= offset.y();
    z.val -= offset.z();
    z.valmax -= offset.z();
}

map_key::map_key( const std::string &s ) : str( s )
{
    if( utf8_width( s ) != 1 ) {
        debugmsg( "map_key \"%s\" did not have width 1", s );
    }
}

map_key::map_key( const JsonMember &member ) : str( member.name() )
{
    if( utf8_width( str ) != 1 ) {
        member.throw_error( "map_key \"" + str + "\" did not have width 1" );
    }
}

mapgen_parameter::mapgen_parameter() = default;

mapgen_parameter::mapgen_parameter( const mapgen_value<std::string> &def, cata_variant_type type,
                                    mapgen_parameter_scope scope )
    : scope_( scope )
    , type_( type )
    , default_( make_shared_fast<mapgen_value<std::string>>( def ) )
{}

void mapgen_parameter::deserialize( const JsonObject &jo )
{
    optional( jo, false, "scope", scope_, mapgen_parameter_scope::overmap_special );
    jo.read( "type", type_, true );
    default_ = make_shared_fast<mapgen_value<std::string>>( jo.get_member( "default" ) );
}

cata_variant_type mapgen_parameter::type() const
{
    return type_;
}

cata_variant mapgen_parameter::get( const mapgendata &md ) const
{
    return cata_variant::from_string( type_, default_->get( md ) );
}

std::vector<std::string> mapgen_parameter::all_possible_values(
    const mapgen_parameters &params ) const
{
    return default_->all_possible_results( params );
}

void mapgen_parameter::check( const mapgen_parameters &params, const std::string &context ) const
{
    default_->check( context, params );
    for( const std::string &value : all_possible_values( params ) ) {
        if( !cata_variant::from_string( type_, std::string( value ) ).is_valid() ) {
            debugmsg( "%s can take value %s which is not a valid value of type %s",
                      context, value, io::enum_to_string( type_ ) );
        }
    }
}

void mapgen_parameter::check_consistent_with(
    const mapgen_parameter &other, const std::string &context ) const
{
    if( scope_ != other.scope_ ) {
        debugmsg( "mismatched scope for mapgen parameters %s (%s vs %s)",
                  context, io::enum_to_string( scope_ ), io::enum_to_string( other.scope_ ) );
    }
    if( type_ != other.type_ ) {
        debugmsg( "mismatched type for mapgen parameters %s (%s vs %s)",
                  context, io::enum_to_string( type_ ), io::enum_to_string( other.type_ ) );
    }
    default_->check_consistent_with( *other.default_, context );
}

auto mapgen_parameters::add_unique_parameter(
    const std::string &prefix, const mapgen_value<std::string> &def, cata_variant_type type,
    mapgen_parameter_scope scope ) -> iterator
{
    uint64_t i = 0;
    std::string candidate_name;
    while( true ) {
        candidate_name = string_format( "%s%d", prefix, i );
        if( map.find( candidate_name ) == map.end() ) {
            break;
        }
        ++i;
    }

    return map.emplace( candidate_name, mapgen_parameter( def, type, scope ) ).first;
}

mapgen_parameters mapgen_parameters::params_for_scope( mapgen_parameter_scope scope ) const
{
    mapgen_parameters result;
    for( const std::pair<const std::string, mapgen_parameter> &p : map ) {
        const mapgen_parameter &param = p.second;
        if( param.scope() == scope ) {
            result.map.insert( p );
        }
    }
    return result;
}

mapgen_arguments mapgen_parameters::get_args(
    const mapgendata &md, mapgen_parameter_scope scope ) const
{
    std::unordered_map<std::string, cata_variant> result;
    for( const std::pair<const std::string, mapgen_parameter> &p : map ) {
        const std::string &param_name = p.first;
        const mapgen_parameter &param = p.second;
        if( param.scope() == scope ) {
            cata_variant value = md.get_arg_or( param_name, param.get( md ) );
            result.emplace( param_name, value );
        }
        if( param.scope() == mapgen_parameter_scope::omt_stack && scope == mapgen_parameter_scope::omt ) {
            const point_abs_omt &p_scope = md.pos().xy();
            overmapbuffer *const omb = md.m.world() != nullptr ? md.m.world()->overmaps() : nullptr;
            if( omb == nullptr ) {
                continue;
            }
            overmap *om = omb->get_existing_om_global( p_scope ).om;
            std::optional<cata_variant> v = om->get_existing_omt_stack_argument( p_scope, param_name );
            if( !!v ) {
                result.emplace( param_name, *v );
            } else {
                cata_variant value = md.get_arg_or( param_name, param.get( md ) );
                om->add_omt_stack_argument( p_scope, param_name, value );
                result.emplace( param_name, value );
            }
        }
    }
    return mapgen_arguments{ result };
}

void mapgen_parameters::check_and_merge( const mapgen_parameters &other,
        const std::string &context, mapgen_parameter_scope up_to_scope )
{
    for( const std::pair<const std::string, mapgen_parameter> &p : other.map ) {
        const mapgen_parameter &other_param = p.second;
        if( other_param.scope() >= up_to_scope ) {
            continue;
        }
        auto insert_result = map.insert( p );
        if( !insert_result.second ) {
            const std::string &name = p.first;
            const mapgen_parameter &this_param = insert_result.first->second;
            this_param.check_consistent_with(
                // NOLINTNEXTLINE(cata-translate-string-literal)
                other_param, string_format( "parameter %s in %s", name, context ) );
        }
    }
}
