#include "scripting/lua_platform/content_character/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

namespace
{

void hash_id_list( std::uint64_t &state, const char *key,
                   const std::vector<std::string> &ids )
{
    hash_part( state, key );
    hash_part( state, std::to_string( ids.size() ) );
    for( const std::string &id : ids ) {
        hash_part( state, id );
    }
}

void append_technique_fingerprint(
    const std::vector<technique_registration> &techniques, std::uint64_t &state )
{
    for( const technique_registration &entry : techniques ) {
        hash_part( state, "technique" );
        hash_part( state, operation_name( entry.operation ) );
        const technique_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.name );
        hash_part( state, value.description );
        hash_part( state, value.avatar_message );
        hash_part( state, value.npc_message );
        hash_part( state, value.crit_tec ? "crit_tec" : "not_crit_tec" );
        hash_part( state, value.crit_ok ? "crit_ok" : "not_crit_ok" );
        hash_part( state, value.manual_activation ? "manual_activation" : "automatic_only" );
        hash_part( state, std::to_string( value.cooldown_seconds ) );
        hash_part( state, value.cooldown_handler );
        hash_part( state, std::to_string( value.cooldown_turns ) );
        hash_part( state, value.grapple_action );
        hash_part( state, std::to_string( value.grapple_power ) );
        hash_part( state, std::to_string( value.grapple_stamina ) );
        hash_part( state, std::to_string( value.grapple_cooldown_turns ) );
        hash_part( state, value.grapple_handler );
        hash_part( state, value.position_handler );
        hash_part( state, std::to_string( value.move_cost_multiplier ) );
        hash_part( state, std::to_string( value.accuracy_bonus ) );
        for( const std::string &category : value.weapon_categories ) {
            hash_part( state, category );
        }
        for( const auto &[type, multiplier] : value.damage_multipliers ) {
            hash_part( state, type );
            hash_part( state, std::to_string( multiplier ) );
        }
        hash_part( state, value.wall_adjacent ? "wall_adjacent" : "not_wall_adjacent" );
        hash_part( state, value.reach_tec ? "reach_tec" : "not_reach_tec" );
        hash_part( state, value.reach_ok ? "reach_ok" : "not_reach_ok" );
        hash_part( state, value.needs_ammo ? "needs_ammo" : "no_ammo" );
        hash_part( state, value.defensive ? "defensive" : "offensive" );
        hash_part( state, value.disarms ? "disarms" : "no_disarm" );
        hash_part( state, value.take_weapon ? "take_weapon" : "leave_weapon" );
        hash_part( state, value.side_switch ? "side_switch" : "no_side_switch" );
        hash_part( state, value.dummy ? "dummy" : "real" );
        hash_part( state, value.dodge_counter ? "dodge_counter" : "no_dodge_counter" );
        hash_part( state, value.block_counter ? "block_counter" : "no_block_counter" );
        hash_part( state, value.miss_recovery ? "miss_recovery" : "no_miss_recovery" );
        hash_part( state, value.grab_break ? "grab_break" : "no_grab_break" );
        hash_part( state, std::to_string( value.weighting ) );
        hash_part( state, std::to_string( value.repeat_min ) );
        hash_part( state, std::to_string( value.repeat_max ) );
        hash_part( state, std::to_string( value.down_dur ) );
        hash_part( state, std::to_string( value.stun_dur ) );
        hash_part( state, std::to_string( value.knockback_dist ) );
        hash_part( state, std::to_string( value.knockback_spread ) );
        hash_part( state, value.knockback_follow ? "knockback_follow" : "no_knockback_follow" );
        hash_part( state, value.aoe );
        hash_part( state, value.unarmed_allowed ? "unarmed_allowed" : "no_unarmed" );
        hash_part( state, value.melee_allowed ? "melee_allowed" : "no_melee" );
        hash_part( state, value.strictly_unarmed ? "strictly_unarmed" : "not_strictly_unarmed" );
        for( const std::string &flag : value.flags ) {
            hash_part( state, flag );
        }
        for( const std::string &vector : value.attack_vectors ) {
            hash_part( state, vector );
        }
        hash_part( state, "styles" );
        for( const std::string &style : value.styles ) {
            hash_part( state, style );
        }
        for( const auto &[skill, level] : value.min_skills ) {
            hash_part( state, skill );
            hash_part( state, std::to_string( level ) );
        }
        hash_part( state, value.condition_handler );
        hash_part( state, value.charge_damage_handler );
        hash_part( state, value.apply_handler );
    }
}

