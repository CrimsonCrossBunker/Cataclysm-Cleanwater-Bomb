#include "domains/worldgen/mapgen_post_process.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <list>
#include <map>
#include <string>
#include <string_view>
#include <utility>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/map/drawing_primitives.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/worldgen/mapgen_post_process_split_internal.h"
#include "domains/items/item_stack.h"
#include "domains/systems/json.h"
#include "domains/systems/magic_ter_furn_transform.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/type_id.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_pathfinding_ops.h"

namespace
{
generic_factory<pp_generator> pp_generator_factory( "pp_generator" );
} // namespace

generic_factory<pp_generator> &
ccb::domains::registries::post_process_generator_registry()
{
    return pp_generator_factory;
}

void pp_generators::load( const JsonObject &jo, const std::string &src )
{
    pp_generator_factory.load( jo, src );
}

void pp_generators::reset()
{
    pp_generator_factory.reset();
}

void pp_generators::finalize()
{
    pp_generator_factory.finalize();
}

void pp_generators::check_consistency()
{
    pp_generator_factory.check();
}

/** @relates string_id */
template<>
bool string_id<pp_generator>::is_valid() const
{
    return pp_generator_factory.is_valid( *this );
}

/** @relates string_id */
template<>
const pp_generator &string_id<pp_generator>::obj() const
{
    return pp_generator_factory.obj( *this );
}

namespace io
{
template<>
std::string enum_to_string<sub_generator_type>( sub_generator_type data )
{
    switch( data ) {
        // *INDENT-OFF*
        case sub_generator_type::bash_damage: return "bash_damage";
        case sub_generator_type::move_items: return "move_items";
        case sub_generator_type::add_fire: return "add_fire";
        case sub_generator_type::pre_burn: return "pre_burn";
        case sub_generator_type::place_blood: return "place_blood";
        case sub_generator_type::aftershock_ruin: return "aftershock_ruin";
        case sub_generator_type::ter_furn_transform: return "ter_furn_transform";
        // *INDENT-ON*
        case sub_generator_type::last:
            break;
    }
    cata_fatal( "Invalid sub_generator_type" );
}

template<>
std::string enum_to_string<pp_sub_generator_scope>( pp_sub_generator_scope data )
{
    switch( data ) {
        // *INDENT-OFF*
        case pp_sub_generator_scope::omt: return "omt";
        case pp_sub_generator_scope::overmap_special: return "overmap_special";
        // *INDENT-ON*
        case pp_sub_generator_scope::last:
            break;
    }
    cata_fatal( "Invalid pp_sub_generator_scope" );
}
} // namespace io

void pp_generator::load( const JsonObject &jo, std::string_view )
{
    mandatory( jo, was_loaded, "id", id );

    if( jo.has_array( "sub_generators" ) ) {
        sub_generators_.clear();
        for( const JsonValue &sg_jo : jo.get_array( "sub_generators" ) ) {
            pp_sub_generator sg;
            sg.load( sg_jo );
            sub_generators_.push_back( sg );
        }
    }
}

void pp_sub_generator::load( const JsonObject &jo )
{
    mandatory( jo, false, "type", type );
    optional( jo, false, "attempts", attempts, 0 );
    optional( jo, false, "ter_furn_transform_used", ter_furn_transform_used );
    optional( jo, false, "chance", chance, 0 );
    optional( jo, false, "min_intensity", min_intensity, 0 );
    optional( jo, false, "max_intensity", max_intensity, 0 );
    optional( jo, false, "scaling_days_start", scaling_days_start, 0 );
    optional( jo, false, "scaling_days_end", scaling_days_end, 0 );
    optional( jo, false, "scope", scope, pp_sub_generator_scope::omt );
}

void pp_generator::check() const
{
    for( const pp_sub_generator &sg : sub_generators_ ) {
        sg.check( id.str() );
    }
    // Uniqueness rule: when a sub_generator_type has any overmap_special-scoped
    // entry, it must be the ONLY entry of that type in this generator. This
    // guarantees the persisted (type, ordinal=0) identity is stable across
    // reorders and additions of omt-scoped entries.
    std::map<sub_generator_type, int> total_counts;
    std::map<sub_generator_type, int> special_counts;
    for( const pp_sub_generator &sg : sub_generators_ ) {
        total_counts[sg.type]++;
        if( sg.scope == pp_sub_generator_scope::overmap_special ) {
            special_counts[sg.type]++;
        }
    }
    for( const std::pair<const sub_generator_type, int> &entry : special_counts ) {
        const sub_generator_type t = entry.first;
        const int total = total_counts[t];
        if( entry.second > 1 || total > 1 ) {
            debugmsg( "pp_generator '%s': sub_generator_type '%s' has an overmap_special-"
                      "scoped entry but also %d other entries of the same type.  "
                      "When scope is overmap_special, only one entry of that type is "
                      "allowed in a generator.",
                      id.str(), io::enum_to_string( t ), total - 1 );
        }
    }
}

