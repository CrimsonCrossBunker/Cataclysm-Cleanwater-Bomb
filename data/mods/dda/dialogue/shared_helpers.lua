local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services

--- Pure native platform helpers shared by migrated dda dialogue handlers.
local M = {}

local function clamp_int(v)
    return math.floor((v or 0) + 0.5)
end

local function apply_op(cur, val, op)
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

local function ok_bool(r)
    return r ~= nil and r.ok and r.value == true or false
end

local function ok_val(r, default)
    if r and r.ok and r.value ~= nil then
        return r.value
    end
    return default
end

local function read_var_val(r, default)
    if r and r.ok and r.value and r.value.exists and r.value.value ~= nil then
        return r.value.value
    end
    return default
end

-- Context participants, IDs, math, and RNG

function M.u(ctx)
    return ctx and ctx.speaker and ctx:speaker() or nil
end

function M.npc(ctx)
    return ctx and ctx.interlocutor and ctx:interlocutor() or nil
end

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

function M.round_half_away(v)
    return v >= 0 and math.floor(v + 0.5) or math.ceil(v - 0.5)
end

function M.truthy(v)
    return v ~= false and v ~= nil and v ~= 0
end

function M.rand_int(a, b)
    local lo, hi = math.floor(a or 0), math.floor(b or 0)
    if lo > hi then
        lo, hi = hi, lo
    end
    return services.random.native_int(lo, hi)
end

function M.schedule_for_actor(turns, hook_id, actor)
    local t = math.max(1, math.floor(turns or 1))
    if actor then
        hooks.schedule(t, hook_id, { actor = actor }, { scope = "character", actor = actor })
    else
        hooks.schedule(t, hook_id, {}, { scope = "world" })
    end
end

-- Actor and global storage variables

function M.var_exists(actor, key)
    local r = actor and services.variables.get(actor, key)
    return r ~= nil and r.ok and r.value and r.value.exists == true or false
end

function M.var_num(actor, key, default_val)
    return read_var_val(actor and services.variables.get_number(actor, key), default_val or 0)
end

function M.var_num_opt(actor, key)
    local r = actor and services.variables.get_number(actor, key)
    return (r and r.ok and r.value and r.value.exists) and r.value.value or nil
end

function M.var_str(actor, key, default_val)
    return read_var_val(actor and services.variables.get_string(actor, key), default_val or "")
end

function M.var_tripoint(actor, key)
    return read_var_val(actor and services.variables.get_tripoint(actor, key), nil)
end

function M.set_var(actor, key, val)
    if not actor then
        return
    end
    if val == nil then
        services.variables.remove(actor, key)
        return
    end
    services.variables.set(actor, key, type(val) == "boolean" and (val and 1 or 0) or val)
end

function M.global_num(key, default_val)
    return read_var_val(services.variables.get_global_number(key), default_val or 0)
end

function M.global_num_opt(key)
    local r = services.variables.get_global_number(key)
    return (r and r.ok and r.value and r.value.exists) and r.value.value or nil
end

function M.global_str(key, default_val)
    return read_var_val(services.variables.get_global_string(key), default_val or "")
end

function M.global_tripoint(key)
    return read_var_val(services.variables.get_global_tripoint(key), nil)
end

function M.set_global(key, val)
    if val == nil then
        services.variables.remove_global(key)
        return
    end
    services.variables.set_global(key, type(val) == "boolean" and (val and 1 or 0) or val)
end

-- Snapshots, stats, skills, traits, spells, bionics, and proficiencies

function M.char_snap(actor)
    return ok_val(actor and services.characters.snapshot(actor), nil)
end

function M.creature_snap(actor)
    return ok_val(actor and services.creatures.snapshot(actor), nil)
end

function M.npc_snap(npc)
    return ok_val(npc and services.npcs.get(npc), nil)
end

function M.creature_pos(actor)
    local cs = M.creature_snap(actor)
    return cs and cs.position or nil
end

function M.creature_z(actor)
    local pos = M.creature_pos(actor)
    return pos and pos.z or 0
end

function M.char_age(actor)
    local s = M.char_snap(actor)
    return s and s.demographics and s.demographics.age or 0
end

function M.char_dodge(actor)
    local s = M.char_snap(actor)
    return s and s.combat and s.combat.dodge or 0
end

function M.char_cash(actor)
    local s = M.char_snap(actor)
    return s and s.cash or 0
end

function M.char_stat(actor, field)
    local s = M.char_snap(actor)
    return s and s.stats and s.stats[field] or 0
end

