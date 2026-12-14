#include "scripting/lua_platform/runtime/transaction_impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <cmath>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "domains/combat/damage.h"
#include "domains/crafting/clothing_mod.h"
#include "domains/systems/type_id.h"
#include "item.h"

namespace cata::lua_platform
{

namespace
{

using runtime_detail::bash_damage_profile_definition_data;
using runtime_detail::clothing_mod_definition_data;
using runtime_detail::clothing_modifier_definition_data;
using runtime_detail::require_valid_definition_id;
using runtime_detail::transaction_validation_context;
using runtime_detail::validate_definition_operation;

void validate_bash_damage_profiles(
    const std::vector<runtime_detail::bash_damage_profile_registration> &bash_damage_profiles,
    const transaction_validation_context &ctx )
{
    std::set<std::string> bash_damage_profile_ids;
    for( const runtime_detail::bash_damage_profile_registration &entry : bash_damage_profiles ) {
        const bash_damage_profile_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "bash damage profile" );
        if( !bash_damage_profile_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "bash damage profile '" + definition.id +
                                      "' is registered more than once per transaction" );
        }
        for( const auto &[damage_id, multiplier] : definition.factors ) {
            if( damage_id.empty() || !std::isfinite( multiplier ) || multiplier < 0.0 ) {
                throw std::runtime_error( "bash damage profile '" + definition.id +
                                          "' has an invalid factor" );
            }
            if( ctx.check_engine_state && ctx.staged_items.damage_types.count( damage_id ) == 0 &&
                !damage_type_id( damage_id ).is_valid() ) {
                throw std::runtime_error( "bash damage profile '" + definition.id +
                                          "' references unknown damage type '" +
                                          damage_id + "'" );
            }
        }
        validate_definition_operation( entry.operation,
                                       bash_damage_profile_id( definition.id ).is_valid(),
                                       definition.id, "bash damage profile",
                                       ctx.check_engine_state );
    }
}

void validate_clothing_mods(
    const std::vector<runtime_detail::clothing_mod_registration> &clothing_mods,
    const transaction_validation_context &ctx )
{
    static const std::set<std::string> valid_stats = {
        "acid", "fire", "bash", "cut", "bullet", "encumbrance", "warmth"
    };
    std::set<std::string> clothing_mod_ids;
    for( const runtime_detail::clothing_mod_registration &entry : clothing_mods ) {
        const clothing_mod_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "clothing modification" );
        if( definition.flag.empty() || definition.material_item.empty() ||
            definition.apply_prompt.empty() || definition.remove_prompt.empty() ||
            definition.modifiers.empty() ||
            !clothing_mod_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "clothing modification '" + definition.id +
                                      "' requires flag, material item, prompts, modifiers, and one registration" );
        }
        if( ctx.check_engine_state && ctx.staged_items.json_flags.count( definition.flag ) == 0 &&
            !flag_id( definition.flag ).is_valid() ) {
            throw std::runtime_error( "clothing modification '" + definition.id +
                                      "' references unknown flag '" + definition.flag + "'" );
        }
        if( ctx.check_engine_state && ctx.staged_items.items.count( definition.material_item ) == 0 &&
            !item::type_is_defined( itype_id( definition.material_item ) ) ) {
            throw std::runtime_error( "clothing modification '" + definition.id +
                                      "' references unknown material item '" +
                                      definition.material_item + "'" );
        }
        for( const clothing_modifier_definition_data &modifier : definition.modifiers ) {
            if( valid_stats.count( modifier.stat ) == 0 ||
                !std::isfinite( modifier.amount ) ) {
                throw std::runtime_error( "clothing modification '" + definition.id +
                                          "' has an invalid modifier" );
            }
        }
        validate_definition_operation( entry.operation,
                                       clothing_mod_id( definition.id ).is_valid(),
                                       definition.id, "clothing modification",
                                       ctx.check_engine_state );
    }
}

} // namespace

void content_transaction::impl::validate_profiles(
    const runtime_detail::transaction_validation_context &ctx ) const
{
    validate_bash_damage_profiles( bash_damage_profiles, ctx );
    validate_clothing_mods( clothing_mods, ctx );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
