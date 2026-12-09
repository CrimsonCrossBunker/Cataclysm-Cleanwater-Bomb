local ccb = require("ccb")

ccb.content.define_overmap_terrain {
    id = "na_biome_sequoia",
    copy_from = "forest_thick",
    looks_like = "forest_thick",
    symbol = "F",
    color = "green",
    mapgen = {
        { builtin = "forest" },
    },
    name = ccb.content.text("giant sequoia grove"),
}

ccb.content.define_overmap_terrain {
    id = "na_biome_redwood",
    copy_from = "forest_thick",
    looks_like = "forest_thick",
    symbol = "F",
    color = "green",
    mapgen = {
        { builtin = "forest" },
    },
    name = ccb.content.text("coast redwood forest"),
}

ccb.content.define_overmap_terrain {
    id = "na_biome_dismal_swamp",
    copy_from = "forest_water",
    looks_like = "forest_water",
    symbol = "F",
    color = "cyan",
    mapgen = {
        { builtin = "forest" },
    },
    name = ccb.content.text("Great Dismal Swamp peat forest"),
}

ccb.content.define_overmap_terrain {
    id = "na_biome_canyon",
    copy_from = "field",
    looks_like = "field",
    symbol = "^",
    color = "light_red",
    name = ccb.content.text("Grand Canyon dry canyonland"),
}

ccb.content.define_overmap_terrain {
    id = "na_biome_canyon_rim",
    copy_from = "forest",
    looks_like = "forest",
    symbol = "F",
    color = "light_green",
    mapgen = {
        { builtin = "forest" },
    },
    name = ccb.content.text("Grand Canyon rim woodland"),
}

ccb.content.define_overmap_terrain {
    id = "na_biome_badlands",
    copy_from = "field",
    looks_like = "field",
    symbol = "^",
    color = "brown",
    name = ccb.content.text("eroded badlands"),
}

ccb.content.define_overmap_terrain {
    id = "na_biome_tundra",
    copy_from = "field",
    looks_like = "field",
    symbol = ".",
    color = "light_cyan",
    name = ccb.content.text("Arctic tundra"),
}

ccb.content.define_overmap_terrain {
    id = "na_biome_peatland",
    copy_from = "forest_water",
    looks_like = "forest_water",
    symbol = "F",
    color = "cyan",
    mapgen = {
        { builtin = "forest" },
    },
    name = ccb.content.text("Hudson Bay peatland"),
}

ccb.content.define_overmap_terrain {
    id = "na_biome_zacaton",
    copy_from = "field",
    looks_like = "field",
    symbol = "^",
    color = "yellow",
    name = ccb.content.text("Mexican high mountain zacaton grassland"),
}

ccb.content.define_overmap_terrain {
    id = "na_biome_mexican_treeline",
    copy_from = "forest",
    looks_like = "forest",
    symbol = "F",
    color = "light_green",
    mapgen = {
        { builtin = "forest" },
    },
    name = ccb.content.text("Hartweg's pine treeline"),
}

ccb.content.define_overmap_terrain {
    id = "na_biome_alpine",
    copy_from = "field",
    looks_like = "field",
    symbol = "^",
    color = "light_gray",
    name = ccb.content.text("alpine fellfield"),
}

ccb.content.define_overmap_terrain {
    id = "na_biome_subalpine",
    copy_from = "forest",
    looks_like = "forest",
    symbol = "F",
    color = "light_green",
    mapgen = {
        { builtin = "forest" },
    },
    name = ccb.content.text("subalpine woodland and meadow"),
}

ccb.content.define_overmap_terrain {
    id = "na_biome_pacific_rainforest",
    copy_from = "forest_thick",
    looks_like = "forest_thick",
    symbol = "F",
    color = "green",
    mapgen = {
        { builtin = "forest" },
    },
    name = ccb.content.text("Pacific temperate rainforest"),
}

ccb.content.define_overmap_terrain {
    id = "na_biome_mojave",
    copy_from = "field",
    looks_like = "field",
    symbol = ".",
    color = "yellow",
    name = ccb.content.text("Mojave Desert scrub"),
}

ccb.content.define_overmap_terrain {
    id = "na_biome_sonoran",
    copy_from = "field",
    looks_like = "field",
    symbol = ".",
    color = "yellow",
    name = ccb.content.text("Sonoran cactus scrub"),
}

ccb.content.define_overmap_terrain {
    id = "na_biome_chihuahuan",
    copy_from = "field",
    looks_like = "field",
    symbol = ".",
    color = "brown",
    name = ccb.content.text("Chihuahuan desert grass and scrub"),
}

ccb.content.define_overmap_terrain {
    id = "na_biome_great_basin",
    copy_from = "field",
    looks_like = "field",
    symbol = ".",
    color = "brown",
    name = ccb.content.text("Great Basin sagebrush steppe"),
}

ccb.content.define_overmap_terrain {
    id = "na_biome_chaparral",
    copy_from = "field",
    looks_like = "field",
    symbol = ".",
    color = "light_green",
    name = ccb.content.text("California chaparral"),
}

ccb.content.define_overmap_terrain {
    id = "na_biome_pocosin",
    copy_from = "forest_water",
    looks_like = "forest_water",
    symbol = "F",
    color = "cyan",
    mapgen = {
        { builtin = "forest" },
    },
    name = ccb.content.text("Atlantic Coastal Plain pocosin"),
}

ccb.content.define_overmap_terrain {
    id = "na_biome_oyamel",
    copy_from = "forest_thick",
    looks_like = "forest_thick",
    symbol = "F",
    color = "green",
    mapgen = {
        { builtin = "forest" },
    },
    name = ccb.content.text("oyamel fir forest"),
}

ccb.content.define_overmap_terrain {
    id = "na_biome_cloud_forest",
    copy_from = "forest_thick",
    looks_like = "forest_thick",
    symbol = "F",
    color = "green",
    mapgen = {
        { builtin = "forest" },
    },
    name = ccb.content.text("Mexican montane cloud forest"),
}

ccb.content.define_overmap_terrain {
    id = "na_biome_sawgrass",
    copy_from = "forest_water",
    looks_like = "forest_water",
    symbol = "~",
    color = "cyan",
    mapgen = {
        { builtin = "forest" },
    },
    name = ccb.content.text("Everglades sawgrass marsh"),
}
