local ccb = require("ccb")
local content = ccb.content

local function register_entries(entries)
    for _, spec in ipairs(entries) do
        if type(spec) == "string" then
            content.add(content.OvermapConnection { id = spec })
        else
            local opts = {}
            for k, v in pairs(spec) do
                if k ~= "calls" then
                    opts[k] = v
                end
            end
            local entry = content.OvermapConnection(opts)
            if spec.calls then
                for _, call in ipairs(spec.calls) do
                    entry[call[1]](entry, table.unpack(call, 2))
                end
            end
            content.add(entry)
        end
    end
end

register_entries {
    -- Native overmap connections
    {
        id = "local_road",
        calls = {
            { "subtype", "road", 0, { "road" }, true, false },
            { "subtype", "road", 30, { "stream" }, true, false },
            { "subtype", "road", 5, { "field" }, false, false },
            { "subtype", "road", 20, { "forest" }, false, false },
            { "subtype", "road", 40, { "swamp" }, false, false },
            { "subtype", "road", 80, { "highway" }, false, true },
            { "subtype", "railroad_level_crossing", 60, { "railroad" }, true, true },
            { "subtype", "road_nesw_manhole", 0, {  }, false, false },
            { "subtype", "bridge", 120, { "water" }, true, false },
            { "subtype", "bridgehead_ground", 120, { "water" }, true, false },
        },
    },
    {
        id = "highway_road_connection",
        calls = {
            { "subtype", "road", 0, { "road" }, true, false },
            { "subtype", "road", 5, { "field" }, false, false },
            { "subtype", "road", 20, { "forest" }, false, false },
            { "subtype", "road", 40, { "swamp" }, false, false },
            { "subtype", "railroad_level_crossing", 60, { "railroad" }, true, true },
            { "subtype", "road_nesw_manhole", 0, {  }, false, false },
            { "subtype", "bridge", 120, { "water" }, true, false },
            { "subtype", "bridgehead_ground", 120, { "water" }, true, false },
        },
    },
    { id = "sewer_tunnel", calls = { { "subtype", "sewer", 0, { "subterranean" }, true, false } } },
    {
        id = "subway_tunnel",
        calls = {
            { "subtype", "subway", 0, { "subterranean_subway" }, true, false },
            { "subtype", "lab_subway", 0, { "lab_subway" }, true, false },
        },
    },
    {
        id = "forest_trail",
        calls = {
            { "subtype", "forest_trail", 0, { "forest_trail" }, true, false },
            { "subtype", "forest_trail", 5, { "forest_center" }, false, false },
            { "subtype", "forest_trail", 100, { "forest_edge" }, false, false },
            { "subtype", "forest_trail", 40, { "swamp" }, false, false },
        },
    },
    {
        id = "local_railroad",
        calls = {
            { "subtype", "railroad", 1, { "railroad" }, false, false },
            { "subtype", "railroad", 2, { "generic_loot_locations" }, false, false },
            { "subtype", "railroad", 2, { "wilderness" }, false, false },
            { "subtype", "railroad", 2, { "swamp" }, false, false },
            { "subtype", "railroad_level_crossing", 20, { "railroad_level_crossing_allowed" }, true, true },
            { "subtype", "railroad_bridge", 2, { "water" }, true, false },
        },
    },
}
