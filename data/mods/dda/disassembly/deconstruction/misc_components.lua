local NO_EXERCISE = 1
local LIGHT_EXERCISE = 2
local MODERATE_EXERCISE = 4
local BRISK_EXERCISE = 6
local ACTIVE_EXERCISE = 8

return {
    {
        "skull_pig", 1000, MODERATE_EXERCISE,
        options = { flags = { "BLIND_EASY" } },
        calls = {
            { "quality", "HAMMER", 1, 1 },
            { "component", "bone", 2 },
        },
    },
    {
        "skull_sheep", 1000, MODERATE_EXERCISE,
        options = { flags = { "BLIND_EASY" } },
        calls = {
            { "quality", "HAMMER", 1, 1 },
            { "component", "bone", 2 },
        },
    },
    {
        "skull_goat", 1000, MODERATE_EXERCISE,
        options = { flags = { "BLIND_EASY" } },
        calls = {
            { "quality", "HAMMER", 1, 1 },
            { "component", "bone", 2 },
        },
    },
    {
        "skull_bovine", 6000, MODERATE_EXERCISE,
        options = { flags = { "BLIND_EASY" } },
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "component", "bone", 43 },
        },
    },
    {
        "skull_equine", 6000, MODERATE_EXERCISE,
        options = { flags = { "BLIND_EASY" } },
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "component", "bone", 43 },
        },
    },
    {
        "skull_cervine", 1000, MODERATE_EXERCISE,
        options = { flags = { "BLIND_EASY" } },
        calls = {
            { "quality", "HAMMER", 1, 1 },
            { "component", "bone", 2 },
        },
    },
    {
        "skull_moose", 6000, MODERATE_EXERCISE,
        options = { flags = { "BLIND_EASY" } },
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "component", "bone", 43 },
        },
    },
    {
        "skull_moose_tusked", 6000, MODERATE_EXERCISE,
        options = { flags = { "BLIND_EASY" } },
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "component", "bone", 65 },
        },
    },
    {
        "skull_cervine_spideer", 1000, MODERATE_EXERCISE,
        options = { flags = { "BLIND_EASY" } },
        calls = {
            { "quality", "HAMMER", 1, 1 },
            { "component", "bone", 2 },
        },
    },
    {
        "skull_cougar", 1000, MODERATE_EXERCISE,
        options = { flags = { "BLIND_EASY" } },
        calls = {
            { "quality", "HAMMER", 1, 1 },
            { "component", "bone", 2 },
        },
    },
    {
        "skull_llama", 1000, MODERATE_EXERCISE,
        options = { flags = { "BLIND_EASY" } },
        calls = {
            { "quality", "HAMMER", 1, 1 },
            { "component", "bone", 2 },
        },
    },
    {
        "skull_beaver", 1000, MODERATE_EXERCISE,
        options = { flags = { "BLIND_EASY" } },
        calls = {
            { "quality", "HAMMER", 1, 1 },
            { "component", "bone", 1 },
        },
    },
    {
        "skull_bear", 6000, MODERATE_EXERCISE,
        options = { flags = { "BLIND_EASY" } },
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "component", "bone", 6 },
        },
    },
    {
        "skull_skunk", 6000, MODERATE_EXERCISE,
        options = { flags = { "BLIND_EASY" } },
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "component", "bone", 1 },
        },
    },
    {
        "deck_chair", 180000, LIGHT_EXERCISE,
        calls = {
            { "quality", "PRY", 1, 1 },
            { "quality", "SAW_W", 2, 1 },
            { "quality", "SCREW", 1, 1 },
            { "component", "plank_short", 2 },
            { "component", "nuts_bolts", 12 },
            { "component", "sheet_cotton", 3 },
            { "component", "cotton_patchwork", 6 },
            { "component", "splinter", 22 },
        },
    },
    {
        "v_table", 180000, LIGHT_EXERCISE,
        calls = {
            { "quality", "PRY", 1, 1 },
            { "component", "2x4", 4 },
            { "component", "nail", 14 },
            { "component", "wood_panel", 1 },
            { "component", "plank_short", 1 },
            { "component", "splinter", 4 },
        },
    },
    {
        "chair_wood", 180000, MODERATE_EXERCISE,
        calls = {
            { "quality", "PRY", 1, 1 },
            { "quality", "SAW_W", 2, 1 },
            { "quality", "SCREW", 1, 1 },
            { "component", "wooden_post_short", 2 },
            { "component", "wood_block", 24 },
            { "component", "nuts_bolts", 30 },
            { "component", "splinter", 10 },
        },
    },
    {
        "armchair", 360000, MODERATE_EXERCISE,
        calls = {
            { "quality", "CUT_FINE", 1, 1 },
            { "quality", "SAW_W", 2, 1 },
            { "quality", "SCREW", 1, 1 },
            { "component", "sheet_cotton", 13 },
            { "component", "cotton_patchwork", 6 },
            { "component", "wooden_post_short", 6 },
            { "component", "wood_block", 4 },
            { "component", "nuts_bolts", 16 },
            { "component", "splinter", 30 },
        },
    },
    {
        "stool_wood", 180000, MODERATE_EXERCISE,
        calls = {
            { "quality", "PRY", 1, 1 },
            { "quality", "SAW_W", 2, 1 },
            { "quality", "SCREW", 1, 1 },
            { "component", "wood_block", 12 },
            { "component", "nuts_bolts", 10 },
            { "component", "splinter", 4 },
        },
    },
    { "stool_log", 60000, MODERATE_EXERCISE, calls = { { "quality", "AXE", 3, 1 }, { "component", "splinter", 80 } } },
    {
        "barstool", 270000, MODERATE_EXERCISE,
        calls = {
            { "quality", "CUT_FINE", 1, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "leather", 6 },
            { "component", "lc_steel_chunk", 29 },
            { "component", "scrap", 2 },
        },
    },
    {
        "chair_folding", 180000, MODERATE_EXERCISE,
        calls = {
            { "quality", "CUT", 1, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "plastic_chunk", 20 },
            { "component", "scrap", 38 },
        },
    },
    {
        "chair_plywood", 180000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 1, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "splinter", 16 },
            { "component", "scrap", 38 },
        },
    },
    {
        "chair_wood_black", 180000, MODERATE_EXERCISE,
        calls = {
            { "quality", "PRY", 1, 1 },
            { "quality", "SAW_W", 2, 1 },
            { "quality", "SCREW", 1, 1 },
            { "component", "wooden_post_short", 2 },
            { "component", "wood_block", 24 },
            { "component", "nuts_bolts", 30 },
            { "component", "splinter", 10 },
        },
    },
    {
        "chair_wood_white", 180000, MODERATE_EXERCISE,
        calls = {
            { "quality", "PRY", 1, 1 },
            { "quality", "SAW_W", 2, 1 },
            { "quality", "SCREW", 1, 1 },
            { "component", "wooden_post_short", 2 },
            { "component", "wood_block", 24 },
            { "component", "nuts_bolts", 30 },
            { "component", "splinter", 10 },
        },
    },
    { "fish_trap_basket", 60000, LIGHT_EXERCISE, calls = { { "component", "withered", 40 } } },
    {
        "30gal_drum", 360000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "sheet_metal_small", 30 },
        },
    },
    {
        "55gal_drum", 720000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "sheet_metal", 2 },
            { "component", "sheet_metal_small", 12 },
            { "component", "scrap", 20 },
        },
    },
    {
        "manhole_cover", 360000, BRISK_EXERCISE,
        calls = {
            { "tool_charges", "angle_grinder", 50 },
            { "component", "lump_cast_iron", 109 },
        },
    },
    {
        "30gal_drum_aluminum", 360000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 1 },
            { "component", "material_aluminium_ingot", 10 },
        },
    },
    {
        "55gal_drum_aluminum", 360000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "material_aluminium_ingot", 40 },
        },
    },
    { "sweater", 360000, LIGHT_EXERCISE, calls = { { "quality", "FABRIC_CUT", 1, 1 }, { "component", "yarn", 525 } } },
    { "turtleneck", 300000, LIGHT_EXERCISE, calls = { { "quality", "FABRIC_CUT", 1, 1 }, { "component", "yarn", 450 } } },
    { "hat_knit", 90000, LIGHT_EXERCISE, calls = { { "quality", "FABRIC_CUT", 1, 1 }, { "component", "yarn", 110 } } },
    { "knit_scarf", 90000, LIGHT_EXERCISE, calls = { { "quality", "FABRIC_CUT", 1, 1 }, { "component", "yarn", 90 } } },
    { "long_knit_scarf", 120000, LIGHT_EXERCISE, calls = { { "quality", "FABRIC_CUT", 1, 1 }, { "component", "yarn", 180 } } },
    { "scarf", 90000, LIGHT_EXERCISE, calls = { { "quality", "FABRIC_CUT", 1, 1 }, { "component", "yarn", 90 } } },
    { "scarf_long", 120000, LIGHT_EXERCISE, calls = { { "quality", "FABRIC_CUT", 1, 1 }, { "component", "yarn", 160 } } },
    { "gloves_wool", 90000, LIGHT_EXERCISE, calls = { { "quality", "FABRIC_CUT", 1, 1 }, { "component", "yarn", 90 } } },
    { "socks_wool", 60000, LIGHT_EXERCISE, calls = { { "quality", "FABRIC_CUT", 1, 1 }, { "component", "yarn", 40 } } },
    { "xlsocks_wool", 12000, LIGHT_EXERCISE, calls = { { "quality", "CUT", 2, 1 }, { "component", "yarn", 80 } } },
    { "xssocks_wool", 12000, LIGHT_EXERCISE, calls = { { "quality", "CUT", 2, 1 }, { "component", "yarn", 30 } } },
    { "bottle_metal", 6000, MODERATE_EXERCISE, calls = { { "quality", "HAMMER", 2, 1 }, { "component", "scrap", 3 } } },
    { "paint_can_steel", 6000, LIGHT_EXERCISE, calls = { { "quality", "HAMMER", 2, 1 }, { "component", "scrap", 8 } } },
    { "scrap_copper", 12000, MODERATE_EXERCISE, calls = { { "quality", "HAMMER", 1, 1 }, { "component", "copper", 49 } } },
    {
        "wrench_large", 90000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "ch_steel_chunk", 1 },
            { "component", "ch_steel_chunk", 3 },
        },
    },
    {
        "wheel_rim_bicycle", 60000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "scrap_aluminum", 15 },
        },
    },
    {
        "wheel_rim_motorbike", 120000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "mc_steel_lump", 3 },
        },
    },
    {
        "wheel_rim_medium", 270000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "mc_steel_lump", 5 },
            { "component", "mc_steel_chunk", 1 },
        },
    },
    {
        "wheel_rim_wide", 360000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component_any", {
            { id = "mc_steel_lump", count = 7 },
            { id = "mc_steel_chunk", count = 2 }
        } },
        },
    },
    { "fish", 2000, NO_EXERCISE, calls = { { "quality", "CUT", 1, 1 }, { "component", "fish_scrap", 10 } } },
    { "meat", 2000, NO_EXERCISE, calls = { { "quality", "CUT", 1, 1 }, { "component", "meat_scrap", 10 } } },
    { "human_flesh", 2000, NO_EXERCISE, calls = { { "quality", "CUT", 1, 1 }, { "component", "human_meat_scrap", 10 } } },
    { "demihuman_flesh", 2000, NO_EXERCISE, calls = { { "quality", "CUT", 1, 1 }, { "component", "demihuman_meat_scrap", 10 } } },
    { "mutant_meat", 2000, NO_EXERCISE, calls = { { "quality", "CUT", 1, 1 }, { "component", "mutant_meat_scrap", 10 } } },
    {
        "pencil_case", 12000, LIGHT_EXERCISE,
        calls = {
            { "quality", "FABRIC_CUT", 1, 1 },
            { "quality", "CUT", 2, 1 },
            { "component", "cotton_patchwork", 4 },
            { "component", "zipper_short_plastic", 1 },
        },
    },
    { "scissors_medical", 1200, MODERATE_EXERCISE, calls = { { "quality", "HAMMER", 2, 1 }, { "component", "scrap", 1 } } },
    {
        "rucksack", 360000, LIGHT_EXERCISE,
        calls = {
            { "quality", "FABRIC_CUT", 1, 1 },
            { "quality", "CUT", 2, 1 },
            { "component", "sheet_nylon", 28 },
            { "component", "zipper_long_plastic", 3 },
        },
    },
    {
        "molle_pack", 360000, LIGHT_EXERCISE,
        calls = {
            { "quality", "FABRIC_CUT", 1, 1 },
            { "quality", "CUT", 2, 1 },
            { "component", "sheet_nylon", 24 },
            { "component", "zipper_long_plastic", 3 },
        },
    },
    {
        "mbag", 210000, LIGHT_EXERCISE,
        calls = {
            { "quality", "FABRIC_CUT", 1, 1 },
            { "quality", "CUT", 2, 1 },
            { "component", "sheet_nylon", 18 },
            { "component", "zipper_long_plastic", 2 },
        },
    },
    {
        "daypack", 150000, LIGHT_EXERCISE,
        calls = {
            { "quality", "FABRIC_CUT", 1, 1 },
            { "quality", "CUT", 2, 1 },
            { "component", "sheet_nylon", 12 },
            { "component", "zipper_long_plastic", 2 },
        },
    },
    {
        "camera_bag", 150000, LIGHT_EXERCISE,
        calls = {
            { "quality", "FABRIC_CUT", 1, 1 },
            { "quality", "CUT", 2, 1 },
            { "component", "sheet_nylon", 8 },
            { "component", "zipper_long_plastic", 1 },
        },
    },
    {
        "bag_canvas", 12000, LIGHT_EXERCISE,
        calls = {
            { "quality", "FABRIC_CUT", 1, 1 },
            { "component", "sheet_canvas", 3 },
            { "component", "thread_canvas", 40 },
        },
    },
    {
        "steel_lump", 90000, MODERATE_EXERCISE,
        calls = {
            { "quality", "HAMMER", 2, 1 },
            { "quality", "SAW_M", 2, 1 },
            { "component", "steel_chunk", 4 },
        },
    },
    {
        "apron_cut_resistant", 90000, NO_EXERCISE,
        options = { skill = "tailor", flags = { "BLIND_HARD" } },
        calls = {
            { "quality", "CUT", 2, 1 },
            { "component", "sheet_kevlar_patchwork", 20 },
            { "component", "thread_kevlar", 80 },
        },
    },
    {
        "armguard_cut_resistant", 60000, NO_EXERCISE,
        options = { skill = "tailor", flags = { "BLIND_HARD" } },
        calls = {
            { "quality", "CUT", 2, 1 },
            { "component", "sheet_kevlar_patchwork", 15 },
            { "component", "thread_kevlar", 50 },
        },
    },
    {
        "chaps_cut_resistant", 120000, NO_EXERCISE,
        options = { skill = "tailor", flags = { "BLIND_HARD" } },
        calls = {
            { "quality", "CUT", 2, 1 },
            { "component", "sheet_kevlar_patchwork", 50 },
            { "component", "thread_kevlar", 150 },
        },
    },
    {
        "stab_vest", 120000, NO_EXERCISE,
        options = { skill = "tailor", flags = { "BLIND_HARD" } },
        calls = {
            { "quality", "CUT", 2, 1 },
            { "component", "sheet_kevlar_patchwork", 40 },
            { "component", "thread_kevlar", 130 },
            { "component", "sheet_nylon_patchwork", 10 },
        },
    },
    {
        "bite_suit", 540000, NO_EXERCISE,
        options = { skill = "tailor", flags = { "BLIND_HARD" } },
        calls = {
            { "quality", "CUT", 2, 1 },
            { "component", "sheet_kevlar_patchwork", 180 },
            { "component", "thread_kevlar", 500 },
            { "component", "sheet_denim_patchwork", 40 },
        },
    },
    {
        "motorbike_pants", 48000, NO_EXERCISE,
        options = { skill = "tailor", flags = { "BLIND_HARD" } },
        calls = {
            { "quality", "CUT", 2, 1 },
            { "component", "sheet_kevlar_patchwork", 4 },
            { "component", "thread_kevlar", 15 },
            { "component", "sheet_denim_patchwork", 2 },
        },
    },
    {
        "bunker_pants", 192000, NO_EXERCISE,
        options = { skill = "tailor", flags = { "BLIND_HARD" } },
        calls = {
            { "quality", "CUT", 2, 1 },
            { "component", "sheet_kevlar_patchwork", 22 },
            { "component", "thread_kevlar", 65 },
            { "component", "sheet_nomex_patchwork", 22 },
            { "component", "sheet_lycra_patchwork", 6 },
        },
    },
    {
        "bunker_coat", 216000, NO_EXERCISE,
        options = { skill = "tailor", flags = { "BLIND_HARD" } },
        calls = {
            { "quality", "CUT", 2, 1 },
            { "component", "sheet_kevlar_patchwork", 20 },
            { "component", "thread_kevlar", 60 },
            { "component", "sheet_nomex_patchwork", 20 },
            { "component", "sheet_lycra_patchwork", 6 },
        },
    },
    {
        "entry_suit", 360000, NO_EXERCISE,
        options = { skill = "tailor", flags = { "BLIND_HARD" } },
        calls = {
            { "quality", "CUT", 2, 1 },
            { "component", "sheet_kevlar_patchwork", 30 },
            { "component", "thread_kevlar", 90 },
            { "component", "sheet_nomex_patchwork", 30 },
        },
    },
    {
        "tankard_wooden", 2000, LIGHT_EXERCISE,
        options = { flags = { "BLIND_EASY" } },
        calls = {
            { "quality", "HAMMER", 1, 1 },
            { "component_any", {
            { id = "stick", count = 1 },
            { id = "splinter", count = 1 }
        } },
        },
    },
    {
        "piano", 720000, LIGHT_EXERCISE,
        calls = {
            { "quality", "PRY", 1, 1 },
            { "quality", "DRILL", 1, 1 },
            { "quality", "SCREW", 1, 1 },
            { "component", "2x4", 12 },
            { "component", "nail", 12 },
            { "component", "qt_wire", 26 },
            { "component", "wheel_caster", 1 },
            { "component", "lc_steel_chunk", 3 },
            { "component", "plastic_chunk", 10 },
        },
    },
    {
        "arm_zed", 12000, LIGHT_EXERCISE,
        options = { skill = "survival" },
        calls = {
            { "quality", "CUT", 1, 1 },
            { "component", "meat_tainted", 3 },
            { "component", "bone_tainted", 2 },
            { "component", "sinew", 1 },
        },
    },
    {
        "leg_zed", 24000, LIGHT_EXERCISE,
        options = { skill = "survival" },
        calls = {
            { "quality", "CUT", 1, 1 },
            { "component", "meat_tainted", 6 },
            { "component", "bone_tainted", 3 },
            { "component", "sinew", 2 },
        },
    },
    {
        "alloy_plate", 720000, ACTIVE_EXERCISE,
        options = { skill = "fabrication", difficulty = 6 },
        calls = {
            { "quality", "SAW_M", 3, 1 },
            { "quality", "SAW_M_FINE", 2, 1 },
            { "quality", "HAMMER", 3, 1 },
            { "component", "alloy_sheet", 12 },
        },
    },
    { "wood_panel", 60000, MODERATE_EXERCISE, calls = { { "quality", "SAW_W", 2, 1 }, { "component", "2x4", 5 } } },
}
