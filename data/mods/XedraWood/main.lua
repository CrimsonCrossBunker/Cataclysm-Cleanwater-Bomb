local ccb = require("ccb")
local hooks = require("ccb_hooks")
local content = ccb.content
local services = ccb.services

local function add_blacklists(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.Blacklist(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

add_blacklists {
    {
        kind = "monster",
        whitelist = false,
        calls = {
            { "entry", "mon_beaver_mutant_huge" },
            { "entry", "mon_beaver_mutant_avian" },
            { "entry", "mon_mutant_experimental" },
            { "entry", "mon_crow_mutant_small" },
            { "entry", "mon_zhark" },
            { "entry", "mon_ocean_zhark" },
        },
    },
}

local function checked(result)
    if not result.ok then
        error(result.error.message)
    end
    return result.value
end

hooks.define {
    id = "xedrawood:bootstrap.initialize_character",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local avatar = (p and p.actor) or services.characters.avatar()
        local mutations = services.mutations
        local function mutation(id)
            return services.types.id("mutation", id)
        end

        checked(services.variables.set(avatar, "timer_XedraWood_RandEnc", services.time_snapshot().turn,
            { include_before = false }))
        checked(mutations.replace(avatar, mutation("XEDRA_WOOD_COMPUTER_ILLITERATE")))
        if not checked(mutations.has_id_text(avatar, "WISE_LITERATE")) then
            checked(mutations.replace(avatar, mutation("ILLITERATE")))
        end
        if checked(mutations.has_id_text(avatar, "LIZARDFOLK_BUILD")) then
            checked(mutations.mutate_towards(avatar, mutation("LIZARDFOLK_NO_HAIR"), nil, false))
        end
    end,
}

ccb.runtime.handler("initialize_character", function()
    hooks.call("xedrawood:bootstrap.initialize_character", { actor = services.characters.avatar() })
end, 1)

ccb.runtime.on("game:game_start", "initialize_character")

require("flags")
require("tool_qualities")
require("requirements")
require("effect_enchantments")
require("effects.psi_effects")
require("mutation_enchantments")
require("inline_enchantment_conditions")
require("inline_enchantment_values")
require("overlay_enchantments")
require("inline_special_vision")
require("progression_enchantments")
require("thermal_overlay_enchantments")
require("bionic_enchantments")
require("item_enchantments")
require("weather_generators")
require("overmap_locations")
require("field_emissions")
require("disassembly")
require("food_recipes")
require("stepped_recipes")
require("retired_recipes")
require("armor_recipes")
require("craft_recipes")
require("practice_recipes")
require("hedge_research")
require("anima_meditation")
require("forest_rituals")
require("mi_go_reflexes")
require("item_groups")
require("item_group_changes")
require("book_items")
require("generic_items")
require("inherited_items")
require("effect_types")
require("terrain_transforms")
require("monster_groups")
require("species")
require("overmap_visions")
require("blacklists")
require("monster_adjustments")
require("jmath")
require("factions")
require("bionics")
require("damage_types")
require("monster_attack_predicates")
require("spell_math_handlers")
require("professions")
require("logic.refugee_factions")
require("logic.wilderness_magic")
require("migrations.task_handlers")
