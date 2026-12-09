local content = require("ccb").content

local NO_EXERCISE = 1
local LIGHT_EXERCISE = 2
local MODERATE_EXERCISE = 4
local BRISK_EXERCISE = 6

content.add(content.Recipe {
    id = "regional_nanaimo_bar",
    result = "regional_nanaimo_bar",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_SNACK",
    duration_moves = 180000,
    activity_level = LIGHT_EXERCISE,
    autolearn = true,
    skill = "cooking",
    difficulty = 3,
}
    :quality("COOK", 2, 1)
    :tool_charges("surface_heat", 30, true)
    :component("grahmcrackers", 3)
    :component("coconut", 1)
    :component("milk", 1)
    :component("cocoa_powder", 1)
    :component("butter", 6)
    :component("sugar", 4)
    :component("egg_chicken", 1)
    :component("chocolate", 2)
    :proficiency("prof_food_prep")
    :proficiency("prof_baking")
    :result_charges(4)
)

content.add(content.Recipe {
    id = "regional_tourtiere",
    result = "regional_tourtiere",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_MEAT",
    duration_moves = 480000,
    activity_level = LIGHT_EXERCISE,
    autolearn = true,
    skill = "cooking",
    difficulty = 3,
}
    :quality("COOK", 2, 1)
    :quality("OVEN", 1, 1)
    :tool_charges("surface_heat", 45, true)
    :component("flour_any", 5, true)
    :component("butter", 6)
    :component("meat_red_raw", 2, true)
    :component("potato", 1)
    :component("onion", 1)
    :component("pepper", 1)
    :component("water_clean", 1)
    :proficiency("prof_food_prep")
    :proficiency("prof_baking")
    :result_charges(4)
)

content.add(content.Recipe {
    id = "regional_blueberry_grunt",
    result = "regional_blueberry_grunt",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_SNACK",
    duration_moves = 210000,
    activity_level = LIGHT_EXERCISE,
    autolearn = true,
    skill = "cooking",
    difficulty = 2,
}
    :quality("COOK", 2, 1)
    :tool_charges("surface_heat", 35, true)
    :component("blueberries", 12)
    :component("flour_any", 4, true)
    :component("butter", 3)
    :component("milk", 1)
    :component("sugar", 4)
    :component("lemon", 1)
    :proficiency("prof_food_prep")
    :result_charges(4)
)

content.add(content.Recipe {
    id = "regional_cochinita_pibil",
    result = "regional_cochinita_pibil",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_MEAT",
    duration_moves = 1080000,
    activity_level = LIGHT_EXERCISE,
    autolearn = true,
    skill = "cooking",
    difficulty = 3,
}
    :quality("COOK", 2, 1)
    :quality("OVEN", 1, 1)
    :tool_charges("surface_heat", 45, true)
    :component("porkbelly", 3)
    :component("orange", 2)
    :component("lemon", 1)
    :component("chili_pepper", 1)
    :component("garlic", 2)
    :component("onion", 1)
    :proficiency("prof_food_prep")
    :proficiency("prof_baking")
    :result_charges(4)
)

content.add(content.Recipe {
    id = "regional_birria",
    result = "regional_birria",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_MEAT",
    duration_moves = 900000,
    activity_level = LIGHT_EXERCISE,
    autolearn = true,
    skill = "cooking",
    difficulty = 3,
}
    :quality("COOK", 2, 1)
    :tool_charges("surface_heat", 45, true)
    :component("meat_red_raw", 3, true)
    :component("chili_pepper", 2)
    :component("tomato", 2)
    :component("onion", 1)
    :component("garlic", 2)
    :component("vinegar", 1)
    :component("water_clean", 3)
    :proficiency("prof_food_prep")
    :result_charges(4)
)

content.add(content.Recipe {
    id = "regional_sonoran_machaca",
    result = "regional_sonoran_machaca",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_MEAT",
    duration_moves = 540000,
    activity_level = LIGHT_EXERCISE,
    autolearn = true,
    skill = "cooking",
    difficulty = 3,
}
    :tool_charges("surface_heat", 45, true)
    :component("meat_red_raw", 1, true)
    :component("salt_preservation", 1, true)
    :proficiency("prof_food_prep")
    :proficiency("prof_preservation")
    :result_charges(1)
)

content.add(content.Recipe {
    id = "regional_chicken_mole_poblano",
    result = "regional_chicken_mole_poblano",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_MEAT",
    duration_moves = 570000,
    activity_level = LIGHT_EXERCISE,
    autolearn = true,
    skill = "cooking",
    difficulty = 4,
}
    :quality("COOK", 2, 1)
    :tool_charges("surface_heat", 45, true)
    :component("poultry_raw_any", 3, true)
    :component("chili_pepper", 3)
    :component("tomato", 1)
    :component("onion", 1)
    :component("chocolate", 1)
    :component("tortilla_corn", 2)
    :component("cooking_oil", 1)
    :component("water_clean", 2)
    :proficiency("prof_food_prep")
    :result_charges(4)
)

content.add(content.Recipe {
    id = "regional_green_chile_stew",
    result = "regional_green_chile_stew",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_MEAT",
    duration_moves = 510000,
    activity_level = LIGHT_EXERCISE,
    autolearn = true,
    skill = "cooking",
    difficulty = 3,
}
    :quality("COOK", 2, 1)
    :tool_charges("surface_heat", 45, true)
    :component("porkbelly", 2)
    :component("chili_pepper", 3)
    :component("potato", 2)
    :component("onion", 1)
    :component("garlic", 1)
    :component("water_clean", 3)
    :proficiency("prof_food_prep")
    :result_charges(4)
)

content.add(content.Recipe {
    id = "regional_upper_peninsula_pasty",
    result = "regional_upper_peninsula_pasty",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_MEAT",
    duration_moves = 420000,
    activity_level = LIGHT_EXERCISE,
    autolearn = true,
    skill = "cooking",
    difficulty = 3,
}
    :quality("COOK", 2, 1)
    :quality("OVEN", 1, 1)
    :tool_charges("surface_heat", 45, true)
    :component("flour_any", 6, true)
    :component("butter", 5)
    :component("meat_red_raw", 2, true)
    :component("potato", 2)
    :component("onion", 1)
    :component("carrot", 1)
    :component("water_clean", 1)
    :proficiency("prof_food_prep")
    :proficiency("prof_baking")
    :result_charges(4)
)

content.add(content.Recipe {
    id = "regional_louisiana_gumbo",
    result = "regional_louisiana_gumbo",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_MEAT",
    duration_moves = 630000,
    activity_level = LIGHT_EXERCISE,
    autolearn = true,
    skill = "cooking",
    difficulty = 4,
}
    :quality("COOK", 2, 1)
    :tool_charges("surface_heat", 45, true)
    :component("fish", 2)
    :component("sausage", 2)
    :component("flour_any", 2, true)
    :component("cooking_oil", 2)
    :component("onion", 1)
    :component("celery", 1)
    :component("bell_pepper", 1)
    :component("dry_rice", 3)
    :component("water_clean", 3)
    :proficiency("prof_food_prep")
    :result_charges(4)
)
