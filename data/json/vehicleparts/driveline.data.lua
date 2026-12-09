local ccb = require("ccb")

ccb.content.define_vehicle_part {
    abstract = "vehicle_driveline_component",
    copy_from = "vehicle_transmission",
    delete = { flags = { "TRANSMISSION" } },
}

ccb.content.define_vehicle_part {
    id = "gear_shifter",
    copy_from = "vehicle_driveline_component",
    name = ccb.content.text("floor gear selector"),
    description = ccb.content.text("A floor-mounted selector and linkage for changing transmission gears."),
    item = "gear_shifter",
    looks_like = "controls",
    location = "gear_selector",
    sub_size = { 2, 2 },
    extend = { flags = { "GEAR_SELECTOR" } },
}

ccb.content.define_vehicle_part {
    id = "gear_shifter_column",
    copy_from = "vehicle_driveline_component",
    name = ccb.content.text("column gear selector"),
    description = ccb.content.text("A selector mounted on the steering column, as found in some older vehicles."),
    item = "gear_shifter_column",
    looks_like = "controls",
    location = "gear_selector",
    sub_size = { 2, 2 },
    extend = { flags = { "GEAR_SELECTOR", "COLUMN_GEAR_SELECTOR" } },
}

ccb.content.define_vehicle_part {
    id = "axle_differential",
    copy_from = "vehicle_driveline_component",
    name = ccb.content.text("axle differential and half-shafts"),
    description = ccb.content.text("A differential and axle shafts connecting both wheels on one axle.  Mount it on the same fore-aft line as the wheels."),
    item = "axle_differential",
    looks_like = "wheel_mount_medium",
    location = "differential",
    sub_size = { 4, 2 },
    extend = { flags = { "DRIVE_DIFFERENTIAL" } },
}

ccb.content.define_vehicle_part {
    id = "drive_shaft",
    copy_from = "vehicle_driveline_component",
    name = ccb.content.text("propeller shaft"),
    description = ccb.content.text("A propeller shaft and universal joints transmitting torque to an axle away from the engine."),
    item = "drive_shaft",
    looks_like = "muffler",
    location = "drive_shaft",
    sub_size = { 4, 2 },
    extend = { flags = { "DRIVE_SHAFT" } },
}

ccb.content.define_vehicle_part {
    id = "transfer_case",
    copy_from = "vehicle_driveline_component",
    name = ccb.content.text("transfer case and power take-off"),
    description = ccb.content.text("A torque-distribution unit for driving multiple axles or routing a transverse power unit to a remote axle."),
    item = "transfer_case",
    looks_like = "alternator_car",
    location = "transfer_case",
    sub_size = { 4, 2 },
    extend = { flags = { "TRANSFER_CASE" } },
}
