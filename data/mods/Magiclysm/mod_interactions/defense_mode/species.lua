local ccb = require("ccb")
local content = ccb.content

local function add_species(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.Species(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

add_species {
    {
        id = "GOBLIN_DM",
        description = ccb.content.text("a short and cruel humanoid"),
        calls = {
            { "flag", "ALL_SEEING" },
            { "flag", "NEMESIS" },
            { "anger", "HURT" },
            { "anger", "FRIEND_ATTACKED" },
            { "anger", "PLAYER_WEAK" },
        },
    },
    {
        id = "LIZARDFOLK_DM",
        description = ccb.content.text("a lizard-like humanoid"),
        calls = {
            { "flag", "ALL_SEEING" },
            { "flag", "NEMESIS" },
            { "anger", "FRIEND_ATTACKED" },
            { "fear", "FIRE" },
        },
    },
    {
        id = "GOLEM_DM",
        description = ccb.content.text("an automaton, animated by magical forces"),
        calls = {
            { "flag", "ALL_SEEING" },
            { "flag", "NEMESIS" },
            { "anger", "HURT" },
            { "anger", "PLAYER_CLOSE" },
        },
    },
    {
        id = "ORC_DM",
        description = ccb.content.text("a stocky, green-skinned humanoid"),
        calls = {
            { "flag", "ALL_SEEING" },
            { "flag", "NEMESIS" },
            { "anger", "HURT" },
            { "anger", "FRIEND_ATTACKED" },
            { "anger", "PLAYER_WEAK" },
        },
    },
}
