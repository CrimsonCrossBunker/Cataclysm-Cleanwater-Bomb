local ccb = require("ccb")
local content = ccb.content

local function register_entries(entries)
    for _, spec in ipairs(entries) do
        local opts = {}
        for k, v in pairs(spec) do
            if k ~= "calls" and k ~= "ctor" then
                opts[k] = v
            end
        end
        local entry = content[spec.ctor or "VehiclePlacement"](opts)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

register_entries {
    -- Native road vehicle placements and spawns
    { id = "highway", calls = { { "location", { x = { 10, 12 }, y = { 10, 12 }, facings = { 90, 270 } } } } },
    {
        id = "subway_deadend",
        calls = {
            { "location", { x = 16, y = { 3, 13 }, facings = 270 } },
            { "location", { x = 7, y = { 7, 17 }, facings = 90 } },
        },
    },
    {
        id = "default_bridge",
        ctor = "VehicleSpawn",
        calls = {
            { "builtin", "no_vehicles", 50 },
            { "vehicle", "highway", 30, { placement = "highway", number = 1, fuel = 0, status = -1 } },
            { "vehicle", "highway", 20, { placement = "highway", number = 1, fuel = -1, status = -1 } },
        },
    },
    {
        id = "default_parkinglot",
        ctor = "VehicleSpawn",
        calls = { { "builtin", "parkinglot", 100 } },
    },
    {
        id = "default_subway_deadend",
        ctor = "VehicleSpawn",
        calls = {
            { "builtin", "no_vehicles", 100 },
            { "vehicle", "trains_draisine", 100, { placement = "subway_deadend", number = { 1, 2 }, fuel = -1, status = -1 } },
            { "vehicle", "trains_lab_entrance", 40, { placement = "subway_deadend", number = 1, fuel = -1, status = -1 } },
        },
    },
}
