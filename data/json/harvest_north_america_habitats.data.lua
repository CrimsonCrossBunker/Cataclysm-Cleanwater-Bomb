local ccb = require("ccb")

ccb.content.define_harvest {
    id = "atlas_cloudberry_harvest",
    drops = {
        { output = "atlas_cloudberry", base_quantity = { 1, 3 } },
    },
}

ccb.content.define_harvest {
    id = "atlas_lingonberry_harvest",
    drops = {
        { output = "atlas_lingonberry", base_quantity = { 1, 3 } },
    },
}
