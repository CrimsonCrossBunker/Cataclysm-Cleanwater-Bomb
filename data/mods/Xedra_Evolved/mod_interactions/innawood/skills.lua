local ccb = require("ccb")
local content = ccb.content

local function replace_skills(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.Skill(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.replace(entry)
    end
end

replace_skills {
    {
        id = "deduction",
        name = ccb.content.text("occult"),
        description = ccb.content.text("Your knowledge of spirits, the unseen world, and other mystical topics, occult is a path to abilities many might consider to be unnatural."),
        display_category = "display_interaction",
        sort_rank = 26500,
        teachable = true,
        obsolete = false,
        consumes_focus = true,
        calls = {
            { "tag", "combat_skill" },
            { "companion_practice", "speech", 1 },
            { "companion_practice", "devices", 1 },
            { "attack_time", 60, 200, 14 },
            { "companion_rank_factors", 0, 0, 1 },
        },
    },
}
