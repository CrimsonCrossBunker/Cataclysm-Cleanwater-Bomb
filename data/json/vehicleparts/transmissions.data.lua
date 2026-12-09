local ccb = require("ccb")

ccb.content.define_vehicle_part {
    abstract = "vehicle_transmission",
    looks_like = "alternator_car",
    location = "transmission",
    categories = { "movement" },
    color = "light_gray",
    broken_color = "dark_gray",
    durability = 300,
    sub_size = { 4, 3 },
    flags = { "TRANSMISSION" },
    variants = {
        { symbols = "*", broken_symbols = "#" },
    },
    requirements = {
        install = {
            skills = { { "mechanics", 3 } },
            duration = "90 m",
            using_requirements = { { "vehicle_wrench_2", 1 } },
        },
        removal = {
            skills = { { "mechanics", 2 } },
            duration = "60 m",
            using_requirements = { { "vehicle_wrench_2", 1 } },
        },
        repair = {
            skills = { { "mechanics", 4 } },
            duration = "90 m",
            using_requirements = { { "repair_welding_standard", 3 }, { "vehicle_wrench_2", 1 } },
        },
    },
}

ccb.content.define_vehicle_part {
    id = "transmission_jp_mt4",
    copy_from = "vehicle_transmission",
    item = "transmission_jp_mt4",
    transmission = {
        type = "MT",
        ratios = { 3.789, 2.22, 1.435, 1 },
        final_drive = 4.1,
        reverse_ratio = 3.831,
        efficiency = 0.94,
        shift_seconds = 0.4,
    },
}

ccb.content.define_vehicle_part {
    id = "transmission_jp_mt5",
    copy_from = "vehicle_transmission",
    item = "transmission_jp_mt5",
    transmission = {
        type = "MT",
        ratios = { 3.285, 1.894, 1.275, 0.969, 0.815 },
        final_drive = 4.1,
        reverse_ratio = 3.153,
        efficiency = 0.94,
        shift_seconds = 0.4,
    },
}

ccb.content.define_vehicle_part {
    id = "transmission_jp_mt6",
    copy_from = "vehicle_transmission",
    item = "transmission_jp_mt6",
    transmission = {
        type = "MT",
        ratios = { 3.794, 2.324, 1.624, 1.271, 1, 0.794 },
        final_drive = 3.692,
        reverse_ratio = 3.446,
        efficiency = 0.94,
        shift_seconds = 0.4,
    },
}

ccb.content.define_vehicle_part {
    id = "transmission_jp_at4",
    copy_from = "vehicle_transmission",
    item = "transmission_jp_at4",
    transmission = {
        type = "AT",
        ratios = { 2.804, 1.531, 1, 0.705 },
        final_drive = 4.1,
        reverse_ratio = 2.393,
        efficiency = 0.9,
        shift_seconds = 0.3,
    },
}

ccb.content.define_vehicle_part {
    id = "transmission_jp_at5",
    copy_from = "vehicle_transmission",
    item = "transmission_jp_at5",
    transmission = {
        type = "AT",
        ratios = { 3.357, 2.18, 1.424, 1, 0.753 },
        final_drive = 3.769,
        reverse_ratio = 3.431,
        efficiency = 0.9,
        shift_seconds = 0.3,
    },
}

ccb.content.define_vehicle_part {
    id = "transmission_jp_at6",
    copy_from = "vehicle_transmission",
    item = "transmission_jp_at6",
    transmission = {
        type = "AT",
        ratios = { 3.538, 2.06, 1.404, 1, 0.713, 0.582 },
        final_drive = 3.769,
        reverse_ratio = 3.168,
        efficiency = 0.9,
        shift_seconds = 0.3,
    },
}

ccb.content.define_vehicle_part {
    id = "transmission_jp_at7",
    copy_from = "vehicle_transmission",
    item = "transmission_jp_at7",
    transmission = {
        type = "AT",
        ratios = { 4.923, 3.193, 2.042, 1.411, 1, 0.862, 0.771 },
        final_drive = 3.357,
        reverse_ratio = 3.972,
        efficiency = 0.9,
        shift_seconds = 0.3,
    },
}

ccb.content.define_vehicle_part {
    id = "transmission_jp_at8",
    copy_from = "vehicle_transmission",
    item = "transmission_jp_at8",
    transmission = {
        type = "AT",
        ratios = { 4.596, 2.724, 1.863, 1.464, 1.231, 1, 0.824, 0.685 },
        final_drive = 2.937,
        reverse_ratio = 2.176,
        efficiency = 0.9,
        shift_seconds = 0.3,
    },
}

ccb.content.define_vehicle_part {
    id = "transmission_jp_cvt",
    copy_from = "vehicle_transmission",
    item = "transmission_jp_cvt",
    transmission = {
        type = "CVT",
        ratios = { 1 },
        final_drive = 4.444,
        reverse_ratio = 2.587,
        efficiency = 0.88,
        shift_seconds = 0,
        cvt_min_ratio = 0.4,
        cvt_max_ratio = 2.631,
    },
}

