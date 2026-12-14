local ccb = require("ccb")
local content = ccb.content
local services = ccb.services

ccb.runtime.handler("test_fire_on_hit", function(payload)
    if payload and payload.source then
        services.variables.set(payload.source, "general_dmg_type_test_test_fire", "source")
    end
    if payload and payload.target then
        services.variables.set(payload.target, "general_dmg_type_test_test_fire", "target")
    end
end, 1)

ccb.runtime.handler("test_fire_on_damage", function(payload)
    if payload and payload.source then
        services.variables.set(payload.source, "test_bp", payload.body_part or "")
        services.variables.set(payload.source, "test_damage_taken", payload.damage_taken or 0)
        services.variables.set(payload.source, "test_total_damage", payload.total_damage or 0)
    end
end, 1)

local function replace_damage_types(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.DamageType(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.replace(entry)
    end
end

replace_damage_types {
    {
        id = "test_fire",
        name = content.text("test fire"),
        magic_color = "red_red",
        physical = false,
        calls = {
            { "immune_character_flag", "HEAT_IMMUNE" },
            { "immune_monster_flag", "FIREPROOF" },
            { "on_hit", "test_fire_on_hit" },
            { "on_damage", "test_fire_on_damage" },
        },
    },
}
