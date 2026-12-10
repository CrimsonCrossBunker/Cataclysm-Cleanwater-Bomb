local ccb = require("ccb")

ccb.content.define_item {
    id = "atlas_saskatoon",
    copy_from = "blueberries",
    looks_like = "blueberries",
    name = ccb.content.plural_text("handful of Saskatoon berries", "handfuls of Saskatoon berries"),
    description = ccb.content.text("Sweet purple serviceberries with small edible seeds.  They can be eaten fresh, cooked into preserves, or dried."),
    mass = "100 g",
    volume = "170 ml",
    comestible = {
        calories = 85,
        shelf_life = "3 days",
        vitamins = { { id = "vitC", amount = "3600 μg" }, { id = "fruit_allergen", amount = 1 } },
    },
}

ccb.content.define_item {
    id = "atlas_pawpaw",
    copy_from = "mango",
    looks_like = "mango",
    name = ccb.content.text("pawpaw"),
    description = ccb.content.text("A ripe North American pawpaw with fragrant yellow flesh.  Scoop out the pulp and discard the skin and large black seeds."),
    mass = "180 g",
    volume = "250 ml",
    comestible = {
        calories = 100,
        shelf_life = "2 days",
        smoking_result = "null",
        vitamins = { { id = "vitC", amount = "20000 μg" }, { id = "fruit_allergen", amount = 1 } },
    },
}

ccb.content.define_item {
    id = "atlas_persimmon",
    copy_from = "mango",
    looks_like = "apricot",
    name = ccb.content.text("American persimmon"),
    description = ccb.content.text("A small, fully ripe American persimmon with soft orange flesh.  Unripe fruit is intensely astringent; this one is sweet and ready to eat."),
    mass = "50 g",
    volume = "60 ml",
    comestible = {
        calories = 64,
        shelf_life = "3 days",
        vitamins = { { id = "vitC", amount = "16500 μg" }, { id = "fruit_allergen", amount = 1 } },
    },
}

ccb.content.define_item {
    id = "atlas_pawpaw_pulp",
    copy_from = "atlas_pawpaw",
    looks_like = "pumpkin_cut",
    name = ccb.content.plural_text("pawpaw pulp", "pawpaw pulp"),
    description = ccb.content.text("Soft pawpaw flesh with the skin and seeds removed, ready for baking or eating fresh."),
    mass = "125 g",
    volume = "150 ml",
    comestible = {
        shelf_life = "1 day",
        smoking_result = "dry_fruit",
    },
}

ccb.content.define_item {
    id = "atlas_saskatoon_compote",
    copy_from = "atlas_saskatoon",
    looks_like = "jam_fruit",
    name = ccb.content.plural_text("serving of Saskatoon compote", "servings of Saskatoon compote"),
    description = ccb.content.text("Serviceberries simmered with a little sugar into a thick fruit sauce."),
    mass = "120 g",
    volume = "150 ml",
    comestible = {
        calories = 140,
        shelf_life = "4 days",
        smoking_result = "null",
    },
}

ccb.content.define_item {
    id = "atlas_pawpaw_bread",
    copy_from = "regional_blueberry_grunt",
    looks_like = "bread",
    name = ccb.content.plural_text("slice of pawpaw bread", "slices of pawpaw bread"),
    description = ccb.content.text("A moist quick bread flavored with ripe pawpaw pulp."),
    mass = "110 g",
    volume = "180 ml",
    comestible = {
        calories = 260,
        shelf_life = "4 days",
        vitamins = {
            { id = "wheat_allergen", amount = 1 },
            { id = "egg_allergen", amount = 1 },
            { id = "milk_allergen", amount = 1 },
            { id = "fruit_allergen", amount = 1 },
        },
    },
}

ccb.content.define_item {
    id = "atlas_persimmon_pudding",
    copy_from = "regional_blueberry_grunt",
    looks_like = "pudding",
    name = ccb.content.plural_text("serving of persimmon pudding", "servings of persimmon pudding"),
    description = ccb.content.text("A soft baked pudding of ripe American persimmons, milk, eggs, and flour."),
    mass = "150 g",
    volume = "200 ml",
    comestible = {
        calories = 250,
        shelf_life = "2 days",
        vitamins = {
            { id = "wheat_allergen", amount = 1 },
            { id = "egg_allergen", amount = 1 },
            { id = "milk_allergen", amount = 1 },
            { id = "fruit_allergen", amount = 1 },
        },
    },
}

ccb.content.define_item {
    id = "atlas_pinyon_roasted",
    copy_from = "pine_nuts",
    looks_like = "pine_nuts",
    name = ccb.content.plural_text("handful of toasted pine nuts", "handfuls of toasted pine nuts"),
    description = ccb.content.text("Shelled pine nuts gently toasted until fragrant and golden."),
    comestible = {
        fun = 4,
    },
}

ccb.content.define_item {
    id = "atlas_berry_fruit_leather",
    copy_from = "fruit_leather",
    looks_like = "fruit_leather",
    name = ccb.content.plural_text("northern berry fruit leather", "northern berry fruit leather"),
    description = ccb.content.text("A chewy strip of dried berry puree, made from serviceberries, cloudberries, or lingonberries."),
}