void append_martial_art_fingerprint(
    const std::vector<martial_art_registration> &martial_arts, std::uint64_t &state )
{
    for( const martial_art_registration &entry : martial_arts ) {
        hash_part( state, "martial_art" );
        hash_part( state, operation_name( entry.operation ) );
        const martial_art_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.name );
        hash_part( state, value.description );
        hash_part( state, value.initiate_avatar );
        hash_part( state, value.initiate_npc );
        hash_part( state, std::to_string( value.priority ) );
        hash_part( state, value.primary_skill );
        hash_part( state, std::to_string( value.learn_difficulty ) );
        hash_part( state, value.teachable ? "teachable" : "not_teachable" );
        hash_part( state, std::to_string( value.arm_block ) );
        hash_part( state, std::to_string( value.leg_block ) );
        hash_part( state, value.arm_block_with_bio_armor_arms ? "bio_arm_block" : "no_bio_arm_block" );
        hash_part( state, value.leg_block_with_bio_armor_legs ? "bio_leg_block" : "no_bio_leg_block" );
        hash_part( state, value.strictly_unarmed ? "strictly_unarmed" : "not_strictly_unarmed" );
        hash_part( state, value.strictly_melee ? "strictly_melee" : "not_strictly_melee" );
        hash_part( state, value.allow_all_weapons ? "all_weapons" : "limited_weapons" );
        hash_part( state, value.force_unarmed ? "force_unarmed" : "allow_weapon" );
        hash_part( state, value.prevent_weapon_blocking ? "no_weapon_block" : "weapon_block" );
        for( const auto &[skill, level] : value.autolearn_skills ) {
            hash_part( state, skill );
            hash_part( state, std::to_string( level ) );
        }
        for( const std::string &technique : value.techniques ) {
            hash_part( state, technique );
        }
        for( const std::string &weapon : value.weapons ) {
            hash_part( state, weapon );
        }
        for( const std::string &category : value.weapon_categories ) {
            hash_part( state, category );
        }
        for( const auto &[phase, handler_id] : value.handlers ) {
            hash_part( state, phase );
            hash_part( state, handler_id );
        }
    }
}

void append_profession_fingerprint(
    const std::vector<profession_registration> &professions, std::uint64_t &state )
{
    for( const profession_registration &entry : professions ) {
        hash_part( state, "profession" );
        hash_part( state, operation_name( entry.operation ) );
        const profession_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.name_male );
        hash_part( state, value.name_female );
        hash_part( state, value.description_male );
        hash_part( state, value.description_female );
        hash_part( state, std::to_string( value.points ) );
        hash_part( state, value.starting_cash ?
                   std::to_string( *value.starting_cash ) : "no_starting_cash" );
        hash_part( state, value.npc_background );
        hash_part( state, value.chargen_allow_npc ? "npc" : "no_npc" );
        hash_part( state, std::to_string( value.age_lower ) );
        hash_part( state, std::to_string( value.age_upper ) );
        hash_part( state, value.starting_vehicle );
        hash_part( state, value.items_both );
        hash_part( state, value.items_male );
        hash_part( state, value.items_female );
        hash_part( state, value.no_bonus );
        for( const std::string &achievement : value.requirements ) {
            hash_part( state, "requirement" );
            hash_part( state, achievement );
        }
        hash_part( state, value.hard_requirement ? "hard" : "soft" );
        for( const auto &[skill, level] : value.skills ) {
            hash_part( state, "skill" );
            hash_part( state, skill );
            hash_part( state, std::to_string( level ) );
        }
        for( const profession_addiction_definition_data &addiction : value.addictions ) {
            hash_part( state, "addiction" );
            hash_part( state, addiction.type );
            hash_part( state, std::to_string( addiction.intensity ) );
        }
        for( const std::string &bionic : value.cbms ) {
            hash_part( state, "cbm" );
            hash_part( state, bionic );
        }
        for( const std::string &proficiency : value.proficiencies ) {
            hash_part( state, "proficiency" );
            hash_part( state, proficiency );
        }
        for( const std::string &recipe : value.recipes ) {
            hash_part( state, "recipe" );
            hash_part( state, recipe );
        }
        for( const profession_trait_definition_data &trait : value.traits ) {
            hash_part( state, "trait" );
            hash_part( state, trait.trait );
            hash_part( state, trait.variant );
        }
        for( const std::string &trait : value.forbidden_traits ) {
            hash_part( state, "forbidden_trait" );
            hash_part( state, trait );
        }
        for( const std::string &flag : value.flags ) {
            hash_part( state, "flag" );
            hash_part( state, flag );
        }
        hash_part( state, value.hobbies_whitelist ? "hobby_whitelist" : "hobby_blacklist" );
        for( const std::string &hobby : value.hobbies ) {
            hash_part( state, hobby );
        }
        for( const std::string &style : value.martial_arts ) {
            hash_part( state, "martial_art" );
            hash_part( state, style );
        }
        hash_part( state, std::to_string( value.martial_arts_choice_amount ) );
        for( const std::string &style : value.martial_arts_choices ) {
            hash_part( state, "martial_art_choice" );
            hash_part( state, style );
        }
        for( const auto &[monster, amount] : value.pets ) {
            hash_part( state, "pet" );
            hash_part( state, monster );
            hash_part( state, std::to_string( amount ) );
        }
        for( const auto &[spell, level] : value.spells ) {
            hash_part( state, "spell" );
            hash_part( state, spell );
            hash_part( state, std::to_string( level ) );
        }
        for( const std::string &mission : value.missions ) {
            hash_part( state, "mission" );
            hash_part( state, mission );
        }
        hash_part( state, value.subtype );
        hash_part( state, value.start_handler );
    }
}

