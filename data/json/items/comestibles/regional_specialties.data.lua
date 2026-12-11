local ccb = require("ccb")

ccb.content.define_item {
    id = "regional_nanaimo_bar",
    name = ccb.content.text("Nanaimo bar"),
    description = ccb.content.text("A chilled dessert bar with a coconut and cocoa crumb base, a layer of buttercream, and a thin chocolate top."),
    mass = "72 g",
    volume = "100 ml",
    price = "5 USD",
    survival_price = "1 USD",
    materials = { "junk" },
    symbol = "%",
    color = "brown",
    stackable = true,
    comestible = {
        kind = "FOOD",
        shelf_life = "5 days",
        calories = 300,
        fun = 8,
    },
}

ccb.content.define_item {
    id = "regional_tourtiere",
    name = ccb.content.plural_text("slice of tourtière", "slices of tourtière"),
    description = ccb.content.text("A wedge of Québécois meat pie with potato, browned onion, and a flaky crust."),
    mass = "180 g",
    volume = "240 ml",
    price = "5 USD",
    survival_price = "1 USD",
    materials = { "flesh" },
    symbol = "%",
    color = "brown",
    stackable = true,
    flags = { "EATEN_HOT" },
    comestible = {
        kind = "FOOD",
        shelf_life = "2 days",
        calories = 420,
        fun = 8,
    },
}

ccb.content.define_item {
    id = "regional_blueberry_grunt",
    name = ccb.content.plural_text("serving of blueberry grunt", "servings of blueberry grunt"),
    description = ccb.content.text("A Nova Scotian dessert of blueberries simmered under soft steamed dumplings."),
    mass = "150 g",
    volume = "250 ml",
    price = "5 USD",
    survival_price = "1 USD",
    materials = { "junk" },
    symbol = "%",
    color = "brown",
    stackable = true,
    comestible = {
        kind = "FOOD",
        shelf_life = "2 days",
        calories = 260,
        fun = 8,
    },
}

ccb.content.define_item {
    id = "regional_cochinita_pibil",
    name = ccb.content.plural_text("serving of cochinita pibil", "servings of cochinita pibil"),
    description = ccb.content.text("Yucatecan style slow-cooked pork with citrus, chile, and onion."),
    mass = "160 g",
    volume = "250 ml",
    price = "5 USD",
    survival_price = "1 USD",
    materials = { "flesh" },
    symbol = "%",
    color = "brown",
    stackable = true,
    flags = { "EATEN_HOT" },
    comestible = {
        kind = "FOOD",
        shelf_life = "2 days",
        calories = 390,
        fun = 8,
    },
}

ccb.content.define_item {
    id = "regional_birria",
    name = ccb.content.plural_text("serving of birria", "servings of birria"),
    description = ccb.content.text("A Jalisco style meat stew with dried chile, tomato, and a strongly seasoned broth."),
    mass = "220 g",
    volume = "300 ml",
    price = "5 USD",
    survival_price = "1 USD",
    materials = { "flesh" },
    symbol = "%",
    color = "brown",
    stackable = true,
    flags = { "EATEN_HOT" },
    comestible = {
        kind = "FOOD",
        shelf_life = "2 days",
        calories = 330,
        fun = 8,
    },
}

ccb.content.define_item {
    id = "regional_sonoran_machaca",
    name = ccb.content.plural_text("portion of Sonoran machaca", "portions of Sonoran machaca"),
    description = ccb.content.text("Salted dried beef shredded into fibers, sold as a pantry staple in northern Mexico."),
    mass = "85 g",
    volume = "250 ml",
    price = "5 USD",
    survival_price = "1 USD",
    materials = { "cured_meat" },
    symbol = "%",
    color = "brown",
    stackable = true,
    default_container = "bag_plastic_small",
    comestible = {
        kind = "FOOD",
        shelf_life = "42 days",
        calories = 275,
        fun = 3,
    },
}

ccb.content.define_item {
    id = "regional_chicken_mole_poblano",
    name = ccb.content.plural_text("serving of chicken mole poblano", "servings of chicken mole poblano"),
    description = ccb.content.text("Chicken in a thick Puebla style sauce of chiles, spices, and a little chocolate."),
    mass = "195 g",
    volume = "270 ml",
    price = "5 USD",
    survival_price = "1 USD",
    materials = { "flesh" },
    symbol = "%",
    color = "brown",
    stackable = true,
    flags = { "EATEN_HOT" },
    comestible = {
        kind = "FOOD",
        shelf_life = "2 days",
        calories = 380,
        fun = 8,
    },
}

ccb.content.define_item {
    id = "regional_green_chile_stew",
    name = ccb.content.plural_text("serving of green chile stew", "servings of green chile stew"),
    description = ccb.content.text("A New Mexican style stew with green chile, potato, and chunks of pork."),
    mass = "230 g",
    volume = "315 ml",
    price = "5 USD",
    survival_price = "1 USD",
    materials = { "flesh" },
    symbol = "%",
    color = "brown",
    stackable = true,
    flags = { "EATEN_HOT" },
    comestible = {
        kind = "FOOD",
        shelf_life = "2 days",
        calories = 320,
        fun = 8,
    },
}

ccb.content.define_item {
    id = "regional_upper_peninsula_pasty",
    name = ccb.content.plural_text("Upper Peninsula pasty", "Upper Peninsula pasties"),
    description = ccb.content.text("A Michigan hand pie filled with beef, potato, onion, and root vegetables."),
    mass = "240 g",
    volume = "350 ml",
    price = "5 USD",
    survival_price = "1 USD",
    materials = { "wheat" },
    symbol = "%",
    color = "brown",
    stackable = true,
    comestible = {
        kind = "FOOD",
        shelf_life = "2 days",
        calories = 490,
        fun = 8,
    },
}

ccb.content.define_item {
    id = "regional_louisiana_gumbo",
    name = ccb.content.plural_text("serving of Louisiana gumbo", "servings of Louisiana gumbo"),
    description = ccb.content.text("Dark roux, sausage, fish, and the Louisiana trinity of onion, celery, and bell pepper, served with rice."),
    mass = "250 g",
    volume = "320 ml",
    price = "5 USD",
    survival_price = "1 USD",
    materials = { "flesh" },
    symbol = "%",
    color = "brown",
    stackable = true,
    flags = { "EATEN_HOT" },
    comestible = {
        kind = "FOOD",
        shelf_life = "2 days",
        calories = 360,
        fun = 8,
    },
}
