local ccb = require("ccb")

ccb.content.define_item {
    id = "atlas_split_hvac_indoor",
    name = ccb.content.text("split air conditioner indoor unit"),
    description = ccb.content.text("A wall-mounted indoor head.  Deploy it in a room, connect a matching outdoor unit with pipe or hose, and use a remote to set the thermostat."),
    symbol = ";",
    color = "light_cyan",
    mass = "11 kg",
    volume = "15 L",
    price = "350 USD",
    survival_price = "10 USD",
    materials = { "steel", "plastic" },
    use_actions = {
        { kind = "deploy_appliance", base = "atlas_split_hvac_indoor" },
    },
}

ccb.content.define_item {
    id = "atlas_split_hvac_outdoor",
    name = ccb.content.text("split air conditioner outdoor unit"),
    description = ccb.content.text("A compressor and heat exchanger.  Place it outdoors and connect it to a power grid and an indoor head."),
    symbol = ";",
    color = "light_gray",
    mass = "33 kg",
    volume = "105 L",
    price = "650 USD",
    survival_price = "10 USD",
    materials = { "steel", "plastic" },
    use_actions = {
        { kind = "deploy_appliance", base = "atlas_split_hvac_outdoor" },
    },
}

ccb.content.define_item {
    id = "atlas_hydronic_boiler",
    name = ccb.content.text("electric hot-water boiler"),
    description = ccb.content.text("A forty-litre boiler with circulating heat and water boiling modes.  Connect it to a power source, fill it with water, and pipe it to radiators."),
    symbol = ";",
    color = "red",
    mass = "36 kg",
    volume = "90 L",
    price = "650 USD",
    survival_price = "10 USD",
    materials = { "steel", "plastic" },
    use_actions = {
        { kind = "deploy_appliance", base = "atlas_hydronic_boiler" },
    },
}

ccb.content.define_item {
    id = "atlas_wood_hydronic_boiler",
    name = ccb.content.plural_text("wood stove with a water boiler", "wood stoves with water boilers"),
    description = ccb.content.text("A wood stove fitted with a forty-litre water tank.  A lit fire warms the room and can boil the water.  A connected radiator loop carries heat from the tank."),
    symbol = "#",
    color = "red",
    mass = "30 kg",
    volume = "85 L",
    price = "300 USD",
    survival_price = "10 USD",
    materials = { "steel" },
    use_actions = {
        { kind = "deploy_appliance", base = "atlas_wood_hydronic_boiler" },
    },
}

ccb.content.define_item {
    id = "atlas_hydronic_radiator",
    name = ccb.content.text("hot-water radiator"),
    description = ccb.content.text("A metal panel that warms an enclosed room when piped to a hot-water boiler."),
    symbol = ";",
    color = "light_red",
    mass = "20 kg",
    volume = "32 L",
    price = "155 USD",
    survival_price = "10 USD",
    materials = { "steel", "plastic" },
    use_actions = {
        { kind = "deploy_appliance", base = "atlas_hydronic_radiator" },
    },
}

ccb.content.define_item {
    id = "atlas_cabin_hvac",
    name = ccb.content.text("compact vehicle climate control unit"),
    description = ccb.content.text("A compact compressor, blower and heater for an enclosed vehicle.  Use the vehicle controls to set it."),
    symbol = ";",
    color = "light_cyan",
    mass = "8 kg",
    volume = "12 L",
    price = "300 USD",
    survival_price = "10 USD",
    materials = { "steel", "plastic" },
}

ccb.content.define_item {
    id = "atlas_hvac_remote",
    name = ccb.content.text("air conditioner remote"),
    description = ccb.content.text("A compact thermostat remote for operating nearby split air conditioners."),
    symbol = ";",
    color = "light_gray",
    mass = "90 g",
    volume = "150 ml",
    price = "25 USD",
    survival_price = "50 cent",
    materials = { "plastic" },
    use_actions = { "HVAC_REMOTE" },
}
