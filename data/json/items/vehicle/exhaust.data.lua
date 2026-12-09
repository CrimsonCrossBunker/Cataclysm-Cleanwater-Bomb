local ccb = require("ccb")

ccb.content.define_item {
    id = "exhaust_pipe",
    name = ccb.content.text("exhaust pipe section"),
    description = ccb.content.text("A flexible, heat-resistant steel exhaust section with clamps and hangers, about 75 cm long."),
    category = "veh_parts",
    looks_like = "pipe",
    mass = "900 g",
    volume = "1500 ml",
    price = "25 USD",
    survival_price = "1 USD",
    materials = { "lc_steel" },
    symbol = "/",
    color = "light_gray",
    accuracy = { grip = "solid", length = "short", surface = "any", balance = "neutral" },
    melee_damage = { bash = 4 },
}

ccb.content.define_item {
    id = "exhaust_pipe_short",
    name = ccb.content.text("short exhaust pipe section"),
    description = ccb.content.text("A compact flexible exhaust section with clamps, about 50 cm long, suitable for motorcycles and scooters."),
    copy_from = "exhaust_pipe",
    mass = "600 g",
    volume = "1 L",
}

ccb.content.define_item {
    id = "muffler_motorcycle",
    name = ccb.content.text("motorcycle muffler"),
    description = ccb.content.text("A compact silencer and tailpipe assembly for a motorcycle or scooter."),
    copy_from = "muffler",
    looks_like = "muffler",
    mass = "2500 g",
    volume = "2 L",
}
