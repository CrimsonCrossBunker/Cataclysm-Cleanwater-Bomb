local ccb = require("ccb")
local content = ccb.content
local services = ccb.services

local function actor_var_equals(actor, key, expected)
    if not actor then
        return false
    end
    local res = services.variables.get_string(actor, key)
    return res.ok and res.value and res.value.exists and res.value.value == expected
end

ccb.runtime.handler("test_shop_rate_bow_saw_eater", function(payload)
    return actor_var_equals(payload and payload.shopkeeper, "bool_dinner_bow_saw_eater", "yes")
end)

ccb.runtime.handler("test_blacklist_bow_saw_hater", function(payload)
    return actor_var_equals(payload and payload.shopkeeper, "bool_bigotry_hates_bow_saws", "yes")
end)

ccb.runtime.handler("test_npc_trader_tools_access", function(payload)
    return actor_var_equals(payload and payload.customer, "bool_test_tools_access", "yes")
end)

ccb.runtime.handler("test_npc_trader_multitool_access", function(payload)
    return actor_var_equals(payload and payload.customer, "bool_test_multitool_access", "yes")
end)

ccb.runtime.handler("test_npc_trader_vegan_pants", function(payload)
    return actor_var_equals(payload and payload.shopkeeper, "bool_preference_vegan", "yes")
end)

local function add_base_shop_rate_entries(rates)
    rates
        :entry("bow_saw", "", "", "", 2)
        :entry("bow_saw", "", "", "", 99, "test_shop_rate_bow_saw_eater")
        :entry("", "currency", "", "", 10)
        :entry("", "", "test_event_item_spawn", "", 100)
        :entry("", "tools", "test_event_item_spawn", "", 50)
end

local base_rates = content.ShopkeeperConsumptionRates {
    id = "test_base_shop_rates",
    default_rate = 5,
    junk_threshold_cents = 10,
}
add_base_shop_rate_entries(base_rates)
content.add(base_rates)

local shop_rates = content.ShopkeeperConsumptionRates {
    id = "test_shop_rates",
    default_rate = 5,
    junk_threshold_cents = 10,
}
add_base_shop_rate_entries(shop_rates)
shop_rates:entry("FMCNote", "", "", "", 25)
content.add(shop_rates)

local blacklist = content.ShopkeeperBlacklist {
    id = "test_blacklist",
}
blacklist:entry("bow_saw", "", "", "", nil, "test_blacklist_bow_saw_hater")
content.add(blacklist)

content.add(content.NpcClass {
    id = "test_npc_trader_class",
    name = content.text_without_extraction("test_npc_trader"),
    job_description = content.text_without_extraction("I am testing bugs"),
    sells_belongings = false,
    consumption_rates = "test_shop_rates",
    blacklist = "test_blacklist",
    restock_minutes = 99 * 24 * 60,
    shop_groups = {
        { id = "test_event_item_spawn" },
        { id = "test_tools_group", condition_handler = "test_npc_trader_tools_access" },
        { id = "test_multitool_group", strict = true, condition_handler = "test_npc_trader_multitool_access" },
    },
    price_rules = {
        { item = "test_pants_fur", markup = -100, condition_handler = "test_npc_trader_vegan_pants" },
        { item = "battery", price = 100 },
    },
})

content.add(content.Npc {
    id = "test_npc_trader",
    class = "test_npc_trader_class",
    faction = "debuggers",
    attitude = 1,
    mission = "SHOPKEEP",
    chat = "TALK_TEST_START",
})
