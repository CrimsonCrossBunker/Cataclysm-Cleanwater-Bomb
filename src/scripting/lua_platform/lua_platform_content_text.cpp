#include "scripting/lua_platform/lua_platform_content_text.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <stdexcept>
#include <string>
#include <utility>

namespace cata::lua_platform::detail
{

namespace
{

std::optional<std::string> parse_optional_context( const sol::object &context,
        const char *api_name )
{
    if( !context.valid() || context.get_type() == sol::type::nil ) {
        return std::nullopt;
    }
    if( context.get_type() == sol::type::string ) {
        return context.as<std::string>();
    }
    if( context.get_type() != sol::type::table ) {
        throw std::invalid_argument( std::string( api_name ) +
                                     " context must be a string or { context = string }" );
    }
    const sol::table options = context.as<sol::table>();
    std::optional<std::string> resolved;
    for( const auto &[key, val] : options ) {
        if( key.get_type() != sol::type::string || key.as<std::string>() != "context" ) {
            throw std::invalid_argument( std::string( api_name ) +
                                         " context options table only accepts 'context'" );
        }
        if( val.get_type() != sol::type::string ) {
            throw std::invalid_argument( std::string( api_name ) +
                                         " context option must be a string" );
        }
        resolved = val.as<std::string>();
    }
    return resolved;
}

} // namespace

void install_content_text( sol::table &content )
{
    content.set_function( "text", []( std::string text,
                                      const sol::object & context ) {
        std::optional<std::string> ctx = parse_optional_context( context, "ccb.content.text" );
        return make_localized_text( std::move( text ), std::nullopt, std::move( ctx ) );
    } );
    content.set_function( "plural_text", []( std::string singular, std::string plural,
            const sol::object & context ) {
        std::optional<std::string> ctx = parse_optional_context( context,
            "ccb.content.plural_text" );
        return make_localized_text( std::move( singular ), std::move( plural ), std::move( ctx ) );
    } );
    content.set_function( "text_without_extraction", []( std::string singular,
            sol::optional<std::string> plural, const sol::object & context ) {
        std::optional<std::string> pl = plural ? std::optional<std::string>( std::move( *plural ) ) :
                                        std::nullopt;
        std::optional<std::string> ctx = parse_optional_context( context,
            "ccb.content.text_without_extraction" );
        return make_localized_text( std::move( singular ), std::move( pl ), std::move( ctx ) );
    } );
}

authored_text read_singular_text( const sol::object &value, const std::string &fallback,
                                  const std::string &field )
{
    if( !value.valid() || value.get_type() == sol::type::nil ) {
        return { fallback, std::nullopt };
    }
    if( value.is<localized_text>() ) {
        const localized_text &text = value.as<const localized_text &>();
        if( text.plural ) {
            throw std::runtime_error( field + " does not accept plural text" );
        }
        return { text.singular, text };
    }
    return { value.as<std::string>(), std::nullopt };
}

} // namespace cata::lua_platform::detail

#endif
