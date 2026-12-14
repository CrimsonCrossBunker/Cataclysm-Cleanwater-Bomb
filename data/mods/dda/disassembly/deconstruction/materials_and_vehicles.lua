local NO_EXERCISE = 1
local LIGHT_EXERCISE = 2
local MODERATE_EXERCISE = 4
local BRISK_EXERCISE = 6
local ACTIVE_EXERCISE = 8

return {
    {
        "hammer", 3000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 1, 1 },
            { "component", "splinter", 1 },
            { "component", "ch_steel_chunk", 2 },
        },
    },
    { "tongs", 3000, MODERATE_EXERCISE, calls = { { "quality", "HAMMER", 1, 1 }, { "component", "scrap", 4 } } },
    {
        "umbrella", 6000, MODERATE_EXERCISE,
        calls = {
            { "quality", "CUT", 2, 1 },
            { "quality", "SAW_M", 1, 1 },
            { "component", "plastic_chunk", 1 },
            { "component", "scrap_aluminum", 1 },
        },
    },
    { "mask_dust", 1200, LIGHT_EXERCISE, calls = { { "component", "string_6", 1 }, { "component", "cotton_patchwork", 1 } } },
    {
        "horn_bicycle", 1200, LIGHT_EXERCISE,
        calls = {
            { "quality", "HAMMER", 1, 1 },
            { "quality", "CUT", 1, 1 },
            { "component_any", {
            { id = "scrap_aluminum", count = 1 },
            { id = "plastic_chunk", count = 2 }
        } },
        },
    },
    { "deck_of_cards", 200, NO_EXERCISE, options = { flags = { "BLIND_EASY" } }, calls = { { "component", "cardboard", 5 } } },
    { "deck_of_tarot_cards", 200, NO_EXERCISE, options = { flags = { "BLIND_EASY" } }, calls = { { "component", "cardboard", 5 } } },
    { "kevlar_shears", 1200, MODERATE_EXERCISE, calls = { { "quality", "HAMMER", 1, 1 }, { "component", "scrap", 2 } } },
    {
        "ballistic_vest_esapi", 30000, LIGHT_EXERCISE,
        options = { skill = "tailor", difficulty = 3 },
        calls = {
            { "quality", "FABRIC_CUT", 2, 1 },
            { "component", "nylon", 10 },
            { "component", "sheet_kevlar_layered", 12 },
        },
    },
    {
        "soft_3a_vest", 30000, LIGHT_EXERCISE,
        options = { skill = "tailor", difficulty = 3 },
        calls = {
            { "quality", "FABRIC_CUT", 2, 1 },
            { "component", "nylon", 10 },
            { "component", "sheet_kevlar_layered", 12 },
        },
    },
    {
        "level_3_vest", 30000, LIGHT_EXERCISE,
        options = { skill = "tailor", difficulty = 3 },
        calls = {
            { "quality", "FABRIC_CUT", 2, 1 },
            { "component", "nylon", 10 },
            { "component", "sheet_kevlar_layered", 12 },
        },
    },
    {
        "ballistic_vest_light", 30000, LIGHT_EXERCISE,
        options = { skill = "tailor", difficulty = 3 },
        calls = {
            { "quality", "FABRIC_CUT", 2, 1 },
            { "component", "nylon", 6 },
            { "component", "sheet_kevlar_layered", 7 },
        },
    },
    {
        "ballistic_vest_light_pouches", 30000, LIGHT_EXERCISE,
        options = { skill = "tailor", difficulty = 3 },
        calls = {
            { "quality", "FABRIC_CUT", 2, 1 },
            { "component", "nylon", 6 },
            { "component", "sheet_kevlar_layered", 7 },
        },
    },
    {
        "ballistic_vest_light_operator", 30000, LIGHT_EXERCISE,
        options = { skill = "tailor", difficulty = 3 },
        calls = {
            { "quality", "FABRIC_CUT", 2, 1 },
            { "component", "nylon", 6 },
            { "component", "sheet_kevlar_layered", 7 },
        },
    },
    {
        "towel", 30000, LIGHT_EXERCISE,
        calls = {
            { "quality", "CUT_FINE", 1, 1 },
            { "component", "thread", 7 },
            { "component", "cotton_patchwork", 5 },
        },
    },
    {
        "heavy_crowbar", 120000, BRISK_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "ch_steel_chunk", 6 },
            { "component", "scrap", 4 },
        },
    },
    {
        "sheet_kevlar", 6000, LIGHT_EXERCISE,
        options = { skill = "tailor", difficulty = 1 },
        calls = {
            { "quality", "CUT_FINE", 2, 1 },
            { "quality", "FABRIC_CUT", 2, 1 },
            { "component", "kevlar_patch", 8 },
        },
    },
    {
        "sheet_kevlar_patchwork", 6000, LIGHT_EXERCISE,
        options = { skill = "tailor", difficulty = 1 },
        calls = {
            { "quality", "CUT_FINE", 2, 1 },
            { "quality", "FABRIC_CUT", 2, 1 },
            { "component", "kevlar_patch", 8 },
        },
    },
    {
        "kevlar_patch", 12000, NO_EXERCISE,
        calls = {
            { "quality", "CUT_FINE", 2, 1 },
            { "quality", "FABRIC_CUT", 2, 1 },
            { "component", "scrap_kevlar", 4 },
        },
    },
    {
        "scrap_kevlar", 6000, NO_EXERCISE,
        calls = {
            { "quality", "CUT_FINE", 2, 1 },
            { "quality", "FABRIC_CUT", 2, 1 },
            { "component", "thread_kevlar", 2 },
        },
    },
    { "office_letter_opener", 12000, LIGHT_EXERCISE, calls = { { "quality", "HAMMER", 1, 1 }, { "component", "silver_small", 4 } } },
    {
        "leather_tarp", 60000, LIGHT_EXERCISE,
        options = { skill = "tailor", difficulty = 1 },
        calls = {
            { "quality", "CUT", 2, 1 },
            { "component", "leather", 6 },
        },
    },
    { "bag_garbage", 1200, LIGHT_EXERCISE, calls = { { "quality", "CUT", 1, 1 }, { "component", "plastic_sheet", 1 } } },
    { "plastic_sheet", 2400, LIGHT_EXERCISE, calls = { { "quality", "CUT", 1, 1 }, { "component", "plastic_sheet_small", 8 } } },
    {
        "cash_register", 192000, LIGHT_EXERCISE,
        options = { skill = "electronics" },
        calls = {
            { "requirement", "soldering_standard", 10 },
            { "quality", "SCREW", 1, 1 },
            { "quality", "SAW_M", 1, 1 },
            { "component", "processor", 1 },
            { "component", "RAM", 1 },
            { "component", "circuit", 1 },
            { "component", "amplifier", 1 },
            { "component", "sheet_metal_small", 4 },
            { "component", "cable", 2 },
            { "component", "power_supply", 1 },
            { "component", "plastic_chunk", 8 },
            { "component", "small_lcd_screen", 1 },
            { "component", "scrap", 4 },
            { "component", "e_scrap", 3 },
            { "component", "lock", 1 },
        },
    },
    {
        "boots_combat", 18000, LIGHT_EXERCISE,
        calls = {
            { "quality", "CUT", 2, 1 },
            { "component", "sole_rubber", 1 },
            { "component", "leather", 4 },
            { "component", "scrap_kevlar", 4 },
        },
    },
    {
        "motorbike_boots", 18000, LIGHT_EXERCISE,
        calls = {
            { "quality", "CUT", 2, 1 },
            { "component", "sole_rubber", 1 },
            { "component", "leather", 16 },
            { "component", "scrap_kevlar", 16 },
        },
    },
    {
        "motor_police_boots", 18000, LIGHT_EXERCISE,
        calls = {
            { "quality", "CUT", 2, 1 },
            { "component", "sole_rubber", 1 },
            { "component", "leather", 16 },
        },
    },
    {
        "boots_bunker", 18000, LIGHT_EXERCISE,
        calls = {
            { "quality", "CUT", 2, 1 },
            { "component", "sole_rubber", 1 },
            { "component", "nomex", 24 },
        },
    },
    {
        "boots_fur", 18000, LIGHT_EXERCISE,
        calls = {
            { "quality", "CUT", 2, 1 },
            { "component", "sole_rubber", 1 },
            { "component", "fur", 8 },
            { "component", "leather", 10 },
        },
    },
    {
        "xs_boots_fur", 18000, LIGHT_EXERCISE,
        calls = {
            { "quality", "CUT", 2, 1 },
            { "component", "sole_rubber", 1 },
            { "component", "fur", 6 },
            { "component", "leather", 8 },
        },
    },
    {
        "xl_boots_fur", 18000, LIGHT_EXERCISE,
        calls = {
            { "quality", "CUT", 2, 1 },
            { "component", "sole_rubber", 1 },
            { "component", "fur", 10 },
            { "component", "leather", 12 },
        },
    },
    {
        "hat_boonie", 2400, LIGHT_EXERCISE,
        calls = {
            { "quality", "CUT", 1, 1 },
            { "component", "sheet_cotton", 1 },
            { "component", "cotton_patchwork", 8 },
        },
    },
    {
        "hat_cotton", 2400, LIGHT_EXERCISE,
        calls = {
            { "quality", "CUT", 1, 1 },
            { "component", "sheet_cotton", 1 },
            { "component", "cotton_patchwork", 4 },
        },
    },
    { "hat_fur", 2400, LIGHT_EXERCISE, calls = { { "quality", "CUT", 1, 1 }, { "component", "fur", 3 } } },
    { "hat_faux_fur", 2400, LIGHT_EXERCISE, calls = { { "quality", "CUT", 1, 1 }, { "component", "faux_fur", 3 } } },
    { "hat_hunting", 2400, LIGHT_EXERCISE, calls = { { "quality", "CUT", 1, 1 }, { "component", "felt_patch", 32 } } },
    {
        "breeches", 6000, LIGHT_EXERCISE,
        calls = {
            { "quality", "CUT", 2, 1 },
            { "component", "sheet_cotton_patchwork", 4 },
            { "component", "button_plastic", 1 },
            { "component", "zipper_short_plastic", 1 },
        },
    },
    {
        "pants_cargo", 6000, LIGHT_EXERCISE,
        calls = {
            { "quality", "CUT", 2, 1 },
            { "component", "sheet_cotton_patchwork", 4 },
            { "component", "button_plastic", 3 },
            { "component", "zipper_short_plastic", 1 },
        },
    },
    {
        "pants", 6000, NO_EXERCISE,
        options = { skill = "tailor", flags = { "BLIND_HARD" } },
        calls = {
            { "quality", "CUT", 2, 1 },
            { "component", "sheet_cotton_patchwork", 4 },
            { "component", "button_plastic", 1 },
            { "component", "zipper_short_plastic", 1 },
        },
    },
    {
        "jeans", 6000, NO_EXERCISE,
        options = { skill = "tailor", flags = { "BLIND_HARD" } },
        calls = {
            { "quality", "CUT", 2, 1 },
            { "component", "sheet_denim_patchwork", 2 },
            { "component", "button_plastic", 1 },
            { "component", "zipper_short_plastic", 1 },
        },
    },
    {
        "jeans_ripped", 6000, NO_EXERCISE,
        options = { skill = "tailor", flags = { "BLIND_HARD" } },
        calls = {
            { "quality", "CUT", 2, 1 },
            { "component", "sheet_denim_patchwork", 2 },
            { "component", "button_plastic", 1 },
            { "component", "zipper_short_plastic", 1 },
        },
    },
    {
        "jeans_vintage", 6000, NO_EXERCISE,
        options = { skill = "tailor", flags = { "BLIND_HARD" } },
        calls = {
            { "quality", "CUT", 2, 1 },
            { "component", "sheet_denim_patchwork", 2 },
            { "component", "button_plastic", 1 },
            { "component", "zipper_short_plastic", 1 },
        },
    },
    {
        "jeans_skinny", 4500, NO_EXERCISE,
        options = { skill = "tailor", flags = { "BLIND_HARD" } },
        calls = {
            { "quality", "CUT", 2, 1 },
            { "component", "sheet_denim_patchwork", 1 },
            { "component", "button_plastic", 1 },
            { "component", "zipper_short_plastic", 1 },
        },
    },
    {
        "jacket_jean", 12000, NO_EXERCISE,
        options = { skill = "tailor", flags = { "BLIND_HARD" } },
        calls = {
            { "quality", "CUT", 2, 1 },
            { "component", "sheet_denim_patchwork", 4 },
            { "component", "button_plastic", 5 },
        },
    },
    {
        "vest_jean", 9000, NO_EXERCISE,
        options = { skill = "tailor", flags = { "BLIND_HARD" } },
        calls = {
            { "quality", "CUT", 2, 1 },
            { "component", "sheet_denim_patchwork", 3 },
            { "component", "button_plastic", 5 },
        },
    },
    {
        "denim_shirt", 6000, NO_EXERCISE,
        options = { skill = "tailor", flags = { "BLIND_HARD" } },
        calls = {
            { "quality", "CUT", 2, 1 },
            { "component", "sheet_denim_patchwork", 2 },
            { "component", "button_plastic", 5 },
        },
    },
    {
        "skirt_denim", 6000, NO_EXERCISE,
        options = { skill = "tailor", flags = { "BLIND_HARD" } },
        calls = {
            { "quality", "CUT", 2, 1 },
            { "component", "sheet_denim_patchwork", 1 },
            { "component", "button_plastic", 1 },
        },
    },
    {
        "cloak_denim", 30000, NO_EXERCISE,
        options = { skill = "tailor", flags = { "BLIND_HARD" } },
        calls = {
            { "quality", "FABRIC_CUT", 1, 1 },
            { "quality", "CUT", 2, 1 },
            { "component", "sheet_denim_patchwork", 6 },
        },
    },
    {
        "gloves_denim", 3000, NO_EXERCISE,
        options = { skill = "tailor", flags = { "BLIND_HARD" } },
        calls = {
            { "quality", "CUT", 2, 1 },
            { "component", "denim_patch", 6 },
        },
    },
    {
        "backpack_denim", 30000, NO_EXERCISE,
        options = { skill = "tailor", flags = { "BLIND_HARD" } },
        calls = {
            { "quality", "FABRIC_CUT", 1, 1 },
            { "quality", "CUT", 2, 1 },
            { "component", "sheet_denim_patchwork", 2 },
            { "component", "denim_patch", 6 },
            { "component", "zipper_long_plastic", 1 },
        },
    },
    {
        "denim_overalls", 60000, NO_EXERCISE,
        options = { skill = "tailor", flags = { "BLIND_HARD" } },
        calls = {
            { "quality", "FABRIC_CUT", 1, 1 },
            { "quality", "CUT", 2, 1 },
            { "component", "sheet_denim_patchwork", 6 },
        },
    },
    {
        "heavy_punching_bag_sack", 180000, LIGHT_EXERCISE,
        calls = {
            { "quality", "CUT", 1, 1 },
            { "component", "leather", 16 },
            { "component", "tanned_hide", 8 },
        },
    },
    {
        "sleeping_bag_fur_roll", 12000, LIGHT_EXERCISE,
        calls = {
            { "quality", "CUT", 2, 1 },
            { "component", "sheet_cotton", 1 },
            { "component", "sheet_cotton_patchwork", 2 },
            { "component", "fur", 8 },
        },
    },
    {
        "backpack", 150000, LIGHT_EXERCISE,
        calls = {
            { "quality", "FABRIC_CUT", 1, 1 },
            { "quality", "CUT", 2, 1 },
            { "component", "sheet_nylon", 15 },
            { "component", "zipper_long_plastic", 2 },
        },
    },
    { "office_holepunch", 1000, MODERATE_EXERCISE, calls = { { "quality", "HAMMER", 1, 1 }, { "component", "scrap_aluminum", 1 } } },
    {
        "mic_stand_tall", 30000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "material_aluminium_ingot", 6 },
        },
    },
    {
        "guitar_stand", 30000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "material_aluminium_ingot", 2 },
        },
    },
    {
        "bat_metal", 60000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "material_aluminium_ingot", 3 },
        },
    },
    {
        "PR24-extended", 60000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "CUT", 1, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 10 },
            { "component", "plastic_chunk", 3 },
        },
    },
    {
        "PR24-retracted", 60000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "CUT", 1, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 10 },
            { "component", "plastic_chunk", 3 },
        },
    },
    { "sheet_cotton", 3000, NO_EXERCISE, calls = { { "quality", "CUT", 2, 1 }, { "component", "cotton_patchwork", 8 } } },
    { "sheet_faux_fur", 3000, NO_EXERCISE, calls = { { "quality", "CUT", 2, 1 }, { "component", "faux_fur", 8 } } },
    { "sheet_leather", 3000, NO_EXERCISE, calls = { { "quality", "CUT", 2, 1 }, { "component", "leather", 8 } } },
    { "sheet_felt", 3000, NO_EXERCISE, calls = { { "quality", "CUT", 2, 1 }, { "component", "felt_patch", 8 } } },
    { "sheet_lycra", 3000, NO_EXERCISE, calls = { { "quality", "CUT", 2, 1 }, { "component", "lycra_patch", 8 } } },
    { "sheet_neoprene", 3000, NO_EXERCISE, calls = { { "quality", "CUT", 2, 1 }, { "component", "neoprene", 8 } } },
    { "sheet_nomex", 3000, NO_EXERCISE, calls = { { "quality", "FABRIC_CUT", 2, 1 }, { "component", "nomex", 8 } } },
    { "sheet_nylon", 3000, NO_EXERCISE, calls = { { "quality", "CUT", 2, 1 }, { "component", "nylon", 8 } } },
    {
        "golf_club", 12000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 6 },
        },
    },
    {
        "baton", 60000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap", 8 },
            { "component", "plastic_chunk", 3 },
        },
    },
    {
        "baton-extended", 60000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap", 8 },
            { "component", "plastic_chunk", 3 },
        },
    },
    {
        "pot_aluminum", 18000, MODERATE_EXERCISE,
        options = { skill = "fabrication", difficulty = 1 },
        calls = {
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 4 },
        },
    },
    {
        "aluminum_pan", 12000, MODERATE_EXERCISE,
        options = { skill = "fabrication", difficulty = 1 },
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "component", "scrap_aluminum", 8 },
        },
    },
    {
        "aluminum_stepladder", 60000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "material_aluminium_ingot", 63 },
        },
    },
    {
        "esbit_stove", 6000, MODERATE_EXERCISE,
        options = { skill = "fabrication", difficulty = 1 },
        calls = {
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 1 },
        },
    },
    {
        "survival_kit_box", 30000, MODERATE_EXERCISE,
        options = { skill = "fabrication", difficulty = 1 },
        calls = {
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 16 },
        },
    },
    {
        "airhorn", 1200, MODERATE_EXERCISE,
        options = { skill = "fabrication", difficulty = 1 },
        calls = {
            { "quality", "HAMMER", 1, 1 },
            { "quality", "CUT", 1, 1 },
            { "component", "scrap_aluminum", 6 },
            { "component", "plastic_chunk", 3 },
        },
    },
    {
        "saddle", 1000, MODERATE_EXERCISE,
        options = { skill = "fabrication", difficulty = 1 },
        calls = {
            { "quality", "HAMMER", 1, 1 },
            { "quality", "CUT", 1, 1 },
            { "component", "scrap_aluminum", 4 },
            { "component", "leather", 2 },
        },
    },
    {
        "tent_kit", 60000, LIGHT_EXERCISE,
        options = { skill = "tailor", difficulty = 1 },
        calls = {
            { "quality", "CUT", 2, 1 },
            { "component", "tarp", 1 },
            { "component", "tent_pole", 2 },
            { "component", "plastic_sheet", 1 },
            { "component", "plastic_sheet_small", 1 },
        },
    },
    {
        "large_tent_kit", 180000, LIGHT_EXERCISE,
        options = { skill = "tailor", difficulty = 1 },
        calls = {
            { "quality", "CUT", 2, 1 },
            { "component", "tarp", 4 },
            { "component", "tent_pole", 5 },
            { "component", "plastic_sheet", 3 },
            { "component", "plastic_sheet_small", 3 },
        },
    },
    { "tent_pole", 1200, MODERATE_EXERCISE, calls = { { "quality", "HAMMER", 2, 1 }, { "component", "scrap_aluminum", 4 } } },
    {
        "hand_pump", 1200, MODERATE_EXERCISE,
        options = { skill = "fabrication", difficulty = 1 },
        calls = {
            { "quality", "HAMMER", 1, 1 },
            { "quality", "CUT", 1, 1 },
            { "component", "scrap_aluminum", 1 },
            { "component", "plastic_chunk", 1 },
        },
    },
    {
        "mre_bag_small", 500, NO_EXERCISE,
        calls = {
            { "quality", "CUT", 1, 1 },
            { "component", "aluminum_foil", 250 },
            { "component", "plastic_sheet_small", 7 },
        },
    },
    {
        "mre_bag", 500, NO_EXERCISE,
        calls = {
            { "quality", "CUT", 1, 1 },
            { "component", "aluminum_foil", 665 },
            { "component", "plastic_sheet_small", 18 },
        },
    },
    {
        "mre_package", 1200, NO_EXERCISE,
        calls = {
            { "quality", "CUT", 1, 1 },
            { "component", "aluminum_foil", 1150 },
            { "component", "plastic_sheet_small", 32 },
        },
    },
    { "missing_poster_adult", 600, NO_EXERCISE, options = { flags = { "BLIND_EASY" } }, calls = { { "component", "paper", 2 } } },
    { "missing_poster_child", 600, NO_EXERCISE, options = { flags = { "BLIND_EASY" } }, calls = { { "component", "paper", 2 } } },
    { "missing_poster_dog", 600, NO_EXERCISE, options = { flags = { "BLIND_EASY" } }, calls = { { "component", "paper", 2 } } },
    { "missing_poster_cat", 600, NO_EXERCISE, options = { flags = { "BLIND_EASY" } }, calls = { { "component", "paper", 2 } } },
    { "letter", 600, NO_EXERCISE, options = { flags = { "BLIND_EASY" } }, calls = { { "component", "paper", 1 } } },
    { "envelope", 600, NO_EXERCISE, options = { flags = { "BLIND_EASY" } }, calls = { { "component", "paper", 2 } } },
    { "postcard", 600, NO_EXERCISE, options = { flags = { "BLIND_EASY" } }, calls = { { "component", "paper", 1 } } },
    { "greeting_card", 600, NO_EXERCISE, options = { flags = { "BLIND_EASY" } }, calls = { { "component", "paper", 2 } } },
    { "ref_lighter_butane", 6000, LIGHT_EXERCISE, calls = { { "component", "pilot_light", 1 } } },
    {
        "xlframe", 60000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 3 },
            { "component", "material_aluminium_ingot", 6 },
        },
    },
    {
        "foldxlframe", 60000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 3 },
            { "component", "material_aluminium_ingot", 6 },
        },
    },
    { "aquarium_medium", 100, LIGHT_EXERCISE, options = { flags = { "BLIND_EASY" } }, calls = { { "component", "glass_shard", 600 } } },
    { "aquarium_small", 100, LIGHT_EXERCISE, options = { flags = { "BLIND_EASY" } }, calls = { { "component", "glass_shard", 285 } } },
    { "aquarium_large", 100, LIGHT_EXERCISE, options = { flags = { "BLIND_EASY" } }, calls = { { "component", "glass_shard", 1000 } } },
    {
        "material_aluminium_ingot", 30000, MODERATE_EXERCISE,
        calls = {
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 5 },
        },
    },
    {
        "keg", 180000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "material_aluminium_ingot", 20 },
        },
    },
    {
        "crutches", 60000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 44 },
        },
    },
    {
        "small_scuba_tank", 60000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "CUT", 1, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 130 },
            { "component", "plastic_chunk", 10 },
        },
    },
    {
        "cot", 180000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "CUT", 1, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "material_aluminium_ingot", 29 },
            { "component", "sheet_cotton", 1 },
            { "component", "cotton_patchwork", 2 },
        },
    },
    {
        "stethoscope", 12000, LIGHT_EXERCISE,
        calls = {
            { "quality", "HAMMER", 1, 1 },
            { "quality", "CUT", 1, 1 },
            { "component", "scrap_aluminum", 1 },
            { "component", "plastic_chunk", 2 },
        },
    },
    {
        "cane", 12000, LIGHT_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "component_any", {
            { id = "scrap_aluminum", count = 1 },
            { id = "splinter", count = 2 }
        } },
        },
    },
    {
        "arming_sword_fake", 60000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 13 },
        },
    },
    {
        "broadsword_fake", 60000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 14 },
        },
    },
    {
        "cavalry_sabre_fake", 60000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 11 },
        },
    },
    {
        "cutlass_fake", 60000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 12 },
        },
    },
    {
        "estoc_fake", 60000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 18 },
        },
    },
    {
        "jian_fake", 60000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 8 },
        },
    },
    {
        "katana_fake", 60000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 14 },
        },
    },
    {
        "kris_fake", 60000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 11 },
        },
    },
    {
        "nodachi_fake", 180000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 37 },
        },
    },
    {
        "rapier_fake", 60000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 13 },
        },
    },
    {
        "scimitar_fake", 60000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 11 },
        },
    },
    {
        "tanto_fake", 60000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 7 },
        },
    },
    {
        "wakizashi_fake", 60000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 11 },
        },
    },
    {
        "zweihander_fake", 180000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 63 },
        },
    },
    {
        "battleaxe_fake", 180000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 34 },
            { "component", "splinter", 2 },
        },
    },
    {
        "halberd_fake", 180000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 26 },
            { "component", "splinter", 2 },
        },
    },
    {
        "longsword_fake", 60000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 18 },
        },
    },
    {
        "lucern_hammerfake", 180000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 48 },
            { "component", "splinter", 2 },
        },
    },
    {
        "mace_fake", 60000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 12 },
            { "component", "splinter", 1 },
        },
    },
    {
        "morningstar_fake", 60000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 11 },
            { "component", "splinter", 1 },
        },
    },
    {
        "naginata_fake", 180000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 19 },
            { "component", "splinter", 3 },
        },
    },
    {
        "pike_fake", 180000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 28 },
            { "component", "splinter", 4 },
        },
    },
    {
        "scythe_fake", 180000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 30 },
            { "component", "splinter", 2 },
        },
    },
    {
        "jerrycan_big", 180000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "lc_steel_chunk", 16 },
            { "component", "scrap", 6 },
        },
    },
    { "pliers", 12000, MODERATE_EXERCISE, calls = { { "quality", "HAMMER", 2, 1 }, { "component", "scrap", 4 } } },
    { "cigar_cutter", 3000, MODERATE_EXERCISE, calls = { { "quality", "HAMMER", 2, 1 }, { "component", "scrap", 1 } } },
    { "teapot", 12000, MODERATE_EXERCISE, calls = { { "quality", "HAMMER", 2, 1 }, { "component", "scrap", 5 } } },
    { "pizza_cutter", 3000, MODERATE_EXERCISE, calls = { { "quality", "HAMMER", 2, 1 }, { "component", "scrap", 3 } } },
    { "pliers_locking", 12000, MODERATE_EXERCISE, calls = { { "quality", "HAMMER", 2, 1 }, { "component", "scrap", 6 } } },
    { "box_tea", 100, NO_EXERCISE, options = { flags = { "BLIND_EASY" } }, calls = { { "component", "cardboard", 1 } } },
    {
        "armor_riot", 6000, LIGHT_EXERCISE,
        calls = {
            { "component", "armor_riot_leg", 1 },
            { "component", "armor_riot_arm", 1 },
            { "component", "armor_riot_torso", 1 },
        },
    },
    { "matches", 100, NO_EXERCISE, options = { flags = { "BLIND_EASY" } }, calls = { { "component", "cardboard", 1 } } },
    { "ref_matches", 100, NO_EXERCISE, options = { flags = { "BLIND_EASY" } }, calls = { { "component", "cardboard", 1 } } },
    { "box_snack", 100, NO_EXERCISE, options = { flags = { "BLIND_EASY" } }, calls = { { "component", "cardboard", 1 } } },
    { "carton_egg", 100, NO_EXERCISE, options = { flags = { "BLIND_EASY" } }, calls = { { "component", "cardboard", 2 } } },
    { "rc_car_box", 3000, NO_EXERCISE, options = { flags = { "BLIND_EASY" } }, calls = { { "component", "cardboard", 40 } } },
    { "labmap", 100, NO_EXERCISE, options = { flags = { "BLIND_EASY" } }, calls = { { "component", "paper", 3 } } },
    { "bag_paper_powder", 100, NO_EXERCISE, options = { flags = { "BLIND_EASY" } }, calls = { { "component", "paper", 1 } } },
    { "bag_paper_powder_bulk", 300, NO_EXERCISE, options = { flags = { "BLIND_EASY" } }, calls = { { "component", "paper", 10 } } },
    {
        "lug_wrench", 90000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "ch_steel_chunk", 5 },
            { "component", "scrap", 6 },
        },
    },
    {
        "metal_tank_little", 90000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "lc_steel_chunk", 3 },
            { "component", "scrap", 4 },
        },
    },
}
