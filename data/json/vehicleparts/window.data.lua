local ccb = require("ccb")

ccb.content.define_vehicle_part {
    id = "door_window",
    name = ccb.content.text("door window"),
    description = ccb.content.text("A sheet of glass fitted into a vehicle door."),
    item = "glass_sheet",
    location = "on_door",
    categories = { "hull" },
    durability = 50,
    damage_modifier = 70,
    damage_reduction = { all = 2 },
    flags = { "WINDOW", "WINDOW_MOUNT", "FRAGILE_COMPONENTS" },
    requirements = {
        install = {
            skills = { { "mechanics", 1 } },
            duration = "15 m",
            using_requirements = { { "adhesive", 2 } },
        },
        removal = {
            skills = { { "mechanics", 1 } },
            duration = "10 m",
            using_requirements = { { "vehicle_nail_removal", 1 } },
        },
    },
    breaks_into = { { count = { 15, 30 }, item = "glass_shard" } },
    variants = { { symbols = "+", broken_symbols = "+" } },
    hardness = 8,
    sub_size = { 5, 1 },
}

ccb.content.define_vehicle_part {
    id = "strong_door_window",
    name = ccb.content.text("strong door window"),
    description = ccb.content.text("A sheet of tempered glass fitted into a vehicle door."),
    item = "tempered_glass_sheet",
    location = "on_door",
    categories = { "hull" },
    durability = 50,
    damage_modifier = 70,
    damage_reduction = { all = 20 },
    flags = { "WINDOW", "WINDOW_MOUNT", "FRAGILE_COMPONENTS" },
    requirements = {
        install = {
            skills = { { "mechanics", 1 } },
            duration = "15 m",
            using_requirements = { { "adhesive", 2 } },
        },
        removal = {
            skills = { { "mechanics", 1 } },
            duration = "10 m",
            using_requirements = { { "vehicle_nail_removal", 1 } },
        },
    },
    breaks_into = { { count = { 15, 30 }, item = "glass_shard" } },
    variants = { { symbols = "+", broken_symbols = "+" } },
    hardness = 18,
    sub_size = { 5, 1 },
}

ccb.content.define_vehicle_part {
    id = "atlas_roll_down_window",
    copy_from = "door_window",
    name = ccb.content.text("roll-down door window"),
    hardness = 10,
    sub_size = { 5, 1 },
    extend = { flags = { "OPENABLE", "CABIN_WINDOW" } },
}

ccb.content.define_vehicle_part {
    id = "reinforced_door_window",
    copy_from = "door_window",
    name = ccb.content.text("reinforced door window"),
    description = ccb.content.text("A thick sheet of wire-reinforced glass fitted into a vehicle door, much harder to shatter than standard glass."),
    item = "reinforced_glass_sheet",
    durability = 250,
    damage_modifier = 80,
    damage_reduction = { all = 16 },
    delete = { flags = { "FRAGILE_COMPONENTS" } },
    requirements = {
        install = {
            skills = { { "mechanics", 4 } },
            duration = "30 m",
            using_requirements = { { "vehicle_wrench_2", 1 } },
        },
        removal = {
            skills = { { "mechanics", 2 } },
            duration = "15 m",
            using_requirements = { { "vehicle_wrench_2", 1 } },
        },
        repair = {
            skills = { { "mechanics", 2 } },
            duration = "15 m",
            using_requirements = { { "glue_strong", 8 } },
        },
    },
    breaks_into = { { count = { 15, 30 }, item = "glass_shard" }, { count = { 2, 4 }, item = "mc_wire" } },
    hardness = 18,
    sub_size = { 5, 1 },
}

ccb.content.define_vehicle_part {
    id = "atlas_roll_down_reinforced_window",
    copy_from = "reinforced_door_window",
    name = ccb.content.text("reinforced roll-down door window"),
    extend = { flags = { "OPENABLE", "CABIN_WINDOW" } },
}

ccb.content.define_vehicle_part {
    id = "window_bars",
    name = ccb.content.text("window rebar bars"),
    description = ccb.content.text("Interlocked rebar welded across a vehicle window.  You can still see through it, and it shields the glass while preventing monsters from climbing or reaching in."),
    item = "rebar_plate",
    location = "on_window_guard",
    categories = { "warfare" },
    color = "dark_gray",
    durability = 220,
    damage_reduction = { all = 12, bash = 20, cut = 35, stab = 35 },
    flags = { "ARMOR", "NEEDS_WINDOW" },
    breaks_into = { { item = "rebar", count = { 1, 2 } }, { item = "scrap", count = { 4, 8 } } },
    requirements = {
        install = {
            skills = { { "mechanics", 2 } },
            duration = "30 m",
            using_requirements = { { "welding_standard", 160 } },
        },
        removal = {
            skills = { { "mechanics", 2 } },
            duration = "10 m",
            using_requirements = { { "vehicle_weld_removal", 1 } },
        },
        repair = {
            skills = { { "mechanics", 3 } },
            duration = "7 m",
            using_requirements = { { "repair_welding_rebar", 1 } },
        },
    },
    variants = { { symbols = "#", broken_symbols = "*" } },
    hardness = 34,
    sub_size = { 5, 1 },
}

ccb.content.define_vehicle_part {
    id = "window_armor_plate",
    name = ccb.content.text("window armor plate"),
    description = ccb.content.text("A welded steel plate bolted over a vehicle window.  Blocks vision completely, heavily armoring the window against impacts and preventing anything from getting through."),
    item = "steel_plate",
    location = "on_window_guard",
    categories = { "warfare" },
    color = "light_cyan",
    durability = 480,
    damage_reduction = { all = 40 },
    flags = { "ARMOR", "OPAQUE", "NEEDS_WINDOW" },
    breaks_into = "ig_vp_steel_plate",
    requirements = {
        install = {
            skills = { { "mechanics", 2 } },
            duration = "40 m",
            using_requirements = { { "welding_standard", 200 }, { "vehicle_bolt_install", 2 } },
        },
        removal = {
            skills = { { "mechanics", 2 } },
            duration = "20 m",
            using_requirements = { { "vehicle_weld_removal", 1 }, { "vehicle_wrench_2", 1 } },
        },
        repair = {
            skills = { { "mechanics", 3 } },
            duration = "10 m",
            using_requirements = { { "repair_welding_lc_steel", 5 } },
        },
    },
    variants = { { symbols = "]", broken_symbols = "*" } },
    hardness = 46,
    sub_size = { 5, 1 },
}
