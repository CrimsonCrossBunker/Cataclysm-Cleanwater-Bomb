local content = require("ccb").content

return {
    {
        id = "veggy_any_corn_uncooked",
        calls = {
            { "component_any", {
                { id = "corn", count = 1 },
                { id = "corn_kernels", count = 1 },
                { id = "rehydrated_corn_kernels", count = 1 },
                { id = "can_corn", count = 1 },
            } },
        },
    },
    {
        id = "veggy_any_uncooked",
        calls = {
            { "component_any", {
                { id = "rehydrated_veggy", count = 1 },
                { id = "veggy_any_corn_uncooked", count = 1, requirement = true },
                { id = "veggy_any_fresh_uncooked", count = 1, requirement = true },
            } },
        },
    },
    {
        id = "veggy_any_fresh_uncooked",
        calls = {
            { "component_any", {
                { id = "broccoli", count = 1 },
                { id = "cabbage", count = 1 },
                { id = "carrot", count = 2 },
                { id = "cattail_stalk", count = 1 },
                { id = "plant_stalk", count = 1 },
                { id = "celery", count = 1 },
                { id = "corn_kernels", count = 1 },
                { id = "cucumber", count = 1 },
                { id = "cucumber_cut", count = 1 },
                { id = "gherkin_cut", count = 1 },
                { id = "gherkin", count = 1 },
                { id = "lettuce", count = 1 },
                { id = "onion", count = 1 },
                { id = "plant_sac", count = 1 },
                { id = "potato", count = 1 },
                { id = "pumpkin_cut", count = 1 },
                { id = "radish_taproot", count = 1 },
                { id = "raw_dandelion", count = 1 },
                { id = "raw_burdock", count = 1 },
                { id = "raw_bamboo", count = 1 },
                { id = "rhubarb", count = 1 },
                { id = "sugar_beet", count = 1 },
                { id = "tomato", count = 1 },
                { id = "tomato_cut", count = 1 },
                { id = "bell_pepper", count = 1 },
                { id = "bell_pepper_cut", count = 1 },
                { id = "veggy", count = 1 },
                { id = "veggy_wild", count = 1 },
                { id = "zucchini", count = 1 },
                { id = "zucchini_cut", count = 1 },
                { id = "eggplant_cut", count = 1 },
                { id = "raw_artichoke", count = 1 },
                { id = "artichoke_heart", count = 1 },
                { id = "raw_asparagus", count = 1 },
                { id = "carrot_wild", count = 1 },
                { id = "wild_garlic", count = 2 },
                { id = "brussels_sprout", count = 3 },
                { id = "spinach", count = 1 },
                { id = "japanese_knotweed_stem", count = 1 },
                { id = "any_cauliflower", count = 1, requirement = true },
                { id = "any_kale", count = 1, requirement = true },
                { id = "pea_pods", count = 1 },
                { id = "edamame", count = 3 },
            } },
        },
    },
    {
        id = "veggy_any",
        calls = {
            { "component_any", {
                { id = "fiddlehead_boiled", count = 1 },
                { id = "dandelion_cooked", count = 1 },
                { id = "burdock_cooked", count = 1 },
                { id = "bamboo_cooked", count = 1 },
                { id = "salsify_baked", count = 1 },
                { id = "groundnut_prepared", count = 1 },
                { id = "veggy_any_uncooked", count = 1, requirement = true },
                { id = "veggy_canned", count = 1 },
                { id = "can_edamame", count = 1 },
                { id = "veggy_salted", count = 1 },
            } },
        },
    },
    -- Any form of tomato used in cooking
    {
        id = "any_tomato",
        calls = {
            { "component_any", {
                { id = "tomato", count = 1 },
                { id = "tomato_cut", count = 1 },
                { id = "can_tomato", count = 1 },
            } },
        },
    },
    -- Any form of gherkin cucumber used in cooking
    {
        id = "any_gherkin_cucumber",
        calls = {
            { "component_any", {
                { id = "gherkin", count = 1 },
                { id = "gherkin_cut", count = 1 },
            } },
        },
    },
    -- Any form of eggplant used in cooking
    {
        id = "any_eggplant",
        calls = {
            { "component_any", {
                { id = "eggplant", count = 1 },
                { id = "eggplant_cut", count = 2 },
            } },
        },
    },
    -- Any form of artichoke used in cooking
    {
        id = "any_artichoke",
        calls = {
            { "component_any", {
                { id = "raw_artichoke", count = 1 },
                { id = "artichoke_heart", count = 1 },
            } },
        },
    },
    -- Any form of asparagus used in cooking
    { id = "any_asparagus", calls = { { "component", "raw_asparagus", 1 } } },
    -- Any form of brussels sprout used in cooking
    { id = "any_brussels_sprout", calls = { { "component", "brussels_sprout", 3 } } },
    -- Any form of pea sprout used in cooking
    {
        id = "any_pea",
        calls = {
            { "component_any", {
                { id = "pea_pods", count = 1 },
                { id = "pea", count = 5 },
            } },
        },
    },
    -- Any form of zucchini used in cooking
    {
        id = "any_zucchini",
        calls = {
            { "component_any", {
                { id = "zucchini", count = 1 },
                { id = "zucchini_cut", count = 1 },
            } },
        },
    },
    -- Any form of salad cucumber used in cooking
    {
        id = "any_salad_cucumber",
        calls = {
            { "component_any", {
                { id = "cucumber", count = 1 },
                { id = "cucumber_cut", count = 1 },
            } },
        },
    },
    -- Any form of bell pepper used in cooking
    {
        id = "any_bell_pepper",
        calls = {
            { "component_any", {
                { id = "bell_pepper", count = 1 },
                { id = "bell_pepper_cut", count = 1 },
            } },
        },
    },
    -- Any form of chili pepper used in cooking
    {
        id = "any_chili_pepper",
        calls = {
            { "component_any", {
                { id = "chili_pepper", count = 1 },
                { id = "chili_pepper_cut", count = 1 },
                { id = "rehydrated_chili", count = 1 },
            } },
        },
    },
    -- Any form of cauliflower used in cooking
    {
        id = "any_cauliflower",
        calls = {
            { "component_any", {
                { id = "cauliflower", count = 5 },
                { id = "cauliflower_head", count = 1 },
            } },
        },
    },
    -- Any form of kale used in cooking
    {
        id = "any_kale",
        calls = {
            { "component_any", {
                { id = "kale", count = 5 },
                { id = "kale_head", count = 1 },
            } },
        },
    },
    -- Any acorns processed to remove tannins and are now palatable, either wet or dry
    {
        id = "acorns_processed_any",
        calls = {
            { "component_any", {
                { id = "acorns_cooked", count = 1 },
                { id = "acorn_roasted", count = 1 },
                { id = "acorns_blanched", count = 1 },
            } },
        },
    },
    {
        id = "mushroom_soup_ingredients",
        calls = {
            { "component", "broth", 1 },
            { "component_any", {
                { id = "mushroom", count = 1 },
                { id = "mushroom_cooked", count = 1 },
                { id = "dry_mushroom", count = 1 },
                { id = "morel_cooked", count = 1 },
            } },
            { "component", "flour", 1 },
        },
    },
    {
        id = "broth_ingredients",
        calls = {
            { "component_any", {
                { id = "veggy_any", count = 1, requirement = true },
                { id = "empty_corn_cob", count = 1 },
                { id = "corn", count = 1 },
                { id = "mushroom_cooked", count = 1 },
                { id = "morel_cooked", count = 1 },
                { id = "mushroom", count = 1 },
                { id = "dry_mushroom", count = 1 },
                { id = "kombu", count = 1 },
            } },
            { "component_any", {
                { id = "hot_sauce", count = 1 },
                { id = "seasoning_italian", count = 4 },
                { id = "wild_herbs", count = 8 },
                { id = "seasoning_salt", count = 4 },
                { id = "soysauce", count = 1 },
                { id = "pepper", count = 4 },
                { id = "spicebush_berries_smoked", count = 4 },
                { id = "spicebush_berries", count = 4 },
                { id = "garlic_clove", count = 2 },
                { id = "salt", count = 4 },
            } },
        },
    },
    {
        id = "broth_meat_ingredients",
        calls = {
            { "component_any", {
                { id = "meat_nofish", count = 1, requirement = true },
                { id = "powder_eggs", count = 1 },
                { id = "eggs_bird", count = 1, requirement = true },
                { id = "eggs_reptile", count = 1, requirement = true },
            } },
            { "component_any", {
                { id = "hot_sauce", count = 1 },
                { id = "seasoning_italian", count = 4 },
                { id = "wild_herbs", count = 8 },
                { id = "seasoning_salt", count = 4 },
                { id = "soysauce", count = 1 },
                { id = "pepper", count = 4 },
                { id = "spicebush_berries", count = 4 },
                { id = "spicebush_berries_smoked", count = 4 },
                { id = "garlic_clove", count = 2 },
                { id = "salt", count = 4 },
            } },
        },
    },
    {
        id = "veggy_soup_ingredients",
        calls = {
            { "component", "broth", 1 },
            { "component_any", {
                { id = "spaghetti_raw", count = 1 },
                { id = "macaroni_raw", count = 1 },
                { id = "noodles_fast", count = 1 },
                { id = "celery", count = 1 },
                { id = "veggy_green", count = 1, requirement = true },
                { id = "veggy_potatolike", count = 1, requirement = true },
                { id = "sauerkraut", count = 1 },
                { id = "powder_eggs", count = 1 },
                { id = "eggs_bird", count = 1, requirement = true },
                { id = "eggs_reptile", count = 1, requirement = true },
                { id = "dry_beans", count = 1 },
                { id = "raw_beans", count = 1 },
                { id = "dry_rice", count = 1 },
                { id = "dry_wild_rice", count = 1 },
                { id = "can_beans", count = 1 },
                { id = "beans_cooked", count = 1 },
                { id = "dandelion_cooked", count = 1 },
                { id = "burdock_cooked", count = 1 },
                { id = "bamboo_cooked", count = 1 },
                { id = "acorns_processed_any", count = 1, requirement = true },
                { id = "tofu", count = 1 },
                { id = "dry_tofu", count = 1 },
                { id = "soybean", count = 1 },
                { id = "edamame", count = 3 },
                { id = "dry_soybean", count = 1 },
                { id = "dry_lentils", count = 1 },
            } },
            { "component", "veggy_any", 1, true },
        },
    },
    -- Wash liquor - needs to be concentrated
    {
        id = "wash_liquor",
        calls = {
            { "component_any", {
                { id = "wash_vodka", count = 1 },
                { id = "wash_whiskey", count = 1 },
                { id = "wash_rum", count = 1 },
                { id = "wash_moonshine", count = 1 },
            } },
        },
    },
    -- Technical artifact to support mixed alcohol recipe. See `weak_liquor` comment below for semantics.
    {
        id = "weak_liquor_unmixed",
        calls = {
            { "component_any", {
                { id = "cheap_wine", count = 5, requirement = true },
                { id = "worthy_wine", count = 5, requirement = true },
                { id = "beer", count = 1 },
                { id = "belgian_ale", count = 1 },
                { id = "bristol_sherry", count = 1 },
                { id = "drink_hard_seltzer", count = 1 },
                { id = "european_pilsner", count = 1 },
                { id = "hb_beer", count = 1 },
                { id = "hb_seltzer", count = 1 },
                { id = "imperial_stout", count = 1 },
                { id = "india_pale_ale", count = 1 },
                { id = "mead", count = 1 },
                { id = "hopped_mead", count = 1 },
                { id = "plain_mead", count = 1 },
                { id = "spiced_mead", count = 1 },
                { id = "pale_ale", count = 1 },
                { id = "stout", count = 1 },
            } },
        },
    },
    -- Weak liquor - necessarily comestible and low proof, not necessarily high quality. 250ml
    {
        id = "weak_liquor",
        calls = {
            { "component_any", {
                { id = "weak_liquor_unmixed", count = 1, requirement = true },
                { id = "mixed_alcohol_weak", count = 1 },
            } },
        },
    },
    -- Soda's and such. Anything carbonated that isn't alcoholic or an energy drink.
    {
        id = "soda_pop",
        calls = {
            { "component_any", {
                { id = "cola", count = 1 },
                { id = "creamsoda", count = 1 },
                { id = "crispycran", count = 1 },
                { id = "lemonlime", count = 1 },
                { id = "orangesoda", count = 1 },
                { id = "purple_drink", count = 1 },
                { id = "rootbeer", count = 1 },
                { id = "spezi", count = 1 },
            } },
        },
    },
    -- Group of diet sodas, do not add alcohol, non-diet soda, or energy drinks/things with stim
    {
        id = "soda_pop_diet",
        calls = {
            { "component_any", {
                { id = "zerocola", count = 1 },
                { id = "zeroorange", count = 1 },
                { id = "zerotropical", count = 1 },
            } },
        },
    },
    -- Non-carbonated, sweet fruit based drinks.
    {
        id = "sweet_juice",
        calls = {
            { "component_any", {
                { id = "oj", count = 1 },
                { id = "oj_fresh", count = 1 },
                { id = "lemonade", count = 1 },
                { id = "apple_cider", count = 1 },
                { id = "cranberry_juice", count = 1 },
                { id = "juice", count = 1 },
                { id = "juice_pasteurized", count = 1 },
                { id = "kompot", count = 1 },
            } },
        },
    },
    -- Small can, 250ml.
    {
        id = "small_cans",
        calls = {
            { "component_any", {
                { id = "canister_empty", count = 1 },
                { id = "can_drink", count = 1 },
                { id = "can_food", count = 1 },
            } },
        },
    },
    -- Flour, irrespective of whether it's wheat-free or wheat-full.
    {
        id = "flour_any",
        calls = {
            { "component_any", {
                { id = "flour", count = 1 },
                { id = "flour_wheat_free", count = 1 },
                { id = "bread_flour", count = 1 },
            } },
        },
    },
    {
        id = "tortilla_any",
        calls = {
            { "component_any", {
                { id = "tortilla_corn", count = 1 },
                { id = "tortilla_flour", count = 1 },
            } },
        },
    },
    -- Any bird meat, 1 chunk or 5 scraps
    {
        id = "poultry_raw_any",
        calls = {
            { "component_any", {
                { id = "poultry", count = 1 },
                { id = "poultry_scrap", count = 5 },
            } },
        },
    },
    -- Cooked and ready to eat bird meat, 100ml
    {
        id = "poultry_cooked_any",
        calls = {
            { "component_any", {
                { id = "poultry_cooked", count = 1 },
                { id = "poultry_scrap_cooked", count = 5 },
                { id = "poultry_pepper", count = 1 },
                { id = "poultry_scrap_pepper", count = 5 },
                { id = "poultry_smoked", count = 1 },
                { id = "can_chicken", count = 1 },
            } },
        },
    },
    -- requirements/cooking_tools.json
    -- Heat usable for heating a surface - for example a pot, pan, dutch oven, etc.
    -- Roughly 80% efficiency for a microwave or induction hotplate, 30-40% for gas/kerosene/alcohol/propane/acetylene, 20-25% for hexamine, 15-20% for an oven/charcoal, 50-60% for a regular electric cooker.  18% efficiency for improvised options like the toolkit or an arc welder.
    -- esbit has 40kJ/u, kerosene/gasoline 34 kJ/u, biogas 5kJ/u, propane 25kJ/u, acetylene 50kJ/u, alcohol 20kJ/u. needs 2x total energy of induction.
    -- charcoal/coal 31/u, but it is less efficient than other fossil fuels and is closer to an oven.  I'm treating the smoker as a big charcoal grill as far as efficiency is concerned.
    -- Standards: 1 surface_heat - bake one unit of standard flour, process 2u of butter/oil, 1u of sugar_standard, cook a corn tortilla, process 100g of fruit.  2 surface_heats - cook a scrap of raw meat (30g), process milk in a recipe, apply a unit of 'batter' to a recipe, process 100g of veggy (treat very starchy stuff like potatoes, roots, cattails, as flour).
    -- More Standards: 3 surface_heats: cook oatmeal. 4 surface_heats: cook beans, rice, or lentils, use cooked meat in a recipe, cook one unit of raw organs.  5 surface_heats: cook 1 unit of cornmeal or bread flour. 6u surface_heats: roast nuts, cook a chunk of tofu. 15u surface heat: process a chunk of fat or a unit of blood. 20u: cook a chunk of raw meat (300g)
    -- Note that a lot of food is not cooked to boiling temperature.  As a result most comestibles that used surface_heat have been made clean water only because it is not sufficient to guarantee potability.
    -- Ovens are terrible, this is intentional.  Typical oven uses 3x the wattage of a microwave, and bakes for often over 10x as long as the microwave does.  We cannot account for batch energy savings (multiple things in same oven) nor keeping the oven at temp (many kJ are wasted bringing it up to temp, unlike with a microwave) so efficiency is generously 0.2x that of microwave.
    -- A good way to judge input needed is how many seconds it takes to microwave.  1kW is a good estimate for microwave power usage, and the ratios are relatively consistent between different foodstuffs.
    {
        id = "surface_heat", name = content.text("Heat source"),
        calls = {
            { "tool_any", {
                { id = "hotplate_induction", charges = 25 },
                { id = "microwave", charges = 25 },
                { id = "hotplate", charges = 35 },
                { id = "multi_cooker", charges = 35 },
                { id = "char_smoker", charges = 4 },
                { id = "charcoal_cooker", charges = 4 },
                { id = "oven_tool", charges = 125 },
                { id = "esbit_stove", charges = 2 },
                { id = "oil_cooker", charges = 2 },
                { id = "gasoline_cooker", charges = 2 },
                { id = "biogas_cooker", charges = 10 },
                { id = "propane_cooker", charges = 2 },
                { id = "acetylene_cooker", charges = 1 },
                { id = "popcan_stove", charges = 3 },
                { id = "fire", count = 1 },
                { id = "fake_solar_cooker", count = 1 },
            } },
        },
    },
    -- Power requirement to smoke 10g of food. Half the power cost of dehydrating, assuming smoking means halfway dehydrated. Can't be done electrically, obviously.
    -- https://www.masterclass.com/articles/how-to-smoke-meat-with-a-charcoal-smoker - roughly 1 pound charcoal per 1 pound meat (and 1 hour).
    -- https://firebrandbbq.com.au/2018/03/05/lighting-charcoal-bbq-heres-much-fuel-really-need/ also says 1:1 but that it can go as low as 1:2.
    -- Survivor doesn't care too much about quality, the important part is that it gets preserved. It is 6.24 grams of charcoal per 10 grams of food presently.
    -- 300g of meat would be 30u of this, which is about 187g of charcoal total (or 168g of coal) as an example.
    { id = "smoking_heat", name = content.text("Smoking heat"), calls = { { "tool_charges", "char_smoker", 6 } } },
    -- Power requirement to dehydrate 10g of food. Electric food dehydrators are about 30-35% efficient, which is by itself irrelevant but may eventually matter to compare other means of dehydrating.
    -- Like above with smoking_heat, charcoal expenditure is much less efficient than just cooking something.  Since you are fully dehydrating rather than just smoking, double the cost of smoking_heat in charcoal.
    -- Estimate given by dehydrating 3 lbs of bananas for 6 hours (https://www.freshoffthegrid.com/dehydrating-bananas/), 500w is about normal for a dehydrator. This might be different for meat, but I'm using the same values for any food at the moment.
    -- 3lbs = 1634g, time = 0.5x60x60x6 = 10800kJ. 10800kJ/163.5(10s of grams) = ~66 kJ per 10-gram
    {
        id = "dehydrating_heat", name = content.text("Dehydrating heat"),
        calls = {
            { "tool_any", {
                { id = "dehydrator", charges = 66 },
                { id = "char_smoker", charges = 12 },
            } },
        },
    },
    -- Power requirement to seal one bag, 400w for 10 seconds.  Includes the bag.
    -- Yes, they really are that cheap, vacuum sealers are trivial to operate.
    -- Vacuum sealed bags are an ideal environment for botulinum growth, and they cannot be heated to 125c due to bag meltage.
    -- Therefore, indefinite storage is impossible through this method, and as such vac bags are now only 50% instead of 0% spoilage.
    -- It's likely doable to reseal an MRE bag using a sealer and the sterilize it and its contents with heat instead of radiation, though this is speculative.
    {
        id = "vacuum_sealing_standard", name = content.text("Vacuum sealer"),
        calls = {
            { "component_any", {
                { id = "bag_plastic", count = 1 },
                { id = "bag_plastic_small", count = 1 },
                { id = "plastic_bag_vac", count = 1 },
            } },
            { "tool_any", {
                { id = "vac_sealer", charges = 4 },
                { id = "makeshift_sealer", charges = 8 },
            } },
        },
    },
    -- Oil usable for frying. Note: the oil is reusable.
    {
        id = "frying_oil", name = content.text("Frying oil"),
        calls = {
            { "tool_any", {
                { id = "cooking_oil", count = 1 },
                { id = "tallow", count = 1 },
                { id = "ghee", count = 1 },
            } },
        },
    },
    -- Tools usable for providing heat usable for boiling water, but not necessarily for anything else. This can use unclean water even for food recipes like boiled vegetables since it sterlizes the water.
    -- Hypothetical maximum efficiency to clean 0.25L of water (one unit) is around 100kJ, to heat in a basement and boil for 1 minute. In theory boiling water in the middle of a summer afternoon should use less power, but we cannot model that (yet)
    -- Roughly 75-80% efficiency for induction, 25-30% for gas/kerosene/alcohol/propane/acetylene, ~20% for hexamine, 50% for a regular electric cooker, 40% for microwave, 10% for oven/charcoal.
    -- kerosene/gasoline 34 kJ/u, biogas 5kJ/u, propane 25kJ/u, acetylene 50kJ/u alcohol 20kJ/u. needs 400kJ total - 100kJ/0.25.
    -- esbit has 40kJ/u, @ ~20% efficiency that's aboout 13u
    -- charcoal/coal 50/u, it is less efficient than other fossil fuels  at ~15%.
    -- note that while microwaves are great for cooking food they're not great for boiling water.  Convection in general is inefficient for this process, however induction (heats the pan itself through magnetic coils) excels.
    -- for each unit of water add an additional count of this per 15 minutes the water is kept boiling.
    {
        id = "water_boiling_heat", name = content.text("Boiling heat"),
        calls = {
            { "tool_any", {
                { id = "coffeemaker", charges = 125 },
                { id = "hotplate_induction", charges = 125 },
                { id = "hotplate", charges = 200 },
                { id = "microwave", charges = 250 },
                { id = "multi_cooker", charges = 200 },
                { id = "char_smoker", charges = 30 },
                { id = "charcoal_cooker", charges = 30 },
                { id = "esbit_stove", charges = 13 },
                { id = "oil_cooker", charges = 12 },
                { id = "gasoline_cooker", charges = 12 },
                { id = "biogas_cooker", charges = 80 },
                { id = "propane_cooker", charges = 16 },
                { id = "acetylene_cooker", charges = 8 },
                { id = "popcan_stove", charges = 20 },
                { id = "fire", count = 1 },
                { id = "fake_solar_cooker", count = 1 },
            } },
        },
    },
    -- acidic additives to lower PH and prevent the growth of botulinum, for a 3L jar.
    -- lemon is about 20-25% juice by weight. Formic acid is non toxic and can be safely ingested in dilute amounts.
    -- Even many pressure canning recipes should require this for safety.
    {
        id = "canning_acid_large",
        calls = {
            { "component_any", {
                { id = "chem_citric_acid", count = 6 },
                { id = "formic_acid", count = 2 },
                { id = "lemon", count = 1 },
                { id = "vinegar", count = 6 },
            } },
        },
    },
    -- acidic additives to lower PH and prevent the growth of botulinum.
    -- Even many pressure canning recipes should require this for safety.
    {
        id = "canning_acid_small",
        calls = {
            { "component_any", {
                { id = "chem_citric_acid", count = 1 },
                { id = "vinegar", count = 1 },
            } },
        },
    },
    -- This is sealing glass jars using the water bath method, using acid to neutralize botulinum instead of extreme heat.
    -- For high-acid foods, such as many fruits, extreme heat is not necessary, since botulinum can't grow if PH is 4.6. immersing low acid foods in an acidic solution is typically also sufficient
    -- Per its longest_side (13.2cm) a 0.5L jar is about 7cm wide.  Per its longest_side (29.8cm) a 3L jar is about 11cm wide.
    -- water needs to fill above the jar about 3-6cm.  I'm assuming half this for the radius.  Therefore 0.5L jar is immersed in an 10x18cm cylinder, and 3L jar is immersed in a 15x35cm cylinder.
    -- accounting for displacement that means about 2u water per 0.5L jar and 12u water per 3L jar.
    -- using water_boiling_heat as a base, a minimum cost of 2u for the temp needed to heat the water, another 2u for the jar (specific heat is lower than water but jar will contain an aqueous solution so this is an estimate, though it takes about 15 minutes for water to come to temp again after adding jars so it should be accurate) as well as another 2u for the roughly 15 minutes to seal the jar, and another 2u to represent time lost due to inefficiency and heat bleed.
    {
        id = "canning_low_heat",
        calls = {
            { "tool_charges", "water_boiling_heat", 10, true },
            { "tool_any", {
                { id = "pot_canning", count = 1 },
                { id = "pot_canning_clay", count = 1 },
            } },
            { "tool_any", {
                { id = "water", charges = 2 },
                { id = "water_clean", charges = 2 },
            } },
            { "quality", "CUT", 2, 1 },
            { "quality", "COOK", 3, 1 },
        },
    },
    -- This is sealing glass jars using the water bath method, using extreme heat (125c) to neutralize botulinum, requires a pressure cooker to achieve such temperatures.
    -- Needed for low-acid foods, such as meat and many veggies, which present suitable anerobic conditions for botulinum to grow in absence of low PH.
    -- Per its longest_side (13.2cm) a 0.5L jar is about 7cm wide.  Per its longest_side (29.8cm) a 3L jar is about 11cm wide.
    -- water needs to fill above the jar about 3-6cm.  I'm assuming half this for the radius.  Therefore 0.5L jar is immersed in an 10x18cm cylinder, and 3L jar is immersed in a 15x35cm cylinder.
    -- accounting for displacement that means about 2u water per 0.5L jar and 12u water per 3L jar.
    -- 50% more energy used compared to low_heat canning. A 0.5L jar of meat would take about 1875kJ to can in ideal circumstances, compare to 1000kJ to cook normally or 4800kJ to dehydrate.
    {
        id = "canning_high_heat",
        calls = {
            { "tool_charges", "water_boiling_heat", 15, true },
            { "tool_any", {
                { id = "pressure_cooker", count = 1 },
                { id = "small_pressure_vessel", count = 1 },
                { id = "makeshift_pressure_cooker", count = 1 },
            } },
            { "tool_any", {
                { id = "water", charges = 2 },
                { id = "water_clean", charges = 2 },
            } },
            { "quality", "CUT", 2, 1 },
            { "quality", "COOK", 3, 1 },
        },
    },
    -- this is being left as a fallback for any canning recipe which hasn't yet been converted to low or high heat.
    {
        id = "canning_standard",
        calls = {
            { "tool_charges", "water_boiling_heat", 15, true },
            { "tool_any", {
                { id = "pot_canning", count = 1 },
                { id = "pot_canning_clay", count = 1 },
            } },
        },
    },
    -- Toolset required to seal a tin can.  Power costs of contents will need to reach 125c in order to kill botulinum, as usual.
    -- The ingredients are packed into the tin can with water to ensure no air is left, then sealed, then pressure cooked. The steam pressure helps prevent the lid from bursting off, which might happen if you heated the can over a stove.
    -- similar to pressure canning, although this is measured in 0.25L rather than 0.5L, and uses a bit less power because metal cans are more compact, more thermally conductive, and are already sealed.
    -- treating a small tin can (0.25L) of water heated inside the bare minimum amount of water to encapsulate it, heated to 33% above boiling, for roughly 12u boiling per half_liter, lower than glass jar pressure canning.
    {
        id = "canning_metal",
        calls = {
            { "tool_charges", "water_boiling_heat", 6, true },
            { "tool_any", {
                { id = "pressure_cooker", count = 1 },
                { id = "small_pressure_vessel", count = 1 },
                { id = "makeshift_pressure_cooker", count = 1 },
            } },
            { "tool_any", {
                { id = "water", charges = 1 },
                { id = "water_clean", charges = 1 },
            } },
            { "tool", "can_sealer", 1 },
            { "tool", "tongs", 1 },
            { "quality", "SAW_M", 1, 1 },
            { "quality", "HAMMER", 2, 1 },
            { "quality", "CUT", 2, 1 },
            { "quality", "COOK", 3, 1 },
        },
    },
    -- Materials for a small (0.25L) tin can.
    {
        id = "tincan_small",
        calls = {
            { "component", "scrap", 1 },
            { "component_any", {
                { id = "canister_empty", count = 1 },
                { id = "can_food", count = 1 },
            } },
        },
    },
    -- Materials for a medium (0.5L) tin can.
    { id = "tincan_medium", calls = { { "component", "scrap", 2 }, { "component", "can_medium", 1 } } },
    -- Materials for a large (3L) tin can.
    {
        id = "tincan_large",
        calls = {
            { "component_any", {
                { id = "scrap", count = 5 },
                { id = "sheet_metal_small", count = 1 },
            } },
            { "component", "can_food_big", 1 },
        },
    },
    -- requirements/explosives.json
    -- This should contain all flammable liquids. 1 mL.
    {
        id = "flammable_liquid",
        calls = {
            { "component_any", {
                { id = "gasoline", count = 1 },
                { id = "diesel", count = 1 },
                { id = "biodiesel", count = 1 },
                { id = "chem_ethanol", count = 1 },
                { id = "chem_methanol", count = 1 },
                { id = "ether", count = 1 },
                { id = "denat_alcohol", count = 1 },
                { id = "lamp_oil", count = 1 },
                { id = "motor_oil", count = 1 },
                { id = "jp8", count = 1 },
                { id = "avgas", count = 1 },
                { id = "chem_turpentine", count = 1 },
                { id = "camphine", count = 1 },
            } },
        },
    },
    -- This should contain all flammable liquids with a flash point below 30 degrees centigrade, such as for molotovs. 1 mL.
    {
        id = "accelerant_liquid",
        calls = {
            { "component_any", {
                { id = "gasoline", count = 1 },
                { id = "chem_ethanol", count = 1 },
                { id = "chem_methanol", count = 1 },
                { id = "ether", count = 1 },
                { id = "denat_alcohol", count = 1 },
                { id = "avgas", count = 1 },
                { id = "chem_turpentine", count = 1 },
            } },
        },
    },
    -- This should contain all flammable liquids with a flash point above 30 degrees centigrade, 1 mL.
    {
        id = "fuel_liquid",
        calls = {
            { "component_any", {
                { id = "diesel", count = 1 },
                { id = "biodiesel", count = 1 },
                { id = "lamp_oil", count = 1 },
                { id = "jp8", count = 1 },
                { id = "motor_oil", count = 1 },
                { id = "camphine", count = 1 },
            } },
        },
    },
    -- This should contain all the explosives you can set off with only a fuse, 10g tnt equivalent.
    {
        id = "volatile_explosive",
        calls = {
            { "component_any", {
                { id = "chem_black_powder", count = 90 },
                { id = "gunpowder", count = 90 },
                { id = "red_phosphorous_small", count = 100 },
                { id = "red_phosphorous", count = 1 },
                { id = "gunpowder_pistol", count = 90 },
                { id = "gunpowder_shotgun", count = 90 },
                { id = "gunpowder_magnum_pistol", count = 80 },
                { id = "gunpowder_artillery", count = 90 },
                { id = "gunpowder_rifle", count = 70 },
                { id = "chem_hmtd", count = 14 },
                { id = "chem_apex", count = 7 },
                { id = "chem_mercury_fulminate", count = 21 },
                { id = "chem_lead_azide", count = 21 },
            } },
        },
    },
    -- This should contain all the explosives you need to set off with an explosive primer, but can be used without casting in a crucible. 10g tnt equivalent.
    {
        id = "stable_explosive",
        calls = {
            { "component_any", {
                { id = "chem_ammonium_nitrate", count = 24 },
                { id = "chem_ammonium_nitrate_pellets", count = 24 },
                { id = "chem_anfo", count = 14 },
                { id = "chem_rdx", count = 6 },
            } },
        },
    },
    -- This should contain all the explosives you need to set off with an explosive primer or a fuze, and also need casting in a crucible. 10g tnt equivalent.
    { id = "military_explosive", calls = { { "component", "chem_compositionb", 8 } } },
    --  Gas canisters, which can be recycled to get empty canisters. containers with an internal volume of 250 ml.
    {
        id = "small_gas_canister_case",
        calls = {
            { "component_any", {
                { id = "canister_empty", count = 1 },
                { id = "can_drink", count = 1 },
                { id = "can_food", count = 1 },
            } },
        },
    },
    -- requirements/materials.json
    {
        id = "bamboo_stick",
        calls = {
            { "component_any", {
                { id = "stick", count = 1 },
                { id = "bamboo_stalk_dry", count = 1 },
            } },
        },
    },
    {
        id = "bamboo_stick_long",
        calls = {
            { "component_any", {
                { id = "stick_long", count = 1 },
                { id = "bamboo_stalk_dry", count = 1 },
            } },
        },
    },
    -- Materials used for joining (typically non-metallic) parts
    {
        id = "adhesive",
        calls = {
            { "component_any", {
                { id = "duct_tape", count = 25 },
                { id = "glue_strong", count = 10 },
                { id = "glue_weak", count = 150 },
            } },
        },
    },
    -- Any type of all-surface glue.  Each unit is 1cm^2 of coverage
    {
        id = "glue_any",
        calls = {
            { "component_any", {
                { id = "glue_strong", count = 4 },
                { id = "glue_weak", count = 150 },
            } },
        },
    },
    -- Any type of waterproof glue, which is just about everything except bone/hide glue.  Each unit is 1cm^2 of coverage
    { id = "glue_waterproof", calls = { { "component", "glue_strong", 4 } } },
    -- Strong glue, such as superglues, epoxy resin.  Each unit is 0.5cm^2 of coverage
    { id = "glue_strong", calls = { { "component", "glue_strong", 1 } } },
    -- Materials used for joining or tying with strings (typically non-metallic) parts. For use with improvised or simple items.
    {
        id = "adhesive_cordage",
        calls = {
            { "component_any", {
                { id = "adhesive", count = 1, requirement = true },
                { id = "cordage", count = 1, requirement = true },
            } },
        },
    },
    -- Any kind of wood, for handicrafts and staves etc. Includes toxic sealants like motor oil. Each unit is up to 1500cm^2 of coverage.
    {
        id = "wood_sealant_any",
        calls = {
            { "component_any", {
                { id = "wood_sealant_nontoxic", count = 1, requirement = true },
                { id = "any_tallow", count = 5, requirement = true },
                { id = "lamp_oil", count = 250 },
                { id = "motor_oil", count = 250 },
                { id = "wax_any", count = 1, requirement = true },
                { id = "rosin", count = 1 },
            } },
        },
    },
    -- Any kind of wood, for handicrafts and staves etc. Includes toxic sealants like motor oil. Each unit is up to 750cm^2 of coverage.
    {
        id = "wood_sealant_any_small",
        calls = {
            { "component_any", {
                { id = "wood_sealant_nontoxic_small", count = 1, requirement = true },
                { id = "any_tallow", count = 2, requirement = true },
                { id = "lamp_oil", count = 125 },
                { id = "motor_oil", count = 125 },
                { id = "wax_any", count = 1, requirement = true },
                { id = "rosin", count = 1 },
            } },
        },
    },
    -- Wood sealant, for handicrafts and staves etc. Only sealants that can be used on food surfaces allowed. Each unit is 1500cm^2 of coverage.
    {
        id = "wood_sealant_nontoxic",
        calls = {
            { "component_any", {
                { id = "cooking_oil", count = 16 },
                { id = "edible_tallow", count = 5, requirement = true },
                { id = "wax", count = 1 },
                { id = "pine_resin", count = 1 },
                { id = "raw_butter", count = 20 },
                { id = "butter", count = 20 },
            } },
        },
    },
    -- Wood sealant, for handicrafts and staves etc. Only sealants that can be used on food surfaces allowed. Each unit is 750cm^2 of coverage.
    {
        id = "wood_sealant_nontoxic_small",
        calls = {
            { "component_any", {
                { id = "cooking_oil", count = 8 },
                { id = "edible_tallow", count = 2, requirement = true },
                { id = "wax", count = 1 },
                { id = "pine_resin", count = 1 },
                { id = "raw_butter", count = 10 },
                { id = "butter", count = 10 },
            } },
        },
    },
    -- Materials, that are used in making concrete.  Adjusted for 1 unit of water with 1 cement / 0.6 water ratio per one requirement, and 3 cement/2 sand/1 aggregate ratio of ingredients by volume
    {
        id = "concrete_materials_dry",
        calls = {
            { "component", "material_cement", 30 },
            { "component", "material_sand", 20 },
            { "component_any", {
                { id = "material_gravel", count = 10 },
                { id = "pebble", count = 2 },
            } },
        },
    },
    -- Materials used when forming bullets
    { id = "ammo_bullet", calls = { { "component", "lead", 1 } } },
    -- Any kind of non-poisonous bones, human or not. Includes non-poisonous human-size skulls.
    {
        id = "bone_edible",
        calls = {
            { "component_any", {
                { id = "bone", count = 1 },
                { id = "bone_human", count = 1 },
                { id = "bone_demihuman", count = 1 },
                { id = "skull_humanlike", count = 1, requirement = true },
                { id = "skull_human", count = 1 },
            } },
        },
    },
    -- Any kind of bones, human or not.  Tainted bones are too brittle and won't work for this purpose.
    {
        id = "bone_sturdy",
        calls = {
            { "component_any", {
                { id = "bone", count = 1 },
                { id = "bone_human", count = 1 },
                { id = "bone_demihuman", count = 1 },
            } },
        },
    },
}
