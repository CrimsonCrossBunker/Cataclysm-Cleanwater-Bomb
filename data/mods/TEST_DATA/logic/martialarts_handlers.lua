local ccb = require("ccb")
local services = ccb.services

local function has_effect(creature, effect_id)
    local res = services.effects.has(creature, services.types.id("effect", effect_id))
    return res.ok and res.value == true
end

local function has_flag_text(creature, flag)
    local res = services.creatures.has_flag_text(creature, flag)
    return res.ok and res.value == true
end

local STUN_EXCLUDED_SPECIES = {
    "ZOMBIE",
    "NETHER",
    "NETHER_EMANATION",
    "LEECH_PLANT",
    "MIGO",
    "SLIME",
    "FUNGUS",
    "PLANT",
    "ROBOT",
    "CYBORG",
    "HALLUCINATION",
    "HORROR",
    "ABERRATION",
    "KRAKEN",
}

ccb.runtime.handler("test_tech_condition_sweep", function(payload)
    if not payload or not payload.attacker or not payload.target then
        return false
    end
    if (payload.attacker_size or 0) + 1 < (payload.target_size or 0) then
        return false
    end
    if (payload.target_size or 0) == 1 then
        return false
    end
    if has_effect(payload.target, "downed") then
        return false
    end
    if payload.target_bodytype ~= "human" and payload.target_bodytype ~= "angel" then
        return false
    end
    return (not has_flag_text(payload.target, "FLIES")) or has_flag_text(payload.target, "DISABLE_FLIGHT")
end)

ccb.runtime.handler("test_tech_condition_stun", function(payload)
    if not payload or not payload.attacker or not payload.target then
        return false
    end
    if (payload.attacker_size or 0) + 1 < (payload.target_size or 0) then
        return false
    end
    if has_effect(payload.target, "stunned") then
        return false
    end
    for _, species_name in ipairs(STUN_EXCLUDED_SPECIES) do
        local res = services.creatures.has_species(payload.target, services.types.id("species", species_name))
        if res.ok and res.value then
            return false
        end
    end
    return true
end)

ccb.runtime.handler("test_tech_condition_knockback", function(payload)
    if not payload or not payload.attacker or not payload.target then
        return false
    end
    if (payload.attacker_size or 0) + 1 < (payload.target_size or 0) then
        return false
    end
    if has_effect(payload.target, "downed") then
        return false
    end
    local grab_contested = has_flag_text(payload.target, "GRAB_FILTER") and has_flag_text(payload.attacker, "GRAB")
    if grab_contested then
        return math.random(1, 20) + (payload.attacker_strength or 0) > (payload.target_grab_strength or 0)
    end
    return true
end)
