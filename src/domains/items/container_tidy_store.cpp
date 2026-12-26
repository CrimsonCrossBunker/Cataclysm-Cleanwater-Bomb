#include "domains/items/container_tidying.h"

#include <fstream>
#include <sstream>
#include <string>

namespace ccb::domains::items
{

std::string tidy_scope_token( tidy_scope scope )
{
    switch( scope ) {
        case tidy_scope::carried:
            return "carried";
        case tidy_scope::around:
            return "around";
        case tidy_scope::carried_and_around:
            return "carried_and_around";
    }
    return "carried";
}

std::optional<tidy_scope> tidy_scope_from_token( std::string_view token )
{
    if( token == "carried" ) {
        return tidy_scope::carried;
    }
    if( token == "around" ) {
        return tidy_scope::around;
    }
    if( token == "carried_and_around" ) {
        return tidy_scope::carried_and_around;
    }
    return std::nullopt;
}

bool load_tidy_settings( const std::filesystem::path &path, tidy_settings &settings )
{
    std::ifstream input( path );
    if( !input ) {
        return false;
    }
    tidy_settings loaded;
    std::string line;
    if( !std::getline( input, line ) ) {
        return false;
    }
    if( !line.empty() && line.back() == '\r' ) {
        line.pop_back();
    }
    if( line != "ccb-container-tidy 1" ) {
        return false;
    }
    while( std::getline( input, line ) ) {
        if( !line.empty() && line.back() == '\r' ) {
            line.pop_back();
        }
        std::istringstream fields( line );
        std::string kind;
        fields >> kind;
        if( kind == "scope" ) {
            std::string token;
            fields >> token;
            if( const std::optional<tidy_scope> scope = tidy_scope_from_token( token ) ) {
                loaded.scope = *scope;
            }
        } else if( kind == "rule" ) {
            std::string item_type;
            std::string container_type;
            fields >> item_type >> container_type;
            if( !item_type.empty() && !container_type.empty() ) {
                const itype_id item_id( item_type );
                const itype_id container_id( container_type );
                loaded.preferences.assign( item_id, container_id );
            }
        }
    }
    settings = std::move( loaded );
    return true;
}

bool save_tidy_settings( const std::filesystem::path &path, const tidy_settings &settings )
{
    std::ofstream output( path, std::ios::trunc );
    if( !output ) {
        return false;
    }
    output << "ccb-container-tidy 1\n";
    output << "scope " << tidy_scope_token( settings.scope ) << "\n";
    for( const auto &rule : settings.preferences.preferred_container ) {
        output << "rule " << rule.first.str() << ' ' << rule.second.str() << "\n";
    }
    return static_cast<bool>( output );
}

} // namespace ccb::domains::items
