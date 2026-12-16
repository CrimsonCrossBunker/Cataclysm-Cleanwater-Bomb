local ccb = require("ccb")
local content = ccb.content

local function add_vitamins(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.Vitamin(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

add_vitamins {
    {
        id = "underhill_essence",
        name = ccb.content.text("Relative Physics"),
        kind = "counter",
        minimum = 0,
        maximum = 500,
        rate_turns = 300,
        excess = "relative_physics",
        calls = {
            { "excess_range", 50, 100 },
            { "excess_range", 101, 250 },
            { "excess_range", 251, 500 },
        },
    },
    -- Only Vampires have the ability to process this vitamin so if other characters gain any amount of this it will stick around forever and potentially give them the excess disease.
    -- Regular vampires have a maximum of 5600 blood vitamin.  Only Vampire Anathema can obtain the capacity increase mutations and missing excess tables.
    {
        id = "human_blood_vitamin",
        name = ccb.content.text("Stolen Blood"),
        kind = "counter",
        minimum = -1502,
        maximum = 32600,
        rate_turns = 0,
        deficiency = "withering",
        excess = "blood_quenched",
        calls = {
            { "deficiency_range", -1, -300 },
            { "deficiency_range", -301, -750 },
            { "deficiency_range", -751, -1500 },
            { "deficiency_range", -1501, -1502 },
            { "excess_range", 1800, 2400 },
            { "excess_range", 2401, 4400 },
            { "excess_range", 4401, 5600 },
        },
    },
    -- Only Vampire Anathema can gain this vitamin.  It is used to give them their mutations in a way that won't interact with the mutation system as they still can mutate the regular way, despite being locked from thresholds.
    {
        id = "vampire_blood_vitamin",
        name = ccb.content.text("Stolen Vampire Blood"),
        kind = "counter",
        minimum = 0,
        maximum = 100000,
        rate_turns = 0,
    },
    -- Maximum amount is one lunar month's worth at 10 spent per hour.
    {
        id = "lilin_ruach_vitamin",
        name = ccb.content.text("Ruach"),
        kind = "counter",
        minimum = 0,
        maximum = 6720,
        rate_turns = 0,
    },
    {
        id = "cheval",
        name = ccb.content.text("Cheval"),
        kind = "counter",
        minimum = 0,
        maximum = 2000,
        rate_turns = 60,
        deficiency = "cheval_withdrawal",
        excess = "cheval_overdose",
        calls = {
            { "deficiency_range", 1, 400 },
            { "excess_range", 401, 1000 },
            { "excess_range", 1001, 1300 },
            { "excess_range", 1301, 1600 },
            { "excess_range", 1601, 2000 },
        },
    },
    {
        id = "drank_fae_blood",
        name = ccb.content.text("Hallucinating on Fae blood"),
        kind = "counter",
        minimum = 0,
        maximum = 200,
        rate_turns = 600,
        excess = "drank_fae_blood_hallucination",
        calls = {
            { "excess_range", 1, 5 },
            { "excess_range", 6, 18 },
            { "excess_range", 19, 30 },
            { "excess_range", 31, 200 },
        },
    },
    -- Processed sparks, it respond for inventor's researches of different items, recipes and spells.
    {
        id = "creative_spark_research",
        name = ccb.content.text("Processed Creativity"),
        kind = "counter",
        minimum = 0,
        maximum = 1000,
        rate_turns = 0,
    },
    -- This vitamin powers any Spark type abilities for the Inventor/Mad Genius spellcasting class.
    {
        id = "creative_spark",
        name = ccb.content.text("Creative Spark"),
        kind = "counter",
        minimum = 0,
        maximum = 6,
        rate_turns = 0,
        excess = "creativity",
        calls = {
            { "excess_range", 1, 2 },
            { "excess_range", 3, 4 },
            { "excess_range", 5, 6 },
        },
    },
    -- This vitamin counts how many stored calories an inventor has.  It also drains them with time to simulate the imperfect process.
    {
        id = "stored_calories",
        name = ccb.content.text("Stored Calories"),
        kind = "counter",
        minimum = 0,
        maximum = 10000000,
        rate_turns = 120,
    },
    -- This vitamin counts how many pieces of written media were destroyed through the Book Burner's Buddy.
    -- Decay is handled through EOC and effect is handled through the bionic itself, as the effect and the depletion rate increase the higher the vitamin is.
    {
        id = "burned_books",
        name = ccb.content.text("Burning Knowledge"),
        kind = "counter",
        minimum = 0,
        maximum = 10000,
        rate_turns = 0,
        excess = "effect_burned_books",
        calls = {
            { "excess_range", 1, 20 },
            { "excess_range", 21, 40 },
            { "excess_range", 41, 60 },
            { "excess_range", 61, 80 },
            { "excess_range", 81, 100 },
            { "excess_range", 101, 120 },
            { "excess_range", 121, 140 },
            { "excess_range", 141, 160 },
            { "excess_range", 161, 180 },
            { "excess_range", 181, 10000 },
        },
    },
    -- Respond for dreamer's ability to pull stuff from other dimensions
    {
        id = "dreamer_vit",
        name = ccb.content.text("Metaphysical Connection"),
        kind = "counter",
        minimum = 0,
        maximum = 1000,
        rate_turns = 0,
        excess = "dreamer_eff",
        calls = {
            { "excess_range", 1, 200 },
            { "excess_range", 201, 400 },
            { "excess_range", 401, 600 },
            { "excess_range", 601, 800 },
            { "excess_range", 801, 1000 },
        },
    },
    -- Counts how much insight a chronomancer has obtained.  They automatically obtain 1 per day and may obtain much more by killing particular monsters or other activities.
    {
        id = "xedra_chronomancer_insight",
        name = ccb.content.text("Insight into Time"),
        kind = "counter",
        minimum = 0,
        maximum = 10000,
        rate_turns = 0,
    },
    -- This vitamin scales everything the player gains and suffers from reading this book.
    {
        id = "xedra_knowing_lies",
        name = ccb.content.text("Knowledge of the Lies"),
        kind = "counter",
        minimum = 0,
        maximum = 99999,
        rate_turns = 60,
    },
    {
        id = "mutagen_earthkin",
        name = ccb.content.text("Ierde Mutagen"),
        kind = "counter",
        minimum = 0,
        maximum = 2500,
        rate_turns = 3600,
        excess = "mutagen_earthkin",
        calls = {
            { "excess_range", 100, 500 },
            { "excess_range", 501, 2199 },
            { "excess_range", 2200, 2500 },
        },
    },
    {
        id = "mutagen_plantkin",
        name = ccb.content.text("Arvore Mutagen"),
        kind = "counter",
        minimum = 0,
        maximum = 2500,
        rate_turns = 3600,
        excess = "mutagen_plantkin",
        calls = {
            { "excess_range", 100, 500 },
            { "excess_range", 501, 2199 },
            { "excess_range", 2200, 2500 },
        },
    },
    {
        id = "mutagen_alchemical_plantkin",
        name = ccb.content.text("Arvore Alchemical Mutagen"),
        kind = "counter",
        minimum = 0,
        maximum = 2500,
        rate_turns = 3600,
        excess = "mutagen_alchemical_plantkin",
        calls = {
            { "excess_range", 100, 500 },
            { "excess_range", 501, 2199 },
            { "excess_range", 2200, 2500 },
        },
    },
    {
        id = "mutagen_waterkin",
        name = ccb.content.text("Undine Mutagen"),
        kind = "counter",
        minimum = 0,
        maximum = 2500,
        rate_turns = 3600,
        excess = "mutagen_waterkin",
        calls = {
            { "excess_range", 100, 500 },
            { "excess_range", 501, 2199 },
            { "excess_range", 2200, 2500 },
        },
    },
    {
        id = "mutagen_flamekin",
        name = ccb.content.text("Salamander Mutagen"),
        kind = "counter",
        minimum = 0,
        maximum = 2500,
        rate_turns = 3600,
        excess = "mutagen_flamekin",
        calls = {
            { "excess_range", 100, 500 },
            { "excess_range", 501, 2199 },
            { "excess_range", 2200, 2500 },
        },
    },
    {
        id = "mutagen_dollkin",
        name = ccb.content.text("Homullus Mutagen"),
        kind = "counter",
        minimum = 0,
        maximum = 2500,
        rate_turns = 3600,
        excess = "mutagen_dollkin",
        calls = {
            { "excess_range", 100, 500 },
            { "excess_range", 501, 2199 },
            { "excess_range", 2200, 2500 },
        },
    },
    {
        id = "mutagen_airkin",
        name = ccb.content.text("Sylph Mutagen"),
        kind = "counter",
        minimum = 0,
        maximum = 2500,
        rate_turns = 3600,
        excess = "mutagen_airkin",
        calls = {
            { "excess_range", 100, 500 },
            { "excess_range", 501, 2199 },
            { "excess_range", 2200, 2500 },
        },
    },
    {
        id = "mutagen_fair_folk_noble",
        name = ccb.content.text("Noble Fair Folk Mutagen"),
        kind = "counter",
        minimum = 0,
        maximum = 2500,
        rate_turns = 3600,
        excess = "mutagen_fair_folk_noble",
        calls = {
            { "excess_range", 100, 500 },
            { "excess_range", 501, 2199 },
            { "excess_range", 2200, 2500 },
        },
    },
    {
        id = "mutagen_fair_folk_commoner_brownie",
        name = ccb.content.text("Brownie Mutagen"),
        kind = "counter",
        minimum = 0,
        maximum = 2500,
        rate_turns = 3600,
        excess = "mutagen_fair_folk_commoner_brownie",
        calls = {
            { "excess_range", 100, 500 },
            { "excess_range", 501, 2199 },
            { "excess_range", 2200, 2500 },
        },
    },
    {
        id = "mutagen_fair_folk_commoner_pooka",
        name = ccb.content.text("Pooka Mutagen"),
        kind = "counter",
        minimum = 0,
        maximum = 2500,
        rate_turns = 3600,
        excess = "mutagen_fair_folk_commoner_pooka",
        calls = {
            { "excess_range", 100, 500 },
            { "excess_range", 501, 2199 },
            { "excess_range", 2200, 2500 },
        },
    },
    {
        id = "mutagen_fair_folk_commoner_selkie",
        name = ccb.content.text("Selkie Mutagen"),
        kind = "counter",
        minimum = 0,
        maximum = 2500,
        rate_turns = 3600,
        excess = "mutagen_fair_folk_commoner_selkie",
        calls = {
            { "excess_range", 100, 500 },
            { "excess_range", 501, 2199 },
            { "excess_range", 2200, 2500 },
        },
    },
    {
        id = "mutagen_fair_folk_commoner_trow",
        name = ccb.content.text("Trow Mutagen"),
        kind = "counter",
        minimum = 0,
        maximum = 2500,
        rate_turns = 3600,
        excess = "mutagen_fair_folk_commoner_trow",
        calls = {
            { "excess_range", 100, 500 },
            { "excess_range", 501, 2199 },
            { "excess_range", 2200, 2500 },
        },
    },
    {
        id = "mutagen_lilin",
        name = ccb.content.text("Lilin Mutagen"),
        kind = "counter",
        minimum = 0,
        maximum = 2500,
        rate_turns = 3600,
        excess = "mutagen_lilin",
        calls = {
            { "excess_range", 100, 500 },
            { "excess_range", 501, 2199 },
            { "excess_range", 2200, 2500 },
        },
    },
}
