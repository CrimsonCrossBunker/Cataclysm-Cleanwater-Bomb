local ccb = require("ccb")

ccb.content.define_vehicle {
    id = "car_sedan_i4_15t",
    copy_from = "car_sedan",
    curb_mass = "1339 kg",
    drive_layout = "FWD",
    engine_orientation = "transverse",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "engine_inline4", to = "engine_i4_15t_road" },
        { from = "transmission_jp_at4", to = "transmission_jp_mt6" },
    },
    name = ccb.content.text("1.5 L Turbo Sedan"),
}

ccb.content.define_vehicle {
    id = "car_sedan_h4_20t",
    copy_from = "car_sedan",
    curb_mass = "1515 kg",
    drive_layout = "AWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "engine_inline4", to = "engine_h4_20t_road" },
        { from = "transmission_jp_at4", to = "transmission_jp_mt6" },
    },
    name = ccb.content.text("2.0 L Turbo Sedan"),
}

ccb.content.define_vehicle {
    id = "suv_h4_24t",
    copy_from = "suv",
    curb_mass = "1790 kg",
    drive_layout = "AWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "engine_v6", to = "engine_h4_24t_road" },
        { from = "transmission_us_at6", to = "transmission_jp_cvt_heavy" },
    },
    name = ccb.content.text("2.4 L Turbo SUV"),
}

ccb.content.define_vehicle {
    id = "car_sedan_i4_25",
    copy_from = "car_sedan",
    curb_mass = "1554 kg",
    drive_layout = "FWD",
    engine_orientation = "transverse",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "engine_inline4", to = "engine_i4_25_road" },
        { from = "transmission_jp_at4", to = "transmission_jp_at8" },
    },
    name = ccb.content.text("2.5 L Sedan"),
}

ccb.content.define_vehicle {
    id = "car_coupe_sports_v6_v6_25",
    copy_from = "car_coupe_sports_v6",
    curb_mass = "1730 kg",
    drive_layout = "RWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "engine_v6", to = "engine_v6_25_road" },
        { from = "transmission_us_at6", to = "transmission_jp_at6" },
    },
    name = ccb.content.text("2.5 L V6 Coupe"),
}

ccb.content.define_vehicle {
    id = "car_coupe_sports_v12_i6_30tt",
    copy_from = "car_coupe_sports_v12",
    curb_mass = "1579 kg",
    drive_layout = "RWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_235_45r17_performance",
    rear_tire = "wheel_255_40r17_performance",
    replace_parts = {
        { from = "engine_v12", to = "engine_i6_30tt_road" },
        { from = "transmission_it_amt6", to = "transmission_jp_mt6" },
    },
    name = ccb.content.text("3.0 L Twin-Turbo Sports Coupe"),
}

ccb.content.define_vehicle {
    id = "suv_v6_35",
    copy_from = "suv",
    curb_mass = "2180 kg",
    drive_layout = "AWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "engine_v6", to = "engine_v6_35_road" },
        { from = "transmission_us_at6", to = "transmission_jp_at8" },
    },
    name = ccb.content.text("3.5 L V6 SUV"),
}

ccb.content.define_vehicle {
    id = "car_coupe_sports_v6_v6_37",
    copy_from = "car_coupe_sports_v6",
    curb_mass = "1496 kg",
    drive_layout = "RWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_225_50r18_summer",
    rear_tire = "wheel_245_45r18_summer",
    replace_parts = {
        { from = "engine_v6", to = "engine_v6_37_road" },
        { from = "transmission_us_at6", to = "transmission_jp_mt6" },
    },
    name = ccb.content.text("3.7 L V6 Sports Coupe"),
}

ccb.content.define_vehicle {
    id = "car_sedan_v8_v8_50",
    copy_from = "car_sedan_v8",
    curb_mass = "1830 kg",
    drive_layout = "RWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_255_35r19_performance",
    rear_tire = "wheel_275_35r19_performance",
    replace_parts = {
        { from = "engine_v8", to = "engine_v8_50_road" },
        { from = "tank", to = "tank_large" },
        { from = "transmission_us_at6", to = "transmission_jp_at8" },
    },
    name = ccb.content.text("5.0 L V8 Sports Sedan"),
}

ccb.content.define_vehicle {
    id = "car_sedan_sports_v6_v6_35",
    copy_from = "car_sedan_sports_v6",
    curb_mass = "1580 kg",
    drive_layout = "RWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "engine_v6", to = "engine_v6_35_road" },
        { from = "transmission_us_at6", to = "transmission_jp_at8" },
    },
    name = ccb.content.text("3.5 L V6 Sports Sedan"),
}

