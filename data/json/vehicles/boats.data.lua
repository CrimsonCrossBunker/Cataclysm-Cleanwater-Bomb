local ccb = require("ccb")

ccb.content.define_vehicle {
    id = "canoe",
    color_palette = "wooden_standard",
    name = ccb.content.text("canoe"),
    blueprint = { { "<OO>" } },
    mounts = {
        { x = 0, y = 0, parts = { "frame_wood#vertical", "seat", "hand_paddles", "boat_board" } },
        { x = 5, y = 0, parts = { "frame_wood#vertical", "seat", "boat_board" } },
        { x = 10, y = 0, parts = { "frame_wood#horizontal_front", "boat_board" } },
        { x = -5, y = 0, parts = { "frame_wood#horizontal_rear", "boat_board" } },
    },
    grid_scale = 8,
    curb_mass = "71 kg",
}

ccb.content.define_vehicle {
    id = "DUKW",
    color_palette = "car_standard",
    name = ccb.content.text("Amphibious Truck"),
    mounts = {
        { x = 0, y = 0, parts = { "frame#cross", "seat", "seatbelt", "roof", "metal_boat_hull" } },
        {
            x = 0,
            y = -5,
            parts = { "frame#cross", "seat", "controls", "seatbelt", "dashboard", "roof", "metal_boat_hull" },
        },
        { x = 0, y = 5, parts = { "frame#cross", "seat", "seatbelt", "roof", "metal_boat_hull" } },
        {
            x = 0,
            y = 9,
            parts = { "frame_narrow#vertical", "door_subtile#right", "door_window", "metal_boat_hull" },
        },
        {
            x = 0,
            y = -9,
            parts = { "frame_narrow#vertical", "door_subtile#left", "door_window", "metal_boat_hull" },
        },
        {
            x = 6,
            y = -7,
            parts = { "frame_narrow#vertical", "windshield#left", "wheel_mount_medium_steerable", "wheel_wide" },
        },
        { x = 6, y = -5, parts = { "frame#cross", "windshield", "metal_boat_hull" } },
        { x = 6, y = 0, parts = { "frame#cross", "windshield", "metal_boat_hull" } },
        { x = 6, y = 5, parts = { "frame#cross", "windshield", "metal_boat_hull" } },
        {
            x = 6,
            y = 7,
            parts = {
                "frame_narrow#vertical",
                "windshield#right",
                "wheel_mount_medium_steerable",
                "wheel_wide",
            },
        },
        { x = 12, y = -7, parts = { "frame_narrow#vertical", "hood#nw", "metal_boat_hull" } },
        {
            x = 12,
            y = -5,
            parts = { "frame#horizontal", "hood#horizontal", "headlight", "metal_boat_hull" },
        },
        {
            x = 12,
            y = 0,
            parts = {
                "frame#horizontal",
                "hood#cover",
                "metal_boat_hull",
                "engine_v6",
                "alternator_truck",
                "battery_car",
            },
        },
        {
            x = 12,
            y = 5,
            parts = { "frame#horizontal", "hood#horizontal", "headlight", "metal_boat_hull" },
        },
        { x = 12, y = 7, parts = { "frame_narrow#vertical", "hood#ne", "metal_boat_hull" } },
        {
            x = -6,
            y = -7,
            parts = {
                "frame_narrow#vertical",
                "windshield#left",
                "metal_boat_hull",
                { part = "tank", fuel = "gasoline" },
            },
        },
        { x = -6, y = -5, parts = { "frame#cross", "windshield#horizontal_rear", "metal_boat_hull" } },
        { x = -6, y = 0, parts = { "frame#cross", "windshield#horizontal_rear", "metal_boat_hull" } },
        { x = -6, y = 5, parts = { "frame#cross", "windshield#horizontal_rear", "metal_boat_hull" } },
        {
            x = -6,
            y = 7,
            parts = {
                "frame_narrow#vertical",
                "windshield#right",
                "metal_boat_hull",
                { part = "tank", fuel = "gasoline" },
            },
        },
        {
            x = -12,
            y = -7,
            parts = { "frame_narrow#vertical", "halfboard#vertical_left", "metal_boat_hull" },
        },
        { x = -12, y = -5, parts = { "frame#cross", "cargo_space", "metal_boat_hull" } },
        { x = -12, y = 0, parts = { "frame#cross", "cargo_space", "metal_boat_hull" } },
        { x = -12, y = 5, parts = { "frame#cross", "cargo_space", "metal_boat_hull" } },
        {
            x = -12,
            y = 7,
            parts = { "frame_narrow#vertical", "halfboard#vertical_right", "metal_boat_hull" },
        },
        {
            x = -18,
            y = -7,
            parts = { "frame_narrow#vertical", "halfboard#vertical_left", "wheel_mount_medium", "wheel_wide" },
        },
        { x = -18, y = -5, parts = { "frame#cross", "cargo_space", "metal_boat_hull" } },
        { x = -18, y = 0, parts = { "frame#cross", "cargo_space", "metal_boat_hull" } },
        { x = -18, y = 5, parts = { "frame#cross", "cargo_space", "metal_boat_hull" } },
        {
            x = -18,
            y = 7,
            parts = { "frame_narrow#vertical", "halfboard#vertical_right", "wheel_mount_medium", "wheel_wide" },
        },
        {
            x = -24,
            y = -7,
            parts = { "frame_narrow#vertical", "halfboard#vertical_left", "wheel_mount_medium", "wheel_wide" },
        },
        { x = -24, y = -5, parts = { "frame#cross", "cargo_space", "metal_boat_hull" } },
        { x = -24, y = 0, parts = { "frame#cross", "cargo_space", "metal_boat_hull" } },
        { x = -24, y = 5, parts = { "frame#cross", "cargo_space", "metal_boat_hull" } },
        {
            x = -24,
            y = 7,
            parts = { "frame_narrow#vertical", "halfboard#vertical_right", "wheel_mount_medium", "wheel_wide" },
        },
        { x = -30, y = -7, parts = { "frame_narrow#vertical", "halfboard#sw", "metal_boat_hull" } },
        { x = -30, y = -5, parts = { "frame#cross", "cargo_space", "metal_boat_hull" } },
        { x = -30, y = 0, parts = { "frame#cross", "cargo_space", "metal_boat_hull" } },
        { x = -30, y = 5, parts = { "frame#cross", "cargo_space", "metal_boat_hull" } },
        { x = -30, y = 7, parts = { "frame_narrow#vertical", "halfboard#se", "metal_boat_hull" } },
    },
    grid_scale = 8,
    curb_mass = "6500 kg",
}

