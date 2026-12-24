--- Shared C++ service, variable, character stat, and trait helpers for Aftershock: Exoplanet.
local ccb = require("ccb")
local services = ccb.services

local M = {}

function M.safe_id(kind, name)
    if type(name) ~= "string" or name == "" then
        return nil
    end
    local ok, gid = pcall(services.types.id, kind, name)
    if not ok or not gid or not gid:is_valid() then
        return nil
    end
    return gid
end

function M.truthy(v)
    return v ~= false and v ~= nil and v ~= 0
end

function M.round_half_away(v)
    if v >= 0 then
        return math.floor(v + 0.5)
    end
    return math.ceil(v - 0.5)
end

function M.clamp_num(v, lo, hi)
    if v < lo then
        return lo
    end
    if v > hi then
        return hi
    end
    return v
end

function M.apply_op(cur, val, op)
    if op == "=" then
        return val
    elseif op == "+=" then
        return cur + val
    elseif op == "-=" then
        return cur - val
    elseif op == "*=" then
        return cur * val
    end
    return cur / val
end

function M.tr(text, ...)
    if select("#", ...) > 0 then
        return services.translate(string.format(text, ...))
    end
    return services.translate(text)
end

function M.msg(text, category)
    services.messages.add(text, category or "neutral")
end

function M.notice(text)
    ccb.presentation.notice(text)
end

function M.rand_int(a, b)
    local lo = math.floor(a or 0)
    local hi = math.floor(b or 0)
    if lo > hi then
        lo, hi = hi, lo
    end
    return services.random.native_int(lo, hi)
end

function M.rand_float(a, b)
    return services.random.native_float(a, b)
end

function M.rand_prob(num, den)
    return services.random.native_probability(num, den)
end

function M.creature_snap(actor)
    if not actor then
        return nil
    end
    local r = services.creatures.snapshot(actor)
    if not r.ok then
        return nil
    end
    return r.value
end

function M.char_snap(actor)
    if not actor then
        return nil
    end
    local r = services.characters.snapshot(actor)
    if not r.ok then
        return nil
    end
    return r.value
end

function M.item_snap(item)
    if not item then
        return nil
    end
    local r = services.items.snapshot(item)
    if not r.ok then
        return nil
    end
    return r.value
end

function M.is_avatar(actor)
    if not actor then
        return false
    end
    if actor.subtype ~= nil then
        return actor.subtype == "avatar"
    end
    local s = M.char_snap(actor)
    return s ~= nil and s.avatar == true
end

function M.creature_pos(actor)
    local cs = M.creature_snap(actor)
    return cs and cs.position or nil
end

function M.rl_dist(a, b)
    if not a or not b or a.z ~= b.z then
        return 999999
    end
    return math.max(math.abs(a.x - b.x), math.abs(a.y - b.y))
end

function M.resolve_event_actor(payload)
    local actors = (type(payload) == "table" and payload.actors) or {}
    local actor = actors.speaker or actors.avatar_id or actors.character
        or actors.attacker or actors.killer or actors.npc
        or services.characters.avatar()
    local target = actors.interlocutor or actors.item or actors.victim or nil
    return actor, (type(payload) == "table" and payload.data) or {}, target
end

-- Variable read/write helpers

function M.var_exists(actor, key)
    if not actor then
        return false
    end
    local r = services.variables.get(actor, key)
    return r.ok and r.value and r.value.exists == true
end

function M.var_num(actor, key, default_val)
    if not actor then
        return default_val or 0
    end
    local r = services.variables.get_number(actor, key)
    if not r.ok or not r.value or not r.value.exists or r.value.value == nil then
        return default_val or 0
    end
    return r.value.value
end

function M.var_num_opt(actor, key)
    if not actor then
        return nil
    end
    local r = services.variables.get_number(actor, key)
    if not r.ok or not r.value or not r.value.exists or r.value.value == nil then
        return nil
    end
    return r.value.value
end

