#include "scripting/lua_platform/lua_platform_content_character.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/content_character/impl.h"
#include "scripting/lua_platform/content_character/handles_professions.h"
#include "scripting/lua_platform/content_character/handles_abilities.h"
#include "scripting/lua_platform/content_character/handles_combat_bionics.h"

namespace cata::lua_platform
{
character_content_transaction::character_content_transaction( std::string owner,
        const std::size_t generation ) :
    pimpl_( std::make_unique < impl > ( std::move( owner ), generation ) )
{}

character_content_transaction::~character_content_transaction() = default;

bool character_content_transaction::register_definition( const sol::object &value,
        const int raw_operation )
{
    if( raw_operation < 0 || ( raw_operation > 2 && raw_operation != 4 ) ) {
        throw std::runtime_error( "invalid Platform content operation" );
    }
    if( pimpl_->token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( "content transaction is no longer building" );
    }
    const definition_operation operation = raw_operation == 4 ?
                                           definition_operation::upsert :
                                           static_cast<definition_operation>( raw_operation );
    const auto register_catalog = [this, operation]( auto handle, auto & registrations,
    const char *kind ) {
        content_detail::register_catalog_handle( handle, registrations, pimpl_->token,
            operation, kind );
    };
#define CATA_CHARACTER_REGISTER( handle_type, member, kind ) \
    if( value.is<handle_type>() ) { \
        register_catalog( value.as<handle_type>(), pimpl_->member, kind ); \
        return true; \
    }
    CATA_CHARACTER_REGISTER( profession_definition_handle, professions, "profession" )
    CATA_CHARACTER_REGISTER( profession_group_definition_handle, profession_groups,
                             "profession group" )
    CATA_CHARACTER_REGISTER( widget_definition_handle, widgets, "widget" )
    CATA_CHARACTER_REGISTER( enchantment_definition_handle, enchantments, "enchantment" )
    CATA_CHARACTER_REGISTER( bionic_definition_handle, bionics, "bionic" )
    CATA_CHARACTER_REGISTER( spell_definition_handle, spells, "spell" )
    CATA_CHARACTER_REGISTER( mission_definition_handle, mission_definitions,
                             "mission definition" )
    CATA_CHARACTER_REGISTER( profession_item_substitution_definition_handle,
                             profession_item_substitutions, "profession item substitution" )
    CATA_CHARACTER_REGISTER( profession_item_bonus_definition_handle, profession_item_bonuses,
                             "profession item bonus" )
    CATA_CHARACTER_REGISTER( technique_definition_handle, techniques, "technique" )
    CATA_CHARACTER_REGISTER( martial_art_definition_handle, martial_arts, "martial art" )
    CATA_CHARACTER_REGISTER( magic_type_definition_handle, magic_types, "magic type" )
    CATA_CHARACTER_REGISTER( movement_mode_definition_handle, movement_modes, "movement mode" )
#undef CATA_CHARACTER_REGISTER
    return false;
}


namespace
{

void install_character_usertypes_abilities( sol::table &ccb )
{
    ccb.new_usertype < bionic_definition_handle > (
        "BionicDefinition", sol::no_constructor,
        "id", sol::property( &bionic_definition_handle::id ),
        "activation_spell", &bionic_definition_handle::activation_spell,
        "fuel", &bionic_definition_handle::fuel,
        "enchantment", &bionic_definition_handle::enchantment,
        "martial_art", &bionic_definition_handle::martial_art,
        "proficiency", &bionic_definition_handle::proficiency,
        "passive_item", &bionic_definition_handle::passive_item,
        "toggled_item", &bionic_definition_handle::toggled_item,
        "cancel_mutation", &bionic_definition_handle::cancel_mutation,
        "include_bionic", &bionic_definition_handle::include_bionic,
        "auto_deactivate", &bionic_definition_handle::auto_deactivate,
        "flag", &bionic_definition_handle::flag,
        "environment_protection", &bionic_definition_handle::environment_protection,
        "armor", &bionic_definition_handle::armor,
        "occupies", &bionic_definition_handle::occupies,
        "encumbers", &bionic_definition_handle::encumbers,
        "installable_weapon_flag", &bionic_definition_handle::installable_weapon_flag,
        "replace_bodypart", &bionic_definition_handle::replace_bodypart,
        "conflict_mutation", &bionic_definition_handle::conflict_mutation,
        "give_mutation_when_removed", &bionic_definition_handle::give_mutation_when_removed,
        "learn_spell", &bionic_definition_handle::learn_spell,
        "available_upgrade", &bionic_definition_handle::available_upgrade );
    ccb.new_usertype < spell_definition_handle > (
        "SpellDefinition", sol::no_constructor,
        "id", sol::property( &spell_definition_handle::id ),
        "target", &spell_definition_handle::target,
        "flag", &spell_definition_handle::flag,
        "target_monster", &spell_definition_handle::target_monster,
        "target_species", &spell_definition_handle::target_species,
        "ignore_species", &spell_definition_handle::ignore_species,
        "bodypart", &spell_definition_handle::bodypart,
        "extra_spell", &spell_definition_handle::extra_spell,
        "learn_spell", &spell_definition_handle::learn_spell,
        "stat", &spell_definition_handle::stat,
        "stat_range", &spell_definition_handle::stat_range,
        "dynamic_stat", &spell_definition_handle::dynamic_stat,
        "lua_effect", &spell_definition_handle::lua_effect,
        "lua_impact", &spell_definition_handle::lua_impact,
        "caster_when", &spell_definition_handle::caster_when,
        "target_when", &spell_definition_handle::target_when,
        "progression", &spell_definition_handle::progression );
    ccb.new_usertype < mission_definition_handle > (
        "MissionDefinition", sol::no_constructor,
        "id", sol::property( &mission_definition_handle::id ),
        "origin", &mission_definition_handle::origin,
        "dialogue", &mission_definition_handle::dialogue,
        "reward", &mission_definition_handle::reward,
        "deadline", &mission_definition_handle::deadline,
        "dynamic_deadline", &mission_definition_handle::dynamic_deadline,
        "place_when", &mission_definition_handle::place_when,
        "start_with", &mission_definition_handle::start_with,
        "finish_with", &mission_definition_handle::finish_with,
        "fail_with", &mission_definition_handle::fail_with,
        "complete_when", &mission_definition_handle::complete_when );
    ccb.new_usertype < profession_item_substitution_definition_handle > (
        "ProfessionItemSubstitutionDefinition", sol::no_constructor,
        "id", sol::property( &profession_item_substitution_definition_handle::id ),
        "when", &profession_item_substitution_definition_handle::when );
    ccb.new_usertype < profession_item_bonus_definition_handle > (
        "ProfessionItemBonusDefinition", sol::no_constructor,
        "id", sol::property( &profession_item_bonus_definition_handle::id ),
        "when", &profession_item_bonus_definition_handle::when );
    ccb.new_usertype < technique_definition_handle > (
        "TechniqueDefinition", sol::no_constructor,
        "id", sol::property( &technique_definition_handle::id ),
        "flag", &technique_definition_handle::flag,
        "attack_vector", &technique_definition_handle::attack_vector,
        "style", &technique_definition_handle::style,
        "weapon_category", &technique_definition_handle::weapon_category,
        "damage_multiplier", &technique_definition_handle::damage_multiplier,
        "move_cost_multiplier", &technique_definition_handle::move_cost_multiplier,
        "accuracy_bonus", &technique_definition_handle::accuracy_bonus,
        "requires_skill", &technique_definition_handle::requires_skill,
        "active_when", &technique_definition_handle::active_when,
        "cooldown_duration", &technique_definition_handle::cooldown_duration,
        "charge_damage", &technique_definition_handle::charge_damage,
        "on_apply", &technique_definition_handle::on_apply );
    ccb.new_usertype < martial_art_definition_handle > (
        "MartialArtDefinition", sol::no_constructor,
        "id", sol::property( &martial_art_definition_handle::id ),
        "autolearn", &martial_art_definition_handle::autolearn,
        "technique", &martial_art_definition_handle::technique,
        "weapon", &martial_art_definition_handle::weapon,
        "weapon_category", &martial_art_definition_handle::weapon_category,
        "on", &martial_art_definition_handle::on );
    ccb.new_usertype < magic_type_definition_handle > (
        "MagicTypeDefinition", sol::no_constructor,
        "id", sol::property( &magic_type_definition_handle::id ),
        "cannot_cast_when", &magic_type_definition_handle::cannot_cast_when,
        "progression", &magic_type_definition_handle::progression,
        "casting_experience", &magic_type_definition_handle::casting_experience,
        "failure_chance", &magic_type_definition_handle::failure_chance,
        "failure_cost", &magic_type_definition_handle::failure_cost,
        "failure_experience", &magic_type_definition_handle::failure_experience,
        "on_failure", &magic_type_definition_handle::on_failure );
    ccb.new_usertype < movement_mode_definition_handle > (
        "MovementModeDefinition", sol::no_constructor,
        "id", sol::property( &movement_mode_definition_handle::id ),
        "messages", &movement_mode_definition_handle::messages );
}

template<typename Impl>
void install_character_content_bindings( Impl &tx,
        sol::table &content )
{
    tx.install_profession( content );
    tx.install_profession_group( content );
    tx.install_widget( content );
    tx.install_enchantment( content );
    tx.install_bionic( content );
    tx.install_spell( content );
    tx.install_mission( content );
    tx.install_profession_item_substitution( content );
    tx.install_profession_item_bonus( content );
    tx.install_technique( content );
    tx.install_martial_art( content );
    tx.install_magic_type( content );
    tx.install_movement_mode( content );

    const auto edit_catalog = [&tx]( const std::string & id, auto & registrations,
    const char *kind ) {
        return content_detail::clone_staged_for_edit( id, registrations, tx.token, kind );
    };
#define CATA_CHARACTER_EDIT( lua_name, handle_type, member, kind ) \
    content.set_function( lua_name, [&tx, edit_catalog]( const std::string &id ) { \
        using edited_handle = handle_type; \
        return edited_handle{ edit_catalog( id, tx.member, kind ), tx.token }; \
    } )
    CATA_CHARACTER_EDIT( "edit_profession", profession_definition_handle, professions, "profession" );
    CATA_CHARACTER_EDIT( "edit_profession_group", profession_group_definition_handle,
                         profession_groups, "profession_group" );
    CATA_CHARACTER_EDIT( "edit_widget", widget_definition_handle, widgets, "widget" );
    CATA_CHARACTER_EDIT( "edit_enchantment", enchantment_definition_handle, enchantments,
                         "enchantment" );
    CATA_CHARACTER_EDIT( "edit_bionic", bionic_definition_handle, bionics, "bionic" );
    CATA_CHARACTER_EDIT( "edit_spell", spell_definition_handle, spells, "spell" );
    CATA_CHARACTER_EDIT( "edit_mission", mission_definition_handle,
                         mission_definitions, "mission_definition" );
    CATA_CHARACTER_EDIT( "edit_profession_item_substitution",
                         profession_item_substitution_definition_handle,
                         profession_item_substitutions, "profession_item_substitution" );
    CATA_CHARACTER_EDIT( "edit_profession_item_bonus",
                         profession_item_bonus_definition_handle,
                         profession_item_bonuses, "profession_item_bonus" );
    CATA_CHARACTER_EDIT( "edit_technique", technique_definition_handle, techniques, "technique" );
    CATA_CHARACTER_EDIT( "edit_martial_art", martial_art_definition_handle, martial_arts,
                         "martial_art" );
    CATA_CHARACTER_EDIT( "edit_magic_type", magic_type_definition_handle, magic_types, "magic_type" );
    CATA_CHARACTER_EDIT( "edit_movement_mode", movement_mode_definition_handle,
                         movement_modes, "movement_mode" );
#undef CATA_CHARACTER_EDIT
}

} // namespace

void character_content_transaction::install_lua_api( sol::state &lua, sol::table &ccb,
        sol::table &content )
{
    ccb.new_usertype < profession_definition_handle > (
        "ProfessionDefinition", sol::no_constructor,
        "id", sol::property( &profession_definition_handle::id ),
        "items", &profession_definition_handle::items,
        "requirement", &profession_definition_handle::requirement,
        "skill", &profession_definition_handle::skill,
        "addiction", &profession_definition_handle::addiction,
        "cbm", &profession_definition_handle::cbm,
        "proficiency", &profession_definition_handle::proficiency,
        "recipe", &profession_definition_handle::recipe,
        "trait", &profession_definition_handle::trait,
        "forbid_trait", &profession_definition_handle::forbid_trait,
        "flag", &profession_definition_handle::flag,
        "hobby", &profession_definition_handle::hobby,
        "martial_art", &profession_definition_handle::martial_art,
        "martial_art_choice", &profession_definition_handle::martial_art_choice,
        "pet", &profession_definition_handle::pet,
        "spell", &profession_definition_handle::spell,
        "mission", &profession_definition_handle::mission,
        "on_start", &profession_definition_handle::on_start );
    ccb.new_usertype < profession_group_definition_handle > (
        "ProfessionGroupDefinition", sol::no_constructor,
        "id", sol::property( &profession_group_definition_handle::id ),
        "profession", &profession_group_definition_handle::profession );
    ccb.new_usertype < widget_definition_handle > (
        "WidgetDefinition", sol::no_constructor,
        "id", sol::property( &widget_definition_handle::id ),
        "bodypart", &widget_definition_handle::bodypart,
        "color", &widget_definition_handle::color,
        "break_at", &widget_definition_handle::break_at,
        "child", &widget_definition_handle::child,
        "flag", &widget_definition_handle::flag,
        "clause", &widget_definition_handle::clause,
        "default_clause", &widget_definition_handle::default_clause,
        "custom_value", &widget_definition_handle::custom_value );
    ccb.new_usertype < enchantment_definition_handle > (
        "EnchantmentDefinition", sol::no_constructor,
        "id", sol::property( &enchantment_definition_handle::id ),
        "value", &enchantment_definition_handle::value,
        "skill", &enchantment_definition_handle::skill,
        "custom", &enchantment_definition_handle::custom,
        "encumbrance", &enchantment_definition_handle::encumbrance,
        "max_hp", &enchantment_definition_handle::max_hp,
        "limb_score", &enchantment_definition_handle::limb_score,
        "melee_damage", &enchantment_definition_handle::melee_damage,
        "incoming_damage", &enchantment_definition_handle::incoming_damage,
        "post_armor_damage", &enchantment_definition_handle::post_armor_damage,
        "effect", &enchantment_definition_handle::effect,
        "bodypart_change", &enchantment_definition_handle::bodypart_change,
        "mutation", &enchantment_definition_handle::mutation,
        "hit_you", &enchantment_definition_handle::hit_you,
        "hit_me", &enchantment_definition_handle::hit_me,
        "every", &enchantment_definition_handle::every,
        "vision", &enchantment_definition_handle::vision,
        "active_when", &enchantment_definition_handle::active_when );
    install_character_usertypes_abilities( ccb );
    install_character_content_bindings( *pimpl_, content );
    static_cast < void >( lua );
}

} // namespace cata::lua_platform

#else

namespace cata::lua_platform
{

struct character_content_transaction::impl {};

character_content_transaction::character_content_transaction( std::string, std::size_t ) :
    pimpl_( std::make_unique<impl>() )
{}

character_content_transaction::~character_content_transaction() = default;

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