ccb.content.define_vehicle {
    id = "kayak",
    color_palette = "wooden_standard",
    name = ccb.content.text("kayak"),
    blueprint = { { "<O>" } },
    mounts = {
        { x = 0, y = 0, parts = { "xlframe#horizontal", "seat", "hand_paddles", "plastic_boat_hull" } },
        { x = 5, y = 0, parts = { "xlframe#horizontal", "plastic_boat_hull" } },
        { x = -5, y = 0, parts = { "xlframe#horizontal", "plastic_boat_hull" } },
    },
    grid_scale = 8,
    curb_mass = "27 kg",
}

ccb.content.define_vehicle {
    id = "kayak_racing",
    color_palette = "wooden_standard",
    name = ccb.content.text("racing kayak"),
    blueprint = { { "<O>" } },
    mounts = {
        {
            x = 0,
            y = 0,
            parts = { "xlframe#horizontal", "seat", "hand_paddles", "carbonfiber_boat_hull" },
        },
        { x = 5, y = 0, parts = { "xlframe#horizontal", "carbonfiber_boat_hull" } },
        { x = -5, y = 0, parts = { "xlframe#horizontal", "carbonfiber_boat_hull" } },
    },
    grid_scale = 8,
    curb_mass = "24 kg",
}

ccb.content.define_vehicle {
    id = "jetski",
    name = ccb.content.text("jetski"),
    blueprint = { { "O>" } },
    mounts = {
        {
            x = 0,
            y = 0,
            parts = {
                "xlframe#horizontal",
                "battery_motorbike",
                { part = "tank_small", fuel = "gasoline" },
                "carbonfiber_boat_hull",
            },
        },
        {
            x = 5,
            y = 0,
            parts = {
                "xlframe#horizontal",
                "seat",
                "controls",
                "vehicle_alarm",
                "engine_vtwin",
                "alternator_motorbike",
                "carbonfiber_boat_hull",
            },
        },
    },
    grid_scale = 8,
    curb_mass = "310 kg",
}

ccb.content.define_vehicle {
    id = "jetski_electric",
    name = ccb.content.text("electric jetski"),
    blueprint = { { "O>" } },
    mounts = {
        {
            x = 0,
            y = 0,
            parts = { "xlframe#horizontal", "medium_storage_battery", "carbonfiber_boat_hull" },
        },
        {
            x = 5,
            y = 0,
            parts = {
                "xlframe#horizontal",
                "seat",
                "controls",
                "vehicle_alarm",
                "engine_electric",
                "carbonfiber_boat_hull",
            },
        },
    },
    grid_scale = 8,
    curb_mass = "340 kg",
}

