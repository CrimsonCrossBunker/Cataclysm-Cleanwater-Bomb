local ccb = require("ccb")
local content = ccb.content

local function replace_vehicle_spawns(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.VehicleSpawn(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.replace(entry)
    end
end

replace_vehicle_spawns {
    {
        id = "default_bridge",
        calls = {
            { "builtin", "no_vehicles", 849000 },
            { "vehicle", "highway", 1000, { placement = "highway", number = 1, fuel = 0, status = 1 } },
            { "vehicle", "highway_wr", 30000, { placement = "road_wreck_t", number = { 2, 3 }, fuel = 0, status = 1 } },
            { "vehicle", "highway_wr", 30000, { placement = "road_wreck_b", number = { 2, 3 }, fuel = 0, status = 1 } },
            { "vehicle", "highway_wr", 30000, { placement = "road_wreck_l", number = { 2, 3 }, fuel = 0, status = 1 } },
            { "vehicle", "highway_wr", 30000, { placement = "road_wreck_r", number = { 2, 3 }, fuel = -1, status = 1 } },
            { "vehicle", "highway_wr", 30000, { placement = "road_wreck_c", number = { 2, 3 }, fuel = -1, status = 1 } },
        },
    },
    {
        id = "default_parkinglot",
        calls = {
            { "builtin", "no_vehicles", 950000 },
            { "builtin", "parkinglot", 50000 },
        },
    },
}
