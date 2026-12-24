local ccb = require("ccb")

ccb.content.define_terrain {
    id = "t_atlas_bare_rock",
    copy_from = "t_rock_floor_no_roof",
    flags = { "TRANSPARENT", "FLAT" },
}

ccb.content.define_terrain {
    id = "t_atlas_lichen_rock",
    copy_from = "t_atlas_bare_rock",
    name = ccb.content.text("lichen-covered bedrock"),
    description = ccb.content.text("Exposed bedrock with a thin crust of lichens. There is little soil between its cracks."),
    looks_like = "t_moss",
    color = "light_gray",
}
