require("item_migrations")

require("region_settings")

local ccb = require("ccb")
local content = ccb.content
local services = ccb.services

require("storm_triggers")

if content.is_mod_active("classic_zombies") then
    local allowed = content.Blacklist { kind = "monster", whitelist = true, exclusive = true }
    allowed:category("XE_CLASSIC")
    content.add(allowed)
end

local variables = services.variables

-- The remaining inventor scripts read these names from the world save.
local starting_difficulties = {
    { "base_difficulty_1", 2 },
    { "base_difficulty_2", 3 },
    { "base_difficulty_3", 4 },
    { "energy_difficulty_1", 2 },
    { "energy_difficulty_2", 3 },
    { "energy_difficulty_3", 4 },
    { "AI_difficulty_1", 5 },
    { "dimension_difficulty_1", 5 },
}

local function set_starting_variable(key, value)
    local result = variables.set_global(key, value, { include_before = false })
    if not result.ok then
        error(result.error.message)
    end
end

ccb.runtime.handler("initialize_inventor_difficulty", function()
    local initialized = variables.get_global_number("XE_INITIALIZATION", { strict = true })
    if not initialized.ok then
        error(initialized.error.message)
    end
    if initialized.value.value == 1 then
        return
    end

    for _, variable in ipairs(starting_difficulties) do
        set_starting_variable(variable[1], variable[2])
    end
    set_starting_variable("XE_INITIALIZATION", 1)
end, 1)
ccb.runtime.on("game:game_begin", "initialize_inventor_difficulty")

ccb.runtime.handler("initialize_encounter_timer", function()
    local result = variables.set(services.characters.avatar(), "timer_xe_RandEnc",
        services.time_snapshot().turn, { include_before = false })
    if not result.ok then
        error(result.error.message)
    end
end, 1)
ccb.runtime.on("game:game_start", "initialize_encounter_timer")

require("character_start")
require("scenarios")
require("lilin_ability")
require("mutation_abilities")
require("pooka_shapeshifting")
require("werewolf_abilities")
require("paraclesian_abilities")
require("vampire_abilities")
require("consumables")
require("vampire_diet")
require("vampire_weakness_messages")
require("vampire_weakness_reshuffle")
require("vampire_blood_research")
require("anathema_sunlight")
require("anathema_progression")
require("anathema_encounters")
require("vampire_infection")
require("vampire_ascension")
if content.is_mod_active("skyisland") then
    require("mod_interactions.skyisland.vampire_amplifiers")
end

require("nested_recipes")

require("morale_types")

require("flags")
require("monster_flags")

require("speech")

require("ammunition_types")

require("ammo_effects")
require("monster_attacks")

require("tool_qualities")

require("vitamins")

require("snippets")

require("requirements")

require("conditional_enchantments")

require("enchantments")

require("enchantment_values")

require("enchantments_character_state")

require("enchantment_variables")

require("learning_enchantments")

require("location_enchantments")

require("martial_enchantments")

require("effect_enchantments")
require("effects.telepathic_ignorance")
require("base_effect_overrides")
require("effects.associated_effects")
require("effects.effects")
require("effects.effects_alchemy")
require("effects.effects_changeling_seasonal_magic")
require("effects.effects_hidden_flag")
require("effects.effects_martial_arts")
require("effects.effects_mod_interact")
require("effects.effects_monster_only")
require("effects.effects_nether_sorcery")
require("effects.effects_weather")
require("effects.goblin_fruit_effects")
require("obsoletion_and_migration.effects")

require("mutation_enchantments")

require("inline_enchantment_conditions")

require("inline_enchantment_values")

require("inline_enchantment_physiology")

require("inherited_enchantments")

require("attribute_scaling")

require("shared_enchantment_values")

require("environment_enchantments")

require("overlay_enchantments")

require("inline_special_vision")

require("progression_enchantments")

require("innate_enchantments")

require("body_enchantments")

require("contextual_enchantments")

require("power_enchantments")

require("world_enchantments")

require("blood_potency_enchantment")

require("bionic_enchantments")

require("item_enchantments")

require("weather_types")

require("blotted_sun")

require("sidebar_extensions")

require("construction_groups")

require("field_emissions")

require("sub_body_parts")

require("body_parts")

require("disassembly")

require("food_recipes")

require("stepped_recipes")

require("armor_recipes")

require("craft_recipes")

require("practice_recipes")

require("dreamforged_recipes")

require("treesinging_recipes")

require("nether_sorcery_study")

require("inventor_research")

require("heartvine_communion")

require("abyssal_hunger")

require("dream_magic_class")
require("dream_magic_artifacts")

require("activity_types")

require("changeling_research")

require("werewolf_research")

require("vampire_torpor")

require("hedge_tomes")

require("book_of_lies")

require("item_groups")

require("item_group_changes")

require("book_items")

require("hedge_magic_squares")

require("generic_items")

require("locked_files")

require("inherited_items")

require("active_items")

require("quest_maps")

require("dream_bezoar")

require("spell_traps")

require("terrain_transforms")

require("monster_groups")

require("tile_interactions")

require("consumable_effects")
require("alchemy_consumables")
require("goblin_fruit_consumables")
require("changeling_tree")
require("chronomancy")
require("paraclesian_training")

require("technique_predicates")

require("technique_actions")

require("help_topics")

require("skills")
require("species")
require("mutation_categories")
require("connect_groups")
require("attack_vectors")
require("scent_types")
require("disease_types")
require("overlay_orders")

require("recipe_categories")
require("relic_procgen")

require("migrations")
require("jmath")
require("statistics")
require("damage_types")
require("factions")
require("materials")
require("bionics")
require("field_types")
require("end_screens")
require("mission_progress")
require("mission_outcomes")
require("mission_goals")

require("attack_conditions")
require("spell_level_scaling")

require("monster_attack_predicates")
require("addictions")

if require("ccb").content.is_mod_active("bombastic_perks") then
    require("mod_interactions.bombastic_perks.runtime_interaction")
end
require("spell_math_handlers")
require("eoc_runtime")
require("dialogue_handlers")
require("dialogue_chronomancer")
require("dialogue_vampire")
require("dialogue_fae_paraclesians")
require("dialogue_lilin_dreamer")
require("dialogue_xedra_generic")
require("eoc_bionics")
require("eoc_items")
require("eoc_monsters")
require("eoc_spells")
