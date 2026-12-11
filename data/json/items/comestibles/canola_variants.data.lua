local ccb = require("ccb")

ccb.content.define_item {
    id = "canola_stalks_hardy",
    copy_from = "canola_stalks",
    looks_like = "canola_stalks",
    name = ccb.content.plural_text("cold-tolerant spring canola stalks", "sheaves of cold-tolerant spring canola stalks"),
    comestible = { smoking_result = "dry_canola_stalks_hardy" },
}

ccb.content.define_item {
    id = "dry_canola_stalks_hardy",
    copy_from = "dry_canola_stalks",
    looks_like = "dry_canola_stalks",
    name = ccb.content.plural_text("dried cold-tolerant spring canola stalks", "sheaves of dried cold-tolerant spring canola stalks"),
}

ccb.content.define_item {
    id = "threshed_canola_hardy",
    copy_from = "threshed_canola",
    looks_like = "threshed_canola",
    name = ccb.content.plural_text("threshed cold-tolerant spring canola", "handfuls of threshed cold-tolerant spring canola"),
}

ccb.content.define_item {
    id = "seed_canola_hardy",
    copy_from = "seed_canola",
    looks_like = "seed_canola",
    name = ccb.content.plural_text("cold-tolerant spring canola seeds", "handfuls of cold-tolerant spring canola seeds"),
    description = ccb.content.text("Seeds of an early-maturing, cold-tolerant spring canola selection.  It does not need winter chilling to flower.  The seeds have the same food and oil uses as ordinary canola."),
    subtype_order = { "seed", "milling", "comestible" },
    seed = {
        plant_name = ccb.content.text("cold-tolerant spring canola"),
        fruit = "canola_stalks_hardy",
        growth_temperature = "5 C",
        growth_stages = {
            { stage = "GROWTH_SEED", duration = "10 days" },
            { stage = "GROWTH_SEEDLING", duration = "30 days" },
            { stage = "GROWTH_MATURE", duration = "55 days" },
            { stage = "GROWTH_HARVEST", duration = "21 days" },
            { stage = "GROWTH_OVERGROWN", duration = "1 hour" },
        },
        climate = {
            base_c = 0,
            optimum_c = 25,
            min_c = -8,
            max_c = 36,
            degree_days = 1450,
            water_mm = 440,
            water_peak = 0.68,
            growing_days = 95,
            root_zone_water_mm = 120,
        },
    },
    milling = {},
    comestible = {},
}

ccb.content.define_item {
    id = "canola_stalks_winter",
    copy_from = "canola_stalks",
    looks_like = "canola_stalks",
    name = ccb.content.plural_text("winter canola stalks", "sheaves of winter canola stalks"),
    comestible = { smoking_result = "dry_canola_stalks_winter" },
}

ccb.content.define_item {
    id = "dry_canola_stalks_winter",
    copy_from = "dry_canola_stalks",
    looks_like = "dry_canola_stalks",
    name = ccb.content.plural_text("dried winter canola stalks", "sheaves of dried winter canola stalks"),
}

ccb.content.define_item {
    id = "threshed_canola_winter",
    copy_from = "threshed_canola",
    looks_like = "threshed_canola",
    name = ccb.content.plural_text("threshed winter canola", "handfuls of threshed winter canola"),
}

ccb.content.define_item {
    id = "seed_canola_winter",
    copy_from = "seed_canola",
    looks_like = "seed_canola",
    name = ccb.content.plural_text("winter canola seeds", "handfuls of winter canola seeds"),
    description = ccb.content.text("Fall-sown canola seeds.  The plants overwinter as rosettes and need cold exposure before flowering the following spring.  The seeds have the same food and oil uses as ordinary canola."),
    subtype_order = { "seed", "milling", "comestible" },
    seed = {
        plant_name = ccb.content.text("winter canola"),
        fruit = "canola_stalks_winter",
        growth_temperature = "5 C",
        growth_stages = {
            { stage = "GROWTH_SEED", duration = "14 days" },
            { stage = "GROWTH_SEEDLING", duration = "70 days" },
            { stage = "GROWTH_MATURE", duration = "51 days" },
            { stage = "GROWTH_HARVEST", duration = "28 days" },
            { stage = "GROWTH_OVERGROWN", duration = "1 hour" },
        },
        climate = {
            base_c = 0,
            optimum_c = 25,
            min_c = -12,
            max_c = 36,
            degree_days = 2200,
            water_mm = 500,
            water_peak = 0.68,
            growing_days = 135,
            vernalization_days = 42,
            root_zone_water_mm = 150,
            photoperiod_sensitivity = 0.45,
        },
    },
    milling = {},
    comestible = {},
}