ccb.content.define_vehicle {
    id = "car_sedan_sports_v6_v6_37",
    copy_from = "car_sedan_sports_v6",
    curb_mass = "1580 kg",
    drive_layout = "RWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "engine_v6", to = "engine_v6_37_road" },
        { from = "transmission_us_at6", to = "transmission_jp_mt6" },
    },
    name = ccb.content.text("3.7 L V6 Sports Sedan"),
}

ccb.content.define_vehicle {
    id = "car_sedan_luxury_v6_v6_25",
    copy_from = "car_sedan_luxury_v6",
    curb_mass = "1555 kg",
    drive_layout = "RWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "engine_v6", to = "engine_v6_25_road" },
        { from = "transmission_us_at6", to = "transmission_jp_at6" },
    },
    name = ccb.content.text("2.5 L V6 Luxury Sedan"),
}

ccb.content.define_vehicle {
    id = "car_hatch_i4_15t",
    copy_from = "car_hatch",
    curb_mass = "1377 kg",
    drive_layout = "FWD",
    engine_orientation = "transverse",
    gear_selector = "floor",
    front_tire = "wheel_235_40r18_performance",
    rear_tire = "wheel_235_40r18_performance",
    replace_parts = {
        { from = "engine_inline4", to = "engine_i4_15t_road" },
        { from = "transmission_jp_at4", to = "transmission_jp_mt6" },
    },
    name = ccb.content.text("1.5 L Turbo Hatchback"),
}

ccb.content.define_vehicle {
    id = "car_hatch_h4_20t",
    copy_from = "car_hatch",
    curb_mass = "1340 kg",
    drive_layout = "AWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_205_55r16_all_season",
    rear_tire = "wheel_205_55r16_all_season",
    replace_parts = {
        { from = "engine_inline4", to = "engine_h4_20t_road" },
        { from = "transmission_jp_at4", to = "transmission_jp_mt6" },
    },
    name = ccb.content.text("2.0 L Turbo Hatchback"),
}

ccb.content.define_vehicle {
    id = "car_coupe_i4_25",
    copy_from = "car_coupe",
    curb_mass = "1460 kg",
    drive_layout = "FWD",
    engine_orientation = "transverse",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "engine_inline4", to = "engine_i4_25_road" },
        { from = "transmission_jp_at4", to = "transmission_jp_at8" },
    },
    name = ccb.content.text("2.5 L Coupe"),
}

ccb.content.define_vehicle {
    id = "car_sports_v6_37",
    copy_from = "car_sports",
    curb_mass = "1496 kg",
    drive_layout = "RWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_225_50r18_summer",
    rear_tire = "wheel_245_45r18_summer",
    replace_parts = {
        { from = "engine_v12", to = "engine_v6_37_road" },
        { from = "transmission_it_amt6", to = "transmission_jp_mt6" },
    },
    name = ccb.content.text("3.7 L V6 Sports Car"),
}

ccb.content.define_vehicle {
    id = "car_shootingbrake_v8_i6_30tt",
    copy_from = "car_shootingbrake_v8",
    curb_mass = "1740 kg",
    drive_layout = "RWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "engine_v8", to = "engine_i6_30tt_road" },
        { from = "transmission_us_at6", to = "transmission_jp_mt6" },
    },
    name = ccb.content.text("3.0 L Twin-Turbo Shooting Brake"),
}

ccb.content.define_vehicle {
    id = "car_shootingbrake_long_v8_h4_24t",
    copy_from = "car_shootingbrake_long_v8",
    curb_mass = "1790 kg",
    drive_layout = "AWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "engine_v8", to = "engine_h4_24t_road" },
        { from = "transmission_us_at6", to = "transmission_jp_cvt_heavy" },
    },
    name = ccb.content.text("2.4 L Turbo Long Shooting Brake"),
}

ccb.content.define_vehicle {
    id = "4seat_pickup_v6_35",
    copy_from = "4seat_pickup",
    curb_mass = "2480 kg",
    drive_layout = "RWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "engine_v6", to = "engine_v6_35_road" },
        { from = "transmission_us_at6", to = "transmission_jp_at8" },
    },
    name = ccb.content.text("3.5 L V6 Crew Cab Pickup"),
}

