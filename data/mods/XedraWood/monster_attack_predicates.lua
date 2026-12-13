local ccb = require("ccb")
local services = ccb.services

local function checked(result)
    if not result.ok then
        error(result.error.message)
    end
    return result.value
end

local function flag(creature, name)
    return checked(services.creatures.has_flag_text(creature, name))
end

local function species(creature, name)
    local id = services.types.id("species", name)
    return id:is_valid() and checked(services.creatures.has_species(creature, id))
end

local function intensity(creature, name, body_part)
    local part = body_part and services.types.id("body_part", body_part)
    return checked(services.effects.exact_intensity(creature, services.types.id("effect", name), part))
end

ccb.runtime.handler("allow_hollow_hunter_hollow_one_weapon_knife", function(attack)
    return intensity(attack.attacker, "maimed_arm") == nil
        and intensity(attack.attacker, "disarmed") == nil
end)

ccb.runtime.handler("allow_jabberwock_bite_jabberwock_1", function(attack)
    return flag(attack.attacker, "GRAB_FILTER")
        and flag(attack.target, "GRAB")
end)

ccb.runtime.handler("allow_mi_go_telepath_psi_mi_go_telepath1_blast", function(attack)
    return not flag(attack.attacker, "NO_PSIONICS")
        and not species(attack.target, "ROBOT")
        and not species(attack.target, "ROBOT_FLYING")
        and not species(attack.target, "NETHER_EMANATION")
        and not species(attack.target, "LEECH_PLANT")
        and not species(attack.target, "WORM")
        and not species(attack.target, "FUNGUS")
        and not species(attack.target, "SLIME")
end)

ccb.runtime.handler("allow_skeleton_animated_scratch", function(attack)
    return not (intensity(attack.attacker, "maimed_arm") == nil
        and intensity(attack.attacker, "disarmed") == nil)
end)

ccb.runtime.handler("allow_transcendant_alpha_psion_psi_transcendant_alpha_heightened_reflexes", function(attack)
    return not flag(attack.attacker, "NO_PSIONICS")
        and intensity(attack.attacker, "effect_monster_heightened_reflex_enhanced") == nil
end)

ccb.runtime.handler("allow_treant_crush", function(attack)
    return flag(attack.attacker, "GRAB_FILTER")
end)

ccb.runtime.handler("monster_attack_armed", function(attack)
    return intensity(attack.attacker, "maimed_arm") == nil
        and intensity(attack.attacker, "disarmed") == nil
end)

ccb.runtime.handler("monster_attack_psionics_available", function(attack)
    return not flag(attack.attacker, "NO_PSIONICS")
end)

local GRAB_LIMB_PARTS = { "arm_r", "arm_l", "head", "torso", "leg_l", "leg_r" }

local function has_effect(creature, eff_name, bp_name)
    if not creature then
        return false
    end
    local ok_e, eff_id = pcall(services.types.id, "effect", eff_name)
    if not ok_e or not eff_id or not eff_id:is_valid() then
        return false
    end
    local bp_id = nil
    if bp_name then
        local ok_b, gid = pcall(services.types.id, "body_part", bp_name)
        if not ok_b or not gid or not gid:is_valid() then
            return false
        end
        bp_id = gid
    end
    local r = services.effects.has(creature, eff_id, bp_id)
    return r.ok and r.value == true
end

local function has_grabbed_limb(target)
    for i = 1, #GRAB_LIMB_PARTS do
        if has_effect(target, "grabbed", GRAB_LIMB_PARTS[i]) then
            return true
        end
    end
    return false
end

local function zombie_species_nearby(target, radius)
    if not target then
        return 0
    end
    local snap = services.creatures.snapshot(target)
    if not (snap.ok and snap.value and snap.value.position) then
        return 0
    end
    local ok_s, zombie_id = pcall(services.types.id, "species", "ZOMBIE")
    if not ok_s or not zombie_id or not zombie_id:is_valid() then
        return 0
    end
    local r = services.monsters.count_species_nearby(snap.value.position, { zombie_id }, {
        radius = radius,
        attitude = "both",
    })
    return (r.ok and r.value) or 0
end

ccb.runtime.handler("mon_when_zombie_attacks_zombie_drag_down_effect_grabbed_body_part_2", function(attack)
    local target = attack and attack.target or nil
    if not target then
        return false
    end
    return has_grabbed_limb(target)
        and zombie_species_nearby(target, 1) >= 3
        and not has_effect(target, "downed")
end)

ccb.runtime.handler("mon_when_zombie_attacks_zombie_pile_on_effect_grabbed_body_part_2", function(attack)
    local target = attack and attack.target or nil
    if not target then
        return false
    end
    return has_grabbed_limb(target) and has_effect(target, "downed")
end)
