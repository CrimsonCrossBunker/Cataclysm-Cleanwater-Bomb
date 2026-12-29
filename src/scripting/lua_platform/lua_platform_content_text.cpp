#include "scripting/lua_platform/lua_platform_content_text.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <stdexcept>
#include <string>
#include <utility>

namespace cata::lua_platform::detail
{

namespace
{

std::optional<std::string> parse_optional_context( const sol::object &context, const char *api )
{
    if( !context.valid() || context.get_type() == sol::type::nil ) {
        return std::nullopt;
    }
    if( context.get_type() == sol::type::string ) {
        return context.as<std::string>();
    }
    const std::string prefix( api );
    if( context.get_type() != sol::type::table ) {
        throw std::invalid_argument( prefix + " context must be a string or { context = string }" );
    }
    const sol::table options = context.as<sol::table>();
    std::optional<std::string> resolved;
    for( const auto &[key, val] : options ) {
        if( key.get_type() != sol::type::string || key.as<std::string>() != "context" ) {
            throw std::invalid_argument( prefix + " context options table only accepts 'context'" );
        }
        if( val.get_type() != sol::type::string ) {
            throw std::invalid_argument( prefix + " context option must be a string" );
        }
        resolved = val.as<std::string>();
    }
    return resolved;
}

localized_text make_content_text( std::string text, const sol::object &ctx )
{
    std::optional<std::string> parsed = parse_optional_context( ctx, "ccb.content.text" );
    return make_localized_text( std::move( text ), std::nullopt, std::move( parsed ) );
}

localized_text make_plural_text( std::string s, std::string p, const sol::object &ctx )
{
    std::optional<std::string> parsed = parse_optional_context( ctx, "ccb.content.plural_text" );
    return make_localized_text( std::move( s ), std::move( p ), std::move( parsed ) );
}

localized_text make_raw_text( std::string s, sol::optional<std::string> p, const sol::object &c )
{
    std::optional<std::string> pl;
    if( p ) {
        pl = std::move( *p );
    }
    const char *const api = "ccb.content.text_without_extraction";
    std::optional<std::string> parsed = parse_optional_context( c, api );
    return make_localized_text( std::move( s ), std::move( pl ), std::move( parsed ) );
}

} // namespace

void install_content_text( sol::table &content )
{
    content.set_function( "text", &make_content_text );
    content.set_function( "plural_text", &make_plural_text );
    content.set_function( "text_without_extraction", &make_raw_text );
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
