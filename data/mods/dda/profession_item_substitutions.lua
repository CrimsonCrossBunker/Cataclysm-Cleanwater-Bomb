local ccb = require("ccb")
local content = ccb.content

-- Native profession item substitutions
local function register_substitutions(entries)
    for _, spec in ipairs(entries) do
        local opts = {}
        for k, v in pairs(spec) do
            if k ~= "calls" then
                opts[k] = v
            end
        end
        local entry = content.ProfessionItemSubstitution(opts)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

register_substitutions {
    {
        item = "blazer",
        calls = {
            { "when", { present = { "WOOLALLERGY" } }, { "jacket_leather" } },
            { "when", { present = { "VEGAN" } }, { "jacket_light" } },
        },
    },
    { item = "hat_hunting", calls = { { "when", { present = { "WOOLALLERGY", "VEGAN" } }, { "hat_cotton" } } } },
    { item = "hat_newsboy", calls = { { "when", { present = { "WOOLALLERGY", "VEGAN" } }, { "hat_cotton" } } } },
    { item = "peacoat", calls = { { "when", { present = { "WOOLALLERGY", "VEGAN" } }, { "jacket_flannel" } } } },
    { item = "sweater", calls = { { "when", { present = { "WOOLALLERGY", "VEGAN" } }, { "sweatshirt" } } } },
    {
        item = "boots_winter",
        calls = {
            { "when", { present = { "WOOLALLERGY" } }, { "boots_fur" } },
            { "when", { present = { "VEGAN" } }, { "boots_faux_fur" } },
        },
    },
    {
        item = "cloak_wool",
        calls = {
            { "when", { present = { "WOOLALLERGY" } }, { "cloak_leather" } },
            { "when", { present = { "VEGAN" } }, { "cloak" } },
        },
    },
    {
        item = "gloves_wool",
        calls = {
            { "when", { present = { "WOOLALLERGY" } }, { "gloves_leather" } },
            { "when", { present = { "VEGAN" } }, { "gloves_light" } },
        },
    },
    {
        item = "socks_wool",
        calls = {
            { "when", { present = { "VEGAN" } }, { "socks" } },
            { "when", { present = { "WOOLALLERGY" } }, { "socks" } },
        },
    },
    { item = "mask_ski", calls = { { "when", { present = { "WOOLALLERGY", "VEGAN" } }, { "balclava" } } } },
    {
        item = "kilt",
        calls = {
            { "when", { present = { "WOOLALLERGY" } }, { "kilt_leather" } },
            { "when", { present = { "VEGAN" } }, { "kilt_utility" } },
        },
    },
    { item = "dress_shoes", calls = { { "when", { present = { "VEGAN" } }, { "espadrilles" } } } },
    { item = "sunglasses", calls = { { "when", { present = { "HYPEROPIC", "MYOPIC" } }, { "fitover_sunglasses" } } } },
    {
        item = "hardtack",
        calls = {
            { "when", { present = { "ANTIWHEAT" }, absent = { "MEATARIAN" } }, { "cornbread" } },
            { "when", { present = { "ANTIWHEAT", "MEATARIAN" } }, { { item = "meat_cooked", ratio = 0.72 } } },
        },
    },
    {
        item = "sandwich_pbj",
        calls = {
            { "when", { present = { "ANTIFRUIT" }, absent = { "ANTIWHEAT" } }, { "sandwich_pbh" } },
            { "when", { present = { "ANTIWHEAT" }, absent = { "VEGETARIAN" } }, { { item = "cracklins", ratio = 5.625 } } },
            { "when", { present = { "ANTIWHEAT", "VEGETARIAN" } }, { "boiled_egg" } },
        },
    },
    {
        item = "granola",
        calls = {
            { "when", { present = { "ANTIFRUIT" }, absent = { "MEATARIAN" } }, { { item = "pemmican", ratio = 0.838 } } },
            { "when", { present = { "ANTIFRUIT", "MEATARIAN" } }, { { item = "jerky", ratio = 4 } } },
            { "when", { present = { "ANTIWHEAT" }, absent = { "ANTIFRUIT" } }, { { item = "boiled_egg", ratio = 0.818 } } },
        },
    },
    {
        item = "juice",
        calls = {
            { "when", { present = { "ANTIFRUIT" }, absent = { "ANTIJUNK" } }, { "lemonlime" } },
            { "when", { present = { "ANTIFRUIT", "ANTIJUNK" } }, { { item = "water_clean", ratio = 0.4 } } },
        },
    },
    {
        item = "cheeseburger",
        calls = {
            { "when", { present = { "ANTIWHEAT" }, absent = { "ANTIJUNK" } }, { { item = "fries", ratio = 4 } } },
            { "when", { present = { "ANTIWHEAT", "ANTIJUNK" }, absent = { "MEATARIAN" } }, { "veggy_salad", "fork" } },
            { "when", { present = { "ANTIWHEAT", "ANTIJUNK", "MEATARIAN" } }, { "fried_spam", "fork" } },
            { "when", { present = { "LACTOSE" }, absent = { "ANTIWHEAT", "VEGETARIAN" } }, { "hamburger" } },
            { "when", { present = { "LACTOSE", "VEGETARIAN" }, absent = { "ANTIWHEAT" } }, { "sandwich_veggy" } },
            { "when", { present = { "VEGAN" }, absent = { "ANTIWHEAT" } }, { "sandwich_veggy" } },
            { "when", { present = { "VEGETARIAN" }, absent = { "ANTIWHEAT", "LACTOSE" } }, { { item = "sandwich_cheese_grilled", ratio = 0.5 } } },
        },
    },
    {
        item = "pizza_meat",
        calls = {
            { "when", { present = { "VEGETARIAN" }, absent = { "ANTIWHEAT" } }, { "pizza_veggy" } },
            { "when", { present = { "VEGAN" }, absent = { "ANTIWHEAT" } }, { "pizza_veggy" } },
            { "when", { present = { "VEGETARIAN", "ANTIWHEAT" } }, { "veggy_salad", "fork" } },
            { "when", { present = { "VEGAN", "ANTIWHEAT" } }, { "veggy_salad", "fork" } },
            { "when", { present = { "ANTIWHEAT" }, absent = { "VEGETARIAN", "ANTIJUNK" } }, { { item = "fchicken", ratio = 1 } } },
            { "when", { present = { "ANTIWHEAT", "ANTIJUNK" }, absent = { "VEGETARIAN" } }, { { item = "fish_fried", ratio = 1 }, { item = "fork", ratio = 0.5 } } },
        },
    },
    {
        item = "pizza_veggy",
        calls = {
            { "when", { present = { "ANTIWHEAT", "VEGETARIAN" } }, { "veggy_salad", "fork" } },
            { "when", { present = { "ANTIWHEAT", "VEGAN" } }, { "veggy_salad", "fork" } },
            { "when", { present = { "ANTIWHEAT" }, absent = { "VEGETARIAN", "ANTIJUNK" } }, { { item = "fchicken", ratio = 1 } } },
            { "when", { present = { "ANTIWHEAT", "ANTIJUNK" }, absent = { "VEGETARIAN" } }, { { item = "fish_fried", ratio = 1 }, { item = "fork", ratio = 0.5 } } },
            { "when", { present = { "MEATARIAN" }, absent = { "ANTIWHEAT" } }, { "pizza_meat" } },
        },
    },
    {
        item = "pudding",
        calls = {
            { "when", { present = { "ANTIJUNK" }, absent = { "LACTOSE" } }, { "yoghurt" } },
            { "when", { present = { "ANTIWHEAT" }, absent = { "ANTIJUNK" } }, { "neccowafers" } },
            { "when", { present = { "ANTIJUNK", "LACTOSE" } }, { "boiled_egg" } },
        },
    },
    { item = "can_beans", calls = { { "when", { present = { "MEATARIAN" } }, { "can_spam" } } } },
}

