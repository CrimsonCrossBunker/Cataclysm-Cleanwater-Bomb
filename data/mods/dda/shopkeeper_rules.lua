local ccb = require("ccb")
local content = ccb.content

local function register_entries(entries)
    for _, spec in ipairs(entries) do
        local opts = {}
        for k, v in pairs(spec) do
            if k ~= "calls" and k ~= "ctor" then
                opts[k] = v
            end
        end
        local entry = content[spec.ctor or "ShopkeeperBlacklist"](opts)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

register_entries {
    -- Native shopkeeper blacklist/whitelist definitions
    {
        id = "rubik_shopkeep_blacklist",
        calls = {
            { "entry", "", "", "exodii_do_not_buy_currency_blacklist", ccb.content.text("Will not accept currency") },
            { "entry", "", "", "exodii_do_not_buy_ammo_blacklist", "" },
            { "entry", "", "clothing", "", "" },
            { "entry", "", "", "SUS_bathroom_sink", "" },
            { "entry", "", "", "exodii_unwanted_bathroom_medicine", "" },
            { "entry", "", "", "exodii_do_not_pay_extra_for_exodii_metal", "" },
            { "entry", "", "", "exodii_do_not_pay_extra_for_makeshift_medicine", "" },
            { "entry", "", "", "SUS_toilet", "" },
            { "entry", "", "", "SUS_bathroom_cabinet", "" },
            { "entry", "", "", "SUS_dishes", "" },
            { "entry", "", "", "SUS_cookware", "" },
            { "entry", "", "", "SUS_utensils", "" },
            { "entry", "", "", "SUS_junk_drawer", "" },
            { "entry", "", "", "SUS_junk_drawer_messy", "" },
            { "entry", "", "", "SUS_junk_drawer_artsy", "" },
            { "entry", "", "", "SUS_kitchen_sink", "" },
            { "entry", "", "", "Exodii_mod_blacklist_items", "" },
        },
    },
    {
        id = "cyborg_type_9_shopkeep_blacklist",
        calls = {
            { "entry", "", "", "exodii_do_not_buy_currency_blacklist", ccb.content.text("Will not accept currency") },
            { "entry", "", "", "exodii_do_not_buy_ammo_blacklist", "" },
            { "entry", "", "clothing", "", "" },
            { "entry", "", "", "SUS_bathroom_sink", "" },
            { "entry", "", "", "exodii_unwanted_bathroom_medicine", "" },
            { "entry", "", "", "exodii_do_not_pay_extra_for_exodii_metal", "" },
            { "entry", "", "", "exodii_do_not_pay_extra_for_makeshift_medicine", "" },
            { "entry", "", "", "SUS_toilet", "" },
            { "entry", "", "", "SUS_bathroom_cabinet", "" },
            { "entry", "", "", "SUS_dishes", "" },
            { "entry", "", "", "SUS_cookware", "" },
            { "entry", "", "", "SUS_utensils", "" },
            { "entry", "", "", "SUS_junk_drawer", "" },
            { "entry", "", "", "SUS_junk_drawer_messy", "" },
            { "entry", "", "", "SUS_junk_drawer_artsy", "" },
            { "entry", "", "", "SUS_kitchen_sink", "" },
        },
    },
    { id = "LUMBERMILL_MERCHANT_blacklist", calls = { { "entry", "", "", "LUMBERMILL_MERCHANT_trade", "" } } },
    {
        id = "robofac_blacklist",
        calls = {
            { "entry", "", "", "NC_ROBOFAC_gear", ccb.content.text("Will not buy back their own gear") },
            { "entry", "", "clothing", "", ccb.content.text("The Hub has no interest in this") },
            { "entry", "", "", "novels", ccb.content.text("The Hub has no interest in this") },
            { "entry", "", "", "novel_pulp", ccb.content.text("The Hub has no interest in this") },
            { "entry", "", "", "literature", ccb.content.text("The Hub has no interest in this") },
            { "entry", "", "", "cookbooks", ccb.content.text("The Hub has no interest in this") },
            { "entry", "", "", "religious_books", ccb.content.text("The Hub has no interest in this") },
            { "entry", "", "", "nonfiction_hardback_fluff", ccb.content.text("The Hub has no interest in this") },
            { "entry", "", "", "SUS_book_nonf_hard_homemk", ccb.content.text("The Hub has no interest in this") },
            { "entry", "", "", "SUS_book_nonf_soft", ccb.content.text("The Hub has no interest in this") },
            { "entry", "", "", "SUS_book_nonf_hard_dodge", ccb.content.text("The Hub has no interest in this") },
            { "entry", "", "", "SUS_book_fict_soft_ya", ccb.content.text("The Hub has no interest in this") },
            { "entry", "", "", "book_judaica_hardcover", ccb.content.text("The Hub has no interest in this") },
            { "entry", "", "", "book_judaica_softcover", ccb.content.text("The Hub has no interest in this") },
            { "entry", "", "", "theater_props", ccb.content.text("The Hub has no interest in this") },
            { "entry", "", "", "phonebook", ccb.content.text("The Hub has no interest in this") },
            { "entry", "", "", "boxing_books", ccb.content.text("The Hub has no interest in this") },
            { "entry", "", "", "games", ccb.content.text("The Hub has no interest in this") },
            { "entry", "", "", "SUS_bathroom_sink", ccb.content.text("The Hub has no interest in this") },
            { "entry", "", "", "SUS_bathroom_medicine", ccb.content.text("The Hub has no interest in this") },
            { "entry", "", "", "SUS_toilet", ccb.content.text("The Hub has no interest in this") },
            { "entry", "", "", "SUS_bathroom_cabinet", ccb.content.text("The Hub has no interest in this") },
            { "entry", "", "", "SUS_dishes", ccb.content.text("The Hub has no interest in this") },
            { "entry", "", "", "SUS_cookware", ccb.content.text("The Hub has no interest in this") },
            { "entry", "", "", "SUS_utensils", ccb.content.text("The Hub has no interest in this") },
            { "entry", "", "", "SUS_junk_drawer", ccb.content.text("The Hub has no interest in this") },
            { "entry", "", "", "SUS_kitchen_sink", ccb.content.text("The Hub has no interest in this") },
            { "entry", "", "", "stoner", ccb.content.text("The Hub has no interest in this") },
            { "entry", "", "", "SUS_oven", ccb.content.text("The Hub has no interest in this") },
            { "entry", "", "", "garden_shed", ccb.content.text("The Hub has no interest in this") },
        },
    },
    {
        id = "basic_shop_rates",
        default_rate = 5,
        junk_threshold_cents = 10,

        ctor = "ShopkeeperConsumptionRates",
        calls = { { "entry", "", "currency", "", "", 10 }, { "entry", "", "spare_parts", "", "", 100 } },
    },
    {
        id = "elvira_shop_rates",
        default_rate = 5,
        junk_threshold_cents = 10,

        ctor = "ShopkeeperConsumptionRates",
        calls = {
            { "entry", "", "currency", "", "", 10 },
            { "entry", "", "spare_parts", "", "", 100 },
            { "entry", "FMCNote", "", "", "", -1 },
        },
    },
    {
        id = "smokes_shop_rates",
        default_rate = 5,
        junk_threshold_cents = 10,

        ctor = "ShopkeeperConsumptionRates",
        calls = {
            { "entry", "", "currency", "", "", 10 },
            { "entry", "", "spare_parts", "", "", 100 },
            { "entry", "FMCNote", "", "", "", -1 },
        },
    },
}