function M.var_str(actor, key, default_val)
    if not actor then
        return default_val or ""
    end
    local r = services.variables.get_string(actor, key)
    if not r.ok or not r.value or not r.value.exists or r.value.value == nil then
        return default_val or ""
    end
    return r.value.value
end

function M.set_var(actor, key, val)
    if actor then
        services.variables.set(actor, key, val)
    end
end

function M.adjust_var_num(actor, key, val, op)
    if not actor then
        return
    end
    local cur = M.var_num(actor, key, 0)
    services.variables.set(actor, key, M.apply_op(cur, val, op))
end

function M.global_exists(key)
    local r = services.variables.get_global(key)
    return r.ok and r.value and r.value.exists == true
end

function M.global_num(key, default_val)
    local r = services.variables.get_global_number(key)
    if not r.ok or not r.value or not r.value.exists or r.value.value == nil then
        return default_val or 0
    end
    return r.value.value
end

function M.global_str(key, default_val)
    local r = services.variables.get_global_string(key)
    if not r.ok or not r.value or not r.value.exists or r.value.value == nil then
        return default_val or ""
    end
    return r.value.value
end

function M.global_point(key)
    local r = services.variables.get_global(key)
    if r.ok and r.value and r.value.exists and r.value.value ~= nil then
        return r.value.value
    end
    return nil
end

function M.set_global(key, val)
    services.variables.set_global(key, val)
end

function M.adjust_global_num(key, val, op)
    local cur = M.global_num(key, 0)
    services.variables.set_global(key, M.apply_op(cur, val, op))
end

function M.coord_get_global(key, axis)
    local tp = M.global_point(key)
    return tp and (tp[axis] or 0) or 0
end

function M.coord_set_global(key, axis, val, op)
    local tp = M.global_point(key) or services.coords.tripoint_abs_ms(0, 0, 0)
    local x, y, z = tp.x or 0, tp.y or 0, tp.z or 0
    local cur = (axis == "x") and x or ((axis == "y") and y or z)
    local nxt = math.floor(M.apply_op(cur, val, op) + 0.5)
    if axis == "x" then
        x = nxt
    elseif axis == "y" then
        y = nxt
    else
        z = nxt
    end
    services.variables.set_global(key, services.coords.tripoint_abs_ms(x, y, z))
end

-- Traits, effects, proficiencies, skills, stats, needs

function M.has_trait(actor, trait_id)
    if not actor then
        return false
    end
    local r = services.mutations.has_id_text(actor, trait_id)
    return r.ok and r.value == true
end

function M.has_any_trait(actor, ids)
    if not actor then
        return false
    end
    for _, id in ipairs(ids) do
        if M.has_trait(actor, id) then
            return true
        end
    end
    return false
end

function M.grant_mutation(actor, trait_id)
    local gid = M.safe_id("mutation", trait_id)
    if actor and gid then
        services.mutations.replace(actor, gid)
    end
end

function M.lose_trait(actor, trait_id)
    local gid = M.safe_id("mutation", trait_id)
    if actor and gid then
        services.mutations.erase(actor, gid)
    end
end

function M.deactivate_mutation(actor, trait_id)
    local gid = M.safe_id("mutation", trait_id)
    if actor and gid then
        services.mutations.invoke_activation(actor, gid, false)
    end
end

function M.has_effect(actor, eff_id, bp, intensity)
    local eg = M.safe_id("effect", eff_id)
    if not actor or not eg then
        return false
    end
    local bpg = (bp and bp ~= "") and M.safe_id("body_part", bp) or nil
    local r = services.effects.has(actor, eg, bpg, intensity)
    return r.ok and r.value == true
end

function M.effect_intensity(actor, eff_id, bp)
    local gid = M.safe_id("effect", eff_id)
    if not actor or not gid then
        return -1
    end
    local r
    if bp and bp ~= "" then
        local bpg = M.safe_id("body_part", bp)
        if not bpg then
            return -1
        end
        r = services.effects.exact_intensity(actor, gid, bpg)
    else
        r = services.effects.exact_intensity(actor, gid)
    end
    if not r.ok or r.value == nil then
        return -1
    end
    return r.value