void append_profession_patch_fingerprint(
    const std::vector<profession_patch> &profession_patches, std::uint64_t &state )
{
    for( const profession_patch &patch : profession_patches ) {
        hash_part( state, "profession_patch" );
        hash_part( state, patch.target.str() );
        if( patch.name_male ) {
            hash_part( state, "name_male" );
            hash_part( state, *patch.name_male );
        }
        if( patch.name_female ) {
            hash_part( state, "name_female" );
            hash_part( state, *patch.name_female );
        }
        for( const std::string &flag : patch.remove_flags ) {
            hash_part( state, "remove_flag" );
            hash_part( state, flag );
        }
    }
}

void append_profession_group_fingerprint(
    const std::vector<profession_group_registration> &profession_groups, std::uint64_t &state )
{
    for( const profession_group_registration &entry : profession_groups ) {
        hash_part( state, "profession_group" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        for( const std::string &profession : entry.definition->professions ) {
            hash_part( state, profession );
        }
    }
}

void append_widget_clause_fingerprint(
    std::uint64_t &state, const char *kind,
    const widget_clause_definition_data &clause )
{
    hash_part( state, kind );
    hash_part( state, clause.id );
    hash_part( state, clause.symbol );
    hash_part( state, clause.text );
    hash_part( state, clause.color );
    hash_part( state, std::to_string( clause.value ) );
    hash_part( state, clause.condition_handler );
    hash_part( state, clause.parse_tags ? "parse_tags" : "literal_tags" );
    for( const std::string &child : clause.widgets ) {
        hash_part( state, child );
    }
}

void append_widget_fingerprint(
    const std::vector<sidebar_extension> &sidebar_extensions,
    const std::vector<widget_registration> &widgets, std::uint64_t &state )
{
    for( const sidebar_extension &extension : sidebar_extensions ) {
        hash_part( state, "sidebar_extension" );
        hash_part( state, extension.target.str() );
        for( const widget_id &child : extension.children ) {
            hash_part( state, "child" );
            hash_part( state, child.str() );
        }
    }
    for( const widget_registration &entry : widgets ) {
        hash_part( state, "widget" );
        hash_part( state, operation_name( entry.operation ) );
        const widget_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, std::to_string( value.width ) );
        hash_part( state, std::to_string( value.height ) );
        hash_part( state, value.symbols );
        hash_part( state, value.fill );
        hash_part( state, value.label );
        hash_part( state, value.description );
        hash_part( state, value.style );
        hash_part( state, value.arrange );
        hash_part( state, value.body_graph );
        hash_part( state, value.direction );
        hash_part( state, value.text_align );
        hash_part( state, value.label_align );
        hash_part( state, value.pad_labels ?
                   ( *value.pad_labels ? "pad_labels" : "no_pad_labels" ) :
                   "default_pad_labels" );
        hash_part( state, value.separator ? *value.separator : "default_separator" );
        hash_part( state, value.padding ?
                   std::to_string( *value.padding ) : "default_padding" );
        hash_part( state, value.variable );
        hash_part( state, value.custom_handler );
        for( const std::string &bodypart : value.bodyparts ) {
            hash_part( state, "bodypart" );
            hash_part( state, bodypart );
        }
        for( const std::string &color : value.colors ) {
            hash_part( state, "color" );
            hash_part( state, color );
        }
        for( const std::int64_t threshold : value.breaks ) {
            hash_part( state, "break" );
            hash_part( state, std::to_string( threshold ) );
        }
        for( const widget_clause_definition_data &clause : value.clauses ) {
            append_widget_clause_fingerprint( state, "clause", clause );
        }
        if( value.default_clause ) {
            append_widget_clause_fingerprint( state, "default_clause", *value.default_clause );
        }
        hash_part( state, value.text );
        for( const std::string &child : value.widgets ) {
            hash_part( state, "child" );
            hash_part( state, child );
        }
        for( const std::string &flag : value.flags ) {
            hash_part( state, "flag" );
            hash_part( state, flag );
        }
    }
}

