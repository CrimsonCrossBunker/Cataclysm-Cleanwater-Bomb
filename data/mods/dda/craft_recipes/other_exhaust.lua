local content = require("ccb").content

local LIGHT_EXERCISE = 2
local MODERATE_EXERCISE = 4

content.add(content.Recipe {
    id = "exhaust_pipe",
    result = "exhaust_pipe",
    category = "CC_OTHER",
    subcategory = "CSC_OTHER_PARTS",
    duration_moves = 90000,
    activity_level = MODERATE_EXERCISE,
    autolearn = true,
    skill = "mechanics",
    difficulty = 2,
}
    :component("pipe", 1)
    :component("pipe_fittings", 1)
    :quality("SAW_M", 1, 1)
    :requirement("welding_standard", 10)
)

content.add(content.Recipe {
    id = "exhaust_pipe_short",
    result = "exhaust_pipe_short",
    category = "CC_OTHER",
    subcategory = "CSC_OTHER_PARTS",
    duration_moves = 30000,
    activity_level = LIGHT_EXERCISE,
    autolearn = true,
    skill = "mechanics",
    difficulty = 1,
}
    :component("exhaust_pipe", 1)
    :quality("SAW_M", 1, 1)
)

content.add(content.Recipe {
    id = "muffler_motorcycle",
    result = "muffler_motorcycle",
    category = "CC_OTHER",
    subcategory = "CSC_OTHER_PARTS",
    duration_moves = 180000,
    activity_level = MODERATE_EXERCISE,
    autolearn = true,
    skill = "mechanics",
    difficulty = 2,
}
    :component("pipe", 1)
    :component("sheet_metal_small", 2)
    :component("pipe_fittings", 1)
    :quality("SAW_M", 1, 1)
    :quality("HAMMER", 2, 1)
    :requirement("welding_standard", 20)
)
