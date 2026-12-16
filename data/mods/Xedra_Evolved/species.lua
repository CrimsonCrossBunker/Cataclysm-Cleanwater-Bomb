local ccb = require("ccb")
local content = ccb.content

local function register_species(entries)
    for _, spec in ipairs(entries) do
        if not spec.unless_mod or not content.is_mod_active(spec.unless_mod) then
            local fields = {}
            for key, value in pairs(spec) do
                if key ~= "op" and key ~= "calls" and key ~= "unless_mod" then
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
end

register_species {
    {
        op = "replace",
        id = "FISH",
        description = ccb.content.text("a fish"),
        bleeds = "fd_blood",
        calls = {
            { "flag", "EVIL_EYE_IMMUNE_MONSTER" },
            { "fear", "HURT" },
            { "fear", "FRIEND_ATTACKED" },
        },
    },
    { id = "NIGHT_CREATURE", description = ccb.content.text("One of the children of the night") },
    { unless_mod = "magiclysm", id = "SUMMONED_CREATURE", description = ccb.content.text("a creature summoned by magic") },
    {
        id = "CHANGELING",
        description = ccb.content.text("a creature from under the hill"),
        calls = { { "fear", "HURT" } },
    },
    {
        id = "CHANGELING_NOBLE",
        description = ccb.content.text("one of the leaders of the people under the hill"),
        calls = { { "fear", "HURT" } },
    },
    {
        id = "MARCH_LORD",
        description = ccb.content.text("one of the warlords from under the hill"),
        calls = { { "fear", "HURT" } },
    },
    {
        id = "IERDE",
        description = ccb.content.text("an earth elemental spirit"),
        calls = { { "fear", "HURT" } },
    },
    {
        id = "UNDINE",
        description = ccb.content.text("a water elemental spirit"),
        calls = { { "fear", "HURT" } },
    },
    {
        id = "ARVORE",
        description = ccb.content.text("a plant elemental spirit"),
        calls = { { "fear", "HURT" } },
    },
    {
        id = "SALAMANDER",
        description = ccb.content.text("a fire elemental spirit"),
        calls = { { "fear", "HURT" } },
    },
    {
        id = "HOMULLUS",
        description = ccb.content.text("an elemental spirit of humanity"),
        calls = { { "fear", "HURT" } },
    },
    {
        id = "SYLPH",
        description = ccb.content.text("an air elemental spirit"),
        calls = { { "fear", "HURT" } },
    },
    { id = "NATURE_SPIRIT", description = ccb.content.text("A spirit of nature") },
    { id = "SHABRIRI", description = ccb.content.text("A blinding spirit") },
    { id = "THORNBEAST", description = ccb.content.text("A magickally-animated mass of thorns, born to kill vampires") },
    {
        id = "RENFIELD",
        description = ccb.content.text("a variety of creatures that have partaken of the unholy blood of the vampyr"),
        calls = { { "fear", "FIRE" } },
    },
    {
        id = "VAMPIRE",
        description = ccb.content.text("a variety of creatures that subsist off the blood of living humans"),
        calls = {
            { "flag", "NO_NECRO" },
            { "flag", "VAMP_VIRUS" },
            { "flag", "DRACULIN_IMMUNE" },
            { "fear", "FIRE" },
        },
    },
    {
        id = "VAMPIRE_ANATHEMA",
        description = ccb.content.text("a being who devoured vampires to become better at killing them."),
        calls = {
            { "flag", "NO_NECRO" },
            { "flag", "VAMP_VIRUS" },
            { "flag", "DRACULIN_IMMUNE" },
        },
    },
    {
        id = "NIGHTMARE",
        description = ccb.content.text("creatures made from dreams, technically not alive"),
        calls = { { "flag", "DRACULIN_IMMUNE" } },
    },
    {
        id = "GRACKEN",
        description = ccb.content.text("Grackens from the nether"),
        calls = { { "fear", "HURT" } },
    },
    { id = "SHAPESHIFTER", description = ccb.content.text("A creature that can take more than one form at will") },
}
