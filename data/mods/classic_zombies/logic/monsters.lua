local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services

local GRABBED_BODY_PARTS = { "arm_r", "arm_l", "head", "torso", "leg_l", "leg_r" }

local function safe_id(kind, name)
    local ok, gid = pcall(services.types.id, kind, name)
    if not ok or not gid or not gid:is_valid() then
        return nil
    end
    return gid
end

local function has_effect(actor, eff_id, bp_id)
    if not actor then
        return false
    end
    local eff_gid = safe_id("effect", eff_id)
    if not eff_gid then
        return false
    end
    local bp_gid = nil
    if bp_id ~= nil then
        bp_gid = safe_id("body_part", bp_id)
        if not bp_gid then
            return false
        end
    end
    local res = services.effects.has(actor, eff_gid, bp_gid, nil)
    return res.ok and res.value == true
end

local function is_grabbed_on_limb_or_torso(target)
    for _, bp in ipairs(GRABBED_BODY_PARTS) do
        if has_effect(target, "grabbed", bp) then
            return true
        end
    end
    return false
end

local function nearby_zombie_count(target)
    local snap = services.creatures.snapshot(target)
    local pos = snap.ok and snap.value and snap.value.position or nil
    if not pos then
        return 0
    end
    local zombie_species = safe_id("species", "ZOMBIE")
    if not zombie_species then
        return 0
    end
    local res = services.monsters.count_species_nearby(pos, { zombie_species }, {
        radius = 1,
        attitude = "both",
    })
    return (res.ok and res.value) or 0
end

hooks.define {
    id = "classic_zombies:monsters.zombie_drag_down_ready",
    kind = "query",
    params = {
        target = "creature?",
    },
    run = function(p)
        if not p.target then
            return false
        end
        return is_grabbed_on_limb_or_torso(p.target)
            and nearby_zombie_count(p.target) >= 3
            and not has_effect(p.target, "downed", nil)
    end,
}

hooks.define {
    id = "classic_zombies:monsters.zombie_pile_on_ready",
    kind = "query",
    params = {
        target = "creature?",
    },
    run = function(p)
        if not p.target then
            return false
        end
        return is_grabbed_on_limb_or_torso(p.target)
            and has_effect(p.target, "downed", nil)
    end,
}

ccb.runtime.handler("mon_when_zombie_attacks_zombie_drag_down_effect_grabbed_body_part", function(payload)
    return hooks.query("classic_zombies:monsters.zombie_drag_down_ready", {
        target = payload and payload.target or nil,
    })
end)

ccb.runtime.handler("mon_when_zombie_attacks_zombie_pile_on_effect_grabbed_body_part", function(payload)
    return hooks.query("classic_zombies:monsters.zombie_pile_on_ready", {
        target = payload and payload.target or nil,
    })
end)
