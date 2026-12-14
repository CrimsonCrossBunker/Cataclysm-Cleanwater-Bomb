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
        id = "DM_VAMPIRE",
        description = ccb.content.text("a variety of creatures that subsist off the blood of living humans"),
        calls = {
            { "flag", "NO_NECRO" },
            { "flag", "VAMP_VIRUS" },
            { "flag", "ALL_SEEING" },
            { "flag", "NEMESIS" },
        },
    },
    {
        id = "DM_XEDRA_EVOLVED",
        calls = {
            { "flag", "ALL_SEEING" },
            { "flag", "NEMESIS" },
            { "flag", "BASHES" },
        },
    },
}
