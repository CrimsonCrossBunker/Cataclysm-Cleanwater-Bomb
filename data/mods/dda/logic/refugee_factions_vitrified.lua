-- Eldritch stare, fear paralyze, and vitrified farm hooks.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services
local H = require("logic.shared.items_factions_helpers")

local ACTOR_PARAM = { actor = "creature?" }
local ACTOR_TARGET_PARAM = { actor = "creature?", target = "creature?" }

local VITRI_BORDER_TERRAINS = {
    t_quietfarm_border_ground = true,
    t_quietfarm_border_fence = true,
    t_quietfarm_border_fence_closed = true,
    t_quietfarm_border_fence_open = true,
}

local VITRI_FARM_LOCATIONS = {
    { key = "vitrified_farm_ground", terrain = "unvitrified_farm_0", dz = 6, update = "vitrified_farm_0" },
    { key = "vitrified_farm_upper", terrain = "unvitrified_farm_1", dz = 7, update = "vitrified_farm_1" },
    { key = "vitrified_farm_basement", terrain = "unvitrified_farm_neg_1", dz = 5, update = "vitrified_farm_-1" },
    { key = "vitrified_farm_roof", terrain = "unvitrified_farm_2", dz = 8, update = "vitrified_farm_2" },
    { key = "vitrified_sky_1", terrain = "unvitrified_farm_2", dz = 9, update = "vitrified_sky" },
    { key = "vitrified_apples", terrain = "unvitrified_orchard", dz = 6, update = "vitrified_orchard" },
    { key = "vitrified_apples_sky_lower", terrain = "unvitrified_orchard", dz = 7, update = "vitrified_orchard_sky" },
    { key = "vitrified_apples_sky_upper", terrain = "unvitrified_orchard", dz = 8, update = "vitrified_orchard_sky" },
    { key = "vitrified_sky_2", terrain = "unvitrified_orchard", dz = 9, update = "vitrified_sky" },
}

local VITRI_AMBIENT_TIERS = {
    [1] = { snippet = "Vitrifaction_Ambient_1", max_morale = 50, bonus = 3 },
    [2] = { snippet = "Vitrifaction_Ambient_2", max_morale = 99, bonus = 5 },
    [3] = { snippet = "Vitrifaction_Ambient_3", max_morale = 99, bonus = 7 },
    [4] = { snippet = "Vitrifaction_Ambient_4", max_morale = 99, bonus = 10 },
    [5] = { snippet = "Vitrifaction_Ambient_5", max_morale = 99, bonus = 15 },
    [6] = { snippet = "Vitrifaction_Ambient_6", max_morale = 99, bonus = 20 },
}

-- Fear paralyze & Eldritch stare

hooks.define {
    id = "dda:refugee_factions.fear_paralyze3",
    kind = "action",
    params = ACTOR_TARGET_PARAM,
    run = function(p)
        local actor, target = H.resolve_actor(p), H.resolve_target(p)
        local snap = H.char_snap(actor)
        local intel = (snap and snap.stats and snap.stats.intelligence) or 0
        if H.rand_int(0, 20) > intel then
            H.msg("The terrifying visage of the <npc_name> paralyzes you.", "bad", actor, target)
            H.add_effect(actor, "fearparalyze", 5)
            local speed = (snap and snap.movement and snap.movement.speed) or 0
            if actor then
                services.characters.adjust(actor, { moves = -math.floor(((4 * speed) / 100) * 100) })
            end
            return true
        end
        H.msg("You manage to avoid staring at the horrendous <npc_name>.", "neutral", actor, target)
        return false
    end,
}

hooks.define {
    id = "dda:refugee_factions.fear_paralyze2",
    kind = "action",
    params = ACTOR_TARGET_PARAM,
    run = function(p)
        local actor, target = H.resolve_actor(p), H.resolve_target(p)
        if H.has_worn_flag(actor, "PSYSHIELD_PARTIAL") and H.prob(1, 4) then
            H.msg("The <npc_name> probes your mind, but is rebuffed!", "neutral", actor, target)
            return true
        end
        hooks.call("dda:refugee_factions.fear_paralyze3", { actor = actor, target = target })
        return false
    end,
}

