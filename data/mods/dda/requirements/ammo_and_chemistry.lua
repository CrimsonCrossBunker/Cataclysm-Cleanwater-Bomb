return {
    -- requirements/ammo.json
    { id = "ammo_762_25", calls = { { "component", "unprimed_762_25_casing", 1 }, { "component", "smpistol_primer", 1 } } },
    -- Components required for 9mm ammo
    { id = "ammo_9mm", calls = { { "component", "unprimed_9mm_casing", 1 }, { "component", "smpistol_primer", 1 } } },
    -- Components required for 38 ammo
    { id = "ammo_38spc", calls = { { "component", "unprimed_38_casing", 1 }, { "component", "smpistol_primer", 1 } } },
    -- Components required for 303 ammo
    { id = "ammo_303", calls = { { "component", "unprimed_303_casing", 1 }, { "component", "lgrifle_primer", 1 } } },
    -- Components required for 308 ammo
    { id = "ammo_308", calls = { { "component", "unprimed_308_casing", 1 }, { "component", "lgrifle_primer", 1 } } },
    -- Components required for 762x51 ammo
    { id = "ammo_762_51", calls = { { "component", "unprimed_762_51_casing", 1 }, { "component", "lgrifle_primer", 1 } } },
    -- Components required for 30-06 ammo
    { id = "ammo_3006", calls = { { "component", "unprimed_3006_casing", 1 }, { "component", "lgrifle_primer", 1 } } },
    -- Components required for 32 ammo
    { id = "ammo_32", calls = { { "component", "unprimed_32_casing", 1 }, { "component", "smpistol_primer", 1 } } },
    -- Components required for 380 ammo
    { id = "ammo_380", calls = { { "component", "unprimed_380_casing", 1 }, { "component", "smpistol_primer", 1 } } },
    -- Components required for 458 WM ammo
    { id = "ammo_458wm", calls = { { "component", "unprimed_458wm_casing", 1 }, { "component", "lgrifle_primer", 1 } } },
    -- Components required for 57 ammo
    { id = "ammo_57", calls = { { "component", "unprimed_57mm_casing", 1 }, { "component", "smrifle_primer", 1 } } },
    -- Components required for shotgun and signal flare ammo
    { id = "ammo_shot", calls = { { "component", "unprimed_shot_hull", 1 }, { "component", "shotgun_primer", 1 } } },
    -- Components required for .357 Magnum ammo
    { id = "ammo_357mag", calls = { { "component", "unprimed_357mag_casing", 1 }, { "component", "smpistol_primer", 1 } } },
    -- Components required for .357 SIG ammo
    { id = "ammo_357sig", calls = { { "component", "unprimed_357sig_casing", 1 }, { "component", "smpistol_primer", 1 } } },
    -- Components required for 10mm Auto ammo
    { id = "ammo_10mm", calls = { { "component", "unprimed_10mm_casing", 1 }, { "component", "smpistol_primer", 1 } } },
    -- Components required for .45 Colt ammo
    { id = "ammo_45colt", calls = { { "component", "unprimed_45colt_casing", 1 }, { "component", "lgpistol_primer", 1 } } },
    -- Components required for .38 Super ammo
    { id = "ammo_38super", calls = { { "component", "unprimed_38super_casing", 1 }, { "component", "smpistol_primer", 1 } } },
    -- Components required for .410 ammo
    { id = "ammo_410shot", calls = { { "component", "unprimed_410shot_hull", 1 }, { "component", "shotgun_primer", 1 } } },
    -- Components required for .270 Winchester ammo
    { id = "ammo_270win", calls = { { "component", "unprimed_270win_casing", 1 }, { "component", "lgrifle_primer", 1 } } },
    -- Components required for 30 carbine ammo
    {
        id = "ammo_30carbine",
        calls = { { "component", "unprimed_30carbine_casing", 1 }, { "component", "smrifle_primer", 1 } },
    },
    -- Components required for .300 AAC Blackout ammo
    { id = "ammo_300blk", calls = { { "component", "unprimed_300blk_casing", 1 }, { "component", "smrifle_primer", 1 } } },
    -- Components required for .460 S&W ammo
    { id = "ammo_460sw", calls = { { "component", "unprimed_460sw_casing", 1 }, { "component", "lgrifle_primer", 1 } } },
    -- References needed for boltfaces and magazines using .22 lr or derivatives
    {
        id = "22_casehead",
        calls = {
            { "tool_any", {
                { id = "22_casing", count = 1 },
                { id = "22_casing_new", count = 1 },
                { id = "22_fmj", count = 1 },
                { id = "22_lr", count = 1 },
                { id = "22_cb", count = 1 },
                { id = "22_ratshot", count = 1 },
                { id = "bp_22_fmj", count = 1 },
                { id = "bp_22_lr", count = 1 },
                { id = "reloaded_22_lr", count = 1 },
                { id = "reloaded_22_fmj", count = 1 },
            } },
        },
    },
    -- References needed for boltfaces and magazines using .223 or derivatives
    {
        id = "223_casehead",
        calls = {
            { "tool_any", {
                { id = "300blk_casing", count = 1 },
                { id = "unprimed_300blk_casing", count = 1 },
                { id = "223_casing", count = 1 },
                { id = "unprimed_223_casing", count = 1 },
                { id = "223", count = 1 },
                { id = "556", count = 1 },
                { id = "556_incendiary", count = 1 },
                { id = "bp_223", count = 1 },
                { id = "bp_556", count = 1 },
                { id = "bp_556_incendiary", count = 1 },
                { id = "reloaded_223", count = 1 },
                { id = "reloaded_556", count = 1 },
                { id = "reloaded_556_incendiary", count = 1 },
                { id = "300blk", count = 1 },
                { id = "300blk_ss", count = 1 },
                { id = "bp_300blk", count = 1 },
                { id = "reloaded_300blk", count = 1 },
            } },
        },
    },
    -- References needed for boltfaces and magazines using .308 or derivatives
    {
        id = "308_casehead",
        calls = {
            { "tool_any", {
                { id = "308_casing", count = 1 },
                { id = "unprimed_308_casing", count = 1 },
                { id = "762_51_casing", count = 1 },
                { id = "unprimed_762_51_casing", count = 1 },
                { id = "308", count = 1 },
                { id = "762_51", count = 1 },
                { id = "762_51_incendiary", count = 1 },
                { id = "bp_308", count = 1 },
                { id = "bp_762_51", count = 1 },
                { id = "bp_762_51_incendiary", count = 1 },
                { id = "reloaded_308", count = 1 },
                { id = "reloaded_762_51", count = 1 },
                { id = "reloaded_762_51_incendiary", count = 1 },
            } },
        },
    },
    -- References needed for boltfaces and magazines using 9mm or derivatives
    {
        id = "9mm_casehead",
        calls = {
            { "tool_any", {
                { id = "9mm_casing", count = 1 },
                { id = "unprimed_9mm_casing", count = 1 },
                { id = "9mm", count = 1 },
                { id = "9mmfmj", count = 1 },
                { id = "9mmP", count = 1 },
                { id = "9mmP2", count = 1 },
                { id = "bp_9mm", count = 1 },
                { id = "bp_9mmfmj", count = 1 },
                { id = "reloaded_9mm", count = 1 },
                { id = "reloaded_9mmfmj", count = 1 },
                { id = "reloaded_9mmP", count = 1 },
                { id = "reloaded_9mmP2", count = 1 },
            } },
        },
    },
    -- References needed for boltfaces and magazines using .40sw or derivatives
    {
        id = "40_casehead",
        calls = {
            { "tool_any", {
                { id = "357sig_casing", count = 1 },
                { id = "unprimed_357sig_casing", count = 1 },
                { id = "40_casing", count = 1 },
                { id = "unprimed_40_casing", count = 1 },
                { id = "40fmj", count = 1 },
                { id = "40sw", count = 1 },
                { id = "bp_40fmj", count = 1 },
                { id = "bp_40sw", count = 1 },
                { id = "reloaded_40fmj", count = 1 },
                { id = "reloaded_40sw", count = 1 },
                { id = "357sig_fmj", count = 1 },
                { id = "357sig_jhp", count = 1 },
                { id = "reloaded_357sig_fmj", count = 1 },
                { id = "reloaded_357sig_jhp", count = 1 },
            } },
        },
    },
    -- References needed for boltfaces and magazines using .45acp or derivatives
    {
        id = "45_casehead",
        calls = {
            { "tool_any", {
                { id = "45_casing", count = 1 },
                { id = "unprimed_45_casing", count = 1 },
                { id = "45_acp", count = 1 },
                { id = "45_jhp", count = 1 },
                { id = "45_super", count = 1 },
                { id = "bp_45_acp", count = 1 },
                { id = "bp_45_jhp", count = 1 },
                { id = "reloaded_45_acp", count = 1 },
                { id = "reloaded_45_jhp", count = 1 },
                { id = "reloaded_45_super", count = 1 },
            } },
        },
    },
    -- References needed for boltfaces and magazines using .30-06 or derivatives
    {
        id = "3006_casehead",
        calls = {
            { "tool_any", {
                { id = "3006_casing", count = 1 },
                { id = "unprimed_3006_casing", count = 1 },
                { id = "3006", count = 1 },
                { id = "3006fmj", count = 1 },
                { id = "3006_incendiary", count = 1 },
                { id = "bp_3006", count = 1 },
                { id = "bp_3006fmj", count = 1 },
                { id = "bp_3006_incendiary", count = 1 },
                { id = "reloaded_3006", count = 1 },
                { id = "reloaded_3006fmj", count = 1 },
                { id = "reloaded_3006_incendiary", count = 1 },
                { id = "270win_casing", count = 1 },
                { id = "270win_jsp", count = 1 },
                { id = "reloaded_270win_jsp", count = 1 },
            } },
        },
    },
    -- References needed for boltfaces and magazines using 7.62x39 or derivatives
    {
        id = "762_casehead",
        calls = {
            { "tool_any", {
                { id = "762_casing", count = 1 },
                { id = "unprimed_762_casing", count = 1 },
                { id = "762_jhp", count = 1 },
                { id = "762_m87", count = 1 },
                { id = "reloaded_762_jhp", count = 1 },
                { id = "reloaded_762_m87", count = 1 },
            } },
        },
    },
    -- References needed for boltfaces and magazines using 7.62x54R or derivatives
    {
        id = "762R_casehead",
        calls = {
            { "tool_any", {
                { id = "762R_casing", count = 1 },
                { id = "unprimed_762R_casing", count = 1 },
                { id = "762_54R", count = 1 },
                { id = "reloaded_762_54R", count = 1 },
            } },
        },
    },
    -- References needed for forge and crucible to recast your stabilized explosives
    {
        id = "explosives_casting_standard",
        calls = {
            { "tool_any", {
                { id = "crucible", count = 1 },
                { id = "crucible_clay", count = 1 },
            } },
            { "tool_charges", "forge", 25 },
        },
    },
    -- References needed for boltfaces and magazines using .50 Beowulf or derivatives
    {
        id = "50beowulf_casehead",
        calls = {
            { "tool_any", {
                { id = "50beowulf_casing", count = 1 },
                { id = "unprimed_50beowulf_casing", count = 1 },
                { id = "50beowulf_xtp", count = 1 },
                { id = "50beowulf_penetrator", count = 1 },
                { id = "bp_50beowulf_xtp", count = 1 },
                { id = "bp_50beowulf_penetrator", count = 1 },
                { id = "reloaded_50beowulf_xtp", count = 1 },
                { id = "reloaded_50beowulf_penetrator", count = 1 },
            } },
        },
    },
    -- A list of all pistol-caliber casings for use in crafts and adjacent projects.
    {
        id = "pistol_casings",
        calls = {
            { "component_any", {
                { id = "22_casing", count = 1 },
                { id = "32_casing", count = 1 },
                { id = "unprimed_32_casing", count = 1 },
                { id = "38_casing", count = 1 },
                { id = "unprimed_38_casing", count = 1 },
                { id = "38super_casing", count = 1 },
                { id = "unprimed_38super_casing", count = 1 },
                { id = "40_casing", count = 1 },
                { id = "unprimed_40_casing", count = 1 },
                { id = "10mm_casing", count = 1 },
                { id = "unprimed_10mm_casing", count = 1 },
                { id = "44_casing", count = 1 },
                { id = "unprimed_44_casing", count = 1 },
                { id = "454_casing", count = 1 },
                { id = "unprimed_454_casing", count = 1 },
                { id = "460sw_casing", count = 1 },
                { id = "unprimed_460sw_casing", count = 1 },
                { id = "45_casing", count = 1 },
                { id = "unprimed_45_casing", count = 1 },
                { id = "45colt_casing", count = 1 },
                { id = "unprimed_45colt_casing", count = 1 },
                { id = "57mm_casing", count = 1 },
                { id = "unprimed_57mm_casing", count = 1 },
                { id = "500_casing", count = 1 },
                { id = "unprimed_500_casing", count = 1 },
                { id = "762_25_casing", count = 1 },
                { id = "unprimed_762_25_casing", count = 1 },
                { id = "9mm_casing", count = 1 },
                { id = "unprimed_9mm_casing", count = 1 },
                { id = "357sig_casing", count = 1 },
                { id = "unprimed_357sig_casing", count = 1 },
                { id = "357mag_casing", count = 1 },
                { id = "unprimed_357mag_casing", count = 1 },
                { id = "9x18mm_casing", count = 1 },
                { id = "unprimed_9x18mm_casing", count = 1 },
                { id = "380_casing", count = 1 },
                { id = "unprimed_380_casing", count = 1 },
                { id = "50ae_casing", count = 1 },
                { id = "unprimed_50ae_casing", count = 1 },
            } },
        },
    },
    -- A list of rifle-caliber casings for use in crafts and adjacent projects. Excludes giant cartridges like .50 Browning and shotgun shells.
    {
        id = "rifle_casings",
        calls = {
            { "component_any", {
                { id = "123ln_casing", count = 1 },
                { id = "unprimed_123ln_casing", count = 1 },
                { id = "223_casing", count = 1 },
                { id = "unprimed_223_casing", count = 1 },
                { id = "270win_casing", count = 1 },
                { id = "unprimed_270win_casing", count = 1 },
                { id = "3006_casing", count = 1 },
                { id = "unprimed_3006_casing", count = 1 },
                { id = "303_casing", count = 1 },
                { id = "unprimed_303_casing", count = 1 },
                { id = "308_casing", count = 1 },
                { id = "unprimed_308_casing", count = 1 },
                { id = "300blk_casing", count = 1 },
                { id = "unprimed_300blk_casing", count = 1 },
                { id = "30carbine_casing", count = 1 },
                { id = "unprimed_30carbine_casing", count = 1 },
                { id = "300_casing", count = 1 },
                { id = "unprimed_300_casing", count = 1 },
                { id = "4570_casing", count = 1 },
                { id = "unprimed_4570_casing", count = 1 },
                { id = "450_casing", count = 1 },
                { id = "unprimed_450_casing", count = 1 },
                { id = "545_casing", count = 1 },
                { id = "unprimed_545_casing", count = 1 },
                { id = "50beowulf_casing", count = 1 },
                { id = "unprimed_50beowulf_casing", count = 1 },
                { id = "762R_casing", count = 1 },
                { id = "unprimed_762R_casing", count = 1 },
                { id = "762_51_casing", count = 1 },
                { id = "unprimed_762_51_casing", count = 1 },
                { id = "762_casing", count = 1 },
                { id = "unprimed_762_casing", count = 1 },
                { id = "77arisaka_casing", count = 1 },
                { id = "unprimed_77arisaka_casing", count = 1 },
            } },
        },
    },
    -- Assorted larger-than-average bullet casings and grenade shells for use in crafts and related projects. Also includes shotgun shells, because those lads are chunky.
    {
        id = "heavy_weapon_casings",
        calls = {
            { "component_any", {
                { id = "40x46mm_m212_casing", count = 1 },
                { id = "40x46mm_m118_casing", count = 1 },
                { id = "40x46mm_m199_casing", count = 1 },
                { id = "40x46mm_m195_casing", count = 1 },
                { id = "40x46mm_hornets_nest_22lr_casing", count = 1 },
                { id = "40x46mm_hornets_nest_410_casing", count = 1 },
                { id = "40x53mm_m169_casing", count = 1 },
                { id = "50_casing", count = 1 },
                { id = "unprimed_50_casing", count = 1 },
                { id = "338lapua_casing", count = 1 },
                { id = "unprimed_338lapua_casing", count = 1 },
                { id = "458wm_casing", count = 1 },
                { id = "unprimed_458wm_casing", count = 1 },
                { id = "shot_hull", count = 1 },
                { id = "410shot_hull", count = 1 },
                { id = "273x110casing", count = 1 },
                { id = "273x44casing", count = 1 },
            } },
        },
    },
    -- requirements/butchery.json
    -- omit butcher quality because it is checked separately
    {
        id = "full_butchery_large",
        calls = {
            { "quality", "SURFACE", 3, 1 },
            { "quality", "ROPE", 2, 1 },
            { "quality", "SUSPENDING", 2, 1 },
            { "quality", "CUT", 2, 1 },
            { "quality", "SAW_W", 1, 1 },
        },
    },
    { id = "butchery_large", calls = { { "quality", "SURFACE", 3, 1 }, { "quality", "CUT", 2, 1 } } },
    { id = "dissect_large", calls = { { "quality", "SURFACE", 3, 1 }, { "quality", "CUT_FINE", 1, 1 } } },
    { id = "butchery_small", calls = { { "quality", "SURFACE", 2, 1 }, { "quality", "CUT", 2, 1 } } },
    { id = "dissect_small", calls = { { "quality", "SURFACE", 2, 1 }, { "quality", "CUT_FINE", 1, 1 } } },
    { id = "field_dress", calls = { { "quality", "SURFACE", 2, 1 }, { "quality", "CUT", 2, 1 } } },
    -- omit butcher quality because it is checked separately
    {
        id = "full_butchery_large_no_surface",
        calls = {
            { "quality", "ROPE", 2, 1 },
            { "quality", "SUSPENDING", 2, 1 },
            { "quality", "CUT", 2, 1 },
            { "quality", "SAW_W", 1, 1 },
        },
    },
    { id = "butchery_large_no_surface", calls = { { "quality", "CUT", 2, 1 } } },
    { id = "dissect_large_no_surface", calls = { { "quality", "CUT_FINE", 1, 1 } } },
    { id = "butchery_small_no_surface", calls = { { "quality", "CUT", 2, 1 } } },
    { id = "dissect_small_no_surface", calls = { { "quality", "CUT_FINE", 1, 1 } } },
    { id = "field_dress_no_surface", calls = { { "quality", "CUT", 2, 1 } } },
    {
        id = "bleed_large",
        calls = { { "quality", "ROPE", 2, 1 }, { "quality", "SUSPENDING", 2, 1 }, { "quality", "CUT", 2, 1 } },
    },
    { id = "bleed_small", calls = { { "quality", "CUT", 2, 1 } } },
    -- requirements/chemistry.json
    -- This should contain all strong acids, based on pKa value.
    {
        id = "any_strong_acid",
        calls = {
            { "component_any", {
                { id = "chem_sulphuric_acid", count = 1 },
                { id = "chem_muriatic_acid", count = 1 },
                { id = "chem_nitric_acid", count = 1 },
            } },
        },
    },
    -- This should contain all weak acids, based on pKa value.
    {
        id = "any_weak_acid",
        calls = {
            { "component_any", {
                { id = "chem_acetic_acid", count = 1 },
                { id = "formic_acid", count = 1 },
            } },
        },
    },
    -- This should contain all weak acids, based on pKa value.
    {
        id = "any_weak_acid",
        calls = {
            { "component_any", {
                { id = "chem_acetic_acid", count = 1 },
                { id = "formic_acid", count = 1 },
                { id = "chem_citric_acid", count = 1 },
            } },
        },
    },
    -- Borax flux for use in Cu/Fe/Ag/Au brazing, welding, and forging, such as fluxing copper, iron, gold, or silver. One unit of flux covers 10cm^2 area of joining. For brazing, ~15g per 100g of product should be used.
    { id = "flux", calls = { { "component", "chem_borax", 1 } } },
    -- Iron/Steel forging flux. One spoonful of flux covers 50cm^2 area of joining.
    {
        id = "flux_fe_forge",
        calls = {
            { "component_any", {
                { id = "flux", count = 1, requirement = true },
                { id = "flux_ash", count = 1 },
            } },
        },
    },
    -- Iron/Steel smelting flux.
    {
        id = "flux_fe_smelt",
        calls = {
            { "component_any", {
                { id = "flux", count = 1, requirement = true },
                { id = "chem_caco3", count = 50 },
            } },
        },
    },
    -- Hi-temp lubricant for metal chains and parts, such as flatjaw tongs. makes a very thin coating. 1mL is enough to cover 1ft^2 or .1m^2 of material.
    { id = "metal_lube", calls = { { "component", "graphite", 1 } } },
    -- Drifts are used for punching for some reason in CDDA. This requirement reflects that a drift is required, and so is high temp metal lubricant.
    { id = "metal_punch", calls = { { "component", "metal_lube", 1, true }, { "tool", "drift", 1 } } },
    -- This punch recipe is for the nail punch and regular steel drift, for use on bronze items. A bronze punch/drift should be added here if ti becomes an item.
    {
        id = "bronze_punch",
        calls = {
            { "component", "metal_lube", 1, true },
            { "tool_any", {
                { id = "drift", count = 1 },
                { id = "punch_nail", count = 1 },
            } },
        },
    },
    -- requirements/cooking_components.json
    -- 撤销 PR #86581 — 恢复僵尸尸体的实用性
    -- Bread type food usable as batter for frying.
    {
        id = "batter",
        calls = {
            { "component_any", {
                { id = "flour", count = 2 },
                { id = "flour_wheat_free", count = 2 },
                { id = "bread_flour", count = 2 },
                { id = "cornmeal", count = 1 },
                { id = "flatbread", count = 1 },
                { id = "tortilla_any", count = 1, requirement = true },
                { id = "bread", count = 1 },
                { id = "wastebread", count = 1 },
                { id = "cornbread", count = 1 },
                { id = "biscuit", count = 1 },
                { id = "hardtack", count = 1 },
                { id = "crackers", count = 1 },
                { id = "hallula", count = 1 },
            } },
        },
    },
    -- Bread appropriate for toast.
    {
        id = "bread_toastable",
        calls = {
            { "component_any", {
                { id = "bread", count = 1 },
                { id = "wastebread", count = 1 },
                { id = "sourdough_bread", count = 1 },
                { id = "brioche", count = 1 },
                { id = "brown_bread", count = 1 },
                { id = "hallula", count = 1 },
                { id = "snack_bread", count = 1 },
            } },
        },
    },
    -- Bread appropriate for sandwiches.
    {
        id = "bread_sandwich",
        calls = {
            { "component_any", {
                { id = "bread_toastable", count = 1, requirement = true },
                { id = "flatbread", count = 1 },
                { id = "tortilla_any", count = 1, requirement = true },
                { id = "biscuit", count = 1 },
                { id = "crackers", count = 1 },
                { id = "toast", count = 1 },
            } },
        },
    },
    -- Any type of bread
    { id = "any_bread", calls = { { "component", "bread_sandwich", 1, true } } },
    -- Peanut butter of all types and other peanut butter substitutes
    {
        id = "any_peanutbutter",
        calls = {
            { "component_any", {
                { id = "peanutbutter", count = 1 },
                { id = "spread_peanutbutter", count = 1 },
            } },
        },
    },
    -- Any type of prepared culinary nut besides coconuts
    {
        id = "any_nut",
        calls = {
            { "component_any", {
                { id = "peanut_shelled", count = 1 },
                { id = "pine_nuts", count = 2 },
                { id = "atlas_pinyon_roasted", count = 2 },
                { id = "pecan_shelled", count = 1 },
                { id = "pecan_roasted", count = 1 },
                { id = "cashews", count = 1 },
                { id = "pistachio_shelled", count = 1 },
                { id = "pistachio_roasted", count = 1 },
                { id = "almond_shelled", count = 1 },
                { id = "almond_roasted", count = 1 },
                { id = "beech_nuts", count = 1 },
                { id = "hickory_nut_shelled", count = 1 },
                { id = "hickory_nut_roasted", count = 1 },
                { id = "chestnut_shelled", count = 1 },
                { id = "chestnut_roasted", count = 1 },
                { id = "hazelnut_shelled", count = 1 },
                { id = "hazelnut_roasted", count = 1 },
                { id = "walnut_shelled", count = 1 },
                { id = "walnut_roasted", count = 1 },
                { id = "butternut_shelled", count = 1 },
                { id = "butternut_roasted", count = 1 },
                { id = "acorns_cooked", count = 1 },
                { id = "acorn_roasted", count = 1 },
                { id = "acorns_blanched", count = 1 },
                { id = "soy_nuts", count = 1 },
            } },
        },
    },
    -- All of the different bird eggs
    {
        id = "eggs_bird",
        calls = {
            { "component_any", {
                { id = "egg_bird_unfert", count = 1 },
                { id = "egg_chicken", count = 1 },
                { id = "egg_grouse", count = 1 },
                { id = "egg_crow", count = 3 },
                { id = "egg_raven", count = 3 },
                { id = "egg_bluejay", count = 6 },
                { id = "egg_cardinal", count = 12 },
                { id = "egg_robin", count = 7 },
                { id = "egg_pigeon", count = 3 },
                { id = "egg_sparrow", count = 17 },
                { id = "egg_waxwing", count = 17 },
                { id = "egg_chickadee", count = 34 },
                { id = "egg_duck", count = 1 },
                { id = "egg_duck_domestic", count = 1 },
                { id = "egg_goose_canadian", count = 1 },
                { id = "egg_turkey", count = 1 },
                { id = "egg_turkey_domestic", count = 1 },
                { id = "egg_pheasant", count = 1 },
                { id = "egg_goose", count = 1 },
                { id = "egg_hummingbird", count = 100 },
                { id = "egg_woodpecker", count = 17 },
                { id = "egg_coot", count = 1 },
                { id = "egg_cormorant", count = 1 },
                { id = "egg_moorhen", count = 1 },
                { id = "egg_grebe", count = 1 },
                { id = "egg_guinea_fowl", count = 1 },
            } },
        },
    },
    -- All of the different reptile eggs
    {
        id = "eggs_reptile",
        calls = {
            { "component_any", {
                { id = "egg_turtle_painted", count = 4 },
                { id = "egg_turtle_snapping_common", count = 4 },
                { id = "egg_wormsnake", count = 17 },
                { id = "egg_skink_fivelined", count = 17 },
            } },
        },
    },
    -- All of the different frog eggs
    {
        id = "eggs_frog",
        calls = {
            { "component_any", {
                { id = "egg_leo_frog", count = 1 },
                { id = "egg_bullfrog_frog", count = 1 },
                { id = "egg_fowler_toad", count = 1 },
                { id = "egg_freedom_toad", count = 1 },
                { id = "egg_peeper_frog", count = 1 },
                { id = "egg_gray_frog", count = 1 },
                { id = "egg_mink_frog", count = 1 },
                { id = "egg_pickerel_frog", count = 1 },
                { id = "egg_green_frog", count = 1 },
                { id = "egg_wood_frog", count = 1 },
                { id = "egg_spade_frog", count = 1 },
            } },
        },
    },
    -- All of the different invertebrate eggs
    {
        id = "eggs_invert",
        calls = {
            { "component_any", {
                { id = "eggs_insect", count = 1, requirement = true },
                { id = "eggs_spider", count = 4, requirement = true },
                { id = "egg_worm", count = 1 },
                { id = "egg_snail", count = 4 },
                { id = "egg_slug", count = 4 },
            } },
        },
    },
    -- All of the different insect eggs
    {
        id = "eggs_insect",
        calls = {
            { "component_any", {
                { id = "ant_egg", count = 1 },
                { id = "ant_egg_acid", count = 1 },
                { id = "egg_roach", count = 4 },
                { id = "egg_roach_plague", count = 4 },
                { id = "egg_locust", count = 4 },
                { id = "egg_dragonfly", count = 4 },
                { id = "egg_firefly", count = 4 },
                { id = "egg_centipede", count = 2 },
                { id = "egg_wasp", count = 4 },
                { id = "egg_antlion", count = 2 },
                { id = "egg_strider", count = 4 },
                { id = "egg_grasshopper", count = 4 },
                { id = "egg_lady_bug", count = 4 },
                { id = "egg_mole_cricket", count = 4 },
                { id = "egg_mantis", count = 1 },
                { id = "egg_stag_beetle", count = 1 },
                { id = "egg_water_beetle", count = 4 },
                { id = "egg_water_bug", count = 4 },
                { id = "egg_butterfly", count = 4 },
                { id = "egg_moth", count = 4 },
                { id = "egg_cicada", count = 4 },
                { id = "egg_fly", count = 4 },
                { id = "egg_mosquito", count = 4 },
                { id = "egg_moth_fly", count = 4 },
                { id = "egg_silverfish", count = 4 },
                { id = "egg_centipede_house", count = 4 },
            } },
        },
    },
    -- All of the different spider eggs
    {
        id = "eggs_spider",
        calls = {
            { "component_any", {
                { id = "egg_spider_cellar", count = 1 },
                { id = "egg_spider_jumping", count = 1 },
                { id = "egg_spider_trapdoor", count = 1 },
                { id = "egg_spider_web", count = 1 },
                { id = "egg_spider_widow", count = 1 },
                { id = "egg_spider_wolf", count = 1 },
            } },
        },
    },
    -- All of the different fish eggs
    {
        id = "eggs_roe",
        calls = {
            { "component_any", {
                { id = "egg_fish", count = 1 },
                { id = "egg_brown_trout", count = 1 },
                { id = "egg_brook_trout", count = 1 },
                { id = "egg_lake_trout", count = 1 },
                { id = "egg_rainbow_trout", count = 1 },
                { id = "egg_salmon", count = 1 },
                { id = "egg_kokanee_salmon", count = 1 },
                { id = "egg_whitefish", count = 1 },
                { id = "egg_whitefish_round", count = 1 },
                { id = "egg_lbass", count = 1 },
                { id = "egg_sbass", count = 1 },
                { id = "egg_pbass", count = 1 },
                { id = "egg_perch", count = 1 },
                { id = "egg_walleye", count = 1 },
                { id = "egg_warmouth", count = 1 },
                { id = "egg_sunfish", count = 1 },
                { id = "egg_pumpkinseed", count = 1 },
                { id = "egg_bluegill", count = 1 },
                { id = "egg_redbreast", count = 1 },
                { id = "egg_green_sunfish", count = 1 },
                { id = "egg_rock_bass", count = 1 },
                { id = "egg_calico_bass", count = 1 },
                { id = "egg_bullhead", count = 1 },
                { id = "egg_bullhead_yellow", count = 1 },
                { id = "egg_channel_catfish", count = 1 },
                { id = "egg_white_catfish", count = 1 },
                { id = "egg_pike", count = 1 },
                { id = "egg_pickerel", count = 1 },
                { id = "egg_pickerel_american", count = 1 },
                { id = "egg_muskellunge", count = 1 },
                { id = "egg_white_sucker", count = 1 },
                { id = "egg_carp", count = 1 },
                { id = "egg_grass_carp", count = 1 },
                { id = "egg_goldfish", count = 1 },
                { id = "egg_bowfin", count = 1 },
                { id = "egg_burbot", count = 1 },
                { id = "egg_sturgeon_lake", count = 1 },
                { id = "egg_sturgeon_shortnose", count = 1 },
                { id = "egg_fallfish", count = 1 },
                { id = "egg_cod", count = 1 },
                { id = "egg_haddock", count = 1 },
                { id = "egg_bluefin_tuna", count = 1 },
                { id = "egg_halibut", count = 1 },
                { id = "egg_pollock", count = 1 },
                { id = "egg_flounder", count = 1 },
                { id = "egg_mackerel", count = 1 },
                { id = "egg_bluefish", count = 1 },
                { id = "egg_blackfish", count = 1 },
                { id = "egg_porgy", count = 1 },
            } },
        },
    },
    -- When we only need the nutrition of eggs and don't care about their shape. About 0.05L
    {
        id = "eggs_any_shape",
        calls = {
            { "component_any", {
                { id = "eggs_bird", count = 1, requirement = true },
                { id = "rehydrated_eggs", count = 1 },
                { id = "eggs_reptile", count = 1, requirement = true },
            } },
        },
    },
    -- Pasteurized milk, including reconstituted
    {
        id = "milk_standard",
        calls = {
            { "component_any", {
                { id = "milk", count = 1 },
                { id = "milk_reconstituted", count = 1 },
                { id = "milk_UHT", count = 1 },
            } },
        },
    },
    -- Any cheese you could use as is
    {
        id = "cheese_standard",
        calls = {
            { "component_any", {
                { id = "cheese", count = 1 },
                { id = "cheese_hard", count = 1 },
                { id = "can_cheese", count = 1 },
                { id = "cheese_rehydrated", count = 1 },
                { id = "cottage_cheese", count = 1 },
                { id = "mozzarella_cheese", count = 1 },
                { id = "mozzarella_cheese_smoked", count = 1 },
                { id = "mascarpone", count = 1 },
                { id = "pecorino_cheese", count = 1 },
            } },
        },
    },
    -- Any kind of lactose-free plant-based milk. Not for use in fermentation recipes.
    {
        id = "lf_milk_standard",
        calls = {
            { "component_any", {
                { id = "soy_milk", count = 1 },
                { id = "almond_milk", count = 1 },
                { id = "oat_milk", count = 1 },
                { id = "hazelnut_milk", count = 1 },
                { id = "walnut_milk", count = 1 },
            } },
        },
    },
    -- Frosting for cakes and treats
    {
        id = "any_frosting",
        calls = {
            { "component_any", {
                { id = "buttercream", count = 2 },
                { id = "milk_cream_whipped", count = 2 },
            } },
        },
    },
    -- Butter of all types and other future butter substitutes
    {
        id = "any_butter",
        calls = {
            { "component_any", {
                { id = "raw_butter", count = 1 },
                { id = "butter", count = 1 },
                { id = "ghee", count = 1 },
            } },
        },
    },
    -- Equivalent to milk_standard, with addition of raw milk for recipes using a heat source to kill microbes
    {
        id = "milk_standard_raw",
        calls = {
            { "component_any", {
                { id = "milk_standard", count = 1, requirement = true },
                { id = "milk_raw", count = 1 },
            } },
        },
    },
    -- Equivalent to milk_standard_raw, but without milk_reconstituted
    {
        id = "milk_standard_raw_fresh",
        calls = {
            { "component_any", {
                { id = "milk", count = 1 },
                { id = "milk_UHT", count = 1 },
                { id = "milk_raw", count = 1 },
            } },
        },
    },
    --   Only powdered sugar
    {
        id = "sugar_powdered",
        calls = {
            { "component_any", {
                { id = "sugar", count = 1 },
                { id = "artificial_sweetener", count = 1 },
            } },
        },
    },
    -- One unit provides ~200kcal; chosen to match one unit of molasses
    {
        id = "sugar_standard",
        calls = {
            { "component_any", {
                { id = "sugar", count = 10 },
                { id = "syrup", count = 4 },
                { id = "syrup_corn", count = 3 },
                { id = "syrup_simple", count = 6 },
                { id = "beet_syrup", count = 6 },
                { id = "molasses", count = 1 },
                { id = "honey_bottled", count = 3 },
                { id = "honey_glassed", count = 1 },
                { id = "sweet_water", count = 1 },
                { id = "honeydew", count = 3 },
                { id = "artificial_sweetener", count = 10 },
            } },
        },
    },
    -- About a little more than half of standard
    {
        id = "sugar_standard_half",
        calls = {
            { "component_any", {
                { id = "sugar", count = 6 },
                { id = "syrup", count = 2 },
                { id = "syrup_corn", count = 2 },
                { id = "syrup_simple", count = 3 },
                { id = "beet_syrup", count = 3 },
                { id = "honey_bottled", count = 2 },
                { id = "honeydew", count = 2 },
                { id = "artificial_sweetener", count = 6 },
            } },
        },
    },
    -- Any kind of whiskey.
    {
        id = "whiskey_any",
        calls = {
            { "component_any", {
                { id = "whiskey", count = 1 },
                { id = "single_malt_whiskey", count = 1 },
                { id = "single_pot_whiskey", count = 1 },
                { id = "cheap_whiskey", count = 1 },
                { id = "canadian_whiskey", count = 1 },
            } },
        },
    },
    -- Technical artifact to support mixed alcohol recipe. See comment on `hard_liquor` below for semantics.
    {
        id = "hard_liquor_unmixed",
        calls = {
            { "component_any", {
                { id = "brandy", count = 1 },
                { id = "gin", count = 1 },
                { id = "moonshine", count = 1 },
                { id = "rum", count = 1 },
                { id = "tequila", count = 1 },
                { id = "vodka", count = 1 },
                { id = "triple_sec", count = 1 },
                { id = "whiskey_any", count = 1, requirement = true },
            } },
        },
    },
    -- Hard liquor - necessarily comestible and high proof, not necessarily high quality. 7 portions per 250ml
    {
        id = "hard_liquor",
        calls = {
            { "component_any", {
                { id = "hard_liquor_unmixed", count = 1, requirement = true },
                { id = "mixed_alcohol_strong", count = 1 },
            } },
        },
    },
    -- Cheap and improvised wines.
    {
        id = "cheap_wine",
        calls = {
            { "component_any", {
                { id = "bum_wine", count = 1 },
                { id = "burdock_wine", count = 1 },
                { id = "dandelion_wine", count = 1 },
                { id = "fruit_wine", count = 1 },
                { id = "pine_wine", count = 1 },
                { id = "wine_barley", count = 1 },
            } },
        },
    },
}
