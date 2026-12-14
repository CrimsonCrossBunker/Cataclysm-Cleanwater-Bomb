local ccb = require("ccb")
local content = ccb.content

local function add_vitamins(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.Vitamin(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

add_vitamins {
    {
        id = "vitamin_psionic_drain",
        name = ccb.content.text("Nether-Attunement Counter"),
        kind = "counter",
        minimum = 0,
        maximum = 250,
        rate_turns = 300,
        excess = "effect_disease_psionic_drain",
        calls = {
            { "excess_range", 15, 34 },
            { "excess_range", 35, 54 },
            { "excess_range", 55, 74 },
            { "excess_range", 75, 94 },
            { "excess_range", 95, 114 },
            { "excess_range", 115, 134 },
            { "excess_range", 135, 154 },
            { "excess_range", 155, 174 },
            { "excess_range", 175, 194 },
            { "excess_range", 195, 214 },
            { "excess_range", 215, 234 },
            { "excess_range", 235, 250 },
        },
    },
    {
        id = "passenger_pigeon_aura",
        name = ccb.content.text("Passenger Pigeon Aura"),
        kind = "counter",
        minimum = 0,
        maximum = 1000,
        rate_turns = 60,
        deficiency = "pigeon_aura_prep",
        excess = "pigeon_aura",
        calls = {
            { "deficiency_range", 1, 400 },
            { "excess_range", 401, 1000 },
        },
    },
    {
        id = "vitamin_maintained_powers",
        name = ccb.content.text("Maintained Powers Counter"),
        kind = "counter",
        minimum = 0,
        maximum = 100,
        rate_turns = 0,
    },
    {
        id = "vitamin_psi_learning_counter",
        name = ccb.content.text("Psionic Powers Learning Counter"),
        kind = "counter",
        minimum = 0,
        maximum = 1,
        rate_turns = 0,
    },
}
