local ccb = require("ccb")
local content = ccb.content

local function replace_attack_vectors(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.AttackVector(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.replace(entry)
    end
end

replace_attack_vectors {
    {
        id = "vector_wing_slap",
        weapon = false,
        strict_limbs = false,
        armor_bonus = true,
        encumbrance_limit = 100,
        health_percent_limit = 10,
        calls = {
            { "limb", "arm_wing_bird_l" },
            { "limb", "arm_wing_bird_r" },
            { "contact", "arm_wing_bird_lower_r" },
            { "contact", "arm_wing_bird_lower_l" },
        },
    },
}
