local ccb = require("ccb")
local content = ccb.content

local function add_shopkeeper_whitelists(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.ShopkeeperWhitelist(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

add_shopkeeper_whitelists {
    {
        id = "FORGE_ALCHEMIST_WHITELIST",
        message = ccb.content.text("<npcname> is only interested in alchemy."),
        calls = {
            { "entry", "denarius", "", "", "" },
            { "entry", "", "", "magic_plants_common", "" },
            { "entry", "", "", "magic_plants_uncommon", "" },
            { "entry", "", "", "magic_plants_rare", "" },
            { "entry", "", "", "potions_common", "" },
            { "entry", "", "", "potions_uncommon", "" },
            { "entry", "", "", "potions_rare", "" },
            { "entry", "", "", "potions_illegal", "" },
        },
    },
    {
        id = "FORGE_LIBRARIAN_WHITELIST",
        message = ccb.content.text("<npcname> does not want this in the library."),
        calls = {
            { "entry", "denarius", "", "", "" },
            { "entry", "", "", "spellcraft_books", "" },
            { "entry", "", "", "dragon_books", "" },
            { "entry", "", "", "religious_books", "" },
            { "entry", "", "", "magic_recipe_basic", "" },
            { "entry", "", "", "magic_recipe_advanced", "" },
            { "entry", "", "", "magic_shop_books", "" },
            { "entry", "", "", "book_military", "" },
            { "entry", "", "", "book_gunref", "" },
            { "entry", "", "", "boxing_books", "" },
            { "entry", "", "", "book_survival", "" },
            { "entry", "", "", "book_school", "" },
            { "entry", "", "", "hardware_books", "" },
            { "entry", "", "", "ranch_homebooks", "" },
            { "entry", "", "", "manuals", "" },
            { "entry", "", "", "textbooks", "" },
            { "entry", "", "", "lab_bookshelves", "" },
            { "entry", "", "", "exotic_books", "" },
            { "entry", "", "", "esoteric_books", "" },
            { "entry", "", "", "dojo_manuals", "" },
            { "entry", "", "", "doctors_books", "" },
            { "entry", "", "", "fireman_doc", "" },
            { "entry", "", "", "tailorbooks", "" },
            { "entry", "", "", "carpentrybooks", "" },
            { "entry", "", "", "magazines", "" },
            { "entry", "", "", "forge_of_wonders_tradeables", "" },
            { "entry", "", "", "forge_lord_ardelia_loved_items", "" },
        },
    },
    {
        id = "FORGE_REAGENT_WHITELIST",
        message = ccb.content.text("<npcname> does not care for this."),
        calls = {
            { "entry", "denarius", "", "", "" },
            { "entry", "", "", "NC_FORGE_LORD_STORE_REAGENT", "" },
            { "entry", "", "", "NC_FORGE_PIRATE_wield", "" },
            { "entry", "", "guns", "", "" },
            { "entry", "", "ammo", "", "" },
            { "entry", "", "", "forge_of_wonders_tradeables", "" },
            { "entry", "", "", "forge_lord_pirate_treasure", "" },
        },
    },
    {
        id = "NC_FORGE_LORD_WHITELIST",
        message = ccb.content.text("<npcname> is thoroughly uninterested in this."),
        calls = {
            { "entry", "denarius", "", "", "" },
            { "entry", "", "", "NC_FORGE_LORD_SHOP", "" },
            { "entry", "", "", "NC_FORGE_LORD_ACCEPTED_BOOKS", "" },
            { "entry", "forge_of_wonders_tradeables", "", "", "" },
        },
    },
}
