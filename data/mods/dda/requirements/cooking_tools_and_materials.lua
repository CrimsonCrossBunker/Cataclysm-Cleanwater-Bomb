local content = require("ccb").content

return {
    -- Any kind of bones.  May possibly be poisonous to eat, or fragile.
    {
        id = "bone_any",
        calls = {
            { "component_any", {
                { id = "bone_sturdy", count = 1, requirement = true },
                { id = "bone_tainted", count = 1 },
                { id = "skull_human_tainted", count = 1 },
            } },
        },
    },
    -- Any kind of bone meal, edible or not.  May possibly be poisonous to eat.
    {
        id = "bone_meal_any",
        calls = {
            { "component_any", {
                { id = "meal_bone", count = 1 },
                { id = "meal_bone_tainted", count = 1 },
            } },
        },
    },
    -- Any non-poisonous skull, human or not.
    {
        id = "skull_any",
        calls = {
            { "component_any", {
                { id = "skull_tiny", count = 1, requirement = true },
                { id = "skull_small", count = 1, requirement = true },
                { id = "skull_medium", count = 1, requirement = true },
                { id = "skull_large", count = 1, requirement = true },
                { id = "skull_humanlike", count = 1, requirement = true },
                { id = "skull_human", count = 1 },
            } },
        },
    },
    -- Tiny skulls
    {
        id = "skull_tiny",
        calls = {
            { "component_any", {
                { id = "skull_canis_small", count = 1 },
                { id = "skull_feline_small", count = 1 },
                { id = "skull_opossum", count = 1 },
            } },
        },
    },
    -- Small skulls
    {
        id = "skull_small",
        calls = {
            { "component_any", {
                { id = "skull_canis_medium", count = 1 },
                { id = "skull_feline_medium", count = 1 },
                { id = "skull_raccoon", count = 1 },
                { id = "skull_skunk", count = 1 },
                { id = "skull_rabbit", count = 1 },
            } },
        },
    },
    -- Medium skulls
    {
        id = "skull_medium",
        calls = {
            { "component_any", {
                { id = "skull_canis", count = 1 },
                { id = "skull_canis_triclopean", count = 1 },
                { id = "skull_cougar", count = 1 },
                { id = "skull_beaver", count = 1 },
                { id = "skull_beaver_huge", count = 1 },
                { id = "skull_sheep", count = 1 },
            } },
        },
    },
    -- Skulls similar in size to a human skull, but not human or demi-human
    {
        id = "skull_humanlike",
        calls = {
            { "component_any", {
                { id = "skull_bear", count = 1 },
                { id = "skull_pig", count = 1 },
                { id = "skull_goat", count = 1 },
                { id = "skull_cervine", count = 1 },
                { id = "skull_cervine_spideer", count = 1 },
                { id = "skull_llama", count = 1 },
            } },
        },
    },
    -- Skulls that belong to megafauna and large livestock
    {
        id = "skull_large",
        calls = {
            { "component_any", {
                { id = "skull_bovine", count = 1 },
                { id = "skull_equine", count = 1 },
                { id = "skull_moose", count = 1 },
                { id = "skull_moose_tusked", count = 1 },
            } },
        },
    },
    -- Material used for equivalence between one unit of scrap copper and corresponding amount of elemental copper.
    {
        id = "copper_scrap_equivalent",
        calls = {
            { "component_any", {
                { id = "scrap_copper", count = 1 },
                { id = "copper", count = 50 },
            } },
        },
    },
    -- Fibrous plant material for basket weaving or rope making.
    {
        id = "plant_cordage",
        calls = {
            { "component_any", {
                { id = "withered", count = 2 },
                { id = "straw_pile", count = 2 },
                { id = "tanbark", count = 1 },
                { id = "willowbark", count = 1 },
                { id = "birchbark", count = 1 },
            } },
        },
    },
    --  makes 540cm of 10 lbish fishing line with little time spent braiding, thread requires to much work and sinew unglues in water unless threated
    {
        id = "cordage_fishing",
        calls = {
            { "component_any", {
                { id = "string_36", count = 6 },
                { id = "cordage_36", count = 6 },
                { id = "cordage_36_leather", count = 6 },
                { id = "string_6", count = 36 },
                { id = "cordage_6", count = 36 },
                { id = "cordage_6_leather", count = 36 },
                { id = "thread_nomex", count = 108 },
                { id = "thread_kevlar", count = 36 },
            } },
        },
    },
    -- Materials used for tying items, primitive bowstrings, and other uses involving string or makeshift cordage, 36 g/90 cm of cordage per unit.
    {
        id = "cordage",
        calls = {
            { "component_any", {
                { id = "string_36", count = 1 },
                { id = "cordage_36", count = 1 },
                { id = "cordage_36_leather", count = 1 },
                { id = "cordage_short", count = 6, requirement = true },
            } },
        },
    },
    -- Materials used for tying smaller items requiring less string, 6 g/15 cm of cordage per unit.
    {
        id = "cordage_short",
        calls = {
            { "component_any", {
                { id = "string_6", count = 1 },
                { id = "cordage_6", count = 1 },
                { id = "cordage_6_leather", count = 1 },
            } },
        },
    },
    -- Superior materials used for tying items where more durability and/or flexibility are required (like good-quality bowstrings), 36 g/90 cm of string per unit.
    {
        id = "cordage_superior",
        calls = {
            { "component_any", {
                { id = "string_36", count = 1 },
                { id = "cordage_superior_short", count = 6, requirement = true },
            } },
        },
    },
    -- Superior materials used for tying smaller items requiring less string where more durability and/or flexibility are required (like good-quality bowstrings), 6 g/15 cm of string per unit.
    { id = "cordage_superior_short", calls = { { "component", "string_6", 1 } } },
    {
        id = "any_sheet_metal_small",
        calls = {
            { "component_any", {
                { id = "sheet_metal_small", count = 1 },
                { id = "hc_sheet_metal_small", count = 1 },
                { id = "mc_sheet_metal_small", count = 1 },
                { id = "qt_sheet_metal_small", count = 1 },
                { id = "ch_sheet_metal_small", count = 1 },
            } },
        },
    },
    -- Materials required to print one superalloy sheet
    {
        id = "superalloy_forge",
        calls = { { "component", "any_sheet_metal_small", 4, true }, { "component", "nanomaterial", 5 } },
    },
    -- Materials required to apply diamond coating (per 250ml volume)
    {
        id = "cvd_diamond",
        calls = {
            { "component", "plasma", 5 },
            { "component_any", {
                { id = "charcoal", count = 25 },
                { id = "coal_lump", count = 25 },
            } },
        },
    },
    -- Materials required to run one cycle of the furniture autoclave
    {
        id = "autoclave",
        calls = {
            { "component_any", {
                { id = "water", count = 64 },
                { id = "water_clean", count = 64 },
            } },
        },
    },
    -- Materials required to run one cycle of the item version autoclave
    {
        id = "autoclave_item",
        calls = {
            { "component_any", {
                { id = "water", count = 8 },
                { id = "water_clean", count = 8 },
            } },
        },
    },
    -- Materials required by the nanofabricator to create an item (per 250ml volume)
    { id = "nanofabricator", calls = { { "component", "nanomaterial", 5 } } },
    -- Materials used for crafting or repairing clothing or sheeting, etc.
    {
        id = "fabric_standard",
        calls = {
            { "component_any", {
                { id = "cotton_patchwork", count = 8 },
                { id = "sheet_cotton_patchwork", count = 1 },
                { id = "sheet_cotton", count = 1 },
                { id = "sheet_lycra", count = 1 },
                { id = "sheet_lycra_patchwork", count = 1 },
                { id = "lycra_patch", count = 8 },
                { id = "nylon", count = 1 },
                { id = "sheet_nylon_patchwork", count = 1 },
                { id = "sheet_nylon", count = 1 },
                { id = "leather", count = 8 },
                { id = "nomex", count = 8 },
                { id = "sheet_nomex_patchwork", count = 1 },
                { id = "sheet_nomex", count = 1 },
                { id = "neoprene", count = 8 },
                { id = "sheet_neoprene", count = 1 },
                { id = "sheet_neoprene_patchwork", count = 1 },
            } },
        },
    },
    -- Materials used for crafting or repairing clothing or sheeting, etc.
    {
        id = "fabric_standard_small",
        calls = {
            { "component_any", {
                { id = "cotton_patchwork", count = 1 },
                { id = "lycra_patch", count = 1 },
                { id = "nylon", count = 1 },
                { id = "leather", count = 1 },
                { id = "nomex", count = 1 },
                { id = "neoprene", count = 1 },
            } },
        },
    },
    -- Materials used for crafting or repairing woven fabrics
    {
        id = "fabric_standard_permeable",
        calls = {
            { "component_any", {
                { id = "cotton_patchwork", count = 8 },
                { id = "sheet_cotton_patchwork", count = 1 },
                { id = "sheet_cotton", count = 1 },
                { id = "lycra_patch", count = 8 },
                { id = "sheet_lycra_patchwork", count = 1 },
                { id = "sheet_lycra", count = 1 },
                { id = "nylon", count = 8 },
                { id = "sheet_nylon_patchwork", count = 1 },
                { id = "sheet_nylon", count = 1 },
                { id = "nomex", count = 8 },
                { id = "sheet_nomex_patchwork", count = 1 },
                { id = "sheet_nomex", count = 1 },
            } },
        },
    },
    -- Materials used for crafting or repairing woven fabrics
    {
        id = "fabric_standard_permeable_small",
        calls = {
            { "component_any", {
                { id = "cotton_patchwork", count = 1 },
                { id = "lycra_patch", count = 8 },
                { id = "nylon", count = 8 },
                { id = "nomex", count = 8 },
            } },
        },
    },
    -- Materials used for crafting or repairing non-form fitting clothing
    {
        id = "fabric_standard_nostretch",
        calls = {
            { "component_any", {
                { id = "cotton_patchwork", count = 8 },
                { id = "sheet_cotton_patchwork", count = 1 },
                { id = "sheet_cotton", count = 1 },
                { id = "nylon", count = 8 },
                { id = "sheet_nylon_patchwork", count = 1 },
                { id = "sheet_nylon", count = 1 },
                { id = "nomex", count = 8 },
                { id = "sheet_nomex_patchwork", count = 1 },
                { id = "sheet_nomex", count = 1 },
            } },
        },
    },
    -- Materials used for crafting or repairing non-form fitting clothing
    {
        id = "fabric_standard_nostretch_small",
        calls = {
            { "component_any", {
                { id = "cotton_patchwork", count = 1 },
                { id = "nylon", count = 1 },
                { id = "nomex", count = 1 },
            } },
        },
    },
    -- Materials used for crafting felt clothing
    {
        id = "fabric_felt",
        calls = {
            { "component_any", {
                { id = "felt_patch", count = 8 },
                { id = "sheet_felt_patchwork", count = 1 },
                { id = "sheet_felt", count = 1 },
            } },
        },
    },
    -- Materials used for faux fur clothing
    {
        id = "fabric_fauxfur",
        calls = {
            { "component_any", {
                { id = "faux_fur", count = 8 },
                { id = "sheet_faux_fur_patchwork", count = 1 },
                { id = "sheet_faux_fur", count = 1 },
            } },
        },
    },
    -- Materials used for crafting fur clothing
    {
        id = "fabric_fur",
        calls = {
            { "component_any", {
                { id = "fur", count = 8 },
                { id = "sheet_fur_patchwork", count = 1 },
                { id = "tanned_pelt", count = 1 },
            } },
        },
    },
    -- Materials used for crafting fur clothing
    {
        id = "fabric_fur_pelt",
        calls = {
            { "component_any", {
                { id = "fur", count = 8 },
                { id = "sheet_fur_patchwork", count = 1 },
                { id = "tanned_pelt", count = 1 },
            } },
        },
    },
    -- Materials used for crafting leather clothing.
    {
        id = "fabric_leather_hide",
        calls = {
            { "component_any", {
                { id = "leather", count = 8 },
                { id = "sheet_leather_patchwork", count = 1 },
                { id = "tanned_hide", count = 1 },
            } },
        },
    },
    -- Materials used for crafting leather clothing where fur is or should be an option (can be scraped off with a cutting tool for example), when tanned hides/pelts are available it seems to roughly be a 1:8 ratio
    {
        id = "fabric_leather_fur_hide",
        calls = {
            { "component_any", {
                { id = "leather", count = 8 },
                { id = "fur", count = 8 },
                { id = "tanned_hide", count = 1 },
                { id = "tanned_pelt", count = 1 },
                { id = "sheet_leather_patchwork", count = 1 },
                { id = "sheet_fur_patchwork", count = 1 },
            } },
        },
    },
    -- Materials used for crafting Nomex clothing
    {
        id = "fabric_nomex",
        calls = {
            { "component_any", {
                { id = "nomex", count = 8 },
                { id = "sheet_nomex_patchwork", count = 1 },
                { id = "sheet_nomex", count = 1 },
            } },
        },
    },
    -- Materials used for crafting nylon clothing
    {
        id = "fabric_nylon",
        calls = {
            { "component_any", {
                { id = "nylon", count = 8 },
                { id = "sheet_nylon_patchwork", count = 1 },
                { id = "sheet_nylon", count = 1 },
            } },
        },
    },
    -- Materials used for crafting neoprene clothing
    {
        id = "fabric_neoprene",
        calls = {
            { "component_any", {
                { id = "neoprene", count = 8 },
                { id = "sheet_neoprene_patchwork", count = 1 },
                { id = "sheet_neoprene", count = 1 },
            } },
        },
    },
    -- Materials used for crafting lycra clothing
    {
        id = "fabric_lycra",
        calls = {
            { "component_any", {
                { id = "lycra_patch", count = 8 },
                { id = "sheet_lycra", count = 1 },
                { id = "sheet_lycra_patchwork", count = 1 },
            } },
        },
    },
    -- Materials for use when sewing items. 10 inches of thread, sinew, fiber, canvas or yarn, or 12 inches of nomex and kevlar thread per unit.
    {
        id = "filament",
        calls = {
            { "component_any", {
                { id = "thread", count = 1 },
                { id = "sinew", count = 1 },
                { id = "plant_fibre", count = 1 },
                { id = "yarn", count = 1 },
                { id = "thread_canvas", count = 1 },
                { id = "thread_nomex", count = 2 },
                { id = "thread_kevlar", count = 2 },
            } },
        },
    },
    -- each of these equals 12 inches of thread for use when sewing items requiring advanced thread.
    {
        id = "advanced_filament",
        calls = {
            { "component_any", {
                { id = "thread_nomex", count = 2 },
                { id = "thread_kevlar", count = 2 },
                { id = "thread_canvas", count = 2 },
            } },
        },
    },
    -- Materials for use when sewing high end items, restricted to only the aramid threads and canvas thread.  Canvas thread is 2x the length of aramid thread and is reasonably sturdy, but will be double-stitched anyways to be on the safe side.
    {
        id = "filament_durable",
        calls = {
            { "component_any", {
                { id = "thread_kevlar", count = 2 },
                { id = "thread_nomex", count = 2 },
                { id = "thread_canvas", count = 2 },
            } },
        },
    },
    -- Thread for sewing canvas.  Unlike filament_durable it's ok to use a single 10 inch canvas thread for this, but half-length aramid threads are still double.  Kept separate from filament_durable because canvas thread is doubled up for those to alleviate it being a bit weaker than kevlar threading.
    {
        id = "filament_canvas",
        calls = {
            { "component_any", {
                { id = "thread_canvas", count = 1 },
                { id = "thread_nomex", count = 2 },
                { id = "thread_kevlar", count = 2 },
            } },
        },
    },
    -- Materials for glazing pottery
    {
        id = "glazing",
        calls = {
            { "component_any", {
                { id = "any_tallow", count = 1, requirement = true },
                { id = "cooking_oil", count = 8 },
                { id = "wax", count = 1 },
                { id = "lamp_oil", count = 200 },
                { id = "motor_oil", count = 200 },
                { id = "salt_water", count = 5 },
                { id = "ash", count = 5 },
                { id = "tin", count = 50 },
            } },
        },
    },
    -- Materials used for lashing, when choice of makeshift rope or vine is sensible, per 1080 g/9 m of rope
    {
        id = "rope_natural",
        calls = {
            { "component_any", {
                { id = "rope_30", count = 1 },
                { id = "rope_makeshift_30", count = 1 },
                { id = "vine_30", count = 1 },
                { id = "rope_natural_short", count = 5, requirement = true },
            } },
        },
    },
    -- Materials used for lashing, when choice of makeshift rope or vine is sensible, per 1080 g/9 m of rope
    { id = "chain_material", calls = { { "component", "chain", 1 } } },
    -- Materials used for lashing, when choice of makeshift rope is sensible, per 216 g/180 cm of rope.
    {
        id = "rope_natural_short",
        calls = {
            { "component_any", {
                { id = "rope_6", count = 1 },
                { id = "vine_6", count = 1 },
                { id = "rope_makeshift_6", count = 1 },
                { id = "seatbelt", count = 1 },
            } },
        },
    },
    -- Materials used for lashing, when any rope or wire is sensible, per 216 g/180 cm of rope.
    {
        id = "rope_any_short",
        calls = {
            { "component_any", {
                { id = "rope_6", count = 1 },
                { id = "vine_6", count = 1 },
                { id = "rope_makeshift_6", count = 1 },
                { id = "any_wire", count = 1, requirement = true },
            } },
        },
    },
    -- Materials used for lashing, when extra durability and/or flexibility is needed, per 1080 g/9 m of rope.
    {
        id = "rope_superior",
        calls = {
            { "component_any", {
                { id = "rope_30", count = 1 },
                { id = "vine_30", count = 1 },
                { id = "rope_superior_short", count = 5, requirement = true },
            } },
        },
    },
    -- Materials used for lashing, when extra durability and/or flexibility is needed, per 216 g/180 cm of rope.
    {
        id = "rope_superior_short",
        calls = {
            { "component_any", {
                { id = "rope_6", count = 1 },
                { id = "vine_6", count = 1 },
                { id = "seatbelt", count = 1 },
            } },
        },
    },
    -- Materials for when you just need a heavy chunk of metal, like for the makeshift hammer
    {
        id = "steel_chunk_any",
        calls = {
            { "component_any", {
                { id = "steel_chunk", count = 1 },
                { id = "budget_steel_chunk", count = 1 },
                { id = "chunk_cast_iron", count = 1 },
                { id = "lc_steel_chunk", count = 1 },
                { id = "mc_steel_chunk", count = 1 },
                { id = "hc_steel_chunk", count = 1 },
                { id = "ch_steel_chunk", count = 1 },
                { id = "qt_steel_chunk", count = 1 },
            } },
        },
    },
    {
        id = "steel_lump_any",
        calls = {
            { "component_any", {
                { id = "steel_lump", count = 1 },
                { id = "budget_steel_lump", count = 1 },
                { id = "lump_cast_iron", count = 1 },
                { id = "lc_steel_lump", count = 1 },
                { id = "mc_steel_lump", count = 1 },
                { id = "hc_steel_lump", count = 1 },
                { id = "ch_steel_lump", count = 1 },
                { id = "qt_steel_lump", count = 1 },
            } },
        },
    },
    -- Any lump of steel but only lumps of steel
    {
        id = "steel_lump_any_steel",
        calls = {
            { "component_any", {
                { id = "budget_steel_lump", count = 1 },
                { id = "lc_steel_lump", count = 1 },
                { id = "mc_steel_lump", count = 1 },
                { id = "hc_steel_lump", count = 1 },
                { id = "ch_steel_lump", count = 1 },
                { id = "qt_steel_lump", count = 1 },
            } },
        },
    },
    -- Materials for use when forging items from steel
    {
        id = "steel_standard",
        calls = {
            { "component_any", {
                { id = "steel_lump_any", count = 1, requirement = true },
                { id = "steel_chunk_any", count = 4, requirement = true },
            } },
        },
    },
    -- Materials for use in scrap armor
    {
        id = "mixed_steel",
        calls = {
            { "component_any", {
                { id = "scrap", count = 50 },
                { id = "steel_standard", count = 1, requirement = true },
            } },
        },
    },
    -- Materials for use when forging atypically small items from bronze
    { id = "bronze_tiny", calls = { { "component", "scrap_bronze", 1 } } },
    -- Rocks that can be used for knapping.
    {
        id = "rock_flaking_any",
        calls = {
            { "component_any", {
                { id = "rock_flaking", count = 1 },
                { id = "sharp_rock", count = 1 },
                { id = "flint", count = 1 },
            } },
        },
    },
    -- Materials for waterproofing leather and wooden items.
    {
        id = "waterproofing",
        calls = {
            { "component_any", {
                { id = "wax", count = 1 },
                { id = "pine_resin", count = 5 },
            } },
        },
    },
    -- Materials for fletching arrows.
    {
        id = "fletching",
        calls = {
            { "component_any", {
                { id = "feather", count = 10 },
                { id = "duct_tape", count = 40 },
                { id = "cardboard", count = 10 },
                { id = "bag_plastic", count = 1 },
                { id = "bag_plastic_small", count = 4 },
                { id = "bottle_plastic_small", count = 1 },
                { id = "plastic_chunk", count = 1 },
                { id = "aluminum_foil", count = 40 },
                { id = "cash_card", count = 2 },
                { id = "credit_card", count = 2 },
            } },
        },
    },
    -- Materials used for adding weight to weapons and to other items. The materials should be malleable, ductile and dense.
    {
        id = "weights",
        calls = {
            { "component_any", {
                { id = "lead", count = 3 },
                { id = "silver_small", count = 3 },
                { id = "gold_small", count = 3 },
                { id = "platinum_small", count = 3 },
            } },
        },
    },
    -- Materials used for plastic and rubber things.
    { id = "plastics", calls = { { "component", "plastic_chunk", 1 } } },
    -- Materials used for repairing solar panels
    { id = "solar_panel", calls = { { "component", "solar_cell", 3 }, { "component", "cable", 2 } } },
    -- Materials used for advanced solar panels
    { id = "solar_panel_v2", calls = { { "component", "solar_cell_v2", 3 }, { "component", "cable", 2 } } },
    -- Materials used for painting something of any color
    {
        id = "paint", name = content.text("Paint"),
        calls = {
            { "tool_any", {
                { id = "paint_red", charges = 1 },
                { id = "paint_orange", charges = 1 },
                { id = "paint_yellow", charges = 1 },
                { id = "paint_green", charges = 1 },
                { id = "paint_cyan", charges = 1 },
                { id = "paint_blue", charges = 1 },
                { id = "paint_pink", charges = 1 },
                { id = "paint_purple", charges = 1 },
                { id = "paint_white", charges = 1 },
                { id = "paint_gray", charges = 1 },
                { id = "paint_black", charges = 1 },
                { id = "paint_brown", charges = 1 },
            } },
        },
    },
    -- Materials needed to make a pair of rubber shoe soles.
    {
        id = "shoe_rubber",
        calls = {
            { "component_any", {
                { id = "sole_rubber", count = 2 },
                { id = "chunk_rubber", count = 7 },
                { id = "rubber_tire_chunk", count = 2 },
                { id = "rubber_tire_strip", count = 1 },
            } },
        },
    },
    -- Materials needed to repair damage to tires.
    {
        id = "tire_rubber",
        calls = {
            { "component_any", {
                { id = "sole_rubber", count = 1 },
                { id = "chunk_rubber", count = 2 },
                { id = "rubber_tire_chunk", count = 1 },
            } },
        },
    },
    -- Materials used for joining soft, flexible material where regular brittle superglue would be inappropriate.
    { id = "adhesive_rubber", calls = { { "component", "glue_weak", 250 } } },
    -- Materials for use when forging items from steel
    {
        id = "lc_steel_standard",
        calls = {
            { "component_any", {
                { id = "lc_steel_lump", count = 1 },
                { id = "lc_steel_chunk", count = 4 },
            } },
        },
    },
    -- Materials for use when forging items from steel
    {
        id = "mc_steel_standard",
        calls = {
            { "component_any", {
                { id = "mc_steel_lump", count = 1 },
                { id = "mc_steel_chunk", count = 4 },
            } },
        },
    },
    -- Materials for use when forging items from steel
    {
        id = "hc_steel_standard",
        calls = {
            { "component_any", {
                { id = "hc_steel_lump", count = 1 },
                { id = "hc_steel_chunk", count = 4 },
            } },
        },
    },
    -- Materials for use when building out of animal dung
    {
        id = "daub_fill",
        calls = {
            { "component_any", {
                { id = "material_quicklime", count = 4 },
                { id = "material_limestone", count = 4 },
                { id = "clay_lump", count = 4 },
                { id = "feces_manure", count = 2 },
                { id = "feces_dog", count = 2 },
                { id = "feces_cow", count = 1 },
            } },
            { "component_any", {
                { id = "pebble", count = 10 },
                { id = "material_sand", count = 10 },
            } },
        },
    },
    -- High temp resistant clay, either kaolin alone or clay+feldspar
    {
        id = "clay_refractory",
        calls = {
            { "component", "clay_lump", 1 },
            { "component_any", {
                { id = "clay_kaolin", count = 1 },
                { id = "chunk_feldspar", count = 1 },
            } },
        },
    },
    -- Materials for anaerobic digestion
    {
        id = "organic_waste",
        calls = {
            { "component_any", {
                { id = "feces_roach", count = 20 },
                { id = "feces_bird", count = 20 },
                { id = "feces_manure", count = 3 },
                { id = "feces_dog", count = 3 },
                { id = "water_sewage", count = 3 },
                { id = "feces_cow", count = 1 },
            } },
        },
    },
    -- Carbon resources, used for case hardening.
    {
        id = "carbon",
        calls = {
            { "component_any", {
                { id = "charcoal", count = 25 },
                { id = "coal_lump", count = 25 },
            } },
        },
    },
    {
        id = "any_fresh_water",
        calls = {
            { "component_any", {
                { id = "water", count = 1 },
                { id = "water_clean", count = 1 },
            } },
        },
    },
    -- Any kind of water, clean or not.
    {
        id = "any_water",
        calls = {
            { "component_any", {
                { id = "water", count = 1 },
                { id = "water_clean", count = 1 },
                { id = "salt_water", count = 1 },
                { id = "water_sewage", count = 1 },
                { id = "water_murky", count = 1 },
                { id = "water_spring", count = 1 },
                { id = "saline", count = 5 },
            } },
        },
    },
    {
        id = "nails",
        calls = {
            { "component_any", {
                { id = "nail", count = 1 },
                { id = "bronze_nail", count = 1 },
            } },
        },
    },
    -- Both wax types, for when the recipe doesn't really care.
    {
        id = "wax_any",
        calls = {
            { "component_any", {
                { id = "wax", count = 1 },
                { id = "wax_paraffin", count = 1 },
            } },
        },
    },
    -- Any plastic bottle, no matter of it's size.
    {
        id = "plastic_bottles_any",
        calls = {
            { "component_any", {
                { id = "jug_plastic", count = 1 },
                { id = "bottle_twoliter", count = 1 },
                { id = "bottle_plastic", count = 1 },
                { id = "bottle_folding", count = 1 },
                { id = "bottle_bathroom", count = 1 },
                { id = "bottle_plastic_seasoning", count = 1 },
                { id = "bottle_plastic_small", count = 1 },
                { id = "bottle_plastic_seasoning_small", count = 1 },
            } },
        },
    },
    -- Any plastic bottle, four liter of volume in total.
    {
        id = "plastic_bottles_4l",
        calls = {
            { "component_any", {
                { id = "jug_plastic", count = 2 },
                { id = "plastic_bottles_2l", count = 2, requirement = true },
            } },
        },
    },
    -- Any plastic bottle, two liter of volume in total.
    {
        id = "plastic_bottles_2l",
        calls = {
            { "component_any", {
                { id = "bottle_twoliter", count = 1 },
                { id = "plastic_bottles_1l", count = 2, requirement = true },
            } },
        },
    },
    -- Any plastic bottle, one liter of volume in total.
    -- apparently we have no 1 L bottles in the game (yet)
    { id = "plastic_bottles_1l", calls = { { "component", "plastic_bottles_05l", 2, true } } },
    -- Any plastic bottle, 0.5 liter of volume in total.
    {
        id = "plastic_bottles_05l",
        calls = {
            { "component_any", {
                { id = "bottle_plastic", count = 1 },
                { id = "bottle_folding", count = 1 },
                { id = "bottle_bathroom", count = 1 },
                { id = "bottle_plastic_seasoning", count = 1 },
                { id = "bottle_plastic_small", count = 2 },
                { id = "bottle_plastic_seasoning_small", count = 2 },
            } },
        },
    },
    -- For jewelry crafts that require a plain necklace as a base. Anything with a pendent already attached shouldn’t be considered here.
    {
        id = "plain_necklaces",
        calls = {
            { "component_any", {
                { id = "platinum_necklace", count = 1 },
                { id = "gold_necklace", count = 1 },
                { id = "silver_necklace", count = 1 },
                { id = "copper_necklace", count = 1 },
            } },
        },
    },
    -- For jewelry crafts that require gemstones.
    {
        id = "gemstones",
        calls = {
            { "component_any", {
                { id = "diamond", count = 1 },
                { id = "garnet", count = 1 },
                { id = "amethyst", count = 1 },
                { id = "aquamarine", count = 1 },
                { id = "emerald", count = 1 },
                { id = "alexandrite", count = 1 },
                { id = "malachite", count = 1 },
                { id = "pearl", count = 1 },
                { id = "ruby", count = 1 },
                { id = "peridot", count = 1 },
                { id = "sapphire", count = 1 },
                { id = "opal", count = 1 },
                { id = "tourmaline", count = 1 },
                { id = "citrine", count = 1 },
                { id = "blue_topaz", count = 1 },
                { id = "onyx", count = 1 },
            } },
        },
    },
}
