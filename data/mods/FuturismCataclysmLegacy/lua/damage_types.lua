local ccb = require("ccb")
local content = ccb.content

local function add_damage_types(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.DamageType(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

add_damage_types {
    {
        id = "fcl_plasma",
        name = ccb.content.text("plasma", { context = "damage_type" }),
        magic_color = "pink",
        bash_conversion_factor = 0.4,
        physical = true,
        calls = { { "derived", "heat", 0.4 } },
    },
    {
        id = "fcl_laser",
        name = ccb.content.text("laser", { context = "damage_type" }),
        magic_color = "red",
        bash_conversion_factor = 0.4,
        physical = true,
        calls = { { "derived", "heat", 0.8 } },
    },
}

local function add_damage_info_orders(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.DamageInfoOrder(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

add_damage_info_orders {
    {
        id = "fcl_plasma",
        display = "basic",
        verb = ccb.content.text("melting", { context = "damage_type" }),
        calls = {
            { "section", "bionic", 407, true },
            { "section", "protection", 307, true },
            { "section", "pet_protection", 307, true },
            { "section", "melee", 407, true },
            { "section", "ablative", 307, true },
        },
    },
    {
        id = "fcl_laser",
        display = "basic",
        verb = ccb.content.text("melting", { context = "damage_type" }),
        calls = {
            { "section", "bionic", 393, true },
            { "section", "protection", 293, true },
            { "section", "pet_protection", 293, true },
            { "section", "melee", 393, true },
            { "section", "ablative", 293, true },
        },
    },
}