local function can_fear_paralyze(p)
    return not H.has_effect(H.resolve_actor(p), "fearparalyze")
end

hooks.define {
    id = "dda:refugee_factions.fear_paralyze",
    kind = "action",
    params = { actor = "creature?", target = "creature?", spell_level = "number?" },
    when = can_fear_paralyze,
    run = function(p)
        if not can_fear_paralyze(p) then return false end
        hooks.call("dda:refugee_factions.fear_paralyze2", { actor = H.resolve_actor(p), target = H.resolve_target(p) })
        return true
    end,
}

hooks.define {
    id = "dda:refugee_factions.stare_eff2",
    kind = "action",
    params = ACTOR_PARAM,
    run = function(p)
        local actor = H.resolve_actor(p)
        if H.effect_intensity(actor, "taint") >= 2 and H.prob(1, 2) then
            H.add_effect(actor, "hallu", H.rand_int(1500, 2100))
            return true
        end
        return false
    end,
}

hooks.define {
    id = "dda:refugee_factions.stare_eff3",
    kind = "action",
    params = ACTOR_PARAM,
    run = function(p)
        local actor = H.resolve_actor(p)
        if H.effect_intensity(actor, "taint") >= 3 and H.prob(1, 12) then
            H.add_effect(actor, "blind", H.rand_int(240, 300))
            H.msg("Your sight darkens as the visions overtake you!", "bad", actor)
            return true
        end
        return false
    end,
}

hooks.define {
    id = "dda:refugee_factions.stare_eff4",
    kind = "action",
    params = ACTOR_PARAM,
    run = function(p)
        local actor = H.resolve_actor(p)
        if H.effect_intensity(actor, "taint") == 4 and H.prob(1, 12) then
            H.add_effect(actor, "tindrift", 1)
            H.msg("Your sight darkens as the visions overtake you!", "bad", actor)
            return true
        end
        return false
    end,
}

hooks.define {
    id = "dda:refugee_factions.stare_eff",
    kind = "action",
    params = ACTOR_PARAM,
    run = function(p)
        local actor = H.resolve_actor(p)
        H.add_effect(actor, "taint", H.rand_int(120, 300), nil, H.effect_intensity(actor, "taint") + 1)
        hooks.call("dda:refugee_factions.stare_eff2", { actor = actor })
        hooks.call("dda:refugee_factions.stare_eff3", { actor = actor })
        hooks.call("dda:refugee_factions.stare_eff4", { actor = actor })
        return true
    end,
}

hooks.define {
    id = "dda:refugee_factions.stare2",
    kind = "action",
    params = ACTOR_TARGET_PARAM,
    run = function(p)
        local actor, target = H.resolve_actor(p), H.resolve_target(p)
        local vis = target and services.creatures.player_can_see(target) or nil
        if vis and vis.ok and vis.value == true then
            H.msg("The <npc_name> stares at you, and you shudder.", "bad", actor, target)
            hooks.call("dda:refugee_factions.stare_eff", { actor = actor })
            return true
        end
        H.msg("You feel like you're being watched, it makes you sick.", "bad", actor, target)
        hooks.call("dda:refugee_factions.stare_eff", { actor = actor })
        return false
    end,
}

hooks.define {
    id = "dda:refugee_factions.stare",
    kind = "action",
    params = { actor = "creature?", target = "creature?", spell_level = "number?" },
    run = function(p)
        local actor, target = H.resolve_actor(p), H.resolve_target(p)
        if H.has_worn_flag(actor, "DIMENSIONAL_ANCHOR") or H.has_flag(target, "DIMENSIONAL_ANCHOR") then
            H.msg("You feel a strange reverberation across your body.", "warning", actor, target)
            return true
        end
        hooks.call("dda:refugee_factions.stare2", { actor = actor, target = target })
        return false
    end,
}

-- Vitrified farm

