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
        id = "fibercloth",
        name = ccb.content.text("Fibercloth"),
        salvaged_into = "fibercloth_patchwork",
        repaired_with = "fibercloth_patchwork",
        bash_damage_verb = ccb.content.text("ripped"),
        cut_damage_verb = ccb.content.text("cut"),
        chip_resistance = 6,
        breathability = 2,
        repair_difficulty = 1,
        wind_resistance = 70,
        density = 1.6,
        specific_heat_liquid = 0.02,
        specific_heat_solid = 0.02,
        latent_heat = 205,
        soft = true,
        calls = {
            { "resistance", "bash", 1 },
            { "resistance", "cut", 1 },
            { "resistance", "acid", 3 },
            { "resistance", "heat", 0 },
            { "resistance", "bullet", 1 },
            { "damage_adjective", 1, ccb.content.text("ripped") },
            { "damage_adjective", 2, ccb.content.text("torn") },
            { "damage_adjective", 3, ccb.content.text("shredded") },
            { "damage_adjective", 4, ccb.content.text("tattered") },
            { "burn", 1, false, 200, 0.6, 1, 0.025 },
            { "burn", 2, false, 825, 1.2, 1, 0.05 },
            { "burn", 3, false, 0, 1.8, 1, 0.075 },
            { "burn_product", "ash", 0.013 },
        },
    },
}
