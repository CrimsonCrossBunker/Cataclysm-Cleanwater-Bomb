require("item_migrations")
require("item_blacklists")
require("region_settings")

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local content = ccb.content
local services = ccb.services

-- The computer still lists this mission, but this world has no refugee center.
local refugee_center = content.Mission {
    id = "MISSION_REACH_REFUGEE_CENTER",
    name = ccb.content.text("Reach Refugee Center"),
    goal = "MGOAL_NULL",
    difficulty = 0,
    value = 0,
}

refugee_center:deadline(1)

content.replace(refugee_center)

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
        whitelist = true,
        exclusive = true,
        calls = {
            { "category", "CLASSIC" },
            { "category", "WILDLIFE" },
        },
    },
}

-- The native dialogue still reads this key from the character's save.
hooks.define {
    id = "classic_zombies:core.initialize_dialogue_flag",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local character = (p and p.actor) or services.characters.avatar()
        local current = services.variables.get_string(character, "flag_modded")
        if not current.ok or current.value.value == "ddotd" then
            return false
        end

        -- The old variable action always drew from the shared RNG, even for one value.
        services.random.native_int(0, 0)
        local write = services.variables.set(character, "flag_modded", "ddotd", { include_before = false })
        if write.ok then
            services.native_events.emit("u_var_changed", { "flag_modded", "ddotd" })
        end
        return true
    end,
}

ccb.runtime.handler("initialize_dialogue_flag", function()
    return hooks.call("classic_zombies:core.initialize_dialogue_flag", {
        actor = services.characters.avatar(),
    })
end, 1)

ccb.runtime.on("game:game_begin", "initialize_dialogue_flag")

require("speech")
require("snippets")
require("weather_generators")
require("portal_storm_cycle")
require("scenario_filters")
require("construction_groups")
require("retired_recipes")
require("craft_recipes")
require("item_group_changes")
require("contagion.effect_types")
require("effect_types")
require("monster_groups")
require("classic_events")
require("species")
require("recipe_groups")
require("monster_adjustments")
require("logic.items")
require("logic.monsters")
require("migrations.task_handlers")
