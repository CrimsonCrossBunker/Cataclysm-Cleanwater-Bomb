local content = require("ccb").content

local LIGHT_EXERCISE = 2

content.add(content.Recipe {
    id = "atlas_pawpaw_pulp",
    result = "atlas_pawpaw_pulp",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_VEGGI",
    duration_moves = 18000,
    activity_level = LIGHT_EXERCISE,
    autolearn = true,
    skill = "cooking",
    difficulty = 0,
}
    :quality("CUT", 1, 1)
    :component("atlas_pawpaw", 1)
)

content.add(content.Recipe {
    id = "atlas_saskatoon_compote",
    result = "atlas_saskatoon_compote",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_VEGGI",
    duration_moves = 120000,
    activity_level = LIGHT_EXERCISE,
    autolearn = true,
    skill = "cooking",
    difficulty = 1,
}
    :quality("COOK", 2, 1)
    :tool_charges("surface_heat", 10, true)
    :component("atlas_saskatoon", 2)
    :component("sugar", 2)
    :component("water_clean", 1)
    :result_charges(2)
)

content.add(content.Recipe {
    id = "atlas_pawpaw_bread",
    result = "atlas_pawpaw_bread",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_BREAD",
    duration_moves = 330000,
    activity_level = LIGHT_EXERCISE,
    autolearn = true,
    skill = "cooking",
    difficulty = 2,
}
    :quality("COOK", 2, 1)
    :quality("OVEN", 1, 1)
    :tool_charges("surface_heat", 35, true)
    :proficiency("prof_baking")
    :component("atlas_pawpaw_pulp", 2)
    :component("flour", 2)
    :component("sugar", 3)
    :component("butter", 2)
    :component("eggs_bird", 1, true)
    :component("chem_baking_soda", 1)
    :result_charges(4)
)

content.add(content.Recipe {
    id = "atlas_persimmon_pudding",
    result = "atlas_persimmon_pudding",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_SNACK",
    duration_moves = 360000,
    activity_level = LIGHT_EXERCISE,
    autolearn = true,
    skill = "cooking",
    difficulty = 2,
}
    :quality("COOK", 2, 1)
    :quality("OVEN", 1, 1)
    :tool_charges("surface_heat", 40, true)
    :component("atlas_persimmon", 6)
    :component("flour", 2)
    :component("milk", 1)
    :component("eggs_bird", 2, true)
    :component("sugar", 3)
    :component("butter", 2)
    :result_charges(4)
)

content.add(content.Recipe {
    id = "atlas_pinyon_roasted",
    result = "atlas_pinyon_roasted",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_VEGGI",
    duration_moves = 60000,
    activity_level = LIGHT_EXERCISE,
    autolearn = true,
    skill = "cooking",
    difficulty = 1,
}
    :quality("COOK", 1, 1)
    :tool_charges("surface_heat", 5, true)
    :component("pine_nuts", 1)
)

content.add(content.Recipe {
    id = "atlas_berry_fruit_leather",
    result = "atlas_berry_fruit_leather",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_VEGGI",
    duration_moves = 108000,
    activity_level = LIGHT_EXERCISE,
    autolearn = true,
    skill = "cooking",
    difficulty = 1,
}
    :quality("CUT", 2, 1)
    :quality("COOK", 2, 1)
    :tool_charges("surface_heat", 8, true)
    :component_any({
            { id = "atlas_saskatoon", count = 1 },
            { id = "atlas_cloudberry", count = 1 },
            { id = "atlas_lingonberry", count = 1 },
        })
    :component("sugar", 1)
)
