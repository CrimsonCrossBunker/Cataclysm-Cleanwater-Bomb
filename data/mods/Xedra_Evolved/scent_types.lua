local ccb = require("ccb")
local content = ccb.content

local function add_scent_types(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.ScentType(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

add_scent_types {
    {
        id = "sc_fae",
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
            { "receptive_species", "MOLLUSK" },
            { "receptive_species", "WORM" },
            { "receptive_species", "HORROR" },
            { "receptive_species", "ABERRATION" },
            { "receptive_species", "HALLUCINATION" },
            { "receptive_species", "UNKNOWN" },
            { "receptive_species", "ZOMBIE" },
        },
    },
    {
        id = "sc_vampire",
        calls = {
            { "receptive_species", "NETHER" },
            { "receptive_species", "HORROR" },
            { "receptive_species", "ABERRATION" },
            { "receptive_species", "HALLUCINATION" },
            { "receptive_species", "UNKNOWN" },
        },
    },
}