ccb.content.define_vehicle {
    id = "car_hatch_i4_20t",
    copy_from = "car_hatch",
    curb_mass = "1420 kg",
    drive_layout = "FWD",
    engine_orientation = "transverse",
    gear_selector = "floor",
    front_tire = "wheel_225_40r18_performance",
    rear_tire = "wheel_225_40r18_performance",
    replace_parts = {
        { from = "engine_inline4", to = "engine_i4_20t_road" },
        { from = "transmission_jp_at4", to = "transmission_de_dct7" },
    },
    name = ccb.content.text("2.0 L Turbo I4 Hatchback"),
}

ccb.content.define_vehicle {
    id = "car_hatch_i4_20td",
    copy_from = "car_hatch_diesel",
    curb_mass = "1460 kg",
    drive_layout = "FWD",
    engine_orientation = "transverse",
    gear_selector = "floor",
    front_tire = "wheel_205_55r16_all_season",
    rear_tire = "wheel_205_55r16_all_season",
    replace_parts = {
        { from = "diesel_engine_inline4", to = "engine_i4_20td_road" },
        { from = "transmission_de_at6", to = "transmission_de_at8" },
    },
    name = ccb.content.text("2.0 L Turbo Diesel I4 Hatchback"),
}

ccb.content.define_vehicle {
    id = "car_sedan_i4_20t",
    copy_from = "car_sedan",
    curb_mass = "1550 kg",
    drive_layout = "FWD",
    engine_orientation = "transverse",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "engine_inline4", to = "engine_i4_20t_road" },
        { from = "transmission_jp_at4", to = "transmission_de_dct7" },
    },
    name = ccb.content.text("2.0 L Turbo I4 Sedan"),
}

ccb.content.define_vehicle {
    id = "car_sedan_i4_23t",
    copy_from = "car_sedan",
    curb_mass = "1620 kg",
    drive_layout = "RWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "engine_inline4", to = "engine_i4_23t_road" },
        { from = "transmission_jp_at4", to = "transmission_us_at10" },
    },
    name = ccb.content.text("2.3 L Turbo I4 Sedan"),
}

ccb.content.define_vehicle {
    id = "car_sedan_i4_20td",
    copy_from = "car_sedan_diesel_i4",
    curb_mass = "1600 kg",
    drive_layout = "FWD",
    engine_orientation = "transverse",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "diesel_engine_inline4", to = "engine_i4_20td_road" },
        { from = "transmission_de_at6", to = "transmission_de_at8" },
    },
    name = ccb.content.text("2.0 L Turbo Diesel I4 Sedan"),
}

ccb.content.define_vehicle {
    id = "car_sedan_i6_30t",
    copy_from = "car_sedan_sports_v6",
    curb_mass = "1750 kg",
    drive_layout = "RWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_225_40r19_performance",
    rear_tire = "wheel_255_35r19_performance",
    replace_parts = {
        { from = "engine_v6", to = "engine_i6_30t_road" },
        { from = "transmission_us_at6", to = "transmission_de_at8" },
    },
    name = ccb.content.text("3.0 L Turbo I6 Sports Sedan"),
}

ccb.content.define_vehicle {
    id = "car_sedan_i6_30td",
    copy_from = "car_sedan_diesel_v6",
    curb_mass = "1590 kg",
    drive_layout = "RWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "diesel_engine_v6", to = "engine_i6_30td_road" },
        { from = "transmission_us_at6", to = "transmission_de_at8" },
    },
    name = ccb.content.text("3.0 L Turbo Diesel I6 Sedan"),
}

ccb.content.define_vehicle {
    id = "car_sedan_v8_46",
    copy_from = "car_sedan_v8",
    curb_mass = "1880 kg",
    drive_layout = "RWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "engine_v8", to = "engine_v8_46_road" },
        { from = "transmission_us_at6", to = "transmission_us_at4" },
    },
    name = ccb.content.text("4.6 L SOHC V8 Sedan"),
}

ccb.content.define_vehicle {
    id = "car_sedan_luxury_v8_40tt",
    copy_from = "car_sedan_luxury_v6",
    curb_mass = "2040 kg",
    drive_layout = "RWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "engine_v6", to = "engine_v8_40tt_road" },
        { from = "transmission_us_at6", to = "transmission_de_at8" },
    },
    name = ccb.content.text("4.0 L Twin-Turbo V8 Luxury Sedan"),
}

ccb.content.define_vehicle {
    id = "car_sedan_luxury_i6_30td",
    copy_from = "car_town_diesel",
    curb_mass = "1640 kg",
    drive_layout = "RWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "diesel_engine_v6", to = "engine_i6_30td_road" },
        { from = "transmission_us_at6", to = "transmission_de_at8" },
    },
    name = ccb.content.text("3.0 L Turbo Diesel I6 Luxury Sedan"),
}