ccb.content.define_vehicle {
    id = "raft",
    color_palette = "wooden_standard",
    name = ccb.content.text("raft"),
    blueprint = { { "OO" }, { "OO" } },
    mounts = {
        { x = 0, y = -3, parts = { "frame_wood#cross", "seat", "hand_paddles", "boat_board" } },
        { x = 6, y = -3, parts = { "frame_wood#cross", "seat", "boat_board" } },
        { x = 6, y = 3, parts = { "frame_wood#cross", "seat", "boat_board" } },
        { x = 0, y = 3, parts = { "frame_wood#cross", "seat", "boat_board" } },
    },
    grid_scale = 8,
    curb_mass = "180 kg",
}

ccb.content.define_vehicle {
    id = "inflatable_boat",
    name = ccb.content.text("inflatable boat"),
    blueprint = { { "OO" }, { "OO" } },
    mounts = {
        {
            x = 0,
            y = -3,
            parts = { "inflatable_section", "folding_seat", "hand_paddles", "inflatable_airbag" },
        },
        { x = 6, y = -3, parts = { "inflatable_section", "inflatable_airbag" } },
        { x = 6, y = 3, parts = { "inflatable_section", "inflatable_airbag" } },
        { x = 0, y = 3, parts = { "inflatable_section", "inflatable_airbag" } },
    },
    grid_scale = 8,
    curb_mass = "65 kg",
}

ccb.content.define_vehicle {
    id = "boat_motor_single",
    name = ccb.content.text("motor boat"),
    blueprint = { { "|--\\" }, { "|==O>" }, { "|--/ " } },
    mounts = {
        { x = 0, y = 0, parts = { "frame#vertical", "metal_boat_hull" } },
        { x = 5, y = 0, parts = { "frame#horizontal", "metal_boat_hull" } },
        { x = 10, y = 0, parts = { "frame#horizontal", "metal_boat_hull" } },
        { x = 15, y = 0, parts = { "frame#sw", "metal_boat_hull" } },
        {
            x = 0,
            y = 6,
            parts = {
                "frame#vertical",
                "metal_boat_hull",
                "engine_1cyl_large",
                "alternator_bicycle",
                "battery_motorbike",
            },
        },
        { x = 5, y = 6, parts = { "frame#cross", "metal_boat_hull", "trunk" } },
        {
            x = 10,
            y = 6,
            parts = {
                "frame#cross",
                "metal_boat_hull",
                { part = "tank", fuel = "gasoline" },
            },
        },
        {
            x = 15,
            y = 6,
            parts = { "frame#cross", "seat", "controls", "metal_boat_hull", "seatbelt", "dashboard" },
        },
        { x = 20, y = 6, parts = { "frame#horizontal", "metal_boat_hull", "windshield" } },
        { x = 0, y = 12, parts = { "frame#vertical", "metal_boat_hull" } },
        { x = 5, y = 12, parts = { "frame#horizontal", "metal_boat_hull" } },
        { x = 10, y = 12, parts = { "frame#horizontal", "metal_boat_hull" } },
        { x = 15, y = 12, parts = { "frame#ne", "metal_boat_hull" } },
    },
    item_spawns = {
        { x = 5, y = 6, chance = 40, item_groups = { "boat_equipment" } },
    },
    grid_scale = 8,
    curb_mass = "680 kg",
}

