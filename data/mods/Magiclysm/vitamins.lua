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
        id = "mutagen_black_dragon",
        name = ccb.content.text("Black Dragon Mutagen"),
        kind = "counter",
        minimum = 0,
        maximum = 2500,
        rate_turns = 3600,
        excess = "mutagen_black_dragon",
        calls = {
            { "excess_range", 100, 500 },
            { "excess_range", 501, 2199 },
            { "excess_range", 2200, 2500 },
        },
    },
    {
        id = "mutagen_manatouched",
        name = ccb.content.text("Concentrated Mana Mutagen"),
        kind = "counter",
        minimum = 0,
        maximum = 2500,
        rate_turns = 3600,
        excess = "mutagen_manatouched",
        calls = {
            { "excess_range", 100, 500 },
            { "excess_range", 501, 2199 },
            { "excess_range", 2200, 2500 },
        },
    },
    {
        id = "vitamin_elven_wilderness",
        name = ccb.content.text("The Longing"),
        kind = "counter",
        minimum = -336,
        maximum = 96,
        rate_turns = 0,
        deficiency = "effect_vitamin_elven_wilderness",
        excess = "effect_vitamin_elven_wilderness_bonus",
        calls = {
            { "deficiency_range", -24, -84 },
            { "deficiency_range", -85, -168 },
            { "deficiency_range", -169, -252 },
            { "deficiency_range", -253, -336 },
            { "excess_range", 96, 96 },
        },
    },
    {
        id = "mutagen_species_dwarf",
        name = ccb.content.text("Dwarven Purifier"),
        kind = "counter",
        minimum = 0,
        maximum = 2500,
        rate_turns = 3600,
        excess = "mutagen_species_dwarf",
        calls = {
            { "excess_range", 100, 500 },
            { "excess_range", 501, 2199 },
            { "excess_range", 2200, 2500 },
        },
    },
    {
        id = "mutagen_species_elf",
        name = ccb.content.text("Elven Purifier"),
        kind = "counter",
        minimum = 0,
        maximum = 2500,
        rate_turns = 3600,
        excess = "mutagen_species_elf",
        calls = {
            { "excess_range", 100, 500 },
            { "excess_range", 501, 2199 },
            { "excess_range", 2200, 2500 },
        },
    },
    {
        id = "mutagen_species_goblin",
        name = ccb.content.text("Goblin Purifier"),
        kind = "counter",
        minimum = 0,
        maximum = 2500,
        rate_turns = 3600,
        excess = "mutagen_species_goblin",
        calls = {
            { "excess_range", 100, 500 },
            { "excess_range", 501, 2199 },
            { "excess_range", 2200, 2500 },
        },
    },
    {
        id = "mutagen_species_lizardfolk",
        name = ccb.content.text("Lizardfolk Purifier"),
        kind = "counter",
        minimum = 0,
        maximum = 2500,
        rate_turns = 3600,
        excess = "mutagen_species_lizardfolk",
        calls = {
            { "excess_range", 100, 500 },
            { "excess_range", 501, 2199 },
            { "excess_range", 2200, 2500 },
        },
    },
    {
        id = "mutagen_species_ravenfolk",
        name = ccb.content.text("Ravenfolk Purifier"),
        kind = "counter",
        minimum = 0,
        maximum = 2500,
        rate_turns = 3600,
        excess = "mutagen_species_ravenfolk",
        calls = {
            { "excess_range", 100, 500 },
            { "excess_range", 501, 2199 },
            { "excess_range", 2200, 2500 },
        },
    },
}
