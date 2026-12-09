local ccb = require("ccb")

ccb.content.define_item {
    id = "gear_shifter",
    name = ccb.content.text("floor gear selector"),
    description = ccb.content.text("A floor-mounted selector and linkage for changing transmission gears."),
    copy_from = "road_transmission",
    looks_like = "vehicle_controls",
    mass = "1 kg",
    volume = "750 ml",
    price = "300 USD",
}

ccb.content.define_item {
    id = "gear_shifter_column",
    name = ccb.content.text("column gear selector"),
    description = ccb.content.text("A selector mounted on the steering column, as found in some older vehicles."),
    copy_from = "road_transmission",
    looks_like = "vehicle_controls",
    mass = "900 g",
    volume = "600 ml",
    price = "300 USD",
}

ccb.content.define_item {
    id = "axle_differential",
    name = ccb.content.plural_text("axle differential and half-shafts", "axle differentials and half-shafts"),
    description = ccb.content.text("A differential and axle shafts connecting both wheels on one axle.  Mount it on the same fore-aft line as the wheels."),
    copy_from = "road_transmission",
    looks_like = "wheel_mount_medium",
    mass = "28 kg",
    volume = "12 L",
    price = "300 USD",
}

ccb.content.define_item {
    id = "drive_shaft",
    name = ccb.content.text("propeller shaft"),
    description = ccb.content.text("A propeller shaft and universal joints transmitting torque to an axle away from the engine."),
    copy_from = "road_transmission",
    looks_like = "muffler",
    mass = "10 kg",
    volume = "10 L",
    price = "300 USD",
}

ccb.content.define_item {
    id = "transfer_case",
    name = ccb.content.text("transfer case and power take-off"),
    description = ccb.content.text("A torque-distribution unit for driving multiple axles or routing a transverse power unit to a remote axle."),
    copy_from = "road_transmission",
    looks_like = "alternator_car",
    mass = "25 kg",
    volume = "15 L",
    price = "300 USD",
}
