require("item_migrations")

require("region_settings")
require("forge_of_wonders")

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local content = ccb.content
local services = ccb.services

if content.is_mod_active("innawood") then
    local blocked = content.Blacklist { kind = "monster" }
    blocked:entry("mon_plasticgolem"):entry("mon_irongolem")
    content.add(blocked)
end

hooks.define {
    id = "magiclysm:bootstrap.initialize_default_spellcasting",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local avatar = p.actor or services.characters.avatar()
        local trait = services.types.id("mutation", "SPELLCASTING_DEFAULT_TRAIT")
        local existing = services.mutations.has(avatar, trait)
        if not existing.ok then
            error(existing.error.message)
        end
        if not existing.value then
            local applied = services.mutations.replace(avatar, trait)
            if not applied.ok then
                error(applied.error.message)
            end
        end
    end,
}

ccb.runtime.handler("initialize_default_spellcasting", function()
    hooks.call("magiclysm:bootstrap.initialize_default_spellcasting", {})
end, 1)
ccb.runtime.on("game:game_begin", "initialize_default_spellcasting")

require("heritage")
require("scenarios")

require("nested_recipes")

require("morale_types")

require("flags")
require("monster_flags")
require("terrain_transforms")
require("tile_interactions")
require("attunement_altar")

require("speech")

require("ammunition_types")

require("tool_qualities")

require("vitamins")

require("snippets")

require("requirements")

require("enchantments")

require("enchantment_values")

require("school_enchantments")

require("effect_enchantments")
require("effects.telepathic_ignorance")
require("base_effect_overrides")
require("effects.shared")
require("effects.effects")
require("effects.effect_bionics")
require("effects.effect_potion_fruit")
require("effects.effects_fantasy_species")
require("effects.effects_item")
require("effects.effects_monster")
require("effects.mutation_effects")
require("effects.associated_effects")

require("mutation_enchantments")

require("inline_enchantment_conditions")

require("inline_enchantment_values")

require("inherited_enchantments")

require("environment_enchantments")

require("overlay_enchantments")

require("inline_special_vision")

require("progression_enchantments")

require("innate_enchantments")

require("body_enchantments")

require("contextual_enchantments")

require("thermal_overlay_enchantments")

require("world_enchantments")

require("item_enchantments")

require("sidebar_extensions")

require("construction_groups")

require("field_emissions")

require("sub_body_parts")

require("body_parts")

require("disassembly")

require("food_recipes")

require("stepped_recipes")

require("retired_recipes")

require("weapon_recipes")

require("armor_recipes")

require("craft_recipes")

require("practice_recipes")

require("shapeshifting_recipes")

require("item_groups")

require("item_group_changes")

require("book_items")

require("generic_items")

require("inherited_items")

require("active_items")

require("denarius")

require("spell_traps")

require("spell_proficiencies")
require("druid_spells")
require("druid_forms")

require("monster_groups")

require("consumable_effects")

require("technique_predicates")

require("technique_actions")

require("skills")
require("species")
require("dreams")
require("attack_vectors")
require("overlay_orders")
require("mutation_categories")
require("mutations")

require("recipe_categories")
require("scores")

require("blacklists")

require("migrations")
require("jmath")
require("statistics")
require("damage_types")
require("factions")
require("materials")
require("bionics")
require("shopkeeper_rules")
require("field_types")
require("trap_triggers")
require("spell_level_scaling")

require("attack_conditions")

require("monster_attack_predicates")
require("tileset")
require("spell_math_handlers")
require("logic.shared.magic_helpers")
require("logic.arcane_schools")
require("logic.arcane_casting_rules")
require("logic.conjuration_items")
require("logic.forge_and_item_auras")
require("logic.earthshaper_druid")
require("logic.nature_and_biocasting")
require("logic.encounters_perks")
require("logic.shapeshift_and_species")
require("logic.spell_entrypoints")
require("logic.monster_entrypoints")
require("logic.events_and_timers")
require("dialogue.handlers")
require("migrations.task_handlers")
