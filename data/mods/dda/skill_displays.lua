local ccb = require("ccb")
local content = ccb.content

local function register_entries(entries)
    for _, spec in ipairs(entries) do
        content.add(content.SkillDisplay(spec))
    end
end

register_entries {
    -- Native skill display categories
    {
        id = "display_melee",
        label = ccb.content.text("Melee skills"),
    },
    {
        id = "display_ranged",
        label = ccb.content.text("Ranged skills"),
    },
    {
        id = "display_crafting",
        label = ccb.content.text("Crafting skills"),
    },
    {
        id = "display_interaction",
        label = ccb.content.text("Interaction skills"),
    },
}
