local ccb = require("ccb")
local content = ccb.content

local function add_vitamins(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.Vitamin(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

add_vitamins {
    {
        id = "oneirosis_vitamin",
        name = ccb.content.text("oneirosis vitamin"),
        kind = "counter",
        minimum = 0,
        maximum = 100,
        rate_turns = 0,
        excess = "oneirosis_effect",
        calls = {
            { "excess_range", 20, 50 },
            { "excess_range", 50, 80 },
            { "excess_range", 80, 100 },
        },
    },
}
