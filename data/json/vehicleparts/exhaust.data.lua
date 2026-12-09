local ccb = require("ccb")

ccb.content.define_vehicle_part {
    id = "exhaust_pipe",
    name = ccb.content.text("exhaust pipe"),
    description = ccb.content.text("A flexible exhaust section joining adjacent chassis mounts.  Install a continuous run from each combustion engine to a muffler and tailpipe.  A broken or missing section leaks exhaust under the vehicle and bypasses the disconnected silencer."),
    item = "exhaust_pipe",
    looks_like = "muffler",
    location = "exhaust_pipe",
    categories = { "other" },
    color = "light_gray",
    broken_color = "dark_gray",
    durability = 80,
    hardness = 18,
    sub_size = { 6, 1 },
    flags = { "EXHAUST_PIPE", "SELECTABLE_ORIENTATION" },
    breaks_into = {
        { item = "scrap", count = { 1, 3 } },
    },
    variants = {
        { symbols = "|", broken_symbols = "#" },
    },
    requirements = {
        install = {
            skills = { { "mechanics", 1 } },
            duration = "10 m",
            using_requirements = { { "vehicle_wrench_2", 1 } },
        },
        removal = {
            skills = { { "mechanics", 1 } },
            duration = "5 m",
            using_requirements = { { "vehicle_wrench_2", 1 } },
        },
        repair = {
            skills = { { "mechanics", 2 } },
            duration = "10 m",
            using_requirements = { { "repair_welding_standard", 1 } },
        },
    },
}

ccb.content.define_vehicle_part {
    id = "exhaust_pipe_short",
    copy_from = "exhaust_pipe",
    name = ccb.content.text("short exhaust pipe"),
    item = "exhaust_pipe_short",
    sub_size = { 4, 1 },
}

ccb.content.define_vehicle_part {
    id = "muffler_motorcycle",
    copy_from = "muffler",
    name = ccb.content.text("motorcycle muffler"),
    description = ccb.content.text("A compact silencer and tailpipe assembly.  It only suppresses engine noise when working pipes connect it to the engine."),
    item = "muffler_motorcycle",
    looks_like = "muffler",
    sub_size = { 4, 1 },
}
