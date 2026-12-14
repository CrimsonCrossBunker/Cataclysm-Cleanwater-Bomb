local ccb = require("ccb")
local content = ccb.content

local function register_recipe_groups(entries)
    for _, spec in ipairs(entries) do
        local opts = {}
        for k, v in pairs(spec) do
            if k ~= "calls" then
                opts[k] = v
            end
        end
        local entry = content.RecipeGroup(opts)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

register_recipe_groups(require("recipe_groups.basecamp_crafting"))
register_recipe_groups(require("recipe_groups.basecamp_misc_and_hacking"))