ccb.content.define_vehicle {
    id = "car_coupe_i4_23t",
    copy_from = "car_coupe",
    curb_mass = "1673 kg",
    drive_layout = "RWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_235_55r17_all_season",
    rear_tire = "wheel_235_55r17_all_season",
    replace_parts = {
        { from = "engine_inline4", to = "engine_i4_23t_road" },
        { from = "transmission_jp_at4", to = "transmission_us_at10" },
    },
    name = ccb.content.text("2.3 L Turbo I4 Coupe"),
}

ccb.content.define_vehicle {
    id = "car_coupe_v8_62_ohv",
    copy_from = "car_coupe_muscle",
    curb_mass = "1671 kg",
    drive_layout = "RWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "engine_v8", to = "engine_v8_62_ohv_road" },
        { from = "transmission_us_at6", to = "transmission_us_at8" },
    },
    name = ccb.content.text("6.2 L OHV V8 Muscle Coupe"),
}

ccb.content.define_vehicle {
    id = "car_coupe_v8_62sc",
    copy_from = "car_coupe_muscle",
    curb_mass = "1789 kg",
    drive_layout = "RWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "engine_v8", to = "engine_v8_62sc_road" },
        { from = "transmission_us_at6", to = "transmission_us_at8" },
    },
    name = ccb.content.text("6.2 L Supercharged V8 Muscle Coupe"),
}

ccb.content.define_vehicle {
    id = "car_sports_i6_30t",
    copy_from = "car_sports",
    curb_mass = "1542 kg",
    drive_layout = "RWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_255_35r19_performance",
    rear_tire = "wheel_275_35r19_performance",
    replace_parts = {
        { from = "engine_v12", to = "engine_i6_30t_road" },
        { from = "transmission_it_amt6", to = "transmission_de_at8" },
    },
    name = ccb.content.text("3.0 L Turbo I6 Sports Car"),
}

ccb.content.define_vehicle {
    id = "car_sports_v8_62_ohv",
    copy_from = "car_sports",
    curb_mass = "1592 kg",
    drive_layout = "RWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_255_35r19_performance",
    rear_tire = "wheel_275_35r19_performance",
    replace_parts = {
        { from = "engine_v12", to = "engine_v8_62_ohv_road" },
        { from = "transmission_it_amt6", to = "transmission_us_at8" },
    },
    name = ccb.content.text("6.2 L OHV V8 Sports Car"),
}

ccb.content.define_vehicle {
    id = "car_sports_v8_62sc",
    copy_from = "car_sports",
    curb_mass = "1659 kg",
    drive_layout = "RWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_255_35r19_performance",
    rear_tire = "wheel_275_35r19_performance",
    replace_parts = {
        { from = "engine_v12", to = "engine_v8_62sc_road" },
        { from = "transmission_it_amt6", to = "transmission_us_at8" },
    },
    name = ccb.content.text("6.2 L Supercharged V8 Sports Car"),
}

ccb.content.define_vehicle {
    id = "suv_v6_35tt",
    copy_from = "suv",
    curb_mass = "2600 kg",
    drive_layout = "AWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "engine_v6", to = "engine_v6_35tt_road" },
        { from = "transmission_us_at6", to = "transmission_us_at10" },
    },
    name = ccb.content.text("3.5 L Twin-Turbo V6 SUV"),
}

ccb.content.define_vehicle {
    id = "suv_v8_40tt",
    copy_from = "suv",
    curb_mass = "2145 kg",
    drive_layout = "AWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "engine_v6", to = "engine_v8_40tt_road" },
        { from = "transmission_us_at6", to = "transmission_de_at8" },
    },
    name = ccb.content.text("4.0 L Twin-Turbo V8 SUV"),
}

ccb.content.define_vehicle {
    id = "suv_i6_30td",
    copy_from = "4x4_car_diesel",
    curb_mass = "2110 kg",
    drive_layout = "AWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_265_70r17_all_terrain",
    rear_tire = "wheel_265_70r17_all_terrain",
    replace_parts = {
        { from = "diesel_engine_v6", to = "engine_i6_30td_road" },
        { from = "transmission_us_at6", to = "transmission_de_at8" },
    },
    name = ccb.content.text("3.0 L Turbo Diesel I6 SUV"),
}

ccb.content.define_vehicle {
    id = "suv_v8_62_ohv",
    copy_from = "suv",
    curb_mass = "2650 kg",
    drive_layout = "AWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "engine_v6", to = "engine_v8_62_ohv_road" },
        { from = "transmission_us_at6", to = "transmission_us_at8" },
    },
    name = ccb.content.text("6.2 L OHV V8 SUV"),
}

