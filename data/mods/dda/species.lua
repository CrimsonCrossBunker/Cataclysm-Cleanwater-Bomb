local ccb = require("ccb")
local content = ccb.content

local function register_entries(entries)
    for _, spec in ipairs(entries) do
        local opts = {}
        for k, v in pairs(spec) do
            if k ~= "calls" then
                opts[k] = v
            end
        end
        local entry = content.Species(opts)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

register_entries {
    -- Native monster species
    {
        id = "MAMMAL",
        description = ccb.content.text("a mammal"),
        bleeds = "fd_blood",
        calls = { { "fear", "HURT" }, { "fear", "FIRE" }, { "fear", "FRIEND_DIED" } },
    },
    {
        id = "AMPHIBIAN",
        description = ccb.content.text("an amphibian"),
        bleeds = "fd_blood",
        calls = { { "flag", "COLD_BLOODED" }, { "fear", "HURT" }, { "fear", "FIRE" } },
    },
    {
        id = "BIRD",
        description = ccb.content.text("a bird"),
        bleeds = "fd_blood",
        calls = { { "fear", "HURT" }, { "fear", "SOUND" }, { "fear", "FRIEND_ATTACKED" } },
    },
    {
        id = "CYBORG",
        description = ccb.content.text("an alien cyborg"),
        footsteps = ccb.content.text("heavy thuds."),
        calls = { { "flag", "DRACULIN_IMMUNE" } },
    },
    {
        id = "REPTILE",
        description = ccb.content.text("a reptile"),
        bleeds = "fd_blood",
        calls = { { "flag", "COLD_BLOODED" }, { "fear", "HURT" }, { "fear", "FIRE" } },
    },
    {
        id = "FISH",
        description = ccb.content.text("a fish"),
        bleeds = "fd_blood",
        calls = { { "flag", "COLD_BLOODED" }, { "fear", "HURT" }, { "fear", "FRIEND_ATTACKED" } },
    },
    {
        id = "KRAKEN",
        description = ccb.content.text("a squid-like mutant"),
        footsteps = ccb.content.text("slithering."),
        bleeds = "fd_blood",
        calls = { { "fear", "HURT" }, { "fear", "FRIEND_ATTACKED" } },
    },
    {
        id = "MUTANT",
        description = ccb.content.text("a mutant"),
    },
    {
        id = "NETHER",
        description = ccb.content.text("a nether creature"),
        calls = { { "flag", "DRACULIN_IMMUNE" } },
    },
    {
        id = "NETHER_BURROWING",
        description = ccb.content.text("a nether creature"),
        footsteps = ccb.content.text("rustling"),
        calls = { { "flag", "DRACULIN_IMMUNE" } },
    },
    {
        id = "NETHER_EMANATION",
        description = ccb.content.text("a reflection of another dimension"),
        calls = { { "flag", "DRACULIN_IMMUNE" }, { "flag", "VENOM_IMMUNE" }, { "fear", "HURT" } },
    },
    {
        id = "MIGO",
        description = ccb.content.text("a creature from the mi-go homeworld"),
        calls = { { "flag", "DRACULIN_IMMUNE" }, { "flag", "VENOM_IMMUNE" }, { "fear", "HURT" } },
    },
    {
        id = "TINDALOS",
        description = ccb.content.text("an abomination "),
        bleeds = "fd_tindalos_gas",
        calls = { { "flag", "DRACULIN_IMMUNE" }, { "flag", "VENOM_IMMUNE" } },
    },
    {
        id = "SLIME",
        description = ccb.content.text("a slime"),
        footsteps = ccb.content.text("plop."),
        bleeds = "fd_slime",
        calls = { { "flag", "DRACULIN_IMMUNE" }, { "flag", "VENOM_IMMUNE" } },
    },
    {
        id = "FUNGUS",
        description = ccb.content.text("a fungus"),
        calls = { { "flag", "DRACULIN_IMMUNE" }, { "flag", "VENOM_IMMUNE" }, { "fear", "HURT" }, { "fear", "FIRE" } },
    },
    {
        id = "LEECH_PLANT",
        description = ccb.content.text("a leech plant"),
        calls = { { "flag", "DRACULIN_IMMUNE" }, { "flag", "VENOM_IMMUNE" }, { "fear", "HURT" }, { "fear", "FIRE" } },
    },
    {
        id = "INSECT",
        description = ccb.content.text("an insect"),
        bleeds = "fd_blood_insect",
        calls = {
            { "flag", "COLD_BLOODED" },
            { "flag", "DRACULIN_IMMUNE" },
            { "anger", "FRIEND_DIED" },
            { "fear", "HURT" },
            { "fear", "FIRE" },
        },
    },
    {
        id = "CENTIPEDE",
        description = ccb.content.text("a centipede"),
        footsteps = ccb.content.text("skittering."),
        bleeds = "fd_blood_insect",
        calls = { { "flag", "COLD_BLOODED" }, { "flag", "DRACULIN_IMMUNE" }, { "fear", "FIRE" } },
    },
    {
        id = "INSECT_FLYING",
        description = ccb.content.text("a flying insect"),
        footsteps = ccb.content.text("BZZZZZZZZZZZZZZZZZ"),
        bleeds = "fd_blood_insect",
        calls = {
            { "flag", "COLD_BLOODED" },
            { "flag", "LOUDMOVES" },
            { "flag", "DRACULIN_IMMUNE" },
            { "anger", "FRIEND_DIED" },
        },
    },
    {
        id = "SPIDER",
        description = ccb.content.text("a spider"),
        bleeds = "fd_blood_insect",
        calls = {
            { "flag", "COLD_BLOODED" },
            { "flag", "DRACULIN_IMMUNE" },
            { "anger", "FRIEND_DIED" },
            { "fear", "HURT" },
            { "fear", "FIRE" },
        },
    },
    {
        id = "PLANT",
        description = ccb.content.text("a plant"),
        bleeds = "fd_blood_veggy",
        calls = { { "flag", "DRACULIN_IMMUNE" }, { "fear", "HURT" }, { "fear", "FIRE" } },
    },
    {
        id = "MOLLUSK",
        description = ccb.content.text("a mollusk"),
        bleeds = "fd_blood_invertebrate",
        calls = { { "flag", "COLD_BLOODED" }, { "fear", "HURT" }, { "fear", "FIRE" } },
    },
    {
        id = "WORM",
        description = ccb.content.text("a worm"),
        footsteps = ccb.content.text("rustle."),
        bleeds = "fd_blood_invertebrate",
        calls = { { "flag", "DRACULIN_IMMUNE" }, { "fear", "HURT" } },
    },
    {
        id = "ZOMBIE",
        description = ccb.content.text("a zombie"),
        footsteps = ccb.content.text("shuffling."),
        bleeds = "fd_blood",
        calls = { { "flag", "VENOM_IMMUNE" } },
    },
    {
        id = "GHOUL",
        description = ccb.content.text("a ghoul"),
        footsteps = ccb.content.text("scratching."),
        bleeds = "fd_blood",
        calls = { { "anger", "FRIEND_DIED" }, { "fear", "HURT" }, { "fear", "FIRE" } },
    },
    {
        id = "FERAL",
        description = ccb.content.text("a feral"),
        footsteps = ccb.content.text("shuffling."),
        bleeds = "fd_blood",
    },
    {
        id = "ROBOT",
        description = ccb.content.text("a robot"),
        footsteps = ccb.content.text("mechanical whirring."),
        bleeds = "fd_mechanical_fluid",
        calls = { { "flag", "VENOM_IMMUNE" } },
    },
    {
        id = "ROBOT_FLYING",
        description = ccb.content.text("a flying robot"),
        footsteps = ccb.content.text("WHIRR"),
        calls = { { "flag", "LOUDMOVES" }, { "flag", "VENOM_IMMUNE" } },
    },
    {
        id = "YRAX",
        description = ccb.content.text("an extradimensional construct"),
    },
    {
        id = "HORROR",
        description = ccb.content.text("a horror"),
    },
    {
        id = "ABERRATION",
        description = ccb.content.text("an aberration"),
    },
    {
        id = "HALLUCINATION",
        description = ccb.content.text("your imagination"),
    },
    {
        id = "HUMAN",
        description = ccb.content.text("a human"),
        bleeds = "fd_blood",
    },
    {
        id = "UNKNOWN",
        description = ccb.content.text("a bug"),
    },
}
