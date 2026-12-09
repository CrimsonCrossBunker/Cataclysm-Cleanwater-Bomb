local ccb = require("ccb")

ccb.content.define_vehicle_part {
    id = "atlas_split_hvac_indoor",
    item = "atlas_split_hvac_indoor",
    location = "structure",
    color = "light_cyan",
    epower = "-1500 W",
    durability = 150,
    hardness = 16,
    sub_size = { 3, 4 },
    categories = { "utility" },
    flags = { "APPLIANCE", "ENABLED_DRAINS_EPOWER", "SPLIT_HVAC_INDOOR" },
    breaks_into = {
        { item = "scrap", count = { 2, 4 } },
        { item = "cable", count = { 2, 5 } },
    },
    name = ccb.content.text("split air conditioner indoor unit"),
    description = ccb.content.text("A wall-mounted indoor head.  Deploy it in a room, connect a matching outdoor unit with pipe or hose, and use a remote to set the thermostat."),
    variants = {
        { symbols = ";", broken_symbols = ":" },
    },
    requirements = {
        install = {
            skills = {
                { "mechanics", 1 },
                { "electronics", 1 },
            },
            duration = "15 m",
            using_requirements = {
                { "vehicle_screw", 1 },
            },
        },
        removal = {
            duration = "6 m",
            using_requirements = {
                { "vehicle_screw", 1 },
            },
        },
    },
}

ccb.content.define_vehicle_part {
    id = "atlas_split_hvac_outdoor",
    item = "atlas_split_hvac_outdoor",
    location = "structure",
    color = "light_gray",
    looks_like = "f_air_conditioner",
    epower = "-1500 W",
    durability = 150,
    hardness = 22,
    sub_size = { 3, 4 },
    categories = { "utility" },
    flags = { "APPLIANCE", "ENABLED_DRAINS_EPOWER", "SPLIT_HVAC_OUTDOOR" },
    breaks_into = {
        { item = "scrap", count = { 2, 4 } },
        { item = "cable", count = { 2, 5 } },
    },
    name = ccb.content.text("split air conditioner outdoor unit"),
    description = ccb.content.text("A compressor and heat exchanger.  Place it outdoors and connect it to a power grid and an indoor head."),
    variants = {
        { symbols = ";", broken_symbols = ":" },
    },
    requirements = {
        install = {
            skills = {
                { "mechanics", 1 },
                { "electronics", 1 },
            },
            duration = "15 m",
            using_requirements = {
                { "vehicle_screw", 1 },
            },
        },
        removal = {
            duration = "6 m",
            using_requirements = {
                { "vehicle_screw", 1 },
            },
        },
    },
}

ccb.content.define_vehicle_part {
    id = "atlas_hydronic_boiler",
    item = "atlas_hydronic_boiler",
    location = "structure",
    color = "red",
    durability = 150,
    hardness = 24,
    sub_size = { 4, 4 },
    categories = { "utility" },
    flags = { "APPLIANCE", "HYDRONIC_BOILER" },
    breaks_into = {
        { item = "scrap", count = { 2, 4 } },
        { item = "cable", count = { 2, 5 } },
    },
    name = ccb.content.text("electric hot-water boiler"),
    description = ccb.content.text("A forty-litre boiler with circulating heat and water boiling modes.  Connect it to a power source, fill it with water, and pipe it to radiators."),
    variants = {
        { symbols = ";", broken_symbols = ":" },
    },
    requirements = {
        install = {
            skills = {
                { "mechanics", 1 },
                { "electronics", 1 },
            },
            duration = "15 m",
            using_requirements = {
                { "vehicle_screw", 1 },
            },
        },
        removal = {
            duration = "6 m",
            using_requirements = {
                { "vehicle_screw", 1 },
            },
        },
    },
}

ccb.content.define_vehicle_part {
    id = "atlas_wood_hydronic_boiler",
    copy_from = "atlas_hydronic_boiler",
    item = "atlas_wood_hydronic_boiler",
    looks_like = "f_woodstove",
    hardness = 24,
    sub_size = { 4, 4 },
    extend = { flags = { "NO_POWER_CONNECTION" } },
    breaks_into = {
        { item = "scrap", count = { 3, 6 } },
        { item = "pipe", count = { 1, 2 } },
    },
    name = ccb.content.text("wood stove with a water boiler"),
    description = ccb.content.text("A wood stove fitted with a forty-litre water tank.  A lit fire warms the room and can boil the water.  A connected radiator loop carries heat from the tank."),
    requirements = {
        removal = {
            duration = "6 m",
            using_requirements = {
                { "vehicle_wrench_1", 1 },
            },
        },
    },
}

ccb.content.define_vehicle_part {
    id = "ap_household_water_heater",
    copy_from = "atlas_hydronic_boiler",
    item = "household_water_heater",
    hardness = 22,
    sub_size = { 4, 4 },
    name = ccb.content.text("household water heater"),
    description = ccb.content.text("A 100-litre electric water heater with fittings for a hot-water radiator loop."),
}

ccb.content.define_vehicle_part {
    id = "ap_household_water_heater_family",
    copy_from = "ap_household_water_heater",
    item = "household_water_heater_family",
    hardness = 24,
    sub_size = { 5, 4 },
    name = ccb.content.text("family–sized household water heater"),
    description = ccb.content.text("A 200-litre electric water heater with fittings for a hot-water radiator loop."),
}

ccb.content.define_vehicle_part {
    id = "atlas_hydronic_radiator",
    item = "atlas_hydronic_radiator",
    location = "structure",
    color = "light_red",
    durability = 150,
    hardness = 18,
    sub_size = { 2, 4 },
    categories = { "utility" },
    flags = { "APPLIANCE", "HYDRONIC_RADIATOR", "NO_POWER_CONNECTION" },
    breaks_into = {
        { item = "scrap", count = { 2, 4 } },
        { item = "cable", count = { 2, 5 } },
    },
    name = ccb.content.text("hot-water radiator"),
    description = ccb.content.text("A metal panel that warms an enclosed room when piped to a hot-water boiler."),
    variants = {
        { symbols = ";", broken_symbols = ":" },
    },
    requirements = {
        install = {
            skills = {
                { "mechanics", 1 },
                { "electronics", 1 },
            },
            duration = "15 m",
            using_requirements = {
                { "vehicle_screw", 1 },
            },
        },
        removal = {
            duration = "6 m",
            using_requirements = {
                { "vehicle_screw", 1 },
            },
        },
    },
}

ccb.content.define_vehicle_part {
    id = "atlas_cabin_hvac",
    item = "atlas_cabin_hvac",
    location = "",
    color = "light_cyan",
    durability = 150,
    hardness = 18,
    sub_size = { 3, 4 },
    categories = { "utility" },
    flags = { "CABIN_HVAC" },
    breaks_into = {
        { item = "scrap", count = { 2, 4 } },
        { item = "cable", count = { 2, 5 } },
    },
    name = ccb.content.text("compact vehicle climate control unit"),
    description = ccb.content.text("A compact compressor, blower and heater for an enclosed vehicle.  Use the vehicle controls to set it."),
    variants = {
        { symbols = ";", broken_symbols = ":" },
    },
    requirements = {
        install = {
            skills = {
                { "mechanics", 1 },
                { "electronics", 1 },
            },
            duration = "15 m",
            using_requirements = {
                { "vehicle_screw", 1 },
            },
        },
        removal = {
            duration = "6 m",
            using_requirements = {
                { "vehicle_screw", 1 },
            },
        },
    },
}
