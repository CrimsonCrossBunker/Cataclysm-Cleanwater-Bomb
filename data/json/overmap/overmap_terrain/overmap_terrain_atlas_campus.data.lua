local ccb = require("ccb")

ccb.content.define_overmap_terrain {
    id = "atlas_campus_dorm",
    looks_like = "apartments_mod_tower_000",
    symbol = "U",
    color = "light_blue",
    see_cost = "high",
    travel_cost = "structure",
    name = ccb.content.text("university residence hall"),
}

ccb.content.define_overmap_terrain {
    id = "atlas_campus_dorm_roof",
    copy_from = "atlas_campus_dorm",
    name = ccb.content.text("university residence hall roof"),
}

ccb.content.define_overmap_terrain {
    id = "atlas_campus_quad",
    looks_like = "park",
    symbol = "U",
    color = "green",
    see_cost = "medium",
    flags = { "NO_ROTATE" },
    name = ccb.content.text("university quadrangle"),
}

ccb.content.define_overmap_terrain {
    id = "atlas_campus_dorm_court",
    copy_from = "atlas_campus_quad",
    looks_like = "park",
    name = ccb.content.text("university residence courtyard"),
}

ccb.content.define_overmap_terrain {
    id = "atlas_campus_gate",
    copy_from = "atlas_campus_quad",
    looks_like = "park",
    name = ccb.content.text("university campus gate"),
}

ccb.content.define_overmap_terrain {
    id = "atlas_campus_perimeter",
    copy_from = "atlas_campus_quad",
    looks_like = "park",
    travel_cost = "structure",
    name = ccb.content.text("university perimeter wall"),
}
