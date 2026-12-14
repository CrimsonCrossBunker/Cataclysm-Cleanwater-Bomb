local ccb = require("ccb")
local content = ccb.content
local services = ccb.services

ccb.runtime.handler("test_faction_debuggers_nuclear_carafe_rule", function(payload)
    local shopkeeper = payload and payload.shopkeeper
    if not shopkeeper then
        return false
    end
    local res = services.variables.get_string(shopkeeper, "bool_allnighter_thirsty")
    return res.ok and res.value and res.value.exists and res.value.value == "yes"
end)

content.add(content.Faction {
    id = "debuggers",
    name = content.text_without_extraction("Brave Debuggers"),
    description = content.text_without_extraction("They debug so you don't have to."),
    likes = 1000,
    respects = 1000,
    known = true,
    size = 5,
    power = 9001,
    food_calories = 1,
    food_vitamins = {},
    wealth = 0,
    currency = "FMCNote",
    price_rules = {
        { item = "test_pants_fur", fixed_adjustment = 0 },
        {
            item = "test_nuclear_carafe",
            markup = 2.0,
            fixed_adjustment = 0.1,
            condition_handler = "test_faction_debuggers_nuclear_carafe_rule",
        },
        { item = "test_multitool", premium = 25, markup = 1.1 },
        { item = "log", price = 10000000 },
        { item = "scrap", price = 10000000 },
    },
})
