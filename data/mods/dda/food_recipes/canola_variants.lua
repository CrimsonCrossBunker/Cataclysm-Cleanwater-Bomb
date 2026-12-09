local content = require("ccb").content

local NO_EXERCISE = 1
local LIGHT_EXERCISE = 2
local MODERATE_EXERCISE = 4
local BRISK_EXERCISE = 6

content.add(content.Recipe {
    id = "dry_canola_stalks_hardy",
    result = "dry_canola_stalks_hardy",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_DRY",
    duration_moves = 108000,
    activity_level = NO_EXERCISE,
    autolearn = true,
    skill = "cooking",
    difficulty = 2,
}
    :tool_charges("dehydrating_heat", 12, true)
    :component("canola_stalks_hardy", 1)
    :batch_discount(67, 2)
    :result_charges(1)
)

content.add(content.Recipe {
    id = "dry_canola_stalks_hardy_frozen_ingredients",
    result = "dry_canola_stalks_hardy",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_DRY",
    duration_moves = 120000,
    activity_level = NO_EXERCISE,
    autolearn = true,
    skill = "cooking",
    difficulty = 2,
}
    :tool_charges("dehydrating_heat", 12, true)
    :tool_charges("surface_heat", 2, true)
    :component("canola_stalks_hardy", 1)
    :batch_discount(67, 2)
    :result_charges(1)
)

content.add(content.Recipe {
    id = "threshed_canola_hardy",
    result = "threshed_canola_hardy",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_VEGGI",
    duration_moves = 90000,
    activity_level = BRISK_EXERCISE,
    autolearn = true,
    skill = "survival",
}
    :tool_any({
            { id = "stick", count = 1 },
            { id = "2x4", count = 1 },
            { id = "club_wooden", count = 1 },
            { id = "cudgel", count = 1 },
        })
    :component("dry_canola_stalks_hardy", 1)
    :batch_discount(90, 1)
    :byproduct("straw_pile", 1)
)

content.add(content.Recipe {
    id = "threshed_canola_hardy_bulk",
    result = "threshed_canola_hardy",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_VEGGI",
    duration_moves = 171300,
    activity_level = BRISK_EXERCISE,
    autolearn = true,
    skill = "survival",
    result_multiplier = 10,
    name = content.text("bulk %s"),
}
    :tool_any({
            { id = "stick", count = 1 },
            { id = "2x4", count = 1 },
            { id = "club_wooden", count = 1 },
            { id = "cudgel", count = 1 },
        })
    :component("dry_canola_stalks_hardy", 10)
    :batch_setup(81300, 10)
    :byproduct("straw_pile", 10)
)

content.add(content.Recipe {
    id = "threshed_canola_hardy_flail",
    result = "threshed_canola_hardy",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_VEGGI",
    duration_moves = 60000,
    activity_level = BRISK_EXERCISE,
    autolearn = true,
    skill = "survival",
    name = content.text("%s with flail"),
}
    :tool("2h_flail_wood", 1)
    :component("dry_canola_stalks_hardy", 1)
    :batch_discount(90, 1)
    :byproduct("straw_pile", 1)
)

content.add(content.Recipe {
    id = "threshed_canola_hardy_flail_bulk",
    result = "threshed_canola_hardy",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_VEGGI",
    duration_moves = 114200,
    activity_level = BRISK_EXERCISE,
    autolearn = true,
    skill = "survival",
    result_multiplier = 10,
    name = content.text("bulk %s with flail"),
}
    :tool("2h_flail_wood", 1)
    :component("dry_canola_stalks_hardy", 10)
    :batch_setup(54200, 10)
    :byproduct("straw_pile", 10)
)

content.add(content.Recipe {
    id = "seed_canola_hardy",
    result = "seed_canola_hardy",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_VEGGI",
    duration_moves = 120000,
    activity_level = LIGHT_EXERCISE,
    autolearn = true,
    skill = "survival",
}
    :component("threshed_canola_hardy", 1)
    :batch_discount(20, 1)
    :byproduct("chaff", 1)
)

content.add(content.Recipe {
    id = "seed_canola_hardy_win1",
    result = "seed_canola_hardy",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_VEGGI",
    duration_moves = 30000,
    activity_level = LIGHT_EXERCISE,
    autolearn = true,
    skill = "survival",
    name = content.text("%s with winnowing"),
}
    :component("threshed_canola_hardy", 1)
    :batch_discount(25, 1)
    :byproduct("chaff", 1)
)

content.add(content.Recipe {
    id = "seed_canola_hardy_bulk_win1",
    result = "seed_canola_hardy",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_VEGGI",
    duration_moves = 232700,
    activity_level = LIGHT_EXERCISE,
    autolearn = true,
    skill = "survival",
    result_multiplier = 10,
    name = content.text("bulk %s with winnowing"),
}
    :component("threshed_canola_hardy", 10)
    :batch_setup(30200, 10)
    :byproduct("chaff", 10)
)

content.add(content.Recipe {
    id = "seed_canola_hardy_win2",
    result = "seed_canola_hardy",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_VEGGI",
    duration_moves = 30000,
    activity_level = LIGHT_EXERCISE,
    autolearn = true,
    skill = "survival",
    name = content.text("%s with fan"),
}
    :component("threshed_canola_hardy", 1)
    :batch_discount(80, 1)
    :byproduct("chaff", 1)
)

content.add(content.Recipe {
    id = "seed_canola_hardy_bulk_win2",
    result = "seed_canola_hardy",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_VEGGI",
    duration_moves = 84200,
    activity_level = LIGHT_EXERCISE,
    autolearn = true,
    skill = "survival",
    result_multiplier = 10,
    name = content.text("bulk %s with fan"),
}
    :component("threshed_canola_hardy", 10)
    :batch_setup(30200, 10)
    :byproduct("chaff", 10)
)

