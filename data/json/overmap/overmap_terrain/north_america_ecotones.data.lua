local ccb = require("ccb")

ccb.content.define_overmap_terrain {
    id = "na_biome_aspen_parkland",
    copy_from = "field",
    looks_like = "forest",
    name = ccb.content.text("aspen parkland"),
    symbol = "f",
    color = "light_green",
}

ccb.content.define_overmap_terrain {
    id = "na_biome_longleaf_savanna",
    copy_from = "field",
    looks_like = "forest",
    name = ccb.content.text("longleaf pine savanna"),
    symbol = "f",
    color = "green",
}

ccb.content.define_overmap_terrain {
    id = "na_biome_inland_larch",
    copy_from = "forest",
    looks_like = "forest",
    name = ccb.content.text("inland larch mixed forest"),
    mapgen = {
        { builtin = "forest" },
    },
}

ccb.content.define_overmap_terrain {
    id = "na_biome_madrean_pinyon",
    copy_from = "forest",
    looks_like = "forest",
    name = ccb.content.text("Madrean pinyon-juniper woodland"),
    mapgen = {
        { builtin = "forest" },
    },
}

ccb.content.define_overmap_terrain {
    id = "na_biome_eastern_mesic",
    copy_from = "forest",
    looks_like = "forest",
    name = ccb.content.text("eastern mesic fruit woodland"),
    mapgen = {
        { builtin = "forest" },
    },
}
