require("item_migrations")

require("region_settings")

require("dimensions")

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services
local knacks_only = ccb.content.is_mod_active("mom_knacks_only")

-- Keep the global names read by the existing psychic learning actions.
local learning_times = {
    { "insight", 43200, 604800 },
    { "tier_one", 43200, 86400 },
    { "tier_two", 129600, 259200 },
    { "tier_three", 345600, 604800 },
}

local function write_learning_time(key, seconds)
    local result = services.variables.set_global(key, seconds, { include_before = false })
    if not result.ok then
        error(result.error.message)
    end
end

hooks.define {
    id = "mom:bootstrap.initialize_psychic_learning_times",
    kind = "action",
    params = {},
    run = function()
        for _, tier in ipairs(learning_times) do
            local prefix = "global_" .. tier[1] .. "_power_learning_time_"
            write_learning_time(prefix .. "low", knacks_only and 1 or tier[2])
            write_learning_time(prefix .. "high", knacks_only and 1 or tier[3])
        end
    end,
}

ccb.runtime.handler("initialize_psychic_learning_times", function()
    hooks.call("mom:bootstrap.initialize_psychic_learning_times", {})
end, 1)

-- Psychic Scream disables skill-based learning again on every entry into play.
ccb.runtime.on(knacks_only and "game:game_begin" or "game:game_start",
    "initialize_psychic_learning_times")

local starting_attunements = {
    "BIOKINETIC",
    "CLAIRSENTIENT",
    "ELECTROKINETIC",
    "PHOTOKINETIC",
    "PYROKINETIC",
    "TELEKINETIC",
    "TELEPATH",
    "TELEPORTER",
    "VITAKINETIC",
}

hooks.define {
    id = "mom:bootstrap.count_starting_attunements",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local avatar = p.actor or services.characters.avatar()
        local count = 0
        for _, trait in ipairs(starting_attunements) do
            local present = services.mutations.has_id_text(avatar, trait)
            if not present.ok then
                error(present.error.message)
            end
            if present.value then
                count = count + 1
            end
        end
        if count == 0 then
            return
        end

        -- Keep the native variable used by the remaining awakening actions.
        local key = "awakening_countup"
        local current = services.variables.get_number(avatar, key, { strict = true })
        if not current.ok then
            error(current.error.message)
        end
        local result = services.variables.set(avatar, key, (current.value.value or 0) + count,
            { include_before = false })
        if not result.ok then
            error(result.error.message)
        end
    end,
}

ccb.runtime.handler("count_starting_attunements", function()
    hooks.call("mom:bootstrap.count_starting_attunements", {})
end, 1)
ccb.runtime.on("game:game_start", "count_starting_attunements")

require("nested_recipes")

require("morale_types")

require("flags")
require("monster_flags")

require("speech")

require("ammunition_types")

require("ammo_effects")
require("mutation_artifact")
require("artifact_effects")
require("matrix_awakening")
require("matrix_elixirs")
require("mutations")
require("heart_of_fire")
require("scenarios")
require("artifact_spells")

require("tool_qualities")

require("vitamins")
require("effects.effects_artifact")
require("effects.effects_edited")
require("effects.effects_items")
require("effects.effects_monster")
require("effects.effects_nether_attunement")
require("effects.effects_npc")
require("effects.effects_other")
require("effects.effects_penalty")
require("effects.effects_potions")
require("effects.effects_psionic")
require("effects.effects_scenario")
require("obsolete.effects")

require("snippets")

require("requirements")

require("enchantments")

require("enchantment_values")

require("enchantments_character_state")

require("enchantment_variables")

require("effect_enchantments")

require("mutation_enchantments")

require("inline_enchantment_conditions")

require("inline_enchantment_values")

require("inline_enchantment_physiology")

require("attribute_scaling")

require("shared_enchantment_values")

require("overlay_enchantments")

require("inline_special_vision")

require("progression_enchantments")

require("body_enchantments")

require("contextual_enchantments")

require("bionic_enchantments")

require("item_enchantments")

require("weather_generators")

require("monster_oubliette")

require("portal_active_effects")

require("portal_storm_warning")

require("chaos_stone")

require("sidebar_extensions")

require("construction_groups")

require("overmap_locations")

require("field_emissions")

require("disassembly")

require("craft_recipes")

require("practice_recipes")

require("photokinesis_food_recipes")

require("psychic_concentration")

require("psychic_contemplation_activity")

require("contemplation_recipes.biokinetic_practice")
require("contemplation_recipes.clairsentient_practice")
require("contemplation_recipes.electrokinesis_practice")
require("contemplation_recipes.photokinesis_practice")
require("knack_difficulty")
require("contemplation_recipes.psychic_knacks")
require("contemplation_recipes.pyrokinesis_practice")
require("contemplation_recipes.telekinesis_practice")
require("contemplation_recipes.telepathy_practice")
require("contemplation_recipes.teleportation_practice")
require("contemplation_recipes.vitakinesis_practice")
require("contemplation_recipes.obsolete_recipes")

require("psychic_research")
require("crafting_knowledge")
require("psychic_insights")
require("noetic_detector")
require("mental_engineering")

require("activity_types")

require("banish_illness")
require("monster_buff_spells")

require("shadow_urge")

require("item_groups")

require("item_group_changes")

require("book_items")

require("generic_items")

require("inherited_items")

require("active_items")

require("fifth_sun_note")

require("zener_cards")

require("terrain_transforms")

require("monster_groups")

require("tile_interactions")

require("help_topics")

require("skills")
require("species")
require("disease_types")

require("recipe_categories")
require("relic_procgen")
require("jmath")
require("statistics")
require("materials")
require("bionics")
require("damage_types")
require("field_types")
require("trap_triggers")
require("power_statistics")

require("monster_attack_predicates")

if require("ccb").content.is_mod_active("bombastic_perks") then
    require("mod_interactions.bombastic_perks.runtime_interaction")
end
require("spell_math_handlers")
require("logic.matrix_awakening")
require("logic.nether_attunement_core")
require("logic.nether_attunement_effects")
require("logic.biokinesis")
require("logic.clairsentience")
require("logic.electrokinesis")
require("logic.electrokinesis_battery")
require("logic.photokinesis")
require("logic.pyrokinesis")
require("logic.telekinesis")
require("logic.telepathy")
require("logic.teleportation_powers")
require("logic.teleportation_powers_utility")
require("logic.teleportation_gateways_core")
require("logic.teleportation_gateways_anchors")
require("logic.vitakinesis_core")
require("logic.vitakinesis_healing")
require("logic.vitakinesis_feral")
require("logic.psionic_maintenance")
require("logic.psionic_learning")
require("logic.psionic_learning_triggers")
require("logic.events")
require("logic.items")
require("logic.monsters")
require("logic.spells_impacts")
require("logic.spells_stats")
require("dialogue.handlers")
require("migrations.task_handlers")
if require("ccb").content.is_mod_active("defense_mode") then
    require("mod_interactions.defense_mode.runtime_interaction")
end
