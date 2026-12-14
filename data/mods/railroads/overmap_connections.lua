local ccb = require("ccb")
local content = ccb.content

local function add_overmap_connections(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.OvermapConnection(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

add_overmap_connections {
    {
        id = "local_railroad",
        calls = {
            { "subtype", "railroad", 1, { "railroad" }, false, false },
            { "subtype", "railroad", 2, { "generic_loot_locations" }, false, false },
            { "subtype", "railroad", 2, { "wilderness" }, false, false },
            { "subtype", "railroad", 2, { "swamp" }, false, false },
            { "subtype", "railroad_level_crossing", 2, { "railroad_level_crossing_allowed" }, true, false },
            { "subtype", "railroad_bridge", 2, { "water" }, true, false },
        },
    },
}
