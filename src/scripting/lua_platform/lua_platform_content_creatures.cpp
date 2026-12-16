#include "scripting/lua_platform/lua_platform_content_creatures.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/content_creatures/impl.h"
#include "scripting/lua_platform/content_creatures/handles_effects.h"
#include "scripting/lua_platform/content_creatures/handles_combat_wounds.h"
#include "scripting/lua_platform/content_creatures/handles_body.h"
#include "scripting/lua_platform/content_creatures/handles_c.h"
#include "scripting/lua_platform/content_creatures/handles_d.h"

namespace cata::lua_platform
{
creatures_content_transaction::creatures_content_transaction( std::string owner,
        const std::size_t generation ) :
    pimpl_( std::make_unique<impl>( std::move( owner ), generation ) )
{}

creatures_content_transaction::~creatures_content_transaction() = default;

namespace
{

void install_creatures_usertypes_monsters_mutations( sol::table &ccb )
{
    ccb.new_usertype<wound_fix_definition_handle>(
        "WoundFixDefinition", sol::no_constructor,
        "id", sol::property( &wound_fix_definition_handle::id ),
        "name", &wound_fix_definition_handle::name,
        "description", &wound_fix_definition_handle::description,
        "success_message", &wound_fix_definition_handle::success_message,
        "skill", &wound_fix_definition_handle::skill,
        "proficiency", &wound_fix_definition_handle::proficiency,
        "removes", &wound_fix_definition_handle::removes,
        "adds", &wound_fix_definition_handle::adds,
        "requires", &wound_fix_definition_handle::requires );
    ccb.new_usertype<anatomy_definition_handle>(
        "AnatomyDefinition", sol::no_constructor,
        "id", sol::property( &anatomy_definition_handle::id ),
        "part", &anatomy_definition_handle::part );
    ccb.new_usertype<body_graph_definition_handle>(
        "BodyGraphDefinition", sol::no_constructor,
        "id", sol::property( &body_graph_definition_handle::id ),
        "row", &body_graph_definition_handle::row,
        "part", &body_graph_definition_handle::part );
    ccb.new_usertype<monster_definition_handle>(
        "MonsterDefinition", sol::no_constructor,
        "id", sol::property( &monster_definition_handle::id ),
        "name", &monster_definition_handle::name,
        "plural_name", &monster_definition_handle::plural_name,
        "description", &monster_definition_handle::description,
        "material", &monster_definition_handle::material,
        "species", &monster_definition_handle::species,
        "category", &monster_definition_handle::category,
        "flag", &monster_definition_handle::flag,
        "armor", &monster_definition_handle::armor,
        "melee_damage", &monster_definition_handle::melee_damage,
        "attack", &monster_definition_handle::attack,
        "on_attack", &monster_definition_handle::on_attack,
        "weakpoint_set", &monster_definition_handle::weakpoint_set,
        "weakpoint_family", &monster_definition_handle::weakpoint_family,
        "emission", &monster_definition_handle::emission,
        "starting_ammo", &monster_definition_handle::starting_ammo,
        "track_scent", &monster_definition_handle::track_scent,
        "ignore_scent", &monster_definition_handle::ignore_scent,
        "regeneration_modifier", &monster_definition_handle::regeneration_modifier,
        "goal", &monster_definition_handle::goal,
        "anger_trigger", &monster_definition_handle::anger_trigger,
        "fear_trigger", &monster_definition_handle::fear_trigger,
        "placate_trigger", &monster_definition_handle::placate_trigger,
        "on_death", &monster_definition_handle::on_death );
    ccb.new_usertype<morale_type_definition_handle>(
        "MoraleTypeDefinition", sol::no_constructor,
        "id", sol::property( &morale_type_definition_handle::id ),
        "text", &morale_type_definition_handle::text );
    ccb.new_usertype<disease_type_definition_handle>(
        "DiseaseTypeDefinition", sol::no_constructor,
        "id", sol::property( &disease_type_definition_handle::id ),
        "affected_body_part", &disease_type_definition_handle::affected_body_part );
    ccb.new_usertype<monster_flag_definition_handle>(
        "MonsterFlagDefinition", sol::no_constructor,
        "id", sol::property( &monster_flag_definition_handle::id ) );
    ccb.new_usertype<species_definition_handle>(
        "SpeciesDefinition", sol::no_constructor,
        "id", sol::property( &species_definition_handle::id ),
        "description", &species_definition_handle::description,
        "footsteps", &species_definition_handle::footsteps,
        "flag", &species_definition_handle::flag,
        "anger", &species_definition_handle::anger,
        "fear", &species_definition_handle::fear,
        "placate", &species_definition_handle::placate );
    ccb.new_usertype<emission_definition_handle>(
        "EmissionDefinition", sol::no_constructor,
        "id", sol::property( &emission_definition_handle::id ),
        "profile", &emission_definition_handle::profile );
    ccb.new_usertype<monster_faction_definition_handle>(
        "MonsterFactionDefinition", sol::no_constructor,
        "id", sol::property( &monster_faction_definition_handle::id ),
        "attitude", &monster_faction_definition_handle::attitude );
    ccb.new_usertype<mutation_type_definition_handle>(
        "MutationTypeDefinition", sol::no_constructor,
        "id", sol::property( &mutation_type_definition_handle::id ) );
    ccb.new_usertype<connect_group_definition_handle>(
        "ConnectGroupDefinition", sol::no_constructor,
        "id", sol::property( &connect_group_definition_handle::id ) );
    ccb.new_usertype<mutation_category_definition_handle>(
        "MutationCategoryDefinition", sol::no_constructor,
        "id", sol::property( &mutation_category_definition_handle::id ),
        "name", &mutation_category_definition_handle::name,
        "mutagen_message", &mutation_category_definition_handle::mutagen_message );
    ccb.new_usertype<mutation_definition_handle>(
        "MutationDefinition", sol::no_constructor,
        "id", sol::property( &mutation_definition_handle::id ),
        "name", &mutation_definition_handle::name,
        "description", &mutation_definition_handle::description,
        "activation_message", &mutation_definition_handle::activation_message,
        "variant", &mutation_definition_handle::variant,
        "transform", &mutation_definition_handle::transform,
        "personality", &mutation_definition_handle::personality,
        "relationship", &mutation_definition_handle::relationship,
        "integer_value", sol::overload(
            []( mutation_definition_handle & self, const std::string & kind,
                const std::string & id,
    const std::int64_t amount ) -> mutation_definition_handle & {
        return self.integer_value( kind, id, amount );
    },
    []( mutation_definition_handle & self, const std::string & kind,
        const std::int64_t amount ) -> mutation_definition_handle & {
        return self.integer_value( kind, amount );
    } ),
    "decimal_value", &mutation_definition_handle::decimal_value,
    "vitamin_absorption", &mutation_definition_handle::vitamin_absorption,
    "wet_protection", &mutation_definition_handle::wet_protection,
    "armor", &mutation_definition_handle::armor,
    "attack", &mutation_definition_handle::attack,
    "reflex", &mutation_definition_handle::reflex,
    "comfort", &mutation_definition_handle::comfort );
}

} // namespace

void creatures_content_transaction::install_lua_api( sol::state &lua, sol::table &ccb,
        sol::table &content )
{
    ccb.new_usertype<behavior_definition_handle>(
        "BehaviorDefinition", sol::no_constructor,
        "id", sol::property( &behavior_definition_handle::id ),
        "child", &behavior_definition_handle::child,
        "when", &behavior_definition_handle::when,
        "when_native", &behavior_definition_handle::when_native,
        "score", &behavior_definition_handle::score,
        "score_native", &behavior_definition_handle::score_native );
    ccb.new_usertype<effect_type_definition_handle>(
        "EffectTypeDefinition", sol::no_constructor,
        "id", sol::property( &effect_type_definition_handle::id ),
        "name", &effect_type_definition_handle::name,
        "description", &effect_type_definition_handle::description,
        "reduced_description", &effect_type_definition_handle::reduced_description,
        "apply_message", &effect_type_definition_handle::apply_message,
        "decay_message", &effect_type_definition_handle::decay_message,
        "miss_message", &effect_type_definition_handle::miss_message,
        "flag", &effect_type_definition_handle::flag,
        "immune_character_flag", &effect_type_definition_handle::immune_character_flag,
        "immune_bodypart_flag", &effect_type_definition_handle::immune_bodypart_flag,
        "resist_trait", &effect_type_definition_handle::resist_trait,
        "resist_effect", &effect_type_definition_handle::resist_effect,
        "resist_optional_effect", &effect_type_definition_handle::resist_optional_effect,
        "removes_effect", &effect_type_definition_handle::removes_effect,
        "removes_optional_effect", &effect_type_definition_handle::removes_optional_effect,
        "blocks_effect", &effect_type_definition_handle::blocks_effect,
        "blocks_optional_effect", &effect_type_definition_handle::blocks_optional_effect,
        "death_chance", &effect_type_definition_handle::death_chance,
        "monster_death_chance", &effect_type_definition_handle::monster_death_chance,
        "modifier", &effect_type_definition_handle::modifier,
        "vitamin", &effect_type_definition_handle::vitamin,
        "limb_score", &effect_type_definition_handle::limb_score,
        "on_hit_effect_duration", &effect_type_definition_handle::on_hit_effect_duration,
        "enchantment", &effect_type_definition_handle::enchantment );
    ccb.new_usertype<monster_attack_definition_handle>(
        "MonsterAttackDefinition", sol::no_constructor,
        "id", sol::property( &monster_attack_definition_handle::id ),
        "policy", &monster_attack_definition_handle::policy,
        "melee", &monster_attack_definition_handle::melee,
        "on_hit", &monster_attack_definition_handle::on_hit );
    ccb.new_usertype<weakpoint_set_definition_handle>(
        "WeakpointSetDefinition", sol::no_constructor,
        "id", sol::property( &weakpoint_set_definition_handle::id ),
        "weakpoint", &weakpoint_set_definition_handle::weakpoint,
        "armor_multiplier", &weakpoint_set_definition_handle::armor_multiplier,
        "armor_penalty", &weakpoint_set_definition_handle::armor_penalty,
        "damage_multiplier", &weakpoint_set_definition_handle::damage_multiplier,
        "critical_multiplier", &weakpoint_set_definition_handle::critical_multiplier,
        "effect", &weakpoint_set_definition_handle::effect );
    ccb.new_usertype<field_type_definition_handle>(
        "FieldTypeDefinition", sol::no_constructor,
        "id", sol::property( &field_type_definition_handle::id ),
        "intensity", &field_type_definition_handle::intensity,
        "effect", &field_type_definition_handle::effect,
        "immune_monster", &field_type_definition_handle::immune_monster,
        "block_monster", &field_type_definition_handle::block_monster );
    ccb.new_usertype<sub_body_part_definition_handle>(
        "SubBodyPartDefinition", sol::no_constructor,
        "id", sol::property( &sub_body_part_definition_handle::id ),
        "name", &sub_body_part_definition_handle::name,
        "plural_name", &sub_body_part_definition_handle::plural_name,
        "location_under", &sub_body_part_definition_handle::location_under,
        "unarmed_damage", &sub_body_part_definition_handle::unarmed_damage );
    ccb.new_usertype<wound_type_definition_handle>(
        "WoundDefinition", sol::no_constructor,
        "id", sol::property( &wound_type_definition_handle::id ),
        "name", &wound_type_definition_handle::name,
        "plural_name", &wound_type_definition_handle::plural_name,
        "description", &wound_type_definition_handle::description,
        "damage_type", &wound_type_definition_handle::damage_type,
        "limb_score", &wound_type_definition_handle::limb_score,
        "progression", &wound_type_definition_handle::progression,
        "require_body_part_type", &wound_type_definition_handle::require_body_part_type,
        "forbid_body_part_type", &wound_type_definition_handle::forbid_body_part_type );
    ccb.new_usertype<body_part_definition_handle>(
        "BodyPartDefinition", sol::no_constructor,
        "id", sol::property( &body_part_definition_handle::id ),
        "name", &body_part_definition_handle::name,
        "plural_name", &body_part_definition_handle::plural_name,
        "accusative", &body_part_definition_handle::accusative,
        "plural_accusative", &body_part_definition_handle::plural_accusative,
        "heading", &body_part_definition_handle::heading,
        "plural_heading", &body_part_definition_handle::plural_heading,
        "encumbrance_text", &body_part_definition_handle::encumbrance_text,
        "hp_bar_text", &body_part_definition_handle::hp_bar_text,
        "sub_part", &body_part_definition_handle::sub_part,
        "limb_type", &body_part_definition_handle::limb_type,
        "armor", &body_part_definition_handle::armor,
        "unarmed_damage", &body_part_definition_handle::unarmed_damage,
        "flag", &body_part_definition_handle::flag,
        "conditional_flag", &body_part_definition_handle::conditional_flag,
        "technique", &body_part_definition_handle::technique,
        "weight_encumbrance", &body_part_definition_handle::weight_encumbrance,
        "hit_effect", &body_part_definition_handle::hit_effect,
        "limb_score", &body_part_definition_handle::limb_score,
        "quality", &body_part_definition_handle::quality );
    install_creatures_usertypes_monsters_mutations( ccb );
    pimpl_->install_builders( content );
    static_cast<void>( lua );
}

bool creatures_content_transaction::register_definition( const sol::object &value,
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

#define CATA_CREATURES_REGISTER( handle_type, member, kind ) \
    if( value.is<handle_type>() ) { \
        register_catalog( value.as<handle_type>(), pimpl_->member, kind ); \
        return true; \
    }
    CATA_CREATURES_REGISTER( behavior_definition_handle, behaviors, "behavior" )
    CATA_CREATURES_REGISTER( effect_type_definition_handle, effect_types, "effect type" )
    CATA_CREATURES_REGISTER( monster_attack_definition_handle, monster_attacks, "monster attack" )
    CATA_CREATURES_REGISTER( weakpoint_set_definition_handle, weakpoint_sets, "weakpoint set" )
    CATA_CREATURES_REGISTER( field_type_definition_handle, field_types, "field type" )
    CATA_CREATURES_REGISTER( sub_body_part_definition_handle, sub_body_parts, "sub body part" )
    CATA_CREATURES_REGISTER( wound_type_definition_handle, wound_types, "wound" )
    CATA_CREATURES_REGISTER( body_part_definition_handle, body_parts, "body part" )
    CATA_CREATURES_REGISTER( wound_fix_definition_handle, wound_fixes, "wound fix" )
    CATA_CREATURES_REGISTER( anatomy_definition_handle, anatomies, "anatomy" )
    CATA_CREATURES_REGISTER( body_graph_definition_handle, body_graphs, "body graph" )
    CATA_CREATURES_REGISTER( monster_definition_handle, monsters, "monster" )
    CATA_CREATURES_REGISTER( morale_type_definition_handle, morale_types, "morale type" )
    CATA_CREATURES_REGISTER( disease_type_definition_handle, disease_types, "disease type" )
    CATA_CREATURES_REGISTER( monster_flag_definition_handle, monster_flags, "monster flag" )
    CATA_CREATURES_REGISTER( species_definition_handle, species, "species" )
    CATA_CREATURES_REGISTER( emission_definition_handle, emissions, "emission" )
    CATA_CREATURES_REGISTER( monster_faction_definition_handle, monster_factions,
                             "monster faction" )
    CATA_CREATURES_REGISTER( mutation_type_definition_handle, mutation_types, "mutation type" )
    CATA_CREATURES_REGISTER( connect_group_definition_handle, connect_groups, "connect group" )
    CATA_CREATURES_REGISTER( mutation_category_definition_handle, mutation_categories,
                             "mutation category" )
    CATA_CREATURES_REGISTER( mutation_definition_handle, mutations, "mutation" )
#undef CATA_CREATURES_REGISTER
    return false;
}


} // namespace cata::lua_platform

#else

namespace cata::lua_platform
{

struct creatures_content_transaction::impl {};

creatures_content_transaction::creatures_content_transaction( std::string, std::size_t ) :
    pimpl_( std::make_unique<impl>() )
{}

creatures_content_transaction::~creatures_content_transaction() = default;

} // namespace cata::lua_platform

#endif // !CATA_ENABLE_LUA_PLATFORM
