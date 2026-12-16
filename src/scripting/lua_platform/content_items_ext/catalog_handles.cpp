#include "scripting/lua_platform/content_items_ext/content_items_ext_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::items_detail
{

void tool_quality_usage( const std::shared_ptr<owner_token> &token,
                         tool_quality_definition_data &def,
                         const std::int64_t level, const std::string &text )
{
    require_building_handle( token, def, "tool quality" );
    if( level < 0 || level > std::numeric_limits<int>::max() || text.empty() ) {
        throw std::runtime_error(
            "tool quality usage requires a non-negative native level and text" );
    }
    def.usages.emplace_back( level, text );
}

void skill_tag( const std::shared_ptr<owner_token> &token, skill_definition_data &def,
                const std::string &value )
{
    require_building_handle( token, def, "skill" );
    if( value.empty() ) {
        throw std::runtime_error( "skill tag cannot be empty" );
    }
    def.tags.insert( value );
}

void skill_companion_practice( const std::shared_ptr<owner_token> &token,
                               skill_definition_data &def,
                               const std::string &id, const std::int64_t weight )
{
    require_building_handle( token, def, "skill" );
    // An empty practice id is a deliberate legacy value: the skill
    // practices itself when no companion skill is specified.
    if( weight < std::numeric_limits<int>::min() ||
        weight > std::numeric_limits<int>::max() ) {
        throw std::runtime_error( "skill companion practice entry is outside the native range" );
    }
    def.companion_practice[id] = weight;
}

void skill_level_description( const std::shared_ptr<owner_token> &token,
                              skill_definition_data &def, const std::int64_t level,
                              const sol::object &theory_value,
                              const sol::optional<sol::object> &practice_value )
{
    require_building_handle( token, def, "skill" );
    authored_text theory = read_singular_text( theory_value, "", "skill theory description" );
    std::optional<authored_text> practice;
    if( practice_value ) {
        practice = read_singular_text( *practice_value, "", "skill practice description" );
    }
    if( level < 0 || level > MAX_SKILL || theory.empty() ) {
        throw std::runtime_error( "skill level description is invalid" );
    }
    // Parse both texts before changing either independent description map.
    def.theory_descriptions[level] = std::move( theory );
    if( practice ) {
        def.practice_descriptions[level] = std::move( *practice );
    }
}

void skill_level_description_practice( const std::shared_ptr<owner_token> &token,
                                       skill_definition_data &def, const std::int64_t level,
                                       const sol::object &practice_value )
{
    require_building_handle( token, def, "skill" );
    authored_text practice = read_singular_text( practice_value, "", "skill practice description" );
    if( level < 0 || level > MAX_SKILL || practice.empty() ) {
        throw std::runtime_error( "skill level description is invalid" );
    }
    def.practice_descriptions[level] = std::move( practice );
}

void skill_requires_all_trait( const std::shared_ptr<owner_token> &token,
                               skill_definition_data &def, const std::string &id )
{
    require_building_handle( token, def, "skill" );
    if( id.empty() ) {
        throw std::runtime_error( "skill required trait id cannot be empty" );
    }
    def.requires_all_traits.insert( id );
}

void skill_requires_any_trait( const std::shared_ptr<owner_token> &token,
                               skill_definition_data &def, const std::string &id )
{
    require_building_handle( token, def, "skill" );
    if( id.empty() ) {
        throw std::runtime_error( "skill required trait id cannot be empty" );
    }
    def.requires_any_traits.insert( id );
}

void skill_attack_time( const std::shared_ptr<owner_token> &token, skill_definition_data &def,
                        const std::int64_t minimum, const std::int64_t base,
                        const std::int64_t reduction_per_level )
{
    require_building_handle( token, def, "skill" );
    if( minimum < 0 || base < minimum ||
        base > std::numeric_limits<int>::max() ||
        reduction_per_level < 0 || reduction_per_level > std::numeric_limits<int>::max() ) {
        throw std::runtime_error( "skill attack timing is outside the native range" );
    }
    def.attack_min_time = minimum;
    def.attack_base_time = base;
    def.attack_reduction_per_level = reduction_per_level;
}

void skill_companion_rank_factors( const std::shared_ptr<owner_token> &token,
                                   skill_definition_data &def, const std::int64_t combat,
                                   const std::int64_t survival, const std::int64_t industry )
{
    require_building_handle( token, def, "skill" );
    const auto in_range = []( const std::int64_t value ) {
        return value >= std::numeric_limits<int>::min() &&
               value <= std::numeric_limits<int>::max();
    };
    if( !in_range( combat ) || !in_range( survival ) || !in_range( industry ) ) {
        throw std::runtime_error( "skill companion rank factor is outside the native range" );
    }
    def.companion_combat_rank_factor = combat;
    def.companion_survival_rank_factor = survival;
    def.companion_industry_rank_factor = industry;
}

void vitamin_weight_micrograms( const std::shared_ptr<owner_token> &token,
                                vitamin_definition_data &def, const std::int64_t value )
{
    require_building_handle( token, def, "vitamin" );
    if( value <= 0 || value > std::numeric_limits<int>::max() ) {
        throw std::runtime_error( "vitamin unit weight is outside the native range" );
    }
    def.weight_micrograms = value;
}

void vitamin_deficiency_range( const std::shared_ptr<owner_token> &token,
                               vitamin_definition_data &def,
                               const std::int64_t start, const std::int64_t end )
{
    require_building_handle( token, def, "vitamin" );
    if( start < std::numeric_limits<int>::min() || start > std::numeric_limits<int>::max() ||
        end < std::numeric_limits<int>::min() || end > std::numeric_limits<int>::max() ) {
        throw std::runtime_error( "vitamin deficiency range is outside the native range" );
    }
    def.disease.emplace_back( start, end );
}

void vitamin_excess_range( const std::shared_ptr<owner_token> &token,
                           vitamin_definition_data &def,
                           const std::int64_t start, const std::int64_t end )
{
    require_building_handle( token, def, "vitamin" );
    if( start < std::numeric_limits<int>::min() || start > std::numeric_limits<int>::max() ||
        end < std::numeric_limits<int>::min() || end > std::numeric_limits<int>::max() ) {
        throw std::runtime_error( "vitamin excess range is outside the native range" );
    }
    def.disease_excess.emplace_back( start, end );
}

void vitamin_decays_into( const std::shared_ptr<owner_token> &token,
                          vitamin_definition_data &def,
                          const std::string &id, const std::int64_t rate )
{
    require_building_handle( token, def, "vitamin" );
    if( id.empty() || rate < std::numeric_limits<int>::min() ||
        rate > std::numeric_limits<int>::max() ) {
        throw std::runtime_error( "vitamin decay requires an id and a signed native proportion" );
    }
    def.decays_into.emplace_back( id, rate );
}

void vitamin_flag( const std::shared_ptr<owner_token> &token, vitamin_definition_data &def,
                   const std::string &id )
{
    require_building_handle( token, def, "vitamin" );
    if( id.empty() ) {
        throw std::runtime_error( "vitamin flag cannot be empty" );
    }
    def.flags.insert( id );
}

void json_flag_conflicts_with( const std::shared_ptr<owner_token> &token,
                               json_flag_definition_data &def, const std::string &id )
{
    require_building_handle( token, def, "JSON flag" );
    if( id.empty() ) {
        throw std::runtime_error( "JSON flag conflict id cannot be empty" );
    }
    def.conflicts.insert( id );
}

void damage_type_derived( const std::shared_ptr<owner_token> &token,
                          damage_type_definition_data &def,
                          const std::string &id, const double factor )
{
    require_building_handle( token, def, "damage type" );
    if( id.empty() || !std::isfinite( factor ) ) {
        throw std::runtime_error( "derived damage requires an id and finite factor" );
    }
    def.derived_from = id;
    def.derived_factor = factor;
}

void damage_type_immune_character_flag( const std::shared_ptr<owner_token> &token,
                                        damage_type_definition_data &def, const std::string &id )
{
    require_building_handle( token, def, "damage type" );
    if( id.empty() ) {
        throw std::runtime_error( "damage immunity flag cannot be empty" );
    }
    def.character_immune_flags.insert( id );
}

void damage_type_immune_monster_flag( const std::shared_ptr<owner_token> &token,
                                      damage_type_definition_data &def, const std::string &id )
{
    require_building_handle( token, def, "damage type" );
    if( id.empty() ) {
        throw std::runtime_error( "damage immunity flag cannot be empty" );
    }
    def.monster_immune_flags.insert( id );
}

void damage_type_on_hit( const std::shared_ptr<owner_token> &token,
                         damage_type_definition_data &def, const std::string &handler_id )
{
    require_building_handle( token, def, "damage type" );
    if( handler_id.empty() ) {
        throw std::runtime_error( "damage on-hit handler id cannot be empty" );
    }
    def.on_hit_handler = handler_id;
}

void damage_type_on_damage( const std::shared_ptr<owner_token> &token,
                            damage_type_definition_data &def, const std::string &handler_id )
{
    require_building_handle( token, def, "damage type" );
    if( handler_id.empty() ) {
        throw std::runtime_error( "damage on-damage handler id cannot be empty" );
    }
    def.on_damage_handler = handler_id;
}

void item_category_priority_zone( const std::shared_ptr<owner_token> &token,
                                  item_category_definition_data &def, const std::string &zone,
                                  const sol::table &flags, const bool filthy )
{
    require_building_handle( token, def, "item category" );
    if( zone.empty() ) {
        throw std::runtime_error( "item category priority zone id cannot be empty" );
    }
    item_category_priority_definition priority;
    priority.zone = zone;
    priority.filthy = filthy;
    const std::size_t count = require_dense_array(
                                  flags, "item category priority flags", 0, 128 );
    for( std::size_t index = 1; index <= count; ++index ) {
        const std::string flag = flags.raw_get<std::string>( index );
        if( flag.empty() ) {
            throw std::runtime_error( "item category priority flag cannot be empty" );
        }
        priority.flags.insert( flag );
    }
    def.priority_zones.push_back( std::move( priority ) );
}

void crafting_category_subcategory( const std::shared_ptr<owner_token> &token,
                                    crafting_category_definition_data &def, const std::string &id )
{
    require_building_handle( token, def, "recipe category" );
    if( id.empty() ) {
        throw std::runtime_error( "recipe subcategory id cannot be empty" );
    }
    def.subcategories.push_back( id );
}

void proficiency_requires( const std::shared_ptr<owner_token> &token,
                           proficiency_definition_data &def, const std::string &id )
{
    require_building_handle( token, def, "proficiency" );
    if( id.empty() || id == def.id ) {
        throw std::runtime_error( "proficiency prerequisite must be another non-empty id" );
    }
    def.required.insert( id );
}

void proficiency_bonus( const std::shared_ptr<owner_token> &token,
                        proficiency_definition_data &def,
                        const std::string &category, const std::string &attribute,
                        const double value )
{
    require_building_handle( token, def, "proficiency" );
    if( category.empty() || attribute.empty() || !std::isfinite( value ) ) {
        throw std::runtime_error( "proficiency bonus requires a category, attribute, and finite value" );
    }
    def.bonuses.push_back( { category, attribute, value } );
}

void weapon_category_proficiency( const std::shared_ptr<owner_token> &token,
                                  weapon_category_definition_data &def, const std::string &id )
{
    require_building_handle( token, def, "weapon category" );
    if( id.empty() ) {
        throw std::runtime_error( "weapon category proficiency id cannot be empty" );
    }
    def.proficiencies.push_back( id );
}

std::shared_ptr<tool_quality_definition_data> build_tool_quality_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    require_building_tx( token );
    auto definition = std::make_shared<tool_quality_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->name = read_text_option( options, "name",
    { definition->id, std::nullopt }, "tool quality name" );
    return definition;
}

