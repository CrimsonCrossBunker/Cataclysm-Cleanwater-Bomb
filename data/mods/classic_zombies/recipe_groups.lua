local ccb = require("ccb")
local content = ccb.content

local function replace_recipe_groups(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.RecipeGroup(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.replace(entry)
    end
end

replace_recipe_groups {
    {
        id = "hack_recipes_general",
        building_type = "BASE",
        calls = {
            { "recipe", "memory_card_unread_npc_hack", ccb.content.text(" Hack & Download: random data, SD-Memory card") },
        },
    },
    {
        id = "hack_recipes_science",
        building_type = "BASE",
        calls = {
            { "recipe", "memory_card_science_npc_hack", ccb.content.text(" Hack & Download: science data, SD-Memory card") },
        },
    },
}
