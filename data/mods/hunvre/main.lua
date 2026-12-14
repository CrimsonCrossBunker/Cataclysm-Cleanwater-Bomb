require("region_settings")
require("dimensions")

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
        whitelist = true,
        exclusive = true,
        calls = { { "species", "EUZHVIL" } },
    },
}

require("flags")
require("vitamins")
require("snippets")
require("weather_generators")
require("weather_types")
require("scenario_filters")
require("overmap_locations")
require("item_groups")
require("generic_items")
require("inherited_items")
require("effect_types")
require("terrain_transforms")
require("monster_groups")
require("retractable_furniture")
require("map_weights")
require("ship_systems")
require("species")
require("overmap_connections")
require("post_process_generators")
require("blacklists")
require("logic.elevator")
require("dialogue.elevator")
require("migrations.task_handlers")
