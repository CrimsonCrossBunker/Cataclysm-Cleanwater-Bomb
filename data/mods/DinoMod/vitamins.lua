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
        id = "mutagen_stego",
        name = ccb.content.text("Stego Mutagen"),
        kind = "counter",
        minimum = 0,
        maximum = 2500,
        rate_turns = 3600,
        excess = "mutagen_stego",
        calls = {
            { "excess_range", 100, 500 },
            { "excess_range", 501, 2199 },
            { "excess_range", 2200, 2500 },
        },
    },
    {
        id = "mutagen_horns",
        name = ccb.content.text("Horns Mutagen"),
        kind = "counter",
        minimum = 0,
        maximum = 2500,
        rate_turns = 3600,
        excess = "mutagen_horns",
        calls = {
            { "excess_range", 100, 500 },
            { "excess_range", 501, 2199 },
            { "excess_range", 2200, 2500 },
        },
    },
    {
        id = "mutagen_tyrant",
        name = ccb.content.text("Tyrant Mutagen"),
        kind = "counter",
        minimum = 0,
        maximum = 2500,
        rate_turns = 3600,
        excess = "mutagen_tyrant",
        calls = {
            { "excess_range", 100, 500 },
            { "excess_range", 501, 2199 },
            { "excess_range", 2200, 2500 },
        },
    },
}