ccb.content.define_vehicle_part {
    id = "transmission_jp_cvt_heavy",
    copy_from = "vehicle_transmission",
    item = "transmission_jp_cvt_heavy",
    transmission = {
        type = "CVT",
        ratios = { 1 },
        final_drive = 4.111,
        reverse_ratio = 3.136,
        efficiency = 0.88,
        shift_seconds = 0,
        cvt_min_ratio = 0.4,
        cvt_max_ratio = 3.49,
    },
}

ccb.content.define_vehicle_part {
    id = "transmission_jp_amt5",
    copy_from = "vehicle_transmission",
    item = "transmission_jp_amt5",
    transmission = {
        type = "AMT",
        ratios = { 3.545, 1.904, 1.28, 0.966, 0.757 },
        final_drive = 4.3,
        reverse_ratio = 3.272,
        efficiency = 0.9,
        shift_seconds = 0.15,
    },
}

ccb.content.define_vehicle_part {
    id = "transmission_de_mt4",
    copy_from = "vehicle_transmission",
    item = "transmission_de_mt4",
    transmission = {
        type = "MT",
        ratios = { 3.8, 2.06, 1.26, 0.89 },
        final_drive = 4.125,
        reverse_ratio = 3.88,
        efficiency = 0.94,
        shift_seconds = 0.4,
    },
}

ccb.content.define_vehicle_part {
    id = "transmission_de_mt5",
    copy_from = "vehicle_transmission",
    item = "transmission_de_mt5",
    transmission = {
        type = "MT",
        ratios = { 3.455, 1.944, 1.286, 0.969, 0.805 },
        final_drive = 3.667,
        reverse_ratio = 3.167,
        efficiency = 0.94,
        shift_seconds = 0.4,
    },
}

ccb.content.define_vehicle_part {
    id = "transmission_de_mt6",
    copy_from = "vehicle_transmission",
    item = "transmission_de_mt6",
    transmission = {
        type = "MT",
        ratios = { 3.769, 2.087, 1.324, 0.977, 0.778, 0.65 },
        final_drive = 3.45,
        reverse_ratio = 3.091,
        efficiency = 0.94,
        shift_seconds = 0.4,
    },
}

ccb.content.define_vehicle_part {
    id = "transmission_de_mt7",
    copy_from = "vehicle_transmission",
    item = "transmission_de_mt7",
    transmission = {
        type = "MT",
        ratios = { 3.91, 2.29, 1.58, 1.18, 0.94, 0.79, 0.62 },
        final_drive = 3.44,
        reverse_ratio = 3.55,
        efficiency = 0.94,
        shift_seconds = 0.4,
    },
}

ccb.content.define_vehicle_part {
    id = "transmission_de_at4",
    copy_from = "vehicle_transmission",
    item = "transmission_de_at4",
    transmission = {
        type = "AT",
        ratios = { 3.68, 2, 1.41, 1 },
        final_drive = 3.07,
        reverse_ratio = 4.1,
        efficiency = 0.9,
        shift_seconds = 0.3,
    },
}

ccb.content.define_vehicle_part {
    id = "transmission_de_at5",
    copy_from = "vehicle_transmission",
    item = "transmission_de_at5",
    transmission = {
        type = "AT",
        ratios = { 3.595, 2.186, 1.405, 1, 0.831 },
        final_drive = 3.07,
        reverse_ratio = 3.167,
        efficiency = 0.9,
        shift_seconds = 0.3,
    },
}

ccb.content.define_vehicle_part {
    id = "transmission_de_at6",
    copy_from = "vehicle_transmission",
    item = "transmission_de_at6",
    transmission = {
        type = "AT",
        ratios = { 4.171, 2.34, 1.521, 1.143, 0.867, 0.691 },
        final_drive = 3.46,
        reverse_ratio = 3.403,
        efficiency = 0.9,
        shift_seconds = 0.3,
    },
}

ccb.content.define_vehicle_part {
    id = "transmission_de_at7",
    copy_from = "vehicle_transmission",
    item = "transmission_de_at7",
    transmission = {
        type = "AT",
        ratios = { 4.377, 2.859, 1.921, 1.368, 1, 0.82, 0.728 },
        final_drive = 2.65,
        reverse_ratio = 3.416,
        efficiency = 0.9,
        shift_seconds = 0.3,
    },
}

ccb.content.define_vehicle_part {
    id = "transmission_de_at8",
    copy_from = "vehicle_transmission",
    item = "transmission_de_at8",
    transmission = {
        type = "AT",
        ratios = { 5.25, 3.36, 2.172, 1.72, 1.316, 1, 0.822, 0.64 },
        final_drive = 2.813,
        reverse_ratio = 3.712,
        efficiency = 0.9,
        shift_seconds = 0.3,
    },
}

ccb.content.define_vehicle_part {
    id = "transmission_de_at9",
    copy_from = "vehicle_transmission",
    item = "transmission_de_at9",
    transmission = {
        type = "AT",
        ratios = { 5.354, 3.243, 2.252, 1.636, 1.211, 1, 0.865, 0.717, 0.601 },
        final_drive = 2.82,
        reverse_ratio = 4.798,
        efficiency = 0.9,
        shift_seconds = 0.3,
    },
}