ccb.content.define_vehicle {
    id = "wood_rowboat_double",
    color_palette = "wooden_standard",
    name = ccb.content.text("wooden rowboat"),
    blueprint = { { " /\\" }, { "/oo\\" }, { "|==|" }, { "|OO|" }, { "\\--/" } },
    mounts = {
        { x = 0, y = 0, parts = { "frame_wood#cross", "seat_wood", "hand_paddles", "boat_board" } },
        { x = 0, y = 6, parts = { "frame_wood#cross", "seat_wood", "boat_board" } },
        { x = 0, y = 12, parts = { "frame_wood#vertical", "boat_board" } },
        { x = 0, y = -6, parts = { "frame_wood#vertical", "boat_board" } },
        { x = -6, y = -6, parts = { "frame_wood#sw", "boat_board" } },
        { x = -6, y = 0, parts = { "frame_wood#horizontal", "boat_board" } },
        { x = -6, y = 6, parts = { "frame_wood#horizontal", "boat_board" } },
        { x = -6, y = 12, parts = { "frame_wood#se", "boat_board" } },
        { x = 6, y = -6, parts = { "frame_wood#vertical", "boat_board" } },
        { x = 6, y = 0, parts = { "frame_wood#cross", "wooden_aisle#horizontal", "boat_board" } },
        { x = 6, y = 6, parts = { "frame_wood#cross", "wooden_aisle#horizontal", "boat_board" } },
        { x = 6, y = 12, parts = { "frame_wood#vertical", "boat_board" } },
        { x = 12, y = -6, parts = { "frame_wood#nw", "boat_board" } },
        { x = 12, y = 0, parts = { "frame_wood#cross", "wood box", "boat_board" } },
        { x = 12, y = 6, parts = { "frame_wood#cross", "wood box", "boat_board" } },
        { x = 12, y = 12, parts = { "frame_wood#ne", "boat_board" } },
        { x = 18, y = 0, parts = { "frame_wood#nw", "boat_board" } },
        { x = 18, y = 6, parts = { "frame_wood#ne", "boat_board" } },
    },
    item_spawns = {
        { x = 12, y = 0, chance = 10, item_groups = { "boat_equipment" } },
        { x = 12, y = 6, chance = 10, item_groups = { "boat_equipment" } },
    },
    grid_scale = 8,
    curb_mass = "320 kg",
}

