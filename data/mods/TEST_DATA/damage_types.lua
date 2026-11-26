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

do
    local definition = content.DamageType {
        id = "test_fire",
        name = content.text("test fire"),
        magic_color = "red_red",
        physical = false,
    }
    definition:immune_character_flag("HEAT_IMMUNE")
    definition:immune_monster_flag("FIREPROOF")
    definition:on_hit("test_fire_on_hit")
    definition:on_damage("test_fire_on_damage")
    content.replace(definition)
end
