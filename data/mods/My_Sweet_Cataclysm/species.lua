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
        id = "MARSHMALLOW",
        footsteps = ccb.content.text("shlop."),
        calls = {
            { "anger", "HURT" },
            { "fear", "FIRE" },
        },
    },
    {
        id = "GUMMY",
        footsteps = ccb.content.text("pop."),
        calls = { { "anger", "HURT" } },
    },
    {
        id = "CRACKER",
        footsteps = ccb.content.text("tac."),
        calls = { { "fear", "HURT" } },
    },
    {
        id = "COOKIE",
        footsteps = ccb.content.text("pat."),
        calls = {
            { "fear", "HURT" },
            { "fear", "SOUND" },
        },
    },
    {
        id = "CHEWGUM",
        footsteps = ccb.content.text("shlip."),
        calls = {
            { "anger", "FRIEND_DIED" },
            { "fear", "HURT" },
            { "fear", "FIRE" },
        },
    },
    {
        id = "LICORICE",
        footsteps = ccb.content.text("Shlop."),
        calls = {
            { "anger", "FRIEND_DIED" },
            { "fear", "HURT" },
            { "fear", "FIRE" },
        },
    },
    {
        id = "CHOCOLATE",
        footsteps = ccb.content.text("Clop."),
        calls = {
            { "anger", "FRIEND_DIED" },
            { "fear", "HURT" },
            { "fear", "FIRE" },
        },
    },
}
