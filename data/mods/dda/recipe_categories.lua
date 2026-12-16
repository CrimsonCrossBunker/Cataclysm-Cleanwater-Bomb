local ccb = require("ccb")
local content = ccb.content

local function register_entries(entries)
    for _, spec in ipairs(entries) do
        local opts = {}
        for k, v in pairs(spec) do
            if k ~= "calls" then
                opts[k] = v
            end
        end
        local entry = content.RecipeCategory(opts)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

register_entries {
    -- Native recipe categories
    {
        id = "CC_*",
        hidden = false,
        practice = false,
        building = false,
        wildcard = true,
        calls = {
            { "subcategory", "CSC_*_FAVORITE" },
            { "subcategory", "CSC_*_RECENT" },
            { "subcategory", "CSC_*_HIDDEN" },
            { "subcategory", "CSC_*_NESTED" },
        },
    },
    {
        id = "CC_WEAPON",
        hidden = false,
        practice = false,
        building = false,
        wildcard = false,
        calls = {
            { "subcategory", "CSC_ALL" },
            { "subcategory", "CSC_WEAPON_BASHING" },
            { "subcategory", "CSC_WEAPON_CUTTING" },
            { "subcategory", "CSC_WEAPON_PIERCING" },
            { "subcategory", "CSC_WEAPON_UNARMED" },
            { "subcategory", "CSC_WEAPON_RANGED" },
            { "subcategory", "CSC_WEAPON_EXPLOSIVE" },
            { "subcategory", "CSC_WEAPON_MODS" },
            { "subcategory", "CSC_WEAPON_MAGAZINES" },
            { "subcategory", "CSC_WEAPON_OTHER" },
        },
    },
    {
        id = "CC_AMMO",
        hidden = false,
        practice = false,
        building = false,
        wildcard = false,
        calls = {
            { "subcategory", "CSC_ALL" },
            { "subcategory", "CSC_AMMO_PISTOL" },
            { "subcategory", "CSC_AMMO_RIFLE" },
            { "subcategory", "CSC_AMMO_SHOT" },
            { "subcategory", "CSC_AMMO_GRENADES" },
            { "subcategory", "CSC_AMMO_ARROWS" },
            { "subcategory", "CSC_AMMO_COMPONENTS" },
            { "subcategory", "CSC_AMMO_OTHER" },
        },
    },
    {
        id = "CC_FOOD",
        hidden = false,
        practice = false,
        building = false,
        wildcard = false,
        calls = {
            { "subcategory", "CSC_ALL" },
            { "subcategory", "CSC_FOOD_DRINKS" },
            { "subcategory", "CSC_FOOD_DRY" },
            { "subcategory", "CSC_FOOD_MEAT" },
            { "subcategory", "CSC_FOOD_VEGGI" },
            { "subcategory", "CSC_FOOD_SNACK" },
            { "subcategory", "CSC_FOOD_BREAD" },
            { "subcategory", "CSC_FOOD_PASTA" },
            { "subcategory", "CSC_FOOD_BREW" },
            { "subcategory", "CSC_FOOD_SEEDS" },
            { "subcategory", "CSC_FOOD_OTHER" },
        },
    },
    {
        id = "CC_CHEM",
        hidden = false,
        practice = false,
        building = false,
        wildcard = false,
        calls = {
            { "subcategory", "CSC_ALL" },
            { "subcategory", "CSC_CHEM_DRUGS" },
            { "subcategory", "CSC_CHEM_FUEL" },
            { "subcategory", "CSC_CHEM_MUTAGEN" },
            { "subcategory", "CSC_CHEM_CHEMICALS" },
            { "subcategory", "CSC_CHEM_OTHER" },
        },
    },
    {
        id = "CC_ELECTRONIC",
        hidden = false,
        practice = false,
        building = false,
        wildcard = false,
        calls = {
            { "subcategory", "CSC_ALL" },
            { "subcategory", "CSC_ELECTRONIC_TOOLS" },
            { "subcategory", "CSC_ELECTRONIC_PARTS" },
            { "subcategory", "CSC_ELECTRONIC_LIGHTING" },
            { "subcategory", "CSC_ELECTRONIC_COMPONENTS" },
            { "subcategory", "CSC_ELECTRONIC_OTHER" },
        },
    },
    {
        id = "CC_ARMOR",
        hidden = false,
        practice = false,
        building = false,
        wildcard = false,
        calls = {
            { "subcategory", "CSC_ALL" },
            { "subcategory", "CSC_ARMOR_STORAGE" },
            { "subcategory", "CSC_ARMOR_SUIT" },
            { "subcategory", "CSC_ARMOR_HEAD" },
            { "subcategory", "CSC_ARMOR_TORSO" },
            { "subcategory", "CSC_ARMOR_ARMS" },
            { "subcategory", "CSC_ARMOR_HANDS" },
            { "subcategory", "CSC_ARMOR_LEGS" },
            { "subcategory", "CSC_ARMOR_FEET" },
            { "subcategory", "CSC_ARMOR_OTHER" },
        },
    },
    {
        id = "CC_APPLIANCE",
        hidden = false,
        practice = false,
        building = false,
        wildcard = false,
        calls = {
            { "subcategory", "CSC_ALL" },
            { "subcategory", "CSC_APPLIANCE_LIGHTING" },
            { "subcategory", "CSC_APPLIANCE_UTILITY" },
        },
    },
    {
        id = "CC_CAMP",
        hidden = false,
        practice = false,
        building = false,
        wildcard = false,
        calls = {
            { "subcategory", "CSC_ALL" },
            { "subcategory", "CSC_CAMP_BASIC" },
            { "subcategory", "CSC_CAMP_EXPANSIONS" },
        },
    },
    {
        id = "CC_OTHER",
        hidden = false,
        practice = false,
        building = false,
        wildcard = false,
        calls = {
            { "subcategory", "CSC_ALL" },
            { "subcategory", "CSC_OTHER_TOOLS" },
            { "subcategory", "CSC_OTHER_MEDICAL" },
            { "subcategory", "CSC_OTHER_CONTAINERS" },
            { "subcategory", "CSC_OTHER_MATERIALS" },
            { "subcategory", "CSC_OTHER_PARTS" },
            { "subcategory", "CSC_OTHER_TRAPS" },
            { "subcategory", "CSC_OTHER_VEHICLE" },
            { "subcategory", "CSC_OTHER_OTHER" },
        },
    },
    {
        id = "CC_ANIMALS",
        hidden = false,
        practice = false,
        building = false,
        wildcard = false,
        calls = {
            { "subcategory", "CSC_ALL" },
            { "subcategory", "CSC_ANIMALS_BOVINE ARMOR" },
            { "subcategory", "CSC_ANIMALS_CANINE ARMOR" },
            { "subcategory", "CSC_ANIMALS_EQUINE ARMOR" },
            { "subcategory", "CSC_ANIMALS_EQUINE STORAGE" },
        },
    },
    {
        id = "CC_MUSIC",
        hidden = false,
        practice = false,
        building = false,
        wildcard = false,
        calls = {
            { "subcategory", "CSC_ALL" },
            { "subcategory", "CSC_MUSIC_STRING" },
            { "subcategory", "CSC_MUSIC_WIND" },
            { "subcategory", "CSC_MUSIC_PERCUSSION" },
        },
    },
    {
        id = "CC_BUILDING",
        hidden = true,
        practice = false,
        building = true,
        wildcard = false,
        calls = {
            { "subcategory", "CSC_ALL" },
            { "subcategory", "CSC_BUILDING_BASES" },
            { "subcategory", "CSC_BUILDING_EXPANSIONS" },
        },
    },
    {
        id = "CC_PRACTICE",
        hidden = false,
        practice = true,
        building = false,
        wildcard = false,
        calls = {
            { "subcategory", "CSC_ALL" },
            { "subcategory", "CSC_PRACTICE_SCIENCE" },
            { "subcategory", "CSC_PRACTICE_ELECTRONICS" },
            { "subcategory", "CSC_PRACTICE_FABRICATION" },
            { "subcategory", "CSC_PRACTICE_FOOD" },
            { "subcategory", "CSC_PRACTICE_SURVIVAL" },
            { "subcategory", "CSC_PRACTICE_TAILORING" },
            { "subcategory", "CSC_PRACTICE_ATHLETICS" },
            { "subcategory", "CSC_PRACTICE_COMPUTERS" },
            { "subcategory", "CSC_PRACTICE_DEVICES" },
            { "subcategory", "CSC_PRACTICE_HEALTH" },
            { "subcategory", "CSC_PRACTICE_MECHANICS" },
            { "subcategory", "CSC_PRACTICE_SOCIAL" },
            { "subcategory", "CSC_PRACTICE_MELEE" },
            { "subcategory", "CSC_PRACTICE_RANGED" },
        },
    },
}
