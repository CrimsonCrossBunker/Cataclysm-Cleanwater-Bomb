local ccb = require("ccb")

ccb.content.define_terrain {
    id = "t_tree_quaking_aspen",
    copy_from = "t_north_america_tree",
    looks_like = "t_tree_birch",
    name = ccb.content.text("quaking aspen"),
    description = ccb.content.text("A pale-barked Populus tremuloides with flattened leaf stalks that let its leaves tremble in a light breeze.  Aspens often form groves of connected stems."),
}

ccb.content.define_terrain {
    id = "t_tree_western_larch",
    copy_from = "t_north_america_tree",
    looks_like = "t_tree_tamarack",
    name = ccb.content.text("western larch"),
    description = ccb.content.text("Larix occidentalis, a tall inland mountain conifer with thick furrowed bark.  Its soft needles turn golden and fall each autumn."),
}

ccb.content.define_terrain {
    id = "t_tree_alligator_juniper",
    copy_from = "t_north_america_conifer",
    looks_like = "t_tree_juniper",
    name = ccb.content.text("alligator juniper"),
    description = ccb.content.text("Juniperus deppeana, an evergreen of the southwestern and Mexican highlands.  Its bark is divided into rough rectangular plates."),
}

ccb.content.define_terrain {
    id = "t_shrub_wiregrass",
    copy_from = "t_grass_tall",
    looks_like = "t_grass_tall",
    name = ccb.content.text("wiregrass tussock"),
    description = ccb.content.text("A dense tuft of wiry Aristida grass beneath the open pine canopy.  Frequent surface fires help maintain this grassy savanna."),
}

ccb.content.define_terrain {
    id = "t_shrub_serviceberry",
    copy_from = "t_north_america_shrub",
    looks_like = "t_shrub_blueberry",
    name = ccb.content.text("Saskatoon serviceberry"),
    description = ccb.content.text("Amelanchier alnifolia, a shrub with rounded leaves and clusters of purple fruit in early summer."),
    transforms_into = "t_shrub_serviceberry_harvested",
    builtin_examine = "harvest_ter_nectar",
    fruit_climate = {
        harvest = "atlas_serviceberry_harvest",
        growth = {
            base_c = 5,
            optimum_c = 22,
            min_c = -4,
            max_c = 36,
            degree_days = 700,
            water_mm = 160,
            growing_days = 95,
            water_peak = 0.5,
        },
        bearing_days = 30,
    },
}

ccb.content.define_terrain {
    id = "t_shrub_serviceberry_harvested",
    copy_from = "t_shrub_serviceberry",
    looks_like = "t_shrub_blueberry_harvested",
    extend = { flags = { "HARVESTED" } },
    transforms_into = "t_shrub_serviceberry",
    builtin_examine = "harvested_plant",
}

ccb.content.define_terrain {
    id = "t_tree_pawpaw",
    copy_from = "t_north_america_tree",
    looks_like = "t_tree_apple",
    name = ccb.content.text("pawpaw tree"),
    description = ccb.content.text("Asimina triloba, a small understory tree with large drooping leaves.  Its green fruits hold custard-like pulp around large dark seeds."),
    transforms_into = "t_tree_pawpaw_harvested",
    builtin_examine = "harvest_ter_nectar",
    fruit_climate = {
        harvest = "atlas_pawpaw_harvest",
        growth = {
            base_c = 7,
            optimum_c = 25,
            min_c = -1,
            max_c = 38,
            degree_days = 1700,
            water_mm = 300,
            growing_days = 155,
            water_peak = 0.65,
        },
        bearing_days = 25,
    },
}

ccb.content.define_terrain {
    id = "t_tree_pawpaw_harvested",
    copy_from = "t_tree_pawpaw",
    looks_like = "t_tree_apple_harvested",
    extend = { flags = { "HARVESTED" } },
    transforms_into = "t_tree_pawpaw",
    builtin_examine = "harvested_plant",
}

ccb.content.define_terrain {
    id = "t_tree_american_persimmon",
    copy_from = "t_north_america_tree",
    looks_like = "t_tree_apple",
    name = ccb.content.text("American persimmon tree"),
    description = ccb.content.text("Diospyros virginiana, an eastern tree with dark blocky bark.  Its small orange fruits become sweet when fully soft and ripe."),
    transforms_into = "t_tree_american_persimmon_harvested",
    builtin_examine = "harvest_ter_nectar",
    fruit_climate = {
        harvest = "atlas_persimmon_harvest",
        growth = {
            base_c = 6,
            optimum_c = 26,
            min_c = -2,
            max_c = 40,
            degree_days = 1900,
            water_mm = 260,
            growing_days = 180,
            water_peak = 0.65,
        },
        bearing_days = 45,
    },
}

ccb.content.define_terrain {
    id = "t_tree_american_persimmon_harvested",
    copy_from = "t_tree_american_persimmon",
    looks_like = "t_tree_apple_harvested",
    extend = { flags = { "HARVESTED" } },
    transforms_into = "t_tree_american_persimmon",
    builtin_examine = "harvested_plant",
}

ccb.content.define_terrain {
    id = "t_tree_mexican_pinyon_harvested",
    copy_from = "t_tree_mexican_pinyon",
    looks_like = "t_tree_pine",
    extend = { flags = { "HARVESTED" } },
    transforms_into = "t_tree_mexican_pinyon",
    builtin_examine = "harvested_plant",
}
