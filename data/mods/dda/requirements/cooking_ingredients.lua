return {
    -- More expensive wines.
    {
        id = "worthy_wine",
        calls = {
            { "component_any", {
                { id = "bristol_sherry", count = 1 },
                { id = "madeira", count = 1 },
                { id = "sherry", count = 1 },
                { id = "wine_cabernet", count = 1 },
                { id = "wine_chardonnay", count = 1 },
                { id = "wine_marsala", count = 1 },
                { id = "wine_noir", count = 1 },
                { id = "wine_riesling", count = 1 },
                { id = "wine_vermouth", count = 1 },
            } },
        },
    },
    -- Hard liquor and ethanol - Must be diluted. Added for ease of use
    {
        id = "hard_liquor_chem",
        calls = {
            { "component_any", {
                { id = "hard_liquor", count = 7, requirement = true },
                { id = "chem_ethanol", count = 125 },
            } },
        },
    },
    -- Hard liquor, ethanol, and denaturalized alcohol - Do not use in comestibles
    {
        id = "hard_liquor_toxic",
        calls = {
            { "component_any", {
                { id = "hard_liquor_chem", count = 1, requirement = true },
                { id = "denat_alcohol", count = 125 },
            } },
        },
    },
    -- Anything you might consider offal or intestines.
    {
        id = "meat_offal",
        calls = {
            { "component_any", {
                { id = "meat_heart", count = 4, requirement = true },
                { id = "meat_lung", count = 4, requirement = true },
                { id = "meat_liver", count = 4, requirement = true },
                { id = "meat_kidney", count = 4, requirement = true },
                { id = "sweetbread", count = 4 },
                { id = "human_sweetbread", count = 4 },
                { id = "demihuman_sweetbread", count = 4 },
                { id = "offal", count = 1 },
                { id = "mutant_bug_organs", count = 1 },
            } },
        },
    },
    -- A whole slab of raw, red meat.  Substitutes pork and beef, but not chicken, in common recipes.
    {
        id = "meat_red_raw_steak",
        calls = {
            { "component_any", {
                { id = "meat", count = 1 },
                { id = "mutant_meat", count = 1 },
                { id = "human_flesh", count = 1 },
                { id = "mutant_human_flesh", count = 1 },
                { id = "demihuman_flesh", count = 1 },
            } },
        },
    },
    -- An unbroken slab of raw meat including poultry.  For when scraps aren't good enough.
    {
        id = "meat_raw_steak",
        calls = {
            { "component_any", {
                { id = "meat_red_raw_steak", count = 1, requirement = true },
                { id = "poultry", count = 1 },
            } },
        },
    },
    -- Anything you might consider raw, unpreserved 'red' meat that can begin the curing process.  About 250mL of meat.
    {
        id = "meat_red_raw_curable",
        calls = {
            { "component_any", {
                { id = "meat_red_raw_steak", count = 1, requirement = true },
                { id = "meat_scrap", count = 10 },
                { id = "human_meat_scrap", count = 10 },
                { id = "demihuman_meat_scrap", count = 10 },
                { id = "mutant_meat_scrap", count = 10 },
                { id = "porkbelly", count = 1 },
            } },
        },
    },
    -- Anything you might consider raw, unpreserved 'red' meat.  Washed cured meat can be cooked normally, but cannot be cured again.  About 250mL of meat.
    {
        id = "meat_red_raw",
        calls = {
            { "component_any", {
                { id = "meat_red_raw_curable", count = 1, requirement = true },
                { id = "washed_cured_meat", count = 1 },
            } },
        },
    },
    -- Anything you might consider raw 'red' meat.  About 250mL of meat.
    {
        id = "meat_red",
        calls = {
            { "component_any", {
                { id = "meat_red_raw", count = 1, requirement = true },
                { id = "rehydrated_meat", count = 1 },
                { id = "meat_canned", count = 1 },
            } },
        },
    },
    -- Anything you might consider raw lung.  About 250mL of lungs.
    {
        id = "meat_lung",
        calls = {
            { "component_any", {
                { id = "lung", count = 1 },
                { id = "human_lung", count = 1 },
                { id = "demihuman_lung", count = 1 },
                { id = "mutant_bug_lungs", count = 1 },
                { id = "mutant_lung", count = 1 },
            } },
        },
    },
    {
        id = "meat_heart",
        calls = {
            { "component_any", {
                { id = "heart", count = 1 },
                { id = "human_heart", count = 1 },
                { id = "demihuman_heart", count = 1 },
                { id = "mutant_heart", count = 1 },
                { id = "mutant_human_heart", count = 1 },
            } },
        },
    },
    {
        id = "meat_liver",
        calls = {
            { "component_any", {
                { id = "liver", count = 1 },
                { id = "human_liver", count = 1 },
                { id = "demihuman_liver", count = 1 },
                { id = "canned_liver", count = 1 },
                { id = "mutant_liver", count = 1 },
            } },
        },
    },
    {
        id = "meat_kidney",
        calls = {
            { "component_any", {
                { id = "kidney", count = 1 },
                { id = "human_kidney", count = 1 },
                { id = "demihuman_kidney", count = 1 },
                { id = "mutant_kidney", count = 1 },
            } },
        },
    },
    -- Anything resembling brains and other nervous tissue.
    {
        id = "meat_brain",
        calls = {
            { "component_any", {
                { id = "brain", count = 1 },
                { id = "human_brain", count = 1 },
                { id = "demihuman_brain", count = 1 },
                { id = "mutant_brain", count = 1 },
            } },
        },
    },
    -- Anything you might consider a raw stomach.  About 500mL of stomachs.
    {
        id = "meat_stomach",
        calls = {
            { "component_any", {
                { id = "meat_stomach_small", count = 2, requirement = true },
                { id = "meat_stomach_large", count = 1, requirement = true },
            } },
        },
    },
    -- Anything you might consider a cooked stomach.  About 500mL of stomachs.
    {
        id = "meat_stomach_cooked",
        calls = {
            { "component_any", {
                { id = "meat_stomach_small", count = 2, requirement = true },
                { id = "meat_stomach_large", count = 1, requirement = true },
            } },
        },
    },
    -- Anything you might consider a boiled stomach.  About 500mL of stomachs.
    {
        id = "meat_stomach_boiled",
        calls = {
            { "component_any", {
                { id = "small_stomach_boiled", count = 2 },
                { id = "stomach_boiled", count = 1 },
                { id = "small_hstomach_boiled", count = 2 },
                { id = "hstomach_boiled", count = 1 },
                { id = "small_demihuman_stomach_boiled", count = 2 },
                { id = "demihuman_stomach_boiled", count = 1 },
            } },
        },
    },
    -- Anything you might consider a small raw stomach.
    {
        id = "meat_stomach_large",
        calls = {
            { "component_any", {
                { id = "stomach_large", count = 1 },
                { id = "hstomach_large", count = 1 },
                { id = "demihuman_stomach_large", count = 1 },
            } },
        },
    },
    -- Anything you might consider a small raw stomach.
    {
        id = "meat_stomach_small",
        calls = {
            { "component_any", {
                { id = "stomach", count = 1 },
                { id = "hstomach", count = 1 },
                { id = "demihuman_stomach", count = 1 },
            } },
        },
    },
    -- multifarious cracklins
    {
        id = "any_cracklins",
        calls = {
            { "component_any", {
                { id = "cracklins", count = 1 },
                { id = "human_cracklins", count = 1 },
                { id = "mutant_cracklins", count = 1 },
                { id = "mutant_human_cracklins", count = 1 },
                { id = "demihuman_cracklins", count = 1 },
            } },
        },
    },
    -- Any type of edible bone marrow.
    {
        id = "edible_bonemarrow",
        calls = {
            { "component_any", {
                { id = "bone_marrow", count = 1 },
                { id = "human_marrow", count = 1 },
                { id = "demihuman_marrow", count = 1 },
                { id = "mutant_marrow", count = 1 },
                { id = "mutant_human_marrow", count = 1 },
            } },
        },
    },
    -- Any type of raw meat except for fish.  About 300-400kcal of meat.
    {
        id = "meat_nofish",
        calls = {
            { "component_any", {
                { id = "meat_red", count = 1, requirement = true },
                { id = "meat_offal", count = 1, requirement = true },
                { id = "can_spam", count = 2 },
                { id = "lunchmeat", count = 2 },
                { id = "can_chicken", count = 1 },
                { id = "poultry_raw_any", count = 2, requirement = true },
            } },
        },
    },
    -- cooked red meat.
    {
        id = "meat_red_cooked",
        calls = {
            { "component_any", {
                { id = "meat_cooked", count = 1 },
                { id = "meat_fatty_cooked", count = 1 },
                { id = "meat_scrap_cooked", count = 10 },
                { id = "mutant_meat_cooked", count = 1 },
                { id = "mutant_meat_scrap_cooked", count = 10 },
                { id = "human_cooked", count = 1 },
                { id = "mutant_human_cooked", count = 1 },
                { id = "demihuman_cooked", count = 1 },
                { id = "meat_pickled", count = 1 },
                { id = "meat_smoked", count = 1 },
                { id = "meat_salted", count = 1 },
                { id = "dry_meat", count = 1 },
                { id = "rehydrated_meat", count = 1 },
                { id = "cooked_cured_meat", count = 1 },
                { id = "jerky", count = 1 },
                { id = "bacon", count = 2 },
                { id = "lunchmeat", count = 2 },
                { id = "bologna", count = 2 },
                { id = "can_spam", count = 2 },
                { id = "fried_spam", count = 2 },
                { id = "meat_canned", count = 1 },
                { id = "meat_aspic", count = 1 },
                { id = "sausage", count = 1 },
                { id = "sausage_cooked", count = 1 },
                { id = "sausage_wasteland", count = 1 },
                { id = "bratwurst_sausage", count = 1 },
                { id = "meat_fried", count = 1 },
            } },
        },
    },
    -- Cooked red meat that fits two portions to a standard vacuum bag.  Excludes canned, dehydrated, and already vacuum-packed meat.
    {
        id = "meat_vacuum_packable",
        calls = {
            { "component_any", {
                { id = "meat_cooked", count = 1 },
                { id = "meat_fatty_cooked", count = 1 },
                { id = "meat_scrap_cooked", count = 10 },
                { id = "mutant_meat_cooked", count = 1 },
                { id = "mutant_meat_scrap_cooked", count = 10 },
                { id = "human_cooked", count = 1 },
                { id = "mutant_human_cooked", count = 1 },
                { id = "demihuman_cooked", count = 1 },
                { id = "meat_pickled", count = 1 },
                { id = "meat_smoked", count = 1 },
                { id = "rehydrated_meat", count = 1 },
                { id = "cooked_cured_meat", count = 1 },
                { id = "meat_fried", count = 1 },
            } },
        },
    },
    -- meat you'd put on a sandwich
    {
        id = "meat_cooked",
        calls = {
            { "component_any", {
                { id = "meat_red_cooked", count = 1, requirement = true },
                { id = "any_cracklins", count = 2, requirement = true },
                { id = "earthworm_dried", count = 10 },
                { id = "can_chicken", count = 1 },
                { id = "fish_cooked", count = 1 },
                { id = "fish_scrap_cooked", count = 10 },
                { id = "fish_smoked", count = 1 },
                { id = "lobster_cooked", count = 1 },
                { id = "lobster_smoked", count = 1 },
                { id = "can_herring", count = 1 },
                { id = "can_salmon", count = 1 },
                { id = "can_tuna", count = 1 },
                { id = "can_sardine", count = 1 },
                { id = "can_clams", count = 1 },
                { id = "salted_fish", count = 1 },
                { id = "fish_canned", count = 1 },
                { id = "fish_pickled", count = 1 },
                { id = "lobster_canned", count = 1 },
                { id = "poultry_cooked", count = 1 },
                { id = "poultry_pepper", count = 1 },
                { id = "poultry_smoked", count = 1 },
            } },
        },
    },
    -- Raw meat that non-cannibals would be unhappy eating.
    {
        id = "human_meat",
        calls = {
            { "component_any", {
                { id = "human_flesh", count = 1 },
                { id = "mutant_human_flesh", count = 1 },
            } },
        },
    },
    -- Cooked meat that non-cannibals would be unhappy eating.
    {
        id = "human_meat_cooked",
        calls = {
            { "component_any", {
                { id = "human_cooked", count = 1 },
                { id = "mutant_human_cooked", count = 1 },
            } },
        },
    },
    {
        id = "meat_soup_ingredients",
        calls = {
            { "component_any", {
                { id = "broth", count = 2 },
                { id = "broth_bone", count = 2 },
                { id = "broth_meat", count = 2 },
            } },
            { "component_any", {
                { id = "veggy_potatolike", count = 1, requirement = true },
                { id = "celery", count = 1 },
                { id = "cabbage", count = 1 },
                { id = "radish_taproot", count = 1 },
                { id = "sauerkraut", count = 1 },
                { id = "powder_eggs", count = 1 },
                { id = "eggs_bird", count = 1, requirement = true },
                { id = "eggs_reptile", count = 1, requirement = true },
                { id = "can_beans", count = 1 },
                { id = "beans_cooked", count = 1 },
                { id = "spaghetti_raw", count = 1 },
                { id = "macaroni_raw", count = 1 },
                { id = "noodles_fast", count = 1 },
                { id = "dry_beans", count = 1 },
                { id = "raw_beans", count = 1 },
                { id = "dry_rice", count = 1 },
                { id = "dry_wild_rice", count = 1 },
                { id = "dandelion_cooked", count = 1 },
                { id = "burdock_cooked", count = 1 },
                { id = "bamboo_cooked", count = 1 },
                { id = "acorns_processed_any", count = 1, requirement = true },
                { id = "dry_lentils", count = 1 },
                { id = "wheat", count = 1 },
                { id = "winter_wheat", count = 1 },
                { id = "buckwheat", count = 1 },
                { id = "barley", count = 1 },
                { id = "oats", count = 1 },
                { id = "oatmeal", count = 1 },
            } },
            { "component_any", {
                { id = "meat_red", count = 1, requirement = true },
                { id = "dry_meat", count = 1 },
                { id = "can_chicken", count = 1 },
                { id = "poultry_raw_any", count = 1, requirement = true },
                { id = "poultry_smoked", count = 1 },
                { id = "dry_poultry", count = 1 },
            } },
        },
    },
    {
        id = "fish_soup_ingredients",
        calls = {
            { "component_any", {
                { id = "broth", count = 2 },
                { id = "broth_bone", count = 2 },
                { id = "broth_meat", count = 2 },
            } },
            { "component_any", {
                { id = "spaghetti_raw", count = 1 },
                { id = "macaroni_raw", count = 1 },
                { id = "noodles_fast", count = 1 },
                { id = "veggy_any", count = 1, requirement = true },
                { id = "sauerkraut", count = 1 },
                { id = "can_corn", count = 1 },
                { id = "hominy", count = 1 },
                { id = "dry_veggy", count = 1 },
                { id = "dry_corn", count = 1 },
                { id = "corn_kernels", count = 1 },
                { id = "con_milk", count = 1 },
                { id = "flatbread", count = 1 },
                { id = "tortilla_corn", count = 1 },
                { id = "bread", count = 1 },
                { id = "cornbread", count = 1 },
                { id = "biscuit", count = 1 },
                { id = "hardtack", count = 1 },
                { id = "wastebread", count = 1 },
                { id = "sourdough_bread", count = 1 },
                { id = "hallula", count = 1 },
                { id = "brioche", count = 1 },
                { id = "flour", count = 2 },
                { id = "cornmeal", count = 2 },
                { id = "milk_powder", count = 1 },
                { id = "crackers", count = 1 },
                { id = "powder_eggs", count = 1 },
                { id = "eggs_bird", count = 1, requirement = true },
                { id = "eggs_reptile", count = 1, requirement = true },
                { id = "dry_beans", count = 1 },
                { id = "raw_beans", count = 1 },
                { id = "dry_lentils", count = 1 },
                { id = "dry_rice", count = 1 },
                { id = "dry_wild_rice", count = 1 },
                { id = "can_beans", count = 1 },
                { id = "beans_cooked", count = 1 },
                { id = "mushroom", count = 1 },
                { id = "dry_mushroom", count = 1 },
                { id = "mushroom_cooked", count = 1 },
                { id = "morel_cooked", count = 1 },
                { id = "acorns_processed_any", count = 1, requirement = true },
                { id = "wheat", count = 1 },
                { id = "winter_wheat", count = 1 },
                { id = "buckwheat", count = 1 },
                { id = "barley", count = 1 },
                { id = "oats", count = 1 },
                { id = "oatmeal", count = 1 },
            } },
            { "component_any", {
                { id = "fish", count = 2 },
                { id = "dry_fish", count = 2 },
                { id = "fish_smoked", count = 2 },
                { id = "fish_pickled", count = 2 },
                { id = "salted_fish", count = 2 },
                { id = "fish_canned", count = 2 },
                { id = "can_salmon", count = 2 },
                { id = "fish_scrap", count = 10 },
                { id = "can_tuna", count = 2 },
            } },
        },
    },
    {
        id = "lobster_stew_ingredients",
        calls = {
            { "component_any", {
                { id = "broth", count = 2 },
                { id = "broth_bone", count = 2 },
            } },
            { "component_any", {
                { id = "spaghetti_raw", count = 1 },
                { id = "macaroni_raw", count = 1 },
                { id = "noodles_fast", count = 1 },
                { id = "veggy_any", count = 1, requirement = true },
                { id = "sauerkraut", count = 1 },
                { id = "can_corn", count = 1 },
                { id = "hominy", count = 1 },
                { id = "dry_veggy", count = 1 },
                { id = "dry_corn", count = 1 },
                { id = "corn_kernels", count = 1 },
                { id = "con_milk", count = 1 },
                { id = "flatbread", count = 1 },
                { id = "tortilla_corn", count = 1 },
                { id = "bread", count = 1 },
                { id = "cornbread", count = 1 },
                { id = "biscuit", count = 1 },
                { id = "hardtack", count = 1 },
                { id = "wastebread", count = 1 },
                { id = "sourdough_bread", count = 1 },
                { id = "brioche", count = 1 },
                { id = "hallula", count = 1 },
                { id = "flour", count = 2 },
                { id = "cornmeal", count = 2 },
                { id = "milk_powder", count = 1 },
                { id = "crackers", count = 1 },
                { id = "powder_eggs", count = 1 },
                { id = "eggs_bird", count = 1, requirement = true },
                { id = "eggs_reptile", count = 1, requirement = true },
                { id = "dry_beans", count = 1 },
                { id = "raw_beans", count = 1 },
                { id = "dry_lentils", count = 1 },
                { id = "dry_rice", count = 1 },
                { id = "dry_wild_rice", count = 1 },
                { id = "can_beans", count = 1 },
                { id = "beans_cooked", count = 1 },
                { id = "mushroom", count = 1 },
                { id = "dry_mushroom", count = 1 },
                { id = "mushroom_cooked", count = 1 },
                { id = "morel_cooked", count = 1 },
                { id = "acorns_processed_any", count = 1, requirement = true },
                { id = "wheat", count = 1 },
                { id = "winter_wheat", count = 1 },
                { id = "buckwheat", count = 1 },
                { id = "barley", count = 1 },
                { id = "oats", count = 1 },
                { id = "oatmeal", count = 1 },
            } },
            { "component_any", {
                { id = "lobster", count = 2 },
                { id = "dry_lobster", count = 2 },
                { id = "lobster_smoked", count = 2 },
                { id = "lobster_canned", count = 2 },
            } },
        },
    },
    {
        id = "woods_soup_ingredients",
        calls = {
            { "component_any", {
                { id = "broth", count = 2 },
                { id = "broth_bone", count = 2 },
                { id = "broth_meat", count = 2 },
                { id = "pine_tea", count = 2 },
            } },
            { "component_any", {
                { id = "meat_nofish", count = 1, requirement = true },
                { id = "poultry_cooked_any", count = 1, requirement = true },
                { id = "bacon", count = 4 },
                { id = "bologna", count = 5 },
                { id = "meat_pickled", count = 1 },
                { id = "dry_meat", count = 1 },
                { id = "jerky", count = 1 },
                { id = "meat_smoked", count = 1 },
                { id = "earthworm_dried", count = 10 },
                { id = "meat_salted", count = 1 },
                { id = "meat_fried", count = 1 },
                { id = "fish", count = 1 },
                { id = "fish_smoked", count = 1 },
                { id = "dry_fish", count = 1 },
                { id = "rehydrated_fish", count = 1 },
                { id = "fish_canned", count = 1 },
                { id = "can_salmon", count = 1 },
                { id = "can_tuna", count = 1 },
                { id = "lobster", count = 1 },
                { id = "dry_lobster", count = 1 },
                { id = "lobster_smoked", count = 1 },
                { id = "lobster_canned", count = 1 },
                { id = "sausage", count = 1 },
                { id = "sausage_cooked", count = 1 },
                { id = "bratwurst_sausage", count = 1 },
            } },
            { "component_any", {
                { id = "veggy_wild", count = 2 },
                { id = "veggy", count = 2 },
                { id = "corn_kernels", count = 2 },
                { id = "rehydrated_veggy", count = 2 },
                { id = "rehydrated_corn_kernels", count = 2 },
                { id = "dry_veggy", count = 2 },
                { id = "dry_corn", count = 2 },
                { id = "dry_beans", count = 2 },
                { id = "can_beans", count = 2 },
                { id = "raw_beans", count = 2 },
                { id = "beans_cooked", count = 2 },
                { id = "dry_lentils", count = 2 },
                { id = "dry_rice", count = 2 },
                { id = "dry_wild_rice", count = 2 },
                { id = "dandelion_cooked", count = 2 },
                { id = "burdock_cooked", count = 2 },
                { id = "bamboo_cooked", count = 2 },
                { id = "mushroom", count = 2 },
                { id = "dry_mushroom", count = 2 },
                { id = "mushroom_cooked", count = 2 },
                { id = "morel_cooked", count = 2 },
                { id = "acorns_processed_any", count = 2, requirement = true },
                { id = "wheat", count = 1 },
                { id = "winter_wheat", count = 1 },
                { id = "buckwheat", count = 1 },
                { id = "barley", count = 1 },
                { id = "oats", count = 1 },
                { id = "oatmeal", count = 1 },
            } },
        },
    },
    {
        id = "woods_soup_ingredients_veggy",
        calls = {
            { "component_any", {
                { id = "broth", count = 1 },
                { id = "broth_bone", count = 1 },
                { id = "broth_meat", count = 1 },
                { id = "pine_tea", count = 1 },
            } },
            { "component_any", {
                { id = "powder_eggs", count = 1 },
                { id = "eggs_bird", count = 1, requirement = true },
                { id = "eggs_reptile", count = 1, requirement = true },
            } },
            { "component_any", {
                { id = "veggy_wild", count = 1 },
                { id = "veggy", count = 1 },
                { id = "rehydrated_veggy", count = 1 },
                { id = "rehydrated_corn_kernels", count = 1 },
                { id = "dry_veggy", count = 1 },
                { id = "dry_corn", count = 1 },
                { id = "dry_beans", count = 1 },
                { id = "can_beans", count = 1 },
                { id = "raw_beans", count = 1 },
                { id = "beans_cooked", count = 1 },
                { id = "dry_lentils", count = 1 },
                { id = "dry_rice", count = 1 },
                { id = "dry_wild_rice", count = 1 },
                { id = "dandelion_cooked", count = 1 },
                { id = "burdock_cooked", count = 1 },
                { id = "bamboo_cooked", count = 1 },
                { id = "mushroom", count = 1 },
                { id = "dry_mushroom", count = 1 },
                { id = "mushroom_cooked", count = 1 },
                { id = "morel_cooked", count = 1 },
                { id = "acorns_processed_any", count = 1, requirement = true },
                { id = "wheat", count = 1 },
                { id = "winter_wheat", count = 1 },
                { id = "buckwheat", count = 1 },
                { id = "barley", count = 1 },
                { id = "oats", count = 1 },
                { id = "oatmeal", count = 1 },
            } },
        },
    },
    -- Any type of raw fat.
    {
        id = "any_fat",
        calls = {
            { "component_any", {
                { id = "edible_fat", count = 1, requirement = true },
                { id = "fat_tainted", count = 1 },
            } },
        },
    },
    -- Any type of edible raw fat.
    {
        id = "edible_fat",
        calls = {
            { "component_any", {
                { id = "fat", count = 1 },
                { id = "mutant_fat", count = 1 },
                { id = "human_fat", count = 1 },
                { id = "mutant_human_fat", count = 1 },
                { id = "demihuman_fat", count = 1 },
            } },
        },
    },
    -- Any type of edible tallow.
    {
        id = "edible_tallow",
        calls = {
            { "component_any", {
                { id = "tallow", count = 1 },
                { id = "mutant_tallow", count = 1 },
                { id = "human_tallow", count = 1 },
                { id = "mutant_human_tallow", count = 1 },
                { id = "demihuman_tallow", count = 1 },
            } },
        },
    },
    -- Any type of tallow.
    {
        id = "any_tallow",
        calls = {
            { "component_any", {
                { id = "edible_tallow", count = 1, requirement = true },
                { id = "tallow_tainted", count = 1 },
            } },
        },
    },
    -- Any type of edible blood.
    {
        id = "edible_blood",
        calls = {
            { "component_any", {
                { id = "animal_blood", count = 1 },
                { id = "mutant_blood", count = 1 },
                { id = "blood", count = 1 },
                { id = "mutant_human_blood", count = 1 },
                { id = "demihuman_blood", count = 1 },
            } },
        },
    },
    -- Any type of blood.
    {
        id = "any_blood",
        calls = {
            { "component_any", {
                { id = "edible_blood", count = 1, requirement = true },
                { id = "blood_tainted", count = 1 },
                { id = "blood_tainted_human", count = 1 },
            } },
        },
    },
    -- For when a recipe calls for either cooking oil or butter, like many baking recipes do.
    {
        id = "any_butter_or_oil",
        calls = {
            { "component_any", {
                { id = "cooking_oil", count = 1 },
                { id = "edible_tallow", count = 1, requirement = true },
                { id = "raw_butter", count = 1 },
                { id = "butter", count = 1 },
                { id = "ghee", count = 1 },
            } },
        },
    },
    -- For when a recipe calls for deep frying, and the food absorbs some oil. Clarified butter or ghee can be used to deep fry, but butter's smoke point is too low without clarification
    {
        id = "fry_oil",
        calls = {
            { "component_any", {
                { id = "cooking_oil", count = 1 },
                { id = "edible_tallow", count = 1, requirement = true },
                { id = "ghee", count = 1 },
            } },
        },
    },
    -- Non-salt seasonings you might add to a dish to flavor it. Should be about a teaspoon, or smallest serving
    {
        id = "seasoning_mild",
        calls = {
            { "component_any", {
                { id = "hot_sauce", count = 1 },
                { id = "pepper", count = 1 },
                { id = "spicebush_berries_smoked", count = 1 },
                { id = "seasoning_salt", count = 1 },
                { id = "seasoning_italian", count = 1 },
                { id = "wild_herbs", count = 1 },
                { id = "soysauce", count = 1 },
                { id = "wild_garlic", count = 1 },
                { id = "garlic_clove", count = 1 },
            } },
        },
    },
    --  Should be about a teaspoon, or smallest serving
    {
        id = "condiment",
        calls = {
            { "component_any", {
                { id = "mayonnaise", count = 1 },
                { id = "mustard", count = 1 },
                { id = "soysauce", count = 1 },
                { id = "hot_sauce", count = 1 },
                { id = "ketchup", count = 1 },
                { id = "barbecue_sauce", count = 1 },
                { id = "honey_mustard", count = 1 },
                { id = "horseradish", count = 1 },
                { id = "sauerkraut", count = 1 },
                { id = "butter", count = 1 },
                { id = "raw_butter", count = 1 },
            } },
        },
    },
    -- Salt-like ingredients that can be used to preserve foods
    {
        id = "salt_preservation",
        calls = {
            { "component_any", {
                { id = "salt_water", count = 1 },
                { id = "saline", count = 1 },
                { id = "salt", count = 1 },
                { id = "soysauce", count = 1 },
                { id = "seasoning_salt", count = 1 },
                { id = "pepper", count = 2 },
                { id = "chem_saltpetre", count = 1 },
                { id = "chem_black_powder", count = 47 },
            } },
        },
    },
    -- Sweet, unprocessed fruit, roughly by mass.
    {
        id = "sweet_fruit_fresh",
        calls = {
            { "component_any", {
                { id = "apple", count = 1 },
                { id = "apricot", count = 1 },
                { id = "banana", count = 1 },
                { id = "blackberries", count = 1 },
                { id = "blueberries", count = 1 },
                { id = "cherries", count = 1 },
                { id = "grapefruit", count = 1 },
                { id = "grapes", count = 1 },
                { id = "guayaba", count = 1 },
                { id = "kiwi", count = 2 },
                { id = "lulo", count = 2 },
                { id = "mango", count = 1 },
                { id = "maracuya", count = 1 },
                { id = "melon_chunks", count = 1 },
                { id = "orange", count = 1 },
                { id = "papaya", count = 1 },
                { id = "peach", count = 1 },
                { id = "pear", count = 1 },
                { id = "pumpkin_cut", count = 1 },
                { id = "pineapple_chunks", count = 1 },
                { id = "plums", count = 1 },
                { id = "pomegranate", count = 1 },
                { id = "raspberries", count = 1 },
                { id = "prickly_pear_fruit", count = 1 },
                { id = "saguaro_fruit", count = 2 },
                { id = "atlas_cloudberry", count = 1 },
                { id = "atlas_lingonberry", count = 1 },
                { id = "atlas_saskatoon", count = 1 },
                { id = "atlas_persimmon", count = 3 },
                { id = "atlas_pawpaw_pulp", count = 1 },
                { id = "rose_hips_cut", count = 1 },
                { id = "wintergreen_berry", count = 4 },
                { id = "mayapple", count = 2 },
                { id = "m_stellatum_berries", count = 2 },
                { id = "strawberries", count = 1 },
                { id = "huckleberries", count = 1 },
                { id = "mulberries", count = 1 },
                { id = "elderberries", count = 1 },
                { id = "nannyberries", count = 1 },
                { id = "tupelo_fruit", count = 1 },
                { id = "hobbleberries", count = 1 },
                { id = "autumn_olive", count = 1 },
                { id = "watermelon_wedge", count = 1 },
            } },
        },
    },
    -- Sweet, unprocessed, roughly by mass.
    { id = "sweet_fruit", calls = { { "component", "sweet_fruit_fresh", 1, true } } },
    -- Similar to sweet_fruit, but allows processed fruit and vegetables that can pretend to be fruit.
    {
        id = "sweet_fruit_like",
        calls = {
            { "component_any", {
                { id = "sweet_fruit", count = 1, requirement = true },
                { id = "lemon", count = 1 },
                { id = "apple_canned", count = 1 },
                { id = "apple_sugar", count = 1 },
                { id = "dry_fruit", count = 1 },
                { id = "atlas_saskatoon_compote", count = 1 },
                { id = "atlas_berry_fruit_leather", count = 1 },
                { id = "can_peach", count = 1 },
                { id = "juice_pulp", count = 2 },
                { id = "atlas_saskatoon_compote", count = 1 },
                { id = "atlas_berry_fruit_leather", count = 1 },
                { id = "rehydrated_fruit", count = 1 },
                { id = "rhubarb", count = 2 },
            } },
        },
    },
    -- Similar to sweet_fruit_like, but removes Juice_pulp to prevent infinte recycling.
    {
        id = "sweet_fruit_like_no_pulp",
        calls = {
            { "component_any", {
                { id = "sweet_fruit", count = 1, requirement = true },
                { id = "lemon", count = 1 },
                { id = "apple_canned", count = 1 },
                { id = "apple_sugar", count = 1 },
                { id = "dry_fruit", count = 1 },
                { id = "atlas_saskatoon_compote", count = 1 },
                { id = "atlas_berry_fruit_leather", count = 1 },
                { id = "can_peach", count = 1 },
                { id = "rehydrated_fruit", count = 1 },
                { id = "rhubarb", count = 2 },
            } },
        },
    },
    -- anything you would consider a leafy green vegetable
    {
        id = "veggy_green",
        calls = {
            { "component_any", {
                { id = "cabbage", count = 1 },
                { id = "cattail_stalk", count = 1 },
                { id = "lettuce", count = 1 },
                { id = "horseradish_greens", count = 1 },
                { id = "raw_dandelion", count = 1 },
                { id = "raw_burdock", count = 1 },
                { id = "rehydrated_veggy", count = 1 },
                { id = "rehydrated_corn_kernels", count = 1 },
                { id = "corn_kernels", count = 1 },
                { id = "veggy", count = 1 },
                { id = "veggy_wild", count = 1 },
                { id = "veggy_salted", count = 1 },
                { id = "spinach", count = 1 },
                { id = "sea_lettuce", count = 1 },
                { id = "bladderwrack", count = 1 },
                { id = "kelp_sugar", count = 1 },
                { id = "brussels_sprout", count = 1 },
                { id = "kale", count = 1 },
                { id = "cauliflower", count = 1 },
            } },
        },
    },
    -- Any edible tuber that can be used like potato
    {
        id = "veggy_potatolike",
        calls = {
            { "component_any", {
                { id = "potato", count = 1 },
                { id = "groundnut_prepared", count = 5 },
            } },
        },
    },
}
