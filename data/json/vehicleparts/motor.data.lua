local ccb = require("ccb")

ccb.content.define_vehicle_part {
    abstract = "engine_motor",
    item = "motor",
    categories = { "movement" },
    location = "engine_block",
    noise_factor = 5,
    m2c = 90,
    fuel_type = "battery",
    color = "yellow",
    broken_color = "red",
    flags = { "ENGINE", "E_HIGHER_SKILL", "E_HEATER" },
    variants = { { symbols = "*", broken_symbols = "#" } },
    hardness = 34,
    sub_size = { 4, 4 },
}

ccb.content.define_vehicle_part {
    id = "engine_electric_tiny",
    copy_from = "engine_motor",
    description = ccb.content.text("A tiny electric motor just the right size for providing a gentle boost for a bicycle, or similarly light vehicles."),
    item = "motor_tiny",
    looks_like = "motor_small",
    durability = 80,
    power = "250 W",
    energy_consumption = "300 W",
    damage_modifier = 80,
    folded_volume = "750 ml",
    requirements = {
        install = {
            skills = { { "mechanics", 1 } },
            duration = "60 m",
            using_requirements = { { "vehicle_screw", 1 } },
        },
        removal = {
            skills = { { "mechanics", 2 } },
            duration = "30 m",
            using_requirements = { { "vehicle_screw", 1 } },
        },
        repair = {
            skills = { { "mechanics", 2 } },
            duration = "60 m",
            using_requirements = { { "adhesive", 1 }, { "soldering_standard", 3 }, { "vehicle_screw", 1 } },
        },
    },
    breaks_into = { { item = "scrap", count = { 1, 4 } }, { item = "cable", count = { 1, 2 } } },
    hardness = 24,
    sub_size = { 2, 2 },
    extend = { flags = { "SELECTABLE_ORIENTATION" } },
}

ccb.content.define_vehicle_part {
    id = "engine_electric_small",
    copy_from = "engine_motor",
    description = ccb.content.text("A light-duty electrical motor, strong enough for an electric mopeds, golf carts, and electric mopeds posing as electric bicycles."),
    item = "motor_small",
    durability = 120,
    power = "750 W",
    energy_consumption = "800 W",
    damage_modifier = 80,
    folded_volume = "6 L",
    requirements = {
        install = {
            skills = { { "mechanics", 1 } },
            duration = "60 m",
            using_requirements = { { "vehicle_screw", 1 } },
        },
        removal = {
            skills = { { "mechanics", 2 } },
            duration = "30 m",
            using_requirements = { { "vehicle_screw", 1 } },
        },
        repair = {
            skills = { { "mechanics", 2 } },
            duration = "60 m",
            using_requirements = {
                { "adhesive", 1 },
                { "soldering_standard", 4 },
                { "vehicle_wrench_1", 1 },
                { "vehicle_screw", 1 },
            },
        },
    },
    breaks_into = {
        { item = "scrap", count = { 1, 4 } },
        { item = "mc_steel_chunk", count = { 1, 3 } },
        { item = "cable", count = { 1, 2 } },
    },
    damage_reduction = { all = 6 },
    hardness = 28,
    sub_size = { 3, 2 },
    extend = { flags = { "SELECTABLE_ORIENTATION" } },
}

