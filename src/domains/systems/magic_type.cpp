#include "domains/systems/magic_type.h"

#include "domains/systems/color.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/type_id.h"

#include "domains/systems/debug.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/json.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/systems/math_parser_jmath.h"

// LOADING
// magic_type

namespace
{
generic_factory<magic_type> magic_type_factory( "magic_type" );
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

    optional( jo, was_loaded, "get_level_formula_id", get_level_formula_id );
    optional( jo, was_loaded, "exp_for_level_formula_id", exp_for_level_formula_id );
    if( ( get_level_formula_id.has_value() && !exp_for_level_formula_id.has_value() ) ||
        ( !get_level_formula_id.has_value() && exp_for_level_formula_id.has_value() ) ) {
        debugmsg( "magic_type id:%s has a get_level_formula_id or exp_for_level_formula_id but not the other!  This breaks the calculations for xp/level!",
                  id.c_str() );
    }
    optional( jo, was_loaded, "casting_xp_formula_id", casting_xp_formula_id );
    optional( jo, was_loaded, "failure_chance_formula_id", failure_chance_formula_id );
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
        const std::string cannot_cast_flag = jo.get_string( "cannot_cast_flags" );
        cannot_cast_flags.insert( cannot_cast_flag );
    }
    optional( jo, was_loaded, "cannot_cast_message", cannot_cast_message );
    optional( jo, was_loaded, "max_book_level", max_book_level );
    optional( jo, was_loaded, "failure_cost_percent", failure_cost_percent, 0.0f );
    optional( jo, was_loaded, "failure_exp_percent", failure_exp_percent, 0.2f );

    if( !was_loaded ) {
        if( const auto handler = jo.get_member_opt( "//ccb_lua_magic_type_failure" ) ) {
            if( handler->has_source_file() ) {
                handler->throw_error( "Lua magic type metadata is reserved for ordered Lua definitions" );
            }
            lua_failure_handler = handler->get_string();
            if( lua_failure_handler.empty() || lua_failure_handler.find( '\0' ) != std::string::npos ) {
                handler->throw_error( "A magic type requires a nonempty failure handler name" );
            }
            lua_failure_mod = src;
        }
        if( jo.has_member( "failure_eocs" ) ) {
            static_cast<void>( jo.get_member( "failure_eocs" ) );
        }
    }
}

void magic_type::serialize( JsonOut &json ) const
{
    json.start_object();

    json.member( "type", "magic_type" );
    json.member( "id", id );
    json.member( "src_mod", src_mod );
    json.member( "get_level_formula_id", get_level_formula_id );
    json.member( "exp_for_level_formula_id", exp_for_level_formula_id );
    json.member( "casting_xp_formula_id", casting_xp_formula_id );
    json.member( "failure_chance_formula_id", failure_chance_formula_id );
    json.member( "energy_source", energy_source );
    json.member( "cannot_cast_flags", cannot_cast_flags, std::set<std::string> {} );
    json.member( "cannot_cast_message", cannot_cast_message );
    json.member( "max_book_level", max_book_level );
    json.member( "failure_cost_percent", static_cast<float>( failure_cost_percent.constant() ),
                 0.0f );
    json.member( "failure_exp_percent", static_cast<float>( failure_exp_percent.constant() ),
                 0.2f );
    json.member( "failure_eocs", failure_eocs, std::vector<effect_on_condition_id> {} );

    json.end_object();
}

void magic_type::check_consistency()
{
    for( const magic_type &m_t : get_all() ) {
        if( m_t.exp_for_level_formula_id.has_value() &&
            m_t.exp_for_level_formula_id.value()->num_params != 1 ) {
            debugmsg( "ERROR: %s exp_for_level_formula_id has params that != 1!", m_t.id.c_str() );
        }
        if( m_t.get_level_formula_id.has_value() && m_t.get_level_formula_id.value()->num_params != 1 ) {
            debugmsg( "ERROR: %s get_level_formula_id has params that != 1!", m_t.id.c_str() );
        }
        if( m_t.casting_xp_formula_id.has_value() && m_t.casting_xp_formula_id.value()->num_params != 0 ) {
            debugmsg( "ERROR: %s casting_xp_formula_id has params that != 0!", m_t.id.c_str() );
        }
        if( m_t.failure_chance_formula_id.has_value() &&
            m_t.failure_chance_formula_id.value()->num_params != 0 ) {
            debugmsg( "ERROR: %s failure_chance_formula_id has params that != 0!", m_t.id.c_str() );
        }
    }
}

const std::vector<magic_type> &magic_type::get_all()
{
    return magic_type_factory.get_all();
}

void magic_type::reset_all()
{
    magic_type_factory.reset();
}
