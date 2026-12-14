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
        id = "poison",
        name = ccb.content.text("poison", { context = "damage_type" }),
        magic_color = "green",
        melee_only = false,
        physical = false,
        monster_difficulty = true,
        material_required = false,
        calls = {
            { "immune_character_flag", "POISON_IMMUNE" },
            { "immune_monster_flag", "POISONPROOF" },
        },
    },
    {
        id = "light",
        name = ccb.content.text("light", { context = "damage_type" }),
        magic_color = "yellow",
        melee_only = false,
        physical = false,
        monster_difficulty = true,
        material_required = false,
        calls = { { "derived", "heat", 2 } },
    },
    {
        id = "necrotic",
        name = ccb.content.text("necrotic", { context = "damage_type" }),
        magic_color = "black_green",
        melee_only = false,
        physical = false,
        monster_difficulty = true,
        material_required = false,
        calls = { { "immune_monster_flag", "TIMELESS" } },
    },
    {
        id = "sonic",
        name = ccb.content.text("sonic", { context = "damage_type" }),
        magic_color = "h_white",
        bash_conversion_factor = 0.4,
        melee_only = false,
        physical = false,
        monster_difficulty = true,
        material_required = false,
        calls = { { "derived", "bash", 0.4 } },
    },
    {
        id = "psionic",
        name = ccb.content.text("psionic", { context = "damage_type" }),
        magic_color = "pink",
        melee_only = false,
        physical = false,
        monster_difficulty = true,
        material_required = false,
        calls = {
            { "immune_character_flag", "PSIONIC_IMMUNE" },
            { "immune_monster_flag", "PSIONICPROOF" },
        },
    },
    {
        id = "gravity",
        name = ccb.content.text("gravity", { context = "damage_type" }),
        magic_color = "white_magenta",
        bash_conversion_factor = 0.8,
        melee_only = false,
        physical = false,
        monster_difficulty = true,
        material_required = false,
    },
    {
        id = "nether",
        name = ccb.content.text("nether", { context = "damage_type" }),
        magic_color = "i_pink",
        melee_only = false,
        physical = false,
        monster_difficulty = true,
        material_required = false,
        calls = {
            { "immune_character_flag", "NETHER_IMMUNE" },
            { "immune_monster_flag", "NETHERPROOF" },
        },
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
        id = "poison",
        display = "basic",
        verb = ccb.content.text("poisoning"),
        calls = {
            { "section", "bionic", 850, true },
            { "section", "protection", 550, true },
            { "section", "pet_protection", 850, true },
            { "section", "melee", 850, true },
            { "section", "ablative", 850, true },
        },
    },
    {
        id = "light",
        display = "basic",
        verb = ccb.content.text("light"),
        calls = {
            { "section", "bionic", 710, true },
            { "section", "protection", 910, true },
            { "section", "pet_protection", 610, true },
            { "section", "melee", 710, true },
            { "section", "ablative", 710, true },
        },
    },
    {
        id = "necrotic",
        display = "basic",
        verb = ccb.content.text("necrotizing"),
        calls = {
            { "section", "bionic", 890, true },
            { "section", "protection", 590, true },
            { "section", "pet_protection", 890, true },
            { "section", "melee", 890, true },
            { "section", "ablative", 890, true },
        },
    },
    {
        id = "sonic",
        display = "basic",
        verb = ccb.content.text("sonic"),
        calls = {
            { "section", "bionic", 990, true },
            { "section", "protection", 690, true },
            { "section", "pet_protection", 990, true },
            { "section", "melee", 990, true },
            { "section", "ablative", 990, true },
        },
    },
    {
        id = "psionic",
        display = "basic",
        verb = ccb.content.text("psionic"),
        calls = {
            { "section", "bionic", 1000, true },
            { "section", "protection", 700, true },
            { "section", "pet_protection", 1000, true },
            { "section", "melee", 1000, true },
            { "section", "ablative", 1000, true },
        },
    },
    {
        id = "gravity",
        display = "basic",
        verb = ccb.content.text("gravity"),
        calls = {
            { "section", "bionic", 1100, true },
            { "section", "protection", 800, true },
            { "section", "pet_protection", 1100, true },
            { "section", "melee", 1100, true },
            { "section", "ablative", 1100, true },
        },
    },
    {
        id = "nether",
        display = "basic",
        verb = ccb.content.text("nether"),
        calls = {
            { "section", "bionic", 1200, true },
            { "section", "protection", 800, true },
            { "section", "pet_protection", 1200, true },
            { "section", "melee", 1200, true },
            { "section", "ablative", 1200, true },
        },
    },
}