template<typename EnvironmentInputs>
void append_enchantment_environment_inputs_fingerprint(
    const EnvironmentInputs &environment, std::uint64_t &state )
{
    hash_part( state, "environment" );
    hash_id_list( state, "terrain_flags", environment.terrain_flags );
    hash_id_list( state, "fields", environment.fields );
    hash_part( state, std::to_string( environment.nearby_overmap_terrain.size() ) );
    for( const auto &[terrain, radius] : environment.nearby_overmap_terrain ) {
        hash_part( state, terrain );
        hash_part( state, std::to_string( radius ) );
    }
    hash_part( state, environment.position_z ? "position_z" : "no_position_z" );
    hash_part( state, environment.daylight ? "daylight" : "no_daylight" );
    hash_part( state, environment.outside ? "outside" : "no_outside" );
    hash_part( state, environment.terrain ? "terrain" : "no_terrain" );
    hash_part( state, environment.divable ? "divable" : "no_divable" );
    hash_part( state, environment.overmap_terrain ? "overmap_terrain" : "no_overmap_terrain" );
    hash_part( state, environment.temperature_kelvin ? "temperature_kelvin" :
               "no_temperature_kelvin" );
    hash_part( state, environment.season ? "season" : "no_season" );
    hash_part( state, environment.weather ? "weather" : "no_weather" );
    hash_part( state, environment.dimension ? "dimension" : "no_dimension" );
    hash_part( state, environment.moon_phase ? "moon_phase" : "no_moon_phase" );
    hash_part( state, environment.turns_since_midnight ? "turns_since_midnight" :
               "no_turns_since_midnight" );
    hash_part( state, environment.temperature_fahrenheit ? "temperature_fahrenheit" :
               "no_temperature_fahrenheit" );
    hash_part( state, environment.furniture ? "furniture" : "no_furniture" );
    hash_part( state, environment.faction_camp ? "faction_camp" : "no_faction_camp" );
}

