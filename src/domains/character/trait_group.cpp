#include "domains/character/trait_group.h"

#include <algorithm>
#include <cstddef>
#include <map>
#include <string>
#include <utility>

#include "domains/systems/cata_assert.h"
#include "domains/systems/debug.h"
#include "domains/systems/flexbuffer_json.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "domains/character/mutation.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"

using namespace trait_group;

Trait_list trait_group::traits_from( const Trait_group_tag &gid,
                                     const ccb::sim::WorldRuntime *world )
{
    return mutation_branch::get_group( gid )->create( world );
}

bool trait_group::group_contains_trait( const Trait_group_tag &gid, const trait_id &tid )
{
    return mutation_branch::get_group( gid )->has_trait( tid );
}

void trait_group::load_trait_group( const JsonObject &jsobj, const Trait_group_tag &gid,
                                    const std::string &subtype )
{
    mutation_branch::load_trait_group( jsobj, gid, subtype );
}

// NOTE: This function is largely based on item_group::get_unique_group_id()
static Trait_group_tag get_unique_trait_group_id()
{
    // This is just a hint what id to use next. Overflow of it is defined and if the group
    // name is already used, we simply go the next id.
    static unsigned int next_id = 0;
    // Prefixing with a character outside the ASCII range, so it is hopefully unique and
    // (if actually printed somewhere) stands out. Theoretically those auto-generated group
    // names should not be seen anywhere.
    static const std::string unique_prefix = "\u01F7 ";
    while( true ) {
        Trait_group_tag new_group( unique_prefix + std::to_string( next_id++ ) );
        if( !new_group.is_valid() ) {
            return new_group;
        }
    }
}

Trait_group_tag trait_group::load_trait_group( const JsonValue &value,
        const std::string &default_subtype )
{
    if( value.test_string() ) {
        return Trait_group_tag( value.get_string() );
    } else if( value.test_object() ) {
        Trait_group_tag group = get_unique_trait_group_id();

        JsonObject jo = value.get_object();
        const std::string subtype = jo.get_string( "subtype", default_subtype );

        mutation_branch::load_trait_group( jo, group, subtype );

        return group;
    } else if( value.test_array() ) {
        Trait_group_tag group = get_unique_trait_group_id();

        if( default_subtype != "collection" && default_subtype != "distribution" ) {
            value.throw_error( "invalid subtype for trait group" );
        }

        mutation_branch::load_trait_group( value.get_array(), group, default_subtype == "collection" );
        return group;
    } else {
        value.throw_error( "invalid trait group, must be string (group id) or object/array (the group data)" );
        return Trait_group_tag{};
    }
}

// NOTE: This is largely based on item_group::debug_spawn()
void trait_group::debug_spawn()
{
    std::vector<Trait_group_tag> groups = mutation_branch::get_all_group_names();
    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.text = _( "Test which group?" );
    std::vector<ccb::sim::prompts::PromptMenuOption> menu_opts;
    menu_opts.reserve( groups.size() );
    for( size_t i = 0; i < groups.size(); i++ ) {
        ccb::sim::prompts::PromptMenuOption opt;
        opt.retval = static_cast<int>( i );
        opt.id = groups[i].str();
        opt.label = groups[i].str();
        opt.use_empty_input_event = true;
        menu_opts.push_back( std::move( opt ) );
    }
    while( true ) {
        const int index = ccb::sim::prompts::choose_gameplay_menu(
                              "trait_group::debug_spawn", cfg, menu_opts );
        if( index >= static_cast<int>( groups.size() ) || index < 0 ) {
            break;
        }
        // Spawn traits from the group 100 times
        std::map<std::string, int> traitnames;
        for( size_t a = 0; a < 100; a++ ) {
            const Trait_list traits = traits_from( groups[index] );
            for( const trait_and_var &tr : traits ) {
                traitnames[tr.name()]++;
            }
        }
        // Invert the map to get sorting!
        std::multimap<int, std::string> traitnames2;
        for( const auto &e : traitnames ) {
            traitnames2.insert( std::pair<int, std::string>( e.second, e.first ) );
        }
        ccb::sim::prompts::PromptMenuConfig cfg2;
        cfg2.text = _( "Result of 100 spawns:" );
        std::vector<ccb::sim::prompts::PromptMenuOption> menu2_opts;
        menu2_opts.reserve( traitnames2.size() );
        for( const auto &e : traitnames2 ) {
            ccb::sim::prompts::PromptMenuOption opt;
            opt.retval = static_cast<int>( menu2_opts.size() );
            opt.id = std::to_string( opt.retval );
            opt.label = string_format( _( "%d x %s" ), e.first, e.second );
            opt.use_empty_input_event = true;
            menu2_opts.push_back( std::move( opt ) );
        }
        ccb::sim::prompts::choose_gameplay_menu(
            "trait_group::debug_spawn_results", cfg2, menu2_opts );
    }
}

Trait_list Trait_creation_data::create( const ccb::sim::WorldRuntime *world ) const
{
    RecursionList rec;
    trait_group::Trait_list result = create( rec, world );
    return result;
}

