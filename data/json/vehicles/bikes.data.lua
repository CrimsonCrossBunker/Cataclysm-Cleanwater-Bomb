local ccb = require("ccb")

ccb.content.define_vehicle {
    abstract = "bicycle_abstract",
    name = ccb.content.text("Bicycle"),
    blueprint = { "o#o" },
    mounts = {
        {
            x = 0,
            y = 0,
            parts = { "xlframe_narrow#vertical_2", "saddle#pedal", "foot_pedals", "horn_bicycle" },
        },
        { x = 4, y = 0, parts = { "xlframe_narrow#vertical", "wheel_mount_light_steerable" } },
        { x = -4, y = 0, parts = { "xlframe_narrow#vertical", "wheel_mount_light" } },
    },
    grid_scale = 8,
}

ccb.content.define_vehicle {
    id = "bicycle",
    copy_from = "bicycle_abstract",
    mounts = {
        { x = 4, y = 0, parts = { "wheel_bicycle" } },
        { x = -4, y = 0, parts = { "wheel_bicycle#rear", "basketsm#bike_rear" } },
    },
    curb_mass = "13 kg",
}

ccb.content.define_vehicle {
    id = "bicycle_dirt",
    copy_from = "bicycle_abstract",
    name = ccb.content.text("Mountain bike"),
    mounts = {
        { x = 4, y = 0, parts = { "wheel_bicycle_or" } },
        { x = -4, y = 0, parts = { "wheel_bicycle_or#rear" } },
    },
    curb_mass = "14 kg",
}

ccb.content.define_vehicle {
    id = "bicycle_electric",
    copy_from = "bicycle",
    name = ccb.content.text("Electric Bicycle"),
    mounts = {
        { x = 0, y = 0, parts = { "controls", "controls_electronic" } },
        { x = -4, y = 0, parts = { "small_storage_battery", "engine_electric_tiny" } },
    },
    curb_mass = "24 kg",
}

ccb.content.define_vehicle {
    id = "motorcycle_cross",
    name = ccb.content.text("Motocross Bike"),
    blueprint = { "o#o" },
    mounts = {
        {
            x = 0,
            y = 0,
            parts = {
                "frame#vertical",
                "saddle#motor",
                "controls",
                "battery_motorbike_small",
                "engine_1cyl_large",
                { part = "tank_small", fuel = "gasoline" },
                "alternator_motorbike",
            },
        },
        {
            x = 4,
            y = 0,
            parts = { "frame#vertical_2", "wheel_mount_light_steerable", "wheel_motorbike_or" },
        },
        {
            x = -4,
            y = 0,
            parts = { "xlframe_narrow#vertical", "muffler", "wheel_mount_light", "wheel_motorbike_or#rear" },
        },
        { x = 0, y = 0, parts = { "transmission_jp_amt5" } },
    },
    grid_scale = 8,
    curb_mass = "112 kg",
}

ccb.content.define_vehicle {
    id = "motorcycle_enduro",
    copy_from = "motorcycle_cross",
    name = ccb.content.text("Street-Legal Dirt Bike"),
    mounts = {
        { x = 4, y = 0, parts = { "motorcycle_headlight" } },
        { x = 0, y = 0, parts = { "controls_electronic", "horn_car" } },
    },
    curb_mass = "122 kg",
}

ccb.content.define_vehicle {
    abstract = "motorcycle_abstract",
    name = ccb.content.text("Motorcycle"),
    blueprint = { "o#>o" },
    mounts = {
        {
            x = 0,
            y = 0,
            parts = {
                "frame#vertical_2",
                "saddle#motor",
                "controls",
                "controls_electronic",
                "vehicle_alarm",
                "horn_car",
                "engine_vtwin",
                "alternator_motorbike",
            },
        },
        {
            x = 4,
            y = 0,
            parts = {
                "frame_handle",
                { part = "tank_small", fuel = "gasoline" },
                "motorcycle_headlight",
                "battery_motorbike",
            },
        },
        {
            x = -4,
            y = 0,
            parts = { "frame#vertical", "wheel_mount_light", "wheel_motorbike#rear", "muffler", "box" },
        },
        { x = 8, y = 0, parts = { "frame#vertical", "wheel_mount_light_steerable", "wheel_motorbike" } },
        { x = 0, y = 0, parts = { "transmission_jp_mt5" } },
    },
    grid_scale = 8,
}

