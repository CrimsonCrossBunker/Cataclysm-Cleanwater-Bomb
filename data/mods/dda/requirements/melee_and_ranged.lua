return {
    -- Assembling chainmail rings into finished products, and riveting rings closed, per 1025 g of steel.  It is assumed that each ring used comes with a prepared rivet.  Time needed is 1 hour per unit (most of the time goes into making rings and then chainmail sheets first)
    {
        id = "armor_qt_chainmail_assembling",
        calls = {
            { "component", "qt_link_sheet", 1 },
            { "component", "qt_chain_link", 25 },
            { "tool_any", {
                { id = "boltcutters", count = 1 },
                { id = "toolset", count = 1 },
            } },
            { "quality", "WRENCH", 1, 1 },
        },
    },
    -- Shaping and attaching a chitin plate to something, per 90 g of chitin.  Time needed is 10 minutes per unit.
    {
        id = "armor_chitin",
        calls = {
            { "component", "chitin_piece", 1 },
            { "component", "filament", 1, true },
            { "quality", "CUT", 2, 1 },
            { "quality", "SEW", 1, 1 },
            { "quality", "LEATHER_AWL", 1, 1 },
        },
    },
    -- Shaping and attaching a rigid Kevlar plate to something, per 430 g of rigid Kevlar.  Time needed is 45 minutes per unit.
    {
        id = "armor_kevlar_rigid",
        calls = {
            { "component", "rigid_kevlar_plate", 1 },
            { "component", "glue_strong", 1 },
            { "quality", "CUT", 2, 1 },
        },
    },
    -- Joining Kevlar panels together into something like a Kevlar vest or other armor per 428 g of Kevlar.  Time needed is 45 minutes per unit.
    {
        id = "armor_kevlar_layered",
        calls = {
            { "component", "sheet_kevlar_layered", 1 },
            { "component", "filament_durable", 5, true },
            { "quality", "FABRIC_CUT", 2, 1 },
        },
    },
    -- Attaching a steel plate to some flexible material like cloth or leather, as well as working it into shape needed, per 251 g of steel.  Time needed is 20 minutes per unit.
    {
        id = "armor_steel_plate",
        calls = {
            { "component", "sheet_metal_small", 1 },
            { "component", "filament", 1, true },
            { "quality", "SAW_M", 1, 1 },
            { "quality", "HAMMER", 1, 1 },
            { "quality", "DRILL", 1, 1 },
        },
    },
    -- Coating clothing in vinyl or equivalent, such as Flex Seal analogues.  This version involves melting and adhering flexible plastic.  5 sq cm / 5 grams.
    {
        id = "vinylizing_standard",
        calls = {
            { "component", "plastic_sheet_small", 1 },
            { "component", "glue_strong", 4 },
            { "tool_charges", "surface_heat", 1, true },
        },
    },
    -- Joining multiple sheets of paper together using duct tape, per 19 g of paper.  Time needed is 2 minutes per unit.
    { id = "armor_paper", calls = { { "component", "paper", 5 }, { "component", "duct_tape", 1 } } },
    -- Layering paper sheets, cutting holes in them, laminating them with glue, and connecting multiple of resulting plates with cordage, per 162 g of paper.  Time needed is 50 minutes per unit.
    {
        id = "armor_paper_lamellar",
        calls = {
            { "component", "paper", 50 },
            { "component_any", {
                { id = "glue_strong", count = 4 },
                { id = "glue_weak", count = 1 },
            } },
            { "component", "cordage_short", 2, true },
            { "quality", "CUT", 2, 1 },
        },
    },
    -- Shaping and tying together multiple wood pieces of same size with lots of cordage, per 1463 g of wood.  Time needed is 30 minutes per unit.  Works for lamellar wooden armor as well as for planks tied to limbs.
    {
        id = "armor_wood",
        calls = {
            { "component", "2x4", 1 },
            { "component", "cordage", 2, true },
            { "quality", "SAW_W", 2, 1 },
            { "quality", "CUT", 2, 1 },
        },
    },
    -- A small piece of fabric or leather to strap something firmly to the body.  Stronger than a bit of string.
    {
        id = "strap_small",
        calls = {
            { "component_any", {
                { id = "cotton_patchwork", count = 3 },
                { id = "leather", count = 3 },
                { id = "fur", count = 3 },
                { id = "strap_cotton", count = 1 },
            } },
            { "quality", "SEW", 1, 1 },
            { "quality", "CUT", 2, 1 },
        },
    },
    -- A long piece of fabric or leather to strap something firmly to the body.  Stronger than a bit of string.
    {
        id = "strap_large",
        calls = {
            { "component_any", {
                { id = "cordage_short", count = 1, requirement = true },
                { id = "leather", count = 4 },
                { id = "fur", count = 4 },
                { id = "strap_cotton", count = 1 },
            } },
            { "quality", "SEW", 1, 1 },
            { "quality", "CUT", 2, 1 },
        },
    },
    -- Dyeing cloth items, per 500 ml of dyed cloth.  Use only for fancy clothing, otherwise it's unnecessary.  Takes 720 minutes, this doesn't depend on amount.
    {
        id = "dye_cloth",
        calls = {
            { "component_any", {
                { id = "dye_powder", count = 5 },
                { id = "tanbark", count = 1 },
                { id = "coffee_raw", count = 1 },
                { id = "coffee_raw_kentucky", count = 1 },
                { id = "tea_raw", count = 1 },
                { id = "mustard", count = 48 },
                { id = "acorns", count = 1 },
                { id = "wild_herbs", count = 100 },
                { id = "raw_dandelion", count = 4 },
                { id = "sugar_beet", count = 1 },
                { id = "carrot", count = 12 },
                { id = "carrot_wild", count = 6 },
                { id = "onion", count = 1 },
                { id = "blueberries", count = 1 },
                { id = "strawberries", count = 1 },
                { id = "cranberries", count = 3 },
                { id = "raspberries", count = 1 },
                { id = "huckleberries", count = 1 },
                { id = "mulberries", count = 1 },
                { id = "elderberries", count = 1 },
                { id = "chokeberries", count = 1 },
                { id = "blackberries", count = 1 },
                { id = "cherries", count = 1 },
                { id = "grapes", count = 1 },
                { id = "pomegranate", count = 1 },
                { id = "rose_hips", count = 1 },
                { id = "cabbage", count = 1 },
                { id = "celery", count = 1 },
                { id = "mushroom", count = 1 },
            } },
            { "component_any", {
                { id = "ammonia_liquid", count = 2 },
                { id = "vinegar", count = 16 },
                { id = "ash", count = 10 },
                { id = "tanbark", count = 1 },
                { id = "salt", count = 100 },
                { id = "chem_potassium_alum", count = 100 },
            } },
            { "component_any", {
                { id = "water", count = 3 },
                { id = "water_clean", count = 3 },
            } },
            { "tool_charges", "surface_heat", 5, true },
            { "quality", "COOK", 3, 1 },
        },
    },
    -- All kinds of fasteners for jacket-sized soft objects.
    {
        id = "fastener_large",
        calls = {
            { "component_any", {
                { id = "zipper_long_plastic", count = 1 },
                { id = "button_plastic", count = 9 },
                { id = "touch_fastener", count = 6 },
                { id = "snapfastener_steel", count = 9 },
                { id = "string_6", count = 6 },
                { id = "cordage_6_leather", count = 6 },
            } },
        },
    },
    -- All kinds of fasteners for footwear-sized soft objects, including pockets.
    {
        id = "fastener_small",
        calls = {
            { "component_any", {
                { id = "button_plastic", count = 3 },
                { id = "zipper_short_plastic", count = 1 },
                { id = "snapfastener_steel", count = 3 },
                { id = "touch_fastener", count = 2 },
                { id = "string_6", count = 2 },
                { id = "cordage_6_leather", count = 2 },
            } },
        },
    },
    -- Identical in every way to fastener_small but given string_6 first so that world objects spawn with shoelaces as those are much more common than button or zipper shoes.
    {
        id = "fastener_shoes",
        calls = {
            { "component_any", {
                { id = "string_6", count = 2 },
                { id = "cordage_6_leather", count = 2 },
                { id = "zipper_short_plastic", count = 1 },
                { id = "snapfastener_steel", count = 3 },
                { id = "touch_fastener", count = 2 },
                { id = "button_plastic", count = 3 },
            } },
        },
    },
    -- All kinds of fasteners for strapped-on objects like belts, per single strap.
    {
        id = "clasps",
        calls = {
            { "component_any", {
                { id = "button_plastic", count = 1 },
                { id = "snapfastener_steel", count = 2 },
                { id = "buckle_steel", count = 1 },
                { id = "touch_fastener", count = 2 },
                { id = "string_6", count = 2 },
                { id = "cordage_6_leather", count = 2 },
            } },
        },
    },
    -- Melting and reshaping plastic items through the use of vacuum forming molds, per 70 g of plastic. Usually takes 30 minutes per unit.
    {
        id = "plastic_molding",
        calls = {
            { "component", "polycarbonate_sheet", 1 },
            { "tool_any", {
                { id = "makeshift_vacuum_mold", charges = 4 },
                { id = "vac_mold", charges = 2 },
            } },
            { "tool_charges", "surface_heat", 5, true },
            { "quality", "CUT", 2, 1 },
        },
    },
    -- 35g per unit. Crafting cotton items, adjusted for tailoring rework. 3g+excessive weight of material is wasted, producing patches or scraps. Time needed is usually 30 minutes per unit if hand-stitching. This uses roughly 50 inches of thread to account for waste.
    {
        id = "tailoring_cotton",
        calls = {
            { "component", "sheet_cotton", 1 },
            { "component", "filament", 5, true },
            { "quality", "SEW", 1, 1 },
            { "quality", "FABRIC_CUT", 1, 1 },
        },
    },
    -- Crafting cotton items via knitting, per 1 g of cotton; no material wasted.  Time needed is usually 2 minutes per unit if doing it by hand.
    { id = "tailoring_cotton_knitting", calls = { { "component", "thread", 1 }, { "quality", "KNIT", 1, 1 } } },
    -- 35g per unit. Crafting possibly-patchwork cotton items, adjusted for tailoring rework. Time needed is usually 30 minutes per unit if hand-stitching (most of the time actually needed goes into making a patchwork sheet)
    {
        id = "tailoring_cotton_patchwork",
        calls = {
            { "component_any", {
                { id = "sheet_cotton", count = 1 },
                { id = "sheet_cotton_patchwork", count = 1 },
            } },
            { "component", "filament", 5, true },
            { "quality", "SEW", 1, 1 },
            { "quality", "FABRIC_CUT", 1, 1 },
        },
    },
    -- 35g per unit. Crafting possibly-patchwork cotton items, adjusted for tailoring rework. Time needed is usually 30 minutes per unit if hand-stitching (most of the time actually needed goes into making a patchwork sheet).  Used for simpler items where precision cutting is less important.
    {
        id = "tailoring_cotton_patchwork_simple",
        calls = {
            { "component_any", {
                { id = "sheet_cotton", count = 1 },
                { id = "sheet_cotton_patchwork", count = 1 },
            } },
            { "component", "filament", 5, true },
            { "quality", "SEW", 1, 1 },
            { "quality", "CUT", 1, 1 },
        },
    },
    -- 5g per unit. Crafting possibly-patchwork cotton items, adjusted for tailoring rework. Time needed is usually 15 minutes per unit if hand-stitching.  excessive weight of material is wasted, possibly producing cotton scraps.
    {
        id = "tailoring_cotton_small",
        calls = {
            { "component", "cotton_patchwork", 1 },
            { "component", "filament", 3, true },
            { "quality", "SEW", 1, 1 },
            { "quality", "FABRIC_CUT", 1, 1 },
        },
    },
    -- 5g per unit. Crafting possibly-patchwork cotton items, adjusted for tailoring rework. Time needed is usually 15 minutes per unit if hand-stitching.  excessive weight of material is wasted, possibly producing cotton scraps.  Used for simpler items where precision cutting is less important.
    {
        id = "tailoring_cotton_small_simple",
        calls = {
            { "component", "cotton_patchwork", 1 },
            { "component", "filament", 3, true },
            { "quality", "SEW", 1, 1 },
            { "quality", "CUT", 1, 1 },
        },
    },
    -- 85g per unit. Crafting denim items, adjusted for tailoring rework. 7g+excessive weight of material is wasted, producing patches or scraps. Time needed is usually 40 minutes per unit if hand-stitching. This uses roughly 50 inches of thread to account for waste.
    {
        id = "tailoring_denim",
        calls = {
            { "component", "sheet_denim", 1 },
            { "component", "filament", 5, true },
            { "quality", "SEW", 2, 1 },
            { "quality", "FABRIC_CUT", 1, 1 },
        },
    },
    -- 85g per unit. Crafting possibly-patchwork denim items, adjusted for tailoring rework. Time needed is usually 40 minutes per unit if hand-stitching (most of the time actually needed goes into making a patchwork sheet)
    {
        id = "tailoring_denim_patchwork",
        calls = {
            { "component_any", {
                { id = "sheet_denim", count = 1 },
                { id = "sheet_denim_patchwork", count = 1 },
            } },
            { "component", "filament", 5, true },
            { "quality", "SEW", 2, 1 },
            { "quality", "FABRIC_CUT", 1, 1 },
        },
    },
    -- 14g per unit. Crafting possibly-patchwork denim items, adjusted for tailoring rework. Time needed is usually 20 minutes per unit if hand-stitching.  excessive weight of material is wasted, possibly producing denim scraps.
    {
        id = "tailoring_denim_small",
        calls = {
            { "component", "denim_patch", 1 },
            { "component", "filament", 5, true },
            { "quality", "SEW", 2, 1 },
            { "quality", "FABRIC_CUT", 1, 1 },
        },
    },
    -- 14g per unit. Crafting possibly-patchwork denim items, adjusted for tailoring rework. Time needed is usually 20 minutes per unit if hand-stitching.  excessive weight of material is wasted, possibly producing denim scraps.
    {
        id = "tailoring_denim_small_simple",
        calls = {
            { "component", "denim_patch", 1 },
            { "component", "filament", 5, true },
            { "quality", "SEW", 2, 1 },
            { "quality", "CUT", 1, 1 },
        },
    },
    -- 85g per unit. Crafting canvas items, adjusted for tailoring rework. 7g+excessive weight of material is wasted, producing patches or scraps. Time needed is usually 40 minutes per unit if hand-stitching. This uses roughly 50 inches of thread to account for waste.
    {
        id = "tailoring_canvas",
        calls = {
            { "component", "sheet_canvas", 1 },
            { "component", "filament_canvas", 5, true },
            { "quality", "SEW", 2, 1 },
            { "quality", "FABRIC_CUT", 1, 1 },
        },
    },
    -- 85g per unit. Crafting possibly-patchwork cotton items, adjusted for tailoring rework. Time needed is usually 40 minutes per unit if hand-stitching (most of the time actually needed goes into making a patchwork sheet)
    {
        id = "tailoring_canvas_patchwork",
        calls = {
            { "component_any", {
                { id = "sheet_canvas", count = 1 },
                { id = "sheet_canvas_patchwork", count = 1 },
            } },
            { "component", "filament_canvas", 5, true },
            { "quality", "SEW", 2, 1 },
            { "quality", "FABRIC_CUT", 1, 1 },
        },
    },
    -- 14g per unit. Crafting possibly-patchwork cotton items, adjusted for tailoring rework. Time needed is usually 20 minutes per unit if hand-stitching.  excessive weight of material is wasted, possibly producing canvas scraps.
    {
        id = "tailoring_canvas_small",
        calls = {
            { "component", "canvas_patch", 1 },
            { "component", "filament_canvas", 5, true },
            { "quality", "SEW", 2, 1 },
            { "quality", "FABRIC_CUT", 1, 1 },
        },
    },
    -- 350g per unit. Crafting faux fur items, per 371 g of faux fur with rework; 21 g + excessive weight of material is wasted, producing faux fur patches and scraps.  Time needed is usually 40 minutes per unit if hand-stitching.
    {
        id = "tailoring_faux_fur",
        calls = {
            { "component", "sheet_faux_fur", 1 },
            { "component", "filament", 7, true },
            { "quality", "SEW", 1, 1 },
            { "quality", "FABRIC_CUT", 1, 1 },
            { "quality", "CUT_FINE", 1, 1 },
        },
    },
    -- 350g per unit. Crafting possibly-patchwork faux fur items, per 371 g of faux fur; 21 g + excessive weight of material is wasted, producing faux fur patches and scraps.  Time needed is usually 40 minutes per unit if hand-stitching (most of the time actually needed goes into making a patchwork sheet).
    {
        id = "tailoring_faux_fur_patchwork",
        calls = {
            { "component_any", {
                { id = "sheet_faux_fur", count = 1 },
                { id = "sheet_faux_fur_patchwork", count = 1 },
            } },
            { "component", "filament", 7, true },
            { "quality", "SEW", 1, 1 },
            { "quality", "FABRIC_CUT", 1, 1 },
            { "quality", "CUT_FINE", 1, 1 },
        },
    },
    -- 40g per unit. Crafting possibly-patchwork faux fur items, per 46 g of faux fur; 6 g + excessive weight of material is wasted, producing faux fur scraps.  Time needed is usually 25 minutes per unit if hand-stitching (most of the time actually needed goes into making a patchwork sheet).
    {
        id = "tailoring_faux_fur_small",
        calls = {
            { "component", "faux_fur", 1 },
            { "component", "filament", 4, true },
            { "quality", "SEW", 1, 1 },
            { "quality", "FABRIC_CUT", 1, 1 },
            { "quality", "CUT_FINE", 1, 1 },
        },
    },
    -- 25g per unit. Crafting felt items (not via knitting), per 28 g of felt; 3 g + excessive weight of material is wasted, producing felt patches as byproducts.  Time needed is usually 35 minutes per unit if hand-stitching.
    {
        id = "tailoring_felt",
        calls = {
            { "component", "sheet_felt", 1 },
            { "component", "filament", 5, true },
            { "quality", "SEW", 1, 1 },
            { "quality", "CUT", 2, 1 },
        },
    },
    -- 25g per unit. Crafting possibly-patchwork felt items (not via knitting), per 28 g of felt; 3 g + excessive weight of material is wasted, producing felt patches as byproducts.  Time needed is usually 35 minutes per unit if hand-stitching. (most of the time actually needed goes into making a patchwork sheet)
    {
        id = "tailoring_felt_patchwork",
        calls = {
            { "component_any", {
                { id = "sheet_felt", count = 1 },
                { id = "sheet_felt_patchwork", count = 1 },
            } },
            { "component", "filament", 5, true },
            { "quality", "SEW", 1, 1 },
            { "quality", "FABRIC_CUT", 1, 1 },
        },
    },
    -- 25g per unit. Crafting possibly-patchwork felt items (not via knitting), per 28 g of felt; 3 g + excessive weight of material is wasted, producing felt patches as byproducts.  Time needed is usually 35 minutes per unit if hand-stitching. (most of the time actually needed goes into making a patchwork sheet).  Used for simpler items where precision cutting is less important.
    {
        id = "tailoring_felt_patchwork_simple",
        calls = {
            { "component_any", {
                { id = "sheet_felt", count = 1 },
                { id = "sheet_felt_patchwork", count = 1 },
            } },
            { "component", "filament", 5, true },
            { "quality", "SEW", 1, 1 },
            { "quality", "CUT", 1, 1 },
        },
    },
    -- 3g per unit. Crafting possibly-patchwork felt items (not via knitting), per 3.4 g of felt; .4 g + excessive weight of material is wasted, producing felt scraps as byproducts.  Time needed is usually 15 minutes per unit if hand-stitching.
    {
        id = "tailoring_felt_small",
        calls = {
            { "component", "felt_patch", 1 },
            { "component", "filament", 3, true },
            { "quality", "SEW", 1, 1 },
            { "quality", "FABRIC_CUT", 1, 1 },
        },
    },
    -- 250g per unit. Crafting fur items, per 372 g of fur; 122 g + excessive weight of material is wasted, producing fur patches as byproducts.  Time needed is usually 60 minutes per unit if hand-stitching for extra material processing time.
    {
        id = "tailoring_fur",
        calls = {
            { "component", "tanned_pelt", 1 },
            { "component", "filament", 7, true },
            { "quality", "SEW", 1, 1 },
            { "quality", "FABRIC_CUT", 1, 1 },
            { "quality", "LEATHER_AWL", 1, 1 },
            { "quality", "CUT_FINE", 1, 1 },
        },
    },
    -- 250g per unit. Crafting fur items, per 372 g of fur; 122 g + excessive weight of material is wasted, producing fur patches as byproducts.  Time needed is usually 60 minutes per unit if hand-stitching for extra material processing time.
    {
        id = "tailoring_fur_patchwork",
        calls = {
            { "component_any", {
                { id = "sheet_fur_patchwork", count = 1 },
                { id = "tanned_pelt", count = 1 },
            } },
            { "component", "filament", 7, true },
            { "quality", "SEW", 1, 1 },
            { "quality", "FABRIC_CUT", 1, 1 },
            { "quality", "LEATHER_AWL", 1, 1 },
            { "quality", "CUT_FINE", 1, 1 },
        },
    },
    -- 250g per unit. Crafting fur items, per 372 g of fur; 122 g + excessive weight of material is wasted, producing fur patches as byproducts.  Time needed is usually 60 minutes per unit if hand-stitching for extra material processing time.  Used for simpler items where precision cutting is less important.
    {
        id = "tailoring_fur_patchwork_simple",
        calls = {
            { "component_any", {
                { id = "sheet_fur_patchwork", count = 1 },
                { id = "tanned_pelt", count = 1 },
            } },
            { "component", "filament", 7, true },
            { "quality", "SEW", 1, 1 },
            { "quality", "CUT", 1, 1 },
            { "quality", "LEATHER_AWL", 1, 1 },
        },
    },
    -- 35g per unit. Crafting either small or patchwork fur items, per 46 g of fur; 11 g + excessive weight of material is wasted, producing fur patches as byproducts.  Time needed is usually 15 minutes per unit if hand-stitching.
    {
        id = "tailoring_fur_small",
        calls = {
            { "component", "fur", 1 },
            { "component", "filament", 3, true },
            { "quality", "SEW", 1, 1 },
            { "quality", "FABRIC_CUT", 1, 1 },
            { "quality", "LEATHER_AWL", 1, 1 },
            { "quality", "CUT_FINE", 1, 1 },
        },
    },
    -- Crafting Kevlar items, per 26 g of Kevlar; 6 g + excessive weight of material is wasted, producing Kevlar scraps as byproducts.  Time needed is usually 40 minutes per unit if hand-stitching.
    {
        id = "tailoring_kevlar_fabric",
        calls = {
            { "component_any", {
                { id = "sheet_kevlar", count = 1 },
                { id = "sheet_kevlar_patchwork", count = 1 },
            } },
            { "component", "filament_durable", 6, true },
            { "quality", "SEW", 2, 1 },
            { "quality", "FABRIC_CUT", 2, 1 },
        },
    },
    -- 275g per unit. Crafting leather items, per 296 g of leather; 21 g + excessive weight of material is wasted, producing leather patches as byproducts.  Time needed is usually 60 minutes per unit if hand-stitching.
    {
        id = "tailoring_leather",
        calls = {
            { "component", "tanned_hide", 1 },
            { "component", "filament", 7, true },
            { "quality", "SEW", 1, 1 },
            { "quality", "FABRIC_CUT", 1, 1 },
            { "quality", "LEATHER_AWL", 1, 1 },
        },
    },
    -- 275g per unit. Crafting leather items, per 296 g of leather; 21 g + excessive weight of material is wasted, producing leather patches as byproducts.  Time needed is usually 60 minutes per unit if hand-stitching.
    {
        id = "tailoring_leather_patchwork",
        calls = {
            { "component_any", {
                { id = "sheet_leather", count = 1 },
                { id = "tanned_hide", count = 1 },
                { id = "sheet_leather_patchwork", count = 1 },
            } },
            { "component", "filament", 7, true },
            { "quality", "SEW", 1, 1 },
            { "quality", "FABRIC_CUT", 1, 1 },
            { "quality", "LEATHER_AWL", 1, 1 },
        },
    },
    -- 275g per unit. Crafting leather items, per 296 g of leather; 21 g + excessive weight of material is wasted, producing leather patches as byproducts.  Time needed is usually 60 minutes per unit if hand-stitching.  Used for simpler items where precision cutting is less important.
    {
        id = "tailoring_leather_patchwork_simple",
        calls = {
            { "component_any", {
                { id = "sheet_leather", count = 1 },
                { id = "tanned_hide", count = 1 },
                { id = "sheet_leather_patchwork", count = 1 },
            } },
            { "component", "filament", 7, true },
            { "quality", "SEW", 1, 1 },
            { "quality", "CUT", 1, 1 },
            { "quality", "LEATHER_AWL", 1, 1 },
        },
    },
    -- 35g per unit. Crafting either small or patchwork leather items, per 37 g of leather; 2 g + excessive weight of material is wasted, producing leather patches as byproducts.  Time needed is usually 15 minutes per unit if hand-stitching.
    {
        id = "tailoring_leather_small",
        calls = {
            { "component", "leather", 1 },
            { "component", "filament", 3, true },
            { "quality", "SEW", 1, 1 },
            { "quality", "FABRIC_CUT", 1, 1 },
            { "quality", "LEATHER_AWL", 1, 1 },
        },
    },
    -- 35g per unit. Crafting either small or patchwork leather items, per 37 g of leather; 2 g + excessive weight of material is wasted, producing leather patches as byproducts.  Time needed is usually 15 minutes per unit if hand-stitching. Used for simpler items where precision cutting is less important.
    {
        id = "tailoring_leather_small_simple",
        calls = {
            { "component", "leather", 1 },
            { "component", "filament", 3, true },
            { "quality", "SEW", 1, 1 },
            { "quality", "LEATHER_AWL", 1, 1 },
        },
    },
    -- 30g per unit. Crafting Lycra items, per 33 g of Lycra; 3 g + excessive weight of material is wasted, producing Lycra scraps as byproducts.  Time needed is usually 60 minutes per unit if hand-stitching.
    {
        id = "tailoring_lycra",
        calls = {
            { "component", "sheet_lycra", 1 },
            { "component", "thread_nomex", 5 },
            { "quality", "SEW", 1, 1 },
            { "quality", "FABRIC_CUT", 1, 1 },
        },
    },
    -- 30g per unit. Crafting possibly-patchwork Lycra items, per 33 g of Lycra; 3 g + excessive weight of material is wasted, producing Lycra scraps as byproducts.  Time needed is usually 90 minutes per unit if hand-stitching (most of the time actually needed goes into making a patchwork sheet).
    {
        id = "tailoring_lycra_patchwork",
        calls = {
            { "component_any", {
                { id = "sheet_lycra", count = 1 },
                { id = "sheet_lycra_patchwork", count = 1 },
            } },
            { "component", "thread_nomex", 5 },
            { "quality", "SEW", 1, 1 },
            { "quality", "FABRIC_CUT", 1, 1 },
        },
    },
    -- 4g per unit. Crafting possibly-patchwork Lycra items, per 4.18 g of Lycra; .18 g + excessive weight of material is wasted, producing Lycra scraps as byproducts.  Time needed is usually 30 minutes per unit if hand-stitching.
    {
        id = "tailoring_lycra_small",
        calls = {
            { "component", "lycra_patch", 1 },
            { "component", "thread_nomex", 3 },
            { "quality", "SEW", 1, 1 },
            { "quality", "FABRIC_CUT", 1, 1 },
        },
    },
    -- 25g per unit. Crafting neoprene items, per 26 g of neoprene; 1 g + excessive weight of material is wasted, producing neoprene scraps as byproducts.  Superglue and duct tape will usually be needed for extra waterproofing.  Time needed is usually 60 minutes per unit if hand-stitching.
    {
        id = "tailoring_neoprene",
        calls = {
            { "component", "sheet_neoprene", 1 },
            { "component", "filament", 5, true },
            { "quality", "SEW_CURVED", 1, 1 },
            { "quality", "FABRIC_CUT", 1, 1 },
        },
    },
    -- 25g per unit. Crafting possibly-patchwork neoprene items, per 26 g of neoprene; 1 g + excessive weight of material is wasted, producing neoprene scraps as byproducts.  Superglue and duct tape will usually be needed for extra waterproofing.  Time needed is usually 60 minutes per unit if hand-stitching (most of the time actually needed goes into making a patchwork sheet).
    {
        id = "tailoring_neoprene_patchwork",
        calls = {
            { "component_any", {
                { id = "sheet_neoprene", count = 1 },
                { id = "sheet_neoprene_patchwork", count = 1 },
            } },
            { "component", "filament", 5, true },
            { "quality", "SEW_CURVED", 1, 1 },
            { "quality", "FABRIC_CUT", 1, 1 },
        },
    },
    -- 3g per unit. Crafting possibly-patchwork neoprene items, per 3 g of neoprene; .5 g + excessive weight of material is wasted, producing neoprene scraps as byproducts.  Superglue and duct tape will usually be needed for extra waterproofing.  Time needed is usually 30 minutes per unit if hand-stitching.
    {
        id = "tailoring_neoprene_small",
        calls = {
            { "component", "neoprene", 1 },
            { "component", "filament", 3, true },
            { "quality", "SEW_CURVED", 1, 1 },
            { "quality", "FABRIC_CUT", 1, 1 },
        },
    },
    -- 30g per unit. Crafting Nomex items, per 32 g of Nomex; 2 g + excessive weight of material is wasted, producing Nomex scraps as byproducts.  Time needed is usually 45 minutes per unit if hand-stitching.
    {
        id = "tailoring_nomex",
        calls = {
            { "component", "sheet_nomex", 1 },
            { "component_any", {
                { id = "thread_nomex", count = 5 },
                { id = "thread_kevlar", count = 5 },
            } },
            { "quality", "SEW", 1, 1 },
            { "quality", "FABRIC_CUT", 2, 1 },
        },
    },
    -- 30g per unit. Crafting possibly-patchwork Nomex items, per 32 g of Nomex; 2 g + excessive weight of material is wasted, producing Nomex scraps as byproducts.  Time needed is usually 45 minutes per unit if hand-stitching.
    {
        id = "tailoring_nomex_patchwork",
        calls = {
            { "component_any", {
                { id = "sheet_nomex", count = 1 },
                { id = "sheet_nomex_patchwork", count = 1 },
            } },
            { "component_any", {
                { id = "thread_nomex", count = 5 },
                { id = "thread_kevlar", count = 5 },
            } },
            { "quality", "SEW", 1, 1 },
            { "quality", "FABRIC_CUT", 2, 1 },
        },
    },
    -- 3g per unit. Crafting small Nomex items, per 32 g of Nomex; 1 g + excessive weight of material is wasted, producing Nomex scraps as byproducts.
    {
        id = "tailoring_nomex_small",
        calls = {
            { "component", "nomex", 1 },
            { "component_any", {
                { id = "thread_nomex", count = 3 },
                { id = "thread_kevlar", count = 3 },
            } },
            { "quality", "SEW", 1, 1 },
            { "quality", "FABRIC_CUT", 2, 1 },
        },
    },
    -- 40g per unit. Crafting synthetic fabric items, per 46 g of nylon; 6 g + excessive weight of material is wasted, producing synthetic fabric scraps as byproducts.  Time needed is usually 30 minutes per unit if hand-stitching.
    {
        id = "tailoring_nylon",
        calls = {
            { "component", "sheet_nylon", 1 },
            { "component", "filament", 5, true },
            { "quality", "SEW", 1, 1 },
            { "quality", "FABRIC_CUT", 1, 1 },
        },
    },
    -- 40g per unit. Crafting possibly-patchwork synthetic fabric items, per 46 g of nylon; 6 g + excessive weight of material is wasted, producing synthetic fabric scraps as byproducts.  Time needed is usually 30 minutes per unit if hand-stitching (most of the time actually needed goes into making a patchwork sheet).
    {
        id = "tailoring_nylon_patchwork",
        calls = {
            { "component_any", {
                { id = "sheet_nylon", count = 1 },
                { id = "sheet_nylon_patchwork", count = 1 },
            } },
            { "component", "filament", 5, true },
            { "quality", "SEW", 1, 1 },
            { "quality", "FABRIC_CUT", 1, 1 },
        },
    },
    -- 5g per unit. Crafting possibly-patchwork synthetic fabric items, per 6 g of nylon; 1 g + excessive weight of material is wasted, producing synthetic fabric scraps as byproducts.  Time needed is usually 25 minutes per unit if hand-stitching.
    {
        id = "tailoring_nylon_patchwork_small",
        calls = {
            { "component", "nylon", 1 },
            { "component", "filament", 3, true },
            { "quality", "SEW", 1, 1 },
            { "quality", "FABRIC_CUT", 1, 1 },
        },
    },
    -- Crafting wool items via knitting, per 1 g of wool; no material wasted.  Time needed is usually 2 minutes per unit if doing it by hand.
    { id = "tailoring_wool_knitting", calls = { { "component", "yarn", 1 }, { "quality", "KNIT", 1, 1 } } },
    -- Waterproofing cloth items, per 500 ml of waterproofed cloth.  Takes 360 minutes, doesn't depend on amount.  Duct tape is needed to waterproof seams.
    {
        id = "waterproofing_cloth",
        calls = {
            { "component", "chem_potassium_alum", 50 },
            { "component", "detergent", 10 },
            { "component_any", {
                { id = "water", count = 3 },
                { id = "water_clean", count = 3 },
            } },
            { "component", "duct_tape", 5 },
            { "tool_charges", "water_boiling_heat", 2, true },
            { "quality", "COOK", 3, 1 },
            { "quality", "CUT", 2, 1 },
        },
    },
    -- Making a waterproof layer from plastic sheets duct taped together, per 0.2 m2.
    {
        id = "waterproofing_plastic_sheets",
        calls = {
            { "component", "plastic_sheet_small", 1 },
            { "component", "duct_tape", 5 },
            { "quality", "CUT", 1, 1 },
        },
    },
    -- Enough to make one tanned hide/pelt
    {
        id = "tanning_agent",
        calls = {
            { "component_any", {
                { id = "tanbark", count = 1 },
                { id = "acorns", count = 2 },
                { id = "hops", count = 2 },
                { id = "pine_bough", count = 6 },
                { id = "meat_brain", count = 3, requirement = true },
            } },
        },
    },
    -- 1 unit of 'sewing_tool' is 1 minute of sewing.
    -- Sewing maching is 84W, 1 charge is 1kj so that's 12s of use. I'm assuming the machine is only running 50% of the time so 24s. 60 / 24 = 2.5 rounded down to 2.
    {
        id = "sewing_tool",
        calls = {
            { "tool_any", {
                { id = "sewing_machine", charges = 2 },
                { id = "needle_bone", count = 1 },
                { id = "needle_wood", count = 1 },
                { id = "needle_steel", count = 1 },
                { id = "sewing_kit", count = 1 },
                { id = "tailors_kit", count = 1 },
            } },
            { "quality", "SEW", 1, 1 },
        },
    },
    -- requirements/toolsets.json
    -- Forming bullets from raw materials.
    {
        id = "bullet_forming",
        calls = {
            { "tool", "press", 1 },
            { "tool_any", {
                { id = "fire", count = 1 },
                { id = "hotplate", charges = 2 },
                { id = "integrated_welder", charges = 2 },
            } },
            { "tool", "tongs", 1 },
            { "tool", "tape_measure", 1 },
            { "tool", "swage", 1 },
            { "tool", "arbor_press", 1 },
            { "tool_any", {
                { id = "gloves_medical", count = 1 },
                { id = "gloves_rubber", count = 1 },
                { id = "entry_suit", count = 1 },
                { id = "hazmat_suit", count = 1 },
            } },
            { "tool_any", {
                { id = "crucible", count = 1 },
                { id = "crucible_clay", count = 1 },
                { id = "iron_pot", count = 1 },
                { id = "pan", count = 1 },
                { id = "pot_makeshift", count = 1 },
                { id = "pressure_cooker", count = 1 },
            } },
        },
    },
    -- Forming of shot from raw materials
    {
        id = "shot_forming",
        calls = {
            { "component", "any_water", 1, true },
            { "tool_any", {
                { id = "crucible", count = 1 },
                { id = "crucible_clay", count = 1 },
                { id = "iron_pot", count = 1 },
                { id = "pan", count = 1 },
                { id = "pot_makeshift", count = 1 },
            } },
            { "tool_any", {
                { id = "ladle", count = 1 },
                { id = "ceramic_mug", count = 1 },
                { id = "ceramic_cup", count = 1 },
                { id = "teapot", count = 1 },
                { id = "clay_teapot", count = 1 },
                { id = "can_food", count = 1 },
            } },
            { "tool_any", {
                { id = "fire", count = 1 },
                { id = "hotplate", charges = 2 },
                { id = "integrated_welder", charges = 2 },
            } },
        },
    },
    -- Gun cleaning
    {
        id = "gun_cleaning",
        calls = {
            { "component_any", {
                { id = "gasoline", count = 125 },
                { id = "diesel", count = 125 },
                { id = "chem_ethanol", count = 125 },
                { id = "chem_methanol", count = 125 },
                { id = "methed_alcohol", count = 125 },
                { id = "denat_alcohol", count = 125 },
                { id = "chem_acetone", count = 1 },
                { id = "chem_chloroform", count = 125 },
                { id = "ether", count = 125 },
                { id = "chem_DMSO", count = 125 },
                { id = "vinegar", count = 8 },
                { id = "ammonia_hydroxide", count = 1 },
                { id = "bleach", count = 1 },
            } },
            { "component_any", {
                { id = "cotton_patchwork", count = 1 },
                { id = "fur", count = 1 },
                { id = "faux_fur", count = 1 },
                { id = "felt_patch", count = 1 },
                { id = "cotton_ball", count = 2 },
            } },
            { "tool_any", {
                { id = "pipe_cleaner", count = 1 },
                { id = "small_repairkit", count = 1 },
                { id = "large_repairkit", count = 1 },
            } },
            { "quality", "SCREW", 1, 1 },
        },
    },
    -- BP requires hot soapy water
    {
        id = "gun_cleaning_bp",
        calls = {
            { "component", "soapy_water", 3 },
            { "component_any", {
                { id = "cotton_patchwork", count = 1 },
                { id = "fur", count = 1 },
                { id = "faux_fur", count = 1 },
                { id = "felt_patch", count = 1 },
                { id = "cotton_ball", count = 2 },
            } },
            { "tool_any", {
                { id = "pipe_cleaner", count = 1 },
                { id = "small_repairkit", count = 1 },
                { id = "large_repairkit", count = 1 },
            } },
            { "tool_charges", "water_boiling_heat", 2, true },
            { "quality", "SCREW", 1, 1 },
        },
    },
    -- Requires a rod/wire and cloth patch or similar item.
    {
        id = "gun_cleaning_quick",
        calls = {
            { "component_any", {
                { id = "cotton_patchwork", count = 1 },
                { id = "fur", count = 1 },
                { id = "faux_fur", count = 1 },
                { id = "felt_patch", count = 1 },
                { id = "cotton_ball", count = 2 },
            } },
            { "tool_any", {
                { id = "pipe_cleaner", count = 1 },
                { id = "small_repairkit", count = 1 },
                { id = "large_repairkit", count = 1 },
            } },
        },
    },
    -- Gun Lubrication
    {
        id = "gun_lubrication",
        calls = {
            { "component_any", {
                { id = "cotton_patchwork", count = 1 },
                { id = "fur", count = 1 },
                { id = "faux_fur", count = 1 },
                { id = "felt_patch", count = 1 },
                { id = "cotton_ball", count = 2 },
            } },
            { "component_any", {
                { id = "lamp_oil", count = 5 },
                { id = "cooking_oil", count = 1 },
                { id = "motor_oil", count = 5 },
            } },
            { "tool_any", {
                { id = "pipe_cleaner", count = 1 },
                { id = "small_repairkit", count = 1 },
                { id = "large_repairkit", count = 1 },
            } },
        },
    },
    -- Firing various clay shapes to make earthenware
    {
        id = "earthenware_firing",
        calls = {
            { "tool_any", {
                { id = "fire", count = 1 },
                { id = "fake_clay_kiln", charges = 1 },
                { id = "kiln", charges = 1 },
            } },
        },
    },
}