Trait_group::Trait_group( int probability )
    : Trait_creation_data( probability ), sum_prob( 0 )
{
}

Single_trait_creator::Single_trait_creator( const trait_id &id, const std::string &var,
        int probability )
    : Trait_creation_data( probability ), id( id ), variant( var )
{
}

Trait_list Single_trait_creator::create( RecursionList & /* rec */,
        const ccb::sim::WorldRuntime * /* world */ ) const
{
    return Trait_list { { id, variant } };
}

void Single_trait_creator::check_consistency() const
{
    if( !id.is_valid() ) {
        debugmsg( "trait id %s is unknown", id.c_str() );
    }
}

bool Single_trait_creator::remove_trait( const trait_id &tid )
{
    // Return true if I would be empty after "removing" the given trait, thus
    // signaling to my parent that I should be removed.
    return tid == id;
}

bool Single_trait_creator::has_trait( const trait_id &tid ) const
{
    return tid == id;
}

Trait_group_creator::Trait_group_creator( const Trait_group_tag &id, int probability )
    : Trait_creation_data( probability ), id( id )
{
}

Trait_list Trait_group_creator::create( RecursionList &rec,
                                        const ccb::sim::WorldRuntime *world ) const
{

    Trait_list result;
    if( std::find( rec.begin(), rec.end(), id ) != rec.end() ) {
        debugmsg( "recursion in trait creation list %s", id.c_str() );
        return result;
    }
    rec.push_back( id );

    if( !id.is_valid() ) {
        debugmsg( "unknown trait creation list %s", id.c_str() );
        return result;
    }
    const auto tcd = mutation_branch::get_group( id );

    Trait_list tmplist = tcd->create( rec, world );
    rec.pop_back();
    result.insert( result.end(), tmplist.begin(), tmplist.end() );

    return result;
}

void Trait_group_creator::check_consistency() const
{
    if( id.is_valid() ) {
        debugmsg( "trait group id %s is unknown", id.c_str() );
    }
}

bool Trait_group_creator::remove_trait( const trait_id &tid )
{
    return mutation_branch::get_group( id )->remove_trait( tid );
}

bool Trait_group_creator::has_trait( const trait_id &tid ) const
{
    return mutation_branch::get_group( id )->has_trait( tid );
}

void Trait_group::add_trait_entry( const trait_id &tid, const std::string &var, int probability )
{
    add_entry( std::make_unique<Single_trait_creator>( tid, var, probability ) );
}

void Trait_group::add_group_entry( const Trait_group_tag &gid, int probability )
{
    add_entry( std::make_unique<Trait_group_creator>( gid, probability ) );
}

void Trait_group::check_consistency() const
{
    for( const auto &creator : creators ) {
        creator->check_consistency();
    }
}

bool Trait_group::remove_trait( const trait_id &tid )
{
    for( auto it = creators.begin(); it != creators.end(); ) {
        if( ( *it )->remove_trait( tid ) ) {
            sum_prob -= ( *it )->probability;
            it = creators.erase( it );
        } else {
            ++it;
        }
    }
    return creators.empty();
}

bool Trait_group::has_trait( const trait_id &tid ) const
{
    for( const auto &creator : creators ) {
        if( creator->has_trait( tid ) ) {
            return true;
        }
    }
    return false;
}

Trait_group_collection::Trait_group_collection( int probability )
    : Trait_group( probability )
{
    if( probability <= 0 || probability > 100 ) {
        debugmsg( "Probability %d out of range", probability );
    }
}

Trait_list Trait_group_collection::create( RecursionList &rec,
        const ccb::sim::WorldRuntime *world ) const
{
    Trait_list result;
    for( const auto &creator : creators ) {
        if( ccb::sim::random::range( world,  0, 99 ) >= creator->probability ) {
            continue;
        }
        Trait_list tmp = creator->create( rec, world );
        result.insert( result.end(), tmp.begin(), tmp.end() );
    }
    return result;
}

void Trait_group_collection::add_entry( std::unique_ptr<Trait_creation_data> ptr )
{
    cata_assert( ptr.get() != nullptr );
    if( ptr->probability <= 0 ) {
        return;
    }

    ptr->probability = std::min( 100, ptr->probability );

    creators.push_back( std::move( ptr ) );
}

void Trait_group_distribution::add_entry( std::unique_ptr<Trait_creation_data> ptr )
{
    cata_assert( ptr.get() != nullptr );
    if( ptr->probability <= 0 ) {
        return;
    }

    sum_prob += ptr->probability;

    creators.push_back( std::move( ptr ) );
}

Trait_list Trait_group_distribution::create( RecursionList &rec,
        const ccb::sim::WorldRuntime *world ) const
{
    Trait_list result;
    int p = ccb::sim::random::range( world,  0, sum_prob - 1 );
    for( const auto &creator : creators ) {
        p -= creator->probability;
        if( p >= 0 ) {
            continue;
        }
        Trait_list tmp = creator->create( rec, world );
        result.insert( result.end(), tmp.begin(), tmp.end() );
        break;
    }
    return result;
}
