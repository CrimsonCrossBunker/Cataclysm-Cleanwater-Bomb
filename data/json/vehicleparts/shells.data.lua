local ccb = require("ccb")

ccb.content.define_vehicle_part {
    id = "frame_narrow",
    copy_from = "frame_abstract",
    item = "veh_sill_frame",
    looks_like = "frame",
    durability = 260,
    hardness = 28,
    sub_size = { 6, 1 },
    damage_reduction = { all = 16 },
    name = ccb.content.text("narrow sill frame"),
    description = ccb.content.text("A slim steel sill or tunnel cross-member that mounts narrow doors, center shifter consoles, and perimeter hardware."),
}

ccb.content.define_vehicle_part {
    id = "door_subtile",
    copy_from = "door",
    item = "veh_door_panel_narrow",
    looks_like = "door",
    size = "4 L",
    durability = 220,
    hardness = 22,
    sub_size = { 6, 1 },
    delete = { flags = { "BOARDABLE" } },
    name = ccb.content.text("narrow side door"),
    description = ccb.content.text("A slim automotive side door contoured to fit an outer sill frame.  Has a window so you can see out of it, even when closed."),
}

ccb.content.define_vehicle_part {
    id = "door_subtile_opaque",
    copy_from = "door_opaque",
    item = "veh_door_panel_narrow",
    looks_like = "door_opaque",
    size = "4 L",
    durability = 240,
    hardness = 26,
    sub_size = { 6, 1 },
    delete = { flags = { "BOARDABLE" } },
    name = ccb.content.text("opaque narrow side door"),
    description = ccb.content.text("A slim solid-steel automotive side door.  Solid construction means you can't see through it when closed."),
}

ccb.content.define_vehicle_part {
    id = "door_subtile_heavy",
    copy_from = "hddoor",
    item = "veh_door_panel_narrow",
    looks_like = "hddoor",
    size = "4 L",
    durability = 520,
    hardness = 48,
    sub_size = { 6, 1 },
    delete = { flags = { "BOARDABLE" } },
    name = ccb.content.text("heavy-duty narrow door"),
    description = ccb.content.text("A reinforced slim side door with armored glass.  You can still see out of it even when closed."),
}

ccb.content.define_vehicle_part {
    id = "shifter_console",
    item = "veh_center_console",
    location = "center",
    color = "dark_gray",
    broken_color = "dark_gray",
    looks_like = "aisle",
    size = "3 L",
    durability = 180,
    hardness = 12,
    sub_size = { 5, 1 },
    categories = { "operations", "passengers" },
    flags = { "CARGO", "CARGO_PASSABLE", "BOARD_INTERNAL" },
    breaks_into = "ig_vp_device",
    damage_reduction = { all = 8 },
    name = ccb.content.text("center shifter console"),
    description = ccb.content.text("A slim center tunnel console housing a gear selector, handbrake lever, and cupholders between the front seats."),
    variants = {
        { symbols = "│\\─/│\\─/", broken_symbols = ":" },
    },
    requirements = {
        install = {
            skills = {
                { "mechanics", 1 },
            },
            duration = "20 m",
            using_requirements = {
                { "vehicle_wrench_2", 1 },
            },
        },
        removal = {
            skills = {
                { "mechanics", 1 },
            },
            duration = "10 m",
            using_requirements = {
                { "vehicle_wrench_2", 1 },
            },
        },
        repair = {
            skills = {
                { "mechanics", 2 },
            },
            duration = "5 m",
            using_requirements = {
                { "glue_strong", 4 },
                { "vehicle_screw", 1 },
            },
        },
    },
}

ccb.content.define_vehicle_part {
    abstract = "shell_abstract",
    location = "shell",
    color = "light_cyan",
    broken_color = "dark_gray",
    looks_like = "roof",
    durability = 380,
    categories = { "hull" },
    flags = { "VEHICLE_SHELL" },
    breaks_into = "ig_vp_sheet_metal",
    damage_reduction = { all = 18, bullet = 12, cut = 24, stab = 24 },
    variants = {
        { symbols = "#", broken_symbols = ":" },
    },
    requirements = {
        install = {
            skills = {
                { "mechanics", 2 },
            },
            duration = "90 m",
            using_requirements = {
                { "welding_standard", 240 },
                { "vehicle_bolt_install", 4 },
            },
        },
        removal = {
            skills = {
                { "mechanics", 2 },
            },
            duration = "60 m",
            using_requirements = {
                { "vehicle_weld_removal", 1 },
                { "vehicle_wrench_2", 1 },
            },
        },
        repair = {
            skills = {
                { "mechanics", 2 },
            },
            duration = "15 m",
            using_requirements = {
                { "repair_welding_lc_steel", 4 },
            },
        },
    },
}

ccb.content.define_vehicle_part {
    id = "shell_motorcycle_fairing",
    copy_from = "shell_abstract",
    item = "veh_shell_composite",
    color = "white",
    durability = 140,
    hardness = 10,
    sub_size = { 14, 5 },
    damage_reduction = { all = 8, cut = 12 },
    shell = { drag_coeff = 0.42, frontal_height_m = 1.15, crumple_absorption = 0.14, hardness = 10 },
    name = ccb.content.text("motorcycle fairing shell"),
    description = ccb.content.text("A sculpted front fairing and tail cowl shell that trims motorcycle wind resistance."),
    requirements = {
        repair = {
            skills = {
                { "mechanics", 2 },
            },
            duration = "15 m",
            using_requirements = {
                { "repair_welding_alloys", 1 },
                { "glue_strong", 8 },
            },
        },
    },
}

