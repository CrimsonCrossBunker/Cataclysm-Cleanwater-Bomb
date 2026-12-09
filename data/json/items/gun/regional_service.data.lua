local ccb = require("ccb")

ccb.content.define_item {
    id = "c7a2",
    copy_from = "bren2_556",
    looks_like = "bren2_556",
    name = ccb.content.text("C7A2 service rifle"),
    description = ccb.content.text("A Canadian issue rifle in a green and black finish."),
    variants = {},
    gun = {
        modes = {
            { id = "DEFAULT", label = ccb.content.text("semi-auto"), quantity = 1 },
            { id = "AUTO", label = ccb.content.text("auto-rpm"), rpm = 750 },
        },
        default_mods = { "adjustable_stock" },
    },
    inheritance = {
        add = {
            mod_locations = {
                { id = "stock", count = 1 },
            },
        },
    },
}

ccb.content.define_item {
    id = "c8a3",
    copy_from = "bren2_556",
    looks_like = "bren2_556",
    name = ccb.content.text("C8A3 carbine"),
    description = ccb.content.text("A compact Canadian service carbine with a collapsible stock."),
    variants = {},
    gun = {
        modes = {
            { id = "DEFAULT", label = ccb.content.text("semi-auto"), quantity = 1 },
            { id = "AUTO", label = ccb.content.text("auto-rpm"), rpm = 750 },
        },
        default_mods = { "adjustable_stock" },
    },
    inheritance = {
        add = {
            mod_locations = {
                { id = "stock", count = 1 },
            },
        },
    },
}

ccb.content.define_item {
    id = "c9a2",
    copy_from = "m249",
    looks_like = "m249",
    name = ccb.content.text("C9A2 light machine gun"),
    description = ccb.content.text("A Canadian service light machine gun with green furniture."),
}

ccb.content.define_item {
    id = "c6a1",
    copy_from = "m240",
    looks_like = "m240",
    name = ccb.content.text("C6A1 general-purpose machine gun"),
    description = ccb.content.text("A Canadian issue general-purpose machine gun."),
}

ccb.content.define_item {
    id = "fx05",
    copy_from = "bren2_556",
    looks_like = "bren2_556",
    name = ccb.content.text("FX-05 Xiuhcoatl rifle"),
    description = ccb.content.text("A Mexican army rifle with a distinctive angular receiver."),
    variants = {},
    gun = {
        modes = {
            { id = "DEFAULT", label = ccb.content.text("semi-auto"), quantity = 1 },
            { id = "AUTO", label = ccb.content.text("auto-rpm"), rpm = 750 },
        },
        default_mods = { "folding_stock" },
    },
}

ccb.content.define_item {
    id = "fx05_patrol",
    copy_from = "bren2_556",
    looks_like = "bren2_556",
    name = ccb.content.text("FX-05 patrol carbine"),
    description = ccb.content.text("A semiautomatic patrol carbine from the Mexican FX-05 family."),
    variants = {},
    gun = { default_mods = { "folding_stock" } },
}
