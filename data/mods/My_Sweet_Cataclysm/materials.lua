local ccb = require("ccb")
local content = ccb.content

local function register_materials(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "op" and key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.Material(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content[spec.op or "add"](entry)
    end
end

register_materials {
    {
        op = "replace",
        id = "sugar",
        name = ccb.content.text("Sugar"),
        bash_damage_verb = ccb.content.text("damaged", { context = "verb" }),
        cut_damage_verb = ccb.content.text("damaged", { context = "verb" }),
        chip_resistance = 0,
        density = 1,
        specific_heat_liquid = 2.03,
        specific_heat_solid = 2.03,
        latent_heat = 57,
        calls = {
            { "resistance", "bash", 0 },
            { "resistance", "cut", 0 },
            { "resistance", "acid", 1 },
            { "resistance", "heat", 1 },
            { "resistance", "bullet", 0 },
            { "resistance", "electric", 1 },
            { "damage_adjective", 1, ccb.content.text("lightly damaged") },
            { "damage_adjective", 2, ccb.content.text("damaged", { context = "adjective" }) },
            { "damage_adjective", 3, ccb.content.text("very damaged") },
            { "damage_adjective", 4, ccb.content.text("thoroughly damaged") },
            { "burn", 1, false, 0, 1, 1, 1 },
            { "burn", 2, false, 0, 1, 1, 2 },
            { "burn", 3, false, 0, 1, 1, 3 },
        },
    },
    {
        id = "rock_candy",
        name = ccb.content.text("rock candy"),
        bash_damage_verb = ccb.content.text("cracked"),
        cut_damage_verb = ccb.content.text("chipped"),
        chip_resistance = 20,
        density = 1,
        specific_heat_liquid = 0.82,
        specific_heat_solid = 0.45,
        latent_heat = 273,
        calls = {
            { "resistance", "bash", 6 },
            { "resistance", "cut", 6 },
            { "resistance", "acid", 8 },
            { "resistance", "heat", 3 },
            { "resistance", "bullet", 3 },
            { "resistance", "electric", 2 },
            { "damage_adjective", 1, ccb.content.text("scratched") },
            { "damage_adjective", 2, ccb.content.text("cut") },
            { "damage_adjective", 3, ccb.content.text("cracked") },
            { "damage_adjective", 4, ccb.content.text("shattered") },
            { "burn", 1, false, 0, 1, 1, 1 },
            { "burn", 2, false, 0, 1, 1, 2 },
            { "burn", 3, false, 0, 1, 1, 3 },
            { "burn_product", "sugar", 1 },
        },
    },
}
