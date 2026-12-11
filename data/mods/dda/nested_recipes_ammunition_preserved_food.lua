local ccb = require("ccb")

return function(add_group)
    add_group({
        id = "nested_9mm",
        name = ccb.content.text("9x19mm ammo"),
        description = ccb.content.text("Recipes related to reloading 9x19mm ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_PISTOL",
        activity_level = 1,
    }, {
        "reloaded_9mmfmj", "reloaded_9mm", "reloaded_9mmP", "reloaded_9mmP2", "bp_9mmfmj",
        "bp_9mm", "matchhead_9mmfmj", "matchhead_9mm",
    })
    add_group({
        id = "nested_40sw",
        name = ccb.content.text(".40 S&W ammo"),
        description = ccb.content.text("Recipes related to reloading .40 S&W ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_PISTOL",
        activity_level = 1,
    }, {
        "reloaded_40sw", "reloaded_40fmj", "bp_40fmj", "bp_40sw", "matchhead_40fmj",
        "matchhead_40sw",
    })
    add_group({
        id = "nested_32acp",
        name = ccb.content.text(".32 ACP ammo"),
        description = ccb.content.text("Recipes related to reloading .32 ACP ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_PISTOL",
        activity_level = 1,
    }, {
        "reloaded_32_acp", "reloaded_32_acp_jhp", "bp_32_acp", "bp_32_acp_jhp",
        "matchhead_32_acp", "matchhead_32_acp_jhp",
    })
    add_group({
        id = "nested_38_special",
        name = ccb.content.text(".38 Special ammo"),
        description = ccb.content.text("Recipes related to reloading .38 Special ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_PISTOL",
        activity_level = 1,
    }, {
        "reloaded_38_fmj", "reloaded_38_special", "reloaded_38_special_p", "bp_38_fmj",
        "bp_38_special", "matchhead_38_fmj", "matchhead_38_special",
    })
    add_group({
        id = "nested_38_super",
        name = ccb.content.text(".38 Super ammo"),
        description = ccb.content.text("Recipes related to reloading .38 Super ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_PISTOL",
        activity_level = 1,
    }, {
        "reloaded_38super_fmj", "reloaded_38_super", "bp_38super_fmj", "bp_38super",
        "matchhead_38_super_fmj", "matchhead_38_super",
    })
    add_group({
        id = "nested_44_magnum",
        name = ccb.content.text(".44 Magnum ammo"),
        description = ccb.content.text("Recipes related to reloading .44 Magnum ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_PISTOL",
        activity_level = 1,
    }, { "reloaded_44fmj", "reloaded_44magnum", "bp_44fmj", "bp_44magnum" })
    add_group({
        id = "nested_45_acp",
        name = ccb.content.text(".45 ACP ammo"),
        description = ccb.content.text("Recipes related to reloading .45 ACP ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_PISTOL",
        activity_level = 1,
    }, {
        "reloaded_45_acp", "reloaded_45_jhp", "reloaded_45_super", "bp_45_acp", "bp_45_jhp",
        "matchhead_45_acp", "matchhead_45_jhp",
    })
    add_group({
        id = "nested_500_s&w",
        name = ccb.content.text(".500 S&W Magnum ammo"),
        description = ccb.content.text("Recipes related to reloading .500 S&W Magnum ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_PISTOL",
        activity_level = 1,
    }, { "reloaded_500_Magnum", "bp_500_Magnum" })
    add_group({
        id = "nested_50_ae",
        name = ccb.content.text(".50 AE ammo"),
        description = ccb.content.text("Recipes related to reloading .50 AE ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_PISTOL",
        activity_level = 1,
    }, {
        "reloaded_50ae_fmj", "reloaded_50ae_jhp", "bp_50ae_fmj", "bp_50ae_jhp",
        "matchhead_50ae_fmj", "matchhead_50ae_jhp",
    })
    add_group({
        id = "nested_762_25",
        name = ccb.content.text("7.62x25mm ammo"),
        description = ccb.content.text("Recipes related to reloading 7.62x25mm ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_PISTOL",
        activity_level = 1,
    }, { "reloaded_762_25", "bp_762_25", "matchhead_762_25" })
    add_group({
        id = "nested_9x18",
        name = ccb.content.text("9x18mm ammo"),
        description = ccb.content.text("Recipes related to reloading 9x18mm ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_PISTOL",
        activity_level = 1,
    }, {
        "reloaded_9x18mmfmj", "reloaded_9x18mm", "reloaded_9x18mmP2", "bp_9x18mmfmj",
        "bp_9x18mm", "matchhead_9x18mmfmj", "matchhead_9x18mm",
    })
    add_group({
        id = "nested_380_acp",
        name = ccb.content.text(".380 ACP ammo"),
        description = ccb.content.text("Recipes related to reloading .380 ACP ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_PISTOL",
        activity_level = 1,
    }, {
        "reloaded_380_FMJ", "reloaded_380_JHP", "reloaded_380_p", "bp_380_FMJ", "bp_380_JHP",
        "matchhead_380_FMJ", "matchhead_380_JHP",
    })
    add_group({
        id = "nested_57",
        name = ccb.content.text("5.7x28mm ammo"),
        description = ccb.content.text("Recipes related to reloading 5.7x28mm ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_PISTOL",
        activity_level = 1,
    }, { "reloaded_57mm", "bp_57mm" })
    add_group({
        id = "nested_357_sig",
        name = ccb.content.text(".357 SIG ammo"),
        description = ccb.content.text("Recipes related to reloading .357 SIG ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_PISTOL",
        activity_level = 1,
    }, {
        "reloaded_357sig_fmj", "reloaded_357sig_jhp", "bp_357sig_fmj", "bp_357sig_jhp",
        "matchhead_357sig_fmj", "matchhead_357sig_jhp",
    })
    add_group({
        id = "nested_357_magnum",
        name = ccb.content.text(".357 Magnum ammo"),
        description = ccb.content.text("Recipes related to reloading .357 Magnum ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_PISTOL",
        activity_level = 1,
    }, {
        "reloaded_357mag_fmj", "reloaded_357mag_jhp", "bp_357mag_fmj", "bp_357mag_jhp",
        "matchhead_357mag_fmj", "matchhead_357mag_jhp",
    })
    add_group({
        id = "nested_10mm",
        name = ccb.content.text("10mm Auto ammo"),
        description = ccb.content.text("Recipes related to reloading 10mm Auto ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_PISTOL",
        activity_level = 1,
    }, {
        "reloaded_10mm_fmj", "reloaded_10mm_jhp", "reloaded_10mmP", "bp_10mm_fmj",
        "bp_10mm_jhp", "matchhead_10mm_fmj", "matchhead_10mm_jhp",
    })
    add_group({
        id = "nested_454",
        name = ccb.content.text(".454 Casull ammo"),
        description = ccb.content.text("Recipes related to reloading .454 Casull ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_PISTOL",
        activity_level = 1,
    }, { "reloaded_454_Casull", "bp_454_Casull" })
    add_group({
        id = "nested_45colt",
        name = ccb.content.text(".45 Colt ammo"),
        description = ccb.content.text("Recipes related to reloading .45 Colt ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_PISTOL",
        activity_level = 1,
    }, {
        "reloaded_45colt_fmj", "reloaded_45colt_jhp", "reloaded_45colt_cowboy",
        "bp_45colt_fmj", "bp_45colt_jhp", "bp_45colt_cowboy", "matchhead_45colt_fmj",
        "matchhead_45colt_jhp", "matchhead_45colt_cowboy",
    })
    add_group({
        id = "nested_460",
        name = ccb.content.text(".460 S&W Magnum ammo"),
        description = ccb.content.text("Recipes related to reloading .460 S&W ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_PISTOL",
        activity_level = 1,
    }, { "reloaded_460sw", "reloaded_460sw_jhp" })
    add_group({
        id = "nested_22lr",
        name = ccb.content.text(".22 LR ammo"),
        description = ccb.content.text("Recipes related to reloading .22 LR ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_RIFLE",
        activity_level = 1,
    }, {
        "reloaded_22_lr", "reloaded_22_fmj", "bp_22_lr", "bp_22_fmj", "matchhead_22_lr",
        "matchhead_22_fmj",
    })
    add_group({
        id = "nested_223",
        name = ccb.content.text(".223/5.56x45mm ammo"),
        description = ccb.content.text("Recipes related to reloading .223/5.56x45mm ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_RIFLE",
        activity_level = 1,
    }, {
        "reloaded_223", "bp_223", "reloaded_556", "reloaded_556_incendiary", "bp_556",
        "bp_556_incendiary",
    })
    add_group({
        id = "nested_270",
        name = ccb.content.text(".270 Winchester ammo"),
        description = ccb.content.text("Recipes related to reloading .270 Winchester ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_RIFLE",
        activity_level = 1,
    }, {
        "reloaded_270win_jsp", "reloaded_270win_fmj", "bp_270win_jsp", "bp_270win_fmj",
    })
    add_group({
        id = "nested_300winmag",
        name = ccb.content.text(".300 Winchester Magnum ammo"),
        description = ccb.content.text("Recipes related to reloading .300 Winchester Magnum ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_RIFLE",
        activity_level = 1,
    }, { "reloaded_300_winmag", "bp_300_winmag" })
    add_group({
        id = "nested_3006",
        name = ccb.content.text(".30-06 Springfield ammo"),
        description = ccb.content.text("Recipes related to reloading .30-06 Springfield ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_RIFLE",
        activity_level = 1,
    }, {
        "reloaded_3006", "reloaded_3006_jsp", "reloaded_3006fmj", "reloaded_3006_incendiary",
        "bp_3006", "bp_3006_jsp", "bp_3006fmj", "bp_3006_incendiary",
    })
    add_group({
        id = "nested_308",
        name = ccb.content.text(".308/7.62x51mm ammo"),
        description = ccb.content.text("Recipes related to reloading .308/7.62x51mm ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_RIFLE",
        activity_level = 1,
    }, {
        "reloaded_308", "reloaded_308_from_762x51", "bp_308", "bp_308_from_762x51",
        "reloaded_762_51", "reloaded_762_51_from_308", "reloaded_762_51_incendiary",
        "reloaded_762_51_incendiary_from_308", "bp_762_51", "bp_762_51_from_308",
        "bp_762_51_incendiary", "bp_762_51_incendiary_from_308",
    })
    add_group({
        id = "nested_4570",
        name = ccb.content.text(".45-70 ammo"),
        description = ccb.content.text("Recipes related to reloading .45-70 ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_RIFLE",
        activity_level = 1,
    }, {
        "reloaded_4570_sp", "reloaded_4570_pen", "reloaded_4570_low", "reloaded_4570_bp",
    })
    add_group({
        id = "nested_50bmg",
        name = ccb.content.text(".50 BMG ammo"),
        description = ccb.content.text("Recipes related to reloading .50 BMG ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_RIFLE",
        activity_level = 1,
    }, {
        "reloaded_50bmg", "reloaded_50_incendiary", "reloaded_50ss", "bp_50match",
        "bp_50_incendiary", "bp_50ss", "reloaded_50bmgfmj", "bp_50bmgfmj",
    })
    add_group({
        id = "nested_545",
        name = ccb.content.text("5.45x45mm ammo"),
        description = ccb.content.text("Recipes related to reloading 5.45x45mm ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_RIFLE",
        activity_level = 1,
    }, { "reloaded_545", "reloaded_545_ap", "bp_545", "bp_545_ap" })
    add_group({
        id = "nested_300blk",
        name = ccb.content.text(".300 AAC Blackout ammo"),
        description = ccb.content.text("Recipes related to reloading .300 AAC Blackout ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_RIFLE",
        activity_level = 1,
    }, { "reloaded_300blk", "reloaded_300blk_ss", "bp_300blk", "bp_300blk_ss" })
    add_group({
        id = "nested_458",
        name = ccb.content.text(".458 Winchester Magnum ammo"),
        description = ccb.content.text("Recipes related to reloading .458 Winchester Magnum ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_RIFLE",
        activity_level = 1,
    }, { "reloaded_458wm", "bp_458wm" })
    add_group({
        id = "nested_762x54",
        name = ccb.content.text("7.62x54mmR ammo"),
        description = ccb.content.text("Recipes related to reloading 7.62x54mmR ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_RIFLE",
        activity_level = 1,
    }, { "reloaded_762_54R", "bp_762_54R" })
    add_group({
        id = "nested_762x39",
        name = ccb.content.text("7.62x39mm ammo"),
        description = ccb.content.text("Recipes related to reloading 7.62x39mm ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_RIFLE",
        activity_level = 1,
    }, { "reloaded_762_m87", "reloaded_762_jhp", "bp_762_m87", "bp_762_jhp" })
    add_group({
        id = "nested_303",
        name = ccb.content.text(".303 British ammo"),
        description = ccb.content.text("Recipes related to reloading .303 British ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_RIFLE",
        activity_level = 1,
    }, {
        "reloaded_303", "reloaded_303fmj", "reloaded_303sp", "bp_303", "bp_303fmj", "bp_303sp",
    })
    add_group({
        id = "nested_77_arisaka",
        name = ccb.content.text("7.7x58mm Arisaka ammo"),
        description = ccb.content.text("Recipes related to reloading 7.7x58mm Arisaka ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_RIFLE",
        activity_level = 1,
    }, {
        "reloaded_77mm_arisaka_jsp", "bp_77mm_arisaka_jsp", "reloaded_303sp", "bp_303",
        "bp_303fmj", "bp_303sp",
    })
    add_group({
        id = "nested_30carbine",
        name = ccb.content.text(".30 Carbine ammo"),
        description = ccb.content.text("Recipes related to reloading .30 Carbine ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_RIFLE",
        activity_level = 1,
    }, {
        "reloaded_30carbine", "reloaded_30carbine_jsp", "bp_30carbine", "bp_30carbine_jsp",
        "matchhead_30carbine", "matchhead_30carbine_jsp",
    })
    add_group({
        id = "nested_123ln",
        name = ccb.content.text("12.3ln ammo"),
        description = ccb.content.text("Recipes related to reloading 12.3ln ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_RIFLE",
        activity_level = 1,
    }, { "reloaded_123ln", "bp_123ln", "reloaded_123ln_ap", "bp_123ln_ap" })
    add_group({
        id = "nested_50beowulf",
        name = ccb.content.text(".50 Beowulf ammo"),
        description = ccb.content.text("Recipes related to reloading .50 Beowulf ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_RIFLE",
        activity_level = 1,
    }, {
        "reloaded_50beowulf_xtp", "reloaded_50beowulf_penetrator", "bp_50beowulf_xtp",
        "bp_50beowulf_penetrator",
    })
    add_group({
        id = "nested_450",
        name = ccb.content.text(".450 Bushmaster ammo"),
        description = ccb.content.text("Recipes related to reloading .450 Bushmaster ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_RIFLE",
        activity_level = 1,
    }, {
        "reloaded_450_ftx", "reloaded_450_penetrator", "bp_450_ftx", "bp_450_penetrator",
    })
    add_group({
        id = "nested_338",
        name = ccb.content.text(".338 Lapua Magnum ammo"),
        description = ccb.content.text("Recipes related to reloading .338 Lapua Magnum ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_RIFLE",
        activity_level = 1,
    }, {
        "reloaded_338lapua_hpbt", "reloaded_338lapua_fmjbt", "reloaded_338lapua_api",
        "bp_338lapua_hpbt", "bp_338lapua_fmjbt", "bp_338lapua_api",
    })
    add_group({
        id = "nested_3030",
        name = ccb.content.text(".30-30 Winchester ammo"),
        description = ccb.content.text("Recipes related to reloading .30-30 Winchester ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_RIFLE",
        activity_level = 1,
    }, {
        "reloaded_3030", "reloaded_3030_fmj", "reloaded_3030_bp", "reloaded_3030_fmj_bp",
    })
    add_group({
        id = "nested_12_gauge",
        name = ccb.content.text("12 gauge ammo"),
        description = ccb.content.text("Recipes related to reloading 12 gauge ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_SHOT",
        activity_level = 1,
    }, {
        "reloaded_shot_00", "reloaded_shot_bird", "reloaded_shot_slug", "wax_slug",
        "shot_scrap", "reloaded_shot_dragon", "reloaded_shot_flechette", "bp_shot_00",
        "bp_shot_bird", "bp_shot_slug", "bp_shot_scrap", "bp_shot_dragon", "bp_shot_flechette",
        "bp_shot_00_with dowel", "bp_shot_bird_with dowel", "bp_shot_slug_with dowel",
        "bp_shot_scrap_with dowel", "bp_shot_dragon_with dowel",
    }, { "bp_shot_flechette_with dowel" })
    add_group({
        id = "nested_410bore",
        name = ccb.content.text(".410 bore ammo"),
        description = ccb.content.text("Recipes related to reloading .410 bore ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_SHOT",
        activity_level = 1,
    }, {
        "reloaded_410shot_000", "reloaded_410shot_bird", "reloaded_410shot_slug",
        "410shot_scrap", "bp_410shot_000", "bp_410shot_bird", "bp_410shot_slug",
        "bp_410shot_scrap", "bp_410shot_000_with_dowel", "bp_410shot_bird_with_dowel",
        "bp_410shot_slug_with_dowel", "bp_410shot_scrap_with_dowel",
    })
    add_group({
        id = "nested_blunderbuss",
        name = ccb.content.text("blunderbuss ammo"),
        description = ccb.content.text("Recipes related to reloading blunderbuss ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_SHOT",
        activity_level = 1,
    }, {
        "blun_lead_shot", "blun_shot", "blun_shot_using_big_scrap", "blun_slug_using_lead",
        "blun_flechette",
    })
    add_group({
        id = "nested_40x46",
        name = ccb.content.text("40x46mm ammo"),
        description = ccb.content.text("Recipes related to reloading 40x46mm ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_SHOT",
        activity_level = 1,
    }, {
        "40x46mm_hornets_nest_22lr", "40x46mm_hornets_nest_410_slug",
        "40x46mm_hornets_nest_410_bird", "40x46mm_hornets_nest_410",
        "40x46mm_hornets_nest_410_scrap",
    })
    add_group({
        id = "nested_40x53",
        name = ccb.content.text("40x53mm ammo"),
        description = ccb.content.text("Recipes related to reloading 40x53mm ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_SHOT",
        activity_level = 1,
    }, {
        "40x53mm_buckshot_m169", "40x53mm_slug_m169", "40x53mm_flechette_m169",
        "bp_40x53mm_buckshot_m169", "bp_40x53mm_slug_m169", "bp_40x53mm_flechette_m169",
    })
    add_group({
        id = "nested_wood_sword",
        name = ccb.content.text("wooden swords"),
        description = ccb.content.text("Recipes for making wooden swords with various purposes and levels of refinement."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_BASHING",
        activity_level = 2,
    }, { "sword_wood", "sword_wood_large", "sword_nail", "bokken" })
    add_group({
        id = "nested_warhammer",
        name = ccb.content.text("warhammers"),
        description = ccb.content.text("Recipes for making hammers used as weapons instead of tools."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_BASHING",
        activity_level = 2,
    }, {
        "warhammer", "lucern_hammer", "homemade_polehammer", "crowbar_warhammer",
    })
    add_group({
        id = "nested_bat",
        name = ccb.content.text("bats"),
        description = ccb.content.text("Recipes for making baseball bats and improving them with various materials."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_BASHING",
        activity_level = 2,
    }, {
        "bat", "bat_with_lathe", "nailbat", "bwirebat", "nutboltbat", "bat_metal_bolt",
        "goedendag_bat",
    })
    add_group({
        id = "nested_baton",
        name = ccb.content.text("batons"),
        description = ccb.content.text("Recipes for making bashing sticks known variously as batons, tonfas or truncheons."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_BASHING",
        activity_level = 2,
    }, { "tonfa", "tonfa_wood", "shocktonfa_off", "blackjack", "cudgel" })
    add_group({
        id = "nested_club",
        name = ccb.content.text("clubs"),
        description = ccb.content.text("Recipes for making wooden clubs of various levels of refinement."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_BASHING",
        activity_level = 2,
    }, {
        "club_wooden", "club_wooden_nails", "club_wooden_bolted", "club_wooden_large_nails",
        "club_wooden_large_bolted", "shillelagh",
    }, { "2H_club_kanabo_spiked", "2H_club_kanabo_studded" })
    add_group({
        id = "nested_machete",
        name = ccb.content.text("machetes"),
        description = ccb.content.text("Recipes for making useful tools able to cut through both brush and zombie limbs."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_CUTTING",
        activity_level = 2,
    }, { "machete", "makeshift_machete", "survivor_machete_qt" })
    add_group({
        id = "nested_makeshift_swords",
        name = ccb.content.text("improvised swords"),
        description = ccb.content.text("Recipes for creating metal swords of dubious quality out of dubious materials."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_CUTTING",
        activity_level = 2,
    }, { "sword_metal", "sword_metal_large", "sword_crude", "sword_crude_large" }, { "sword_sheets_welded", "sword_sheets_welded_large" })
    add_group({
        id = "nested_speedloader_chutes",
        name = ccb.content.text("speedloader chutes"),
        description = ccb.content.text("Recipes for creating tools useful to reload high capacity shotguns faster."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_MODS",
        activity_level = 2,
    }, {
        "arredondo_chute_remington_870", "arredondo_chute_remington_870_simple",
        "arredondo_chute_remington_870_breacher",
        "arredondo_chute_remington_870_breacher_simple", "arredondo_chute_benelli_sa",
        "arredondo_chute_benelli_sa_simple", "arredondo_chute_mossberg_500",
        "arredondo_chute_mossberg_500_simple", "arredondo_chute_mossberg_930",
        "arredondo_chute_mossberg_930_simple", "arredondo_chute_mossberg_590",
        "arredondo_chute_mossberg_590_simple",
    })
    add_group({
        id = "nested_offal_canned",
        name = ccb.content.text("Canned Offal(Jars and Tins)"),
        description = ccb.content.text("Recipes related to putting canned offal in jars and tins."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_MEAT",
        activity_level = 2,
    }, {
        "offal_canned_jarred", "offal_canned_jarred_3l", "offal_canned_canned",
        "offal_canned_canned_small", "offal_canned_canned_big",
    })
    add_group({
        id = "nested_offal_pickled",
        name = ccb.content.text("Pickled Offal(Jars)"),
        description = ccb.content.text("Recipes related to putting pickled offal in jars."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_MEAT",
        activity_level = 2,
    }, { "offal_pickled_jarred", "offal_pickled_jarred_3l" })
    add_group({
        id = "nested_dogfood",
        name = ccb.content.text("Dogfood(Jars and Tins)"),
        description = ccb.content.text("Recipes related to putting dog food in jars and tins."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_OTHER",
        activity_level = 2,
    }, {
        "dogfood_jarred", "dogfood_jarred_3l", "dogfood_canned", "dogfood_canned_big",
    })
    add_group({
        id = "nested_catfood",
        name = ccb.content.text("Catfood(Jars and Tins)"),
        description = ccb.content.text("Recipes related to putting cat food in jars and tins."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_OTHER",
        activity_level = 2,
    }, {
        "catfood_jarred", "catfood_jarred_3l", "catfood_canned", "catfood_canned_medium",
        "catfood_canned_big",
    })
    add_group({
        id = "nested_mushroom_soup",
        name = ccb.content.text("Mushroom Soup(Jars and Tins)"),
        description = ccb.content.text("Recipes related to putting mushroom soup in jars and tins."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_VEGGI",
        activity_level = 2,
    }, {
        "soup_mushroom_jarred", "soup_mushroom_jarred_3l", "soup_mushroom_canned",
        "soup_mushroom_canned_small", "soup_mushroom_canned_big",
    })
    add_group({
        id = "nested_canned_meat",
        name = ccb.content.text("Canned Meat(Jars and Tins)"),
        description = ccb.content.text("Recipes related to putting canned meat in jars and tins."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_MEAT",
        activity_level = 2,
    }, {
        "meat_canned_jarred", "meat_canned_jarred_3l", "meat_canned",
        "meat_canned_canned_medium", "meat_canned_canned_big",
    })
    add_group({
        id = "nested_pickled_meat",
        name = ccb.content.text("Pickled Meat(Jars and Tins)"),
        description = ccb.content.text("Recipes related to putting pickled meat in jars and tins."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_MEAT",
        activity_level = 2,
    }, { "meat_pickled_jarred", "meat_pickled_jarred_3l" })
    add_group({
        id = "nested_canned_fish",
        name = ccb.content.text("Canned Fish(Jars and Tins)"),
        description = ccb.content.text("Recipes related to putting canned fish in jars and tins."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_MEAT",
        activity_level = 2,
    }, {
        "fish_canned_jarred", "fish_canned_jarred_3l", "fish_canned",
        "fish_canned_canned_medium", "fish_canned_canned_big",
    })
    add_group({
        id = "nested_pickled_fish",
        name = ccb.content.text("Pickled Fish(Jars and Tins)"),
        description = ccb.content.text("Recipes related to putting pickled fish in jars and tins."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_MEAT",
        activity_level = 2,
    }, { "fish_pickled_jarred", "fish_pickled_jarred_3l" })
    add_group({
        id = "nested_canned_lobster",
        name = ccb.content.text("Canned Lobster(Jars and Tins)"),
        description = ccb.content.text("Recipes related to putting canned lobster in jars and tins."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_MEAT",
        activity_level = 2,
    }, {
        "lobster_canned_jarred", "lobster_canned_jarred_3l", "lobster_canned",
        "lobster_canned_canned_medium", "lobster_canned_canned_big",
    })
    add_group({
        id = "nested_canned_veggy",
        name = ccb.content.text("Canned Veggy(Jars and Tins)"),
        description = ccb.content.text("Recipes related to putting canned veggy in jars and tins."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_VEGGI",
        activity_level = 2,
    }, {
        "veggy_canned_jarred", "veggy_canned_jarred_3l", "veggy_canned",
        "veggy_canned_canned_medium", "veggy_canned_canned_big",
    })
    add_group({
        id = "nested_pickled_veggy",
        name = ccb.content.text("Pickled Veggy(Jars and Tins)"),
        description = ccb.content.text("Recipes related to putting pickled veggy in jars and tins."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_VEGGI",
        activity_level = 2,
    }, { "veggy_pickled_jarred", "veggy_pickled_jarred_3l" })
    add_group({
        id = "nested_canned_chicken",
        name = ccb.content.text("Canned Chicken(Jars and Tins)"),
        description = ccb.content.text("Recipes related to putting canned chicken in jars and tins."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_MEAT",
        activity_level = 2,
    }, {
        "can_chicken_jarred", "can_chicken_jarred_3l", "can_chicken",
        "can_chicken_canned_medium", "can_chicken_canned_big",
    })
    add_group({
        id = "nested_woods_soup",
        name = ccb.content.text("Woods Soup(Jars and Tins)"),
        description = ccb.content.text("Recipes related to putting woods soup in jars and tins."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_MEAT",
        activity_level = 2,
    }, {
        "soup_woods_jarred", "soup_woods_jarred_3l", "soup_woods_canned",
        "soup_woods_canned_big",
    })
    add_group({
        id = "nested_meat_soup",
        name = ccb.content.text("Meat Soup(Jars and Tins)"),
        description = ccb.content.text("Recipes related to putting meat soup in jars and tins."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_MEAT",
        activity_level = 2,
    }, {
        "soup_meat_jarred", "soup_meat_jarred_3l", "soup_meat_canned", "soup_meat_canned_big",
    })
    add_group({
        id = "nested_veggy_soup",
        name = ccb.content.text("Veggy Soup(Jars and Tins)"),
        description = ccb.content.text("Recipes related to putting veggy soup in jars and tins."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_VEGGI",
        activity_level = 2,
    }, {
        "soup_veggy_jarred", "soup_veggy_jarred_3l", "soup_veggy_canned",
        "soup_veggy_canned_big",
    })
    add_group({
        id = "nested_fish_soup",
        name = ccb.content.text("Fish Soup(Jars and Tins)"),
        description = ccb.content.text("Recipes related to putting fish soup in jars and tins."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_MEAT",
        activity_level = 2,
    }, {
        "soup_fish_jarred", "soup_fish_jarred_3l", "soup_fish_canned", "soup_fish_canned_big",
    })
    add_group({
        id = "nested_broth",
        name = ccb.content.text("Broth(Jars and Tins)"),
        description = ccb.content.text("Recipes related to putting broth in jars and tins."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_MEAT",
        activity_level = 2,
    }, {
        "broth_jarred", "broth_jarred_3l", "broth_canned", "broth_canned_small",
        "broth_canned_big",
    })
    add_group({
        id = "nested_broth_meat",
        name = ccb.content.text("Meat Broth(Jars and Tins)"),
        description = ccb.content.text("Recipes related to putting meat broth in jars and tins."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_MEAT",
        activity_level = 2,
    }, {
        "broth_meat_jarred", "broth_meat_jarred_3l", "broth_meat_canned",
        "broth_meat_canned_small", "broth_meat_canned_big",
    })
    add_group({
        id = "nested_broth_bone",
        name = ccb.content.text("Bone Broth(Jars and Tins)"),
        description = ccb.content.text("Recipes related to putting bone broth in jars and tins."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_MEAT",
        activity_level = 2,
    }, {
        "broth_bone_jarred", "broth_bone_jarred_3l", "broth_bone_canned",
        "broth_bone_canned_small", "broth_bone_canned_big",
    })
    add_group({
        id = "nested_canned_beans",
        name = ccb.content.text("Canned Beans(Jars and Tins)"),
        description = ccb.content.text("Recipes related to putting canned beans in jars and tins."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_VEGGI",
        activity_level = 2,
    }, {
        "can_beans_jarred", "can_beans_jarred_3l", "can_beans", "can_beans_canned_big",
    })
    add_group({
        id = "nested_con_milk",
        name = ccb.content.text("Condensed Milk(Jars and Tins)"),
        description = ccb.content.text("Recipes related to putting condensed milk in jars and tins."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_OTHER",
        activity_level = 2,
    }, {
        "con_milk_jarred", "con_milk_jarred_3l", "con_milk_canned", "con_milk_canned_small",
        "con_milk_canned_big",
    })
    add_group({
        id = "nested_canned_liver",
        name = ccb.content.text("Canned Liver(Jars and Tins)"),
        description = ccb.content.text("Recipes related to putting canned liver in jars and tins."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_MEAT",
        activity_level = 2,
    }, {
        "canned_liver_jarred", "canned_liver_jarred_3l", "canned_liver",
        "canned_liver_canned_medium", "canned_liver_canned_big",
    })
    add_group({
        id = "nested_canned_heart",
        name = ccb.content.text("Canned Heart(Jars)"),
        description = ccb.content.text("Recipes related to putting canned heart in jars and tins."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_MEAT",
        activity_level = 2,
    }, { "canned_heart_jarred", "canned_heart_jarred_3l" })
    add_group({
        id = "nested_v8_jarred",
        name = ccb.content.text("V8(Jars)"),
        description = ccb.content.text("Recipes related to putting V8 in jars and tins."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_DRINKS",
        activity_level = 2,
    }, { "V8_jarred" })
    add_group({
        id = "nested_sauce_red",
        name = ccb.content.text("Red Sauce(Jars and Tins)"),
        description = ccb.content.text("Recipes related to putting red sauce in jars and tins."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_VEGGI",
        activity_level = 2,
    }, {
        "sauce_red_jarred", "sauce_red_jarred_3l", "sauce_red_canned",
        "sauce_red_canned_small", "sauce_red_canned_big",
    })
    add_group({
        id = "nested_can_tomato",
        name = ccb.content.text("Canned Tomato(Jars)"),
        description = ccb.content.text("Recipes related to putting canned tomato in jars and tins."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_VEGGI",
        activity_level = 2,
    }, {
        "can_tomato_jarred", "can_tomato_jarred_3l", "can_tomato", "can_tomato_canned_medium",
        "can_tomato_canned_big",
    })
    add_group({
        id = "nested_kompot_jarred",
        name = ccb.content.text("Kompot(Jars)"),
        description = ccb.content.text("Recipes related to putting kompot in jars and tins."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_DRINKS",
        activity_level = 2,
    }, { "kompot_jarred", "kompot_jarred_3l" })
    add_group({
        id = "nested_cranberry_juice",
        name = ccb.content.text("Cranberry Juice(Jars and Canned)"),
        description = ccb.content.text("Recipes related to putting cranberry juice in jars and tins."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_DRINKS",
        activity_level = 2,
    }, {
        "cranberry_juice_jarred", "cranberry_juice_jarred_3l", "cranberry_juice_canned",
        "cranberry_juice_canned_small", "cranberry_juice_canned_big",
    })
    add_group({
        id = "nested_juice",
        name = ccb.content.text("Juice(Jars and Canned)"),
        description = ccb.content.text("Recipes related to putting juice in jars and tins."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_DRINKS",
        activity_level = 2,
    }, {
        "juice_jarred", "juice_jarred_3l", "juice_canned", "juice_canned_small",
        "juice_canned_big",
    })
    add_group({
        id = "nested_oj",
        name = ccb.content.text("Orange Juice(Jars and Canned)"),
        description = ccb.content.text("Recipes related to putting orange juice in jars and tins."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_DRINKS",
        activity_level = 2,
    }, {
        "oj_fresh_jarred", "oj_fresh_jarred_3l", "oj_fresh_canned", "oj_fresh_canned_small",
        "oj_fresh_canned_big",
    })
    add_group({
        id = "nested_apple_cider",
        name = ccb.content.text("Apple Cider(Jars and Canned)"),
        description = ccb.content.text("Recipes related to putting apple cider in jars and tins."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_DRINKS",
        activity_level = 2,
    }, {
        "apple_cider_jarred", "apple_cider_jarred_3l", "apple_cider_canned",
        "apple_cider_canned_small", "apple_cider_canned_big",
    })
    add_group({
        id = "nested_jam_fruit",
        name = ccb.content.text("Fruit Jam(Jars)"),
        description = ccb.content.text("Recipes related to putting fruit jam in jars and tins."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_VEGGI",
        activity_level = 2,
    }, { "jam_fruit_jarred", "jam_fruit_jarred_3L" })
    add_group({
        id = "nested_apple_canned",
        name = ccb.content.text("Canned Fruit(Jars and Canned)"),
        description = ccb.content.text("Recipes related to putting canned fruit in jars and tins."),
        category = "CC_FOOD",
        subcategory = "CSC_FOOD_DRINKS",
        activity_level = 2,
    }, {
        "apple_canned_jarred", "apple_canned_jarred_3l", "apple_canned",
        "apple_canned_canned_medium", "apple_canned_canned_big",
    })
    add_group({
        id = "nested_steel_cores",
        name = ccb.content.text("steel cores"),
        description = ccb.content.text("Recipes for creating steel cores for making ap ammo."),
        category = "CC_AMMO",
        subcategory = "CSC_AMMO_COMPONENTS",
        activity_level = 2,
    }, {
        "9x18_steel_core", "3006_steel_core", "123_steel_core", "545_steel_core",
        "50_steel_core",
    })
    add_group({
        id = "nested_microscopic_samples",
        name = ccb.content.text("microscope samples"),
        description = ccb.content.text("Recipes related to the production of microscope slides of various samples."),
        category = "CC_OTHER",
        subcategory = "CSC_OTHER_OTHER",
        activity_level = 1,
        skill = "chemistry",
    }, { "microscope_slide_water_murky", "microscope_slide_soil" })
end