-- 20 cm weld per quadrant of damage
ccb.content.define_vehicle_part {
    id = "engine_electric",
    copy_from = "engine_motor",
    description = ccb.content.text("A medium-duty electrical motor, suitable for powering ultra-light vehicles, or as part of a hybrid gas-electric drivetrain."),
    durability = 200,
    power = "50000 W",
    energy_consumption = "55 kW",
    damage_modifier = 80,
    folded_volume = "30 L",
    requirements = {
        install = {
            skills = { { "mechanics", 2 } },
            duration = "60 m",
            using_requirements = { { "vehicle_wrench_2", 1 } },
        },
        removal = {
            skills = { { "mechanics", 2 } },
            duration = "30 m",
            using_requirements = { { "vehicle_wrench_2", 1 } },
        },
        repair = {
            skills = { { "mechanics", 3 } },
            duration = "60 m",
            using_requirements = {
                { "repair_welding_standard", 2 },
                { "soldering_standard", 10 },
                { "repair_welding_alloys", 1 },
                { "vehicle_wrench_2", 1 },
                { "vehicle_screw", 1 },
            },
        },
    },
    breaks_into = {
        { item = "ch_steel_lump", count = { 2, 4 } },
        { item = "ch_steel_chunk", count = { 2, 4 } },
        { item = "scrap", count = { 2, 4 } },
        { item = "e_scrap", count = { 1, 2 } },
        { item = "bearing", charges = { 5, 10 } },
        { item = "cable", count = { 4, 7 } },
    },
    damage_reduction = { all = 32 },
    hardness = 34,
    sub_size = { 4, 4 },
    extend = { flags = { "SELECTABLE_ORIENTATION" } },
}

-- 30 cm weld per quadrant of damage
ccb.content.define_vehicle_part {
    id = "engine_electric_large",
    copy_from = "engine_motor",
    description = ccb.content.text("A heavy-duty electrical motor, capable of propelling a full-size car or SUV through electric power alone, provided you have the battery capacity."),
    item = "motor_large",
    durability = 400,
    power = "150000 W",
    energy_consumption = "163 kW",
    damage_modifier = 80,
    requirements = {
        install = {
            skills = { { "mechanics", 3 } },
            duration = "60 m",
            using_requirements = { { "vehicle_wrench_2", 1 } },
        },
        removal = {
            skills = { { "mechanics", 2 } },
            duration = "30 m",
            using_requirements = { { "vehicle_wrench_2", 1 } },
        },
        repair = {
            skills = { { "mechanics", 4 } },
            duration = "60 m",
            using_requirements = {
                { "repair_welding_standard", 3 },
                { "soldering_standard", 15 },
                { "repair_welding_alloys", 2 },
                { "vehicle_wrench_2", 1 },
                { "vehicle_screw", 1 },
            },
        },
    },
    breaks_into = {
        { item = "ch_steel_lump", count = { 5, 10 } },
        { item = "ch_steel_chunk", count = { 3, 5 } },
        { item = "scrap", count = { 3, 5 } },
        { item = "e_scrap", count = { 3, 5 } },
        { item = "bearing", charges = { 20, 40 } },
        { item = "cable", count = { 5, 15 } },
    },
    damage_reduction = { all = 43 },
    hardness = 38,
    sub_size = { 5, 4 },
    extend = { flags = { "SELECTABLE_ORIENTATION" } },
}

-- 30 cm weld per quadrant of damage
ccb.content.define_vehicle_part {
    id = "engine_electric_enhanced",
    copy_from = "engine_motor",
    description = ccb.content.text("A powerful high-performance electric motor, as found in those consumer electric sports cars with ridiculous, ludicrous, or similarly hyperbolic acceleration options.  It needs a lot of battery power."),
    item = "motor_enhanced",
    durability = 200,
    power = "282000 W",
    energy_consumption = "300 kW",
    damage_modifier = 80,
    requirements = {
        install = {
            skills = { { "mechanics", 4 } },
            duration = "60 m",
            using_requirements = { { "vehicle_wrench_2", 1 } },
        },
        removal = {
            skills = { { "mechanics", 2 } },
            duration = "30 m",
            using_requirements = { { "vehicle_wrench_2", 1 } },
        },
        repair = {
            skills = { { "mechanics", 5 } },
            duration = "60 m",
            using_requirements = {
                { "repair_welding_standard", 3 },
                { "soldering_standard", 18 },
                { "repair_welding_alloys", 3 },
                { "vehicle_wrench_2", 1 },
                { "vehicle_screw", 1 },
            },
        },
    },
    breaks_into = {
        { item = "ch_steel_lump", count = { 10, 15 } },
        { item = "ch_steel_chunk", count = { 3, 5 } },
        { item = "scrap", count = { 3, 5 } },
        { item = "e_scrap", count = { 5, 10 } },
        { item = "bearing", charges = { 20, 50 } },
        { item = "cable", count = { 3, 5 } },
    },
    damage_reduction = { all = 50 },
    hardness = 38,
    sub_size = { 4, 4 },
    extend = { flags = { "SELECTABLE_ORIENTATION" } },
}

