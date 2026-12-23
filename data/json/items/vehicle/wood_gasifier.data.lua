local ccb = require("ccb")

ccb.content.define_item {
    id = "wood_gasifier",
    name = ccb.content.text("wood gasifier unit"),
    description = ccb.content.text("An Imbert-style downdraft wood gasifier with an integrated cyclone separator, cooling drum, and cloth filter.  Mount it behind a cab, load dry wood or charcoal into its hopper, run wood gas pipes to a gasoline engine, light it, and wait until the hearth reaches 800 C."),
    category = "veh_parts",
    looks_like = "metal_tank",
    mass = "92000 g",
    volume = "120 L",
    price = "650 USD",
    survival_price = "180 USD",
    materials = { "lc_steel" },
    symbol = "&",
    color = "brown",
}

ccb.content.define_item {
    id = "wood_gas_pipe",
    name = ccb.content.text("wood gas pipe section"),
    description = ccb.content.text("A steel producer-gas conduit with thermal expansion couplings and condensate drains, about 75 cm long.  Use it to plumb a wood gasifier to a gasoline engine."),
    category = "veh_parts",
    looks_like = "pipe",
    mass = "1100 g",
    volume = "1800 ml",
    price = "30 USD",
    survival_price = "2 USD",
    materials = { "lc_steel" },
    symbol = "/",
    color = "light_cyan",
    accuracy = { grip = "solid", length = "short", surface = "any", balance = "neutral" },
    melee_damage = { bash = 4 },
}

ccb.content.define_item {
    id = "wood_gas_pipe_short",
    name = ccb.content.text("short wood gas pipe section"),
    description = ccb.content.text("A compact steel producer-gas conduit with clamps, about 50 cm long."),
    copy_from = "wood_gas_pipe",
    mass = "700 g",
    volume = "1200 ml",
}
