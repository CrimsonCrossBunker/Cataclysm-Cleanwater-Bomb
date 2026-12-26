local ccb = require("ccb")

do
    local g = ccb.content.ItemGroup { id = "prof_pattern_tattoo_mountain_prof_items_both", kind = "collection" }
    g:item("grass_cloak")
    g:item("shirt_straw")
    g:item("skirt_grass")
    g:item("footrags_leather")
    g:entry { item = "water_clean", charges = 6, container = "waterskin" }
    g:entry { item = "primitive_knife", container = "sheath_birchbark" }
    ccb.content.add(g)
end
do
    local g = ccb.content.ItemGroup { id = "prof_pattern_tattoo_mountain_prof_items_male", kind = "collection" }
    g:item("loincloth_leather")
    ccb.content.add(g)
end
do
    local g = ccb.content.ItemGroup { id = "prof_pattern_tattoo_mountain_prof_items_female", kind = "collection" }
    g:item("chestwrap_leather")
    g:item("loincloth_leather")
    ccb.content.add(g)
end
ccb.content.add(ccb.content.Profession {
    id = "pattern_tattoo_mountain_prof",
    name_male = ccb.content.text("Aspirant of the Mountain", "profession_male"),
    name_female = ccb.content.text("Aspirant of the Mountain", "profession_female"),
    description_male = ccb.content.text("You are one of the warrior companions to the Wise, and have received the sacred tattoos that bond your soul with the spirits of the land.  In your case, the spirits of the Mountain, granting you resilience and skill in unarmed combat.  Hopefully these talents will help you now.", "prof_desc_male"),
    description_female = ccb.content.text("You are one of the warrior companions to the Wise, and have received the sacred tattoos that bond your soul with the spirits of the land.  In your case, the spirits of the Mountain, granting you resilience and skill in unarmed combat.  Hopefully these talents will help you now.", "prof_desc_female"),
    points = 7,
    proficiencies = { "prof_unarmed_familiar", "prof_unarmed_pro", "prof_gross_anatomy" },
    skills = {
        { level = 2, id = "deduction" },
        { level = 5, id = "unarmed" },
        { level = 4, id = "dodge" },
        { level = 4, id = "melee" },
    },
    cbms = {
        "mountain_tattoo_one",
        "mountain_tattoo_two",
        "mountain_tattoo_three",
        "mountain_tattoo_four",
    },
    traits = { "TATTOOS_BASIC_TRAIT", "PAINRESIST" },
    spells = {
        { id = "pattern_tattoo_mountain_meditation", level = 1 },
    },
    on_start = "prof_profession_pattern_tattoo_mountain",
    items_both = "prof_pattern_tattoo_mountain_prof_items_both",
    items_male = "prof_pattern_tattoo_mountain_prof_items_male",
    items_female = "prof_pattern_tattoo_mountain_prof_items_female",
})