std::shared_ptr<skill_display_definition_data> build_skill_display_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    require_building_tx( token );
    auto definition = std::make_shared<skill_display_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->label = read_singular_text( options.get<sol::object>( "label" ),
                                            definition->id, "skill display label" );
    return definition;
}

std::shared_ptr<skill_definition_data> build_skill_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    require_building_tx( token );
    auto definition = std::make_shared<skill_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->name = read_singular_text( options.get<sol::object>( "name" ),
                                           definition->id, "skill name" );
    definition->description = read_singular_text( options.get<sol::object>( "description" ),
        "", "skill description" );
    definition->display_category = options.get_or( "display_category", std::string( "none" ) );
    definition->sort_rank = options.get_or<std::int64_t>( "sort_rank", 1000000 );
    definition->teachable = options.get_or( "teachable", true );
    definition->obsolete = options.get_or( "obsolete", false );
    definition->consumes_focus = options.get_or( "consumes_focus", true );
    return definition;
}

std::shared_ptr<vitamin_definition_data> build_vitamin_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    require_building_tx( token );
    auto definition = std::make_shared<vitamin_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->name = read_text_option( options, "name",
    { definition->id, std::nullopt }, "vitamin name" );
    definition->type = options.get_or( "kind", std::string( "vitamin" ) );
    definition->deficiency = options.get_or( "deficiency", std::string() );
    definition->excess = options.get_or( "excess", std::string() );
    definition->minimum = options.get_or<std::int64_t>( "minimum", 0 );
    definition->maximum = options.get_or<std::int64_t>( "maximum", 0 );
    definition->rate_turns = options.get_or<std::int64_t>( "rate_turns", 1 );
    return definition;
}