void append_enchantment_character_inputs_fingerprint(
    const enchantment_character_inputs &inputs, std::uint64_t &state )
{
    hash_part( state, "load_character_inputs" );
    hash_id_list( state, "effects", inputs.effects );
    hash_id_list( state, "traits", inputs.traits );
    hash_id_list( state, "worn_items", inputs.worn_items );
    hash_id_list( state, "worn_flags", inputs.worn_flags );
    hash_id_list( state, "wielded_flags", inputs.wielded_flags );
    hash_id_list( state, "vitamins", inputs.vitamins );
    hash_id_list( state, "skills", inputs.skills );
    hash_id_list( state, "category_counts", inputs.category_counts );
    hash_id_list( state, "hit_points", inputs.hit_points );
    hash_id_list( state, "max_hit_points", inputs.max_hit_points );
    hash_id_list( state, "known_proficiencies", inputs.known_proficiencies );
    hash_id_list( state, "active_traits", inputs.active_traits );
    hash_id_list( state, "character_strings", inputs.character_strings );
    hash_part( state, inputs.mana ? "mana" : "no_mana" );
    hash_id_list( state, "wielded_damage", inputs.wielded_damage );
    hash_part( state, inputs.attack_speed ? "attack_speed" : "no_attack_speed" );
    hash_part( state, std::to_string( inputs.body_part_armor.size() ) );
    for( const auto &[part, types] : inputs.body_part_armor ) {
        hash_id_list( state, part.c_str(), types );
    }
    hash_part( state, std::to_string( inputs.global_variable_defaults.size() ) );
    for( const auto &[key, fallback] : inputs.global_variable_defaults ) {
        hash_part( state, key );
        std::ostringstream number;
        number << std::hexfloat << fallback;
        hash_part( state, number.str() );
    }
    hash_part( state, std::to_string( inputs.calorie_history.size() ) );
    for( const auto &[name, query] : inputs.calorie_history ) {
        hash_part( state, name );
        hash_part( state, std::to_string( query.day ) );
        hash_part( state, query.kind );
    }
    hash_id_list( state, "species", inputs.species );
    hash_id_list( state, "wielded_skills", inputs.wielded_skills );
    hash_id_list( state, "wielded_categories", inputs.wielded_categories );
    hash_id_list( state, "wielded_ammunition", inputs.wielded_ammunition );
    hash_id_list( state, "encumbrance", inputs.encumbrance );
    hash_part( state, inputs.identity ? "identity" : "no_identity" );
    hash_part( state, inputs.stat_bonuses ? "stat_bonuses" : "no_stat_bonuses" );
    hash_part( state, inputs.artifact_resonance ? "artifact_resonance" :
               "no_artifact_resonance" );
    hash_part( state, std::to_string( inputs.body_part_effect_intensities.size() ) );
    for( const auto &[part, effects] : inputs.body_part_effect_intensities ) {
        hash_id_list( state, part.c_str(), effects );
    }
    hash_part( state, inputs.calorie_reserves ? "calorie_reserves" : "no_calorie_reserves" );
    hash_part( state, std::to_string( inputs.nearby_characters.size() ) );
    for( const auto &[name, query] : inputs.nearby_characters ) {
        hash_part( state, name );
        hash_part( state, std::to_string( query.radius ) );
        hash_part( state, query.attitude );
        hash_part( state, query.allow_hallucinations ? "hallucinations" : "no_hallucinations" );
    }
    hash_id_list( state, "effect_intensities", inputs.effect_intensities );
    hash_id_list( state, "character_variables", inputs.character_variables );
    hash_id_list( state, "global_variables", inputs.global_variables );
    hash_id_list( state, "character_flags", inputs.character_flags );
    hash_id_list( state, "proficiency_percentages", inputs.proficiency_percentages );
    hash_id_list( state, "spell_levels", inputs.spell_levels );
    hash_id_list( state, "spell_school_levels", inputs.spell_school_levels );
    hash_id_list( state, "spell_school_level_sums", inputs.spell_school_level_sums );
    hash_id_list( state, "spell_school_counts", inputs.spell_school_counts );
    hash_part( state, std::to_string( inputs.nearby_monsters.size() ) );
    for( const auto &[name, query] : inputs.nearby_monsters ) {
        hash_id_list( state, name.c_str(), query.species );
        hash_id_list( state, "types", query.types );
        hash_part( state, query.attitude );
        hash_part( state, std::to_string( query.radius ) );
    }
    hash_part( state, std::to_string( inputs.body_part_effects.size() ) );
    for( const auto &[part, effects] : inputs.body_part_effects ) {
        hash_id_list( state, part.c_str(), effects );
    }
    hash_part( state, inputs.move_mode ? "move_mode" : "no_move_mode" );
    hash_part( state, inputs.armed ? "armed" : "no_armed" );
    hash_part( state, inputs.stats ? "stats" : "no_stats" );
    hash_part( state, inputs.base_stats ? "base_stats" : "no_base_stats" );
    hash_part( state, inputs.climate_heat ? "climate_heat" : "no_climate_heat" );
    hash_part( state, inputs.physiology ? "physiology" : "no_physiology" );
    hash_part( state, inputs.fine_detail_vision ? "fine_detail_vision" :
               "no_fine_detail_vision" );
    hash_part( state, inputs.pain ? "pain" : "no_pain" );
    hash_part( state, inputs.morale ? "morale" : "no_morale" );
    hash_part( state, inputs.max_mana ? "max_mana" : "no_max_mana" );
    hash_part( state, inputs.radiation ? "radiation" : "no_radiation" );
    hash_part( state, inputs.kill_xp ? "kill_xp" : "no_kill_xp" );
    if( inputs.environment ) {
        append_enchantment_environment_inputs_fingerprint( *inputs.environment, state );
    }
}