end

function M.add_effect(actor, eff_id, turns, bp, intensity, force)
    local gid = M.safe_id("effect", eff_id)
    if not actor or not gid then
        return
    end
    local opts = {}
    if bp and bp ~= "" then
        opts.body_part = M.safe_id("body_part", bp)
    end
    if intensity ~= nil then
        opts.intensity = math.floor(intensity)
    end
    if force ~= nil then
        opts.force = (force == true)
    end
    if turns < 0 then
        opts.permanent = true
        services.effects.add(actor, gid, services.time.duration_from_turns(1), opts)
    else
        services.effects.add(actor, gid, services.time.duration_from_turns(math.floor(turns)), opts)
    end
end

function M.remove_effect(actor, eff_id, bp)
    local eg = M.safe_id("effect", eff_id)
    local bpg = (bp and bp ~= "") and M.safe_id("body_part", bp) or nil
    if actor and eg then
        services.effects.remove(actor, eg, bpg)
    end
end

function M.has_proficiency(actor, prof_id)
    if not actor then
        return false
    end
    local r = services.proficiencies.has_id_text(actor, prof_id)
    return r.ok and r.value == true
end

function M.proficiency(actor, prof_id, fmt)
    local gid = M.safe_id("proficiency", prof_id)
    if not actor or not gid then
        return 0
    end
    if fmt == "total_time_required" then
        local def = services.proficiencies.definition(gid)
        return (def and def.time_to_learn and def.time_to_learn.turns) or 0
    end
    local r = services.proficiencies.get(actor, gid)
    if not r.ok or not r.value then
        return 0
    end
    if fmt == "percent" then
        return (r.value.practice or 0) * 100
    elseif fmt == "permille" then
        return math.floor((r.value.practice or 0) * 1000)
    elseif fmt == "time_left" then
        return r.value.remaining and r.value.remaining.turns or 0
    end
    return r.value.practiced and r.value.practiced.turns or 0
end

function M.add_proficiency_progress(actor, prof_id, val, fmt, is_direct, op)
    local gid = M.safe_id("proficiency", prof_id)
    if not actor or not gid then
        return
    end
    local def = services.proficiencies.definition(gid)
    local total_turns = (def and def.time_to_learn and def.time_to_learn.turns) or 0
    local delta_or_abs = val
    if fmt == "percent" then
        delta_or_abs = total_turns * val / 100.0
    elseif fmt == "permille" then
        delta_or_abs = total_turns * val / 1000.0
    end
    local cur = M.proficiency(actor, prof_id, "time_spent")
    local target = M.apply_op(cur, delta_or_abs, op or "+=")
    if not is_direct then
        local delta = target - cur
        if delta < 1 then
            return
        end
        local snap = M.char_snap(actor)
        local eff_focus = (snap and snap.needs and (snap.needs.effective_focus or snap.needs.focus)) or 100
        if not (def and def.ignore_focus) then
            delta = delta * (math.max(0, eff_focus) / 100.0)
        end
        target = cur + delta
    end
    local turns = math.floor(target + 0.5)
    if fmt == "time_left" and total_turns > 0 then
        turns = math.floor(total_turns - target + 0.5)
    end
    services.proficiencies.set_practiced_time(actor, gid, services.time.duration_from_turns(turns))
end

function M.skill_level(actor, skill_id)
    if not actor then
        return 0
    end
    local r = services.skills.level(actor, skill_id)
    return (r.ok and r.value) or 0
end

function M.char_stat(actor, field)
    local s = M.char_snap(actor)
    return (s and s.stats and s.stats[field]) or 0
end

function M.char_need(actor, field)
    local s = M.char_snap(actor)
    return (s and s.needs and s.needs[field]) or 0