std::shared_ptr<json_flag_definition_data> build_json_flag_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    require_building_tx( token );
    auto definition = std::make_shared<json_flag_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->info = read_text_option( options, "info", {}, "JSON flag info" );
    definition->restriction = read_text_option( options, "restriction", {},
        "JSON flag restriction" );
    definition->name = read_text_option( options, "name", {}, "JSON flag name" );
    definition->item_prefix = read_text_option( options, "item_prefix", {},
        "JSON flag item prefix" );
    definition->item_suffix = read_text_option( options, "item_suffix", {},
        "JSON flag item suffix" );
    definition->requires_flag = options.get_or( "requires_flag", std::string() );
    definition->taste_modifier = options.get_or<std::int64_t>( "taste_modifier", 0 );
    definition->inherit = options.get_or( "inherit", true );
    definition->craft_inherit = options.get_or( "craft_inherit", false );
    return definition;
}

std::shared_ptr<damage_type_definition_data> build_damage_type_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    require_building_tx( token );
    auto definition = std::make_shared<damage_type_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->name = read_text_option( options, "name",
    { definition->id, std::nullopt }, "damage type name" );
    definition->skill = options.get_or( "skill", std::string() );
    definition->magic_color = options.get_or( "magic_color", std::string( "black" ) );
    definition->melee_only = options.get_or( "melee_only", false );
    definition->physical = options.get_or( "physical", false );
    definition->monster_difficulty = options.get_or( "monster_difficulty", false );
    definition->no_resist = options.get_or( "no_resist", false );
    definition->edged = options.get_or( "edged", false );
    definition->environmental = options.get_or( "environmental", false );
    definition->material_required = options.get_or( "material_required", false );
    definition->bash_conversion_factor = options.get_or(
            "bash_conversion_factor", definition->physical ? 0.5 : 0.1 );
    definition->melee_crit_dmg_mult = options.get_or( "melee_crit_dmg_mult", 0.0 );
    definition->melee_crit_dmg_mult_per_skill = options.get_or(
            "melee_crit_dmg_mult_per_skill", 0.0 );
    definition->melee_crit_armor_mult = options.get_or( "melee_crit_armor_mult", 1.0 );
    definition->melee_crit_armor_penetration = options.get_or(
            "melee_crit_armor_penetration", 0.0 );
    return definition;
}

