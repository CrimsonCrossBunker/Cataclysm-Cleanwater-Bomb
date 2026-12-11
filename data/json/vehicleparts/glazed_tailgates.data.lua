local ccb = require("ccb")

ccb.content.define_vehicle_part {
    id = "door_trunk_glass",
    copy_from = "door_trunk",
    name = ccb.content.text("glazed tailgate"),
    description = ccb.content.text("A rear luggage-compartment door with a glass window.  It has the footprint, locks and opening behavior of a trunk door."),
    item = "door_trunk_glass",
    looks_like = "hatchback_trunk",
    extend = { flags = { "WINDOW", "WINDSHIELD" } },
}

ccb.content.define_vehicle_part {
    id = "hddoor_trunk_glass",
    copy_from = "hddoor_trunk",
    name = ccb.content.text("heavy-duty glazed tailgate"),
    description = ccb.content.text("A rear luggage-compartment door with a glass window.  It has the footprint, locks and opening behavior of a trunk door."),
    item = "hddoor_trunk_glass",
    looks_like = "hatchback_trunk",
    extend = { flags = { "WINDOW", "WINDSHIELD" } },
}
