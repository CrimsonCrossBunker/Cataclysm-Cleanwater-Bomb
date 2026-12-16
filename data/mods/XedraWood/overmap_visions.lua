local ccb = require("ccb")
local content = ccb.content

local function add_overmap_visions(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.OvermapVision(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

add_overmap_visions {
    {
        id = "hollow_village",
        calls = {
            { "appearance", { name = "cluster of buildings", symbol = ";", color = "red", looks_like = "campsite", } },
            { "appearance", { name = "village", symbol = "^", color = "red", looks_like = "campsite", } },
            { "appearance", { name = "village", symbol = "^", color = "red", looks_like = "campsite", } },
        },
    },
    {
        id = "zombie_village",
        calls = {
            { "appearance", { name = "cluster of buildings", symbol = ";", color = "red", looks_like = "campsite", } },
            { "appearance", { name = "village", symbol = "^", color = "red", looks_like = "campsite", } },
            { "appearance", { name = "village", symbol = "^", color = "red", looks_like = "campsite", } },
        },
    },
}
