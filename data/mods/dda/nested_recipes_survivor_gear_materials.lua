local ccb = require("ccb")

return function(add_group)
    add_group({
        id = "nested_lc_light_leg_guards",
        name = ccb.content.text("mild steel light leg guards"),
        description = ccb.content.text("Recipes related to constructing light leg guards from mild steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_lc_light_leg_guard", "xl_armor_lc_light_leg_guard" })
    add_group({
        id = "nested_mc_light_leg_guards",
        name = ccb.content.text("medium steel light leg guards"),
        description = ccb.content.text("Recipes related to constructing light leg guards from medium steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_mc_light_leg_guard", "xl_armor_mc_light_leg_guard" })
    add_group({
        id = "nested_hc_light_leg_guards",
        name = ccb.content.text("high steel light leg guards"),
        description = ccb.content.text("Recipes related to constructing light leg guards from high steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_hc_light_leg_guard", "xl_armor_hc_light_leg_guard" })
    add_group({
        id = "nested_ch_light_leg_guards",
        name = ccb.content.text("hardened steel light leg guards"),
        description = ccb.content.text("Recipes related to constructing light leg guards from hardened steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_ch_light_leg_guard", "xl_armor_ch_light_leg_guard" })
    add_group({
        id = "nested_qt_light_leg_guards",
        name = ccb.content.text("tempered steel light leg guards"),
        description = ccb.content.text("Recipes related to constructing light leg guards from tempered steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_qt_light_leg_guard", "xl_armor_qt_light_leg_guard" })
    add_group({
        id = "nested_all_light_leg_guards",
        name = ccb.content.text("steel light leg guards"),
        description = ccb.content.text("Recipes related to constructing light leg guards from various types of steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "nested_lc_light_leg_guards", "nested_mc_light_leg_guards",
        "nested_hc_light_leg_guards", "nested_ch_light_leg_guards", "nested_qt_light_leg_guards",
    })
    add_group({
        id = "nested_lc_leg_guards",
        name = ccb.content.text("mild steel leg guards"),
        description = ccb.content.text("Recipes related to constructing leg guards from mild steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_lc_leg_guard", "xl_armor_lc_leg_guard" })
    add_group({
        id = "nested_mc_leg_guards",
        name = ccb.content.text("medium steel leg guards"),
        description = ccb.content.text("Recipes related to constructing leg guards from medium steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_mc_leg_guard", "xl_armor_mc_leg_guard" })
    add_group({
        id = "nested_hc_leg_guards",
        name = ccb.content.text("high steel leg guards"),
        description = ccb.content.text("Recipes related to constructing leg guards from high steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_hc_leg_guard", "xl_armor_hc_leg_guard" })
    add_group({
        id = "nested_ch_leg_guards",
        name = ccb.content.text("hardened steel leg guards"),
        description = ccb.content.text("Recipes related to constructing leg guards from hardened steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_ch_leg_guard", "xl_armor_ch_leg_guard" })
    add_group({
        id = "nested_qt_leg_guards",
        name = ccb.content.text("tempered steel leg guards"),
        description = ccb.content.text("Recipes related to constructing leg guards from tempered steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_qt_leg_guard", "xl_armor_qt_leg_guard" })
    add_group({
        id = "nested_all_leg_guards",
        name = ccb.content.text("steel leg guards"),
        description = ccb.content.text("Recipes related to constructing leg guards from various types of steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "nested_lc_leg_guards", "nested_mc_leg_guards", "nested_hc_leg_guards",
        "nested_ch_leg_guards", "nested_qt_leg_guards",
    })
    add_group({
        id = "nested_lc_heavy_leg_guards",
        name = ccb.content.text("mild steel heavy leg guards"),
        description = ccb.content.text("Recipes related to constructing heavy leg guards from mild steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_lc_heavy_leg_guard", "xl_armor_lc_heavy_leg_guard" })
    add_group({
        id = "nested_mc_heavy_leg_guards",
        name = ccb.content.text("medium steel heavy leg guards"),
        description = ccb.content.text("Recipes related to constructing heavy leg guards from medium steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_mc_heavy_leg_guard", "xl_armor_mc_heavy_leg_guard" })
    add_group({
        id = "nested_hc_heavy_leg_guards",
        name = ccb.content.text("high steel heavy leg guards"),
        description = ccb.content.text("Recipes related to constructing heavy leg guards from high steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_hc_heavy_leg_guard", "xl_armor_hc_heavy_leg_guard" })
    add_group({
        id = "nested_ch_heavy_leg_guards",
        name = ccb.content.text("hardened steel heavy leg guards"),
        description = ccb.content.text("Recipes related to constructing heavy leg guards from hardened steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_ch_heavy_leg_guard", "xl_armor_ch_heavy_leg_guard" })
    add_group({
        id = "nested_qt_heavy_leg_guards",
        name = ccb.content.text("tempered steel heavy leg guards"),
        description = ccb.content.text("Recipes related to constructing heavy leg guards from tempered steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_qt_heavy_leg_guard", "xl_armor_qt_heavy_leg_guard" })
    add_group({
        id = "nested_all_heavy_leg_guards",
        name = ccb.content.text("steel heavy leg guards"),
        description = ccb.content.text("Recipes related to constructing heavy leg guards from various types of steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "nested_lc_heavy_leg_guards", "nested_mc_heavy_leg_guards",
        "nested_hc_heavy_leg_guards", "nested_ch_heavy_leg_guards", "nested_qt_heavy_leg_guards",
    })
    add_group({
        id = "nested_all_steel_leg_guards",
        name = ccb.content.text("steel leg guards"),
        description = ccb.content.text("Recipes related to constructing different thicknesses of leg guards from various types of steel."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_LEGS",
        activity_level = 4,
    }, {
        "nested_all_heavy_leg_guards", "nested_all_leg_guards", "nested_all_light_leg_guards",
    })
    add_group({
        id = "nested_arm_splint",
        name = ccb.content.text("arm splints"),
        description = ccb.content.text("Recipes related to constructing various shapes and sizes of arm splints."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "arm_splint", "arm_xlsplint", "arm_xs_splint" })
    add_group({
        id = "nested_leg_splint",
        name = ccb.content.text("leg splints"),
        description = ccb.content.text("Recipes related to constructing various shapes and sizes of leg splints."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "leg_splint", "leg_xlsplint", "leg_xs_splint" })
    add_group({
        id = "nested_splints",
        name = ccb.content.text("splints"),
        description = ccb.content.text("Recipes related to constructing various shapes and sizes of splints."),
        category = "CC_OTHER",
        subcategory = "CSC_OTHER_MEDICAL",
        activity_level = 4,
    }, { "nested_arm_splint", "nested_leg_splint" })
    add_group({
        id = "nested_bandages",
        name = ccb.content.text("bandages"),
        description = ccb.content.text("Recipes related to crafting variations of bandages."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "bandages", "bandages_makeshift", "bandages_makeshift_with_tool",
        "bandages_makeshift_bleached", "bandages_makeshift_boiled", "adhesive_bandages",
    })
    add_group({
        id = "nested_tourniquets",
        name = ccb.content.text("tourniquets"),
        description = ccb.content.text("Recipes related to crafting different kinds of tourniquets."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "tourniquet_upper" })
    add_group({
        id = "nested_hemostatic",
        name = ccb.content.text("hemostatic compounds"),
        description = ccb.content.text("Recipes related to creating different hemostatic compounds."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "quikclot", "quikclot_from_alder" })
    add_group({
        id = "nested_bleedcontrol",
        name = ccb.content.text("bleeding control"),
        description = ccb.content.text("Recipes that create items used to stop or slow blood loss."),
        category = "CC_OTHER",
        subcategory = "CSC_OTHER_MEDICAL",
        activity_level = 4,
    }, { "nested_bandages", "nested_tourniquets", "nested_hemostatic" })
    add_group({
        id = "nested_antiseptics",
        name = ccb.content.text("antiseptics"),
        description = ccb.content.text("Recipes related to crafting different kinds of antiseptics."),
        category = "CC_OTHER",
        subcategory = "CSC_OTHER_MEDICAL",
        activity_level = 4,
    }, {
        "disinfectant_makeshift", "wintergreen_oil", "thyme_oil", "disinrag",
        "disincotton_ball", "cattail_jelly",
    })
    add_group({
        id = "nested_deflated_tires",
        name = ccb.content.text("deflated tires"),
        description = ccb.content.text("Recipes related to taking the air out of tires."),
        category = "CC_OTHER",
        subcategory = "CSC_OTHER_VEHICLE",
        activity_level = 4,
    }, {
        "deflated_wheel", "deflated_wheel_slick", "deflated_wheel_motorbike",
        "deflated_wheel_motorbike_or", "deflated_wheel_wide", "deflated_wheel_wide_or",
        "deflated_wheel_bicycle", "deflated_wheel_bicycle_or",
    })
    add_group({
        id = "nested_filled_tires",
        name = ccb.content.text("inflated tires"),
        description = ccb.content.text("Recipes related to inflating tires."),
        category = "CC_OTHER",
        subcategory = "CSC_OTHER_VEHICLE",
        activity_level = 4,
    }, {
        "wheel", "wheel_slick", "wheel_motorbike", "wheel_motorbike_or", "wheel_wide",
        "wheel_wide_or", "wheel_bicycle", "wheel_bicycle_or",
    })
    add_group({
        id = "nested_survivor_jumpsuits",
        name = ccb.content.text("handmade combat suits"),
        description = ccb.content.text("Recipes related to constructing custom-made jumpsuits meant to keep the wearer safe from harm."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "survivor_jumpsuit", "xssurvivor_jumpsuit", "xlsurvivor_jumpsuit" })
    add_group({
        id = "nested_light_survivor_jumpsuits",
        name = ccb.content.text("handmade summer suits"),
        description = ccb.content.text("Recipes related to constructing custom-made jumpsuits meant to keep the wearer safe from harm while still being flexible."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "lsurvivor_jumpsuit", "xs_lsurvivor_jumpsuit", "xl_lsurvivor_jumpsuit" })
    add_group({
        id = "nested_heavy_survivor_jumpsuits",
        name = ccb.content.text("handmade hazard suits"),
        description = ccb.content.text("Recipes related to constructing custom-made jumpsuits meant for both harm and chemical hazards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "hsurvivor_jumpsuit", "xs_hsurvivor_jumpsuit", "xl_hsurvivor_jumpsuit" })
    add_group({
        id = "nested_winter_survivor_jumpsuits",
        name = ccb.content.text("handmade winter suits"),
        description = ccb.content.text("Recipes related to constructing custom-made jumpsuits meant to keep the wearer safe from harm and freezing cold temperatures."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "wsurvivor_jumpsuit_nofur", "xs_wsurvivor_jumpsuit_nofur",
        "xl_wsurvivor_jumpsuit_nofur", "wsurvivor_jumpsuit", "xs_wsurvivor_jumpsuit",
        "xl_wsurvivor_jumpsuit",
    })
    add_group({
        id = "nested_all_survivor_jumpsuits",
        name = ccb.content.text("handmade reinforced jumpsuits"),
        description = ccb.content.text("Recipes related to constructing custom-made jumpsuits meant to keep the wearer safe from various types of harm."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "nested_survivor_jumpsuits", "nested_light_survivor_jumpsuits",
        "nested_heavy_survivor_jumpsuits", "nested_winter_survivor_jumpsuits",
        "nested_nomadjumpsuits",
    })
    add_group({
        id = "nested_quivers",
        name = ccb.content.text("quivers"),
        description = ccb.content.text("Recipes related to constructing different kinds of quivers to hold arrows."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_STORAGE",
        activity_level = 2,
    }, {
        "quiver_takedown_bow", "quiver", "quiver_birchbark", "quiver_large",
        "quiver_large_birchbark", "nylon_quiver", "pipe_quiver", "pipe_quiver_large",
        "quiver_simple_cloth",
    })
    add_group({
        id = "nested_steel_wires",
        name = ccb.content.text("steel wires"),
        description = ccb.content.text("Recipes related to constructing different qualities of steel wires."),
        category = "CC_OTHER",
        subcategory = "CSC_OTHER_MATERIALS",
        activity_level = 2,
    }, {
        "lc_wire", "lc_wire_wire_draw_machine", "mc_wire", "mc_wire_wire_draw_machine",
        "hc_wire", "hc_wire_wire_draw_machine", "ch_wire", "ch_wire_wire_draw_machine",
        "qt_wire", "qt_wire_wire_draw_machine",
    })
    add_group({
        id = "nested_frames",
        name = ccb.content.text("vehicle frames"),
        description = ccb.content.text("Recipes related to constructing different kinds of vehicle frames."),
        category = "CC_OTHER",
        subcategory = "CSC_OTHER_PARTS",
        activity_level = 2,
    }, {
        "foldxlframe", "foldwoodframe", "xlframe", "foldframe", "hdframe", "frame",
        "frame_wood", "frame_wood_light",
    })
    add_group({
        id = "nested_flours",
        name = ccb.content.text("flours"),
        description = ccb.content.text("Recipes related to grinding down ingredients to make different kinds of flour."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_OTHER",
        activity_level = 2,
    }, {
        "flour", "flour_with_from_food_processor", "flour_mortar", "flour_wheat_free",
        "flour_wheat_free_with_from_food_processor", "flour_wheat_free_mortar", "bread_flour",
        "bread_flour_with_from_food_processor",
    })
    add_group({
        id = "nested_steel_lump",
        name = ccb.content.text("lumps of steel"),
        description = ccb.content.text("Recipes related to forging steel into different quality lumps."),
        category = "CC_OTHER",
        subcategory = "CSC_OTHER_MATERIALS",
        activity_level = 2,
    }, {
        "steel_lump", "steel_lump_from_other_steel", "budget_steel_lump",
        "budget_steel_lump_from_scrap", "lc_steel_lump", "mc_steel_lump", "hc_steel_lump",
    })
    add_group({
        id = "nested_steel_chunk",
        name = ccb.content.text("chunks of steel"),
        description = ccb.content.text("Recipes related to forging steel into different quality chunks."),
        category = "CC_OTHER",
        subcategory = "CSC_OTHER_MATERIALS",
        activity_level = 2,
    }, {
        "steel_chunk", "mc_steel_chunk_primitive", "ch_steel_chunk_primitive",
        "qt_steel_chunk_primitive", "steel_chunk_primitive_decarburizing",
        "steel_chunk_primitive_scrap_refining", "budget_steel_chunk",
    })
    add_group({
        id = "nested_metal_bars",
        name = ccb.content.text("metal bars"),
        description = ccb.content.text("Recipes related to processing bar stock into smaller sizes."),
        category = "CC_OTHER",
        subcategory = "CSC_OTHER_MATERIALS",
        activity_level = 1,
    }, {
        "small_aluminum_bar_round", "small_lc_steel_bar_round", "small_mc_steel_bar_round",
        "small_hc_steel_bar_round",
    })
    add_group({
        id = "nested_lc_sabatons",
        name = ccb.content.text("mild steel sabatons"),
        description = ccb.content.text("Recipes related to constructing sabatons from mild steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "xl_lc_sabaton", "lc_sabaton" })
    add_group({
        id = "nested_mc_sabatons",
        name = ccb.content.text("medium steel sabatons"),
        description = ccb.content.text("Recipes related to constructing sabatons from medium steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "xl_mc_sabaton", "mc_sabaton" })
    add_group({
        id = "nested_hc_sabatons",
        name = ccb.content.text("high steel sabatons"),
        description = ccb.content.text("Recipes related to constructing sabatons from high steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "xl_hc_sabaton", "hc_sabaton" })
    add_group({
        id = "nested_ch_sabatons",
        name = ccb.content.text("hardened steel sabatons"),
        description = ccb.content.text("Recipes related to constructing sabatons from hardened steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "xl_ch_sabaton", "ch_sabaton" })
    add_group({
        id = "nested_qt_sabatons",
        name = ccb.content.text("tempered steel sabatons"),
        description = ccb.content.text("Recipes related to constructing sabatons from tempered steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "xl_qt_sabaton", "qt_sabaton" })
    add_group({
        id = "nested_all_sabatons",
        name = ccb.content.text("steel sabatons"),
        description = ccb.content.text("Recipes related to constructing sabatons from different qualities of steel."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_FEET",
        activity_level = 4,
    }, {
        "nested_lc_sabatons", "nested_mc_sabatons", "nested_hc_sabatons", "nested_ch_sabatons",
        "nested_qt_sabatons",
    })
    add_group({
        id = "nested_compact_currency",
        name = ccb.content.text("bundled currency"),
        description = ccb.content.text("Recipes related to creating fat stacks of currency."),
        category = "CC_OTHER",
        subcategory = "CSC_OTHER_OTHER",
        activity_level = 1,
    }, {
        "money_strap_one", "money_strap_two", "money_strap_five", "money_strap_ten",
        "money_strap_twenty", "money_strap_fifty", "money_strap_hundred", "money_strap_FMCNote",
        "money_bundle_one", "money_bundle_two", "money_bundle_five", "money_bundle_ten",
        "money_bundle_twenty", "money_bundle_fifty", "money_bundle_hundred",
        "money_bundle_FMCNote",
    })
    add_group({
        id = "nested_hood_wsurvivor",
        name = ccb.content.text("handmade winter hoods"),
        description = ccb.content.text("Recipes related to constructing various sizes of specialized hoods designed to protect the wearer and keep them warm in freezing temperatures."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "hood_wsurvivor_nofur", "xs_hood_wsurvivor_nofur", "xl_hood_wsurvivor_nofur",
        "hood_wsurvivor", "xs_hood_wsurvivor", "xl_hood_wsurvivor",
    })
    add_group({
        id = "nested_hood_survivor",
        name = ccb.content.text("handmade traveler hoods"),
        description = ccb.content.text("Recipes related to constructing various sizes of specialized hoods designed to protect the wearer."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "hood_survivor", "hood_xssurvivor", "hood_xlsurvivor" })
    add_group({
        id = "nested_all_hood_survivor",
        name = ccb.content.text("handmade reinforced hoods"),
        description = ccb.content.text("Recipes related to constructing various types and sizes of specialized hoods designed to protect the wearer."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_HEAD",
        activity_level = 2,
    }, { "nested_hood_survivor", "nested_hood_wsurvivor" })
    add_group({
        id = "nested_lc_chainmail_hood",
        name = ccb.content.text("mild steel chain coifs"),
        description = ccb.content.text("Recipes related to constructing various sizes of chainmail hoods designed to protect the wearer."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "lc_chainmail_hood", "xl_lc_chainmail_hood", "xs_lc_chainmail_hood" })
    add_group({
        id = "nested_mc_chainmail_hood",
        name = ccb.content.text("medium steel chain coifs"),
        description = ccb.content.text("Recipes related to constructing various sizes of chainmail hoods designed to protect the wearer."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "mc_chainmail_hood", "xl_mc_chainmail_hood", "xs_mc_chainmail_hood" })
    add_group({
        id = "nested_hc_chainmail_hood",
        name = ccb.content.text("high steel chain coifs"),
        description = ccb.content.text("Recipes related to constructing various sizes of chainmail hoods designed to protect the wearer."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "hc_chainmail_hood", "xl_hc_chainmail_hood", "xs_hc_chainmail_hood" })
    add_group({
        id = "nested_ch_chainmail_hood",
        name = ccb.content.text("hardened steel chain coifs"),
        description = ccb.content.text("Recipes related to constructing various sizes of chainmail hoods designed to protect the wearer."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "ch_chainmail_hood", "xl_ch_chainmail_hood", "xs_ch_chainmail_hood" })
    add_group({
        id = "nested_qt_chainmail_hood",
        name = ccb.content.text("tempered steel chain coifs"),
        description = ccb.content.text("Recipes related to constructing various sizes of chainmail hoods designed to protect the wearer."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "qt_chainmail_hood", "xl_qt_chainmail_hood", "xs_qt_chainmail_hood" })
    add_group({
        id = "nested_all_chainmail_hood",
        name = ccb.content.text("steel chain coifs"),
        description = ccb.content.text("Recipes related to constructing various types and sizes of chainmail hoods designed to protect the wearer."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_HEAD",
        activity_level = 2,
    }, {
        "nested_lc_chainmail_hood", "nested_mc_chainmail_hood", "nested_hc_chainmail_hood",
        "nested_ch_chainmail_hood", "nested_qt_chainmail_hood",
    })
    add_group({
        id = "nested_mask_gas",
        name = ccb.content.text("gas masks"),
        description = ccb.content.text("Recipes related to constructing various shapes and sizes of gas masks."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_HEAD",
        activity_level = 2,
    }, {
        "mask_gas", "mask_gas_xl", "mask_gas_xl_expand-existing", "mask_gas_xs",
        "mask_gas_xs_shrink-existing",
    })
    add_group({
        id = "nested_rebreather",
        name = ccb.content.text("rebreathers"),
        description = ccb.content.text("Recipes related to constructing various shapes and sizes of rebreathers."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_HEAD",
        activity_level = 2,
    }, {
        "rebreather", "rebreather_xl", "rebreather_xl_mod_existing", "rebreather_xs",
        "rebreather_xs_mod_existing",
    })
    add_group({
        id = "nested_mask_survivor",
        name = ccb.content.text("handmade basic gas masks"),
        description = ccb.content.text("Recipes related to constructing various sizes of standard handmade gas masks."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "mask_survivor", "mask_survivorxs", "mask_survivorxl" })
    add_group({
        id = "nested_mask_fsurvivor",
        name = ccb.content.text("handmade firemasks"),
        description = ccb.content.text("Recipes related to constructing various sizes of handmade gas masks designed to withstand heavy smoke and fires."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "mask_fsurvivor", "mask_fsurvivorxs", "mask_fsurvivorxl" })
    add_group({
        id = "nested_mask_h20survivor",
        name = ccb.content.text("handmade divemasks"),
        description = ccb.content.text("Recipes related to constructing various sizes of handmade divemasks designed to protect the wearer and allow them to breath underwater."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "mask_h20survivor", "mask_h20survivorxs", "mask_h20survivorxl" })
    add_group({
        id = "nested_mask_hsurvivor",
        name = ccb.content.text("handmade reinforced gas masks"),
        description = ccb.content.text("Recipes related to constructing various sizes of heavy handmade gas masks."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "mask_hsurvivor", "mask_hsurvivorxl", "mask_hsurvivorxs" })
    add_group({
        id = "nested_mask_lsurvivor",
        name = ccb.content.text("handmade half gas masks"),
        description = ccb.content.text("Recipes related to constructing various sizes of handmade half gas masks that do not cover the eyes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "mask_lsurvivor", "mask_lsurvivorxl", "mask_lsurvivorxs" })
    add_group({
        id = "nested_all_mask_survivor",
        name = ccb.content.text("handmade gas masks"),
        description = ccb.content.text("Recipes related to constructing various kinds of handmade gas masks."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_HEAD",
        activity_level = 2,
    }, {
        "nested_mask_survivor", "nested_mask_fsurvivor", "nested_mask_hsurvivor",
        "nested_mask_lsurvivor", "nested_mask_h20survivor",
    })
    add_group({
        id = "nested_lc_chainmail_vest",
        name = ccb.content.text("mild steel chain vest"),
        description = ccb.content.text("Recipes related to constructing various sizes of chainmail vests."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "lc_chainmail_vest", "xs_lc_chainmail_vest", "xl_lc_chainmail_vest" })
    add_group({
        id = "nested_mc_chainmail_vest",
        name = ccb.content.text("medium steel chain vest"),
        description = ccb.content.text("Recipes related to constructing various sizes of chainmail vests."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "mc_chainmail_vest", "xs_mc_chainmail_vest", "xl_mc_chainmail_vest" })
    add_group({
        id = "nested_hc_chainmail_vest",
        name = ccb.content.text("high steel chain vest"),
        description = ccb.content.text("Recipes related to constructing various sizes of chainmail vests."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "hc_chainmail_vest", "xs_hc_chainmail_vest", "xl_hc_chainmail_vest" })
    add_group({
        id = "nested_ch_chainmail_vest",
        name = ccb.content.text("hardened steel chain vest"),
        description = ccb.content.text("Recipes related to constructing various sizes of chainmail vests."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "ch_chainmail_vest", "xs_ch_chainmail_vest", "xl_ch_chainmail_vest" })
    add_group({
        id = "nested_qt_chainmail_vest",
        name = ccb.content.text("tempered steel chain vest"),
        description = ccb.content.text("Recipes related to constructing various sizes of chainmail vests."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "qt_chainmail_vest", "xs_qt_chainmail_vest", "xl_qt_chainmail_vest" })
    add_group({
        id = "nested_all_chainmail_vest",
        name = ccb.content.text("steel chain vests"),
        description = ccb.content.text("Recipes related to constructing various sizes of chainmail vests."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_TORSO",
        activity_level = 2,
    }, {
        "nested_lc_chainmail_vest", "nested_mc_chainmail_vest", "nested_hc_chainmail_vest",
        "nested_ch_chainmail_vest", "nested_qt_chainmail_vest",
    })
    add_group({
        id = "nested_gambeson_full",
        name = ccb.content.text("full padded gambesons"),
        description = ccb.content.text("Recipes related to constructing gambesons that cover the torso and arms."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "gambeson", "gambeson_xs", "xl_gambeson" })
    add_group({
        id = "nested_gambeson_vest",
        name = ccb.content.text("gambeson vests"),
        description = ccb.content.text("Recipes related to constructing padded gambesons without sleeves."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "gambeson_vest", "gambeson_vest_xs", "xl_gambeson_vest" })
    add_group({
        id = "nested_all_gambeson",
        name = ccb.content.text("padded gambesons"),
        description = ccb.content.text("Recipes related to constructing padded gambesons."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_TORSO",
        activity_level = 2,
    }, { "nested_gambeson_full", "nested_gambeson_vest" })
    add_group({
        id = "nested_all_arming_pants",
        name = ccb.content.text("padded arming pants"),
        description = ccb.content.text("Recipes related to constructing padded arming pants."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_LEGS",
        activity_level = 2,
    }, { "gambeson_pants", "xl_gambeson_pants", "gambeson_pants_xs" })
    add_group({
        id = "nested_all_gambeson_hoods",
        name = ccb.content.text("padded gambeson hoods"),
        description = ccb.content.text("Recipes related to constructing padded gambeson hoods."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_HEAD",
        activity_level = 2,
    }, { "gambeson_hood", "xl_gambeson_hood", "xs_gambeson_hood" })
    add_group({
        id = "nested_gloves_wsurvivor",
        name = ccb.content.text("handmade winter gauntlets"),
        description = ccb.content.text("Recipes related to constructing various sizes of handmade winter gauntlets."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "gloves_wsurvivor_nofur", "xs_gloves_wsurvivor_nofur", "xl_gloves_wsurvivor_nofur",
        "gloves_wsurvivor", "xs_gloves_wsurvivor", "xl_gloves_wsurvivor",
    })
    add_group({
        id = "nested_gloves_survivor",
        name = ccb.content.text("handmade hazard gloves"),
        description = ccb.content.text("Recipes related to constructing various sizes of handmade hazard gloves."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "gloves_survivor", "xs_gloves_survivor", "xl_gloves_survivor" })
    add_group({
        id = "nested_all_gloves_survivor",
        name = ccb.content.text("handmade protective gloves"),
        description = ccb.content.text("Recipes related to various sizes and types of durable gloves specialized for tasks like acid resistance or cold weather."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_HANDS",
        activity_level = 2,
    }, { "nested_gloves_survivor", "nested_gloves_wsurvivor" })
    add_group({
        id = "nested_lc_chainmail_hands",
        name = ccb.content.text("mild steel chain gloves"),
        description = ccb.content.text("Recipes related to constructing various sizes of chain gloves."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "lc_chainmail_hands", "xs_lc_chainmail_hands", "xl_lc_chainmail_hands" })
    add_group({
        id = "nested_mc_chainmail_hands",
        name = ccb.content.text("medium steel chain gloves"),
        description = ccb.content.text("Recipes related to constructing various sizes of chain gloves."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "mc_chainmail_hands", "xs_mc_chainmail_hands", "xl_mc_chainmail_hands" })
    add_group({
        id = "nested_hc_chainmail_hands",
        name = ccb.content.text("high steel chain gloves"),
        description = ccb.content.text("Recipes related to constructing various sizes of chain gloves."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "hc_chainmail_hands", "xs_hc_chainmail_hands", "xl_hc_chainmail_hands" })
    add_group({
        id = "nested_ch_chainmail_hands",
        name = ccb.content.text("hardened steel chain gloves"),
        description = ccb.content.text("Recipes related to constructing various sizes of chain gloves."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "ch_chainmail_hands", "xs_ch_chainmail_hands", "xl_ch_chainmail_hands" })
    add_group({
        id = "nested_qt_chainmail_hands",
        name = ccb.content.text("tempered steel chain gloves"),
        description = ccb.content.text("Recipes related to constructing various sizes of chain gloves."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "qt_chainmail_hands", "xs_qt_chainmail_hands", "xl_qt_chainmail_hands" })
    add_group({
        id = "nested_all_chainmail_hands",
        name = ccb.content.text("steel chain gloves"),
        description = ccb.content.text("Recipes related to constructing various types and sizes of chain gloves."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_HANDS",
        activity_level = 2,
    }, {
        "nested_lc_chainmail_hands", "nested_mc_chainmail_hands", "nested_hc_chainmail_hands",
        "nested_ch_chainmail_hands", "nested_qt_chainmail_hands",
    })
    add_group({
        id = "nested_lc_chainmail_arms",
        name = ccb.content.text("mild steel chain sleeves"),
        description = ccb.content.text("Recipes related to constructing various sizes of chain sleeves."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "lc_chainmail_arms", "xs_lc_chainmail_arms", "xl_lc_chainmail_arms" })
    add_group({
        id = "nested_mc_chainmail_arms",
        name = ccb.content.text("medium steel chain sleeves"),
        description = ccb.content.text("Recipes related to constructing various sizes of chain sleeves."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "mc_chainmail_arms", "xs_mc_chainmail_arms", "xl_mc_chainmail_arms" })
    add_group({
        id = "nested_hc_chainmail_arms",
        name = ccb.content.text("high steel chain sleeves"),
        description = ccb.content.text("Recipes related to constructing various sizes of chain sleeves."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "hc_chainmail_arms", "xs_hc_chainmail_arms", "xl_hc_chainmail_arms" })
    add_group({
        id = "nested_ch_chainmail_arms",
        name = ccb.content.text("hardened steel chain sleeves"),
        description = ccb.content.text("Recipes related to constructing various sizes of chain sleeves."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "ch_chainmail_arms", "xs_ch_chainmail_arms", "xl_ch_chainmail_arms" })
    add_group({
        id = "nested_qt_chainmail_arms",
        name = ccb.content.text("tempered steel chain sleeves"),
        description = ccb.content.text("Recipes related to constructing various sizes of chain sleeves."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "qt_chainmail_arms", "xs_qt_chainmail_arms", "xl_qt_chainmail_arms" })
    add_group({
        id = "nested_all_chainmail_arms",
        name = ccb.content.text("steel chain sleeves"),
        description = ccb.content.text("Recipes related to constructing various sizes of chain sleeves."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_ARMS",
        activity_level = 2,
    }, {
        "nested_lc_chainmail_arms", "nested_mc_chainmail_arms", "nested_hc_chainmail_arms",
        "nested_ch_chainmail_arms", "nested_qt_chainmail_arms",
    })
    add_group({
        id = "nested_lc_chainmail_legs",
        name = ccb.content.text("mild steel chain legs"),
        description = ccb.content.text("Recipes related to constructing various sizes of chainmail leggings."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "lc_chainmail_legs", "xs_lc_chainmail_legs", "xl_lc_chainmail_legs" })
    add_group({
        id = "nested_mc_chainmail_legs",
        name = ccb.content.text("medium steel chain legs"),
        description = ccb.content.text("Recipes related to constructing various sizes of chainmail leggings."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "mc_chainmail_legs", "xs_mc_chainmail_legs", "xl_mc_chainmail_legs" })
    add_group({
        id = "nested_hc_chainmail_legs",
        name = ccb.content.text("high steel chain legs"),
        description = ccb.content.text("Recipes related to constructing various sizes of chainmail leggings."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "hc_chainmail_legs", "xs_hc_chainmail_legs", "xl_hc_chainmail_legs" })
    add_group({
        id = "nested_ch_chainmail_legs",
        name = ccb.content.text("hardened steel chain legs"),
        description = ccb.content.text("Recipes related to constructing various sizes of chainmail leggings."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "ch_chainmail_legs", "xs_ch_chainmail_legs", "xl_ch_chainmail_legs" })
    add_group({
        id = "nested_qt_chainmail_legs",
        name = ccb.content.text("tempered steel chain legs"),
        description = ccb.content.text("Recipes related to constructing various sizes of chainmail leggings."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "qt_chainmail_legs", "xs_qt_chainmail_legs", "xl_qt_chainmail_legs" })
    add_group({
        id = "nested_all_chainmail_legs",
        name = ccb.content.text("steel chain legs"),
        description = ccb.content.text("Recipes related to constructing various sizes and types of chainmail leggings."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_LEGS",
        activity_level = 2,
    }, {
        "nested_lc_chainmail_legs", "nested_mc_chainmail_legs", "nested_hc_chainmail_legs",
        "nested_ch_chainmail_legs", "nested_qt_chainmail_legs",
    })
    add_group({
        id = "nested_lc_chainmail_half_legs",
        name = ccb.content.text("mild steel chain half-legs"),
        description = ccb.content.text("Recipes related to constructing various sizes of partial chainmail leggings."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "lc_chainmail_half_legs", "xs_lc_chainmail_half_legs", "xl_lc_chainmail_half_legs",
    })
    add_group({
        id = "nested_mc_chainmail_half_legs",
        name = ccb.content.text("medium steel chain half-legs"),
        description = ccb.content.text("Recipes related to constructing various sizes of partial chainmail leggings."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "mc_chainmail_half_legs", "xs_mc_chainmail_half_legs", "xl_mc_chainmail_half_legs",
    })
    add_group({
        id = "nested_hc_chainmail_half_legs",
        name = ccb.content.text("high steel chain half-legs"),
        description = ccb.content.text("Recipes related to constructing various sizes of partial chainmail leggings."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "hc_chainmail_half_legs", "xs_hc_chainmail_half_legs", "xl_hc_chainmail_half_legs",
    })
    add_group({
        id = "nested_ch_chainmail_half_legs",
        name = ccb.content.text("hardened steel chain half-legs"),
        description = ccb.content.text("Recipes related to constructing various sizes of partial chainmail leggings."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "ch_chainmail_half_legs", "xs_ch_chainmail_half_legs", "xl_ch_chainmail_half_legs",
    })
    add_group({
        id = "nested_qt_chainmail_half_legs",
        name = ccb.content.text("tempered steel chain half-legs"),
        description = ccb.content.text("Recipes related to constructing various sizes of partial chainmail leggings."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "qt_chainmail_half_legs", "xs_qt_chainmail_half_legs", "xl_qt_chainmail_half_legs",
    })
    add_group({
        id = "nested_all_chainmail_half_legs",
        name = ccb.content.text("steel chain half-legs"),
        description = ccb.content.text("Recipes related to constructing various sizes and types of partial chainmail leggings."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_LEGS",
        activity_level = 2,
    }, {
        "nested_lc_chainmail_half_legs", "nested_mc_chainmail_half_legs",
        "nested_hc_chainmail_half_legs", "nested_ch_chainmail_half_legs",
        "nested_qt_chainmail_half_legs",
    })
    add_group({
        id = "nested_boots_wsurvivor",
        name = ccb.content.text("handmade winter hazard boots"),
        description = ccb.content.text("Recipes related to constructing various sizes of handmade winterized hazard boots."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "boots_wsurvivor_nofur", "xs_boots_wsurvivor_nofur", "xl_boots_wsurvivor_nofur",
        "boots_wsurvivor", "xs_boots_wsurvivor", "xl_boots_wsurvivor",
    })
    add_group({
        id = "nested_boots_survivor",
        name = ccb.content.text("handmade standard hazard boots"),
        description = ccb.content.text("Recipes related to constructing various sizes of non-winterized handmade hazard boots."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "boots_survivor", "boots_xssurvivor", "boots_xlsurvivor", "boots_survivor_hoof",
    })
    add_group({
        id = "nested_all_boots_survivor",
        name = ccb.content.text("handmade hazard boots"),
        description = ccb.content.text("Recipes related to constructing various sizes and variations of handmade hazard boots made with acid protection in mind."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_FEET",
        activity_level = 2,
    }, { "nested_boots_survivor", "nested_boots_wsurvivor" })
    add_group({
        id = "nested_lc_chainmail_feet",
        name = ccb.content.text("mild steel chain chausses"),
        description = ccb.content.text("Recipes related to constructing various sizes of chainmail chausses."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "lc_chainmail_feet", "xs_lc_chainmail_feet", "xl_lc_chainmail_feet" })
    add_group({
        id = "nested_mc_chainmail_feet",
        name = ccb.content.text("medium steel chain chausses"),
        description = ccb.content.text("Recipes related to constructing various sizes of chainmail chausses."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "mc_chainmail_feet", "xs_mc_chainmail_feet", "xl_mc_chainmail_feet" })
    add_group({
        id = "nested_hc_chainmail_feet",
        name = ccb.content.text("high steel chain chausses"),
        description = ccb.content.text("Recipes related to constructing various sizes of chainmail chausses."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "hc_chainmail_feet", "xs_hc_chainmail_feet", "xl_hc_chainmail_feet" })
    add_group({
        id = "nested_ch_chainmail_feet",
        name = ccb.content.text("hardened steel chain chausses"),
        description = ccb.content.text("Recipes related to constructing various sizes of chainmail chausses."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "ch_chainmail_feet", "xs_ch_chainmail_feet", "xl_ch_chainmail_feet" })
    add_group({
        id = "nested_qt_chainmail_feet",
        name = ccb.content.text("tempered steel chain chausses"),
        description = ccb.content.text("Recipes related to constructing various sizes of chainmail chausses."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "qt_chainmail_feet", "xs_qt_chainmail_feet", "xl_qt_chainmail_feet" })
    add_group({
        id = "nested_all_chainmail_feet",
        name = ccb.content.text("steel chain chausses"),
        description = ccb.content.text("Recipes related to constructing various types and sizes of chainmail chausses."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_FEET",
        activity_level = 2,
    }, {
        "nested_lc_chainmail_feet", "nested_mc_chainmail_feet", "nested_hc_chainmail_feet",
        "nested_ch_chainmail_feet", "nested_qt_chainmail_feet",
    })
    add_group({
        id = "nested_sling_ready_explosives",
        name = ccb.content.text("sling-ready explosives"),
        description = ccb.content.text("Recipes related to modifying explosives to be usable in a staff sling."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_EXPLOSIVE",
        activity_level = 4,
    }, {
        "sling-ready_molotov", "sling-ready_grenade", "sling-ready_homemade_grenade",
        "sling-ready_homemade_grenade_2", "sling-ready_small_homemade_grenade",
        "sling-ready_small_homemade_grenade_2",
    })
    add_group({
        id = "nested_bundle_of_items",
        name = ccb.content.text("bundle of items"),
        description = ccb.content.text("Recipes related to tying items into compact bundles for transport or storage."),
        category = "CC_OTHER",
        subcategory = "CSC_OTHER_MATERIALS",
        activity_level = 2,
    }, { "seaweed_pile", "dry_seaweed_pile" }, {
        "bundle_rag", "bundle_cotton", "bundle_leather", "bundle_wool", "bundle_nylon",
        "bundle_plank", "bundle_rebar", "bundle_pipe", "bundle_copper_pipe", "bundle_branch",
        "bundle_branch_long", "bundle_javelin",
    })
    add_group({
        id = "nested_cardboard_boxes",
        name = ccb.content.text("cardboard boxes"),
        description = ccb.content.text("Recipes related to constructing cardboard boxes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "box_small_crafted", "box_medium_crafted", "box_large_crafted", "box_large_reinforced",
        "box_oversize_crafted", "box_oversize_reinforced",
    })
    add_group({
        id = "nested_cardboard_boxes_assembly",
        name = ccb.content.text("assembled cardboard boxes"),
        description = ccb.content.text("Recipes related to assembling cardboard boxes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 1,
    }, {
        "box_small_assembly", "box_medium_assembly", "box_large_assembly",
        "box_oversize_assembly",
    })
    add_group({
        id = "nested_wooden_boxes",
        name = ccb.content.text("wooden boxes"),
        description = ccb.content.text("Recipes related to constructing wooden boxes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "box_small_wood", "box_medium_wood", "box_large_wood", "box_oversize_wood",
    })
    add_group({
        id = "nested_metal_boxes",
        name = ccb.content.text("metal boxes"),
        description = ccb.content.text("Recipes related to constructing metal boxes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "box_small_metal", "box_medium_metal", "box_large_metal", "box_oversize_metal",
    })
    add_group({
        id = "nested_all_boxes",
        name = ccb.content.text("boxes"),
        description = ccb.content.text("Recipes related to constructing boxes."),
        category = "CC_OTHER",
        subcategory = "CSC_OTHER_CONTAINERS",
        activity_level = 2,
    }, {
        "nested_cardboard_boxes", "nested_cardboard_boxes_assembly", "nested_wooden_boxes",
        "nested_metal_boxes",
    })
    add_group({
        id = "nested_can_food",
        name = ccb.content.text("cans"),
        description = ccb.content.text("Recipes related to creating tin cans for conserving food."),
        category = "CC_OTHER",
        subcategory = "CSC_OTHER_CONTAINERS",
        activity_level = 4,
    }, { "can_medium", "can_food_big", "can_food" })
    add_group({
        id = "nested_sheet_patchwork",
        name = ccb.content.text("patchwork fabrics"),
        description = ccb.content.text("Recipes related to sewing together patchwork fabrics."),
        category = "CC_OTHER",
        subcategory = "CSC_OTHER_MATERIALS",
        activity_level = 2,
    }, {
        "sheet_cotton_patchwork", "sheet_faux_fur_patchwork", "sheet_fur_patchwork",
        "sheet_leather_patchwork", "sheet_felt_patchwork", "sheet_neoprene_patchwork",
        "sheet_nomex_patchwork", "sheet_lycra_patchwork", "sheet_nylon_patchwork",
        "sheet_denim_patchwork", "sheet_canvas_patchwork",
    })
    add_group({
        id = "nested_shelled_nuts",
        name = ccb.content.text("shelled nuts"),
        description = ccb.content.text("Recipes related to shelling nuts."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_VEGGI",
        activity_level = 2,
    }, {
        "peanut_shelled", "hickory_nut_shelled", "walnut_shelled", "butternut_shelled",
        "hazelnut_shelled", "chestnut_shelled", "pecan_shelled", "almond_shelled",
        "pistachio_shelled",
    })
    add_group({
        id = "nested_short_string",
        name = ccb.content.text("short strings"),
        description = ccb.content.text("Recipes related to constructing short strings."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "string_6", "string_6_spinwheel", "string_6_electric_spinwheel" })
    add_group({
        id = "nested_short_rope",
        name = ccb.content.text("short ropes"),
        description = ccb.content.text("Recipes related to constructing short ropes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "rope_6_spinwheel_string", "rope_6_electric_spinwheel_string", "rope_6_from_filament",
        "rope_6_spinwheel_filament", "rope_6_electric_spinwheel_filament", "rope_6_from_cloth",
        "rope_6_spinwheel_cloth", "rope_6_electric_spinwheel_cloth", "rope_6_from_string",
    })
    add_group({
        id = "nested_long_string",
        name = ccb.content.text("long strings"),
        description = ccb.content.text("Recipes related to constructing long strings."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "string_36", "string_36_spinwheel", "string_36_electric_spinwheel" })
    add_group({
        id = "nested_long_rope",
        name = ccb.content.text("long ropes"),
        description = ccb.content.text("Recipes related to constructing long ropes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "rope_30", "rope_30_spinwheel_ropes", "rope_30_electric_spinwheel_ropes",
        "rope_30_from_cloth", "rope_30_spinwheel_cloth", "rope_30_electric_spinwheel_cloth",
        "rope_30_from_string", "rope_30_spinwheel_string", "rope_30_electric_spinwheel_string",
        "rope_30_from_filament", "rope_30_spinwheel_filament",
        "rope_30_electric_spinwheel_filament",
    })
    add_group({
        id = "nested_short_cordage_piece",
        name = ccb.content.text("short cordage pieces"),
        description = ccb.content.text("Recipes related to constructing short cordage pieces."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "cordage_6", "cordage_6_spinwheel_plant", "cordage_6_electric_spinwheel_plant",
    })
    add_group({
        id = "nested_long_cordage_piece",
        name = ccb.content.text("long cordage pieces"),
        description = ccb.content.text("Recipes related to constructing long cordage pieces."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "cordage_36", "cordage_36_spinwheel_plant", "cordage_36_from_cordage_6",
        "cordage_36_spinwheel_ropes", "cordage_36_electric_spinwheel_ropes",
        "cordage_36_electric_spinwheel_plant",
    })
    add_group({
        id = "nested_leather_lace",
        name = ccb.content.text("leather laces"),
        description = ccb.content.text("Recipes related to constructing leather laces."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "cordage_6_leather", "cordage_36_leather" })
    add_group({
        id = "nested_short_cordage_rope",
        name = ccb.content.text("short cordage ropes"),
        description = ccb.content.text("Recipes related to constructing short cordage ropes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "rope_makeshift_6", "rope_makeshift_6_spinwheel_cordages",
        "rope_makeshift_6_electric_spinwheel_cordages",
    })
    add_group({
        id = "nested_long_cordage_rope",
        name = ccb.content.text("long cordage ropes"),
        description = ccb.content.text("Recipes related to constructing long cordage ropes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "rope_makeshift_30_spinwheel_cordages",
        "rope_makeshift_30_electric_spinwheel_cordages",
        "rope_makeshift_30_from_rope_makeshift_6", "rope_makeshift_30_spinwheel_ropes",
        "rope_makeshift_30_electric_spinwheel_ropes", "rope_makeshift_30_from_cordage",
    })
    add_group({
        id = "nested_rope_and_cord",
        name = ccb.content.text("ropes and cordage"),
        description = ccb.content.text("Recipes related to constructing ropes and cordage."),
        category = "CC_OTHER",
        subcategory = "CSC_OTHER_MATERIALS",
        activity_level = 2,
    }, {
        "nested_short_string", "nested_short_rope", "nested_long_string", "nested_long_rope",
        "nested_short_cordage_piece", "nested_long_cordage_piece", "nested_leather_lace",
        "nested_short_cordage_rope", "nested_long_cordage_rope",
    })
    add_group({
        id = "nested_ammo_flamethrower",
        name = ccb.content.text("flamethrower fuels"),
        description = ccb.content.text("Recipes related to creating flammable liquids suitable for loading into a flamethrower."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_OTHER",
        activity_level = 4,
    }, {
        "napalm", "flamethrower_fuel", "gelled_gasoline_from_lye_and_rosin",
        "gelled_gasoline_from_lye_alcohol_tallow",
        "gelled_gasoline_from_lye_alcohol_tallow_substitute",
        "gelled_gasoline_from_alcohol_soap", "gelled_gasoline_from_wax",
        "gelled_gasoline_from_blood", "gelled_gasoline_from_styrofoam",
    })
    add_group({
        id = "nested_ammo_chemthrower",
        name = ccb.content.text("sprayable chemicals"),
        description = ccb.content.text("Recipes related to creating chemicals suitable for spraying in combat."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_OTHER",
        activity_level = 4,
    }, { "gas_chloramine", "gas_insecticidal", "gas_fungicidal" })
    add_group({
        id = "nested_ammo_pebbles",
        name = ccb.content.text("slingshot ammunition"),
        description = ccb.content.text("Recipes related to creating pebbles, pellets, and other small objects for use in slings and slingshots."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_OTHER",
        activity_level = 4,
    }, { "marble", "bearing", "pebble_clay", "pebble" })
    add_group({
        id = "nested_ammo_rockets",
        name = ccb.content.text("homemade rockets"),
        description = ccb.content.text("Recipes related to creating inaccurate, but powerful homemade rockets."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_OTHER",
        activity_level = 4,
    }, { "spiked_rocket", "incendiary_hm_rocket", "explosive_hm_rocket" })
    add_group({
        id = "nested_adjustable_wrenches",
        name = ccb.content.text("adjustable wrenches"),
        description = ccb.content.text("Recipes related to creating adjustable wrenches."),
        category = "CC_OTHER",
        subcategory = "CSC_OTHER_TOOLS",
        activity_level = 6,
    }, { "wrench", "wrench_large", "wrench_small" })
    add_group({
        id = "nested_funnels",
        name = ccb.content.text("funnels"),
        description = ccb.content.text("Recipes related to creating funnels for catching rainwater."),
        category = "CC_OTHER",
        subcategory = "CSC_OTHER_TOOLS",
        activity_level = 6,
    }, {
        "birchbark_funnel", "makeshift_funnel", "leather_funnel", "funnel", "metal_funnel",
    })
    add_group({
        id = "nested_sewing_tools",
        name = ccb.content.text("sewing tools"),
        description = ccb.content.text("Recipes related to creating sewing tools."),
        category = "CC_OTHER",
        subcategory = "CSC_OTHER_TOOLS",
        activity_level = 4,
    }, {
        "needle_bone", "needle_steel", "needle_wood", "needle_curved", "tailors_kit",
        "sewing_kit", "awl_bone", "awl_steel", "awl_steel_using_file",
    })
    add_group({
        id = "nested_belts",
        name = ccb.content.text("belts"),
        description = ccb.content.text("Recipes related to creating items that help keep your pants around your waist."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_STORAGE",
        activity_level = 4,
    }, {
        "survivor_belt_notools", "webbing_belt", "fireman_belt", "police_belt", "tool_belt",
        "santa_belt", "leather_belt",
    })
end
