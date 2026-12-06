#include "domains/combat/weakpoint.h"

#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <set>
#include <string>
#include <utility>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/combat/weakpoint_split_internal.h"
#include "domains/character/character_action_guard.h"
#include "domains/dialogue/condition.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/pimpl.h"
#include "domains/character/proficiency.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/translations.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"


namespace
{

generic_factory<weakpoints> weakpoints_factory( "weakpoint sets" );

} // namespace

generic_factory<weakpoints> &ccb::domains::registries::weakpoint_set_registry()
{
    return weakpoints_factory;
}

/** @relates string_id */
template<>
const weakpoints &string_id<weakpoints>::obj() const
{
    return weakpoints_factory.obj( *this );
}

/** @relates string_id */
template<>
bool string_id<weakpoints>::is_valid() const
{
    return weakpoints_factory.is_valid( *this );
}

void weakpoints::load_weakpoint_sets( const JsonObject &jo, const std::string &src )
{
    weakpoints_factory.load( jo, src );
}

void weakpoints::reset()
{
    weakpoints_factory.reset();
}

const std::vector<weakpoints> &weakpoints::get_all()
{
    return weakpoints_factory.get_all();
}


void weakpoints::clear()
{
    weakpoint_list.clear();
}

void weakpoints::deserialize( const JsonValue &jv )
{
    load( jv.get_array() );
}

bool weakpoints::handle_extend( const JsonValue &jv )
{
    weakpoints tmp;
    tmp.deserialize( jv );
    add_from_set( tmp, true );
    return true;
}

bool weakpoints::handle_delete( const JsonValue &jv )
{
    weakpoints tmp;
    tmp.deserialize( jv );
    del_from_set( tmp );
    return true;
}

weakpoints weakpoints_reader::get_next( const JsonValue &jv ) const
{
    weakpoints ret;
    if( !jv.read( ret ) ) {
        jv.throw_error( "Invalid weakpoints format" );
    }
    return ret;
}

bool weakpoints_reader::do_extend( const JsonObject &jo, const std::string_view name,
                                   weakpoints &member ) const
{
    if( !jo.has_member( name ) ) {
        return false;
    }
    return member.handle_extend( jo.get_member( name ) );
}

bool weakpoints_reader::do_delete( const JsonObject &jo, const std::string_view name,
                                   weakpoints &member ) const
{
    if( !jo.has_member( name ) ) {
        return false;
    }
    weakpoints tmp;
    tmp.deserialize( jo.get_member( name ) );
    // deferred delete for weakpoints from sets
    for( const weakpoint &del : tmp.weakpoint_list ) {
        deleted.emplace( del.id );
    }
    member.del_from_set( tmp );
    return true;
}

void weakpoints::load( const JsonArray &ja )
{
    for( const JsonObject jo : ja ) {
        weakpoint point;
        point.load( jo );
        add_point( std::move( point ) );
    }
    sort_by_coverage();
}

void weakpoints::add_point( weakpoint point )
{
    if( point.id.empty() ) {
        default_weakpoint = std::move( point );
        return;
    }
    const auto existing = std::find_if( weakpoint_list.begin(), weakpoint_list.end(),
    [&]( const weakpoint & other ) {
        return other.id == point.id;
    } );
    if( existing != weakpoint_list.end() ) {
        weakpoint_list.erase( existing );
    }
    weakpoint_list.push_back( std::move( point ) );
}

void weakpoints::sort_by_coverage()
{
    // Prioritizes weakpoints based on their coverage.
    std::sort( weakpoint_list.begin(), weakpoint_list.end(),
    []( const weakpoint & a, const weakpoint & b ) {
        return a.coverage < b.coverage;
    } );
}

void weakpoints::check() const
{
    for( const weakpoint &w : weakpoint_list ) {
        w.check();
    }
}

void weakpoints::finalize()
{
    for( weakpoint &w : weakpoint_list ) {
        finalize_damage_map( w.armor_mult, false, 1.0f );
        finalize_damage_map( w.armor_penalty, false, 0.0f );
        finalize_damage_map( w.damage_mult, false, 1.0f );
        finalize_damage_map( w.crit_mult, false, 1.0f );
    }
}

void weakpoints::remove( const JsonArray &ja )
{
    for( const JsonObject jo : ja ) {
        weakpoint tmp;
        tmp.load( jo );

        if( tmp.id.empty() ) {
            default_weakpoint = weakpoint();
            continue;
        }

        auto it = std::find_if( weakpoint_list.begin(), weakpoint_list.end(),
        [&]( const weakpoint & wp ) {
            return wp.id == tmp.id;
        } );
        if( it != weakpoint_list.end() ) {
            weakpoint_list.erase( it );
        }
    }
}

void weakpoints::load( const JsonObject &jo, std::string_view )
{
    load( jo.get_array( "weakpoints" ) );
}

void weakpoints::finalize_all()
{
    weakpoints_factory.finalize();
}

void weakpoints::add_from_set( const weakpoints_id &set_id, bool replace_id )
{
    if( !set_id.is_valid() ) {
        debugmsg( "invalid weakpoint_set id \"%s\"", set_id.c_str() );
        return;
    }
    add_from_set( set_id.obj(), replace_id );
}

void weakpoints::add_from_set( const weakpoints &set, bool replace_id )
{
    for( const weakpoint &wp : set.weakpoint_list ) {
        auto iter = std::find_if( weakpoint_list.begin(),
        weakpoint_list.end(), [&wp]( const weakpoint & w ) {
            return w.id == wp.id && !w.id.empty();
        } );
        if( replace_id && iter != weakpoint_list.end() ) {
            weakpoint_list[iter - weakpoint_list.begin()] = wp;
        } else {
            weakpoint_list.emplace_back( wp );
        }
    }
}

void weakpoints::del_from_set( const weakpoints_id &set_id )
{
    if( !set_id.is_valid() ) {
        debugmsg( "invalid weakpoint_set id \"%s\"", set_id.c_str() );
        return;
    }
    del_from_set( set_id.obj() );
}

void weakpoints::del_from_set( const weakpoints &set )
{
    for( const weakpoint &wp : set.weakpoint_list ) {
        auto iter = std::find_if( weakpoint_list.begin(),
        weakpoint_list.end(), [&wp]( const weakpoint & w ) {
            return w.id == wp.id && !w.id.empty();
        } );
        if( iter != weakpoint_list.end() ) {
            weakpoint_list.erase( iter );
        }
    }
}
