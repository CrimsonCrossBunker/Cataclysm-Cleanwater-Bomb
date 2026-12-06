#include "domains/systems/help.h"

#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/cata_path.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/mod_id_compat.h"
#include "domains/systems/path_info.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"

help &get_help()
{
    static help single_instance;
    return single_instance;
}

void help::load( const JsonObject &jo, const std::string &src )
{
    get_help().load_object( jo, src );
}

void help::reset()
{
    get_help().reset_instance();
}

void help::reset_instance()
{
    current_order_start = 0;
    current_src = "";
    help_texts.clear();
    platform_help_topic_orders.clear();
}

std::optional<int> help::platform_topic_order( const std::string &id ) const
{
    const auto found = platform_help_topic_orders.find( id );
    return found == platform_help_topic_orders.end() ? std::nullopt :
           std::optional<int>( found->second );
}

void help::load_object( const JsonObject &jo, const std::string &src )
{
    if( is_core_data_source( src ) ) {
        jo.throw_error( string_format( "Vanilla help must be located in %s",
                                       PATH_INFO::jsondir().generic_u8string() ) );
    }
    if( src != current_src ) {
        current_order_start = help_texts.empty() ? 0 : help_texts.crbegin()->first + 1;
        current_src = src;
    }
    std::vector<translation> messages;
    jo.read( "messages", messages );

    translation name;
    jo.read( "name", name );
    const int modified_order = jo.get_int( "order" ) + current_order_start;
    if( !help_texts.try_emplace( modified_order, std::make_pair( name, messages ) ).second ) {
        jo.throw_error_at( "order", "\"order\" must be unique (per src)" );
    }
}

std::string get_hint()
{
    return SNIPPET.random_from_category( "hint" ).value_or( translation() ).translated();
}