ccb.content.define_vehicle {
    id = "motorcycle",
    copy_from = "motorcycle_abstract",
    mounts = { { x = 0, y = 0, parts = { "motorcycle_kickstand" } } },
    curb_mass = "195 kg",
}

ccb.content.define_vehicle {
    id = "motorcycle_chassis",
    name = ccb.content.text("Motorcycle Chassis"),
    blueprint = { "o#>" },
    mounts = {
        { x = 0, y = 0, parts = { "frame#vertical_2", "saddle#motor" } },
        {
            x = 4,
            y = 0,
            parts = {
                "frame_handle",
                { part = "tank_small", fuel = "gasoline" },
            },
        },
        { x = -4, y = 0, parts = { "frame#vertical", "wheel_mount_light", "wheel_motorbike#rear" } },
    },
    grid_scale = 8,
    curb_mass = "90 kg",
}

ccb.content.define_vehicle {
    id = "motorcycle_sidecart",
    copy_from = "motorcycle_abstract",
    name = ccb.content.text("Motorcycle"),
    blueprint = { { "o#>o" }, { " #> " } },
    mounts = {
        { x = 0, y = 5, parts = { "frame#cross", "wheel_mount_light", "wheel_motorbike", "seat" } },
        { x = 4, y = 5, parts = { "frame_handle", "box" } },
    },
    item_spawns = {
        { x = -4, y = 0, chance = 2, items = { "joint" } },
        { x = -4, y = 0, chance = 8, items = { "helmet_motor" } },
        { x = 0, y = 5, chance = 33, items = { "helmet_motor" } },
    },
    curb_mass = "295 kg",
}

-- Based on CanAm three-wheelers
ccb.content.define_vehicle {
    abstract = "motorcycle_3wheel_abstract",
    name = ccb.content.text("Three-Wheel Motorcycle"),
    blueprint = { { "   O" }, { "o#>o" }, { "   O" } },
    mounts = {
        {
            x = 0,
            y = 0,
            parts = {
                "frame#vertical_2",
                "saddle#motor",
                "controls",
                "controls_electronic",
                "vehicle_alarm",
                "shell_motorcycle_fairing",
            },
        },
        {
            x = 4,
            y = 0,
            parts = {
                "frame_handle",
                { part = "tank_medium", fuel = "gasoline" },
                "motorcycle_headlight",
                "battery_motorbike",
            },
        },
        { x = 8, y = 0, parts = { "frame#cover", "box", "horn_car" } },
        { x = 8, y = -4, parts = { "frame#horizontal", "wheel_mount_medium_steerable", "wheel" } },
        { x = 8, y = 4, parts = { "frame#horizontal", "wheel_mount_medium_steerable", "wheel" } },
        { x = -4, y = 0, parts = { "frame#vertical", "wheel_mount_medium", "wheel", "muffler", "box" } },
    },
    grid_scale = 8,
}

ccb.content.define_vehicle {
    id = "motorcycle_3wheel",
    copy_from = "motorcycle_3wheel_abstract",
    mounts = {
        { x = 8, y = 0, parts = { "engine_vtwin", "alternator_motorbike" } },
        { x = 8, y = 0, parts = { "transmission_jp_mt5" } },
    },
    curb_mass = "460 kg",
}