function M.char_need(actor, field)
    local s = M.char_snap(actor)
    return s and s.needs and s.needs[field] or 0
end

function M.char_pain(actor)
    local cs = M.creature_snap(actor)
    return cs and cs.pain or 0
end

function M.char_mana(actor, which)
    local r = actor and services.spells.mana(actor)
    return r and r.ok and r.value and r.value[which] or 0
end

function M.char_skill(actor, skill_id)
    return ok_val(actor and services.skills.level(actor, skill_id), 0)
end

function M.char_school_level(actor, school_id)
    local gid = actor and M.safe_id("mutation", school_id)
    return ok_val(gid and services.spells.school_level(actor, gid), -1)
end

function M.char_spell_level(actor, spell_id)
    return ok_val(actor and services.spells.effective_level(actor, spell_id), -1)
end

function M.char_spell_exp(actor, spell_id)
    local gid = actor and M.safe_id("spell", spell_id)
    local r = gid and services.spells.get(actor, gid)
    return r and r.ok and r.value and r.value.experience or -1
end

function M.adjust_spell_exp(actor, spell_id, val, op)
    local gid = actor and M.safe_id("spell", spell_id)
    if gid then
        services.spells.set_experience(actor, gid, clamp_int(apply_op(M.char_spell_exp(actor, spell_id), val, op)), true)
    end
end

function M.char_proficiency(actor, prof_id, fmt)
    local gid = actor and M.safe_id("proficiency", prof_id)
    if not gid then
        return 0
    end
    if fmt == "total_time_required" then
        local def = services.proficiencies.definition(gid)
        return def and def.time_to_learn and def.time_to_learn.turns or 0
    end
    local r = services.proficiencies.get(actor, gid)
    if not (r.ok and r.value) then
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
    local gid = actor and M.safe_id("proficiency", prof_id)
    if not gid then
        return
    end
    local def = services.proficiencies.definition(gid)
    local total_turns = def and def.time_to_learn and def.time_to_learn.turns or 0
    local delta_or_abs = (fmt == "percent") and (total_turns * val / 100.0)
        or ((fmt == "permille") and (total_turns * val / 1000.0) or val)
    local cur = M.char_proficiency(actor, prof_id, "time_spent")
    local target = apply_op(cur, delta_or_abs, op)
    if not is_direct then
        local delta = target - cur
        if delta < 1 then
            return
        end
        local snap = M.char_snap(actor)
        local eff_focus = snap and snap.needs and (snap.needs.effective_focus or snap.needs.focus) or 100
        if not (def and def.ignore_focus) then
            delta = delta * (math.max(0, eff_focus) / 100.0)
        end
        target = cur + delta
    end
    local turns = (fmt == "time_left" and total_turns > 0) and clamp_int(total_turns - target) or clamp_int(target)
    services.proficiencies.set_practiced_time(actor, gid, services.time.duration_from_turns(turns))
end

local NEEDS_SNAPSHOT_KEY = {
    morale = "morale",
    focus = "focus",
    rad = "radiation",
    pkill = "painkiller",
    stim = "stimulant",
    sleep_deprivation = "sleep_deprivation",
}

local NEEDS_WRITE_KEY = {
    rad = "radiation",
    stim = "stimulant",
    pkill = "painkiller",
    instant_thirst = "thirst",
    sleep_deprivation = "sleep_deprivation",
    sleepiness = "sleepiness",
    thirst = "thirst",
    focus = "focus",
    stamina = "stamina",
}

function M.char_val_extra(actor, aspect)
    if not actor then
        return 0
    end
    local s = M.char_snap(actor)
    if s then
        if aspect == "exp" then
            return s.progression and s.progression.kill_xp or 0
        elseif aspect == "thirst" or aspect == "instant_thirst" then
            return s.needs and (s.needs.instant_thirst or s.needs.thirst) or 0
        end
        local nk = NEEDS_SNAPSHOT_KEY[aspect]
        if nk then
            return s.needs and s.needs[nk] or 0
        end
    end
    local cs = M.creature_snap(actor)
    if cs then
        if aspect == "size" then
            local sz = { tiny = 1, small = 2, medium = 3, large = 4, huge = 5 }
            return sz[cs.size] or 3
        elseif aspect == "anger" or aspect == "morale" then
            return cs[aspect] or 0
        end
    end
    return 0
end

function M.set_char_val_extra(actor, aspect, val, op)
    local nkey = actor and NEEDS_WRITE_KEY[aspect]
    if nkey then
        local nr = services.needs.get(actor)
        local cur = nr.ok and nr.value and nr.value[nkey] or 0
        services.needs.set(actor, { [nkey] = clamp_int(apply_op(cur, val, op)) })
    end