ccb.content.define_vehicle_part {
    id = "transmission_de_dct6",
    copy_from = "vehicle_transmission",
    item = "transmission_de_dct6",
    transmission = {
        type = "DCT",
        ratios = { 3.462, 2.05, 1.3, 0.902, 0.717, 0.592 },
        final_drive = 4.118,
        reverse_ratio = 3.989,
        efficiency = 0.93,
        shift_seconds = 0.12,
    },
}

ccb.content.define_vehicle_part {
    id = "transmission_de_dct7",
    copy_from = "vehicle_transmission",
    item = "transmission_de_dct7",
    transmission = {
        type = "DCT",
        ratios = { 3.19, 2.75, 1.897, 1.04, 0.793, 0.648, 0.498 },
        final_drive = 4.47,
        reverse_ratio = 2.9,
        efficiency = 0.93,
        shift_seconds = 0.12,
    },
}

ccb.content.define_vehicle_part {
    id = "transmission_us_mt3",
    copy_from = "vehicle_transmission",
    item = "transmission_us_mt3",
    transmission = {
        type = "MT",
        ratios = { 2.99, 1.75, 1 },
        final_drive = 3.08,
        reverse_ratio = 3.17,
        efficiency = 0.94,
        shift_seconds = 0.4,
    },
}

ccb.content.define_vehicle_part {
    id = "transmission_us_mt4",
    copy_from = "vehicle_transmission",
    item = "transmission_us_mt4",
    transmission = {
        type = "MT",
        ratios = { 2.66, 1.91, 1.39, 1 },
        final_drive = 3.55,
        reverse_ratio = 2.9,
        efficiency = 0.94,
        shift_seconds = 0.4,
    },
}

ccb.content.define_vehicle_part {
    id = "transmission_us_mt5",
    copy_from = "vehicle_transmission",
    item = "transmission_us_mt5",
    transmission = {
        type = "MT",
        ratios = { 3.35, 1.99, 1.33, 1, 0.68 },
        final_drive = 3.55,
        reverse_ratio = 3.15,
        efficiency = 0.94,
        shift_seconds = 0.4,
    },
}

ccb.content.define_vehicle_part {
    id = "transmission_us_mt6",
    copy_from = "vehicle_transmission",
    item = "transmission_us_mt6",
    transmission = {
        type = "MT",
        ratios = { 2.66, 1.78, 1.3, 1, 0.74, 0.5 },
        final_drive = 3.42,
        reverse_ratio = 2.9,
        efficiency = 0.94,
        shift_seconds = 0.4,
    },
}

ccb.content.define_vehicle_part {
    id = "transmission_us_at3",
    copy_from = "vehicle_transmission",
    item = "transmission_us_at3",
    transmission = {
        type = "AT",
        ratios = { 2.45, 1.45, 1 },
        final_drive = 3.23,
        reverse_ratio = 2.2,
        efficiency = 0.9,
        shift_seconds = 0.3,
    },
}

ccb.content.define_vehicle_part {
    id = "transmission_us_at4",
    copy_from = "vehicle_transmission",
    item = "transmission_us_at4",
    transmission = {
        type = "AT",
        ratios = { 2.84, 1.55, 1, 0.7 },
        final_drive = 3.27,
        reverse_ratio = 2.32,
        efficiency = 0.9,
        shift_seconds = 0.3,
    },
}

ccb.content.define_vehicle_part {
    id = "transmission_us_at6",
    copy_from = "vehicle_transmission",
    item = "transmission_us_at6",
    transmission = {
        type = "AT",
        ratios = { 4.027, 2.364, 1.532, 1.152, 0.852, 0.667 },
        final_drive = 3.42,
        reverse_ratio = 3.064,
        efficiency = 0.9,
        shift_seconds = 0.3,
    },
}

ccb.content.define_vehicle_part {
    id = "transmission_us_at8",
    copy_from = "vehicle_transmission",
    item = "transmission_us_at8",
    transmission = {
        type = "AT",
        ratios = { 4.56, 2.97, 2.08, 1.69, 1.27, 1, 0.85, 0.65 },
        final_drive = 2.85,
        reverse_ratio = 3.82,
        efficiency = 0.9,
        shift_seconds = 0.3,
    },
}

ccb.content.define_vehicle_part {
    id = "transmission_us_at10",
    copy_from = "vehicle_transmission",
    item = "transmission_us_at10",
    transmission = {
        type = "AT",
        ratios = { 4.696, 2.985, 2.146, 1.769, 1.52, 1.275, 1, 0.854, 0.689, 0.636 },
        final_drive = 3.55,
        reverse_ratio = 4.866,
        efficiency = 0.9,
        shift_seconds = 0.3,
    },
}

ccb.content.define_vehicle_part {
    id = "transmission_it_amt6",
    copy_from = "vehicle_transmission",
    item = "transmission_it_amt6",
    transmission = {
        type = "AMT",
        ratios = { 3.154, 2.176, 1.565, 1.185, 0.935, 0.758 },
        final_drive = 4.9,
        reverse_ratio = 2.385,
        efficiency = 0.9,
        shift_seconds = 0.15,
    },
}
