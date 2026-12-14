local ccb = require("ccb")
local content = ccb.content

local function register_monster_groups(entries)
    for _, spec in ipairs(entries) do
        local opts = {}
        for k, v in pairs(spec) do
            if k ~= "calls" then
                opts[k] = v
            end
        end
        local entry = content.MonsterGroup(opts)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

register_monster_groups(require("monster_groups.wildlife_and_insects"))
register_monster_groups(require("monster_groups.zombies_and_ferals"))
register_monster_groups(require("monster_groups.mutant_and_horde"))
register_monster_groups(require("monster_groups.special_and_robots"))
register_monster_groups(require("monster_groups.nether_and_lab"))
register_monster_groups(require("monster_groups.regional_and_factions"))
