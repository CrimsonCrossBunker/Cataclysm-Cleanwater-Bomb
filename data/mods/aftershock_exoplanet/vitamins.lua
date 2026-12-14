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
        id = "mutagen_mastodon",
        name = ccb.content.text("Mastodon Mutagen"),
        kind = "counter",
        minimum = 0,
        maximum = 2500,
        rate_turns = 3600,
        excess = "mutagen_mastodon",
        calls = {
            { "excess_range", 100, 500 },
            { "excess_range", 501, 2199 },
            { "excess_range", 2200, 2500 },
        },
    },
    {
        id = "mutagen_migo",
        name = ccb.content.text("Mi-go Mutagen"),
        kind = "counter",
        minimum = 0,
        maximum = 2500,
        rate_turns = 3600,
        excess = "mutagen_migo",
        calls = {
            { "excess_range", 100, 500 },
            { "excess_range", 501, 2199 },
            { "excess_range", 2200, 2500 },
        },
    },
    {
        id = "vitamin_afs_maintained_powers",
        name = ccb.content.text("Aftershock Maintained Powers Counter"),
        kind = "counter",
        minimum = 0,
        maximum = 100,
        rate_turns = 0,
    },
}