void pp_sub_generator::check( const std::string &ctx ) const
{
    if( attempts < 0 ) {
        debugmsg( "pp_generator '%s': negative attempts", ctx );
    }

    const std::string tname = io::enum_to_string( type );

    switch( type ) {
        case sub_generator_type::bash_damage:
            if( chance < 0 || chance > 100 ) {
                debugmsg( "pp_generator '%s' %s: chance %d not in [0,100]", ctx, tname, chance );
            }
            if( scaling_days_start != 0 || scaling_days_end != 0 ) {
                debugmsg( "pp_generator '%s' %s: scaling_days_* ignored for this type",
                          ctx, tname );
            }
            break;
        case sub_generator_type::move_items:
            if( chance < 0 || chance > 100 ) {
                debugmsg( "pp_generator '%s' %s: chance %d not in [0,100]", ctx, tname, chance );
            }
            if( min_intensity != 0 ) {
                debugmsg( "pp_generator '%s' %s: min_intensity is not implemented, "
                          "but is set to %d", ctx, tname, min_intensity );
            }
            if( scaling_days_start != 0 || scaling_days_end != 0 ) {
                debugmsg( "pp_generator '%s' %s: scaling_days_* ignored for this type",
                          ctx, tname );
            }
            break;
        case sub_generator_type::add_fire:
            if( chance != 0 ) {
                debugmsg( "pp_generator '%s' %s: chance is computed from scaling_days_end, "
                          "but is set to %d", ctx, tname, chance );
            }
            if( scaling_days_start != 0 ) {
                debugmsg( "pp_generator '%s' %s: scaling_days_start ignored for this type",
                          ctx, tname );
            }
            if( scaling_days_end <= 0 ) {
                debugmsg( "pp_generator '%s' %s: scaling_days_end must be > 0", ctx, tname );
            }
            break;
        case sub_generator_type::pre_burn:
            if( chance != 0 ) {
                debugmsg( "pp_generator '%s' %s: chance is computed from scaling/intensity, "
                          "but is set to %d", ctx, tname, chance );
            }
            if( scaling_days_end <= 0 ) {
                debugmsg( "pp_generator '%s' %s: scaling_days_end must be > 0", ctx, tname );
            }
            if( scaling_days_start > scaling_days_end ) {
                debugmsg( "pp_generator '%s' %s: scaling_days_start > scaling_days_end",
                          ctx, tname );
            }
            break;
        case sub_generator_type::place_blood:
            if( chance < 0 || chance > 1000 ) {
                debugmsg( "pp_generator '%s' %s: chance %d not in [0,1000]", ctx, tname, chance );
            }
            if( min_intensity != 0 || max_intensity != 0 ) {
                debugmsg( "pp_generator '%s' %s: min/max_intensity ignored for this type",
                          ctx, tname );
            }
            if( scaling_days_start != 0 || scaling_days_end != 0 ) {
                debugmsg( "pp_generator '%s' %s: scaling_days_* ignored for this type",
                          ctx, tname );
            }
            break;
        case sub_generator_type::aftershock_ruin:
            if( attempts != 0 || chance != 0 || min_intensity != 0 ||
                max_intensity != 0 || scaling_days_start != 0 || scaling_days_end != 0 ) {
                debugmsg( "pp_generator '%s' %s: all numeric fields ignored for this type",
                          ctx, tname );
            }
            break;
        case sub_generator_type::ter_furn_transform:
            if( attempts != 0 || min_intensity != 0 ||
                max_intensity != 0 || scaling_days_start != 0 || scaling_days_end != 0 ) {
                debugmsg( "pp_generator '%s' %s: attempts, min_intensity, max_intensity, scaling_days_start and scaling_days_end are not used for this type",
                          ctx, tname );
            }
            break;
        case sub_generator_type::last:
            debugmsg( "pp_generator '%s': invalid sub_generator_type 'last'", ctx );
            break;
    }

    if( ter_furn_transform_used.has_value() && type != sub_generator_type::ter_furn_transform ) {
        debugmsg( "pp_generator '%s': 'ter_furn_transform_used' cannot be used outside of 'ter_furn_transform' type",
                  ctx );
    }

    if( min_intensity > max_intensity && max_intensity != 0 ) {
        debugmsg( "pp_generator '%s' %s: min_intensity > max_intensity",
                  ctx, tname );
    }

    if( scope == pp_sub_generator_scope::overmap_special ) {
        // Only pre_burn and aftershock_ruin fit the single-bool shared-decision model.
        if( type != sub_generator_type::pre_burn &&
            type != sub_generator_type::aftershock_ruin ) {
            debugmsg( "pp_generator '%s' %s: scope 'overmap_special' not supported "
                      "for this sub-generator type", ctx, tname );
        }
        // Multi-attempt semantics cannot be encoded as one shared bool decision.
        if( type == sub_generator_type::pre_burn && attempts > 1 ) {
            debugmsg( "pp_generator '%s' %s: scope 'overmap_special' requires "
                      "attempts<=1, got %d", ctx, tname, attempts );
        }
    }
}