void append_enchantment_fake_spell_fingerprint(
    std::uint64_t &state, const char *kind,
    const enchantment_fake_spell_definition_data &spell )
{
    hash_part( state, kind );
    hash_part( state, spell.spell );
    hash_part( state, spell.max_level ?
               std::to_string( *spell.max_level ) : "default_max_level" );
    hash_part( state, std::to_string( spell.level ) );
    hash_part( state, spell.self ? "self" : "target" );
    hash_part( state, std::to_string( spell.trigger_once_in ) );
    hash_part( state, spell.trigger_message );
    hash_part( state, spell.npc_trigger_message );
}

void append_enchantment_target_inputs_fingerprint(
    const std::optional<enchantment_vision_target_inputs> &inputs,
    std::uint64_t &state )
{
    if( !inputs ) {
        return;
    }
    hash_part( state, "target_inputs" );
    for( const auto *ids : {
             &inputs->species, &inputs->flags, &inputs->traits,
             &inputs->effects
         } ) {
        hash_part( state, std::to_string( ids->size() ) );
        for( const std::string &id : *ids ) {
            hash_part( state, id );
        }
    }
    hash_part( state, inputs->line_of_sight ? "line_of_sight" : "no_line_of_sight" );
    hash_part( state, inputs->warm ? "warm" : "no_warm" );
    hash_part( state, inputs->size ? "size" : "no_size" );
    hash_part( state, inputs->npc ? "npc" : "no_npc" );
    hash_part( state, inputs->character ? "character" : "no_character" );
    hash_part( state, inputs->hostile ? "hostile" : "no_hostile" );
    hash_part( state, inputs->anger ? "anger" : "no_anger" );
    hash_part( state, inputs->spell_count ? "spell_count" : "no_spell_count" );
    hash_part( state, inputs->divable ? "divable" : "no_divable" );
    hash_part( state, std::to_string( inputs->body_part_effects.size() ) );
    for( const auto &[part, effects] : inputs->body_part_effects ) {
        hash_part( state, part );
        hash_part( state, std::to_string( effects.size() ) );
        for( const std::string &effect : effects ) {
            hash_part( state, effect );
        }
    }
}

void append_enchantment_modifiers_and_effects_fingerprint(
    const enchantment_definition_data &value, std::uint64_t &state )
{
    hash_part( state, value.emitter );
    for( const auto &[effect, intensity] : value.effects ) {
        hash_part( state, "effect" );
        hash_part( state, effect );
        hash_part( state, std::to_string( intensity ) );
    }
    for( const auto &[gain, lose] : value.modified_bodyparts ) {
        hash_part( state, "bodypart_change" );
        hash_part( state, gain );
        hash_part( state, lose );
    }
    for( const std::string &mutation : value.mutations ) {
        hash_part( state, "mutation" );
        hash_part( state, mutation );
    }
    for( const enchantment_modifier_definition_data &modifier : value.modifiers ) {
        hash_part( state, "modifier" );
        hash_part( state, modifier.kind );
        hash_part( state, modifier.target );
        hash_part( state, modifier.part );
        hash_part( state, modifier.add ? std::to_string( *modifier.add ) : "no_add" );
        hash_part( state, modifier.multiply ?
                   std::to_string( *modifier.multiply ) : "no_multiply" );
        hash_part( state, modifier.add_handler );
        hash_part( state, modifier.multiply_handler );
        if( modifier.load_skills ) {
            hash_part( state, "load_skills" );
            hash_part( state, std::to_string( modifier.load_skills->size() ) );
            for( const std::string &skill : *modifier.load_skills ) {
                hash_part( state, skill );
            }
        }
        if( modifier.load_spell_levels ) {
            hash_part( state, "load_spell_levels" );
            hash_part( state, std::to_string( modifier.load_spell_levels->size() ) );
            for( const std::string &spell : *modifier.load_spell_levels ) {
                hash_part( state, spell );
            }
        }
    }
    for( const enchantment_fake_spell_definition_data &spell : value.hit_you_effects ) {
        append_enchantment_fake_spell_fingerprint( state, "hit_you", spell );
    }
    for( const enchantment_fake_spell_definition_data &spell : value.hit_me_effects ) {
        append_enchantment_fake_spell_fingerprint( state, "hit_me", spell );
    }
    for( const auto &[turns, spell] : value.intermittent_effects ) {
        hash_part( state, "intermittent" );
        hash_part( state, std::to_string( turns ) );
        append_enchantment_fake_spell_fingerprint( state, "spell", spell );
    }
}

