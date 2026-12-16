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
        id = "metaphysics",
        name = ccb.content.text("woo woo"),
        description = ccb.content.text("Crystals, meditation, astral projection, remote viewing, channeling, ESP; it's all real, man.  It all works if you believe."),
        display_category = "display_ranged",
        sort_rank = 14500,
        teachable = true,
        obsolete = false,
        consumes_focus = true,
        calls = { { "companion_rank_factors", 0, 0, 0 } },
    },
}