ccb.content.define_vehicle {
    id = "motorcycle_3wheel_super",
    copy_from = "motorcycle_3wheel_abstract",
    mounts = {
        { x = 8, y = 0, parts = { "engine_inline4", "alternator_motorbike" } },
        { x = 8, y = 0, parts = { "transmission_jp_at4" } },
    },
    curb_mass = "485 kg",
}

ccb.content.define_vehicle {
    id = "quad_bike",
    name = ccb.content.text("Quad Bike"),
    blueprint = { { "O O" }, { "=#>" }, { "O O" } },
    mounts = {
        {
            x = 0,
            y = 0,
            parts = { "frame#vertical_2", "saddle#motor", "controls", "controls_electronic", "horn_car" },
        },
        {
            x = 5,
            y = 0,
            parts = {
                "frame#cover",
                "engine_vtwin",
                "alternator_motorbike",
                "battery_motorbike",
                "motorcycle_headlight",
                { part = "tank_small", fuel = "gasoline" },
                "plating_steel",
            },
        },
        { x = -5, y = 0, parts = { "frame#horizontal", "muffler", "box" } },
        {
            x = 5,
            y = 4,
            parts = { "frame#horizontal", "wheel_mount_light_steerable", "wheel_motorbike_or" },
        },
        {
            x = 5,
            y = -4,
            parts = { "frame#horizontal", "wheel_mount_light_steerable", "wheel_motorbike_or" },
        },
        {
            x = -5,
            y = -4,
            parts = { "frame#horizontal", "wheel_mount_light", "wheel_motorbike_or#rear" },
        },
        {
            x = -5,
            y = 4,
            parts = { "frame#horizontal", "wheel_mount_light", "wheel_motorbike_or#rear" },
        },
        { x = 5, y = 0, parts = { "transmission_jp_mt5" } },
    },
    item_spawns = {
        { x = -5, y = 0, chance = 10, items = { "helmet_motor" } },
    },
    grid_scale = 8,
    curb_mass = "285 kg",
    drive_layout = "RWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
}

ccb.content.define_vehicle {
    id = "quad_bike_chassis",
    name = ccb.content.text("Quad Bike Chassis"),
    blueprint = { { "O O" }, { "|#>" }, { "O  " } },
    mounts = {
        { x = 0, y = 0, parts = { "frame#vertical_2", "saddle#motor" } },
        { x = 5, y = 0, parts = { "frame#cover" } },
        { x = -5, y = 0, parts = { "frame#horizontal" } },
        {
            x = 5,
            y = -4,
            parts = { "frame#horizontal", "wheel_mount_light_steerable", "wheel_motorbike_or" },
        },
        {
            x = -5,
            y = -4,
            parts = { "frame#horizontal", "wheel_mount_light", "wheel_motorbike_or#rear" },
        },
        {
            x = -5,
            y = 4,
            parts = { "frame#horizontal", "wheel_mount_light", "wheel_motorbike_or#rear" },
        },
    },
    grid_scale = 8,
    curb_mass = "150 kg",
}

ccb.content.define_vehicle {
    abstract = "scooter_abstract",
    name = ccb.content.text("Scooter"),
    blueprint = { "o>o" },
    mounts = {
        {
            x = 0,
            y = 0,
            parts = {
                "frame_handle",
                "saddle#scooter",
                "controls",
                "controls_electronic",
                "horn_car",
                "motorcycle_kickstand",
                "shell_motorcycle_fairing",
            },
        },
        {
            x = 4,
            y = 0,
            parts = {
                "xlframe_narrow#vertical",
                "wheel_mount_light_steerable",
                "wheel_small#scooter_front",
                "motorcycle_headlight",
            },
        },
        {
            x = -4,
            y = 0,
            parts = { "xlframe_narrow#vertical", "wheel_mount_light", "wheel_small#scooter_rear" },
        },
    },
    grid_scale = 8,
}

ccb.content.define_vehicle {
    id = "skateboard",
    name = ccb.content.text("Skateboard"),
    blueprint = { "$" },
    mounts = { { x = 0, y = 0, parts = { "frame_wood_deck", "wheel_mount_skateboard", "wheel_skateboard" } } },
    grid_scale = 8,
    curb_mass = "3 kg",
}

