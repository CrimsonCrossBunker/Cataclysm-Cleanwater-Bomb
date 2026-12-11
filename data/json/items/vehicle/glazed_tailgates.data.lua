local ccb = require("ccb")

ccb.content.define_item {
    id = "door_trunk_glass",
    name = ccb.content.text("glazed tailgate"),
    description = ccb.content.text("A rear luggage-compartment door with a fixed glass window."),
    copy_from = "road_transmission",
    looks_like = "glass_sheet",
    mass = "12 kg",
    volume = "20 L",
    materials = { "steel", "glass" },
}

ccb.content.define_item {
    id = "hddoor_trunk_glass",
    name = ccb.content.text("heavy-duty glazed tailgate"),
    description = ccb.content.text("A rear luggage-compartment door with a fixed glass window."),
    copy_from = "road_transmission",
    looks_like = "glass_sheet",
    mass = "20 kg",
    volume = "20 L",
    materials = { "steel", "glass" },
}
