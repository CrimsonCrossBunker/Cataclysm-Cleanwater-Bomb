local ccb = require("ccb")
local services = ccb.services
local E = require("eoc_runtime")
local H = E.H

ccb.runtime.handler("mon_when_zombie_attacks_zombie_drag_down_effect_grabbed_body_part_2", function(payload)
    local ctx = E.H.ctx_new(payload and payload.attacker or nil, payload and payload.target or nil, {})
    return ((H.has_effect(H.npc(ctx), "grabbed", "arm_r")) or (H.has_effect(H.npc(ctx), "grabbed", "arm_l")) or (H.has_effect(H.npc(ctx), "grabbed", "head")) or (H.has_effect(H.npc(ctx), "grabbed", "torso")) or (H.has_effect(H.npc(ctx), "grabbed", "leg_l")) or (H.has_effect(H.npc(ctx), "grabbed", "leg_r"))) and (H.species_nearby(H.npc(ctx), { "ZOMBIE" }, 1, nil) >= 3) and (not (H.has_effect(H.npc(ctx), "downed")))
end)
ccb.runtime.handler("mon_when_zombie_attacks_zombie_pile_on_effect_grabbed_body_part_2", function(payload)
    local ctx = E.H.ctx_new(payload and payload.attacker or nil, payload and payload.target or nil, {})
    return ((H.has_effect(H.npc(ctx), "grabbed", "arm_r")) or (H.has_effect(H.npc(ctx), "grabbed", "arm_l")) or (H.has_effect(H.npc(ctx), "grabbed", "head")) or (H.has_effect(H.npc(ctx), "grabbed", "torso")) or (H.has_effect(H.npc(ctx), "grabbed", "leg_l")) or (H.has_effect(H.npc(ctx), "grabbed", "leg_r"))) and (H.has_effect(H.npc(ctx), "downed"))
end)
