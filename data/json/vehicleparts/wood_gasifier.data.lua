local ccb = require("ccb")

ccb.content.define_vehicle_part {
    id = "wood_gasifier",
    name = ccb.content.text("wood gasifier"),
    description = ccb.content.text("A downdraft wood gasifier reactor with cyclone, cooler, and filter drum.  Load dry wood (70% conversion efficiency, ~14 min warm-up) or charcoal (78% efficiency, ~8 min warm-up), light it from the vehicle menu, and connect it to a gasoline engine using wood gas pipes.  Producer gas cuts engine peak power to roughly 60%."),
    item = "wood_gasifier",
    looks_like = "metal_tank",
    location = "fuel_source",
    categories = { "movement", "utility" },
    color = "brown",
    broken_color = "dark_gray",
    durability = 220,
    hardness = 34,
    size = "100 L",
    sub_size = { 5, 7 },
    flags = { "WOOD_GASIFIER", "CARGO", "COVERED", "NO_POWER_CONNECTION" },
    breaks_into = {
        { item = "lc_steel_lump", count = { 6, 12 } },
        { item = "lc_steel_chunk", count = { 8, 16 } },
        { item = "pipe", count = { 2, 4 } },
        { item = "scrap", count = { 10, 20 } },
    },
    variants = {
        { symbols = "&", broken_symbols = "#" },
    },
    damage_reduction = { all = 28, stab = 16 },
    requirements = {
        install = {
            skills = { { "mechanics", 3 } },
            duration = "45 m",
            using_requirements = {
                { "vehicle_wrench_2", 1 },
                { "welding_standard", 80 },
                { "drilling_standard", 40 },
            },
        },
        removal = {
            skills = { { "mechanics", 2 } },
            duration = "30 m",
            using_requirements = {
                { "vehicle_wrench_2", 1 },
                { "vehicle_weld_removal", 1 },
            },
        },
        repair = {
            skills = { { "mechanics", 2 } },
            duration = "15 m",
            using_requirements = {
                { "repair_welding_standard", 6 },
                { "vehicle_wrench_1", 1 },
            },
        },
    },
}

ccb.content.define_vehicle_part {
    id = "wood_gas_pipe",
    name = ccb.content.text("wood gas pipe"),
    description = ccb.content.text("A steel gas line joining neighboring chassis mounts.  Install a continuous run from a wood gasifier to each gasoline engine that should run on wood gas."),
    item = "wood_gas_pipe",
    looks_like = "pipe",
    location = "gasifier_pipe",
    categories = { "movement", "other" },
    color = "light_cyan",
    broken_color = "dark_gray",
    durability = 90,
    hardness = 20,
    sub_size = { 6, 1 },
    flags = { "WOOD_GAS_PIPE", "SELECTABLE_ORIENTATION" },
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
    id = "wood_gas_pipe_short",
    copy_from = "wood_gas_pipe",
    name = ccb.content.text("short wood gas pipe"),
    item = "wood_gas_pipe_short",
    sub_size = { 4, 1 },
}
