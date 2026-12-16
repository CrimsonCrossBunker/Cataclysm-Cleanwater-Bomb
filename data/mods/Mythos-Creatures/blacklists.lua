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
        calls = {
            { "entry", "mon_zombie_fungus" },
            { "entry", "mon_boomer_fungus" },
            { "entry", "mon_zombie_child_fungus" },
            { "entry", "mon_zombie_gasbag_fungus" },
            { "entry", "mon_zombie_smoker_fungus" },
            { "entry", "mon_skeleton_fungus" },
            { "entry", "mon_skeleton_brute_fungus" },
            { "entry", "mon_skeleton_hulk_fungus" },
            { "entry", "mon_chud" },
        },
    },
    {
        kind = "monster",
        whitelist = false,
        calls = {
            { "species", "ZOMBIE" },
            { "species", "ROBOT" },
            { "species", "CYBORG" },
        },
    },
}
