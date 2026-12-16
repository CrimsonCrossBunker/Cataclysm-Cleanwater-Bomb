local ccb = require("ccb")
local content = ccb.content

local function add_recipe_categories(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.RecipeCategory(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

add_recipe_categories {
    {
        id = "CC_PSIONIC",
        hidden = false,
        practice = false,
        building = false,
        wildcard = false,
        calls = {
            { "subcategory", "CSC_ALL" },
            { "subcategory", "CSC_PSIONIC_WEAPONS" },
            { "subcategory", "CSC_PSIONIC_ARMOR" },
            { "subcategory", "CSC_PSIONIC_MEDICAL" },
            { "subcategory", "CSC_PSIONIC_FOOD" },
            { "subcategory", "CSC_PSIONIC_TOOLS" },
            { "subcategory", "CSC_PSIONIC_PARTS" },
            { "subcategory", "CSC_PSIONIC_RITUALS" },
            { "subcategory", "CSC_PSIONIC_OTHER" },
        },
    },
}
