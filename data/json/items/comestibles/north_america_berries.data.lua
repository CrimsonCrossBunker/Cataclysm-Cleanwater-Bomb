local ccb = require("ccb")

ccb.content.define_item {
    id = "atlas_cloudberry",
    copy_from = "blueberries",
    name = ccb.content.plural_text("handful of cloudberries", "handfuls of cloudberries"),
    description = ccb.content.text("Soft amber-colored berries with a tart, floral taste."),
    color = "yellow",
    mass = "100 g",
    volume = "170 ml",
    comestible = {
        calories = 51,
        shelf_life = "2 days",
        vitamins = { { id = "vitC", amount = "95000 μg" }, { id = "fruit_allergen", amount = 1 } },
    },
}

ccb.content.define_item {
    id = "atlas_lingonberry",
    copy_from = "blueberries",
    name = ccb.content.plural_text("handful of lingonberries", "handfuls of lingonberries"),
    description = ccb.content.text("Firm red berries with a sharp, tart taste."),
    color = "red",
    mass = "100 g",
    volume = "170 ml",
    comestible = {
        calories = 44,
        shelf_life = "5 days",
        vitamins = { { id = "vitC", amount = "8000 μg" }, { id = "fruit_allergen", amount = 1 } },
    },
}
