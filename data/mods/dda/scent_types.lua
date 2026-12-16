local ccb = require("ccb")
local content = ccb.content

local function register_entries(entries)
    for _, spec in ipairs(entries) do
        if type(spec) == "string" then
            content.add(content.ScentType { id = spec })
        else
            local opts = {}
            for k, v in pairs(spec) do
                if k ~= "calls" then
                    opts[k] = v
                end
            end
            local entry = content.ScentType(opts)
            if spec.calls then
                for _, call in ipairs(spec.calls) do
                    entry[call[1]](entry, table.unpack(call, 2))
                end
            end
            content.add(entry)
        end
    end
end

register_entries {
    -- Native scent types
    {
        id = "sc_human",
        calls = {
            { "receptive_species", "MAMMAL" },
            { "receptive_species", "BIRD" },
            { "receptive_species", "AMPHIBIAN" },
            { "receptive_species", "REPTILE" },
            { "receptive_species", "FISH" },
            { "receptive_species", "MUTANT" },
            { "receptive_species", "NETHER" },
            { "receptive_species", "SLIME" },
            { "receptive_species", "FUNGUS" },
            { "receptive_species", "INSECT" },
            { "receptive_species", "CENTIPEDE" },
            { "receptive_species", "SPIDER" },
            { "receptive_species", "PLANT" },
            { "receptive_species", "MOLLUSK" },
            { "receptive_species", "WORM" },
            { "receptive_species", "HORROR" },
            { "receptive_species", "ABERRATION" },
            { "receptive_species", "HALLUCINATION" },
            { "receptive_species", "TINDALOS" },
            { "receptive_species", "UNKNOWN" },
        },
    },
    {
        id = "sc_flower",
        calls = {
            { "receptive_species", "MAMMAL" },
            { "receptive_species", "INSECT" },
            { "receptive_species", "MOLLUSK" },
            { "receptive_species", "BIRD" },
        },
    },
    {
        id = "sc_fetid",
        calls = {
            { "receptive_species", "MAMMAL" },
            { "receptive_species", "BIRD" },
            { "receptive_species", "AMPHIBIAN" },
            { "receptive_species", "REPTILE" },
            { "receptive_species", "FISH" },
            { "receptive_species", "MUTANT" },
            { "receptive_species", "NETHER" },
            { "receptive_species", "SLIME" },
            { "receptive_species", "FUNGUS" },
            { "receptive_species", "INSECT" },
            { "receptive_species", "CENTIPEDE" },
            { "receptive_species", "SPIDER" },
            { "receptive_species", "PLANT" },
            { "receptive_species", "MOLLUSK" },
            { "receptive_species", "WORM" },
            { "receptive_species", "HORROR" },
            { "receptive_species", "ABERRATION" },
            { "receptive_species", "HALLUCINATION" },
            { "receptive_species", "HUMAN" },
            { "receptive_species", "TINDALOS" },
            { "receptive_species", "UNKNOWN" },
        },
    },
    {
        id = "sc_bile",
        calls = {
            { "receptive_species", "MAMMAL" },
            { "receptive_species", "BIRD" },
            { "receptive_species", "AMPHIBIAN" },
            { "receptive_species", "REPTILE" },
            { "receptive_species", "FISH" },
            { "receptive_species", "MUTANT" },
            { "receptive_species", "NETHER" },
            { "receptive_species", "SLIME" },
            { "receptive_species", "FUNGUS" },
            { "receptive_species", "INSECT" },
            { "receptive_species", "CENTIPEDE" },
            { "receptive_species", "SPIDER" },
            { "receptive_species", "PLANT" },
            { "receptive_species", "MOLLUSK" },
            { "receptive_species", "WORM" },
            { "receptive_species", "HORROR" },
            { "receptive_species", "ABERRATION" },
            { "receptive_species", "HALLUCINATION" },
            { "receptive_species", "HUMAN" },
            { "receptive_species", "TINDALOS" },
            { "receptive_species", "UNKNOWN" },
        },
    },
}