local function can_quietfarm_nearby(p)
    local actor = H.resolve_actor(p)
    return (H.near_om_loc(actor, "unvitrified_farm_0", 1) or H.near_om_loc(actor, "unvitrified_orchard", 1))
        and H.var_num(actor, "vitri_glass_entered") < 1
end

hooks.define {
    id = "dda:refugee_factions.quietfarm_nearby",
    kind = "action",
    params = ACTOR_PARAM,
    when = can_quietfarm_nearby,
    run = function(p)
        if not can_quietfarm_nearby(p) then return false end
        local actor = H.resolve_actor(p)
        H.notice("<color_red>There is a soft, sonorous tone filling the air, like wind over brittle ice.  It sets your teeth on edge.</color>", actor)
        H.set_var(actor, "vitri_glass_entered", 1)
        H.set_var(actor, "back_from_vitri_glass", 0)
        return true
    end,
}

hooks.define {
    id = "dda:refugee_factions.quietfarm_nearby_popup_welcome_message",
    kind = "action",
    params = ACTOR_PARAM,
    run = function(p)
        H.notice("You arrive at the farmhouse, after what feels like an eternity.  It's not quite what you were expecting, but it's very peaceful.", H.resolve_actor(p))
        return true
    end,
}

hooks.define {
    id = "dda:refugee_factions.vitrified_farm_entry",
    kind = "action",
    params = ACTOR_PARAM,
    run = function(_p) return true end,
}

hooks.define {
    id = "dda:refugee_factions.vitrified_int_drain",
    kind = "action",
    params = ACTOR_PARAM,
    run = function(p)
        local actor = H.resolve_actor(p)
        if H.prob(1, 2) and H.var_num(actor, "vitri_glassed") >= 5 then
            local next_v = H.var_num(actor, "vitri_vitrified") + 1
            H.set_var(actor, "vitri_vitrified", next_v)
            H.add_effect(actor, "VITRIFYING", -1, nil, next_v)
            H.set_var(actor, "vitri_glassed", 0)
            return true
        end
        return false
    end,
}

hooks.define {
    id = "dda:refugee_factions.queue_vitrified_int_drain",
    kind = "action",
    params = ACTOR_PARAM,
    run = function(p)
        local actor = H.resolve_actor(p)
        hooks.schedule(1, "dda:refugee_factions.vitrified_int_drain", { actor = actor }, { scope = "character", actor = actor })
        return true
    end,
}

local function can_vitrified_farm_explore(p)
    return H.has_effect(H.resolve_actor(p), "VITRIFYING")
end

hooks.define {
    id = "dda:refugee_factions.vitrified_farm_explore",
    kind = "action",
    params = ACTOR_PARAM,
    when = can_vitrified_farm_explore,
    run = function(p)
        if not can_vitrified_farm_explore(p) then return false end
        local actor = H.resolve_actor(p)
        hooks.schedule(60, "dda:refugee_factions.vitrified_farm_explore", { actor = actor }, { scope = "character", actor = actor })
        local tier = math.floor(H.var_num(actor, "vitri_vitrified"))
        local spec = VITRI_AMBIENT_TIERS[tier]
        if spec then
            services.messages.add(services.snippets.native_random(spec.snippet) or "", "good")
            H.set_var(actor, "vitri_glassed", H.var_num(actor, "vitri_glassed") + 1)
            local mg = H.safe_id("morale", "morale_vitri_placid")
            if actor and mg then
                services.morale.add(actor, mg, spec.bonus, spec.max_morale, {
                    duration = services.time.duration(1, "hour"),
                    decay_start = services.time.duration(30, "minute"),
                })
            end
            hooks.call("dda:refugee_factions.queue_vitrified_int_drain", { actor = actor })
        elseif tier == 7 then
            ccb.presentation.notice(services.snippets.native_random("Vitrifaction_Final") or "")
            H.set_entity_hp(actor, "ALL", 0, "=")
        end
        return true
    end,
}

local function at_unvitrified_farm(actor)
    return H.at_om_location(actor, "unvitrified_farm_0") or H.at_om_location(actor, "unvitrified_orchard")