end

function M.char_pain(actor)
    local s = M.char_snap(actor)
    return (s and s.creature and s.creature.pain) or 0
end

function M.char_cash(actor)
    local s = M.char_snap(actor)
    return (s and s.cash) or 0
end

function M.char_has_flag(actor, flag_id)
    local gid = M.safe_id("json_flag", flag_id)
    if not actor or not gid then
        return false
    end
    local r = services.characters.has_flag(actor, gid)
    return r.ok and r.value == true
end

function M.char_val_extra(actor, aspect)
    if not actor then
        return 0
    end
    local s = M.char_snap(actor)
    if s then
        if aspect == "fine_detail_vision_mod" then
            return s.senses and s.senses.fine_detail_vision_modifier or 0
        elseif aspect == "activity_level" then
            return s.activity and s.activity.level_index or 0
        elseif aspect == "morale" then
            return s.needs and s.needs.morale or 0
        elseif aspect == "focus" then
            return s.needs and s.needs.focus or 0
        elseif aspect == "instant_thirst" then
            return s.needs and (s.needs.instant_thirst or s.needs.thirst) or 0
        elseif aspect == "exp" then
            return s.progression and s.progression.kill_xp or 0
        elseif aspect == "sleep_deprivation" or aspect == "stim" or aspect == "pkill" then
            local nr = services.needs.get(actor)
            local key = (aspect == "stim") and "stimulant" or ((aspect == "pkill") and "painkiller" or aspect)
            return (nr.ok and nr.value and nr.value[key]) or 0
        end
    end
    local cs = M.creature_snap(actor)
    if cs then
        if aspect == "size" then
            local sz = { tiny = 1, small = 2, medium = 3, large = 4, huge = 5 }
            return sz[cs.size] or 3
        elseif aspect == "difficulty" or aspect == "anger" or aspect == "morale" then
            return cs[aspect] or 0
        end
    end
    return 0
end

function M.set_char_val_extra(actor, aspect, val, op)
    if not actor then
        return
    end
    if aspect == "rad" or aspect == "stim" or aspect == "pkill" or aspect == "sleep_deprivation"
        or aspect == "sleepiness" or aspect == "thirst" or aspect == "instant_thirst"
        or aspect == "focus" or aspect == "stamina"
    then
        local nr = services.needs.get(actor)
        local nkey = (aspect == "rad") and "radiation"
            or ((aspect == "stim") and "stimulant"
            or ((aspect == "pkill") and "painkiller"
            or ((aspect == "instant_thirst") and "thirst" or aspect)))
        local cur = (nr.ok and nr.value and nr.value[nkey]) or 0
        local nxt = M.apply_op(cur, val, op)
        services.needs.set(actor, { [nkey] = math.floor(nxt + 0.5) })
        return
    end
    if aspect == "anger" or aspect == "morale" then
        local cs = M.creature_snap(actor)
        if cs and cs.kind == "monster" then
            local cur = cs[aspect] or 0
            local nxt = M.apply_op(cur, val, op)
            services.monsters.set_disposition(actor, { [aspect] = math.floor(nxt + 0.5) })
        end
    end
end

function M.char_health(actor)
    if not actor then
        return 0
    end
    local r = services.needs.get(actor)
    return (r.ok and r.value and r.value.lifestyle) or 0
end

function M.set_char_health(actor, val, op)
    if not actor then
        return
    end
    local cur = M.char_health(actor)
    local nxt = M.apply_op(cur, val, op)
    services.needs.modify_health(actor, { lifestyle = math.floor(nxt - cur + 0.5) })
end

