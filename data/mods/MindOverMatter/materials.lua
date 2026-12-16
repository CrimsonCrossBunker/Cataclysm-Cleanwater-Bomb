local ccb = require("ccb")
local content = ccb.content

local function add_materials(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.Material(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

add_materials {
    {
        id = "telekinetic_force",
        name = ccb.content.text("Telekinetic Force"),
        bash_damage_verb = ccb.content.text("rippled"),
        cut_damage_verb = ccb.content.text("pierced"),
        chip_resistance = 6,
        breathability = 5,
        density = 1.5,
        specific_heat_liquid = 0.82,
        specific_heat_solid = 0.45,
        latent_heat = 273,
        soft = true,
        calls = {
            { "resistance", "bash", 3 },
            { "resistance", "cut", 4 },
            { "resistance", "acid", 4 },
            { "resistance", "heat", 0 },
            { "resistance", "bullet", 6 },
            { "resistance", "electric", 2 },
            { "damage_adjective", 1, ccb.content.text("damaged", { context = "adjective" }) },
            { "damage_adjective", 2, ccb.content.text("strained") },
            { "damage_adjective", 3, ccb.content.text("fractured") },
            { "damage_adjective", 4, ccb.content.text("eradicated") },
        },
    },
    {
        id = "nether_crystal",
        name = ccb.content.text("Netherum Crystal"),
        bash_damage_verb = ccb.content.text("chipped"),
        cut_damage_verb = ccb.content.text("scratched"),
        chip_resistance = 100,
        density = 15,
        specific_heat_liquid = 0.52,
        specific_heat_solid = 0.52,
        latent_heat = 5200,
        calls = {
            { "resistance", "bash", 5 },
            { "resistance", "cut", 5 },
            { "resistance", "acid", 100 },
            { "resistance", "heat", 10 },
            { "resistance", "bullet", 2 },
            { "resistance", "electric", 100 },
            { "damage_adjective", 1, ccb.content.text("marked") },
            { "damage_adjective", 2, ccb.content.text("chipped") },
            { "damage_adjective", 3, ccb.content.text("cracked") },
            { "damage_adjective", 4, ccb.content.text("shattered") },
        },
    },
    { id = "light", copy_from = "sunlight", name = ccb.content.text("Light") },
    {
        id = "black_liquid",
        name = ccb.content.text("Black liquid"),
        bash_damage_verb = ccb.content.text("ripples"),
        cut_damage_verb = ccb.content.text("passed through"),
        chip_resistance = 10,
        breathability = 1,
        density = 2,
        specific_heat_liquid = 1,
        specific_heat_solid = 0.108,
        latent_heat = 800,
        freezing_point = -460,
        soft = true,
        conductive = false,
        calls = {
            { "resistance", "bash", 8 },
            { "resistance", "cut", 0 },
            { "resistance", "acid", 8 },
            { "resistance", "heat", 4 },
            { "resistance", "bullet", 4 },
            { "damage_adjective", 1, ccb.content.text("bothered") },
            { "damage_adjective", 2, ccb.content.text("annoyed") },
            { "damage_adjective", 3, ccb.content.text("irritated") },
            { "damage_adjective", 4, ccb.content.text("destroyed") },
        },
    },
    {
        id = "fifth_sun_antiballistic_cloth",
        name = ccb.content.text("ichcayolli"),
        bash_damage_verb = ccb.content.text("ripped"),
        cut_damage_verb = ccb.content.text("cut"),
        chip_resistance = 20,
        breathability = 2,
        density = 1.2,
        sheet_thickness = 1.2,
        specific_heat_liquid = 0.82,
        specific_heat_solid = 0.45,
        latent_heat = 273,
        soft = true,
        calls = {
            { "resistance", "bash", 1.5 },
            { "resistance", "cut", 2 },
            { "resistance", "acid", 6 },
            { "resistance", "heat", 2 },
            { "resistance", "bullet", 5 },
            { "damage_adjective", 1, ccb.content.text("ripped") },
            { "damage_adjective", 2, ccb.content.text("torn") },
            { "damage_adjective", 3, ccb.content.text("shredded") },
            { "damage_adjective", 4, ccb.content.text("tattered") },
        },
    },
}
