local ccb = require("ccb")

return function(add_group)
    add_group({
        id = "nested_every_helm_close",
        name = ccb.content.text("steel close helms"),
        description = ccb.content.text("Recipes related to constructing different thicknesses of steel close helms from different qualities of steel."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_HEAD",
        activity_level = 4,
    }, { "nested_lighthelm_close", "nested_helm_close", "nested_heavyhelm_close" })
    add_group({
        id = "nested_lighthelm_close",
        name = ccb.content.text("light close helms"),
        description = ccb.content.text("Recipes related to creating light close helms to protect the head."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "nested_lc_lighthelm_close", "nested_mc_lighthelm_close", "nested_hc_lighthelm_close",
        "nested_ch_lighthelm_close", "nested_qt_lighthelm_close",
    })
    add_group({
        id = "nested_lc_lighthelm_close",
        name = ccb.content.text("mild steel light close helms"),
        description = ccb.content.text("Recipes related to creating mild steel light close helms to protect the head."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "lc_lighthelm_close", "xl_lc_lighthelm_close" })
    add_group({
        id = "nested_mc_lighthelm_close",
        name = ccb.content.text("medium steel light close helms"),
        description = ccb.content.text("Recipes related to creating light close helms to protect the head."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "mc_lighthelm_close", "xl_mc_lighthelm_close" })
    add_group({
        id = "nested_hc_lighthelm_close",
        name = ccb.content.text("high steel light close helms"),
        description = ccb.content.text("Recipes related to creating light close helms to protect the head."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "hc_lighthelm_close", "xl_hc_lighthelm_close" })
    add_group({
        id = "nested_ch_lighthelm_close",
        name = ccb.content.text("hardened steel light close helms"),
        description = ccb.content.text("Recipes related to creating light close helms to protect the head."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "ch_lighthelm_close", "xl_ch_lighthelm_close" })
    add_group({
        id = "nested_qt_lighthelm_close",
        name = ccb.content.text("tempered steel light close helms"),
        description = ccb.content.text("Recipes related to creating light close helms to protect the head."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "qt_lighthelm_close", "xl_qt_lighthelm_close" })
    add_group({
        id = "nested_helm_close",
        name = ccb.content.text("close helms"),
        description = ccb.content.text("Recipes related to creating close helms to protect the head."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "nested_lc_helm_close", "nested_mc_helm_close", "nested_hc_helm_close",
        "nested_ch_helm_close", "nested_qt_helm_close",
    })
    add_group({
        id = "nested_lc_helm_close",
        name = ccb.content.text("mild steel close helms"),
        description = ccb.content.text("Recipes related to creating mild steel close helms to protect the head."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "lc_helm_close", "xl_lc_helm_close" })
    add_group({
        id = "nested_mc_helm_close",
        name = ccb.content.text("medium steel close helms"),
        description = ccb.content.text("Recipes related to creating close helms to protect the head."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "mc_helm_close", "xl_mc_helm_close" })
    add_group({
        id = "nested_hc_helm_close",
        name = ccb.content.text("high steel close helms"),
        description = ccb.content.text("Recipes related to creating close helms to protect the head."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "hc_helm_close", "xl_hc_helm_close" })
    add_group({
        id = "nested_ch_helm_close",
        name = ccb.content.text("hardened steel close helms"),
        description = ccb.content.text("Recipes related to creating close helms to protect the head."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "ch_helm_close", "xl_ch_helm_close" })
    add_group({
        id = "nested_qt_helm_close",
        name = ccb.content.text("tempered steel close helms"),
        description = ccb.content.text("Recipes related to creating close helms to protect the head."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "qt_helm_close", "xl_qt_helm_close" })
    add_group({
        id = "nested_heavyhelm_close",
        name = ccb.content.text("heavy close helms"),
        description = ccb.content.text("Recipes related to creating heavy close helms to protect the head."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "nested_lc_heavyhelm_close", "nested_mc_heavyhelm_close", "nested_hc_heavyhelm_close",
        "nested_ch_heavyhelm_close", "nested_qt_heavyhelm_close",
    })
    add_group({
        id = "nested_lc_heavyhelm_close",
        name = ccb.content.text("mild steel heavy close helms"),
        description = ccb.content.text("Recipes related to creating mild steel close helms to protect the head."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "lc_heavyhelm_close", "xl_lc_heavyhelm_close" })
    add_group({
        id = "nested_mc_heavyhelm_close",
        name = ccb.content.text("medium steel heavy close helms"),
        description = ccb.content.text("Recipes related to creating close helms to protect the head."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "mc_heavyhelm_close", "xl_mc_heavyhelm_close" })
    add_group({
        id = "nested_hc_heavyhelm_close",
        name = ccb.content.text("high steel heavy close helms"),
        description = ccb.content.text("Recipes related to creating close helms to protect the head."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "hc_heavyhelm_close", "xl_hc_heavyhelm_close" })
    add_group({
        id = "nested_ch_heavyhelm_close",
        name = ccb.content.text("hardened steel heavy close helms"),
        description = ccb.content.text("Recipes related to creating close helms to protect the head."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "ch_heavyhelm_close", "xl_ch_heavyhelm_close" })
    add_group({
        id = "nested_qt_heavyhelm_close",
        name = ccb.content.text("tempered steel heavy close helms"),
        description = ccb.content.text("Recipes related to creating close helms to protect the head."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, { "qt_heavyhelm_close", "xl_qt_heavyhelm_close" })
    add_group({
        id = "nested_primers",
        name = ccb.content.text("firearm primers"),
        description = ccb.content.text("Recipes related to constructing primers, the impact explosives used to initiate the combustion of gunpowder to launch bullets from firearms."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_COMPONENTS",
        activity_level = 2,
    }, {
        "lgpistol_primer", "lgrifle_primer", "shotgun_primer", "smpistol_primer",
        "smrifle_primer",
    })
    add_group({
        id = "nested_casings",
        name = ccb.content.text("ammunition casings"),
        description = ccb.content.text("Recipes related to constructing casings for ammunition."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_COMPONENTS",
        activity_level = 2,
    }, {
        "unprimed_123ln_casing", "unprimed_270win_casing", "unprimed_300blk_casing",
        "unprimed_357sig_casing", "unprimed_380_casing", "unprimed_38_casing",
        "unprimed_40_casing", "unprimed_45_casing", "unprimed_45colt_casing",
        "unprimed_50ae_casing",
    })
    add_group({
        id = "nested_gun_mounts",
        name = ccb.content.text("attachment mounts"),
        description = ccb.content.text("Recipes related to making mounts for attachments on older or makeshift guns."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_MODS",
        activity_level = 4,
    }, { "rail_bayonet_lug" })
    add_group({
        id = "nested_bionic_practice",
        name = ccb.content.text("bionic weaponry"),
        description = ccb.content.text("Recipes for practice with bionic weaponry for combat."),
        category = "CC_PRACTICE",
        subcategory = "CSC_PRACTICE_MELEE",
        activity_level = 4,
    }, {
        "prac_cutting_beg_bionics", "prac_cutting_int_bionics",
        "prac_cutting_beg_bionic_sword", "prac_cutting_int_bionic_sword",
    })
    add_group({
        id = "nested_axes_practice",
        name = ccb.content.text("axes"),
        description = ccb.content.text("Recipes for combat practice with axes."),
        category = "CC_PRACTICE",
        subcategory = "CSC_PRACTICE_MELEE",
        activity_level = 4,
    }, {
        "prac_cutting_beg_great_axe", "prac_cutting_int_great_axe",
        "prac_cutting_beg_hand_axe", "prac_cutting_int_hand_axe",
    })
    add_group({
        id = "nested_cutting_swords_practice",
        name = ccb.content.text("cutting swords"),
        description = ccb.content.text("Recipes for combat practice of slashing swords of all sizes."),
        category = "CC_PRACTICE",
        subcategory = "CSC_PRACTICE_MELEE",
        activity_level = 4,
    }, {
        "prac_cutting_beg_short_sword", "prac_cutting_int_short_sword",
        "prac_cutting_beg_med_sword", "prac_cutting_int_med_sword",
        "prac_cutting_beg_long_sword", "prac_cutting_int_long_sword",
        "prac_cutting_beg_great_sword", "prac_cutting_int_great_sword",
    })
    add_group({
        id = "nested_stabbing_swords_practice",
        name = ccb.content.text("stabbing swords"),
        description = ccb.content.text("Recipes for combat practice of thrusting swords, which require a different training from just slashing with your sword."),
        category = "CC_PRACTICE",
        subcategory = "CSC_PRACTICE_MELEE",
        activity_level = 4,
    }, {
        "prac_stabbing_beg_fencing", "prac_stabbing_int_fencing", "prac_stabbing_beg_thrust",
        "prac_stabbing_int_thrust",
    })
    add_group({
        id = "nested_spears_polearms_practice",
        name = ccb.content.text("spears and polearms"),
        description = ccb.content.text("Recipes for combat practice with long pointed objects, like spears and polearms."),
        category = "CC_PRACTICE",
        subcategory = "CSC_PRACTICE_MELEE",
        activity_level = 4,
    }, {
        "prac_stabbing_beg_spear", "prac_stabbing_int_spear", "prac_stabbing_beg_polearm",
        "prac_stabbing_int_polearm",
    })
    add_group({
        id = "nested_knives_shivs_practice",
        name = ccb.content.text("knives and shivs"),
        description = ccb.content.text("Recipes for combat practice with small pointed objects, like knives and shivs."),
        category = "CC_PRACTICE",
        subcategory = "CSC_PRACTICE_MELEE",
        activity_level = 4,
    }, {
        "prac_stabbing_beg_knife", "prac_stabbing_int_knife", "prac_stabbing_beg_shiv",
        "prac_stabbing_int_shiv",
    })
    add_group({
        id = "nested_batons_and_staffs_practice",
        name = ccb.content.text("batons and quarterstaves"),
        description = ccb.content.text("Recipes for combat practice with thin, stick-like bludgeons like batons and quarterstaves."),
        category = "CC_PRACTICE",
        subcategory = "CSC_PRACTICE_MELEE",
        activity_level = 4,
    }, {
        "prac_bashing_beg_baton", "prac_bashing_int_baton", "prac_bashing_beg_staff",
        "prac_bashing_int_staff",
    })
    add_group({
        id = "nested_maces_and_hammers_practice",
        name = ccb.content.text("maces and great hammers"),
        description = ccb.content.text("Recipes for combat practice with weighty, smashing bludgeons, like maces and great hammers."),
        category = "CC_PRACTICE",
        subcategory = "CSC_PRACTICE_MELEE",
        activity_level = 4,
    }, {
        "prac_bashing_beg_mace", "prac_bashing_int_mace", "prac_bashing_beg_great_hammer",
        "prac_bashing_int_great_hammer",
    })
    add_group({
        id = "nested_firearm_cqc_practice",
        name = ccb.content.text("firearms CQC"),
        description = ccb.content.text("Recipes for CQC practice with firearms."),
        category = "CC_PRACTICE",
        subcategory = "CSC_PRACTICE_MELEE",
        activity_level = 4,
    }, {
        "prac_bashing_beg_rifle", "prac_bashing_int_rifle", "prac_bashing_beg_pistol",
        "prac_bashing_int_pistol",
    })
    add_group({
        id = "nested_lathe_practice",
        name = ccb.content.text("lathe turning"),
        description = ccb.content.text("Recipes for practicing with a manual lathe/mill."),
        category = "CC_PRACTICE",
        subcategory = "CSC_PRACTICE_FABRICATION",
        activity_level = 1,
    }, {
        "prac_machining_lathe_aluminum", "prac_machining_lathe_steel",
        "prac_machining_mill_aluminum", "prac_machining_mill_steel",
    })
    add_group({
        id = "nested_arming_sword",
        name = ccb.content.text("arming swords"),
        description = ccb.content.text("Recipes for making arming swords."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_CUTTING",
        activity_level = 4,
    }, {
        "lc_arming_sword", "mc_arming_sword", "hc_arming_sword", "ch_arming_sword",
        "qt_arming_sword",
    })
    add_group({
        id = "nested_broadsword",
        name = ccb.content.text("broadswords"),
        description = ccb.content.text("Recipes for making broadswords."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_CUTTING",
        activity_level = 4,
    }, {
        "lc_broadsword", "broadsword", "hc_broadsword", "ch_broadsword", "qt_broadsword",
    })
    add_group({
        id = "nested_cavalry_sabre",
        name = ccb.content.text("cavalry sabers"),
        description = ccb.content.text("Recipes for making cavalry sabers."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_CUTTING",
        activity_level = 4,
    }, {
        "lc_cavalry_sabre", "mc_cavalry_sabre", "hc_cavalry_sabre", "ch_cavalry_sabre",
        "qt_cavalry_sabre",
    })
    add_group({
        id = "nested_cutlass",
        name = ccb.content.text("cutlasses"),
        description = ccb.content.text("Recipes for making cutlasses."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_CUTTING",
        activity_level = 4,
    }, {
        "cutlass", "lc_cutlass", "mc_cutlass", "hc_cutlass", "ch_cutlass", "qt_cutlass",
    })
    add_group({
        id = "nested_estoc",
        name = ccb.content.text("estocs"),
        description = ccb.content.text("Recipes for making estocs."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_PIERCING",
        activity_level = 4,
    }, { "lc_estoc", "mc_estoc", "hc_estoc", "ch_estoc", "qt_estoc" })
    add_group({
        id = "nested_falx",
        name = ccb.content.text("falxes"),
        description = ccb.content.text("Recipes for making falxes."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_CUTTING",
        activity_level = 4,
    }, { "lc_falx", "mc_falx", "hc_falx", "ch_falx", "qt_falx" })
    add_group({
        id = "nested_jian",
        name = ccb.content.text("jian"),
        description = ccb.content.text("Recipes for making jian."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_CUTTING",
        activity_level = 4,
    }, { "lc_jian", "mc_jian", "hc_jian", "ch_jian", "qt_jian" })
    add_group({
        id = "nested_katana",
        name = ccb.content.text("katana"),
        description = ccb.content.text("Recipes for making katana."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_CUTTING",
        activity_level = 4,
    }, { "lc_katana", "mc_katana", "hc_katana", "ch_katana", "qt_katana" })
    add_group({
        id = "nested_kriegsmesser",
        name = ccb.content.text("kriegsmessers"),
        description = ccb.content.text("Recipes for making kriegsmessers."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_CUTTING",
        activity_level = 4,
    }, {
        "lc_kriegsmesser", "mc_kriegsmesser", "hc_kriegsmesser", "ch_kriegsmesser",
        "qt_kriegsmesser",
    })
    add_group({
        id = "nested_longsword",
        name = ccb.content.text("longswords"),
        description = ccb.content.text("Recipes for making longswords."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_CUTTING",
        activity_level = 4,
    }, {
        "lc_longsword", "mc_longsword", "hc_longsword", "ch_longsword", "qt_longsword",
    })
    add_group({
        id = "nested_nodachi",
        name = ccb.content.text("nodachi"),
        description = ccb.content.text("Recipes for making nodachi."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_CUTTING",
        activity_level = 4,
    }, { "lc_nodachi", "mc_nodachi", "hc_nodachi", "ch_nodachi", "qt_nodachi" })
    add_group({
        id = "nested_rapier",
        name = ccb.content.text("rapiers"),
        description = ccb.content.text("Recipes for making rapiers."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_PIERCING",
        activity_level = 4,
    }, { "lc_rapier", "rapier", "hc_rapier", "ch_rapier", "qt_rapier" })
    add_group({
        id = "nested_scimitar",
        name = ccb.content.text("shamshirs"),
        description = ccb.content.text("Recipes for making shamshirs."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_CUTTING",
        activity_level = 4,
    }, {
        "lc_scimitar", "mc_scimitar", "hc_scimitar", "ch_scimitar", "qt_scimitar",
    })
    add_group({
        id = "nested_talwar",
        name = ccb.content.text("talwars"),
        description = ccb.content.text("Recipes for making talwars."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_CUTTING",
        activity_level = 4,
    }, { "lc_talwar", "mc_talwar", "hc_talwar", "ch_talwar", "qt_talwar" })
    add_group({
        id = "nested_kilij",
        name = ccb.content.text("kilijes"),
        description = ccb.content.text("Recipes for making kilijes."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_CUTTING",
        activity_level = 4,
    }, { "lc_kilij", "mc_kilij", "hc_kilij", "ch_kilij", "qt_kilij" })
    add_group({
        id = "nested_rambo",
        name = ccb.content.text("survival knives"),
        description = ccb.content.text("Recipes for making survival knives."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_PIERCING",
        activity_level = 4,
    }, {
        "lc_knife_rambo", "knife_rambo", "hc_knife_rambo", "ch_knife_rambo", "qt_knife_rambo",
    })
    add_group({
        id = "nested_trench",
        name = ccb.content.text("trench knives"),
        description = ccb.content.text("Recipes for making trench knives."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_PIERCING",
        activity_level = 4,
    }, {
        "lc_knife_trench", "knife_trench", "hc_knife_trench", "ch_knife_trench",
        "qt_knife_trench",
    })
    add_group({
        id = "nested_kukri",
        name = ccb.content.text("kukris"),
        description = ccb.content.text("Recipes for making kukris."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_CUTTING",
        activity_level = 4,
    }, { "kukri", "lc_kukri", "hc_kukri", "ch_kukri", "qt_kukri" })
    add_group({
        id = "nested_wakizashi",
        name = ccb.content.text("wakizashi"),
        description = ccb.content.text("Recipes for making wakizashi."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_CUTTING",
        activity_level = 4,
    }, {
        "lc_wakizashi", "mc_wakizashi", "hc_wakizashi", "ch_wakizashi", "qt_wakizashi",
    })
    add_group({
        id = "nested_zweihander",
        name = ccb.content.text("zweihänders"),
        description = ccb.content.text("Recipes for making zweihänders."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_CUTTING",
        activity_level = 4,
    }, {
        "lc_zweihander", "mc_zweihander", "hc_zweihander", "ch_zweihander", "qt_zweihander",
    })
    add_group({
        id = "nested_battleaxe",
        name = ccb.content.text("battle axes"),
        description = ccb.content.text("Recipes for making battle axes."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_CUTTING",
        activity_level = 4,
    }, {
        "battleaxe", "lc_battleaxe", "mc_battleaxe", "hc_battleaxe", "ch_battleaxe",
        "qt_battleaxe", "ax_sheets_welded",
    })
    add_group({
        id = "nested_aztec_sword",
        name = ccb.content.text("macuahuitls"),
        description = ccb.content.text("Recipes for making macuahuitls."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_BASHING",
        activity_level = 4,
    }, {
        "glass_macuahuitl", "teeth_macuahuitl", "aztec_sword_scrap", "aztec_sword_stone",
        "nested_steel_aztec_sword",
    })
    add_group({
        id = "nested_steel_aztec_sword",
        name = ccb.content.text("steel bladed macuahuitls"),
        description = ccb.content.text("Recipes related to constructing different qualities of steel bladed macuahuitls."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "lc_aztec_sword", "mc_aztec_sword", "hc_aztec_sword", "ch_aztec_sword",
        "qt_aztec_sword",
    })
    add_group({
        id = "nested_aztec_spear",
        name = ccb.content.text("tepoztopilis"),
        description = ccb.content.text("Recipes for making tepoztopilis."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_BASHING",
        activity_level = 4,
    }, {
        "aztec_spear_glass", "aztec_spear_scrap", "aztec_spear_stone",
        "nested_steel_aztec_spear",
    })
    add_group({
        id = "nested_steel_aztec_spear",
        name = ccb.content.text("steel bladed tepoztopilis"),
        description = ccb.content.text("Recipes related to constructing different qualities of steel bladed tepoztopilis."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "lc_aztec_spear", "mc_aztec_spear", "hc_aztec_spear", "ch_aztec_spear",
        "qt_aztec_spear",
    })
    add_group({
        id = "nested_atlatl_spear",
        name = ccb.content.text("atlatl spears"),
        description = ccb.content.text("Recipes for making atlatl spears."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_OTHER",
        activity_level = 4,
    }, { "wood_atlatl_spear", "bronze_atlatl_spear", "steel_atlatl_spear" })
    add_group({
        id = "nested_methanol_tank",
        name = ccb.content.text("methanol fuel cartridges"),
        description = ccb.content.text("Recipes related to refilling methanol fuel cartridges."),
        category = "CC_ELECTRONIC",
        subcategory = "CSC_ELECTRONIC_TOOLS",
        activity_level = 2,
    }, {
        "5l_methanol_tank", "10l_methanol_tank", "28l_methanol_tank", "60l_methanol_tank",
    })
    add_group({
        id = "nested_aluminum_scrap",
        name = ccb.content.text("scrap aluminum"),
        description = ccb.content.text("Recipes related to creating scrap aluminum."),
        category = "CC_OTHER",
        subcategory = "CSC_OTHER_MATERIALS",
        activity_level = 1,
    }, { "scrap_aluminum_melted_foil", "scrap_aluminum_assorted_scrap" })
    add_group({
        id = "nested_aketon_canvas",
        name = ccb.content.text("canvas aketons"),
        description = ccb.content.text("Recipes related to canvas cloth armor meant to be worn under other armor."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_TORSO",
        activity_level = 2,
    }, {
        "aketon_canvas", "xl_aketon_canvas", "xs_aketon_canvas", "aketon_canvas_vest",
        "xl_aketon_canvas_vest", "xs_aketon_canvas_vest",
    })
    add_group({
        id = "nested_gambeson_canvas",
        name = ccb.content.text("canvas gambesons"),
        description = ccb.content.text("Recipes related to thicker canvas cloth armor meant to be worn standalone."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_TORSO",
        activity_level = 2,
    }, {
        "gambeson_canvas", "xl_gambeson_canvas", "xs_gambeson_canvas",
        "gambeson_canvas_thinsleeved", "xl_gambeson_canvas_thinsleeved",
        "xs_gambeson_canvas_thinsleeved", "gambeson_canvas_vest", "xl_gambeson_canvas_vest",
        "xs_gambeson_canvas_vest",
    })
    add_group({
        id = "nested_armingpants_canvas",
        name = ccb.content.text("canvas arming pants"),
        description = ccb.content.text("Recipes related to armored cloth pants made of canvas."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_LEGS",
        activity_level = 2,
    }, {
        "aketon_pants_canvas", "xl_aketon_pants_canvas", "xs_aketon_pants_canvas",
        "gambeson_pants_canvas", "xl_gambeson_pants_canvas", "xs_gambeson_pants_canvas",
    })
    add_group({
        id = "nested_arminggloves_canvas",
        name = ccb.content.text("canvas arming gloves"),
        description = ccb.content.text("Recipes related to armored cloth gloves made of canvas."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_HANDS",
        activity_level = 2,
    }, {
        "aketon_gloves_canvas", "xl_aketon_gloves_canvas", "xs_aketon_gloves_canvas",
        "gambeson_gloves_canvas", "xl_gambeson_gloves_canvas", "xs_gambeson_gloves_canvas",
    })
    add_group({
        id = "nested_hoods_canvas",
        name = ccb.content.text("canvas coifs"),
        description = ccb.content.text("Recipes related to armored cloth hoods made of canvas."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_HEAD",
        activity_level = 2,
    }, { "aketon_hood_canvas", "xl_aketon_hood_canvas", "xs_aketon_hood_canvas" })
    add_group({
        id = "nested_aketon_nylon",
        name = ccb.content.text("nylon aketons"),
        description = ccb.content.text("Recipes related to synthetic fabric armor meant to be worn under other armor."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_TORSO",
        activity_level = 2,
    }, {
        "aketon_nylon", "xl_aketon_nylon", "xs_aketon_nylon", "aketon_nylon_vest",
        "xl_aketon_nylon_vest", "xs_aketon_nylon_vest",
    })
    add_group({
        id = "nested_gambeson_nylon",
        name = ccb.content.text("nylon gambesons"),
        description = ccb.content.text("Recipes related to thicker synthetic fabric armor meant to be worn standalone."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_TORSO",
        activity_level = 2,
    }, {
        "gambeson_nylon", "xl_gambeson_nylon", "xs_gambeson_nylon",
        "gambeson_nylon_thinsleeved", "xl_gambeson_nylon_thinsleeved",
        "xs_gambeson_nylon_thinsleeved", "gambeson_nylon_vest", "xl_gambeson_nylon_vest",
        "xs_gambeson_nylon_vest",
    })
    add_group({
        id = "nested_armingpants_nylon",
        name = ccb.content.text("nylon arming pants"),
        description = ccb.content.text("Recipes related to armored cloth pants made of synthetic fabric."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_LEGS",
        activity_level = 2,
    }, {
        "aketon_pants_nylon", "xl_aketon_pants_nylon", "xs_aketon_pants_nylon",
        "gambeson_pants_nylon", "xl_gambeson_pants_nylon", "xs_gambeson_pants_nylon",
    })
    add_group({
        id = "nested_arminggloves_nylon",
        name = ccb.content.text("nylon arming gloves"),
        description = ccb.content.text("Recipes related to armored cloth gloves made of synthetic fabric."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_HANDS",
        activity_level = 2,
    }, {
        "aketon_gloves_nylon", "xl_aketon_gloves_nylon", "xs_aketon_gloves_nylon",
        "gambeson_gloves_nylon", "xl_gambeson_gloves_nylon", "xs_gambeson_gloves_nylon",
    })
    add_group({
        id = "nested_hoods_nylon",
        name = ccb.content.text("nylon coifs"),
        description = ccb.content.text("Recipes related to armored cloth hoods made of synthetic fabric."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_HEAD",
        activity_level = 2,
    }, { "aketon_hood_nylon", "xl_aketon_hood_nylon", "xs_aketon_hood_nylon" })
    add_group({
        id = "nested_aketon_wool",
        name = ccb.content.text("wool aketons"),
        description = ccb.content.text("Recipes related to wool armor meant to be worn under other armor."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_TORSO",
        activity_level = 2,
    }, {
        "aketon_wool", "xl_aketon_wool", "xs_aketon_wool", "aketon_wool_vest",
        "xl_aketon_wool_vest", "xs_aketon_wool_vest",
    })
    add_group({
        id = "nested_gambeson_wool",
        name = ccb.content.text("wool gambesons"),
        description = ccb.content.text("Recipes related to thicker wool armor meant to be worn standalone."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_TORSO",
        activity_level = 2,
    }, {
        "gambeson_wool", "xl_gambeson_wool", "xs_gambeson_wool", "gambeson_wool_thinsleeved",
        "xl_gambeson_wool_thinsleeved", "xs_gambeson_wool_thinsleeved", "gambeson_wool_vest",
        "xl_gambeson_wool_vest", "xs_gambeson_wool_vest",
    })
    add_group({
        id = "nested_armingpants_wool",
        name = ccb.content.text("wool arming pants"),
        description = ccb.content.text("Recipes related to armored cloth pants made of wool."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_LEGS",
        activity_level = 2,
    }, {
        "aketon_pants_wool", "xl_aketon_pants_wool", "xs_aketon_pants_wool",
        "gambeson_pants_wool", "xl_gambeson_pants_wool", "xs_gambeson_pants_wool",
    })
    add_group({
        id = "nested_arminggloves_wool",
        name = ccb.content.text("wool arming gloves"),
        description = ccb.content.text("Recipes related to armored cloth gloves made of wool."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_HANDS",
        activity_level = 2,
    }, {
        "aketon_gloves_wool", "xl_aketon_gloves_wool", "xs_aketon_gloves_wool",
        "gambeson_gloves_wool", "xl_gambeson_gloves_wool", "xs_gambeson_gloves_wool",
    })
    add_group({
        id = "nested_hoods_wool",
        name = ccb.content.text("wool coifs"),
        description = ccb.content.text("Recipes related to armored cloth hoods made of wool."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_HEAD",
        activity_level = 2,
    }, { "aketon_hood_wool", "xl_aketon_hood_wool", "xs_aketon_hood_wool" })
    add_group({
        id = "nested_pemmican",
        name = ccb.content.text("pemmican"),
        description = ccb.content.text("Recipes related to making pemmican."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_MEAT",
        activity_level = 2,
    }, { "pemmican", "pemmican_veggy", "pemmican_meat" })
    add_group({
        id = "nested_chairs",
        name = ccb.content.text("chairs"),
        description = ccb.content.text("Recipes related to constructing chairs."),
        category = "CC_OTHER",
        subcategory = "CSC_OTHER_OTHER",
        activity_level = 4,
    }, { "deck_chair", "chair_wood", "chair_wood_black", "chair_wood_white" })
    add_group({
        id = "nested_stools",
        name = ccb.content.text("stools"),
        description = ccb.content.text("Recipes related to constructing stools."),
        category = "CC_OTHER",
        subcategory = "CSC_OTHER_OTHER",
        activity_level = 4,
    }, { "stool_wood", "stool_log" })
    add_group({
        id = "nested_planks_normal",
        name = ccb.content.text("planks"),
        description = ccb.content.text("Recipes related to constructing 4 ft planks."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "2x4_from long planks by hand", "2x4_from long planks with powertools",
        "2x4_from logs with powertools",
    })
    add_group({
        id = "nested_planks_short",
        name = ccb.content.text("short planks"),
        description = ccb.content.text("Recipes related to constructing 2 ft planks."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "plank_short_from long planks by hand", "plank_short_from long planks with powertools",
        "plank_short_from planks by hand", "plank_short_from planks with powertools",
    })
    add_group({
        id = "nested_posts_normal",
        name = ccb.content.text("wooden posts"),
        description = ccb.content.text("Recipes related to constructing 4 ft wooden posts."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "wooden_post_from long posts by hand", "wooden_post_from long posts with powertools",
    })
    add_group({
        id = "nested_posts_short",
        name = ccb.content.text("short wooden posts"),
        description = ccb.content.text("Recipes related to constructing 2 ft wooden posts."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 4,
    }, {
        "wooden_post_short_from long posts by hand",
        "wooden_post_short_from long posts with powertools",
        "wooden_post_short_from posts by hand", "wooden_post_short_from posts with powertools",
    })
    add_group({
        id = "nested_posts_all",
        name = ccb.content.text("wooden posts"),
        description = ccb.content.text("Recipes related to constructing all wooden posts."),
        category = "CC_OTHER",
        subcategory = "CSC_OTHER_MATERIALS",
        activity_level = 4,
    }, { "nested_posts_short", "nested_posts_normal", "wooden_post_long" })
    add_group({
        id = "nested_bots",
        name = ccb.content.text("inactive bots"),
        description = ccb.content.text("Recipes related to constructing deployable robots."),
        category = "CC_ELECTRONIC",
        subcategory = "CSC_ELECTRONIC_OTHER",
        activity_level = 2,
    }, {
        "bot_crows_m240", "bot_rifleturret", "bot_c4_hack", "bot_hazmatbot", "bot_EMP_hack",
        "bot_flashbang_hack", "bot_grenade_hack", "bot_grocerybot", "bot_science_bot",
        "bot_talon_m202a1", "bot_antimateriel", "bot_dispatch", "bot_dispatch_military",
        "bot_turret_searchlight", "bot_nursebot", "bot_skitterbot", "bot_secubot",
        "bot_tazer_hack", "bot_gasbomb_hack", "bot_turret",
    })
    add_group({
        id = "nested_planks_all",
        name = ccb.content.text("planks"),
        description = ccb.content.text("Recipes related to constructing all planks."),
        category = "CC_OTHER",
        subcategory = "CSC_OTHER_MATERIALS",
        activity_level = 4,
    }, { "nested_planks_short", "nested_planks_normal", "plank_long" })
    add_group({
        id = "nested_lc_brigandine_arms",
        name = ccb.content.text("mild steel splint arm guards"),
        description = ccb.content.text("Recipes related to constructing various sizes of splint arm guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "armguard_lc_brigandine", "armguard_lc_brigandine_xs", "xl_armguard_lc_brigandine",
    })
    add_group({
        id = "nested_mc_brigandine_arms",
        name = ccb.content.text("medium steel splint arm guards"),
        description = ccb.content.text("Recipes related to constructing various sizes of splint arm guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "armguard_mc_brigandine", "armguard_mc_brigandine_xs", "xl_armguard_mc_brigandine",
    })
    add_group({
        id = "nested_hc_brigandine_arms",
        name = ccb.content.text("high steel splint arm guards"),
        description = ccb.content.text("Recipes related to constructing various sizes of splint arm guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "armguard_hc_brigandine", "armguard_hc_brigandine_xs", "xl_armguard_hc_brigandine",
    })
    add_group({
        id = "nested_ch_brigandine_arms",
        name = ccb.content.text("hardened steel splint arm guards"),
        description = ccb.content.text("Recipes related to constructing various sizes of splint arm guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "armguard_ch_brigandine", "armguard_ch_brigandine_xs", "xl_armguard_ch_brigandine",
    })
    add_group({
        id = "nested_qt_brigandine_arms",
        name = ccb.content.text("tempered steel splint arm guards"),
        description = ccb.content.text("Recipes related to constructing various sizes of splint arm guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "armguard_qt_brigandine", "armguard_qt_brigandine_xs", "xl_armguard_qt_brigandine",
    })
    add_group({
        id = "nested_all_brigandine_arms",
        name = ccb.content.text("steel splint arm guards"),
        description = ccb.content.text("Recipes related to constructing various sizes of splint arm guards."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_ARMS",
        activity_level = 2,
    }, {
        "nested_lc_brigandine_arms", "nested_mc_brigandine_arms", "nested_hc_brigandine_arms",
        "nested_ch_brigandine_arms", "nested_qt_brigandine_arms",
    })
    add_group({
        id = "nested_lc_elbow_guards",
        name = ccb.content.text("mild steel elbow guards"),
        description = ccb.content.text("Recipes related to forging various sizes of elbow guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "lc_elbow_guards", "lc_elbow_guards_xs", "xl_lc_elbow_guards" })
    add_group({
        id = "nested_mc_elbow_guards",
        name = ccb.content.text("medium steel elbow guards"),
        description = ccb.content.text("Recipes related to forging various sizes of elbow guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "mc_elbow_guards", "mc_elbow_guards_xs", "xl_mc_elbow_guards" })
    add_group({
        id = "nested_hc_elbow_guards",
        name = ccb.content.text("high steel elbow guards"),
        description = ccb.content.text("Recipes related to forging various sizes of elbow guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "hc_elbow_guards", "hc_elbow_guards_xs", "xl_hc_elbow_guards" })
    add_group({
        id = "nested_ch_elbow_guards",
        name = ccb.content.text("hardened steel elbow guards"),
        description = ccb.content.text("Recipes related to forging various sizes of elbow guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "ch_elbow_guards", "ch_elbow_guards_xs", "xl_ch_elbow_guards" })
    add_group({
        id = "nested_qt_elbow_guards",
        name = ccb.content.text("tempered steel elbow guards"),
        description = ccb.content.text("Recipes related to forging various sizes of elbow guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "qt_elbow_guards", "qt_elbow_guards_xs", "xl_qt_elbow_guards" })
    add_group({
        id = "nested_all_elbow_guards",
        name = ccb.content.text("steel elbow guards"),
        description = ccb.content.text("Recipes related to forging various sizes of elbow guards."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_ARMS",
        activity_level = 2,
    }, {
        "nested_lc_elbow_guards", "nested_mc_elbow_guards", "nested_hc_elbow_guards",
        "nested_ch_elbow_guards", "nested_qt_elbow_guards",
    })
    add_group({
        id = "nested_lc_vambrace_brigandine",
        name = ccb.content.text("mild steel splint vambraces"),
        description = ccb.content.text("Recipes related to forging various sizes of splint mail vambraces."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "lc_vambrace_brigandine", "xl_lc_vambrace_brigandine", "xs_lc_vambrace_brigandine",
    })
    add_group({
        id = "nested_mc_vambrace_brigandine",
        name = ccb.content.text("medium steel splint mail vambraces"),
        description = ccb.content.text("Recipes related to forging various sizes of splint mail vambraces."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "mc_vambrace_brigandine", "xl_mc_vambrace_brigandine", "xs_mc_vambrace_brigandine",
    })
    add_group({
        id = "nested_hc_vambrace_brigandine",
        name = ccb.content.text("high steel splint mail vambraces"),
        description = ccb.content.text("Recipes related to forging various sizes of splint mail vambraces."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "hc_vambrace_brigandine", "xl_hc_vambrace_brigandine", "xs_hc_vambrace_brigandine",
    })
    add_group({
        id = "nested_ch_vambrace_brigandine",
        name = ccb.content.text("hardened steel splint mail vambraces"),
        description = ccb.content.text("Recipes related to forging various sizes of splint mail vambraces."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "ch_vambrace_brigandine", "xl_ch_vambrace_brigandine", "xs_ch_vambrace_brigandine",
    })
    add_group({
        id = "nested_qt_vambrace_brigandine",
        name = ccb.content.text("tempered steel splint mail vambraces"),
        description = ccb.content.text("Recipes related to forging various sizes of splint mail vambraces."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "qt_vambrace_brigandine", "xl_qt_vambrace_brigandine", "xs_qt_vambrace_brigandine",
    })
    add_group({
        id = "nested_all_vambrace_brigandine",
        name = ccb.content.text("splint mail vambraces"),
        description = ccb.content.text("Recipes related to forging various sizes of splint mail vambraces."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_ARMS",
        activity_level = 2,
    }, {
        "nested_lc_vambrace_brigandine", "nested_mc_vambrace_brigandine",
        "nested_hc_vambrace_brigandine", "nested_ch_vambrace_brigandine",
        "nested_qt_vambrace_brigandine",
    })
    add_group({
        id = "nested_lc_greaves_brigandine",
        name = ccb.content.text("mild steel splint greaves"),
        description = ccb.content.text("Recipes related to constructing various sizes of splint greaves."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "lc_greaves_brigandine", "xl_lc_greaves_brigandine", "xs_lc_greaves_brigandine",
    })
    add_group({
        id = "nested_mc_greaves_brigandine",
        name = ccb.content.text("medium steel splint greaves"),
        description = ccb.content.text("Recipes related to constructing various sizes of splint greaves."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "mc_greaves_brigandine", "xl_mc_greaves_brigandine", "xs_mc_greaves_brigandine",
    })
    add_group({
        id = "nested_hc_greaves_brigandine",
        name = ccb.content.text("high steel splint greaves"),
        description = ccb.content.text("Recipes related to constructing various sizes of splint greaves."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "hc_greaves_brigandine", "xl_hc_greaves_brigandine", "xs_hc_greaves_brigandine",
    })
    add_group({
        id = "nested_ch_greaves_brigandine",
        name = ccb.content.text("hardened steel splint greaves"),
        description = ccb.content.text("Recipes related to constructing various sizes of splint greaves."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "ch_greaves_brigandine", "xl_ch_greaves_brigandine", "xs_ch_greaves_brigandine",
    })
    add_group({
        id = "nested_qt_greaves_brigandine",
        name = ccb.content.text("tempered steel splint greaves"),
        description = ccb.content.text("Recipes related to constructing various sizes of splint greaves."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "qt_greaves_brigandine", "xl_qt_greaves_brigandine", "xs_qt_greaves_brigandine",
    })
    add_group({
        id = "nested_all_greaves_brigandine",
        name = ccb.content.text("splint mail greaves"),
        description = ccb.content.text("Recipes related to forging various sizes of splint mail greaves."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_LEGS",
        activity_level = 2,
    }, {
        "nested_lc_greaves_brigandine", "nested_mc_greaves_brigandine",
        "nested_hc_greaves_brigandine", "nested_ch_greaves_brigandine",
        "nested_qt_greaves_brigandine",
    })
    add_group({
        id = "nested_lc_brigandine_legs",
        name = ccb.content.text("mild steel splint leg guards"),
        description = ccb.content.text("Recipes related to constructing various sizes of splint leg guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "legguard_lc_brigandine", "legguard_lc_brigandine_xs", "xl_legguard_lc_brigandine",
    })
    add_group({
        id = "nested_mc_brigandine_legs",
        name = ccb.content.text("medium steel splint leg guards"),
        description = ccb.content.text("Recipes related to constructing various sizes of splint leg guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "legguard_mc_brigandine", "legguard_mc_brigandine_xs", "xl_legguard_mc_brigandine",
    })
    add_group({
        id = "nested_hc_brigandine_legs",
        name = ccb.content.text("high steel splint leg guards"),
        description = ccb.content.text("Recipes related to constructing various sizes of splint leg guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "legguard_hc_brigandine", "legguard_hc_brigandine_xs", "xl_legguard_hc_brigandine",
    })
    add_group({
        id = "nested_ch_brigandine_legs",
        name = ccb.content.text("hardened steel splint leg guards"),
        description = ccb.content.text("Recipes related to constructing various sizes of splint leg guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "legguard_ch_brigandine", "legguard_ch_brigandine_xs", "xl_legguard_ch_brigandine",
    })
    add_group({
        id = "nested_qt_brigandine_legs",
        name = ccb.content.text("tempered steel splint leg guards"),
        description = ccb.content.text("Recipes related to constructing various sizes of splint leg guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "legguard_qt_brigandine", "legguard_qt_brigandine_xs", "xl_legguard_qt_brigandine",
    })
    add_group({
        id = "nested_all_brigandine_legs",
        name = ccb.content.text("steel splint leg guards"),
        description = ccb.content.text("Recipes related to constructing various sizes of splint leg guards."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_LEGS",
        activity_level = 2,
    }, {
        "nested_lc_brigandine_legs", "nested_mc_brigandine_legs", "nested_hc_brigandine_legs",
        "nested_ch_brigandine_legs", "nested_qt_brigandine_legs",
    })
    add_group({
        id = "nested_lc_knee_guards",
        name = ccb.content.text("mild steel knee guards"),
        description = ccb.content.text("Recipes related to forging various sizes of knee guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "lc_knee_guards", "lc_knee_guards_xs", "xl_lc_knee_guards" })
    add_group({
        id = "nested_mc_knee_guards",
        name = ccb.content.text("medium steel knee guards"),
        description = ccb.content.text("Recipes related to forging various sizes of knee guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "mc_knee_guards", "mc_knee_guards_xs", "xl_mc_knee_guards" })
    add_group({
        id = "nested_hc_knee_guards",
        name = ccb.content.text("high steel knee guards"),
        description = ccb.content.text("Recipes related to forging various sizes of knee guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "hc_knee_guards", "hc_knee_guards_xs", "xl_hc_knee_guards" })
    add_group({
        id = "nested_ch_knee_guards",
        name = ccb.content.text("hardened steel knee guards"),
        description = ccb.content.text("Recipes related to forging various sizes of knee guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "ch_knee_guards", "ch_knee_guards_xs", "xl_ch_knee_guards" })
    add_group({
        id = "nested_qt_knee_guards",
        name = ccb.content.text("tempered steel knee guards"),
        description = ccb.content.text("Recipes related to forging various sizes of knee guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "qt_knee_guards", "qt_knee_guards_xs", "xl_qt_knee_guards" })
    add_group({
        id = "nested_all_knee_guards",
        name = ccb.content.text("steel knee guards"),
        description = ccb.content.text("Recipes related to forging various sizes of knee guards."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_LEGS",
        activity_level = 2,
    }, {
        "nested_lc_knee_guards", "nested_mc_knee_guards", "nested_hc_knee_guards",
        "nested_ch_knee_guards", "nested_qt_knee_guards",
    })
end