-- Native profession item bonuses
do
    local function add_bonus(group_id, conditions, configure)
        local group = content.ItemGroup { id = group_id, kind = "collection" }
        configure(group)
        content.add(group)

        local bonus = content.ProfessionItemBonus { group = group_id }
        bonus:when(conditions)
        content.add(bonus)
    end

    add_bonus("prof_bonus_myopic", { present = { "MYOPIC" }, absent = { "HYPEROPIC" } }, function(group)
        group:item("glasses_eye")
    end)

    add_bonus("prof_bonus_bifocal", { present = { "HYPEROPIC", "MYOPIC" } }, function(group)
        group:item("glasses_bifocal")
    end)

    add_bonus("prof_bonus_hyperopic", { present = { "HYPEROPIC" }, absent = { "MYOPIC" } }, function(group)
        group:item("glasses_reading")
    end)

    add_bonus("prof_bonus_asthma", { present = { "ASTHMA" } }, function(group)
        group:entry { item = "inhaler", ammo = { item = "albuterol" }, charges = { 100, 100 } }
    end)

    add_bonus("prof_bonus_schizophrenic", { present = { "SCHIZOPHRENIC" } }, function(group)
        group:item("thorazine")
    end)

    add_bonus("prof_bonus_albino", { present = { "ALBINO" } }, function(group)
        group:item("teleumbrella")
    end)
end
