local ccb = require("ccb")
local content = ccb.content

local function register_species(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "op" and key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.Species(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content[spec.op or "add"](entry)
    end
end

register_species {
    {
        id = "SPIDER_DM",
        description = ccb.content.text("a spider"),
        bleeds = "fd_blood_insect",
        calls = {
            { "flag", "ALL_SEEING" },
            { "flag", "NEMESIS" },
            { "anger", "FRIEND_DIED" },
            { "fear", "HURT" },
            { "fear", "FIRE" },
        },
    },
    {
        op = "replace",
        id = "PLANT",
        description = ccb.content.text("a plant"),
        bleeds = "fd_blood_veggy",
        calls = {
            { "flag", "ALL_SEEING" },
            { "flag", "NEMESIS" },
            { "fear", "HURT" },
            { "fear", "FIRE" },
        },
    },
    {
        op = "replace",
        id = "ZOMBIE",
        description = ccb.content.text("a zombie"),
        footsteps = ccb.content.text("shuffling."),
        bleeds = "fd_blood",
        calls = {
            { "flag", "ALL_SEEING" },
            { "flag", "NEMESIS" },
        },
    },
    {
        op = "replace",
        id = "FERAL",
        description = ccb.content.text("a feral"),
        footsteps = ccb.content.text("shuffling."),
        bleeds = "fd_blood",
        calls = {
            { "flag", "ALL_SEEING" },
            { "flag", "NEMESIS" },
        },
    },
    {
        op = "replace",
        id = "ROBOT",
        description = ccb.content.text("a robot"),
        footsteps = ccb.content.text("mechanical whirring."),
        bleeds = "fd_mechanical_fluid",
        calls = {
            { "flag", "ALL_SEEING" },
            { "flag", "NEMESIS" },
        },
    },
    {
        op = "replace",
        id = "MIGO",
        description = ccb.content.text("a creature from the mi-go homeworld"),
        calls = {
            { "flag", "ALL_SEEING" },
            { "flag", "NEMESIS" },
            { "fear", "HURT" },
        },
    },
    {
        op = "replace",
        id = "NETHER",
        description = ccb.content.text("a nether creature"),
        calls = {
            { "flag", "ALL_SEEING" },
            { "flag", "NEMESIS" },
        },
    },
}
