local ccb = require("ccb")

ccb.content.define_harvest {
    id = "atlas_serviceberry_harvest",
    drops = {
        { output = "atlas_saskatoon", base_quantity = { 2, 5 } },
    },
}

ccb.content.define_harvest {
    id = "atlas_pawpaw_harvest",
    drops = {
        { output = "atlas_pawpaw", base_quantity = { 2, 5 } },
    },
}

ccb.content.define_harvest {
    id = "atlas_persimmon_harvest",
    drops = {
        { output = "atlas_persimmon", base_quantity = { 3, 7 } },
    },
}

ccb.content.define_harvest {
    id = "atlas_pinyon_harvest",
    drops = {
        { output = "pine_nuts", base_quantity = { 2, 6 } },
    },
}
