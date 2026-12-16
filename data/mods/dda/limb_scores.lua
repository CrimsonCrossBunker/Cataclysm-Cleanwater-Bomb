local ccb = require("ccb")
local content = ccb.content

local function register_entries(entries)
    for _, spec in ipairs(entries) do
        content.add(content.LimbScore(spec))
    end
end

register_entries {
    -- Native limb-score definitions
    {
        id = "manip",
        name = "Manipulation",
        affected_by_wounds = true,
        affected_by_encumbrance = true,
    },
    {
        id = "lift",
        name = "Lifting",
        affected_by_wounds = true,
        affected_by_encumbrance = false,
    },
    {
        id = "grip",
        name = "Grip Strength",
        affected_by_wounds = true,
        affected_by_encumbrance = true,
    },
    {
        id = "block",
        name = "Blocking",
        affected_by_wounds = true,
        affected_by_encumbrance = true,
    },
    {
        id = "breathing",
        name = "Breathing",
        affected_by_wounds = true,
        affected_by_encumbrance = true,
    },
    {
        id = "vision",
        name = "Vision",
        affected_by_wounds = true,
        affected_by_encumbrance = true,
    },
    {
        id = "night_vis",
        name = "Night vision",
        affected_by_wounds = true,
        affected_by_encumbrance = true,
    },
    {
        id = "reaction",
        name = "Reaction",
        affected_by_wounds = true,
        affected_by_encumbrance = true,
    },
    {
        id = "move_speed",
        name = "Movement speed",
        affected_by_wounds = true,
        affected_by_encumbrance = true,
    },
    {
        id = "balance",
        name = "Balance",
        affected_by_wounds = false,
        affected_by_encumbrance = true,
    },
    {
        id = "footing",
        name = "Footing",
        affected_by_wounds = true,
        affected_by_encumbrance = true,
    },
    {
        id = "consume_solid",
        name = "Consume (Solid)",
        affected_by_wounds = true,
        affected_by_encumbrance = false,
    },
    {
        id = "consume_liquid",
        name = "Consume (Liquid)",
        affected_by_wounds = true,
        affected_by_encumbrance = false,
    },
    {
        id = "swim",
        name = "Swimming",
        affected_by_wounds = true,
        affected_by_encumbrance = true,
    },
    {
        id = "crawl",
        name = "Crawling",
        affected_by_wounds = true,
        affected_by_encumbrance = true,
    },
}
