local ccb = require("ccb")
local content = ccb.content

local function add_field_types(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.FieldType(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

add_field_types {
    {
        id = "fd_crawling_darkness",
        percent_spread = 50,
        half_life_turns = 300,
        looks_like = "fd_darkness",
        calls = {
            { "intensity", { name = ccb.content.text("darkness"), move_cost = 2, local_light_override = 0.0, translucency = 100.0, } },
        },
    },
}