end

hooks.define {
    id = "dda:refugee_factions.vitrified_farm_init",
    kind = "action",
    params = ACTOR_PARAM,
    run = function(p)
        local actor = H.resolve_actor(p)
        local pos = H.creature_pos(actor)
        local terr = pos and services.gameplay.environment.terrain_id(pos) or ""
        local can_enter = at_unvitrified_farm(actor)
            and not H.has_effect(actor, "VITRIFYING")
            and not H.has_trait(actor, "NOT_GLASS")
            and not VITRI_BORDER_TERRAINS[terr]
            and H.var_num(actor, "vitri_glass_entered") < 2
        if can_enter then
            services.world.override_place_name(H.global_str("place_name", "Quiet Farmhouse"), services.time.duration_from_turns(86400))
            services.weather.override_light(70, services.time.duration_from_turns(86400), "vitrified_farm_escape_key")
            for _, bp in ipairs({ "head", "torso", "arm_l", "arm_r", "leg_l", "leg_r" }) do
                H.set_var(actor, "glass_health_" .. bp, H.entity_hp(actor, bp, false))
            end
            local snap = H.char_snap(actor)
            H.set_var(actor, "glass_sleepiness", (snap and snap.needs and snap.needs.sleepiness) or 0)
            for i = 1, #VITRI_FARM_LOCATIONS do
                local vspec = VITRI_FARM_LOCATIONS[i]
                local loc = H.find_location(actor, {
                    om_sel = { terrain = vspec.terrain },
                    om_opts = { z = 0, min_distance = 0 },
                    adj = { dx = 0, dy = 0, dz = vspec.dz },
                    z_ovr = true,
                })
                if loc then
                    H.set_global(vspec.key, loc)
                    services.world.schedule_location_revert(loc, services.time.duration_from_turns(-1), "vitrified_farm_escape_key")
                    H.run_mapgen_update(loc, { vspec.update })
                end
            end
            local entry = H.find_location(actor, { adj = { dx = 0, dy = 0, dz = 6 } })
            if entry then
                H.set_var(actor, "vitrifaction_entry", entry)
                H.teleport(actor, entry, { force = true })
            end
            hooks.call("dda:refugee_factions.quietfarm_nearby_popup_welcome_message", { actor = actor })
            H.set_var(actor, "vitri_vitrified", 1)
            H.set_var(actor, "vitri_glassed", 0)
            H.set_var(actor, "vitri_glass_entered", 2)
            H.add_effect(actor, "VITRIFYING", -1, nil, 1)
            hooks.schedule(60, "dda:refugee_factions.vitrified_farm_explore", { actor = actor }, { scope = "character", actor = actor })
            return true
        end
        if not H.has_trait(actor, "NOT_GLASS") and at_unvitrified_farm(actor) then
            hooks.schedule(1, "dda:refugee_factions.vitrified_farm_init", { actor = actor }, { scope = "character", actor = actor })
        end
        return false
    end,
}

hooks.define {
    id = "dda:refugee_factions.vitrified_farm_entry_event",
    kind = "action",
    params = ACTOR_PARAM,
    when = function(p) return at_unvitrified_farm(H.resolve_actor(p)) end,
    run = function(p)
        local actor = H.resolve_actor(p)
        if not at_unvitrified_farm(actor) then return false end
        hooks.call("dda:refugee_factions.vitrified_farm_init", { actor = actor })
        return true
    end,
}

ccb.runtime.handler("dda:ev_refugee_vitrified_avatar_enters_omt", function(payload)
    local actors = (payload and payload.actors) or {}
    local actor = actors.speaker or actors.avatar_id or actors.character or services.characters.avatar()
    local args = { actor = actor }
    hooks.call("dda:refugee_factions.quietfarm_nearby", args)
    hooks.call("dda:refugee_factions.vitrified_farm_entry_event", args)
end)
ccb.runtime.on("game:avatar_enters_omt", "dda:ev_refugee_vitrified_avatar_enters_omt")
