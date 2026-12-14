-- DDA Yrax Quadraphract multi-tile boss combat and limb-tracking hooks.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local H = require("logic.shared.char_bio_helpers")
local services = ccb.services

local function can_avatar_sees(p)
    return H.player_can_see(H.resolve_actor(p, false))
end

for _, spec in ipairs({
    { id = "dda:bionics_mutations.avatar_sees_quadraphract_setup", msg = "You see the alien construct unfold itself in a single graceful motion." },
    { id = "dda:bionics_mutations.avatar_sees_quadraphract_smoke", msg = "Several bomblets are expelled from the quadraphract's crown!" },
}) do
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        when = can_avatar_sees,
        run = function(p)
            if not can_avatar_sees(p) then
                return false
            end
            H.msg(spec.msg, "neutral", H.resolve_actor(p, false))
            return true
        end,
    })
end

hooks.define({
    id = "dda:bionics_mutations.quadraphract_leg_assign",
    kind = "action",
    params = { actor = "creature?", quad_uid = "any?" },
    run = function(p)
        H.set_var(H.resolve_actor(p, false), "quad_id", tonumber(p and p.quad_uid) or 0)
        return true
    end,
})

local function matches_leg_uid(p)
    return H.var_num(H.resolve_actor(p, false), "quad_id", 0) == (tonumber(p and p.uid) or 0)
end

hooks.define({
    id = "dda:bionics_mutations.quadraphract_leg_dies",
    kind = "action",
    params = { actor = "creature?", uid = "any?" },
    when = matches_leg_uid,
    run = function(p)
        if not matches_leg_uid(p) then
            return false
        end
        H.cast_spell(H.resolve_actor(p, false), "quadraphract_hurt_self")
        return true
    end,
})

local function matches_body_uid(p)
    return H.var_num(H.resolve_actor(p, false), "quad_uid", 0) == (tonumber(p and p.uid) or 0)
end

hooks.define({
    id = "dda:bionics_mutations.quadraphract_leg_hurt",
    kind = "action",
    params = { actor = "creature?", uid = "any?" },
    when = matches_body_uid,
    run = function(p)
        if not matches_body_uid(p) then
            return false
        end
        H.cast_spell(H.resolve_actor(p, false), "quadraphract_hurt_self")
        return true
    end,
})

local function matches_leg_tp_uid(p)
    return H.var_num(H.resolve_actor(p, false), "quad_id", 0) == (tonumber(p and p.quad_uid) or 0)
end

hooks.define({
    id = "dda:bionics_mutations.quadraphract_leg_tp",
    kind = "action",
    params = {
        actor = "creature?",
        quad_pos_1 = "any?",
        quad_pos_2 = "any?",
        quad_pos_3 = "any?",
        quad_pos_4 = "any?",
        quad_uid = "any?",
    },
    when = matches_leg_tp_uid,
    run = function(p)
        if not matches_leg_tp_uid(p) then
            return false
        end
        local actor = H.resolve_actor(p, false)
        for _, k in ipairs({ "quad_pos_1", "quad_pos_2", "quad_pos_3", "quad_pos_4" }) do
            if p[k] ~= nil then
                H.teleport_creature(actor, p[k])
            end
        end
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.quadraphract_dies",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p, false)
        local tgt = H.resolve_target(p)
        local uid = H.var_num_opt(actor, "quad_uid")
        if uid == nil then
            uid = H.var_num(tgt, "quad_uid", 0)
        end
        local legs = H.nearby_monsters(H.creature_pos(actor), 20, { "mon_yrax_quadraphract_leg" })
        for i = 1, #legs do
            hooks.call("dda:bionics_mutations.quadraphract_leg_dies", { actor = legs[i], uid = uid })
        end
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.quadraphract_hurt",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p, false)
        local tgt = H.resolve_target(p)
        local uid = H.var_num_opt(actor, "quad_id")
        if uid == nil then
            uid = H.var_num(tgt, "quad_id", 0)
        end
        local bodies = H.nearby_monsters(H.creature_pos(actor), 60, { "mon_yrax_quadraphract" })
        for i = 1, #bodies do
            hooks.call("dda:bionics_mutations.quadraphract_leg_hurt", { actor = bodies[i], uid = uid })
        end
        return true
    end,
})

local function can_quadraphract_deltas(p)
    local actor = H.resolve_actor(p, false)
    return H.time_since(H.var_num_opt(actor, "timer_quadraphract_deltas")) > 60
        and H.mons_nearby(actor, { "mon_yrax_delta" }, 40) < 3
end

hooks.define({
    id = "dda:bionics_mutations.quadraphract_deltas",
    kind = "action",
    params = { actor = "creature?" },
    when = can_quadraphract_deltas,
    run = function(p)
        if not can_quadraphract_deltas(p) then
            return false
        end
        local actor = H.resolve_actor(p, false)
        H.set_var(actor, "timer_quadraphract_deltas", services.turn())
        local pos = H.creature_pos(actor)
        local mg = H.safe_id("monster", "mon_yrax_delta") or H.safe_id("monster_group", "mon_yrax_delta")
        if pos and mg then
            local sr = services.spawns.population(mg, pos, { count = 5, min_radius = 1, max_radius = 2 })
            if sr.ok and sr.value and (sr.value.spawned or 0) > 0 then
                H.msg("Shards of gleaming alloy detach from the quadraphract's surface!", "warning", actor)
            end
        end
        return true
    end,
})

