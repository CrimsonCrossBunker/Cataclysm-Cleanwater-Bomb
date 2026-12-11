local ccb = require("ccb")

ccb.content.define_vehicle_part {
    id = "frunk",
    copy_from = "hood",
    looks_like = "hood",
    size = "75 L",
    categories = { "cargo", "hull" },
    extend = { flags = { "CARGO", "LOCKABLE_CARGO", "COVERED" } },
    delete = { flags = { "ENGINE_HOOD" } },
    name = ccb.content.text("front trunk"),
    description = ccb.content.text("An enclosed front luggage compartment with a hinged lid.  It uses the same locks and cargo access as a rear trunk, with a hood-shaped exterior."),
}

ccb.content.define_vehicle_part {
    id = "hdfrunk",
    copy_from = "hdhood",
    looks_like = "hdhood",
    size = "75 L",
    categories = { "cargo", "hull" },
    extend = { flags = { "CARGO", "LOCKABLE_CARGO", "COVERED" } },
    delete = { flags = { "ENGINE_HOOD" } },
    name = ccb.content.text("heavy-duty front trunk"),
    description = ccb.content.text("An enclosed front luggage compartment with a reinforced hinged lid.  It uses the same locks and cargo access as a rear trunk, with a hood-shaped exterior."),
}

ccb.content.define_vehicle_part {
    id = "xlfrunk",
    copy_from = "xlhood",
    looks_like = "xlhood",
    size = "50 L",
    categories = { "cargo", "hull" },
    extend = { flags = { "CARGO", "LOCKABLE_CARGO", "COVERED" } },
    delete = { flags = { "ENGINE_HOOD" } },
    name = ccb.content.text("extra-light front trunk"),
    description = ccb.content.text("An enclosed front luggage compartment with a lightweight hinged lid.  It uses the same locks and cargo access as a rear trunk, with a hood-shaped exterior."),
}
