local ccb = require("ccb")
local content = ccb.content

local mutation_categories = {
    {
        id = "IERDE",
        name = ccb.content.text("Ierde"),
        mutagen_message = ccb.content.text("Soil and stone."),
        threshold_mutation = "THRESH_IERDE",
        memorial_message = "Returned to the earth.",
        vitamin = "mutagen_earthkin",
    },
    {
        id = "SYLPH",
        name = ccb.content.text("Sylph"),
        mutagen_message = ccb.content.text("Wind and weather."),
        threshold_mutation = "THRESH_SYLPH",
        memorial_message = "Dissipated into the atmosphere.",
        vitamin = "mutagen_airkin",
    },
    {
        id = "UNDINE",
        name = ccb.content.text("Undine"),
        mutagen_message = ccb.content.text("Rain and wave."),
        threshold_mutation = "THRESH_UNDINE",
        memorial_message = "Dissolved into the sea.",
        vitamin = "mutagen_waterkin",
    },
    {
        id = "ARVORE",
        name = ccb.content.text("Arvore"),
        mutagen_message = ccb.content.text("Growth in adversity."),
        threshold_mutation = "THRESH_ARVORE",
        memorial_message = "Fell with a great sound.",
        vitamin = "mutagen_plantkin",
    },
    {
        id = "ARVORE_ALCHEMY",
        name = ccb.content.text("Arvorian Canker"),
        mutagen_message = ccb.content.text("Gorged with verdant power."),
        threshold_mutation = "THRESH_ARVORE",
        memorial_message = "Withered and rotted away.",
        vitamin = "mutagen_alchemical_plantkin",
    },
    {
        id = "SALAMANDER",
        name = ccb.content.text("Salamander"),
        mutagen_message = ccb.content.text("Touched by fire."),
        threshold_mutation = "THRESH_SALAMANDER",
        memorial_message = "Snuffed out.",
        vitamin = "mutagen_flamekin",
    },
    {
        id = "HOMULLUS",
        name = ccb.content.text("Homullus"),
        mutagen_message = ccb.content.text("Wish upon a star."),
        threshold_mutation = "THRESH_HOMULLUS",
        memorial_message = "Real enough for you?",
        vitamin = "mutagen_dollkin",
    },
    {
        id = "FAIR_FOLK_NOBLE",
        name = ccb.content.text("Fair Folk Noble"),
        mutagen_message = "",
        threshold_mutation = "THRESH_FAIR_FOLK_NOBLE",
        memorial_message = "Empty your heart of its mortal dream.",
        vitamin = "mutagen_fair_folk_noble",
    },
    {
        id = "FAIR_FOLK_COMMONER_BROWNIE",
        name = ccb.content.text("Fair Folk Commoner, Brownie"),
        mutagen_message = "",
        threshold_mutation = "THRESH_FAIR_FOLK_COMMONER_BROWNIE",
        memorial_message = "Empty your heart of its mortal dream.",
        vitamin = "mutagen_fair_folk_commoner_brownie",
    },
    {
        id = "FAIR_FOLK_COMMONER_POOKA",
        name = ccb.content.text("Fair Folk Commoner, Pooka"),
        mutagen_message = "",
        threshold_mutation = "THRESH_FAIR_FOLK_COMMONER_POOKA",
        memorial_message = "Empty your heart of its mortal dream.",
        vitamin = "mutagen_fair_folk_commoner_pooka",
    },
    {
        id = "FAIR_FOLK_COMMONER_SELKIE",
        name = ccb.content.text("Fair Folk Commoner, Selkie"),
        mutagen_message = "",
        threshold_mutation = "THRESH_FAIR_FOLK_COMMONER_SELKIE",
        memorial_message = "Empty your heart of its mortal dream.",
        vitamin = "mutagen_fair_folk_commoner_selkie",
    },
    {
        id = "FAIR_FOLK_COMMONER_TROW",
        name = ccb.content.text("Fair Folk Commoner, Trow"),
        mutagen_message = "",
        threshold_mutation = "THRESH_FAIR_FOLK_COMMONER_TROW",
        memorial_message = "Empty your heart of its mortal dream.",
        vitamin = "mutagen_fair_folk_commoner_trow",
    },
    {
        id = "LILIN",
        name = ccb.content.text("Lilin"),
        mutagen_message = "",
        threshold_mutation = "THRESH_LILIN",
        memorial_message = "The dawn breaks, and the owl lays down for its final rest.",
        vitamin = "mutagen_lilin",
    },
}

for _, spec in ipairs(mutation_categories) do
    content.add(content.MutationCategory(spec))
end
