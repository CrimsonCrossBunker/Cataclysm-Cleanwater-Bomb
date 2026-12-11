local ccb = require("ccb")

return function(add_group)
    add_group({
        id = "nested_bows",
        name = ccb.content.text("bows"),
        description = ccb.content.text("Recipes related to constructing bows to launch arrows with."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_RANGED",
        activity_level = 2,
    }, {
        "selfbow", "shortbow", "reflexbow", "longbow", "compositebow", "compgreatbow",
        "woodgreatbow",
    })
    add_group({
        id = "nested_flintlock_arms",
        name = ccb.content.text("flintlock arms"),
        description = ccb.content.text("Recipes related to constructing flintlock rifles, pistols and shotguns."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_RANGED",
        activity_level = 2,
    }, {
        "rifle_flintlock", "longrifle_flintlock", "carbine_flintlock", "pistol_flintlock",
        "carbine_flintlock_double", "carbine_flintlock_double_from_antiques", "blunderbuss",
    })
    add_group({
        id = "nested_pipe_rifles",
        name = ccb.content.text("pipe rifles"),
        description = ccb.content.text("Recipes related to constructing pistol-caliber rifles using pipes."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_RANGED",
        activity_level = 2,
    }, { "rifle_22", "rifle_38", "rifle_44", "rifle_45_410" })
    add_group({
        id = "nested_staffs",
        name = ccb.content.text("staffs"),
        description = ccb.content.text("Recipes related to constructing different types of staffs."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_BASHING",
        activity_level = 2,
    }, {
        "q_staff", "i_staff", "i_staff_with sheet metal", "shock_staff", "bo_from long stick",
        "bo_from quarterstaff", "staff_pipe", "nested_steelshod",
    })
    add_group({
        id = "nested_steelshod",
        name = ccb.content.text("steelshod quarterstaves"),
        description = ccb.content.text("Recipes related to constructing different qualities of steelshod quarterstaves."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "lc_steel_staff", "mc_steel_staff", "hc_steel_staff", "ch_steel_staff",
        "qt_steel_staff",
    })
    add_group({
        id = "nested_graded_steel_maces",
        name = ccb.content.text("graded steel maces"),
        description = ccb.content.text("Recipes related to constructing different qualities of steel maces."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "lc_mace", "mace", "hc_mace", "ch_mace", "qt_mace" })
    add_group({
        id = "nested_maces",
        name = ccb.content.text("maces"),
        description = ccb.content.text("Recipes related to constructing different types of maces."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_BASHING",
        activity_level = 2,
    }, {
        "mace", "mace_bronze", "mace_trench", "mace_trench_from simple version", "mace_pipe",
        "mace_pipe_large", "mace_simple", "morningstar", "nested_graded_steel_maces",
    })
    add_group({
        id = "nested_holsters",
        name = ccb.content.text("holsters"),
        description = ccb.content.text("Recipes related to constructing holsters for small, regular and large firearms."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_STORAGE",
        activity_level = 2,
    }, {
        "XL_holster", "XL_nylon_holster", "baldric_holster", "back_holster", "bholster",
        "bbholster", "bootstrap", "holster", "nylon_holster", "western_holster",
        "shoulder_holster", "tactical_holster", "XS_holster", "XS_nylon_holster", "sholster",
        "suspenders_holster", "FB_double_holster", "FB_nylon_double_holster",
        "side_double_holster", "side_nylon_double_holster",
    })
    add_group({
        id = "nested_bandoliers",
        name = ccb.content.text("bandoliers"),
        description = ccb.content.text("Recipes related to constructing different types of bandoliers."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_STORAGE",
        activity_level = 2,
    }, {
        "bandolier_pistol", "bandolier_rifle", "bandolier_shotgun", "torso_bandolier_shotgun",
        "torso_bandolier_grenade", "bandolier_wrist", "bandolier_pipebomb",
        "bandolier_pipebomb_xs", "bandolier_pipebomb_xl",
    })
    add_group({
        id = "nested_vehicle_battery",
        name = ccb.content.text("vehicle batteries"),
        description = ccb.content.text("Recipes related to constructing batteries used in vehicles."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "battery_car", "battery_motorbike" })
    add_group({
        id = "nested_standard_battery",
        name = ccb.content.text("standard batteries"),
        description = ccb.content.text("Recipes related to constructing standard rechargeable batteries."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "UPS_OFF", "heavy_battery_cell", "heavy_plus_battery_cell" }, { "medium_battery_cell" })
    add_group({
        id = "nested_storage_battery",
        name = ccb.content.text("storage batteries"),
        description = ccb.content.text("Recipes related to constructing storage batteries used in vehicles or in buildings."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "storage_battery", "storage_battery_from_medium", "medium_storage_battery",
        "large_storage_battery",
    })
    add_group({
        id = "nested_all_battery",
        name = ccb.content.text("batteries"),
        description = ccb.content.text("Recipes related to constructing all kinds of batteries."),
        category = "CC_ELECTRONIC",
        subcategory = "CSC_ELECTRONIC_PARTS",
        activity_level = 2,
    }, {
        "nested_standard_battery", "nested_storage_battery", "nested_vehicle_battery",
    }, { "nested_atomic_battery", "nested_dry_battery" })
    add_group({
        id = "nested_crossbows",
        name = ccb.content.text("crossbows"),
        description = ccb.content.text("Recipes related to constructing crossbows to shoot bolts with."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_RANGED",
        activity_level = 2,
    }, {
        "bullet_crossbow", "compositecrossbow", "huge_crossbow", "hand_crossbow",
        "rep_crossbow", "crossbow",
    })
    add_group({
        id = "nested_cocktails_mixdrinks",
        name = ccb.content.text("cocktails and mixed drinks"),
        description = ccb.content.text("Recipes related to mixing alcohol with other beverages."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_DRINKS",
        activity_level = 6,
    }, {
        "drink_pinitacolada", "drink_shirleytemple", "drink_royrogers", "drink_virgin_mary",
        "drink_queenmary", "drink_karsk", "drink_gunfire", "drink_gintonic", "drink_pinacolada",
        "drink_tequilasunrise", "irish_coffee", "long_island", "drink_screwdriver",
        "drink_wild_apple", "drink_rumcola", "drink_grog", "drink_beeknees", "drink_wsour",
        "drink_martini", "drink_kalimotxo", "drink_hobo", "eggnog_spiked", "drink_bloody_mary",
        "drink_bloody_mary_blood",
    })
    add_group({
        id = "nested_tea",
        name = ccb.content.text("teas"),
        description = ccb.content.text("Recipes related to steeping organic solids in boiling water."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_DRINKS",
        activity_level = 6,
    }, {
        "tea_willowbark", "tea_wild_sarsaparilla", "tea", "tea_green", "pine_tea",
        "dandelion_tea", "dandelionburdock_tea", "chamomile_tea", "lotus_tea", "spurge_tea",
        "tea_bark", "milk_tea", "chai_tea", "bee_balm_tea", "milk_tea_sweetened", "herbal_tea",
        "tea_sweetened", "tea_fruit", "herbal_tea_from_tea_bag", "dandelion_tea_from_tea_bag",
        "chamomile_tea_from_tea_bag",
    })
    add_group({
        id = "nested_refined_cannabis",
        name = ccb.content.text("refined cannabis"),
        description = ccb.content.text("Recipes related to refining cannabis into more potent forms."),
        category = "CC_CHEM",
        subcategory = "CSC_CHEM_DRUGS",
        activity_level = 2,
    }, {
        "hi_q_wax", "hi_q_wax_improvised_extraction", "hi_q_shatter",
        "hi_q_shatter_improvised_extraction", "hi_q_distillate",
        "hi_q_distillate_improvised_extraction", "hi_q_distillate_large_extraction",
        "hi_q_distillate_crude_extraction",
    })
    add_group({
        id = "nested_cotton_duster",
        name = ccb.content.text("canvas dusters"),
        description = ccb.content.text("Recipes related to tailoring long coats from cotton, known as dusters."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "duster", "xs_duster", "xl_duster", "sleeveless_duster",
        "sleeveless_duster_from_duster",
    })
    add_group({
        id = "nested_fur_duster",
        name = ccb.content.text("fur dusters"),
        description = ccb.content.text("Recipes related to tailoring long coats from fur, known as dusters."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "duster_fur", "xs_duster_fur", "xl_duster_fur", "sleeveless_duster_fur",
        "sleeveless_duster_fur_from_duster_fur",
    })
    add_group({
        id = "nested_leather_duster",
        name = ccb.content.text("leather dusters"),
        description = ccb.content.text("Recipes related to tailoring sturdy long coats from leather, known as dusters."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "duster_leather", "xs_duster_leather", "xl_duster_leather",
        "sleeveless_duster_leather", "sleeveless_duster_leather_from_duster_leather",
    })
    add_group({
        id = "nested_faux_fur_duster",
        name = ccb.content.text("faux fur dusters"),
        description = ccb.content.text("Recipes related to tailoring long coats from faux fur, known as dusters."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "duster_faux_fur", "xs_duster_faux_fur", "xl_duster_faux_fur",
        "sleeveless_duster_faux_fur", "sleeveless_duster_faux_fur_from_duster_faux_fur",
    })
    add_group({
        id = "nested_all_duster",
        name = ccb.content.text("dusters"),
        description = ccb.content.text("Recipes related to tailoring long coats, known as dusters."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_TORSO",
        activity_level = 2,
    }, {
        "nested_cotton_duster", "nested_fur_duster", "nested_leather_duster",
        "nested_faux_fur_duster",
    })
    add_group({
        id = "nested_cotton_trenchcoat",
        name = ccb.content.text("canvas trenchcoats"),
        description = ccb.content.text("Recipes related to tailoring long coats from cotton, known as trenchcoats."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "trenchcoat", "sleeveless_trenchcoat", "sleeveless_trenchcoat_from_trenchcoat",
    })
    add_group({
        id = "nested_fur_trenchcoat",
        name = ccb.content.text("fur trenchcoats"),
        description = ccb.content.text("Recipes related to tailoring long coats from fur, known as trenchcoats."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "trenchcoat_fur", "sleeveless_trenchcoat_fur",
        "sleeveless_trenchcoat_fur_from_trenchcoat_fur",
    })
    add_group({
        id = "nested_leather_trenchcoat",
        name = ccb.content.text("leather trenchcoats"),
        description = ccb.content.text("Recipes related to tailoring long coats from leather, known as trenchcoats."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "trenchcoat_leather", "sleeveless_trenchcoat_leather",
        "sleeveless_trenchcoat_leather_from_trenchcoat_leather",
    })
    add_group({
        id = "nested_faux_fur_trenchcoat",
        name = ccb.content.text("faux fur trenchcoats"),
        description = ccb.content.text("Recipes related to tailoring long coats from cotton, known as trenchcoats."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "trenchcoat_faux_fur", "sleeveless_trenchcoat_faux_fur",
        "sleeveless_trenchcoat_faux_fur_from_trenchcoat_faux_fur",
    })
    add_group({
        id = "nested_trenchcoats",
        name = ccb.content.text("trenchcoats"),
        description = ccb.content.text("Recipes related to tailoring long coats, known as trenchcoats."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_TORSO",
        activity_level = 2,
    }, {
        "nested_cotton_trenchcoat", "nested_fur_trenchcoat", "nested_leather_trenchcoat",
        "nested_faux_fur_trenchcoat",
    })
    add_group({
        id = "nested_chitin_helmets",
        name = ccb.content.text("chitinous helmets"),
        description = ccb.content.text("Recipes related to constructing durable helmets from chitin."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_HEAD",
        activity_level = 2,
    }, {
        "helmet_acidchitin", "helmet_acidchitin_xs", "xl_helmet_acidchitin", "helmet_chitin",
        "helmet_chitin_xs", "xl_helmet_chitin",
    })
    add_group({
        id = "nested_chitin_bodyarmor",
        name = ccb.content.text("chitinous armor"),
        description = ccb.content.text("Recipes related to constructing durable armor from chitin that covers the body."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_SUIT",
        activity_level = 2,
    }, {
        "armor_acidchitin", "armor_acidchitin_xs", "xl_armor_acidchitin", "armor_chitin",
        "armor_chitin_xs", "xl_armor_chitin",
    })
    add_group({
        id = "nested_chitin_armguards",
        name = ccb.content.text("chitinous arm guards"),
        description = ccb.content.text("Recipes related to constructing durable armguards from chitin."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_ARMS",
        activity_level = 2,
    }, {
        "armguard_chitin", "xs_armguard_chitin", "xl_armguard_chitin", "armguard_acidchitin",
        "xs_armguard_acidchitin", "xl_armguard_acidchitin",
    })
    add_group({
        id = "nested_chitin_legguards",
        name = ccb.content.text("chitinous leg guards"),
        description = ccb.content.text("Recipes related to constructing durable leg guards from chitin."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_LEGS",
        activity_level = 2,
    }, {
        "legguard_chitin", "xs_legguard_chitin", "xl_legguard_chitin", "legguard_acidchitin",
        "xs_legguard_acidchitin", "xl_legguard_acidchitin",
    })
    add_group({
        id = "nested_chitin_gauntlets",
        name = ccb.content.text("chitinous gauntlets"),
        description = ccb.content.text("Recipes related to constructing durable gauntlets from chitin."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_HANDS",
        activity_level = 2,
    }, {
        "gauntlets_chitin", "xs_gauntlets_chitin", "xl_gauntlets_chitin",
        "gauntlets_acidchitin", "xs_gauntlets_acidchitin", "xl_gauntlets_acidchitin",
    })
    add_group({
        id = "nested_chitinous_boots",
        name = ccb.content.text("chitinous boots"),
        description = ccb.content.text("Recipes related to constructing durable boots from chitin."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_FEET",
        activity_level = 2,
    }, {
        "boots_chitin", "xs_boots_chitin", "xl_boots_chitin", "boots_acidchitin",
        "xs_boots_acidchitin", "xl_boots_acidchitin",
    })
    add_group({
        id = "nested_chitin_vests",
        name = ccb.content.text("chitinous vests"),
        description = ccb.content.text("Recipes related to constructing durable vests from chitin."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_TORSO",
        activity_level = 2,
    }, { "armor_chitin_vest", "xs_armor_chitin_vest", "xl_armor_chitin_vest" })
    add_group({
        id = "nested_lc_light_chestplate",
        name = ccb.content.text("mild steel light chestplates"),
        description = ccb.content.text("Recipes related to constructing light chestplate from mild steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_lc_light_chestplate", "xl_armor_lc_light_chestplate" })
    add_group({
        id = "nested_mc_light_chestplate",
        name = ccb.content.text("medium steel light chestplates"),
        description = ccb.content.text("Recipes related to constructing light chestplates from medium steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_mc_light_chestplate", "xl_armor_mc_light_chestplate" })
    add_group({
        id = "nested_hc_light_chestplate",
        name = ccb.content.text("high steel light chestplates"),
        description = ccb.content.text("Recipes related to constructing light chestplates from high steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_hc_light_chestplate", "xl_armor_hc_light_chestplate" })
    add_group({
        id = "nested_ch_light_chestplate",
        name = ccb.content.text("hardened steel light chestplates"),
        description = ccb.content.text("Recipes related to constructing light chestplates from hardened steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_ch_light_chestplate", "xl_armor_ch_light_chestplate" })
    add_group({
        id = "nested_qt_light_chestplate",
        name = ccb.content.text("tempered steel light chestplates"),
        description = ccb.content.text("Recipes related to constructing light chestplates from tempered steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_qt_light_chestplate", "xl_armor_qt_light_chestplate" })
    add_group({
        id = "nested_all_light_chestplate",
        name = ccb.content.text("light chestplates"),
        description = ccb.content.text("Recipes related to constructing light chestplates from various types of steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "nested_lc_light_chestplate", "nested_mc_light_chestplate",
        "nested_hc_light_chestplate", "nested_ch_light_chestplate", "nested_qt_light_chestplate",
    })
    add_group({
        id = "nested_armor_lc_chestplate",
        name = ccb.content.text("mild steel chestplates"),
        description = ccb.content.text("Recipes related to constructing steel chestplates from mild steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "xl_armor_lc_chestplate", "armor_lc_chestplate" })
    add_group({
        id = "nested_armor_mc_chestplate",
        name = ccb.content.text("medium steel chestplates"),
        description = ccb.content.text("Recipes related to constructing steel chestplates from medium steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "xl_armor_mc_chestplate", "armor_mc_chestplate" })
    add_group({
        id = "nested_armor_hc_chestplate",
        name = ccb.content.text("high steel chestplates"),
        description = ccb.content.text("Recipes related to constructing steel chestplates from high steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "xl_armor_hc_chestplate", "armor_hc_chestplate" })
    add_group({
        id = "nested_armor_ch_chestplate",
        name = ccb.content.text("hardened steel chestplates"),
        description = ccb.content.text("Recipes related to constructing steel chestplates from hardened steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "xl_armor_ch_chestplate", "armor_ch_chestplate" })
    add_group({
        id = "nested_armor_qt_chestplate",
        name = ccb.content.text("tempered steel chestplates"),
        description = ccb.content.text("Recipes related to constructing steel chestplates from tempered steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "xl_armor_qt_chestplate", "armor_qt_chestplate" })
    add_group({
        id = "nested_armor_all_chestplate",
        name = ccb.content.text("standard chestplates"),
        description = ccb.content.text("Recipes related to constructing steel chestplates from different qualities of steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "nested_armor_lc_chestplate", "nested_armor_mc_chestplate",
        "nested_armor_hc_chestplate", "nested_armor_ch_chestplate", "nested_armor_qt_chestplate",
    })
    add_group({
        id = "nested_armor_lc_heavy_chestplate",
        name = ccb.content.text("mild steel heavy chestplates"),
        description = ccb.content.text("Recipes related to constructing steel chestplates from mild steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "xl_armor_lc_heavy_chestplate", "armor_lc_heavy_chestplate" })
    add_group({
        id = "nested_armor_mc_heavy_chestplate",
        name = ccb.content.text("medium steel heavy chestplates"),
        description = ccb.content.text("Recipes related to constructing steel chestplates from medium steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "xl_armor_mc_heavy_chestplate", "armor_mc_heavy_chestplate" })
    add_group({
        id = "nested_armor_hc_heavy_chestplate",
        name = ccb.content.text("high steel heavy chestplates"),
        description = ccb.content.text("Recipes related to constructing steel chestplates from high steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "xl_armor_hc_heavy_chestplate", "armor_hc_heavy_chestplate" })
    add_group({
        id = "nested_armor_ch_heavy_chestplate",
        name = ccb.content.text("hardened steel heavy chestplates"),
        description = ccb.content.text("Recipes related to constructing steel chestplates from hardened steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "xl_armor_ch_heavy_chestplate", "armor_ch_heavy_chestplate" })
    add_group({
        id = "nested_armor_qt_heavy_chestplate",
        name = ccb.content.text("tempered steel heavy chestplates"),
        description = ccb.content.text("Recipes related to constructing steel chestplates from tempered steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "xl_armor_qt_heavy_chestplate", "armor_qt_heavy_chestplate" })
    add_group({
        id = "nested_armor_all_heavy_chestplate",
        name = ccb.content.text("heavy chestplates"),
        description = ccb.content.text("Recipes related to constructing steel chestplates from different qualities of steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "nested_armor_lc_heavy_chestplate", "nested_armor_mc_heavy_chestplate",
        "nested_armor_hc_heavy_chestplate", "nested_armor_ch_heavy_chestplate",
        "nested_armor_qt_heavy_chestplate",
    })
    add_group({
        id = "nested_armor_every_chestplate",
        name = ccb.content.text("steel chestplates"),
        description = ccb.content.text("Recipes related to constructing different thicknesses of steel chestplates from different qualities of steel."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_TORSO",
        activity_level = 4,
    }, {
        "nested_all_light_chestplate", "nested_armor_all_chestplate",
        "nested_armor_all_heavy_chestplate",
    })
    add_group({
        id = "nested_armor_lc_lightplate",
        name = ccb.content.text("mild steel light plate armor"),
        description = ccb.content.text("Recipes related to constructing steel plate armor from mild steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "xl_armor_lc_lightplate", "armor_lc_lightplate", "xl_armor_lc_lightplate_assembly",
        "armor_lc_lightplate_assembly",
    })
    add_group({
        id = "nested_armor_mc_lightplate",
        name = ccb.content.text("medium steel light plate armor"),
        description = ccb.content.text("Recipes related to constructing steel plate armor from medium steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "xl_armor_mc_lightplate", "armor_mc_lightplate", "xl_armor_mc_lightplate_assembly",
        "armor_mc_lightplate_assembly",
    })
    add_group({
        id = "nested_armor_hc_lightplate",
        name = ccb.content.text("high steel light plate armor"),
        description = ccb.content.text("Recipes related to constructing steel plate armor from high steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "xl_armor_hc_lightplate", "armor_hc_lightplate", "xl_armor_hc_lightplate_assembly",
        "armor_hc_lightplate_assembly",
    })
    add_group({
        id = "nested_armor_ch_lightplate",
        name = ccb.content.text("hardened steel light plate armor"),
        description = ccb.content.text("Recipes related to constructing steel plate armor from hardened steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "xl_armor_ch_lightplate", "armor_ch_lightplate", "xl_armor_ch_lightplate_assembly",
        "armor_ch_lightplate_assembly",
    })
    add_group({
        id = "nested_armor_qt_lightplate",
        name = ccb.content.text("tempered steel light plate armor"),
        description = ccb.content.text("Recipes related to constructing steel plate armor from tempered steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "xl_armor_qt_lightplate", "armor_qt_lightplate", "xl_armor_qt_lightplate_assembly",
        "armor_qt_lightplate_assembly",
    })
    add_group({
        id = "nested_armor_all_lightplate",
        name = ccb.content.text("light plate armors"),
        description = ccb.content.text("Recipes related to constructing steel plate armor from different qualities of steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "nested_armor_lc_lightplate", "nested_armor_mc_lightplate",
        "nested_armor_hc_lightplate", "nested_armor_ch_lightplate", "nested_armor_qt_lightplate",
    })
    add_group({
        id = "nested_armor_lc_plate",
        name = ccb.content.text("mild steel plate armor"),
        description = ccb.content.text("Recipes related to constructing steel plate armor from mild steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "xl_armor_lc_plate", "armor_lc_plate", "xl_armor_lc_plate_assembly",
        "armor_lc_plate_assembly",
    })
    add_group({
        id = "nested_armor_mc_plate",
        name = ccb.content.text("medium steel plate armor"),
        description = ccb.content.text("Recipes related to constructing steel plate armor from medium steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "xl_armor_mc_plate", "armor_mc_plate", "xl_armor_mc_plate_assembly",
        "armor_mc_plate_assembly",
    })
    add_group({
        id = "nested_armor_hc_plate",
        name = ccb.content.text("high steel plate armor"),
        description = ccb.content.text("Recipes related to constructing steel plate armor from high steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "xl_armor_hc_plate", "armor_hc_plate", "xl_armor_hc_plate_assembly",
        "armor_hc_plate_assembly",
    })
    add_group({
        id = "nested_armor_ch_plate",
        name = ccb.content.text("hardened steel plate armor"),
        description = ccb.content.text("Recipes related to constructing steel plate armor from hardened steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "xl_armor_ch_plate", "armor_ch_plate", "xl_armor_ch_plate_assembly",
        "armor_ch_plate_assembly",
    })
    add_group({
        id = "nested_armor_qt_plate",
        name = ccb.content.text("tempered steel plate armor"),
        description = ccb.content.text("Recipes related to constructing steel plate armor from tempered steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "xl_armor_qt_plate", "armor_qt_plate", "xl_armor_qt_plate_assembly",
        "armor_qt_plate_assembly",
    })
    add_group({
        id = "nested_armor_all_plate",
        name = ccb.content.text("plate armors"),
        description = ccb.content.text("Recipes related to constructing steel plate armor from different qualities of steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "nested_armor_lc_plate", "nested_armor_mc_plate", "nested_armor_hc_plate",
        "nested_armor_ch_plate", "nested_armor_qt_plate",
    })
    add_group({
        id = "nested_armor_lc_heavyplate",
        name = ccb.content.text("mild steel heavy plate armor"),
        description = ccb.content.text("Recipes related to constructing steel plate armor from mild steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "xl_armor_lc_heavyplate", "armor_lc_heavyplate", "xl_armor_lc_heavyplate_assembly",
        "armor_lc_heavyplate_assembly",
    })
    add_group({
        id = "nested_armor_mc_heavyplate",
        name = ccb.content.text("medium steel heavy plate armor"),
        description = ccb.content.text("Recipes related to constructing steel plate armor from medium steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "xl_armor_mc_heavyplate", "armor_mc_heavyplate", "xl_armor_mc_heavyplate_assembly",
        "armor_mc_heavyplate_assembly",
    })
    add_group({
        id = "nested_armor_hc_heavyplate",
        name = ccb.content.text("high steel heavy plate armor"),
        description = ccb.content.text("Recipes related to constructing steel plate armor from high steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "xl_armor_hc_heavyplate", "armor_hc_heavyplate", "xl_armor_hc_heavyplate_assembly",
        "armor_hc_heavyplate_assembly",
    })
    add_group({
        id = "nested_armor_ch_heavyplate",
        name = ccb.content.text("hardened steel heavy plate armor"),
        description = ccb.content.text("Recipes related to constructing steel plate armor from hardened steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "xl_armor_ch_heavyplate", "armor_ch_heavyplate", "xl_armor_ch_heavyplate_assembly",
        "armor_ch_heavyplate_assembly",
    })
    add_group({
        id = "nested_armor_qt_heavyplate",
        name = ccb.content.text("tempered steel heavy plate armor"),
        description = ccb.content.text("Recipes related to constructing steel plate armor from tempered steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "xl_armor_qt_heavyplate", "armor_qt_heavyplate", "xl_armor_qt_heavyplate_assembly",
        "armor_qt_heavyplate_assembly",
    })
    add_group({
        id = "nested_armor_all_heavyplate",
        name = ccb.content.text("heavy plate armors"),
        description = ccb.content.text("Recipes related to constructing steel plate armor from different qualities of steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "nested_armor_lc_heavyplate", "nested_armor_mc_heavyplate",
        "nested_armor_hc_heavyplate", "nested_armor_ch_heavyplate", "nested_armor_qt_heavyplate",
    })
    add_group({
        id = "nested_armor_all_platearmors",
        name = ccb.content.text("steel plate armors"),
        description = ccb.content.text("Recipes related to constructing different thicknesses of steel plate armor from different qualities of steel."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_SUIT",
        activity_level = 6,
    }, {
        "nested_armor_all_heavyplate", "nested_armor_all_plate", "nested_armor_all_lightplate",
    })
    add_group({
        id = "nested_lc_demi_gaunt",
        name = ccb.content.text("mild steel demi-gauntlets"),
        description = ccb.content.text("Recipes related to constructing demi-gauntlets from mild steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "xl_lc_demi_gaunt", "lc_demi_gaunt" })
    add_group({
        id = "nested_mc_demi_gaunt",
        name = ccb.content.text("medium steel demi-gauntlets"),
        description = ccb.content.text("Recipes related to constructing demi-gauntlets from medium steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "xl_mc_demi_gaunt", "mc_demi_gaunt" })
    add_group({
        id = "nested_hc_demi_gaunt",
        name = ccb.content.text("high steel demi-gauntlets"),
        description = ccb.content.text("Recipes related to constructing demi-gauntlets from high steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "xl_hc_demi_gaunt", "hc_demi_gaunt" })
    add_group({
        id = "nested_ch_demi_gaunt",
        name = ccb.content.text("hardened steel demi-gauntlets"),
        description = ccb.content.text("Recipes related to constructing demi-gauntlets from hardened steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "xl_ch_demi_gaunt", "ch_demi_gaunt" })
    add_group({
        id = "nested_qt_demi_gaunt",
        name = ccb.content.text("tempered steel demi-gauntlets"),
        description = ccb.content.text("Recipes related to constructing demi-gauntlets from tempered steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "xl_qt_demi_gaunt", "qt_demi_gaunt" })
    add_group({
        id = "nested_all_demi_gaunt",
        name = ccb.content.text("steel demi-gauntlets"),
        description = ccb.content.text("Recipes related to constructing demi-gauntlets from different types of steel."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_HANDS",
        activity_level = 4,
    }, {
        "nested_lc_demi_gaunt", "nested_mc_demi_gaunt", "nested_hc_demi_gaunt",
        "nested_ch_demi_gaunt", "nested_qt_demi_gaunt",
    })
    add_group({
        id = "nested_lc_mitten_gaunt",
        name = ccb.content.text("mild steel mitten gauntlets"),
        description = ccb.content.text("Recipes related to constructing mitten gauntlets from mild steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "xl_lc_mitten_gaunt", "lc_mitten_gaunt" })
    add_group({
        id = "nested_mc_mitten_gaunt",
        name = ccb.content.text("medium steel mitten gauntlets"),
        description = ccb.content.text("Recipes related to constructing mitten gauntlets from medium steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "xl_mc_mitten_gaunt", "mc_mitten_gaunt" })
    add_group({
        id = "nested_hc_mitten_gaunt",
        name = ccb.content.text("high steel mitten gauntlets"),
        description = ccb.content.text("Recipes related to constructing mitten gauntlets from high steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "xl_hc_mitten_gaunt", "hc_mitten_gaunt" })
    add_group({
        id = "nested_ch_mitten_gaunt",
        name = ccb.content.text("hardened steel mitten gauntlets"),
        description = ccb.content.text("Recipes related to constructing mitten gauntlets from hardened steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "xl_ch_mitten_gaunt", "ch_mitten_gaunt" })
    add_group({
        id = "nested_qt_mitten_gaunt",
        name = ccb.content.text("tempered steel mitten gauntlets"),
        description = ccb.content.text("Recipes related to constructing mitten gauntlets from tempered steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "xl_qt_mitten_gaunt", "qt_mitten_gaunt" })
    add_group({
        id = "nested_all_mitten_gaunt",
        name = ccb.content.text("steel mitten gauntlets"),
        description = ccb.content.text("Recipes related to constructing mitten gauntlets from different types of steel."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_HANDS",
        activity_level = 4,
    }, {
        "nested_lc_mitten_gaunt", "nested_mc_mitten_gaunt", "nested_hc_mitten_gaunt",
        "nested_ch_mitten_gaunt", "nested_qt_mitten_gaunt",
    })
    add_group({
        id = "nested_lc_lightarmguards",
        name = ccb.content.text("mild steel light arm guards"),
        description = ccb.content.text("Recipes related to constructing light arm guards from mild steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_lc_lightarmguard", "xl_armor_lc_lightarmguard" })
    add_group({
        id = "nested_mc_lightarmguards",
        name = ccb.content.text("medium steel light arm guards"),
        description = ccb.content.text("Recipes related to constructing light arm guards from medium steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_mc_lightarmguard", "xl_armor_mc_lightarmguard" })
    add_group({
        id = "nested_hc_lightarmguards",
        name = ccb.content.text("high steel light arm guards"),
        description = ccb.content.text("Recipes related to constructing light arm guards from high steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_hc_lightarmguard", "xl_armor_hc_lightarmguard" })
    add_group({
        id = "nested_ch_lightarmguards",
        name = ccb.content.text("hardened steel light arm guards"),
        description = ccb.content.text("Recipes related to constructing light arm guards from hardened steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 6,
    }, { "armor_ch_lightarmguard", "xl_armor_ch_lightarmguard" })
    add_group({
        id = "nested_qt_lightarmguards",
        name = ccb.content.text("tempered steel light arm guards"),
        description = ccb.content.text("Recipes related to constructing light arm guards from tempered steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_qt_lightarmguard", "xl_armor_qt_lightarmguard" })
    add_group({
        id = "nested_all_lightarmguards",
        name = ccb.content.text("steel light arm guards"),
        description = ccb.content.text("Recipes related to constructing light arm guards from various types of steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "nested_lc_lightarmguards", "nested_mc_lightarmguards", "nested_hc_lightarmguards",
        "nested_ch_lightarmguards", "nested_qt_lightarmguards",
    })
    add_group({
        id = "nested_lc_armguards",
        name = ccb.content.text("mild steel arm guards"),
        description = ccb.content.text("Recipes related to constructing arm guards from mild steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_lc_armguard", "xl_armor_lc_armguard" })
    add_group({
        id = "nested_mc_armguards",
        name = ccb.content.text("medium steel arm guards"),
        description = ccb.content.text("Recipes related to constructing arm guards from medium steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_mc_armguard", "xl_armor_mc_armguard" })
    add_group({
        id = "nested_hc_armguards",
        name = ccb.content.text("high steel arm guards"),
        description = ccb.content.text("Recipes related to constructing arm guards from high steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_hc_armguard", "xl_armor_hc_armguard" })
    add_group({
        id = "nested_ch_armguards",
        name = ccb.content.text("hardened steel arm guards"),
        description = ccb.content.text("Recipes related to constructing arm guards from hardened steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_ch_armguard", "xl_armor_ch_armguard" })
    add_group({
        id = "nested_qt_armguards",
        name = ccb.content.text("tempered steel arm guards"),
        description = ccb.content.text("Recipes related to constructing arm guards from tempered steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_qt_armguard", "xl_armor_qt_armguard" })
    add_group({
        id = "nested_all_armguards",
        name = ccb.content.text("steel arm guards"),
        description = ccb.content.text("Recipes related to constructing arm guards from various types of steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "nested_lc_armguards", "nested_mc_armguards", "nested_hc_armguards",
        "nested_ch_armguards", "nested_qt_armguards",
    })
    add_group({
        id = "nested_lc_heavyarmguards",
        name = ccb.content.text("mild steel heavy arm guards"),
        description = ccb.content.text("Recipes related to constructing heavy arm guards from mild steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_lc_heavyarmguard", "xl_armor_lc_heavyarmguard" })
    add_group({
        id = "nested_mc_heavyarmguards",
        name = ccb.content.text("medium steel heavy arm guards"),
        description = ccb.content.text("Recipes related to constructing heavy arm guards from medium steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_mc_heavyarmguard", "xl_armor_mc_heavyarmguard" })
    add_group({
        id = "nested_hc_heavyarmguards",
        name = ccb.content.text("high steel heavy arm guards"),
        description = ccb.content.text("Recipes related to constructing heavy arm guards from high steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_hc_heavyarmguard", "xl_armor_hc_heavyarmguard" })
    add_group({
        id = "nested_ch_heavyarmguards",
        name = ccb.content.text("hardened steel heavy arm guards"),
        description = ccb.content.text("Recipes related to constructing heavy arm guards from hardened steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_ch_heavyarmguard", "xl_armor_ch_heavyarmguard" })
    add_group({
        id = "nested_qt_heavyarmguards",
        name = ccb.content.text("tempered steel heavy arm guards"),
        description = ccb.content.text("Recipes related to constructing heavy arm guards from tempered steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "armor_qt_heavyarmguard", "xl_armor_qt_heavyarmguard" })
    add_group({
        id = "nested_all_heavyarmguards",
        name = ccb.content.text("steel heavy arm guards"),
        description = ccb.content.text("Recipes related to constructing heavy arm guards from various types of steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "nested_lc_heavyarmguards", "nested_mc_heavyarmguards", "nested_hc_heavyarmguards",
        "nested_ch_heavyarmguards", "nested_qt_heavyarmguards",
    })
    add_group({
        id = "nested_all_steel_armguards",
        name = ccb.content.text("steel arm guards"),
        description = ccb.content.text("Recipes related to constructing different thicknesses of arm guards from various types of steel."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_ARMS",
        activity_level = 4,
    }, {
        "nested_all_heavyarmguards", "nested_all_armguards", "nested_all_lightarmguards",
    })
    add_group({
        id = "nested_lc_chainmail_hauberk",
        name = ccb.content.text("mild steel chain hauberks"),
        description = ccb.content.text("Recipes related to constructing chainmail hauberks in various sizes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "lc_chainmail_hauberk", "lc_chainmail_hauberk_xs", "xl_lc_chainmail_hauberk",
    })
    add_group({
        id = "nested_mc_chainmail_hauberk",
        name = ccb.content.text("medium steel chain hauberks"),
        description = ccb.content.text("Recipes related to constructing chainmail hauberks in various sizes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "mc_chainmail_hauberk", "mc_chainmail_hauberk_xs", "xl_mc_chainmail_hauberk",
    })
    add_group({
        id = "nested_hc_chainmail_hauberk",
        name = ccb.content.text("high steel chain hauberks"),
        description = ccb.content.text("Recipes related to constructing chainmail hauberks in various sizes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "hc_chainmail_hauberk", "hc_chainmail_hauberk_xs", "xl_hc_chainmail_hauberk",
    })
    add_group({
        id = "nested_ch_chainmail_hauberk",
        name = ccb.content.text("hardened steel chain hauberks"),
        description = ccb.content.text("Recipes related to constructing chainmail hauberks in various sizes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "ch_chainmail_hauberk", "ch_chainmail_hauberk_xs", "xl_ch_chainmail_hauberk",
    })
    add_group({
        id = "nested_qt_chainmail_hauberk",
        name = ccb.content.text("tempered steel chain hauberks"),
        description = ccb.content.text("Recipes related to constructing chainmail hauberks in various sizes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "qt_chainmail_hauberk", "qt_chainmail_hauberk_xs", "xl_qt_chainmail_hauberk",
    })
    add_group({
        id = "nested_all_chainmail_hauberk",
        name = ccb.content.text("steel chain hauberks"),
        description = ccb.content.text("Recipes related to fitting together chainmail armor to make chainmail hauberks in various types and sizes."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_SUIT",
        activity_level = 4,
    }, {
        "nested_lc_chainmail_hauberk", "nested_mc_chainmail_hauberk",
        "nested_hc_chainmail_hauberk", "nested_ch_chainmail_hauberk",
        "nested_qt_chainmail_hauberk",
    })
    add_group({
        id = "nested_lc_chainmail_sjumpsuit",
        name = ccb.content.text("mild steel chain sleeveless jumpsuits"),
        description = ccb.content.text("Recipes related to constructing chainmail sleeveless jumpsuits in various sizes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "lc_chainmail_sjumpsuit", "lc_chainmail_sjumpsuit_xs", "xl_lc_chainmail_sjumpsuit",
    })
    add_group({
        id = "nested_mc_chainmail_sjumpsuit",
        name = ccb.content.text("medium steel chain sleeveless jumpsuits"),
        description = ccb.content.text("Recipes related to constructing chainmail sleeveless jumpsuits in various sizes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "mc_chainmail_sjumpsuit", "mc_chainmail_sjumpsuit_xs", "xl_mc_chainmail_sjumpsuit",
    })
    add_group({
        id = "nested_hc_chainmail_sjumpsuit",
        name = ccb.content.text("high steel chain sleeveless jumpsuits"),
        description = ccb.content.text("Recipes related to constructing chainmail sleeveless jumpsuits in various sizes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "hc_chainmail_sjumpsuit", "hc_chainmail_sjumpsuit_xs", "xl_hc_chainmail_sjumpsuit",
    })
    add_group({
        id = "nested_ch_chainmail_sjumpsuit",
        name = ccb.content.text("hardened steel chain sleeveless jumpsuits"),
        description = ccb.content.text("Recipes related to constructing chainmail sleeveless jumpsuits in various sizes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "ch_chainmail_sjumpsuit", "ch_chainmail_sjumpsuit_xs", "xl_ch_chainmail_sjumpsuit",
    })
    add_group({
        id = "nested_qt_chainmail_sjumpsuit",
        name = ccb.content.text("tempered steel chain sleeveless jumpsuits"),
        description = ccb.content.text("Recipes related to constructing chainmail sleeveless jumpsuits in various sizes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "qt_chainmail_sjumpsuit", "qt_chainmail_sjumpsuit_xs", "xl_qt_chainmail_sjumpsuit",
    })
    add_group({
        id = "nested_all_chainmail_sjumpsuit",
        name = ccb.content.text("steel chain sleeveless jumpsuits"),
        description = ccb.content.text("Recipes related to fitting together chainmail armor to make chainmail sleeveless jumpsuits in various types and sizes."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_SUIT",
        activity_level = 4,
    }, {
        "nested_lc_chainmail_sjumpsuit", "nested_mc_chainmail_sjumpsuit",
        "nested_hc_chainmail_sjumpsuit", "nested_ch_chainmail_sjumpsuit",
        "nested_qt_chainmail_sjumpsuit",
    })
    add_group({
        id = "nested_lc_chainmail_jumpsuit",
        name = ccb.content.text("mild steel chain jumpsuits"),
        description = ccb.content.text("Recipes related to constructing chainmail jumpsuits in various sizes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "lc_chainmail_jumpsuit", "lc_chainmail_jumpsuit_xs", "xl_lc_chainmail_jumpsuit",
        "lc_chainmail_jumpsuit_hauberk", "lc_chainmail_jumpsuit_xs_hauberk",
        "xl_lc_chainmail_jumpsuit_hauberk",
    })
    add_group({
        id = "nested_mc_chainmail_jumpsuit",
        name = ccb.content.text("medium steel chain jumpsuits"),
        description = ccb.content.text("Recipes related to constructing chainmail jumpsuits in various sizes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "mc_chainmail_jumpsuit", "mc_chainmail_jumpsuit_xs", "xl_mc_chainmail_jumpsuit",
        "mc_chainmail_jumpsuit_hauberk", "mc_chainmail_jumpsuit_xs_hauberk",
        "xl_mc_chainmail_jumpsuit_hauberk",
    })
    add_group({
        id = "nested_hc_chainmail_jumpsuit",
        name = ccb.content.text("high steel chain jumpsuits"),
        description = ccb.content.text("Recipes related to constructing chainmail jumpsuits in various sizes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "hc_chainmail_jumpsuit", "hc_chainmail_jumpsuit_xs", "xl_hc_chainmail_jumpsuit",
        "hc_chainmail_jumpsuit_hauberk", "hc_chainmail_jumpsuit_xs_hauberk",
        "xl_hc_chainmail_jumpsuit_hauberk",
    })
    add_group({
        id = "nested_ch_chainmail_jumpsuit",
        name = ccb.content.text("hardened steel chain jumpsuits"),
        description = ccb.content.text("Recipes related to constructing chainmail jumpsuits in various sizes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "ch_chainmail_jumpsuit", "ch_chainmail_jumpsuit_xs", "xl_ch_chainmail_jumpsuit",
        "ch_chainmail_jumpsuit_hauberk", "ch_chainmail_jumpsuit_xs_hauberk",
        "xl_ch_chainmail_jumpsuit_hauberk",
    })
    add_group({
        id = "nested_qt_chainmail_jumpsuit",
        name = ccb.content.text("tempered steel chain jumpsuits"),
        description = ccb.content.text("Recipes related to constructing chainmail jumpsuits in various sizes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "qt_chainmail_jumpsuit", "qt_chainmail_jumpsuit_xs", "xl_qt_chainmail_jumpsuit",
        "qt_chainmail_jumpsuit_hauberk", "qt_chainmail_jumpsuit_xs_hauberk",
        "xl_qt_chainmail_jumpsuit_hauberk",
    })
    add_group({
        id = "nested_all_chainmail_jumpsuit",
        name = ccb.content.text("steel chain jumpsuits"),
        description = ccb.content.text("Recipes related to constructing chainmail jumpsuits in various types and sizes."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_SUIT",
        activity_level = 4,
    }, {
        "nested_lc_chainmail_jumpsuit", "nested_mc_chainmail_jumpsuit",
        "nested_hc_chainmail_jumpsuit", "nested_ch_chainmail_jumpsuit",
        "nested_qt_chainmail_jumpsuit",
    })
    add_group({
        id = "nested_lc_chainmail_suit",
        name = ccb.content.text("mild steel chain suits"),
        description = ccb.content.text("Recipes related to constructing chainmail suits in various sizes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "lc_chainmail_suit", "lc_chainmail_suit_xs", "xl_lc_chainmail_suit" })
    add_group({
        id = "nested_mc_chainmail_suit",
        name = ccb.content.text("medium steel chain suits"),
        description = ccb.content.text("Recipes related to constructing chainmail suits in various sizes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "mc_chainmail_suit", "mc_chainmail_suit_xs", "xl_mc_chainmail_suit" })
    add_group({
        id = "nested_hc_chainmail_suit",
        name = ccb.content.text("high steel chain suits"),
        description = ccb.content.text("Recipes related to constructing chainmail suits in various sizes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "hc_chainmail_suit", "hc_chainmail_suit_xs", "xl_hc_chainmail_suit" })
    add_group({
        id = "nested_ch_chainmail_suit",
        name = ccb.content.text("hardened steel chain suits"),
        description = ccb.content.text("Recipes related to constructing chainmail suits in various sizes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "ch_chainmail_suit", "ch_chainmail_suit_xs", "xl_ch_chainmail_suit" })
    add_group({
        id = "nested_qt_chainmail_suit",
        name = ccb.content.text("tempered steel chain suits"),
        description = ccb.content.text("Recipes related to constructing chainmail suits in various sizes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "qt_chainmail_suit", "qt_chainmail_suit_xs", "xl_qt_chainmail_suit" })
    add_group({
        id = "nested_chainmail_suit_faraday",
        name = ccb.content.text("faraday chain suits"),
        description = ccb.content.text("Recipes related to constructing chainmail suits that resist electricity."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "chainmail_suit_faraday", "chainmail_suit_faraday_xs", "xl_chainmail_suit_faraday",
    })
    add_group({
        id = "nested_all_chainmail_suit",
        name = ccb.content.text("steel chain suits"),
        description = ccb.content.text("Recipes related to constructing chainmail suits in various types and sizes."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_SUIT",
        activity_level = 4,
    }, {
        "nested_lc_chainmail_suit", "nested_mc_chainmail_suit", "nested_hc_chainmail_suit",
        "nested_ch_chainmail_suit", "nested_chainmail_suit_faraday", "nested_qt_chainmail_suit",
    })
    add_group({
        id = "nested_scrap_cuirass",
        name = ccb.content.text("scrap cuirasses"),
        description = ccb.content.text("Recipes related to constructing scrap cuirasses in various shapes and sizes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "cuirass_scrap", "xs_cuirass_scrap", "xl_cuirass_scrap" })
    add_group({
        id = "nested_cuirass_tire",
        name = ccb.content.text("tire cuirasses"),
        description = ccb.content.text("Recipes related to constructing tire cuirasses in various shapes and sizes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "cuirass_tire", "xs_cuirass_tire", "xl_cuirass_tire" })
    add_group({
        id = "nested_cuirass_bronze",
        name = ccb.content.text("bronze cuirasses"),
        description = ccb.content.text("Recipes related to constructing bronze cuirasses in various shapes and sizes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 6,
    }, { "cuirass_bronze", "xs_cuirass_bronze", "xl_cuirass_bronze" })
    add_group({
        id = "nested_armor_lamellar",
        name = ccb.content.text("leather lamellar cuirasses"),
        description = ccb.content.text("Recipes related to constructing leather lamellar cuirasses in various shapes and sizes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "armor_lamellar", "xs_armor_lamellar", "xl_armor_lamellar" })
    add_group({
        id = "nested_armor_lamellar_steel",
        name = ccb.content.text("steel lamellar cuirasses"),
        description = ccb.content.text("Recipes related to constructing steel lamellar cuirasses in various shapes and sizes."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_TORSO",
        activity_level = 2,
    }, {
        "armor_lamellar_lc", "armor_lamellar_ch", "xs_armor_lamellar_lc",
        "xs_armor_lamellar_ch", "xl_armor_lamellar_lc", "xl_armor_lamellar_ch",
    })
    add_group({
        id = "nested_armor_lamellar_steel_repair",
        name = ccb.content.text("steel lamellar repair"),
        description = ccb.content.text("Recipes related to repairing steel lamellar armor in various shapes and sizes."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_TORSO",
        activity_level = 2,
    }, {
        "armor_lamellar_lc_repair", "armor_lamellar_ch_repair", "xs_armor_lamellar_lc_repair",
        "xs_armor_lamellar_ch_repair", "xl_armor_lamellar_lc_repair",
        "xl_armor_lamellar_ch_repair",
    })
    add_group({
        id = "nested_armor_cuirass",
        name = ccb.content.text("bell cuirasses"),
        description = ccb.content.text("Recipes related to constructing Greek cuirasses in various shapes and sizes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 6,
    }, { "armor_cuirass", "xs_armor_cuirass", "xl_armor_cuirass" })
    add_group({
        id = "nested_cuirass_lightplate",
        name = ccb.content.text("plate cuirasses"),
        description = ccb.content.text("Recipes related to constructing plate cuirasses in various shapes and sizes."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 6,
    }, { "cuirass_lightplate", "xs_cuirass_lightplate", "xl_cuirass_lightplate" })
    add_group({
        id = "nested_cuirasses",
        name = ccb.content.text("cuirasses"),
        description = ccb.content.text("Recipes related to constructing different kinds of cuirasses."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_TORSO",
        activity_level = 6,
    }, {
        "nested_scrap_cuirass", "nested_cuirass_tire", "nested_cuirass_bronze",
        "nested_armor_lamellar", "nested_armor_cuirass", "nested_cuirass_lightplate",
    })
end