-- 3 cm weld per quadrant of damage
ccb.content.define_vehicle_part {
    id = "engine_electric_super",
    copy_from = "engine_motor",
    description = ccb.content.text("A massive and extremely powerful electric motor, delivering high torque at the cost of significant power drain, this would be well suited to an electric racing car."),
    item = "motor_super",
    durability = 400,
    power = "475000 W",
    energy_consumption = "500 kW",
    damage_modifier = 80,
    requirements = {
        install = {
            skills = { { "mechanics", 5 } },
            duration = "60 m",
            using_requirements = { { "vehicle_wrench_2", 1 } },
        },
        removal = {
            skills = { { "mechanics", 3 } },
            duration = "30 m",
            using_requirements = { { "vehicle_wrench_2", 1 } },
        },
        repair = {
            skills = { { "mechanics", 6 } },
            duration = "60 m",
            using_requirements = {
                { "repair_welding_standard", 3 },
                { "soldering_standard", 20 },
                { "repair_welding_alloys", 3 },
                { "vehicle_wrench_2", 1 },
                { "vehicle_screw", 1 },
            },
        },
    },
    breaks_into = {
        { item = "ch_steel_lump", count = { 15, 20 } },
        { item = "ch_steel_chunk", count = { 6, 10 } },
        { item = "scrap", count = { 6, 10 } },
        { item = "e_scrap", count = { 5, 15 } },
        { item = "bearing", charges = { 25, 60 } },
        { item = "cable", count = { 6, 10 } },
    },
    damage_reduction = { all = 60 },
    hardness = 42,
    sub_size = { 5, 5 },
    extend = { flags = { "SELECTABLE_ORIENTATION" } },
}

-- 50 cm weld per quadrant of damage
ccb.content.define_vehicle_part {
    id = "engine_electric_train",
    copy_from = "engine_motor",
    description = ccb.content.text("A 1,300 horsepower 3-phase 60 Hz electric engine.  Normally used in trains."),
    item = "motor_train1300",
    durability = 500,
    power = "1000000 W",
    energy_consumption = "1050 kW",
    damage_modifier = 80,
    requirements = {
        install = {
            skills = { { "mechanics", 8 } },
            duration = "60 m",
            using_requirements = { { "vehicle_wrench_2", 1 } },
        },
        removal = {
            skills = { { "mechanics", 4 } },
            duration = "45 m",
            using_requirements = { { "vehicle_wrench_2", 1 } },
        },
        repair = {
            skills = { { "mechanics", 10 } },
            duration = "60 m",
            using_requirements = {
                { "repair_welding_standard", 5 },
                { "soldering_standard", 30 },
                { "repair_welding_alloys", 5 },
                { "vehicle_wrench_2", 1 },
                { "vehicle_screw", 1 },
            },
        },
    },
    breaks_into = {
        { item = "ch_steel_lump", count = { 60, 80 } },
        { item = "ch_steel_chunk", count = { 24, 40 } },
        { item = "scrap", count = { 24, 40 } },
        { item = "e_scrap", count = { 20, 60 } },
        { item = "bearing", charges = { 100, 240 } },
        { item = "cable", count = { 26, 40 } },
    },
    damage_reduction = { all = 60 },
    hardness = 52,
    sub_size = { 6, 5 },
}
