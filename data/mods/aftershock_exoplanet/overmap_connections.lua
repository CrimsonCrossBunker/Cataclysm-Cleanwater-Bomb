local ccb = require("ccb")
local content = ccb.content

local function replace_overmap_connections(entries)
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
        content.replace(entry)
    end
end

replace_overmap_connections {
    {
        id = "local_road",
        calls = {
            { "subtype", "road", 0, { "field", "road" }, false, false },
            { "subtype", "road", 20, { "forest_without_trail" }, false, false },
            { "subtype", "road", 25, { "forest_trail" }, false, false },
            { "subtype", "road", 40, { "swamp" }, false, false },
            { "subtype", "road", 110, { "aeolian_plain" }, false, false },
            { "subtype", "road", 0, {  }, false, false },
            { "subtype", "bridge", 120, { "ravine" }, false, false },
        },
    },
}
