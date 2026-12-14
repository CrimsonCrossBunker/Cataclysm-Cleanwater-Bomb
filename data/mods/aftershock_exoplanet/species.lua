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
        id = "UPLIFT",
        description = ccb.content.text("an intelligent animal created by man before the Cataclysm"),
        calls = {
            { "fear", "HURT" },
            { "fear", "FIRE" },
            { "fear", "FRIEND_DIED" },
        },
    },
    { id = "ALIEN_ARTHROPOD", description = ccb.content.text("an alien arthropod"), footsteps = ccb.content.text("chittering.") },
    { id = "ALIEN_FLOATER", description = ccb.content.text("a floating alien"), bleeds = "fd_blood" },
    { id = "MOXIE", description = ccb.content.text("a humanoid monster"), footsteps = ccb.content.text("shuffling.") },
    {
        id = "BIOMACHINE",
        description = ccb.content.text("an unusual creature"),
        footsteps = ccb.content.text("shuffling."),
        calls = {
            { "fear", "HURT" },
            { "fear", "FIRE" },
            { "fear", "FRIEND_DIED" },
        },
    },
}