ccb.content.define_vehicle_part {
    id = "shell_micro",
    copy_from = "shell_abstract",
    item = "veh_shell_steel",
    durability = 280,
    hardness = 14,
    sub_size = { 22, 12 },
    shell = { drag_coeff = 0.32, frontal_height_m = 1.48, crumple_absorption = 0.28, hardness = 14 },
    name = ccb.content.text("microcar body shell"),
    description = ccb.content.text("A tiny city-car outer body shell sized for two-seat microcars and narrow cabin commuters."),
}

ccb.content.define_vehicle_part {
    id = "shell_compact",
    copy_from = "shell_abstract",
    item = "veh_shell_steel",
    durability = 340,
    hardness = 16,
    sub_size = { 30, 13 },
    shell = { drag_coeff = 0.3, frontal_height_m = 1.42, crumple_absorption = 0.32, hardness = 16 },
    name = ccb.content.text("compact car body shell"),
    description = ccb.content.text("A formed sheet-steel hatchback body shell sized for subcompact and compact passenger cars."),
}

ccb.content.define_vehicle_part {
    id = "shell_sedan",
    copy_from = "shell_abstract",
    item = "veh_shell_steel",
    durability = 380,
    hardness = 18,
    sub_size = { 36, 15 },
    shell = { drag_coeff = 0.28, frontal_height_m = 1.46, crumple_absorption = 0.35, hardness = 18 },
    name = ccb.content.text("sedan body shell"),
    description = ccb.content.text("A stamped sheet-steel sedan outer shell providing balanced aerodynamics, crumple absorption, and weather protection."),
}

ccb.content.define_vehicle_part {
    id = "shell_aerodynamic",
    copy_from = "shell_abstract",
    item = "veh_shell_streamline",
    color = "light_blue",
    durability = 360,
    hardness = 18,
    sub_size = { 36, 15 },
    shell = { drag_coeff = 0.24, frontal_height_m = 1.32, crumple_absorption = 0.38, hardness = 18 },
    name = ccb.content.text("aerodynamic streamline shell"),
    description = ccb.content.text("A sleek low-drag aluminum and composite body shell engineered for high-speed stability and reduced fuel consumption."),
    requirements = {
        repair = {
            skills = {
                { "mechanics", 2 },
            },
            duration = "15 m",
            using_requirements = {
                { "repair_welding_alloys", 4 },
                { "glue_strong", 8 },
            },
        },
    },
}

ccb.content.define_vehicle_part {
    id = "shell_suv",
    copy_from = "shell_abstract",
    item = "veh_shell_steel",
    durability = 440,
    hardness = 22,
    sub_size = { 40, 16 },
    damage_reduction = { all = 20, bullet = 14, cut = 26, stab = 26 },
    shell = { drag_coeff = 0.38, frontal_height_m = 1.76, crumple_absorption = 0.34, hardness = 22 },
    name = ccb.content.text("SUV body shell"),
    description = ccb.content.text("A reinforced tall-profile steel body shell for crossovers, wagons, and off-road utility vehicles."),
}

ccb.content.define_vehicle_part {
    id = "shell_commercial",
    copy_from = "shell_abstract",
    item = "veh_shell_heavy",
    color = "light_gray",
    durability = 520,
    hardness = 26,
    sub_size = { 48, 18 },
    damage_reduction = { all = 24, bullet = 16, cut = 30, stab = 30 },
    shell = { drag_coeff = 0.56, frontal_height_m = 2.55, crumple_absorption = 0.3, hardness = 26 },
    name = ccb.content.text("commercial truck body shell"),
    description = ccb.content.text("A heavy stamped-steel cab and cargo shell designed for vans, pickups, ambulances, and delivery trucks."),
}

ccb.content.define_vehicle_part {
    id = "shell_long_body",
    copy_from = "shell_abstract",
    item = "veh_shell_heavy",
    color = "light_gray",
    durability = 600,
    hardness = 28,
    sub_size = { 72, 19 },
    damage_reduction = { all = 26, bullet = 18, cut = 32, stab = 32 },
    shell = { drag_coeff = 0.62, frontal_height_m = 2.85, crumple_absorption = 0.28, hardness = 28 },
    name = ccb.content.text("full-length coach shell"),
    description = ccb.content.text("A full-length heavy outer coachwork shell for city buses, motorhomes, semi tractors, and commercial trailers."),
}

ccb.content.define_vehicle_part {
    id = "shell_armored_hull",
    copy_from = "shell_abstract",
    item = "veh_shell_armored",
    color = "green",
    durability = 920,
    hardness = 62,
    sub_size = { 46, 18 },
    breaks_into = "ig_vp_steel_plate",
    damage_reduction = { all = 58, bullet = 95, cut = 72, stab = 72 },
    shell = { drag_coeff = 0.64, frontal_height_m = 2.35, crumple_absorption = 0.28, hardness = 62 },
    name = ccb.content.text("armored hull shell"),
    description = ccb.content.text("A heavy sloped hardened-steel hull shell offering ballistic protection and high collision hardness for tactical vehicles."),
    requirements = {
        install = {
            skills = {
                { "mechanics", 4 },
            },
            duration = "120 m",
            using_requirements = {
                { "welding_standard", 360 },
                { "vehicle_bolt_install", 6 },
            },
        },
        removal = {
            skills = {
                { "mechanics", 3 },
            },
            duration = "90 m",
            using_requirements = {
                { "vehicle_weld_removal", 1 },
                { "vehicle_wrench_2", 1 },
            },
        },
        repair = {
            skills = {
                { "mechanics", 4 },
            },
            duration = "20 m",
            using_requirements = {
                { "repair_welding_standard", 6 },
            },
        },
    },
}