ccb.content.define_vehicle {
    id = "car_i4_20t",
    copy_from = "car",
    curb_mass = "1640 kg",
    drive_layout = "FWD",
    engine_orientation = "transverse",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "engine_inline4", to = "engine_i4_20t_road" },
        { from = "transmission_jp_at4", to = "transmission_de_dct7" },
    },
    name = ccb.content.text("2.0 L Turbo I4 Station Wagon"),
}

ccb.content.define_vehicle {
    id = "car_i4_20td",
    copy_from = "car_diesel",
    curb_mass = "1690 kg",
    drive_layout = "FWD",
    engine_orientation = "transverse",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "diesel_engine_inline4", to = "engine_i4_20td_road" },
        { from = "transmission_de_at6", to = "transmission_de_at8" },
    },
    name = ccb.content.text("2.0 L Turbo Diesel I4 Station Wagon"),
}

ccb.content.define_vehicle {
    id = "car_town_v8_46",
    copy_from = "car_town",
    curb_mass = "1900 kg",
    drive_layout = "RWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "engine_v8", to = "engine_v8_46_road" },
        { from = "transmission_us_at6", to = "transmission_us_at4" },
    },
    name = ccb.content.text("4.6 L SOHC V8 Town Car"),
}

ccb.content.define_vehicle {
    id = "car_shootingbrake_i6_30t",
    copy_from = "car_shootingbrake_v8",
    curb_mass = "1790 kg",
    drive_layout = "RWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "engine_v8", to = "engine_i6_30t_road" },
        { from = "transmission_us_at6", to = "transmission_de_at8" },
    },
    name = ccb.content.text("3.0 L Turbo I6 Shooting Brake"),
}

ccb.content.define_vehicle {
    id = "car_shootingbrake_v8_40tt",
    copy_from = "car_shootingbrake_v8",
    curb_mass = "1980 kg",
    drive_layout = "RWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "engine_v8", to = "engine_v8_40tt_road" },
        { from = "transmission_us_at6", to = "transmission_de_at8" },
    },
    name = ccb.content.text("4.0 L Twin-Turbo V8 Shooting Brake"),
}

ccb.content.define_vehicle {
    id = "pickup_v6_35tt",
    copy_from = "pickup",
    curb_mass = "2350 kg",
    drive_layout = "RWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "engine_v6", to = "engine_v6_35tt_road" },
        { from = "transmission_us_at6", to = "transmission_us_at10" },
    },
    name = ccb.content.text("3.5 L Twin-Turbo V6 Pickup"),
}

ccb.content.define_vehicle {
    id = "pickup_v8_62_ohv",
    copy_from = "pickup",
    curb_mass = "2450 kg",
    drive_layout = "RWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "engine_v6", to = "engine_v8_62_ohv_road" },
        { from = "transmission_us_at6", to = "transmission_us_at8" },
    },
    name = ccb.content.text("6.2 L OHV V8 Pickup"),
}

ccb.content.define_vehicle {
    id = "4seat_pickup_v6_35tt",
    copy_from = "4seat_pickup",
    curb_mass = "2550 kg",
    drive_layout = "RWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "engine_v6", to = "engine_v6_35tt_road" },
        { from = "transmission_us_at6", to = "transmission_us_at10" },
    },
    name = ccb.content.text("3.5 L Twin-Turbo V6 Crew Cab Pickup"),
}

ccb.content.define_vehicle {
    id = "4seat_pickup_v8_62_ohv",
    copy_from = "4seat_pickup",
    curb_mass = "2600 kg",
    drive_layout = "RWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_225_55r17_all_season",
    rear_tire = "wheel_225_55r17_all_season",
    replace_parts = {
        { from = "engine_v6", to = "engine_v8_62_ohv_road" },
        { from = "transmission_us_at6", to = "transmission_us_at8" },
    },
    name = ccb.content.text("6.2 L OHV V8 Crew Cab Pickup"),
}

ccb.content.define_vehicle {
    id = "car_super_v12_60",
    copy_from = "car_super_v12",
    curb_mass = "1365 kg",
    drive_layout = "RWD",
    engine_orientation = "longitudinal",
    gear_selector = "floor",
    front_tire = "wheel_245_35r19_performance",
    rear_tire = "wheel_345_35r19_performance",
    replace_parts = {
        { from = "engine_v12", to = "engine_v12_60_road" },
    },
    name = ccb.content.text("6.0 L High-Revving V12 Supercar"),
}
