require("item_migrations")
require("region_settings")

local ccb = require("ccb")
local content = ccb.content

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
        calls = { { "category", "MAN_MADE" } },
    },
}

require("requirements")
require("portal_storm_scenario")
require("portal_storm_strength")
require("xp_progression")
require("scenario_filters")
require("construction_groups")
require("disassembly")
require("food_recipes")
require("stepped_recipes")
require("retired_recipes")
require("crafting_recipes")
require("weapon_recipes")
require("armor_recipes")
require("craft_recipes")
require("practice_recipes")
require("item_groups")
require("item_group_changes")
require("generic_items")
require("map_weights")
require("migrations")
require("materials")
require("mission_goals")

ccb.runtime.handler("deliver_tinder_1_items", function(context)
    ccb.services.inventory.consume_by_type(context.character, ccb.services.types.id("item", "tinder"), 1, 0)
end)

ccb.runtime.handler("prepare_80_cattail_stalks", function(context)
    local services = ccb.services
    services.inventory.consume_by_type(context.giver or context.character,
        services.types.id("item", "cattail_stalk"), 80, 0)
end)

ccb.runtime.handler("teach_cattail_jelly", function(context)
    ccb.services.recipes.learn(context.character, ccb.services.types.id("recipe", "cattail_jelly"))
end)

require("logic.exodii_robofac")
require("dialogue.backgrounds")
require("migrations.task_handlers")