ccb.content.define_vehicle {
    id = "cabin_cruiser_wood",
    color_palette = "wooden_standard",
    name = ccb.content.text("Wooden Cabin Cruiser"),
    mounts = {
        {
            x = 0,
            y = 0,
            parts = {
                "frame_wood#horizontal",
                "seat_wood",
                "controls",
                "boat_board",
                "dashboard",
                { part = "tank", fuel = "gasoline" },
            },
        },
        {
            x = -6,
            y = -5,
            parts = { "frame_wood#horizontal", "door_wood", "boat_board", "door_window" },
        },
        {
            x = -6,
            y = 0,
            parts = {
                "frame_wood#horizontal",
                "boat_board",
                "wooden_aisle#vertical",
                { part = "tank", fuel = "gasoline" },
            },
        },
        {
            x = -6,
            y = 5,
            parts = {
                "frame_wood#horizontal",
                "boat_board",
                "wooden_aisle#vertical",
                "engine_v8",
                "alternator_truck",
                "battery_car",
            },
        },
        {
            x = -6,
            y = 10,
            parts = {
                "frame_wood#horizontal",
                "boat_board",
                "wooden_aisle#vertical",
                { part = "tank", fuel = "gasoline" },
            },
        },
        {
            x = -6,
            y = 15,
            parts = {
                "frame_wood#horizontal",
                "boat_board",
                "wooden_aisle#vertical",
                "engine_v8",
                "alternator_truck",
                "battery_car",
            },
        },
        {
            x = -6,
            y = 20,
            parts = {
                "frame_wood#horizontal",
                "boat_board",
                "wooden_aisle#vertical",
                { part = "tank", fuel = "gasoline" },
            },
        },
        {
            x = -6,
            y = 25,
            parts = { "frame_wood#horizontal", "door_wood", "boat_board", "door_window" },
        },
        {
            x = 0,
            y = -5,
            parts = { "frame_wood#horizontal", "boat_board", "woodhalfboard#vertical_left" },
        },
        {
            x = 0,
            y = 5,
            parts = { "frame_wood#horizontal", "boat_board", "wooden_aisle#vertical", "large_storage_battery" },
        },
        {
            x = 0,
            y = 10,
            parts = {
                "frame_wood#horizontal",
                "boat_board",
                "wooden_aisle#vertical",
                { part = "tank", fuel = "gasoline" },
            },
        },
        {
            x = 0,
            y = 15,
            parts = { "frame_wood#horizontal", "boat_board", "wooden_aisle#vertical", "large_storage_battery" },
        },
        {
            x = 0,
            y = 20,
            parts = {
                "frame_wood#horizontal",
                "boat_board",
                "wooden_aisle#vertical",
                { part = "tank", fuel = "gasoline" },
            },
        },
        {
            x = 0,
            y = 25,
            parts = { "frame_wood#horizontal", "boat_board", "woodhalfboard#vertical_right" },
        },
        {
            x = 6,
            y = -5,
            parts = { "frame_wood#horizontal", "boat_board", "woodhalfboard#vertical_left", "roof_wood" },
        },
        {
            x = 6,
            y = 0,
            parts = { "frame_wood#horizontal", "boat_board", "windshield#horizontal_rear", "roof_wood" },
        },
        {
            x = 6,
            y = 5,
            parts = { "frame_wood#horizontal", "boat_board", "windshield#horizontal_rear", "roof_wood" },
        },
        {
            x = 6,
            y = 10,
            parts = { "frame_wood#horizontal", "door_sliding", "boat_board", "door_window", "roof_wood" },
        },
        {
            x = 6,
            y = 15,
            parts = { "frame_wood#horizontal", "boat_board", "windshield#horizontal_rear", "roof_wood" },
        },
        {
            x = 6,
            y = 20,
            parts = { "frame_wood#horizontal", "boat_board", "windshield#horizontal_rear", "roof_wood" },
        },
        {
            x = 6,
            y = 25,
            parts = { "frame_wood#horizontal", "boat_board", "woodhalfboard#vertical_right", "roof_wood" },
        },
        {
            x = 12,
            y = -5,
            parts = { "frame_wood#horizontal", "boat_board", "woodhalfboard#vertical_left", "roof_wood" },
        },
        { x = 12, y = 0, parts = { "frame_wood#horizontal", "boat_board", "minifridge", "roof_wood" } },
        { x = 12, y = 5, parts = { "frame_wood#horizontal", "boat_board", "wood box", "roof_wood" } },
        {
            x = 12,
            y = 10,
            parts = {
                "frame_wood#horizontal",
                "boat_board",
                "wooden_aisle#vertical",
                "roof_wood",
                { part = "tank", fuel = "water_clean" },
            },
        },
        { x = 12, y = 15, parts = { "frame_wood#horizontal", "seat_wood", "boat_board", "roof_wood" } },
        { x = 12, y = 20, parts = { "frame_wood#horizontal", "seat_wood", "boat_board", "roof_wood" } },
        {
            x = 12,
            y = 25,
            parts = { "frame_wood#horizontal", "boat_board", "woodhalfboard#vertical_right", "roof_wood" },
        },
        {
            x = 18,
            y = -5,
            parts = { "frame_wood#horizontal", "boat_board", "woodhalfboard#vertical_left", "roof_wood" },
        },
        {
            x = 18,
            y = 0,
            parts = {
                "frame_wood#horizontal",
                "boat_board",
                { part = "veh_tools_kitchen", tools = { "hotplate", "pan", "pot" } },
                "roof_wood",
            },
        },
        {
            x = 18,
            y = 5,
            parts = { "frame_wood#horizontal", "boat_board", "wooden_aisle#vertical", "roof_wood" },
        },
        {
            x = 18,
            y = 10,
            parts = {
                "frame_wood#horizontal",
                "boat_board",
                "wooden_aisle#vertical",
                "roof_wood",
                { part = "tank", fuel = "water_clean" },
            },
        },
        {
            x = 18,
            y = 15,
            parts = { "frame_wood#horizontal", "boat_board", "veh_table_wood", "roof_wood" },
        },
        { x = 18, y = 20, parts = { "frame_wood#horizontal", "seat_wood", "boat_board", "roof_wood" } },
        {
            x = 18,
            y = 25,
            parts = { "frame_wood#horizontal", "boat_board", "woodhalfboard#vertical_right", "roof_wood" },
        },
        {
            x = 24,
            y = -5,
            parts = { "frame_wood#horizontal", "boat_board", "woodhalfboard#vertical_left", "roof_wood" },
        },
        { x = 24, y = 0, parts = { "frame_wood#horizontal", "seat_wood", "boat_board", "roof_wood" } },
        {
            x = 24,
            y = 5,
            parts = { "frame_wood#horizontal", "boat_board", "wooden_aisle#vertical", "roof_wood" },
        },
        {
            x = 24,
            y = 10,
            parts = {
                "frame_wood#horizontal",
                "boat_board",
                "wooden_aisle#vertical",
                "roof_wood",
                { part = "tank", fuel = "water_clean" },
            },
        },
        {
            x = 24,
            y = 15,
            parts = { "frame_wood#horizontal", "boat_board", "veh_table_wood", "roof_wood" },
        },
        { x = 24, y = 20, parts = { "frame_wood#horizontal", "seat_wood", "boat_board", "roof_wood" } },
        {
            x = 24,
            y = 25,
            parts = { "frame_wood#horizontal", "boat_board", "woodhalfboard#vertical_right", "roof_wood" },
        },
        {
            x = 30,
            y = -5,
            parts = { "frame_wood#horizontal", "boat_board", "woodhalfboard#vertical_left", "roof_wood" },
        },
        { x = 30, y = 0, parts = { "frame_wood#horizontal", "seat_wood", "boat_board", "roof_wood" } },
        {
            x = 30,
            y = 5,
            parts = { "frame_wood#horizontal", "boat_board", "wooden_aisle#vertical", "roof_wood" },
        },
        {
            x = 30,
            y = 10,
            parts = {
                "frame_wood#horizontal",
                "boat_board",
                "wooden_aisle#vertical",
                "roof_wood",
                { part = "tank", fuel = "water_clean" },
            },
        },
        {
            x = 30,
            y = 15,
            parts = { "frame_wood#horizontal", "boat_board", "wooden_aisle#vertical", "roof_wood" },
        },
        { x = 30, y = 20, parts = { "frame_wood#horizontal", "boat_board", "wood box", "roof_wood" } },
        {
            x = 30,
            y = 25,
            parts = { "frame_wood#horizontal", "boat_board", "woodhalfboard#vertical_right", "roof_wood" },
        },
        { x = 36, y = -5, parts = { "frame_wood#sw", "boat_board", "woodhalfboard#nw" } },
        {
            x = 36,
            y = 0,
            parts = { "frame_wood#horizontal", "boat_board", "woodhalfboard", "roof_wood" },
        },
        { x = 36, y = 5, parts = { "frame_wood#horizontal", "boat_board", "roof_wood", "wood box" } },
        {
            x = 36,
            y = 10,
            parts = { "frame_wood#horizontal", "boat_board", "roof_wood", "wooden_aisle#vertical" },
        },
        { x = 36, y = 15, parts = { "frame_wood#horizontal", "boat_board", "roof_wood", "wood box" } },
        {
            x = 36,
            y = 20,
            parts = { "frame_wood#horizontal", "boat_board", "woodhalfboard", "roof_wood" },
        },
        { x = 36, y = 25, parts = { "frame_wood#sw", "boat_board", "woodhalfboard#ne", "roof_wood" } },
        { x = 42, y = 0, parts = { "frame_wood#sw", "boat_board", "woodhalfboard#nw", "roof_wood" } },
        {
            x = 42,
            y = 5,
            parts = { "frame_wood#horizontal", "boat_board", "woodhalfboard", "roof_wood" },
        },
        { x = 42, y = 10, parts = { "frame_wood#horizontal", "boat_board", "bed", "roof_wood" } },
        {
            x = 42,
            y = 15,
            parts = { "frame_wood#horizontal", "boat_board", "woodhalfboard", "roof_wood" },
        },
        { x = 42, y = 20, parts = { "frame_wood#sw", "boat_board", "woodhalfboard#ne", "roof_wood" } },
        {
            x = 48,
            y = 5,
            parts = { "frame_wood#vertical", "boat_board", "woodhalfboard#nw", "roof_wood" },
        },
        {
            x = 48,
            y = 10,
            parts = { "frame_wood#vertical", "boat_board", "woodhalfboard#horizontal_2_front", "roof_wood" },
        },
        {
            x = 48,
            y = 15,
            parts = { "frame_wood#vertical", "boat_board", "woodhalfboard#ne", "roof_wood" },
        },
        { x = -12, y = -5, parts = { "frame_wood#vertical", "boat_board", "woodhalfboard#sw" } },
        {
            x = -12,
            y = 0,
            parts = { "frame_wood#vertical", "boat_board", "woodhalfboard#horizontal_rear" },
        },
        {
            x = -12,
            y = 5,
            parts = { "frame_wood#vertical", "boat_board", "woodhalfboard#horizontal_rear" },
        },
        { x = -12, y = 10, parts = { "frame_wood#vertical", "door_wood", "boat_board", "door_window" } },
        {
            x = -12,
            y = 15,
            parts = { "frame_wood#vertical", "boat_board", "woodhalfboard#horizontal_rear" },
        },
        {
            x = -12,
            y = 20,
            parts = { "frame_wood#vertical", "boat_board", "woodhalfboard#horizontal_rear" },
        },
        { x = -12, y = 25, parts = { "frame_wood#vertical", "boat_board", "woodhalfboard#se" } },
    },
    item_spawns = {},
    grid_scale = 8,
    curb_mass = "6200 kg",
}
