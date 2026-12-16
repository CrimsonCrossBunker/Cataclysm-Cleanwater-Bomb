local ccb = require("ccb")
local content = ccb.content

require("base_effect_overrides")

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
        calls = {
            { "entry", "mon_zombie_dancer" },
            { "entry", "mon_zombie_jackson" },
            { "entry", "mon_shia" },
            { "entry", "mon_bear_smoky" },
            { "entry", "mon_zombie_skeltal" },
            { "entry", "mon_zombie_skeltal_minion" },
        },
    },
}

require("speech")
require("ammo_effects")
require("snippets")
require("disassembly")
require("food_recipes")
require("weapon_recipes")
require("craft_recipes")
require("item_groups")
require("item_group_changes")
require("generic_items")
require("inherited_items")
require("monster_groups")
require("immortal_snail")
require("bionics")
require("attack_conditions")
require("monster_attack_predicates")
require("tileset")