ccb.content.define_vehicle {
    id = "scooter",
    copy_from = "scooter_abstract",
    mounts = {
        {
            x = 0,
            y = 0,
            parts = {
                "engine_1cyl",
                "alternator_motorbike",
                "battery_motorbike",
                { part = "tank_small", fuel = "gasoline" },
            },
        },
        { x = -4, y = 0, parts = { "muffler" } },
        { x = 0, y = 0, parts = { "transmission_jp_amt5" } },
    },
    curb_mass = "105 kg",
}

ccb.content.define_vehicle {
    id = "scooter_electric",
    copy_from = "scooter_abstract",
    name = ccb.content.text("Electric Scooter"),
    blueprint = { "o>o" },
    mounts = { { x = 0, y = 0, parts = { "medium_storage_battery", "engine_electric_small" } } },
    curb_mass = "95 kg",
}

ccb.content.define_vehicle {
    id = "superbike",
    name = ccb.content.text("Superbike"),
    blueprint = { "o#>o" },
    mounts = {
        {
            x = 0,
            y = 0,
            parts = {
                "frame#vertical_2",
                "saddle#motor",
                "controls",
                "motorcycle_kickstand",
                "controls_electronic",
                "vehicle_alarm",
                "horn_car",
                "engine_inline4",
                "alternator_motorbike",
                "shell_motorcycle_fairing",
            },
        },
        {
            x = 4,
            y = 0,
            parts = {
                "frame_handle",
                { part = "tank_small", fuel = "gasoline" },
                "motorcycle_headlight",
                "battery_car",
            },
        },
        {
            x = -4,
            y = 0,
            parts = { "frame#vertical", "wheel_mount_light", "wheel_motorbike#rear", "muffler" },
        },
        { x = 8, y = 0, parts = { "frame#vertical", "wheel_mount_light_steerable", "wheel_motorbike" } },
        { x = 0, y = 0, parts = { "transmission_jp_at4" } },
    },
    grid_scale = 8,
    curb_mass = "265 kg",
}

ccb.content.define_vehicle {
    id = "tandem",
    name = ccb.content.text("Tandem"),
    blueprint = { "o##o" },
    mounts = {
        {
            x = 0,
            y = 0,
            parts = { "xlframe_narrow#vertical_2", "saddle#motor", "foot_pedals", "horn_bicycle" },
        },
        {
            x = 5,
            y = 0,
            parts = { "xlframe_narrow#vertical", "wheel_mount_light_steerable", "wheel_bicycle" },
        },
        { x = -5, y = 0, parts = { "xlframe_narrow#vertical_2", "saddle#pedal" } },
        {
            x = -10,
            y = 0,
            parts = {
                "xlframe_narrow#vertical",
                "wheel_mount_light",
                "wheel_bicycle#rear",
                "basketsm#bike_rear",
            },
        },
    },
    grid_scale = 8,
    curb_mass = "19 kg",
}

ccb.content.define_vehicle {
    id = "tricycle",
    name = ccb.content.text("Children's Tricycle"),
    blueprint = { "#" },
    mounts = {
        {
            x = 0,
            y = 0,
            parts = { "xlframe_narrow#vertical", "saddle#pedal", "foot_pedals", "wheel_tricycle" },
        },
    },
    grid_scale = 8,
    curb_mass = "6 kg",
}

ccb.content.define_vehicle {
    id = "unicycle",
    name = ccb.content.text("Unicycle"),
    blueprint = { "#" },
    mounts = {
        {
            x = 0,
            y = 0,
            parts = { "frame_handle", "saddle#pedal", "foot_pedals", "wheel_mount_light", "wheel_unicycle" },
        },
    },
    grid_scale = 8,
    curb_mass = "5 kg",
}
