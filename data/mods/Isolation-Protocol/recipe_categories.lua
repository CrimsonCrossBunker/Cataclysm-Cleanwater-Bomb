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
        id = "CC_OUROBOROS",
        hidden = false,
        practice = false,
        building = false,
        wildcard = false,
        calls = {
            { "subcategory", "CSC_ALL" },
            { "subcategory", "CSC_OUROBOROS_RANGED" },
            { "subcategory", "CSC_OUROBOROS_AMMO" },
            { "subcategory", "CSC_OUROBOROS_MAGAZINES" },
        },
    },
}
