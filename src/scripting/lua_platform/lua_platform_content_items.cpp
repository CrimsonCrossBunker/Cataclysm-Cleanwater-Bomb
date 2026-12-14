#include "scripting/lua_platform/lua_platform_content_items.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/content_items/catalog_handle_structs.h"

namespace cata::lua_platform
{

#define CI_CATALOG_LIST( X ) \
    X( "ToolQuality", "edit_tool_quality", tool_quality_definition_handle, build_tool_quality_definition, tool_qualities, "tool_quality", "tool quality" ) \
    X( "SkillDisplay", "edit_skill_display", skill_display_definition_handle, build_skill_display_definition, skill_displays, "skill_display", "skill display category" ) \
    X( "Skill", "edit_skill", skill_definition_handle, build_skill_definition, skills, "skill", "skill" ) \
    X( "Vitamin", "edit_vitamin", vitamin_definition_handle, build_vitamin_definition, vitamins, "vitamin", "vitamin" ) \
    X( "JsonFlag", "edit_json_flag", json_flag_definition_handle, build_json_flag_definition, json_flags, "json_flag", "JSON flag" ) \
    X( "DamageType", "edit_damage_type", damage_type_definition_handle, build_damage_type_definition, damage_types, "damage_type", "damage type" ) \
    X( "Material", "edit_material", material_definition_handle, build_material_definition, materials, "material", "material" ) \
    X( "AmmunitionType", "edit_ammunition_type", ammunition_type_definition_handle, build_ammunition_type_definition, ammunition_types, "ammunition_type", "ammunition type" ) \
    X( "ItemCategory", "edit_item_category", item_category_definition_handle, build_item_category_definition, item_categories, "item_category", "item category" ) \
    X( "RecipeCategory", "edit_recipe_category", crafting_category_definition_handle, build_crafting_category_definition, crafting_categories, "recipe_category", "recipe category" ) \
    X( "ProficiencyCategory", "edit_proficiency_category", proficiency_category_definition_handle, build_proficiency_category_definition, proficiency_categories, "proficiency_category", "proficiency category" ) \
    X( "Proficiency", "edit_proficiency", proficiency_definition_handle, build_proficiency_definition, proficiencies, "proficiency", "proficiency" ) \
    X( "WeaponCategory", "edit_weapon_category", weapon_category_definition_handle, build_weapon_category_definition, weapon_categories, "weapon_category", "weapon category" ) \
    X( "Requirement", "edit_requirement", requirement_definition_handle, build_requirement_definition, requirements, "requirement", "requirement" ) \
    X( "RecipeGroup", "edit_recipe_group", recipe_group_definition_handle, build_recipe_group_definition, recipe_groups, "recipe_group", "recipe group" ) \
    X( "ScentType", "edit_scent_type", scent_type_definition_handle, build_scent_type_definition, scent_types, "scent_type", "scent type" ) \
    X( "ItemGroup", "edit_item_group", item_group_definition_handle, build_item_group_definition, item_groups, "item_group", "item group" ) \
    X( "AmmoEffect", "edit_ammo_effect", ammo_effect_definition_handle, build_ammo_effect_definition, ammo_effects, "ammo_effect", "ammo effect" )

items_content_transaction::items_content_transaction( std::string owner,
        const std::size_t generation ) :
    pimpl_( std::make_unique<impl>( std::move( owner ), generation ) )
{}

items_content_transaction::~items_content_transaction() = default;

namespace
{

void install_items_usertypes_item_def( sol::table &ccb )
{
    using H = item_definition_handle;
    ccb.new_usertype<item_definition_handle>(
        "ItemDefinition", sol::no_constructor, "id", sol::property( &H::id ),
        "mass_grams", &H::mass, "mass_milligrams", &H::mass_milligrams,
        "volume_ml", &H::volume, "price_cents", &H::price,
        "price_postapoc_cents", &H::price_postapoc, "melee_damage", &H::melee,
        "clear_melee_damage", &H::clear_melee_damage, "throwing_damage", &H::throwing_damage,
        "throw_correction", &H::throw_correction, "adjust_measurements", &H::adjust_measurements,
        "adjust_melee_damage", &H::adjust_melee_damage, "magazine_ammo", &H::magazine_ammo,
        "magazine_capacity", &H::magazine_capacity, "material", &H::material,
        "replace_material", &H::replace_material, "fault", &H::fault,
        "fault_group", &H::fault_group, "mounted_charge", &H::mounted_charge,
        "clear_mounted_charge", &H::clear_mounted_charge, "quality", &H::quality,
        "adjust_quality", &H::adjust_quality, "flag", &H::flag,
        "clear_flags", &H::clear_flags, "variants", &H::variants,
        "conditional_names", &H::conditional_names, "ammunition", &H::ammunition,
        "comestible", &H::comestible, "vitamin", &H::vitamin,
        "book", &H::book, "tool", &H::tool, "magazine_well", &H::magazine_well,
        "armor", &H::armor, "armor_portion", &H::armor_portion,
        "container_pocket", &H::container_pocket, "magazine_pocket", &H::magazine_pocket,
        "file_storage_pocket", &H::file_storage_pocket, "deploy_furniture", &H::deploy_furniture,
        "deploy_appliance", &H::deploy_appliance, "reveal_map", &H::reveal_map,
        "native_use", &H::native_use, "link_cable", &H::link_cable,
        "deploy_monster", &H::deploy_monster, "firestarter", &H::firestarter,
        "place_trap", &H::place_trap, "message_on_use", &H::message_on_use,
        "capture_creature", &H::capture_creature, "heal", &H::heal,
        "cast_spell", &H::cast_spell, "cast_spell_on_expiry", &H::cast_spell_on_expiry,
        "play_instrument", &H::play_instrument, "assemble_ammo_belt", &H::assemble_ammo_belt,
        "transform_on_use", &H::transform_on_use, "transform_into", &H::transform_into,
        "activate_effects", &H::activate_effects, "ammo_pocket", &H::ammo_pocket,
        "passive_enchantment", &H::passive_enchantment, "teach_spells", &H::teach_spells,
        "martial_arts_manual", &H::martial_arts_manual, "clear_use_actions", &H::clear_use_actions,
        "on_use", &H::on_use, "clear_tick_actions", &H::clear_tick_actions,
        "native_on_tick", &H::native_on_tick, "native_on_expiry", &H::native_on_expiry,
        "transform_on_tick", &H::transform_on_tick, "sound_on_tick", &H::sound_on_tick,
        "music_on_tick", &H::music_on_tick, "on_tick", &H::on_tick,
        "on_consume", &H::on_consume );
}

void install_items_usertypes_recipes_groups( sol::table &ccb )
{
    ccb.new_usertype<recipe_definition_handle>(
        "RecipeDefinition", sol::no_constructor,
        "id", sol::property( &recipe_definition_handle::id ),
        "duration_moves", &recipe_definition_handle::duration,
        "result_charges", &recipe_definition_handle::result_charges,
        "component", &recipe_definition_handle::component,
        "component_any", &recipe_definition_handle::component_any,
        "tool", &recipe_definition_handle::tool,
        "tool_charges", &recipe_definition_handle::tool_charges,
        "tool_any", &recipe_definition_handle::tool_any,
        "quality", &recipe_definition_handle::quality,
        "quality_any", &recipe_definition_handle::quality_any,
        "learn_by_disassembly", &recipe_definition_handle::learn_by_disassembly,
        "requires_skill", &recipe_definition_handle::requires_skill,
        "requires_stat", &recipe_definition_handle::requires_stat,
        "requirement", &recipe_definition_handle::requirement,
        "proficiency", &recipe_definition_handle::proficiency,
        "book", &recipe_definition_handle::book,
        "learn_automatically", &recipe_definition_handle::learn_automatically,
        "batch_discount", &recipe_definition_handle::batch_discount,
        "batch_setup", &recipe_definition_handle::batch_setup,
        "step", &recipe_definition_handle::step,
        "camp_blueprint", &recipe_definition_handle::camp_blueprint,
        "byproduct", &recipe_definition_handle::byproduct,
        "byproducts_from_group", &recipe_definition_handle::byproducts_from_group,
        "remove_result_flag", &recipe_definition_handle::remove_result_flag,
        "on_complete", &recipe_definition_handle::on_complete );
    ccb.new_usertype<plant_lifecycle_definition_handle>(
        "PlantLifecycleDefinition", sol::no_constructor,
        "id", sol::property( &plant_lifecycle_definition_handle::id ),
        "on", &plant_lifecycle_definition_handle::on );
    ccb.new_usertype<nested_recipe_category_definition_handle>(
        "NestedRecipeCategoryDefinition", sol::no_constructor,
        "id", sol::property( &nested_recipe_category_definition_handle::id ),
        "requires_skill", &nested_recipe_category_definition_handle::requires_skill,
        "recipe", &nested_recipe_category_definition_handle::recipe );
    ccb.new_usertype<requirement_definition_handle>(
        "RequirementDefinition", sol::no_constructor,
        "id", sol::property( &requirement_definition_handle::id ),
        "component", &requirement_definition_handle::component,
        "component_any", &requirement_definition_handle::component_any,
        "tool", &requirement_definition_handle::tool,
        "tool_charges", &requirement_definition_handle::tool_charges,
        "tool_any", &requirement_definition_handle::tool_any,
        "quality", &requirement_definition_handle::quality,
        "quality_any", &requirement_definition_handle::quality_any );
    ccb.new_usertype<recipe_group_definition_handle>(
        "RecipeGroupDefinition", sol::no_constructor,
        "id", sol::property( &recipe_group_definition_handle::id ),
        "recipe", &recipe_group_definition_handle::recipe,
        "terrain", &recipe_group_definition_handle::terrain,
        "terrain_parameter", &recipe_group_definition_handle::terrain_parameter );
    ccb.new_usertype<scent_type_definition_handle>(
        "ScentTypeDefinition", sol::no_constructor,
        "id", sol::property( &scent_type_definition_handle::id ),
        "receptive_species", &scent_type_definition_handle::receptive_species );
    ccb.new_usertype<butchery_requirement_definition_handle>(
        "ButcheryRequirementDefinition", sol::no_constructor,
        "id", sol::property( &butchery_requirement_definition_handle::id ),
        "requirement", &butchery_requirement_definition_handle::requirement );
    ccb.new_usertype<item_migration_definition_handle>( "ItemMigrationDefinition",
            sol::no_constructor );
    ccb.new_usertype<item_action_definition_handle>(
        "ItemActionDefinition", sol::no_constructor,
        "id", sol::property( &item_action_definition_handle::id ) );
    ccb.new_usertype<item_group_definition_handle>(
        "ItemGroupDefinition", sol::no_constructor,
        "id", sol::property( &item_group_definition_handle::id ),
        "item", &item_group_definition_handle::item,
        "group", &item_group_definition_handle::group,
        "entry", &item_group_definition_handle::entry );
    ccb.new_usertype<ammo_effect_definition_handle>(
        "AmmoEffectDefinition", sol::no_constructor,
        "id", sol::property( &ammo_effect_definition_handle::id ),
        "field_burst", &ammo_effect_definition_handle::field_burst,
        "trail", &ammo_effect_definition_handle::trail,
        "on_hit", &ammo_effect_definition_handle::on_hit,
        "area_effect", &ammo_effect_definition_handle::area_effect,
        "explosion", &ammo_effect_definition_handle::explosion,
        "shrapnel", &ammo_effect_definition_handle::shrapnel,
        "flashbang", &ammo_effect_definition_handle::flashbang,
        "emp", &ammo_effect_definition_handle::emp,
        "foamcrete", &ammo_effect_definition_handle::foamcrete,
        "spell", &ammo_effect_definition_handle::spell,
        "cast_spells_on_miss", &ammo_effect_definition_handle::cast_spells_on_miss,
        "impact_policy", &ammo_effect_definition_handle::impact_policy );
}

template<typename Impl>
void install_items_content_bindings( Impl *const tx,
                                     sol::table &content )
{
    const auto bind_ctor = [&]( const char *name, auto tag, auto builder ) {
        using H = std::decay_t<decltype( tag )>;
        content.set_function( name, [tx, builder]( const sol::table & options ) {
            return H{ builder( tx->token, options ), tx->token };
        } );
    };
    const auto bind_cat = [&]( const char *ctor, const char *edit, auto tag,
    auto builder, auto & vec, const char *kind ) {
        using H = std::decay_t<decltype( tag )>;
        bind_ctor( ctor, tag, builder );
        content.set_function( edit, [tx, &vec, kind]( const std::string & id ) {
            return H{ content_detail::clone_staged_for_edit( id, vec, tx->token, kind ), tx->token };
        } );
    };
    const auto bind_stage = [&]( const char *name, auto tag, auto & vec,
    const definition_operation op, const char *kind ) {
        using H = std::decay_t<decltype( tag )>;
        content.set_function( name, [tx, &vec, op, kind]( const H & handle ) {
            content_detail::register_catalog_handle( handle, vec, tx->token, op, kind );
        } );
    };
#define CI_BIND( C, E, H, B, V, K, N ) bind_cat( C, E, H{}, B, tx->V, K );
    CI_CATALOG_LIST( CI_BIND )
#undef CI_BIND
#define CI_CTOR( N, H, B ) bind_ctor( N, H{}, B );
    CI_CTOR( "Item", item_definition_handle, build_item_definition )
    CI_CTOR( "ItemMigration", item_migration_definition_handle, build_item_migration_definition )
    CI_CTOR( "Recipe", recipe_definition_handle, build_recipe_definition )
    CI_CTOR( "PlantLifecycle", plant_lifecycle_definition_handle, build_plant_lifecycle_definition )
    CI_CTOR( "NestedRecipeCategory", nested_recipe_category_definition_handle,
             build_nested_recipe_category_definition )
    CI_CTOR( "ButcheryRequirement", butchery_requirement_definition_handle,
             build_butchery_requirement_definition )
    CI_CTOR( "ItemAction", item_action_definition_handle, build_item_action_definition )
#undef CI_CTOR
    content.set_function( "retire_recipe", [tx]( const std::string & id, const std::string & res ) {
        retire_recipe_definition( tx->token, tx->recipes, id, res );
    } );
    content.set_function( "upsert_uncraft", [tx]( const recipe_definition_handle & h ) {
        stage_uncraft_recipe( tx->token, tx->recipes, h.definition, h.token );
    } );
    content.set_function( "merge_requirement", [tx]( const requirement_definition_handle & h,
    const sol::optional<requirement_definition_handle> &alt ) {
        stage_merged_requirement( tx->token, tx->requirements, h.definition, h.token,
                                  alt ? alt->definition : nullptr, alt ? alt->token : nullptr );
    } );
#define CI_STAGE( N, H, V, O, K ) bind_stage( N, H{}, tx->V, definition_operation::O, K );
    CI_STAGE( "extend_item_group", item_group_definition_handle, item_groups, extend, "item group" )
    CI_STAGE( "upsert_item_group", item_group_definition_handle, item_groups, upsert, "item group" )
    CI_STAGE( "upsert_json_flag", json_flag_definition_handle, json_flags, upsert, "JSON flag" )
    CI_STAGE( "upsert_ammunition_type", ammunition_type_definition_handle, ammunition_types,
              upsert, "ammunition type" )
    CI_STAGE( "upsert_item", item_definition_handle, items, upsert, "item" )
#undef CI_STAGE
    content.set_function( "edit_item", [tx]( const std::string & id ) {
        return item_definition_handle{ clone_item_for_edit( tx->token, tx->items, id ), tx->token };
    } );
    content.set_function( "edit_recipe", [tx]( const std::string & id ) {
        return recipe_definition_handle{
            clone_recipe_for_edit( tx->token, tx->recipes, id, false ), tx->token };
    } );
    content.set_function( "edit_nested_recipe_category", [tx]( const std::string & id ) {
        return nested_recipe_category_definition_handle{
            clone_recipe_for_edit( tx->token, tx->recipes, id, true ), tx->token };
    } );
}

} // namespace

void items_content_transaction::install_lua_api( sol::state &lua, sol::table &ccb,
        sol::table &content )
{
    detail::install_content_text( content );
    ccb.new_usertype<tool_quality_definition_handle>(
        "ToolQualityDefinition", sol::no_constructor,
        "id", sol::property( &tool_quality_definition_handle::id ),
        "usage", &tool_quality_definition_handle::usage );
    ccb.new_usertype<skill_display_definition_handle>(
        "SkillDisplayDefinition", sol::no_constructor,
        "id", sol::property( &skill_display_definition_handle::id ) );
    ccb.new_usertype<skill_definition_handle>(
        "SkillDefinition", sol::no_constructor,
        "id", sol::property( &skill_definition_handle::id ),
        "tag", &skill_definition_handle::tag,
        "companion_practice", &skill_definition_handle::companion_practice,
        "level_description", &skill_definition_handle::level_description,
        "level_description_practice", &skill_definition_handle::level_description_practice,
        "requires_all_trait", &skill_definition_handle::requires_all_trait,
        "requires_any_trait", &skill_definition_handle::requires_any_trait,
        "attack_time", &skill_definition_handle::attack_time,
        "companion_rank_factors", &skill_definition_handle::companion_rank_factors );
    ccb.new_usertype<vitamin_definition_handle>(
        "VitaminDefinition", sol::no_constructor,
        "id", sol::property( &vitamin_definition_handle::id ),
        "weight_micrograms", &vitamin_definition_handle::weight_micrograms,
        "deficiency_range", &vitamin_definition_handle::deficiency_range,
        "excess_range", &vitamin_definition_handle::excess_range,
        "decays_into", &vitamin_definition_handle::decays_into,
        "flag", &vitamin_definition_handle::flag );
    ccb.new_usertype<json_flag_definition_handle>(
        "JsonFlagDefinition", sol::no_constructor,
        "id", sol::property( &json_flag_definition_handle::id ),
        "conflicts_with", &json_flag_definition_handle::conflicts_with );
    ccb.new_usertype<damage_type_definition_handle>(
        "DamageTypeDefinition", sol::no_constructor,
        "id", sol::property( &damage_type_definition_handle::id ),
        "derived", &damage_type_definition_handle::derived,
        "immune_character_flag", &damage_type_definition_handle::immune_character_flag,
        "immune_monster_flag", &damage_type_definition_handle::immune_monster_flag,
        "on_hit", &damage_type_definition_handle::on_hit,
        "on_damage", &damage_type_definition_handle::on_damage );
    ccb.new_usertype<material_definition_handle>(
        "MaterialDefinition", sol::no_constructor,
        "id", sol::property( &material_definition_handle::id ),
        "resistance", &material_definition_handle::resistance,
        "vitamin", &material_definition_handle::vitamin,
        "damage_adjective", &material_definition_handle::damage_adjective,
        "burn", &material_definition_handle::burn,
        "burn_product", &material_definition_handle::burn_product,
        "fuel", &material_definition_handle::fuel,
        "fuel_explosion", &material_definition_handle::fuel_explosion );
    ccb.new_usertype<ammunition_type_definition_handle>(
        "AmmunitionTypeDefinition", sol::no_constructor,
        "id", sol::property( &ammunition_type_definition_handle::id ) );
    ccb.new_usertype<item_category_definition_handle>(
        "ItemCategoryDefinition", sol::no_constructor,
        "id", sol::property( &item_category_definition_handle::id ),
        "priority_zone", &item_category_definition_handle::priority_zone );
    ccb.new_usertype<crafting_category_definition_handle>(
        "RecipeCategoryDefinition", sol::no_constructor,
        "id", sol::property( &crafting_category_definition_handle::id ),
        "subcategory", &crafting_category_definition_handle::subcategory );
    ccb.new_usertype<proficiency_category_definition_handle>(
        "ProficiencyCategoryDefinition", sol::no_constructor,
        "id", sol::property( &proficiency_category_definition_handle::id ) );
    ccb.new_usertype<proficiency_definition_handle>(
        "ProficiencyDefinition", sol::no_constructor,
        "id", sol::property( &proficiency_definition_handle::id ),
        "requires", &proficiency_definition_handle::requires,
        "bonus", &proficiency_definition_handle::bonus );
    ccb.new_usertype<weapon_category_definition_handle>(
        "WeaponCategoryDefinition", sol::no_constructor,
        "id", sol::property( &weapon_category_definition_handle::id ),
        "proficiency", &weapon_category_definition_handle::proficiency );
    install_items_usertypes_item_def( ccb );
    install_items_usertypes_recipes_groups( ccb );
    install_items_content_bindings( pimpl_.get(), content );
    static_cast<void>( lua );
}

requirement_data items_content_transaction::read_inline_requirement( const sol::object &value )
const
{
    if( !value.is<requirement_definition_handle>() ) {
        throw std::runtime_error( "inline requirements must use a Requirement builder" );
    }
    const auto handle = value.as<requirement_definition_handle>();
    if( handle.token != pimpl_->token ) {
        throw std::runtime_error( "inline requirements must come from the same Mod" );
    }
    require_building_handle( handle.token, *handle.definition, "inline requirement" );
    if( !handle.definition->id.empty() || !handle.definition->name.empty() ) {
        throw std::runtime_error( "inline requirements cannot have an id or a name" );
    }
    return native_requirement_groups( *handle.definition );
}

bool items_content_transaction::register_definition( const sol::object &value,
        const int raw_operation )
{
    if( raw_operation < 0 || ( raw_operation > 2 && raw_operation != 4 ) ) {
        throw std::runtime_error( "invalid Platform content operation" );
    }
    const definition_operation operation = static_cast<definition_operation>( raw_operation );
    require_building_tx( pimpl_->token );
    const void *const mt = lua_object_metatable_key( value );
    if( mt != nullptr ) {
        const auto cached = pimpl_->mt_dispatch.find( mt );
        if( cached != pimpl_->mt_dispatch.end() && cached->second( value, operation ) ) {
            return true;
        }
    }
    impl *const self = pimpl_.get();
    const auto install_dispatch = [&]( auto dispatch ) {
        if( mt != nullptr ) {
            self->mt_dispatch[mt] = dispatch;
        }
        dispatch( value, operation );
        return true;
    };
    const auto try_catalog = [&]( const auto & tag, auto & registrations,
    const char *kind, const bool add_only = false ) -> bool {
        using handle_type = std::decay_t<decltype( tag )>;
        if( !value.is<handle_type>() )
        {
            return false;
        }
        return install_dispatch( [self, &registrations, kind, add_only](
        const sol::object & v, const definition_operation op ) -> bool {
            if( !v.is<handle_type>() )
        {
            return false;
        }
        if( add_only && op != definition_operation::add )
        {
            throw std::runtime_error( "plant lifecycle definitions can only be added" );
            }
            content_detail::register_catalog_handle(
                v.as<handle_type>(), registrations, self->token, op, kind );
            return true;
        } );
    };
    if( value.is<item_migration_definition_handle>() ) {
        return install_dispatch( [self]( const sol::object & v, const definition_operation op ) -> bool {
            if( !v.is<item_migration_definition_handle>() )
        {
            return false;
        }
        const auto handle = v.as<item_migration_definition_handle>();
        stage_item_migration( self->token, self->item_migrations, handle.definition, handle.token, op );
        return true;
    } );
    }
#define CI_TRY( C, E, H, B, V, K, N ) try_catalog( H{}, self->V, N ) ||
    return try_catalog( item_definition_handle {}, self->items, "item" ) ||
           try_catalog( recipe_definition_handle{}, self->recipes, "recipe" ) ||
           CI_CATALOG_LIST( CI_TRY )
           try_catalog( nested_recipe_category_definition_handle{}, self->recipes,
                        "nested recipe category" ) ||
           try_catalog( butchery_requirement_definition_handle{},
                        self->butchery_requirement_entries, "butchery requirement" ) ||
           try_catalog( item_action_definition_handle{}, self->item_actions, "item action" ) ||
           try_catalog( plant_lifecycle_definition_handle{}, self->plant_lifecycles,
                        "plant lifecycle", true );
#undef CI_TRY
}

#undef CI_CATALOG_LIST

} // namespace cata::lua_platform

#else

namespace cata::lua_platform
{

struct items_content_transaction::impl {};

items_content_transaction::items_content_transaction( std::string, std::size_t ) :
    pimpl_( std::make_unique<impl>() )
{}

items_content_transaction::~items_content_transaction() = default;

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
