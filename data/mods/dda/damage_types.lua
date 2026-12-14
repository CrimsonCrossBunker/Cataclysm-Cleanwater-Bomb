local ccb = require("ccb")
local content = ccb.content

local function register_entries(entries)
    for _, spec in ipairs(entries) do
        local opts = {}
        for k, v in pairs(spec) do
            if k ~= "calls" and k ~= "ctor" then
                opts[k] = v
            end
        end
        local entry = content[spec.ctor or "DamageType"](opts)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

register_entries {
    -- Native damage-type definitions
    {
        id = "bash",
        name = ccb.content.text("bash", { context = "damage_type" }),
        skill = "bashing",
        magic_color = "magenta",
        bash_conversion_factor = 1.0,
        melee_crit_dmg_mult = 0.5,
        melee_crit_armor_mult = 0.5,
        melee_only = true,
        physical = true,
        monster_difficulty = true,
        material_required = true,
        calls = { { "immune_character_flag", "BASH_IMMUNE" } },
    },
    {
        id = "cut",
        name = ccb.content.text("cut", { context = "damage_type" }),
        skill = "cutting",
        magic_color = "light_gray",
        bash_conversion_factor = 0.75,
        melee_crit_dmg_mult = 0.25,
        melee_crit_dmg_mult_per_skill = 0.02,
        melee_crit_armor_mult = 0.75,
        melee_crit_armor_penetration = 5,
        melee_only = true,
        physical = true,
        monster_difficulty = true,
        edged = true,
        material_required = true,
        calls = { { "immune_character_flag", "CUT_IMMUNE" } },
    },
    {
        id = "stab",
        name = ccb.content.text("pierce", { context = "damage_type" }),
        skill = "stabbing",
        magic_color = "light_red",
        bash_conversion_factor = 0.6,
        melee_crit_dmg_mult_per_skill = 0.1,
        melee_crit_armor_mult = 0.66,
        melee_only = true,
        physical = true,
        monster_difficulty = true,
        edged = true,
        calls = { { "derived", "cut", 0.8 }, { "immune_character_flag", "STAB_IMMUNE" } },
    },
    {
        id = "bullet",
        name = ccb.content.text("ballistic", { context = "damage_type" }),
        magic_color = "light_red",
        bash_conversion_factor = 0.5,
        physical = true,
        monster_difficulty = true,
        material_required = true,
        calls = { { "immune_character_flag", "BULLET_IMMUNE" }, { "immune_monster_flag", "BULLETPROOF" } },
    },
    {
        id = "acid",
        name = ccb.content.text("acid", { context = "damage_type" }),
        magic_color = "light_green",
        physical = false,
        environmental = true,
        material_required = true,
        calls = {
            { "derived", "cut", 0.5 },
            { "immune_character_flag", "ACID_IMMUNE" },
            { "immune_monster_flag", "ACIDPROOF" },
        },
    },
    {
        id = "electric",
        name = ccb.content.text("electric", { context = "damage_type" }),
        magic_color = "light_blue",
        physical = false,
        calls = {
            { "immune_character_flag", "ELECTRIC_IMMUNE" },
            { "immune_monster_flag", "ELECTRIC" },
            { "immune_monster_flag", "ELECTRIC_FIELD" },
        },
    },
    {
        id = "heat",
        name = ccb.content.text("fire", { context = "damage_type" }),
        magic_color = "red",
        physical = false,
        environmental = true,
        material_required = true,
        calls = { { "immune_character_flag", "HEAT_IMMUNE" }, { "immune_monster_flag", "FIREPROOF" } },
    },
    {
        id = "cold",
        name = ccb.content.text("cold", { context = "damage_type" }),
        magic_color = "white",
        physical = false,
        calls = { { "immune_character_flag", "COLD_IMMUNE" }, { "immune_monster_flag", "COLDPROOF" } },
    },
    {
        id = "biological",
        name = ccb.content.text("biological", { context = "damage_type" }),
        magic_color = "green",
        bash_conversion_factor = 0.0,
        physical = false,
        no_resist = true,
        calls = { { "immune_character_flag", "BIO_IMMUNE" }, { "immune_monster_flag", "BIOLOGICALPROOF" } },
    },
    {
        id = "pure",
        name = ccb.content.text("pure", { context = "damage_type" }),
        magic_color = "dark_gray",
        physical = false,
        no_resist = true,
    },
    -- Native damage-info order definitions
    {
        id = "bash",
        display = "detailed",
        verb = ccb.content.text("bashing"),

        ctor = "DamageInfoOrder",
        calls = {
            { "section", "bionic", 100, true },
            { "section", "protection", 100, true },
            { "section", "pet_protection", 100, true },
            { "section", "melee", 100, true },
            { "section", "ablative", 100, true },
        },
    },
    {
        id = "cut",
        display = "detailed",
        verb = ccb.content.text("cutting"),

        ctor = "DamageInfoOrder",
        calls = {
            { "section", "bionic", 200, true },
            { "section", "protection", 200, true },
            { "section", "pet_protection", 200, true },
            { "section", "melee", 200, true },
            { "section", "ablative", 200, true },
        },
    },
    {
        id = "stab",
        display = "detailed",
        verb = ccb.content.text("piercing"),

        ctor = "DamageInfoOrder",
        calls = {
            { "section", "bionic", 300, true },
            { "section", "protection", 400, true },
            { "section", "pet_protection", 400, false },
            { "section", "melee", 300, true },
            { "section", "ablative", 400, true },
        },
    },
    {
        id = "bullet",
        display = "detailed",
        verb = ccb.content.text("shooting"),

        ctor = "DamageInfoOrder",
        calls = {
            { "section", "bionic", 400, true },
            { "section", "protection", 300, true },
            { "section", "pet_protection", 300, true },
            { "section", "melee", 400, false },
            { "section", "ablative", 300, true },
        },
    },
    {
        id = "acid",
        display = "basic",
        verb = ccb.content.text("corroding"),

        ctor = "DamageInfoOrder",
        calls = {
            { "section", "bionic", 500, true },
            { "section", "protection", 800, true },
            { "section", "pet_protection", 500, true },
            { "section", "melee", 500, false },
            { "section", "ablative", 500, false },
        },
    },
    {
        id = "electric",
        display = "detailed",
        verb = ccb.content.text("shocking"),

        ctor = "DamageInfoOrder",
        calls = {
            { "section", "bionic", 600, true },
            { "section", "protection", 700, true },
            { "section", "pet_protection", 700, false },
            { "section", "melee", 600, false },
            { "section", "ablative", 600, false },
        },
    },
    {
        id = "heat",
        display = "basic",
        verb = ccb.content.text("burning"),

        ctor = "DamageInfoOrder",
        calls = {
            { "section", "bionic", 700, true },
            { "section", "protection", 900, true },
            { "section", "pet_protection", 600, true },
            { "section", "melee", 700, false },
            { "section", "ablative", 700, false },
        },
    },
    {
        id = "cold",
        display = "detailed",
        verb = ccb.content.text("freezing"),

        ctor = "DamageInfoOrder",
        calls = {
            { "section", "bionic", 800, true },
            { "section", "protection", 500, true },
            { "section", "pet_protection", 800, false },
            { "section", "melee", 800, false },
            { "section", "ablative", 800, false },
        },
    },
    {
        id = "biological",
        display = "detailed",

        ctor = "DamageInfoOrder",
        calls = {
            { "section", "bionic", 900, true },
            { "section", "protection", 600, true },
            { "section", "pet_protection", 900, false },
            { "section", "melee", 900, false },
            { "section", "ablative", 900, false },
        },
    },
    {
        id = "pure",
        display = "none",

        ctor = "DamageInfoOrder",
        calls = {
            { "section", "bionic", 999999, false },
            { "section", "protection", 999999, false },
            { "section", "pet_protection", 999999, false },
            { "section", "melee", 999999, false },
            { "section", "ablative", 999999, false },
        },
    },
}
