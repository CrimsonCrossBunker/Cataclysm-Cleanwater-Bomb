local ccb = require("ccb")

ccb.content.define_overmap_terrain {
    id = "na_biome_shield_bog",
    copy_from = "forest_water",
    looks_like = "forest_water",
    symbol = "F",
    color = "cyan",
    mapgen = {
        { builtin = "forest" },
    },
    name = ccb.content.text("black spruce bog"),
}

ccb.content.define_overmap_terrain {
    id = "na_biome_shield_fen",
    copy_from = "forest_water",
    looks_like = "forest_water",
    symbol = "F",
    color = "cyan",
    mapgen = {
        { builtin = "forest" },
    },
    name = ccb.content.text("tamarack and sedge fen"),
}

ccb.content.define_overmap_terrain {
    id = "na_biome_shield_swamp",
    copy_from = "forest_water",
    looks_like = "forest_water",
    symbol = "F",
    color = "cyan",
    mapgen = {
        { builtin = "forest" },
    },
    name = ccb.content.text("Shield wooded swamp"),
}

ccb.content.define_overmap_terrain {
    id = "na_biome_shield_marsh",
    copy_from = "forest_water",
    looks_like = "forest_water",
    symbol = "F",
    color = "cyan",
    mapgen = {
        { builtin = "forest" },
    },
    name = ccb.content.text("Shield sedge marsh"),
}

ccb.content.define_overmap_terrain {
    id = "na_biome_shield_lichen",
    copy_from = "forest",
    looks_like = "forest",
    symbol = "F",
    color = "green",
    mapgen = {
        { builtin = "forest" },
    },
    name = ccb.content.text("Taiga Shield lichen woodland"),
}

ccb.content.define_overmap_terrain {
    id = "na_biome_shield_rock_pine",
    copy_from = "forest",
    looks_like = "forest",
    symbol = "F",
    color = "green",
    mapgen = {
        { builtin = "forest" },
    },
    name = ccb.content.text("Shield jack pine rock woodland"),
}