content.add(content.Recipe {
    id = "dry_canola_stalks_winter",
    result = "dry_canola_stalks_winter",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_DRY",
    duration_moves = 108000,
    activity_level = NO_EXERCISE,
    autolearn = true,
    skill = "cooking",
    difficulty = 2,
}
    :tool_charges("dehydrating_heat", 12, true)
    :component("canola_stalks_winter", 1)
    :batch_discount(67, 2)
    :result_charges(1)
)

content.add(content.Recipe {
    id = "dry_canola_stalks_winter_frozen_ingredients",
    result = "dry_canola_stalks_winter",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_DRY",
    duration_moves = 120000,
    activity_level = NO_EXERCISE,
    autolearn = true,
    skill = "cooking",
    difficulty = 2,
}
    :tool_charges("dehydrating_heat", 12, true)
    :tool_charges("surface_heat", 2, true)
    :component("canola_stalks_winter", 1)
    :batch_discount(67, 2)
    :result_charges(1)
)

content.add(content.Recipe {
    id = "threshed_canola_winter",
    result = "threshed_canola_winter",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_VEGGI",
    duration_moves = 90000,
    activity_level = BRISK_EXERCISE,
    autolearn = true,
    skill = "survival",
}
    :tool_any({
            { id = "stick", count = 1 },
            { id = "2x4", count = 1 },
            { id = "club_wooden", count = 1 },
            { id = "cudgel", count = 1 },
        })
    :component("dry_canola_stalks_winter", 1)
    :batch_discount(90, 1)
    :byproduct("straw_pile", 1)
)

content.add(content.Recipe {
    id = "threshed_canola_winter_bulk",
    result = "threshed_canola_winter",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_VEGGI",
    duration_moves = 171300,
    activity_level = BRISK_EXERCISE,
    autolearn = true,
    skill = "survival",
    result_multiplier = 10,
    name = content.text("bulk %s"),
}
    :tool_any({
            { id = "stick", count = 1 },
            { id = "2x4", count = 1 },
            { id = "club_wooden", count = 1 },
            { id = "cudgel", count = 1 },
        })
    :component("dry_canola_stalks_winter", 10)
    :batch_setup(81300, 10)
    :byproduct("straw_pile", 10)
)

content.add(content.Recipe {
    id = "threshed_canola_winter_flail",
    result = "threshed_canola_winter",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_VEGGI",
    duration_moves = 60000,
    activity_level = BRISK_EXERCISE,
    autolearn = true,
    skill = "survival",
    name = content.text("%s with flail"),
}
    :tool("2h_flail_wood", 1)
    :component("dry_canola_stalks_winter", 1)
    :batch_discount(90, 1)
    :byproduct("straw_pile", 1)
)

content.add(content.Recipe {
    id = "threshed_canola_winter_flail_bulk",
    result = "threshed_canola_winter",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_VEGGI",
    duration_moves = 114200,
    activity_level = BRISK_EXERCISE,
    autolearn = true,
    skill = "survival",
    result_multiplier = 10,
    name = content.text("bulk %s with flail"),
}
    :tool("2h_flail_wood", 1)
    :component("dry_canola_stalks_winter", 10)
    :batch_setup(54200, 10)
    :byproduct("straw_pile", 10)
)

content.add(content.Recipe {
    id = "seed_canola_winter",
    result = "seed_canola_winter",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_VEGGI",
    duration_moves = 120000,
    activity_level = LIGHT_EXERCISE,
    autolearn = true,
    skill = "survival",
}
    :component("threshed_canola_winter", 1)
    :batch_discount(20, 1)
    :byproduct("chaff", 1)
)

content.add(content.Recipe {
    id = "seed_canola_winter_win1",
    result = "seed_canola_winter",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_VEGGI",
    duration_moves = 30000,
    activity_level = LIGHT_EXERCISE,
    autolearn = true,
    skill = "survival",
    name = content.text("%s with winnowing"),
}
    :component("threshed_canola_winter", 1)
    :batch_discount(25, 1)
    :byproduct("chaff", 1)
)

content.add(content.Recipe {
    id = "seed_canola_winter_bulk_win1",
    result = "seed_canola_winter",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_VEGGI",
    duration_moves = 232700,
    activity_level = LIGHT_EXERCISE,
    autolearn = true,
    skill = "survival",
    result_multiplier = 10,
    name = content.text("bulk %s with winnowing"),
}
    :component("threshed_canola_winter", 10)
    :batch_setup(30200, 10)
    :byproduct("chaff", 10)
)

content.add(content.Recipe {
    id = "seed_canola_winter_win2",
    result = "seed_canola_winter",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_VEGGI",
    duration_moves = 30000,
    activity_level = LIGHT_EXERCISE,
    autolearn = true,
    skill = "survival",
    name = content.text("%s with fan"),
}
    :component("threshed_canola_winter", 1)
    :batch_discount(80, 1)
    :byproduct("chaff", 1)
)

content.add(content.Recipe {
    id = "seed_canola_winter_bulk_win2",
    result = "seed_canola_winter",
    category = "CC_FOOD",
    subcategory = "CSC_FOOD_VEGGI",
    duration_moves = 84200,
    activity_level = LIGHT_EXERCISE,
    autolearn = true,
    skill = "survival",
    result_multiplier = 10,
    name = content.text("bulk %s with fan"),
}
    :component("threshed_canola_winter", 10)
    :batch_setup(30200, 10)
    :byproduct("chaff", 10)
)
