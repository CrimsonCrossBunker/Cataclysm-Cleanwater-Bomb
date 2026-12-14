local ccb = require("ccb")
local content = ccb.content

local function add_skills(entries)
    for _, spec in ipairs(entries) do
        if not spec.unless_mod or not content.is_mod_active(spec.unless_mod) then
            local fields = {}
            for key, value in pairs(spec) do
                if key ~= "calls" and key ~= "unless_mod" then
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
end

add_skills {
    {
        unless_mod = "magiclysm",
        id = "spellcraft",
        name = ccb.content.text("sorcery"),
        description = ccb.content.text("Your ability to control the hidden forces behind reality."),
        display_category = "display_ranged",
        sort_rank = 14500,
        teachable = true,
        obsolete = false,
        consumes_focus = true,
        calls = { { "companion_rank_factors", 0, 0, 0 } },
    },
}
