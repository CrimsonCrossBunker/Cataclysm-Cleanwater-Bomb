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
    { id = "PSI_NULL", description = ccb.content.text("a being immune to psionics") },
    {
        id = "PLANT_INFLAMMABLE",
        description = ccb.content.text("a plant with no fear of fire"),
        bleeds = "fd_blood_veggy",
        calls = {
            { "flag", "DRACULIN_IMMUNE" },
            { "fear", "HURT" },
        },
    },
    {
        op = "replace",
        id = "NETHER_EMANATION",
        description = ccb.content.text("a reflection of another dimension"),
        calls = {
            { "flag", "TEEP_IMMUNE" },
            { "fear", "HURT" },
        },
    },
    {
        op = "replace",
        id = "LEECH_PLANT",
        description = ccb.content.text("a leech plant"),
        calls = {
            { "flag", "TEEP_IMMUNE" },
            { "fear", "HURT" },
            { "fear", "FIRE" },
        },
    },
    {
        op = "replace",
        id = "WORM",
        description = ccb.content.text("a worm"),
        footsteps = ccb.content.text("rustle."),
        bleeds = "fd_blood_invertebrate",
        calls = {
            { "flag", "TEEP_IMMUNE" },
            { "fear", "HURT" },
        },
    },
    {
        op = "replace",
        id = "ZOMBIE",
        description = ccb.content.text("a zombie"),
        footsteps = ccb.content.text("shuffling."),
        bleeds = "fd_blood",
        calls = { { "flag", "TEEP_IMMUNE" } },
    },
    {
        op = "replace",
        id = "ROBOT",
        description = ccb.content.text("a robot"),
        footsteps = ccb.content.text("mechanical whirring."),
        bleeds = "fd_mechanical_fluid",
        calls = { { "flag", "TEEP_IMMUNE" } },
    },
    {
        op = "replace",
        id = "ROBOT_FLYING",
        description = ccb.content.text("a flying robot"),
        footsteps = ccb.content.text("WHIRR"),
        calls = {
            { "flag", "LOUDMOVES" },
            { "flag", "TEEP_IMMUNE" },
        },
    },
    {
        op = "replace",
        id = "FUNGUS",
        description = ccb.content.text("a fungus"),
        calls = {
            { "flag", "HIVE_MIND" },
            { "fear", "HURT" },
            { "fear", "FIRE" },
        },
    },
    {
        op = "replace",
        id = "MIGO",
        description = ccb.content.text("a creature from the mi-go homeworld"),
        calls = {
            { "flag", "HIVE_MIND" },
            { "fear", "HURT" },
        },
    },
    {
        op = "replace",
        id = "SLIME",
        description = ccb.content.text("a slime"),
        footsteps = ccb.content.text("plop."),
        bleeds = "fd_slime",
        calls = { { "flag", "TEEP_IMMUNE" } },
    },
}
