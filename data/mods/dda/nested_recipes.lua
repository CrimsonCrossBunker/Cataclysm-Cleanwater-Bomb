local ccb = require("ccb")
local content = ccb.content

local function add_group(options, recipes, optional_recipes)
    local group = content.NestedRecipeCategory(options)
    for _, recipe_id in ipairs(recipes) do
        group:recipe(recipe_id)
    end
    if optional_recipes then
        for _, recipe_id in ipairs(optional_recipes) do
            group:recipe(recipe_id, true)
        end
    end
    content.add(group)
end

require("nested_recipes_early_arms_plate_armor")(add_group)
require("nested_recipes_survivor_gear_materials")(add_group)
require("nested_recipes_helms_blades_gambesons")(add_group)
require("nested_recipes_brigandine_spears_apparel")(add_group)
require("nested_recipes_ammunition_preserved_food")(add_group)
