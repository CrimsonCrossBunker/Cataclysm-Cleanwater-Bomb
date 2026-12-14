#include "domains/systems/magic_type.h"

#include "domains/systems/color.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/type_id.h"
#include "sim/scripting/domain_content_registries.h"

namespace
{
generic_factory<magic_type> magic_type_factory( "magic_type" );

void load_magic_type_formula_field(
    const JsonObject &formulas, const char *key, std::string &target )
{
    if( !formulas.has_member( key ) ) {
        return;
    }
    target = formulas.get_string( key );
    if( target.empty() || target.find( '\0' ) != std::string::npos ) {
        formulas.throw_error_at( key, "Magic type formula requires a registered Lua handler name" );
    }
}
} // namespace

generic_factory<magic_type> &ccb::domains::registries::magic_type_registry()
{
    return magic_type_factory;
}

template<>
const magic_type &string_id<magic_type>::obj() const
{
    return magic_type_factory.obj( *this );
}

template<>
bool string_id<magic_type>::is_valid() const
{
    return magic_type_factory.is_valid( *this );
}

void magic_type::load_magic_type( const JsonObject &jo, const std::string &src )
{
    magic_type_factory.load( jo, src );
}

void magic_type::finalize_all()
{
    magic_type_factory.finalize();
}

void magic_type::load( const JsonObject &jo, std::string_view src )
{
    src_mod = mod_id( src );

    if( jo.has_string( "energy_source" ) ) {
        mandatory( jo, was_loaded, "energy_source", energy_source );
    } else if( jo.has_object( "energy_source" ) ) {
        const JsonObject jo_energy = jo.get_object( "energy_source" );
        mandatory( jo_energy, was_loaded, "type", energy_source );
        optional( jo_energy, was_loaded, "vitamin", vitamin_energy_source_ );
        optional( jo_energy, was_loaded, "color", energy_color_, nc_color_reader{}, c_cyan );
    }
    if( jo.has_array( "cannot_cast_flags" ) ) {
        for( auto &cannot_cast_flag : jo.get_string_array( "cannot_cast_flags" ) ) {
            cannot_cast_flags.insert( cannot_cast_flag );
        }
    } else if( jo.has_string( "cannot_cast_flags" ) ) {
        cannot_cast_flags.insert( jo.get_string( "cannot_cast_flags" ) );
    }
    optional( jo, was_loaded, "cannot_cast_message", cannot_cast_message );
    optional( jo, was_loaded, "max_book_level", max_book_level );
    optional( jo, was_loaded, "failure_cost_percent", failure_cost_percent, 0.0 );
    optional( jo, was_loaded, "failure_exp_percent", failure_exp_percent, 0.2 );

    if( const auto formulas = jo.get_member_opt( "//ccb_lua_magic_type_formulas" ) ) {
        if( formulas->has_source_file() ) {
            formulas->throw_error( "Lua magic type formula metadata is reserved for ordered Lua definitions" );
        }
        const JsonObject members = formulas->get_object();
        load_magic_type_formula_field( members, "level_for_experience",
                                       lua_level_for_experience_handler );
        load_magic_type_formula_field( members, "experience_for_level",
                                       lua_experience_for_level_handler );
        load_magic_type_formula_field( members, "casting_experience",
                                       lua_casting_experience_handler );
        load_magic_type_formula_field( members, "failure_chance", lua_failure_chance_handler );
        load_magic_type_formula_field( members, "failure_cost", lua_failure_cost_handler );
        load_magic_type_formula_field( members, "failure_experience",
                                       lua_failure_experience_handler );
        lua_formula_mod = std::string( src );
        if( lua_level_for_experience_handler.empty() !=
            lua_experience_for_level_handler.empty() ) {
            formulas->throw_error(
                "Magic type progression requires both get_level_formula and exp_for_level_formula" );
        }
    }
    if( !was_loaded ) {
        if( const auto handler = jo.get_member_opt( "//ccb_lua_magic_type_failure" ) ) {
            if( handler->has_source_file() ) {
                handler->throw_error( "Lua magic type metadata is reserved for ordered Lua definitions" );
            }
            lua_failure_handler = handler->get_string();
            if( lua_failure_handler.empty() || lua_failure_handler.find( '\0' ) != std::string::npos ) {
                handler->throw_error( "A magic type requires a nonempty failure handler name" );
            }
            lua_failure_mod = std::string( src );
        }
    }
}

void magic_type::serialize( JsonOut &json ) const
{
    json.start_object();

    json.member( "type", "magic_type" );
    json.member( "id", id );
    json.member( "src_mod", src_mod );
    json.member( "energy_source", energy_source );
    json.member( "cannot_cast_flags", cannot_cast_flags, std::set<std::string> {} );
    json.member( "cannot_cast_message", cannot_cast_message );
    json.member( "max_book_level", max_book_level );
    json.member( "failure_cost_percent", static_cast<float>( failure_cost_percent ), 0.0f );
    json.member( "failure_exp_percent", static_cast<float>( failure_exp_percent ), 0.2f );

    json.end_object();
}

void magic_type::check_consistency()
{
}

const std::vector<magic_type> &magic_type::get_all()
{
    return magic_type_factory.get_all();
}

void magic_type::reset_all()
{
    magic_type_factory.reset();
}
