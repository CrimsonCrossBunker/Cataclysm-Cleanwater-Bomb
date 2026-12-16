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
        id = "spellcraft",
        name = ccb.content.text("spellcraft"),
        description = ccb.content.text("Your skill in the arcane.  Represents magic theory and all that entails.  A higher skill increases how quickly you can learn spells, and decreases their spell failure chance.  You learn this skill by studying books or spells."),
        display_category = "display_ranged",
        sort_rank = 14500,
        teachable = true,
        obsolete = false,
        consumes_focus = true,
        calls = {
            { "level_description", 0, ccb.content.text("You can't tell a spellbook from a cookbook."), ccb.content.text("If you know a single spell, it will probably fizzle, spark, and die in your hands.") },
            { "level_description", 1, ccb.content.text("You probably have a utility spell or another for cleaning or other every day activities."), ccb.content.text("You probably have one utility spell or another for cleaning or other every day activities.") },
            { "level_description", 3, ccb.content.text("You understand the basics of magical flow and may have studied the arcane in middle school."), ccb.content.text("You weave spells with deliberate care and can get reliable results.") },
            { "level_description", 5, ccb.content.text("You have probably attended formal arcane education and can dissect most magical structures with ease."), ccb.content.text("Your incantations flow naturally, you adapt to magical feedback with ease.") },
            { "level_description", 7, ccb.content.text("You grasp the underlying logic of the arcane and have worked in some thaumaturgy research."), ccb.content.text("You cast complex spells effortlessly, as if speaking a native tongue.") },
            { "level_description", 9, ccb.content.text("You've dissected more spell structures than you care to count, and probably even improved a few spells.") },
            { "level_description", 10, ccb.content.text("You would have been known as the foremost expert in magical knowledge, if anyone were still around to care, that is."), ccb.content.text("Magic obeys your will before you even voice it.") },
            { "companion_rank_factors", 0, 0, 0 },
        },
    },
}