function M.char_hp(actor, bp, is_max)
    if not actor then
        return 0
    end
    local cs = M.creature_snap(actor)
    if cs and cs.kind == "monster" then
        return is_max and (cs.hp_max or 0) or (cs.hp or 0)
    end
    if bp == "ALL" or bp == "ALL_MAJOR" or bp == "ALL_MINOR" then
        if is_max then
            local s = M.char_snap(actor)
            local sum = 0
            if s and s.body_parts then
                for _, p in ipairs(s.body_parts) do
                    if bp == "ALL" or (bp == "ALL_MAJOR" and p.is_main) or (bp == "ALL_MINOR" and not p.is_main) then
                        sum = sum + (p.hp_max or 0)
                    end
                end
            end
            return sum
        end
        local r = services.characters.hp_group(actor, bp)
        return (r.ok and r.value) or 0
    end
    local gid = M.safe_id("body_part", bp)
    if not gid then
        return 0
    end
    local r = is_max and services.characters.hp_max(actor, gid) or services.characters.hp(actor, gid)
    return (r.ok and r.value) or 0
end

function M.set_char_hp(actor, bp, val, op)
    if not actor then
        return
    end
    local cs = M.creature_snap(actor)
    if cs and cs.kind == "monster" then
        local cur = cs.hp or 0
        local nxt = M.apply_op(cur, val, op)
        services.monsters.set_hp(actor, math.floor(nxt + 0.5))
        return
    end
    if bp == "ALL" or bp == "ALL_MAJOR" or bp == "ALL_MINOR" then
        if op == "=" then
            services.characters.set_hp_group(actor, bp, math.floor(val + 0.5))
            return
        end
        local s = M.char_snap(actor)
        if s and s.body_parts then
            for _, p in ipairs(s.body_parts) do
                if p.id and (bp == "ALL" or (bp == "ALL_MAJOR" and p.is_main) or (bp == "ALL_MINOR" and not p.is_main)) then
                    local cur = p.hp or 0
                    local nxt = M.apply_op(cur, val, op)
                    services.characters.set_hp(actor, p.id, math.floor(nxt + 0.5), true)
                end
            end
        end
        return
    end
    local gid = M.safe_id("body_part", bp)
    if not gid then
        return
    end
    local cur = M.char_hp(actor, bp, false)
    local nxt = M.apply_op(cur, val, op)
    services.characters.set_hp(actor, gid, math.floor(nxt + 0.5), true)
end

function M.char_vitamin(actor, vitamin_id)
    local gid = M.safe_id("vitamin", vitamin_id)
    if not actor or not gid then
        return 0
    end
    local r = services.needs.get_vitamin(actor, gid)
    return (r.ok and r.value) or 0
end

function M.adjust_vitamin(actor, vitamin_id, val, op)
    local gid = M.safe_id("vitamin", vitamin_id)
    if not actor or not gid then
        return
    end
    local cur = M.char_vitamin(actor, vitamin_id)
    services.needs.set_vitamin(actor, gid, math.floor(M.apply_op(cur, val, op) + 0.5))
end

function M.adjust_calories(actor, val, op, ignore_weariness)
    if not actor then
        return
    end
    if op == "=" then
        services.needs.set_calories(actor, math.floor(val + 0.5))
        return
    end
    local cur = (((M.char_snap(actor) or {}).needs or {}).stored_kcal or 0)
    local delta
    if op == "+=" then
        delta = val
    elseif op == "-=" then
        delta = -val
    elseif op == "*=" then
        delta = cur * val - cur
    else
        delta = cur / val - cur
    end
    services.needs.modify_calories(actor, math.floor(delta + 0.5), ignore_weariness)
end

function M.add_morale(actor, mid, bonus, max_bonus, dur_turns, decay_turns)
    local gid = M.safe_id("morale", mid)
    if not actor or not gid then
        return
    end
    local opts = {}
    if dur_turns then
        opts.duration = services.time.duration_from_turns(math.floor(dur_turns))
    end
    if decay_turns then
        opts.decay_start = services.time.duration_from_turns(math.floor(decay_turns))
    end
    services.morale.add(actor, gid, math.floor(bonus), math.floor(max_bonus), opts)
end

require("logic.shared.world_helpers")(M)

return M
