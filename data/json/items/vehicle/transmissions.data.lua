local ccb = require("ccb")

ccb.content.define_item {
    id = "road_transmission",
    name = ccb.content.text_without_extraction("road vehicle transmission"),
    description = ccb.content.text("A vehicle transmission.  Its ratios and final drive determine wheel torque and engine speed."),
    abstract = true,
    category = "veh_parts",
    looks_like = "alternator_car",
    volume = "40 L",
    price = "1800 USD",
    survival_price = "100 USD",
    materials = { "steel", "aluminum" },
    symbol = ";",
    color = "light_gray",
}

ccb.content.define_item {
    id = "transmission_jp_mt4",
    name = ccb.content.text("Japanese 4-speed MT"),
    copy_from = "road_transmission",
    mass = "45 kg",
}

ccb.content.define_item {
    id = "transmission_jp_mt5",
    name = ccb.content.text("Japanese 5-speed MT"),
    copy_from = "road_transmission",
    mass = "45 kg",
}

ccb.content.define_item {
    id = "transmission_jp_mt6",
    name = ccb.content.text("Japanese 6-speed MT"),
    copy_from = "road_transmission",
    mass = "45 kg",
}

ccb.content.define_item {
    id = "transmission_jp_at4",
    name = ccb.content.text("Japanese 4-speed AT"),
    copy_from = "road_transmission",
    mass = "85 kg",
}

ccb.content.define_item {
    id = "transmission_jp_at5",
    name = ccb.content.text("Japanese 5-speed AT"),
    copy_from = "road_transmission",
    mass = "85 kg",
}

ccb.content.define_item {
    id = "transmission_jp_at6",
    name = ccb.content.text("Japanese 6-speed AT"),
    copy_from = "road_transmission",
    mass = "85 kg",
}

ccb.content.define_item {
    id = "transmission_jp_at7",
    name = ccb.content.text("Japanese 7-speed AT"),
    copy_from = "road_transmission",
    mass = "85 kg",
}

ccb.content.define_item {
    id = "transmission_jp_at8",
    name = ccb.content.text("Japanese 8-speed AT"),
    copy_from = "road_transmission",
    mass = "85 kg",
}

ccb.content.define_item {
    id = "transmission_jp_cvt",
    name = ccb.content.text("Japanese CVT"),
    copy_from = "road_transmission",
    mass = "65 kg",
}

ccb.content.define_item {
    id = "transmission_jp_cvt_heavy",
    name = ccb.content.text("Japanese heavy-duty CVT"),
    copy_from = "road_transmission",
    mass = "65 kg",
}

ccb.content.define_item {
    id = "transmission_jp_amt5",
    name = ccb.content.text("Japanese 5-speed AMT"),
    copy_from = "road_transmission",
    mass = "65 kg",
}

ccb.content.define_item {
    id = "transmission_de_mt4",
    name = ccb.content.text("German 4-speed MT"),
    copy_from = "road_transmission",
    mass = "45 kg",
}

ccb.content.define_item {
    id = "transmission_de_mt5",
    name = ccb.content.text("German 5-speed MT"),
    copy_from = "road_transmission",
    mass = "45 kg",
}

ccb.content.define_item {
    id = "transmission_de_mt6",
    name = ccb.content.text("German 6-speed MT"),
    copy_from = "road_transmission",
    mass = "45 kg",
}

ccb.content.define_item {
    id = "transmission_de_mt7",
    name = ccb.content.text("German 7-speed MT"),
    copy_from = "road_transmission",
    mass = "45 kg",
}

ccb.content.define_item {
    id = "transmission_de_at4",
    name = ccb.content.text("German 4-speed AT"),
    copy_from = "road_transmission",
    mass = "85 kg",
}

ccb.content.define_item {
    id = "transmission_de_at5",
    name = ccb.content.text("German 5-speed AT"),
    copy_from = "road_transmission",
    mass = "85 kg",
}

ccb.content.define_item {
    id = "transmission_de_at6",
    name = ccb.content.text("German 6-speed AT"),
    copy_from = "road_transmission",
    mass = "85 kg",
}

ccb.content.define_item {
    id = "transmission_de_at7",
    name = ccb.content.text("German 7-speed AT"),
    copy_from = "road_transmission",
    mass = "85 kg",
}

ccb.content.define_item {
    id = "transmission_de_at8",
    name = ccb.content.text("German 8-speed AT"),
    copy_from = "road_transmission",
    mass = "85 kg",
}

ccb.content.define_item {
    id = "transmission_de_at9",
    name = ccb.content.text("German 9-speed AT"),
    copy_from = "road_transmission",
    mass = "85 kg",
}

ccb.content.define_item {
    id = "transmission_de_dct6",
    name = ccb.content.text("German 6-speed DCT"),
    copy_from = "road_transmission",
    mass = "65 kg",
}

ccb.content.define_item {
    id = "transmission_de_dct7",
    name = ccb.content.text("German 7-speed DCT"),
    copy_from = "road_transmission",
    mass = "65 kg",
}

ccb.content.define_item {
    id = "transmission_us_mt3",
    name = ccb.content.text("American 3-speed MT"),
    copy_from = "road_transmission",
    mass = "45 kg",
}

ccb.content.define_item {
    id = "transmission_us_mt4",
    name = ccb.content.text("American 4-speed MT"),
    copy_from = "road_transmission",
    mass = "45 kg",
}

ccb.content.define_item {
    id = "transmission_us_mt5",
    name = ccb.content.text("American 5-speed MT"),
    copy_from = "road_transmission",
    mass = "45 kg",
}

ccb.content.define_item {
    id = "transmission_us_mt6",
    name = ccb.content.text("American 6-speed MT"),
    copy_from = "road_transmission",
    mass = "45 kg",
}

ccb.content.define_item {
    id = "transmission_us_at3",
    name = ccb.content.text("American 3-speed AT"),
    copy_from = "road_transmission",
    mass = "85 kg",
}

ccb.content.define_item {
    id = "transmission_us_at4",
    name = ccb.content.text("American 4-speed AT"),
    copy_from = "road_transmission",
    mass = "85 kg",
}

ccb.content.define_item {
    id = "transmission_us_at6",
    name = ccb.content.text("American 6-speed AT"),
    copy_from = "road_transmission",
    mass = "85 kg",
}

ccb.content.define_item {
    id = "transmission_us_at8",
    name = ccb.content.text("American 8-speed AT"),
    copy_from = "road_transmission",
    mass = "85 kg",
}

ccb.content.define_item {
    id = "transmission_us_at10",
    name = ccb.content.text("American 10-speed AT"),
    copy_from = "road_transmission",
    mass = "85 kg",
}

ccb.content.define_item {
    id = "transmission_it_amt6",
    name = ccb.content.text("Italian 6-speed AMT"),
    copy_from = "road_transmission",
    mass = "65 kg",
}