std::shared_ptr<ammunition_type_definition_data> build_ammunition_type_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    require_building_tx( token );
    auto definition = std::make_shared<ammunition_type_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->name = read_text_option( options, "name",
    { definition->id, std::nullopt }, "ammunition type name" );
    definition->default_item = options.get_or( "default_item", std::string() );
    return definition;
}

std::shared_ptr<item_category_definition_data> build_item_category_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    require_building_tx( token );
    auto definition = std::make_shared<item_category_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->header = read_text_option( options, "header",
    { definition->id, std::nullopt }, "item category header" );
    definition->noun = read_text_option( options, "noun", definition->header,
                                         "item category noun" );
    definition->sort_rank = options.get_or<std::int64_t>( "sort_rank", 0 );
    definition->spawn_rate = options.get_or( "spawn_rate", 1.0 );
    definition->zone = options.get_or( "zone", std::string() );
    return definition;
}

std::shared_ptr<crafting_category_definition_data> build_crafting_category_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    require_building_tx( token );
    auto definition = std::make_shared<crafting_category_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->hidden = options.get_or( "hidden", false );
    definition->practice = options.get_or( "practice", false );
    definition->building = options.get_or( "building", false );
    definition->wildcard = options.get_or( "wildcard", false );
    return definition;
}

std::shared_ptr<proficiency_category_definition_data> build_proficiency_category_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    require_building_tx( token );
    auto definition = std::make_shared<proficiency_category_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->name = read_text_option( options, "name",
    { definition->id, std::nullopt }, "proficiency category name" );
    definition->description = read_text_option( options, "description", {},
        "proficiency category description" );
    return definition;
}

std::shared_ptr<proficiency_definition_data> build_proficiency_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    require_building_tx( token );
    auto definition = std::make_shared<proficiency_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->name = read_text_option( options, "name",
    { definition->id, std::nullopt }, "proficiency name" );
    definition->description = read_text_option( options, "description", {},
        "proficiency description" );
    definition->category = options.get_or( "category", std::string() );
    definition->time_to_learn_turns = options.get_or<std::int64_t>(
                                          "time_to_learn_turns", 35996400 );
    definition->time_multiplier = options.get_or( "time_multiplier", 2.0 );
    definition->skill_penalty = options.get_or( "skill_penalty", 1.0 );
    definition->weakpoint_bonus = options.get_or( "weakpoint_bonus", 0.0 );
    definition->weakpoint_penalty = options.get_or( "weakpoint_penalty", 0.0 );
    definition->can_learn = options.get_or( "can_learn", false );
    definition->ignore_focus = options.get_or( "ignore_focus", false );
    definition->teachable = options.get_or( "teachable", true );
    return definition;
}

std::shared_ptr<weapon_category_definition_data> build_weapon_category_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    require_building_tx( token );
    auto definition = std::make_shared<weapon_category_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->name = read_text_option( options, "name",
    { definition->id, std::nullopt }, "weapon category name" );
    return definition;
}

} // namespace cata::lua_platform::items_detail

#endif // CATA_ENABLE_LUA_PLATFORM
