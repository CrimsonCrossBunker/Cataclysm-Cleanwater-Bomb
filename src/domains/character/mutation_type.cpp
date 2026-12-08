#include "domains/character/mutation.h" // IWYU pragma: associated
#include "sim/scripting/domain_content_registries.h" // IWYU pragma: keep

#include "domains/systems/type_id.h"

#include "domains/systems/flexbuffer_json.h"

namespace
{
struct mutation_type {
    std::string id;
};
} // namespace

static std::map<std::string, mutation_type> mutation_types;

void load_mutation_type( const JsonObject &jsobj )
{
    mutation_type new_type;
    new_type.id = jsobj.get_string( "id" );

    mutation_types[new_type.id] = new_type;
}

void reset_mutation_types()
{
    mutation_types.clear();
}

bool mutation_type_exists( const std::string &id )
{
    return mutation_types.find( id ) != mutation_types.end();
}

bool ccb::domains::registries::mutation_type_registry_contains( const std::string &id )
{
    return mutation_type_exists( id );
}

void ccb::domains::registries::mutation_type_registry_set( const std::string &id )
{
    mutation_types[id] = mutation_type{ id };
}

void ccb::domains::registries::mutation_type_registry_erase( const std::string &id )
{
    mutation_types.erase( id );
}

std::vector<trait_id> get_mutations_in_type( const std::string &id )
{
    std::vector<trait_id> ret;
    for( const mutation_branch &it : mutation_branch::get_all() ) {
        if( it.types.find( id ) != it.types.end() ) {
            ret.push_back( it.id );
        }
    }
    return ret;
}

std::vector<trait_and_var> mutations_var_in_type( const std::string &id )
{
    std::vector<trait_and_var> ret;
    for( const mutation_branch &it : mutation_branch::get_all() ) {
        if( it.types.find( id ) != it.types.end() ) {
            if( it.variants.empty() ) {
                ret.emplace_back( it.id, "" );
                continue;
            }
            for( const std::pair<const std::string, mutation_variant> &var : it.variants ) {
                ret.emplace_back( it.id, var.second.id );
            }
        }
    }
    return ret;
}

std::vector<trait_id> get_mutations_in_types( const std::set<std::string> &ids )
{
    std::vector<trait_id> ret;
    for( const std::string &it : ids ) {
        std::vector<trait_id> this_id = get_mutations_in_type( it );
        ret.insert( ret.end(), this_id.begin(), this_id.end() );
    }
    return ret;
}
