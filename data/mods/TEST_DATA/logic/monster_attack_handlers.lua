local ccb = require("ccb")
local services = ccb.services

ccb.runtime.handler("test_monster_attack_conditions_1", function(payload)
    local attacker = payload and payload.attacker
    if not attacker then
        return false
    end
    local took_flumed = services.types.id("effect", "took_flumed")
    local attacker_flumed = services.effects.has(attacker, took_flumed)
    if attacker_flumed.ok and attacker_flumed.value then
        return true
    end
    local target = payload.target
    if not target then
        return false
    end
    local bleed = services.types.id("effect", "bleed")
    local attacker_bleeding = services.effects.has(attacker, bleed)
    if not (attacker_bleeding.ok and attacker_bleeding.value) then
        return false
    end
    local target_flumed = services.effects.has(target, took_flumed)
    if target_flumed.ok and target_flumed.value then
        return false
    end
    local snap = services.creatures.snapshot(attacker)
    if not (snap.ok and snap.value and snap.value.outside) then
        return false
    end
    local tough_feet = services.creatures.has_flag_text(target, "TOUGH_FEET")
    return tough_feet.ok and tough_feet.value == true
end)
