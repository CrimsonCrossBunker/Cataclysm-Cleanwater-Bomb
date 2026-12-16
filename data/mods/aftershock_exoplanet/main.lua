require("item_migrations")
require("item_blacklists")
require("region_settings")
require("dimensions")
require("spaceport")
require("npc_shop_rules")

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
    -- edited from no_wildlife
    {
        kind = "monster",
        whitelist = true,
        exclusive = true,
        calls = {
            { "category", "WILDLIFE" },
            { "category", "MUTANT" },
            { "species", "MOXIE" },
            { "species", "ROBOT" },
        },
    },
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics.initialize_shield_display",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local actor = p.actor or services.characters.avatar()
        local result = services.variables.set(actor, "shield_ratio", -1,
            { include_before = false })
        if not result.ok then
            error(result.error.message)
        end
    end,
}

ccb.runtime.handler("initialize_shield_display", function()
    hooks.call("aftershock_exoplanet:cybernetics.initialize_shield_display", {})
end, 1)

ccb.runtime.on("game:game_start", "initialize_shield_display")

require("nested_recipes")
require("flags")
require("monster_flags")
require("speech")
require("ammunition_types")
require("ammo_effects")
require("monster_weakpoints")
require("tool_qualities")
require("vitamins")
require("snippets")
require("requirements")
require("conditional_enchantments")
require("enchantments")
require("enchantment_variables")
require("effect_enchantments")
require("psi_shared_effects")
require("effects")
require("effects_esper")
require("associated_effects")
require("mutation_enchantments")
require("inline_enchantment_values")
require("attribute_scaling")
require("shared_enchantment_values")
require("inline_special_vision")
require("contextual_enchantments")
require("bionic_enchantments")
require("item_enchantments")
require("weather_generators")
require("weather_types")
require("portal_storm_cycle")
require("sidebar_extensions")
require("scenario_filters")
require("scenarios")
require("overmap_locations")
require("field_emissions")
require("disassembly")
require("food_recipes")
require("stepped_recipes")
require("retired_recipes")
require("weapon_recipes")
require("armor_recipes")
require("craft_recipes")
require("camp_recipes")
require("esper_contemplation")
require("hacking_activity")
require("item_groups")
require("item_group_changes")
require("book_items")
require("generic_items")
require("comestibles")
require("ice_harvesting")
require("inherited_items")
require("active_items")
require("esper_enkindling")
require("terrain_transforms")
require("monster_groups")
require("tile_interactions")
require("map_weights")
require("help_topics")
require("mood_faces")
require("skills")
require("species")
require("dreams")
require("mutation_categories")
require("mutations")
require("fault_groups")
require("overmap_connections")
require("post_process_generators")
require("profession_groups")
require("migrations")
require("jmath")
require("statistics")
require("damage_types")
require("factions")
require("materials")
require("bionics")
require("field_types")
require("mission_outcomes")
require("attack_conditions")
require("zenit_control")
require("monster_attack_predicates")
require("spell_math_handlers")
require("logic.cybernetics")
require("logic.cybernetics_shields")
require("logic.cybernetics_hacking")
require("logic.esper_psionics_maintenance")
require("logic.esper_psionics_powers")
require("logic.esper_psionics_recipes")
require("logic.exoplanet_environment")
require("logic.exodii_robofac")
require("logic.missions_encounters")
require("logic.spaceship_navigation")
require("logic.items")
require("logic.spells")
require("logic.tiles")
require("logic.events")
require("dialogue.npcs_and_terminals")
require("migrations.task_handlers")
