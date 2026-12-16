local ccb = require("ccb")
local content = ccb.content

local function add_attack_vectors(entries)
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
        content.add(entry)
    end
end

add_attack_vectors {
    {
        id = "vector_salamander_wing_slap",
        weapon = false,
        strict_limbs = false,
        armor_bonus = true,
        encumbrance_limit = 100,
        health_percent_limit = 10,
        calls = {
            { "limb", "salamander_wing_r" },
            { "limb", "salamander_wing_l" },
            { "contact", "salamander_wing_subpart_r" },
            { "contact", "salamander_wing_subpart_l" },
        },
    },
    {
        id = "vector_strix_wing_slap",
        weapon = false,
        strict_limbs = false,
        armor_bonus = true,
        encumbrance_limit = 100,
        health_percent_limit = 10,
        calls = {
            { "limb", "wing_strix_r" },
            { "limb", "wing_strix_l" },
            { "contact", "wing_strix_lower_l" },
            { "contact", "wing_strix_lower_r" },
        },
    },
}
