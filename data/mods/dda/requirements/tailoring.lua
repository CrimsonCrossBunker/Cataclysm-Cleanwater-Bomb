local content = require("ccb").content

return {
    -- Forging of steel items (per steel chunk), charcoal forge is already a substitute for forge
    {
        id = "forging_standard",
        calls = {
            { "tool_any", {
                { id = "forge", charges = 20 },
                { id = "oxy_torch", charges = 20 },
            } },
        },
    },
    -- Forging of steel items (per scrap metal), charcoal forge is already a substitute for forge
    {
        id = "forging_scrap",
        calls = {
            { "tool_any", {
                { id = "forge", charges = 4 },
                { id = "oxy_torch", charges = 4 },
            } },
        },
    },
    -- Includes forging resources as well as tools needed for most blacksmithing. Per forging_standard energy cost balanced for one steel chunk. Flux amount is equivalent to a small teaspoon.
    {
        id = "blacksmithing_simple",
        calls = {
            { "component", "flux_fe_forge", 1, true },
            { "tool_any", {
                { id = "forge", charges = 20 },
                { id = "oxy_torch", charges = 20 },
            } },
            { "tool_charges", "metal_file_any", 1, true },
            { "tool_charges", "metalworking_tongs_any", 1, true },
            { "quality", "ANVIL", 2, 1 },
            { "quality", "HAMMER", 2, 1 },
        },
    },
    -- Includes forging resources as well as tools needed for most blacksmithing. Per forging_standard energy cost balanced for one steel chunk. Flux amount is equivalent to a small teaspoon.
    {
        id = "blacksmithing_standard",
        calls = {
            { "component", "flux_fe_forge", 1, true },
            { "tool_any", {
                { id = "forge", charges = 20 },
                { id = "oxy_torch", charges = 20 },
            } },
            { "tool_charges", "metal_file_any", 1, true },
            { "tool_charges", "metalworking_tongs_any", 1, true },
            { "quality", "ANVIL", 3, 1 },
            { "quality", "HAMMER", 3, 1 },
        },
    },
    {
        id = "blacksmithing_standard_fileless",
        calls = {
            { "tool_any", {
                { id = "forge", charges = 20 },
                { id = "oxy_torch", charges = 20 },
            } },
            { "tool_charges", "metalworking_tongs_any", 1, true },
            { "quality", "ANVIL", 3, 1 },
            { "quality", "HAMMER", 3, 1 },
        },
    },
    -- Includes forging resources as well as tools needed for most blacksmithing. Per forging_scrap energy cost balanced for one scrap metal.
    {
        id = "blacksmithing_scrap",
        calls = {
            { "tool_any", {
                { id = "forge", charges = 4 },
                { id = "oxy_torch", charges = 4 },
            } },
            { "tool_charges", "metal_file_any", 1, true },
            { "tool_charges", "metalworking_tongs_any", 1, true },
            { "quality", "ANVIL", 3, 1 },
            { "quality", "HAMMER", 3, 1 },
        },
    },
    -- Production of mutagens.
    {
        id = "mutagen_production_standard",
        calls = {
            { "tool_charges", "surface_heat", 1, true },
            { "quality", "CHEM", 3, 1 },
            { "quality", "SEPARATE", 1, 1 },
            { "quality", "ANALYSIS", 1, 1 },
        },
    },
    -- Pickaxe tools
    {
        id = "pickaxe_list",
        calls = {
            { "tool_any", {
                { id = "pickaxe", count = 1 },
                { id = "bronze_pickaxe", count = 1 },
            } },
        },
    },
    -- Production of mutagenic serums.
    {
        id = "serum_production_standard",
        calls = {
            { "tool_charges", "surface_heat", 1, true },
            { "quality", "CHEM", 3, 1 },
            { "quality", "FINE_DISTILL", 1, 1 },
            { "quality", "CONCENTRATE", 1, 1 },
        },
    },
    -- Crafting or repair of fabric items, includes roughly 10 inches of thread.
    {
        id = "sewing_standard",
        calls = {
            { "component", "filament", 1, true },
            { "quality", "SEW", 1, 1 },
            { "quality", "CUT", 2, 1 },
            { "quality", "FABRIC_CUT", 1, 1 },
        },
    },
    -- crafting or repair of aramid based fabrics (nomex, kevlar). Aramid threads are abrasive and require a stronger needle. they also have special cutting considerations.
    {
        id = "sewing_aramids",
        calls = {
            { "component", "advanced_filament", 1, true },
            { "quality", "SEW", 3, 1 },
            { "quality", "CUT", 2, 1 },
            { "quality", "FABRIC_CUT", 2, 1 },
        },
    },
    -- Crafting or repair of Kevlar/aramid items. This was added in the middle of the tailoring overhaul, i'll be migrating to sewing_aramids
    {
        id = "sewing_kevlar",
        calls = {
            { "component", "filament_durable", 1, true },
            { "quality", "SEW", 2, 1 },
            { "quality", "CUT", 2, 1 },
            { "quality", "FABRIC_CUT", 2, 1 },
        },
    },
    -- Crafting or repair of fabric simple items where exact shape is not important, such as cloaks and blankets, includes roughly 10 inches of thread.
    {
        id = "sewing_simple",
        calls = { { "component", "filament", 1, true }, { "quality", "SEW", 1, 1 }, { "quality", "CUT", 1, 1 } },
    },
    -- Crafting of steel/iron items or installation of vehicle parts, measured in 1 cm segments - assume roughly 360 cm per hour, 10 seconds per # of this quality
    -- Arc welding is about 85% efficient, acetylene welding is about 40% efficient
    {
        id = "welding_standard", name = content.text("Welding tools"),
        calls = {
            { "component_any", {
                { id = "welding_rod_steel", count = 1 },
                { id = "welding_wire_steel", count = 1 },
                { id = "brazing_rod_bronze", count = 1 },
            } },
            { "tool_any", {
                { id = "welder", charges = 20 },
                { id = "welding_kit", charges = 20 },
                { id = "welder_crude", charges = 40 },
                { id = "integrated_welder", charges = 30 },
                { id = "oxy_torch", charges = 1 },
            } },
            { "quality", "GLARE", 1, 1 },
        },
    },
    -- Crafting items made of aluminum alloy or installation of vehicle parts, currently making the same assumption for time/coverage as steel
    -- Arc welding is about 85% efficient, acetylene welding is about 40% efficient
    {
        id = "welding_alloys", name = content.text("Alloy welding tools"),
        calls = {
            { "component_any", {
                { id = "welding_rod_alloy", count = 1 },
                { id = "welding_wire_alloy", count = 1 },
                { id = "brazing_rod_alloy", count = 1 },
            } },
            { "tool_any", {
                { id = "welder", charges = 20 },
                { id = "welding_kit", charges = 20 },
                { id = "welder_crude", charges = 40 },
                { id = "integrated_welder", charges = 30 },
                { id = "oxy_torch", charges = 1 },
            } },
            { "quality", "GLARE", 1, 1 },
        },
    },
    -- Repair of steel/iron items - per 10 cm of weld (100 seconds each), done this way to use 1 chunk of steel per 10 cm
    -- Arc welding is about 85% efficient, acetylene welding is about 40% efficient
    {
        id = "repair_welding_standard",
        calls = {
            { "component_any", {
                { id = "welding_rod_steel", count = 10 },
                { id = "welding_wire_steel", count = 10 },
                { id = "brazing_rod_bronze", count = 10 },
            } },
            { "component", "steel_chunk_any", 1, true },
            { "tool_any", {
                { id = "welder", charges = 200 },
                { id = "welding_kit", charges = 200 },
                { id = "welder_crude", charges = 400 },
                { id = "integrated_welder", charges = 300 },
                { id = "oxy_torch", charges = 10 },
            } },
            { "quality", "GLARE", 1, 1 },
            { "quality", "HAMMER", 2, 1 },
        },
    },
    -- Repair of mild steel items - per 10 cm of weld (100 seconds each), done this way to use 1 chunk of steel per 10 cm
    -- Arc welding is about 85% efficient, acetylene welding is about 40% efficient
    {
        id = "repair_welding_lc_steel",
        calls = {
            { "component_any", {
                { id = "welding_rod_steel", count = 10 },
                { id = "welding_wire_steel", count = 10 },
                { id = "brazing_rod_bronze", count = 10 },
            } },
            { "component", "lc_steel_chunk", 1 },
            { "tool_any", {
                { id = "welder", charges = 200 },
                { id = "welding_kit", charges = 200 },
                { id = "welder_crude", charges = 400 },
                { id = "integrated_welder", charges = 300 },
                { id = "oxy_torch", charges = 10 },
            } },
            { "quality", "GLARE", 1, 1 },
            { "quality", "HAMMER", 2, 1 },
        },
    },
    {
        id = "repair_welding_superalloy",
        calls = {
            { "component_any", {
                { id = "welding_rod_alloy", count = 10 },
                { id = "welding_wire_alloy", count = 10 },
                { id = "brazing_rod_alloy", count = 10 },
            } },
            { "component", "alloy_sheet", 1 },
            { "tool_any", {
                { id = "welder", charges = 200 },
                { id = "welding_kit", charges = 200 },
                { id = "welder_crude", charges = 400 },
                { id = "integrated_welder", charges = 300 },
                { id = "oxy_torch", charges = 10 },
            } },
            { "quality", "GLARE", 1, 1 },
            { "quality", "HAMMER", 2, 1 },
        },
    },
    -- Repair of aluminum items - per 10 cm of weld (100 seconds each), done this way to use 1 chunk of steel per 10 cm
    -- Arc welding is about 85% efficient, acetylene welding is about 40% efficient
    {
        id = "repair_welding_alloys",
        calls = {
            { "component_any", {
                { id = "welding_rod_alloy", count = 10 },
                { id = "welding_wire_alloy", count = 10 },
                { id = "brazing_rod_alloy", count = 10 },
            } },
            { "component", "material_aluminium_ingot", 1 },
            { "tool_any", {
                { id = "welder", charges = 200 },
                { id = "welding_kit", charges = 200 },
                { id = "welder_crude", charges = 400 },
                { id = "integrated_welder", charges = 300 },
                { id = "oxy_torch", charges = 10 },
            } },
            { "quality", "GLARE", 1, 1 },
            { "quality", "HAMMER", 2, 1 },
        },
    },
    -- Repair of rebar items - per 10 cm of weld (100 seconds each), done this way to use 1 rebar per 40 cm - you should use new rebar instead of repairing individual rebars
    -- Arc welding is about 85% efficient, acetylene welding is about 40% efficient
    {
        id = "repair_welding_rebar",
        calls = {
            { "component_any", {
                { id = "welding_rod_steel", count = 10 },
                { id = "welding_wire_steel", count = 10 },
                { id = "brazing_rod_bronze", count = 10 },
            } },
            { "component", "rebar", 1 },
            { "tool_any", {
                { id = "welder", charges = 800 },
                { id = "welding_kit", charges = 800 },
                { id = "welder_crude", charges = 1600 },
                { id = "oxy_torch", charges = 40 },
            } },
            { "quality", "GLARE", 1, 1 },
            { "quality", "SAW_M", 2, 1 },
        },
    },
    -- Construction of chainmail items
    {
        id = "chainmail_standard",
        calls = {
            { "tool", "boltcutters", 1 },
            { "tool_any", {
                { id = "cordless_drill", charges = 10 },
                { id = "corded_powerdrill", charges = 10 },
                { id = "drill_press_tool", charges = 5 },
            } },
            { "quality", "HAMMER", 3, 1 },
            { "quality", "ANVIL", 3, 1 },
            { "quality", "WRENCH", 1, 1 },
        },
    },
    -- Soldering metal items
    {
        id = "soldering_standard", name = content.text("Soldering tools"),
        calls = {
            { "component", "solder_wire", 1 },
            { "tool_any", {
                { id = "soldering_iron", charges = 1 },
                { id = "integrated_electrokit", charges = 1 },
                { id = "soldering_iron_portable", charges = 1 },
                { id = "integrated_welder", charges = 1 },
                { id = "small_repairkit", charges = 1 },
                { id = "large_repairkit", charges = 1 },
            } },
        },
    },
    -- Drilling holes in various materials, including steel
    {
        id = "drilling_standard", name = content.text("Drill"),
        calls = {
            { "tool_any", {
                { id = "cordless_drill", charges = 2 },
                { id = "corded_powerdrill", charges = 2 },
                { id = "drill_press_tool", charges = 1 },
                { id = "hand_drill", count = 1 },
            } },
        },
    },
    -- Drilling holes in various materials other than steel
    {
        id = "drilling_light", name = content.text("Light drill"),
        calls = {
            { "tool_any", {
                { id = "cordless_drill", charges = 1 },
                { id = "corded_powerdrill", charges = 1 },
                { id = "drill_press_tool", charges = 1 },
                { id = "hand_drill", count = 1 },
                { id = "makeshift_hand_drill", count = 2 },
            } },
        },
    },
    -- Rate of anesthetic used for a surgery in 1E-2 mL/kg/min.  Autodoc's interface only supports charges of anesthetic_kit, any other requirement will have unexpected results.
    { id = "anesthetic", calls = { { "tool_charges", "anesthetic_kit", 6 } } },
    -- Cutting wires
    {
        id = "cutting_wire_standard", name = content.text("Wire cutters"),
        calls = {
            { "tool_any", {
                { id = "hacksaw", count = 1 },
                { id = "multitool", count = 1 },
                { id = "boltcutters", count = 1 },
                { id = "small_repairkit", count = 1 },
                { id = "large_repairkit", count = 1 },
            } },
        },
    },
    -- tools that can grip harder than just your bare hands.
    {
        id = "pliers_standard", name = content.text("Pliers"),
        calls = {
            { "tool_any", {
                { id = "pliers", count = 1 },
                { id = "big_pliers", count = 1 },
                { id = "pliers_locking", count = 1 },
                { id = "multitool", count = 1 },
                { id = "camping_multitool", count = 1 },
            } },
        },
    },
    -- for winding medium to small springs.
    {
        id = "spring_standard",
        calls = {
            { "component", "qt_wire", 1 },
            { "tool_any", {
                { id = "corded_powerdrill", charges = 5 },
                { id = "cordless_drill", charges = 5 },
                { id = "fake_lathe", charges = 5 },
            } },
            { "tool_any", {
                { id = "stick", count = 1 },
                { id = "bamboo_stalk_dry", count = 1 },
                { id = "bamboo_stalk", count = 1 },
                { id = "small_lc_steel_bar_round", count = 1 },
                { id = "small_mc_steel_bar_round", count = 1 },
                { id = "small_hc_steel_bar_round", count = 1 },
                { id = "small_aluminum_bar_round", count = 1 },
            } },
            { "tool_charges", "pliers_standard", 1, true },
            { "tool_charges", "cutting_wire_standard", 1, true },
            { "quality", "DRILL", 2, 1 },
            { "quality", "FILE", 1, 1 },
        },
    },
    -- mopping
    { id = "mopping_standard", calls = { { "quality", "MOP", 1, 1 } } },
    -- jackhammering
    {
        id = "jackhammering_standard_1_10",
        calls = {
            { "tool_any", {
                { id = "jackhammer", charges = 5 },
                { id = "jackhammer_mining", charges = 5 },
                { id = "elec_jackhammer", charges = 66 },
                { id = "elec_jackhammer_mining", charges = 66 },
            } },
        },
    },
    -- jackhammering
    { id = "jackhammering_standard", calls = { { "tool_charges", "jackhammering_standard_1_10", 10, true } } },
    -- jackhammering
    { id = "jackhammering_standard_2_5", calls = { { "tool_charges", "jackhammering_standard_1_10", 4, true } } },
    -- mining
    {
        id = "mining_standard",
        calls = {
            { "tool_any", {
                { id = "pickaxe_list", charges = 1, requirement = true },
                { id = "jackhammering_standard", charges = 6, requirement = true },
            } },
        },
    },
    -- Tools for casting and work hardening items made from bronze
    {
        id = "bronzesmithing_tools",
        calls = {
            { "tool_any", {
                { id = "crucible", count = 1 },
                { id = "crucible_clay", count = 1 },
            } },
            { "quality", "HAMMER", 2, 1 },
            { "quality", "ANVIL", 2, 1 },
        },
    },
    -- should contain all the ink pens
    {
        id = "ink_standard", name = content.text("Writing implement"),
        calls = {
            { "tool_any", {
                { id = "pen", charges = 1 },
                { id = "black_pen", charges = 1 },
                { id = "blue_pen", charges = 1 },
                { id = "green_pen", charges = 1 },
                { id = "red_pen", charges = 1 },
            } },
        },
    },
    -- Things suitable for drawing or writing something on paper, cardboard, cloth or similar materials.
    {
        id = "drawing_tool",
        calls = {
            { "tool_any", {
                { id = "ink_standard", charges = 1, requirement = true },
                { id = "pencil", charges = 1 },
                { id = "permanent_marker", charges = 1 },
                { id = "survival_marker", charges = 1 },
            } },
        },
    },
    -- Power tools able to make long, straight cuts
    {
        id = "power_saw_long",
        calls = {
            { "tool_any", {
                { id = "tablesaw_tool", charges = 50 },
                { id = "circsaw_off", charges = 100 },
                { id = "bandsaw_tool", charges = 50 },
            } },
        },
    },
    -- Power tools able to make short, precise cuts
    {
        id = "power_saw_short",
        calls = {
            { "tool_any", {
                { id = "mitresaw_tool", charges = 10 },
                { id = "circsaw_off", charges = 20 },
                { id = "bandsaw_tool", charges = 10 },
            } },
        },
    },
    -- Tools for removing concrete
    {
        id = "concrete_removal_standard",
        calls = {
            { "tool_any", {
                { id = "jackhammering_standard_2_5", charges = 7, requirement = true },
                { id = "masonrysaw_off", charges = 200 },
                { id = "electric_masonrysaw_off", charges = 2640 },
                { id = "heavy_masonrysaw_off", charges = 100 },
                { id = "corded_demolition_hammer", charges = 1848 },
            } },
            { "tool_any", {
                { id = "hammer_sledge", count = 1 },
                { id = "hammer_sledge_heavy", count = 1 },
            } },
            { "quality", "HAMMER", 1, 1 },
        },
    },
    -- Tools for removing concrete walls. Smaller masonry saws can be used, but use double power to account for increased usage during deconstruction period.  Demo equipment is preferred.
    {
        id = "concrete_wall_removal_standard",
        calls = {
            { "tool_any", {
                { id = "masonrysaw_off", charges = 200 },
                { id = "electric_masonrysaw_off", charges = 2640 },
                { id = "heavy_masonrysaw_off", charges = 100 },
                { id = "jackhammer_mining", charges = 140 },
                { id = "elec_jackhammer_mining", charges = 1848 },
                { id = "corded_demolition_hammer", charges = 1848 },
            } },
            { "tool_any", {
                { id = "hammer_sledge", count = 1 },
                { id = "hammer_sledge_heavy", count = 1 },
            } },
            { "quality", "HAMMER", 1, 1 },
        },
    },
    -- Tools for removing a wall, floor, or glass mounted in metal
    {
        id = "wall_floor_glass_removal_standard",
        calls = {
            { "tool_charges", "angle_grinder", 200 },
            { "quality", "HAMMER", 2, 1 },
            { "quality", "CHISEL", 2, 1 },
            { "quality", "PRY", 3, 1 },
            { "quality", "DIG", 3, 1 },
        },
    },
    -- Tools for removing a wall, floor, or glass mounted in wood
    -- The farrier's nail_puller can't be used with a hammer, but it probably has enough leverage on its own.
    {
        id = "wood_removal_standard",
        calls = {
            { "tool_any", {
                { id = "claw_bar", count = 1 },
                { id = "nail_puller_bronze", count = 1 },
                { id = "nail_puller", count = 1 },
            } },
            { "quality", "HAMMER", 2, 1 },
            { "quality", "CHISEL", 2, 1 },
            { "quality", "PRY", 1, 1 },
            { "quality", "DIG", 3, 1 },
        },
    },
    -- Tools for removing a linoleum tile
    { id = "linoleum_removal_standard", calls = { { "quality", "HAMMER", 2, 1 }, { "quality", "CHISEL", 2, 1 } } },
    -- Tools for removing road / sidewalk
    {
        id = "road_removal_standard",
        calls = {
            { "tool_any", {
                { id = "pickaxe_list", charges = 1, requirement = true },
                { id = "jackhammering_standard_2_5", charges = 7, requirement = true },
            } },
            { "tool_any", {
                { id = "masonrysaw_off", charges = 100 },
                { id = "electric_masonrysaw_off", charges = 1320 },
            } },
            { "quality", "PRY", 3, 1 },
        },
    },
    -- Tools for removing metal bars / rebar / etc
    {
        id = "metal_removal_standard",
        calls = {
            { "tool_any", {
                { id = "hacksaw", count = 1 },
                { id = "small_repairkit", count = 1 },
                { id = "large_repairkit", count = 1 },
                { id = "angle_grinder", charges = 200 },
                { id = "reciprocating_saw", charges = 200 },
                { id = "exodii_prybar", charges = 200 },
            } },
            { "quality", "SAW_M", 2, 1 },
        },
    },
    -- Tools for removing things like locked metal doors, which won't have easy to access points to place a manual saw
    {
        id = "metal_removal_high_standard",
        calls = {
            { "tool_any", {
                { id = "angle_grinder", charges = 200 },
                { id = "exodii_prybar", charges = 200 },
            } },
            { "quality", "SAW_M", 8, 1 },
        },
    },
    -- Tools for deconstructing items built with mortar or cement
    {
        id = "cement_removal",
        calls = { { "quality", "HAMMER", 2, 1 }, { "quality", "CHISEL", 2, 1 }, { "quality", "PRY", 3, 1 } },
    },
    -- Tools to mark a hard surface.
    {
        id = "marking_hard",
        calls = {
            { "tool_any", {
                { id = "ink_standard", charges = 50, requirement = true },
                { id = "medical_tape", charges = 25 },
                { id = "duct_tape", charges = 25 },
                { id = "permanent_marker", charges = 25 },
                { id = "survival_marker", count = 1 },
                { id = "paint", charges = 1, requirement = true },
            } },
        },
    },
    -- Tools to mark a soft, rough surface.
    {
        id = "marking_soft",
        calls = {
            { "tool_any", {
                { id = "duct_tape", charges = 25 },
                { id = "survival_marker", count = 1 },
                { id = "paint", charges = 1, requirement = true },
            } },
        },
    },
    -- Disposable or reusable gloves.
    {
        id = "ppe_gloves", name = content.text("Protective gloves"),
        calls = {
            { "tool_any", {
                { id = "gloves_medical", count = 1 },
                { id = "gloves_rubber", count = 1 },
                { id = "entry_suit", count = 1 },
                { id = "hazmat_suit", count = 1 },
            } },
        },
    },
    -- Full eye protection, thick or shatterproof. Also includes some masks with appropriate coverage.
    {
        id = "ppe_eyes", name = content.text("Eye protection"),
        calls = {
            { "tool_any", {
                { id = "glass_goggles", count = 1 },
                { id = "survivor_goggles", count = 1 },
                { id = "goggles_ski", count = 1 },
                { id = "glasses_safety", count = 1 },
                { id = "glasses_bal", count = 1 },
                { id = "mask_gas", count = 1 },
                { id = "mask_gas_xs", count = 1 },
                { id = "mask_gas_xl", count = 1 },
                { id = "mask_bunker", count = 1 },
                { id = "goggles_chem", charges = 1 },
                { id = "mask_survivor", charges = 1 },
                { id = "mask_survivorxs", charges = 1 },
                { id = "mask_survivorxl", charges = 1 },
                { id = "mask_hsurvivor", charges = 1 },
                { id = "mask_hsurvivorxl", charges = 1 },
                { id = "mask_hsurvivorxs", charges = 1 },
            } },
        },
    },
    -- Gas protection.
    {
        id = "ppe_gas", name = content.text("Gas protection"),
        calls = {
            { "tool_any", {
                { id = "mask_filter", charges = 2 },
                { id = "mask_gas", charges = 1 },
                { id = "mask_gas_xs", charges = 1 },
                { id = "mask_gas_xl", charges = 1 },
                { id = "mask_gas_half", charges = 1 },
                { id = "mask_bunker", charges = 1 },
                { id = "mask_survivor", charges = 1 },
                { id = "mask_survivorxs", charges = 1 },
                { id = "mask_survivorxl", charges = 1 },
                { id = "mask_hsurvivor", charges = 1 },
                { id = "mask_hsurvivorxl", charges = 1 },
                { id = "mask_hsurvivorxs", charges = 1 },
                { id = "mask_lsurvivor", charges = 1 },
                { id = "mask_lsurvivorxl", charges = 1 },
                { id = "mask_lsurvivorxs", charges = 1 },
            } },
        },
    },
    -- Torso and arm protection, either chemical/flame resistant or easy to remove.
    {
        id = "ppe_skin", name = content.text("Skin protection"),
        calls = {
            { "tool_any", {
                { id = "coat_lab", count = 1 },
                { id = "hazmat_suit", count = 1 },
                { id = "jacket_chef", count = 1 },
                { id = "entry_suit", count = 1 },
                { id = "folding_poncho", count = 1 },
                { id = "coat_rain", count = 1 },
                { id = "bunker_coat", count = 1 },
                { id = "entry_suit_xs", count = 1 },
                { id = "xl_entry_suit", count = 1 },
            } },
        },
    },
    {
        id = "hotcut_any",
        calls = {
            { "tool_any", {
                { id = "hotcut", count = 1 },
                { id = "hotcut_bronze", count = 1 },
            } },
        },
    },
    {
        id = "metalworking_tongs_any",
        calls = {
            { "tool_any", {
                { id = "metalworking_tongs", count = 1 },
                { id = "metalworking_tongs_bronze", count = 1 },
            } },
        },
    },
    {
        id = "metal_file_any",
        calls = {
            { "tool_any", {
                { id = "metal_file", count = 1 },
                { id = "bronze_file", count = 1 },
                { id = "belt_grinder", charges = 25 },
            } },
        },
    },
    -- Something able to do fine cuts, allowing to extract small teeth without damaging them
    -- The comment called for adequate protection. When a way to check for that without writing down and keeping updated a list of anything that can protect the arms in the requirements, add arm protection requirement
    -- Can instead add arm damage risk, mitigated by skill and reduced by armor, when such a thing becomes possible
    { id = "nm_teeth_removal", calls = { { "quality", "CUT_FINE", 2, 1 } } },
    -- Long rope used as a tool, in construction process and so on
    {
        id = "tool_rope_long",
        calls = {
            { "tool_any", {
                { id = "rope_30", count = 1 },
                { id = "rope_makeshift_30", count = 1 },
                { id = "vine_30", count = 1 },
                { id = "grapnel", count = 1 },
                { id = "chain", count = 1 },
                { id = "hd_tow_cable", count = 1 },
            } },
        },
    },
    {
        id = "rivet_setting",
        calls = {
            { "component", "rivets", 1 },
            { "quality", "ANVIL", 3, 1 },
            { "quality", "HAMMER", 3, 1 },
            { "quality", "DRILL", 3, 1 },
        },
    },
    {
        id = "rivet_replacement",
        calls = {
            { "component", "rivets", 1 },
            { "quality", "ANVIL", 3, 1 },
            { "quality", "HAMMER", 3, 1 },
            { "quality", "FILE", 2, 1 },
        },
    },
    -- Heat-resistant medium and large containers suitable for quenching heated metal
    {
        id = "quench_tank_any",
        calls = {
            { "tool_any", {
                { id = "metal_tank", count = 1 },
                { id = "metal_tank_66l", count = 1 },
                { id = "metal_tank_large", count = 1 },
                { id = "30gal_drum", count = 1 },
                { id = "55gal_drum", count = 1 },
                { id = "30gal_drum_aluminum", count = 1 },
                { id = "55gal_drum_aluminum", count = 1 },
                { id = "clay_watercont", count = 1 },
                { id = "clay_watercont_no_lid", count = 1 },
                { id = "pot_canning_clay", count = 1 },
                { id = "pot_canning", count = 1 },
                { id = "clay_hydria", count = 1 },
                { id = "stock_pot", count = 1 },
                { id = "dutch_oven", count = 1 },
                { id = "bucket", count = 1 },
            } },
        },
    },
    -- Quenching hot metal items
    {
        id = "quench",
        calls = {
            { "tool_any", {
                { id = "water", charges = 1 },
                { id = "water_clean", charges = 1 },
            } },
            { "tool_charges", "quench_tank_any", 1, true },
        },
    },
    {
        id = "smelting_standard",
        calls = {
            { "tool_any", {
                { id = "forge", charges = 1 },
                { id = "oxy_torch", charges = 1 },
            } },
            { "tool_any", {
                { id = "crucible", count = 1 },
                { id = "crucible_clay", count = 1 },
            } },
            { "tool_any", {
                { id = "metalworking_tongs", count = 1 },
                { id = "metalworking_tongs_bronze", count = 1 },
            } },
            { "tool", "casting_mold", 1 },
        },
    },
    -- requirements/uncraft.json
    -- Result of disassembling books, magazines and similar items
    { id = "uncraft_book", calls = { { "component", "paper", 1 } } },
    -- requirements/vehicle.json
    -- Compatible with legacy flag TOOL_WRENCH or when installing wheels
    {
        id = "vehicle_fasten",
        calls = {
            { "tool_any", {
                { id = "lug_wrench", count = 1 },
                { id = "wrench_large", count = 1 },
                { id = "cordless_impact_wrench", charges = 100 },
            } },
        },
    },
    -- Compatible with legacy flag TOOL_WRENCH or when doing jobs with quality 1 wrenching
    { id = "vehicle_wrench_1", calls = { { "quality", "WRENCH", 1, 1 } } },
    -- Compatible with legacy flag TOOL_WRENCH or when doing jobs with quality 2 wrenching
    { id = "vehicle_wrench_2", calls = { { "quality", "WRENCH", 2, 1 } } },
    -- Compatible with legacy flag NAILABLE
    { id = "vehicle_nail_install", calls = { { "component", "nail", 20 }, { "quality", "HAMMER", 2, 1 } } },
    -- represents riveting and/or bolting plates together as a supplement for welding
    {
        id = "vehicle_bolt_install",
        calls = { { "component", "nuts_bolts", 20 }, { "quality", "WRENCH", 2, 1 }, { "quality", "DRILL", 2, 1 } },
    },
    -- for simple installs that only require tightening bolts
    { id = "vehicle_bolt_install_simple", calls = { { "component", "nuts_bolts", 4 }, { "quality", "WRENCH", 1, 1 } } },
    -- Compatible with legacy flag NAILABLE
    { id = "vehicle_nail_removal", calls = { { "quality", "PRY", 1, 1 } } },
    -- Compatible with legacy flag TOOL_SCREWDRIVER
    { id = "vehicle_screw", calls = { { "quality", "SCREW", 1, 1 } } },
    -- Counterpart to welding_* installation requirements
    { id = "vehicle_weld_removal", calls = { { "quality", "SAW_M", 2, 1 } } },
    -- Used for parts that can't be cut with hand tools
    { id = "vehicle_weld_removal_cut_resistant", calls = { { "quality", "SAW_M", 3, 1 } } },
    -- Materials used for repairing alternators and general electronics
    { id = "vehicle_repair_electronics", calls = { { "component", "scrap", 1 }, { "component", "cable", 3 } } },
    -- recipes/basecamps/components.json
    -- Big tent or couple of small tents, used in basecamp construction.
    {
        id = "large_tent_equivalent",
        calls = {
            { "component_any", {
                { id = "large_tent_kit", count = 1 },
                { id = "broketent", count = 4 },
                { id = "tent_kit", count = 3 },
                { id = "shelter_kit", count = 4 },
            } },
        },
    },
}
