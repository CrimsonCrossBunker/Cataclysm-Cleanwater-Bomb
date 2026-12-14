local ccb = require("ccb")
local content = ccb.content

local function add_vehicle_placements(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.VehiclePlacement(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

add_vehicle_placements {
    {
        id = "road_wreck_t",
        calls = { { "location", { x = { 8, 11 }, y = { 10, 14 }, facings = { 90, 270 } } } },
    },
    {
        id = "road_wreck_b",
        calls = { { "location", { x = { 8, 11 }, y = { 5, 8 }, facings = { 90, 270 } } } },
    },
    {
        id = "road_wreck_l",
        calls = { { "location", { x = { 5, 8 }, y = { 8, 11 }, facings = { 90, 270 } } } },
    },
    {
        id = "road_wreck_r",
        calls = { { "location", { x = { 10, 14 }, y = { 8, 11 }, facings = { 90, 270 } } } },
    },
    {
        id = "road_wreck_c",
        calls = { { "location", { x = { 8, 11 }, y = { 8, 11 }, facings = { 90, 270 } } } },
    },
}
