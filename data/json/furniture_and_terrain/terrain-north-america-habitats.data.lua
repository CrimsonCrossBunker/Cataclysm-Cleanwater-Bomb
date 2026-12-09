local ccb = require("ccb")

ccb.content.define_terrain {
    id = "t_tree_giant_sequoia",
    copy_from = "t_north_america_conifer",
    looks_like = "t_tree_douglas_fir",
    name = ccb.content.text("giant sequoia"),
    description = ccb.content.text("A massive Sierra Nevada conifer with thick reddish bark."),
}

ccb.content.define_terrain {
    id = "t_tree_coast_redwood",
    copy_from = "t_north_america_conifer",
    looks_like = "t_tree_douglas_fir",
    name = ccb.content.text("coast redwood"),
    description = ccb.content.text("A tall redwood with a straight trunk and fern-covered ground around it."),
}

ccb.content.define_terrain {
    id = "t_tree_atlantic_white_cedar",
    copy_from = "t_north_america_conifer",
    looks_like = "t_tree_western_redcedar",
    name = ccb.content.text("Atlantic white cedar"),
    description = ccb.content.text("An evergreen with scaly foliage, growing in wet coastal peat."),
}

ccb.content.define_terrain {
    id = "t_tree_red_maple",
    copy_from = "t_north_america_tree",
    looks_like = "t_tree_maple",
    name = ccb.content.text("red maple"),
    description = ccb.content.text("A red maple growing in the waterlogged soil of an eastern swamp."),
}

ccb.content.define_terrain {
    id = "t_tree_joshua_tree",
    copy_from = "t_north_america_tree",
    looks_like = "t_tree",
    name = ccb.content.text("Joshua tree"),
    description = ccb.content.text("A branching yucca with tufts of spiny leaves."),
}

ccb.content.define_terrain {
    id = "t_tree_pond_pine",
    copy_from = "t_north_america_conifer",
    looks_like = "t_tree_pine",
    name = ccb.content.text("pond pine"),
    description = ccb.content.text("An irregular pine with persistent cones, rooted in acidic wet soil."),
}

ccb.content.define_terrain {
    id = "t_tree_oyamel",
    copy_from = "t_north_america_conifer",
    looks_like = "t_tree_subalpine_fir",
    name = ccb.content.text("oyamel fir"),
    description = ccb.content.text("A tall Mexican fir with flat needles and upright cones."),
}

ccb.content.define_terrain {
    id = "t_tree_hartweg_pine",
    copy_from = "t_north_america_conifer",
    looks_like = "t_tree_pine",
    name = ccb.content.text("Hartweg's pine"),
    description = ccb.content.text("A high mountain pine with needles bundled on its rough branches."),
}

ccb.content.define_terrain {
    id = "t_tree_mexican_sweetgum",
    copy_from = "t_north_america_tree",
    looks_like = "t_tree",
    name = ccb.content.text("Mexican sweetgum"),
    description = ccb.content.text("A tall broadleaf tree with star-shaped leaves in the mountain mist."),
}

ccb.content.define_terrain {
    id = "t_shrub_arctic_heather",
    copy_from = "t_north_america_shrub",
    looks_like = "t_shrub",
    name = ccb.content.text("Arctic bell-heather"),
    description = ccb.content.text("A low mat of evergreen foliage and tiny bell-shaped flowers."),
}

ccb.content.define_terrain {
    id = "t_shrub_zacaton",
    copy_from = "t_north_america_shrub",
    looks_like = "t_grass_tall",
    name = ccb.content.text("zacaton tussock"),
    description = ccb.content.text("A dense tuft of wiry grass growing near the mountain treeline."),
}

ccb.content.define_terrain {
    id = "t_shrub_sawgrass",
    copy_from = "t_north_america_shrub",
    looks_like = "t_grass_tall",
    name = ccb.content.text("sawgrass clump"),
    description = ccb.content.text("A tall sedge with rough-edged leaves in shallow marshes."),
}

ccb.content.define_terrain {
    id = "t_shrub_cloudberry",
    copy_from = "t_north_america_shrub",
    looks_like = "t_shrub",
    transforms_into = "t_shrub_cloudberry_harvested",
    builtin_examine = "harvest_ter_nectar",
    name = ccb.content.text("cloudberry patch"),
    description = ccb.content.text("A low patch of cloudberry plants."),
    fruit_climate = {
        harvest = "atlas_cloudberry_harvest",
        bearing_days = 25,
        growth = {
            base_c = 3,
            optimum_c = 17,
            min_c = -7,
            max_c = 31,
            degree_days = 390,
            water_mm = 145,
            water_peak = 0.5,
            growing_days = 62,
        },
    },
}

ccb.content.define_terrain {
    id = "t_shrub_cloudberry_harvested",
    copy_from = "t_shrub_cloudberry",
    looks_like = "t_shrub_cloudberry",
    transforms_into = "t_shrub_cloudberry",
    builtin_examine = "harvested_plant",
    extend = { flags = { "HARVESTED" } },
}

ccb.content.define_terrain {
    id = "t_shrub_lingonberry",
    copy_from = "t_north_america_shrub",
    looks_like = "t_shrub",
    transforms_into = "t_shrub_lingonberry_harvested",
    builtin_examine = "harvest_ter_nectar",
    name = ccb.content.text("lingonberry patch"),
    description = ccb.content.text("A low patch of lingonberry plants."),
    fruit_climate = {
        harvest = "atlas_lingonberry_harvest",
        bearing_days = 35,
        growth = {
            base_c = 3.5,
            optimum_c = 19,
            min_c = -6,
            max_c = 32,
            degree_days = 440,
            water_mm = 155,
            water_peak = 0.52,
            growing_days = 70,
        },
    },
}

ccb.content.define_terrain {
    id = "t_shrub_lingonberry_harvested",
    copy_from = "t_shrub_lingonberry",
    looks_like = "t_shrub_lingonberry",
    transforms_into = "t_shrub_lingonberry",
    builtin_examine = "harvested_plant",
    extend = { flags = { "HARVESTED" } },
}