local function can_quadraphract_smoke(p)
    return H.time_since(H.var_num_opt(H.resolve_actor(p, false), "timer_quadraphract_smoke")) > 40
end

hooks.define({
    id = "dda:bionics_mutations.quadraphract_smoke",
    kind = "action",
    params = { actor = "creature?" },
    when = can_quadraphract_smoke,
    run = function(p)
        if not can_quadraphract_smoke(p) then
            return false
        end
        local actor = H.resolve_actor(p, false)
        H.set_var(actor, "timer_quadraphract_smoke", services.turn())
        H.cast_spell(actor, "quadraphract_smoke_mortar")
        hooks.call("dda:bionics_mutations.avatar_sees_quadraphract_smoke", { actor = actor })
        return true
    end,
})

local function can_quadraphract_setup(p)
    return H.var_num(H.resolve_actor(p, false), "setup", 0) ~= 1
end

hooks.define({
    id = "dda:bionics_mutations.quadraphract_setup",
    kind = "action",
    params = { actor = "creature?" },
    when = can_quadraphract_setup,
    run = function(p)
        if not can_quadraphract_setup(p) then
            return false
        end
        local actor = H.resolve_actor(p, false)
        hooks.call("dda:bionics_mutations.avatar_sees_quadraphract_setup", { actor = actor })
        local uid = H.rand_int(0, 1200)
        H.set_var(actor, "quad_uid", uid)
        H.set_var(actor, "setup", 1)
        local pos = H.creature_pos(actor)
        local mg = H.safe_id("monster", "mon_yrax_quadraphract_leg") or H.safe_id("monster_group", "mon_yrax_quadraphract_leg")
        if pos and mg then
            services.spawns.population(mg, pos, { count = 4, min_radius = 1, max_radius = 1 })
        end
        local legs = H.nearby_monsters(pos, 2, { "mon_yrax_quadraphract_leg" })
        for i = 1, #legs do
            hooks.call("dda:bionics_mutations.quadraphract_leg_assign", { actor = legs[i], quad_uid = uid })
        end
        local now = services.turn()
        H.set_var(actor, "timer_quadraphract_deltas", now)
        H.set_var(actor, "timer_quadraphract_smoke", now)
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.quadraphract_walker",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p, false)
        local quad_uid = H.var_num(actor, "quad_uid", 0)
        local pos = H.creature_pos(actor)
        local p1 = H.offset_passable(pos, 1, 0)
        local p2 = H.offset_passable(pos, -1, 0)
        local p3 = H.offset_passable(pos, 0, 1)
        local p4 = H.offset_passable(pos, 0, -1)
        local legs = H.nearby_monsters(pos, 20, { "mon_yrax_quadraphract_leg" })
        for i = 1, #legs do
            hooks.call("dda:bionics_mutations.quadraphract_leg_tp", {
                actor = legs[i],
                quad_uid = quad_uid,
                quad_pos_1 = p1,
                quad_pos_2 = p2,
                quad_pos_3 = p3,
                quad_pos_4 = p4,
            })
        end
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.update_quadraphract_walkers",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if H.mons_nearby(actor, { "mon_yrax_quadraphract" }, 60) >= 1 then
            H.set_global("updating_quadraphracts", 1)
            hooks.schedule(1, "dda:bionics_mutations.update_quadraphract_walkers", {})
            local quads = H.nearby_monsters(H.creature_pos(actor), 65, { "mon_yrax_quadraphract" })
            for i = 1, #quads do
                hooks.call("dda:bionics_mutations.quadraphract_walker", { actor = quads[i] })
            end
            return true
        end
        H.set_global("updating_quadraphracts", 0)
        return false
    end,
})

local function can_start_update_quadraphract(p)
    return H.global_num("updating_quadraphracts", 0) ~= 1
end

hooks.define({
    id = "dda:bionics_mutations.start_update_quadraphract_walkers",
    kind = "action",
    params = { actor = "creature?" },
    when = can_start_update_quadraphract,
    run = function(p)
        if not can_start_update_quadraphract(p) then
            return false
        end
        hooks.call("dda:bionics_mutations.update_quadraphract_walkers", { actor = H.resolve_actor(p) })
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.quadraphract_combat_strategy",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p, false)
        local n10 = H.mons_nearby(actor, nil, 10)
        if n10 == 6 then
            hooks.call("dda:bionics_mutations.quadraphract_deltas", { actor = actor })
        elseif n10 == 15 then
            H.cast_spell(actor, "overcharge_yrax")
            hooks.call("dda:bionics_mutations.quadraphract_deltas", { actor = actor })
        end
        if H.mons_nearby(actor, nil, 30) == 20 then
            hooks.call("dda:bionics_mutations.quadraphract_smoke", { actor = actor })
        end
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.quadraphract_control",
    kind = "action",
    params = { actor = "creature?", spell_level = "number?", target = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p, false)
        hooks.call("dda:bionics_mutations.start_update_quadraphract_walkers", { actor = actor })
        hooks.call("dda:bionics_mutations.quadraphract_setup", { actor = actor })
        hooks.call("dda:bionics_mutations.quadraphract_combat_strategy", { actor = actor })
        return true
    end,
})