end

function M.char_bionic_power(actor, which)
    local r = actor and services.bionics.summary(actor)
    if not (r and r.ok and r.value) then
        return 0
    end
    local cur = r.value.power and r.value.power:value("millijoule") or 0
    local mx = r.value.maximum_power and r.value.maximum_power:value("millijoule") or 0
    if which == "power" then
        return cur
    elseif which == "power_max" then
        return mx
    end
    return mx == 0 and 0 or (cur * 100.0 / mx)
end

function M.set_bionic_power(actor, val, op)
    if actor then
        local target = clamp_int(apply_op(M.char_bionic_power(actor, "power"), val, op))
        services.bionics.set_power(actor, services.units.new("energy", target, "millijoule"))
    end
end

function M.char_has_bionic(actor, bionic_id)
    if not actor then
        return false
    end
    if bionic_id == "ANY" then
        local r = services.bionics.summary(actor)
        return r.ok and r.value ~= nil and (r.value.installed_count or 0) > 0
    end
    local gid = M.safe_id("bionic", bionic_id)
    return ok_bool(gid and services.bionics.has(actor, gid))
end

function M.add_bionic(actor, bionic_id)
    local gid = actor and M.safe_id("bionic", bionic_id)
    if gid then services.bionics.grant(actor, gid) end
end

function M.lose_bionic(actor, bionic_id)
    local gid = actor and M.safe_id("bionic", bionic_id)
    if gid then services.bionics.remove_type(actor, gid) end
end

function M.has_trait(actor, trait_id)
    return ok_bool(actor and type(trait_id) == "string" and services.mutations.has_id_text(actor, trait_id))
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

function M.add_trait(actor, trait_id)
    local gid = actor and M.safe_id("mutation", trait_id)
    if gid then services.mutations.replace(actor, gid) end
end

function M.lose_trait(actor, trait_id)
    local gid = actor and M.safe_id("mutation", trait_id)
    if gid then services.mutations.erase(actor, gid) end
end

function M.has_flag(actor, flag_id)
    local gid = actor and M.safe_id("json_flag", flag_id)
    return ok_bool(gid and services.characters.has_flag(actor, gid))
end

function M.has_effect(actor, eff_id, bp_id, intensity)
    local gid = actor and M.safe_id("effect", eff_id)
    if not gid then
        return false
    end
    local bpg = (bp_id and bp_id ~= "") and M.safe_id("body_part", bp_id) or nil
    return ok_bool(services.effects.has(actor, gid, bpg, intensity))
end

function M.has_mission(actor, mission_id)
    local gid = actor and M.safe_id("mission", mission_id)
    return ok_bool(gid and services.missions.has_active(actor, gid))
end

function M.assign_activity(actor, act_id, turns)
    local gid = actor and M.safe_id("activity", act_id)
    if gid then
        services.activities.assign_timed(actor, gid, services.time.duration_from_turns(math.floor(turns)))
    end
end

function M.learn_recipe(actor, recipe_id)
    local gid = actor and M.safe_id("recipe", recipe_id)
    if gid then services.recipes.learn(actor, gid) end
end

function M.add_morale(actor, morale_id, bonus, max_bonus, dur_turns, decay_turns)
    local gid = actor and M.safe_id("morale", morale_id)
    if not gid then
        return
    end
    local opts = {}
    if dur_turns then opts.duration = services.time.duration_from_turns(math.floor(dur_turns)) end
    if decay_turns then opts.decay_start = services.time.duration_from_turns(math.floor(decay_turns)) end
    services.morale.add(actor, gid, math.floor(bonus), math.floor(max_bonus), opts)
end

function M.adjust_vitamin(actor, vitamin_id, val, op)
    local gid = actor and M.safe_id("vitamin", vitamin_id)
    if gid then
        local cur = ok_val(services.needs.get_vitamin(actor, gid), 0)
        services.needs.set_vitamin(actor, gid, clamp_int(apply_op(cur, val, op)))
    end
end

function M.adjust_calories(actor, val, op, ignore_weariness)
    if not actor then
        return
    end
    if op == "=" then
        services.needs.set_calories(actor, clamp_int(val))
        return
    end
    local cur = M.char_need(actor, "stored_kcal")
    services.needs.modify_calories(actor, clamp_int(apply_op(cur, val, op) - cur), ignore_weariness)
end

require("dialogue.shared_world_helpers")(M, clamp_int, apply_op, ok_bool, ok_val)

return M