void append_enchantment_visions_fingerprint(
    const enchantment_definition_data &value, std::uint64_t &state )
{
    for( const enchantment_vision_definition_data &vision : value.visions ) {
        hash_part( state, "vision" );
        hash_part( state, std::to_string( vision.distance ) );
        hash_part( state, vision.distance_handler );
        hash_part( state, vision.condition_handler );
        append_enchantment_target_inputs_fingerprint( vision.target_inputs, state );
        hash_part( state, vision.precise ? "precise" : "imprecise" );
        hash_part( state, vision.ignores_aiming_cone ?
                   "ignores_aiming_cone" : "uses_aiming_cone" );
        for( const enchantment_vision_description_definition_data &description :
             vision.descriptions ) {
            hash_part( state, "vision_description" );
            hash_part( state, description.id );
            hash_part( state, description.color );
            hash_part( state, description.symbol );
            hash_part( state, description.text );
            hash_part( state, description.condition_handler );
            append_enchantment_target_inputs_fingerprint( description.target_inputs, state );
        }
    }
}

void append_enchantment_fingerprint(
    const std::vector<enchantment_registration> &enchantments, std::uint64_t &state )
{
    for( const enchantment_registration &entry : enchantments ) {
        hash_part( state, "enchantment" );
        hash_part( state, operation_name( entry.operation ) );
        const enchantment_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.name );
        hash_part( state, value.description );
        hash_part( state, value.has );
        hash_part( state, value.condition );
        hash_part( state, value.condition_handler );
        if( value.native_modifier_order ) {
            hash_part( state, "native_modifier_order" );
        }
        if( value.item_instance ) {
            hash_part( state, "item_instance" );
        }
        if( value.load_character_inputs ) {
            append_enchantment_character_inputs_fingerprint( *value.load_character_inputs, state );
        }
        append_enchantment_modifiers_and_effects_fingerprint( value, state );
        append_enchantment_visions_fingerprint( value, state );
    }
}

} // namespace

void character_content_transaction::impl::append_fingerprint_early(
    const character_content_fingerprint_phase phase, std::uint64_t &state ) const
{
    switch( phase ) {
        case character_content_fingerprint_phase::technique:
            append_technique_fingerprint( techniques, state );
            break;
        case character_content_fingerprint_phase::martial_art:
            append_martial_art_fingerprint( martial_arts, state );
            break;
        case character_content_fingerprint_phase::profession:
            append_profession_fingerprint( professions, state );
            append_profession_patch_fingerprint( profession_patches, state );
            break;
        case character_content_fingerprint_phase::profession_group:
            append_profession_group_fingerprint( profession_groups, state );
            break;
        case character_content_fingerprint_phase::widget:
            append_widget_fingerprint( sidebar_extensions, widgets, state );
            break;
        case character_content_fingerprint_phase::enchantment:
            append_enchantment_fingerprint( enchantments, state );
            break;
        default:
            break;
    }
}

void character_content_transaction::append_fingerprint(
    const character_content_fingerprint_phase phase, std::uint64_t &state ) const
{
    switch( phase ) {
        case character_content_fingerprint_phase::technique:
        case character_content_fingerprint_phase::martial_art:
        case character_content_fingerprint_phase::profession:
        case character_content_fingerprint_phase::profession_group:
        case character_content_fingerprint_phase::widget:
        case character_content_fingerprint_phase::enchantment:
            pimpl_->append_fingerprint_early( phase, state );
            break;
        case character_content_fingerprint_phase::bionic:
        case character_content_fingerprint_phase::spell:
        case character_content_fingerprint_phase::mission_definition:
        case character_content_fingerprint_phase::profession_item:
        case character_content_fingerprint_phase::magic_type:
        case character_content_fingerprint_phase::movement_mode:
            pimpl_->append_fingerprint_late( phase, state );
            break;
    }
}

} // namespace cata::lua_platform

#else

#include "scripting/lua_platform/lua_platform_content_character.h"

namespace cata::lua_platform
{

void character_content_transaction::append_fingerprint(
    character_content_fingerprint_phase, std::uint64_t & ) const {}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
