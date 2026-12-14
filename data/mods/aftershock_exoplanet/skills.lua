local ccb = require("ccb")
local content = ccb.content

local function add_skills(entries)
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
        content.add(entry)
    end
end

add_skills {
    {
        id = "smartgun",
        name = ccb.content.text("smart guns"),
        description = ccb.content.text("Back in the 21st century marksmanship was an art whose mastery meant arduous years of constant training and preparation.  There are computers for that now."),
        display_category = "display_ranged",
        sort_rank = 10500,
        teachable = true,
        obsolete = false,
        consumes_focus = true,
        calls = {
            { "tag", "combat_skill" },
            { "companion_practice", "combat", 25 },
            { "attack_time", 20, 30, 1 },
            { "companion_rank_factors", 0, 0, 0 },
        },
    },
    {
        id = "metaphysics",
        name = ccb.content.text("metaphysics"),
        description = ccb.content.text("Your ability to manipulate psionic energy."),
        display_category = "display_ranged",
        sort_rank = 14500,
        teachable = true,
        obsolete = false,
        consumes_focus = true,
        calls = { { "companion_rank_factors", 0, 0, 0 } },
    },
}
