-- Core native runtime helpers for MindOverMatter.
-- Re-exports `char_helpers` and `world_helpers` so callers only import `logic.shared.helpers`.

local ccb = require("ccb")
local services = ccb.services

local M = {}

function M.resolve_actor(p, fallback_to_avatar)
    local actor = type(p) == "table" and p.actor or nil
    if actor ~= nil and actor.kind ~= "item" then
        return actor
    end
    if fallback_to_avatar == false then
        return nil
    end
    if services.characters and services.characters.avatar then
        local ok, av = pcall(services.characters.avatar)
        if ok then
            return av
        end
    end
    return nil
end

function M.resolve_target(p)
    local tgt = type(p) == "table" and p.target or nil
    if tgt ~= nil and tgt.kind ~= "item" then
        return tgt
    end
    return nil
end

function M.resolve_item(p)
    if type(p) ~= "table" then
        return nil
    end
    if p.target_item ~= nil and p.target_item.kind == "item" then
        return p.target_item
    end
    if p.target ~= nil and p.target.kind == "item" then
        return p.target
    end
    return nil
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

function M.truthy(v)
    return v ~= false and v ~= nil and v ~= 0
end

function M.is_mod_active(mod_id)
    if type(mod_id) ~= "string" or mod_id == "" then
        return false
    end
    if services.gameplay and services.gameplay.mods and services.gameplay.mods.is_loaded then
        return services.gameplay.mods.is_loaded(mod_id) == true
    end
    return false
end

function M.clamp(v, lo, hi)
    if v < lo then return lo end
    if v > hi then return hi end
    return v
end

function M.round_half_away(v)
    if v >= 0 then
        return math.floor(v + 0.5)
    end
    return math.ceil(v - 0.5)
end

function M.apply_op(cur, val, op)
    if op == "=" then return val end
    if op == "+=" then return cur + val end
    if op == "-=" then return cur - val end
    if op == "*=" then return cur * val end
    return cur / val
end

function M.rand_int(lo, hi)
    local a = math.floor(lo or 0)
    local b = math.floor(hi or 0)
    if b < a then
        a, b = b, a
    end
    return services.random.native_int(a, b)
end

function M.rand_float(lo, hi)
    return services.random.native_float(lo, hi)
end

function M.prob(num, den)
    return services.random.native_probability(num, den)
end

local function creature_or_nil(h)
    if h ~= nil and h.kind ~= "item" then
        return h
    end
    return nil
end

function M.expand_text(text, speaker, interlocutor, vars, item_id)
    local tr = services.translate(text)
    if not services.text or not services.text.expand_for then
        return tr
    end
    local r = services.text.expand_for(
        tr,
        creature_or_nil(speaker),
        creature_or_nil(interlocutor),
        item_id,
        vars,
        true
    )
    if r and r.ok and r.value ~= nil then
        return r.value
    end
    return tr
end

function M.msg(text, msg_type, speaker, interlocutor, vars)
    services.messages.add(M.expand_text(text, speaker, interlocutor, vars), msg_type or "neutral")
end

function M.notice(text, speaker, interlocutor, vars)
    ccb.presentation.notice(M.expand_text(text, speaker, interlocutor, vars))
end

function M.char_snap(actor)
    if not actor or actor.kind == "item" then
        return nil
    end
    local r = services.characters.snapshot(actor)
    return r.ok and r.value or nil
end

function M.creature_snap(actor)
    if not actor or actor.kind == "item" then
        return nil
    end
    local r = services.creatures.snapshot(actor)
    return r.ok and r.value or nil
end

function M.npc_snap(actor)
    if not actor or actor.kind == "item" then
        return nil
    end
    local r = services.npcs.get(actor)
    return r.ok and r.value or nil
end

function M.item_snap(item_handle)
    if not item_handle then
        return nil
    end
    local r = services.items.snapshot(item_handle)
    return r.ok and r.value or nil
end

function M.is_avatar(actor)
    if not actor or actor.kind == "item" then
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

function M.creature_z(actor)
    local cs = M.creature_snap(actor)
    return (cs and cs.position and cs.position.z) or 0
end

local function read_unit_value(uv, unit_name)
    local ut = type(uv)
    if ut == "number" then
        return uv
    end
    if ut ~= "table" and ut ~= "userdata" then
        return nil
    end
    if type(uv.value) == "function" then
        return uv:value(unit_name)
    end
    if type(uv.value) == "number" then
        return uv.value
    end
    return nil
end

function M.creature_volume(target)
    if not target then
        return 0
    end
    if target.kind ~= "item" then
        local r = services.creatures.volume_ml(target)
        return (r.ok and r.value ~= nil) and r.value or 0
    end
    local snap = M.item_snap(target)
    if not snap then
        return 0
    end
    local vol = read_unit_value(snap.volume, "milliliter")
    if vol ~= nil then
        return vol
    end
    return snap.volume_ml or 0
end

function M.creature_weight(target)
    if not target then
        return 0
    end
    if target.kind == "item" then
        local snap = M.item_snap(target)
        if not snap then
            return 0
        end
        local w = read_unit_value(snap.weight, "milligram")
        if w ~= nil then
            return w
        end
        if snap.weight_grams then
            return snap.weight_grams * 1000
        end
        return 0
    end
    local s = M.char_snap(target)
    if s and s.carrying and s.carrying.weight_grams then
        return s.carrying.weight_grams * 1000
    end
    return 0
end

function M.has_trait(actor, trait_id)
    if not actor then
        return false
    end
    local r = services.mutations.has_id_text(actor, trait_id)
    return r.ok and r.value == true
end

function M.has_any_trait(actor, trait_ids)
    if not actor then
        return false
    end
    for i = 1, #trait_ids do
        if M.has_trait(actor, trait_ids[i]) then
            return true
        end
    end
    return false
end

function M.grant_trait(actor, trait_id)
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

function M.mutate_towards(actor, trait_id, cat_id, use_vitamins)
    local tgid = M.safe_id("mutation", trait_id)
    if not (actor and tgid) then
        return
    end
    local cgid = nil
    if cat_id and cat_id ~= "" and cat_id ~= "ANY" then
        cgid = M.safe_id("mutation_category", cat_id)
    end
    services.mutations.mutate_towards(actor, tgid, cgid, use_vitamins == true)
end

function M.has_effect(actor, eff_id, bp_id, intensity)
    if not actor then
        return false
    end
    local eg = M.safe_id("effect", eff_id)
    if not eg then
        return false
    end
    local bpg = (bp_id and bp_id ~= "") and M.safe_id("body_part", bp_id) or nil
    local r = services.effects.has(actor, eg, bpg, intensity)
    return r.ok and r.value == true
end

function M.effect_intensity(actor, eff_id, bp_id)
    if not actor then
        return -1
    end
    local gid = M.safe_id("effect", eff_id)
    if not gid then
        return -1
    end
    local r
    if bp_id and bp_id ~= "" then
        local bpg = M.safe_id("body_part", bp_id)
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

function M.add_effect(actor, eff_id, turns, bp_id, intensity, force)
    if not actor then
        return
    end
    local gid = M.safe_id("effect", eff_id)
    if not gid then
        return
    end
    local opts = {}
    if bp_id and bp_id ~= "" then
        opts.body_part = M.safe_id("body_part", bp_id)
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

function M.remove_effect(actor, eff_id, bp_id)
    if not actor then
        return
    end
    local eg = M.safe_id("effect", eff_id)
    if not eg then
        return
    end
    local bp = (bp_id and bp_id ~= "") and M.safe_id("body_part", bp_id) or nil
    services.effects.remove(actor, eg, bp)
end

function M.spell_level(actor, spell_id)
    if not actor then
        return -1
    end
    local r = services.spells.effective_level(actor, spell_id)
    return (r.ok and r.value ~= nil) and r.value or -1
end

function M.school_level(actor, school_id)
    local gid = M.safe_id("mutation", school_id)
    if not (actor and gid) then
        return -1
    end
    local r = services.spells.school_level(actor, gid)
    return (r.ok and r.value ~= nil) and r.value or -1
end

function M.spell_level_sum(actor, school_id)
    if not actor then
        return 0
    end
    local gid = nil
    if school_id and school_id ~= "" then
        gid = M.safe_id("mutation", school_id)
        if not gid then
            return 0
        end
    end
    local r = services.spells.level_sum(actor, gid, 0)
    return (r.ok and r.value) or 0
end

function M.spell_difficulty(actor, spell_id, baseline)
    local gid = M.safe_id("spell", spell_id)
    if not (actor and gid) then
        return 0
    end
    local r = services.spells.difficulty(actor, gid, baseline == true)
    return (r.ok and r.value ~= nil) and r.value or 0
end

function M.spell_exp(actor, spell_id)
    local gid = M.safe_id("spell", spell_id)
    if not (actor and gid) then
        return -1
    end
    local r = services.spells.get(actor, gid)
    if not r.ok or not r.value then
        return -1
    end
    return r.value.experience or 0
end

function M.adjust_spell_exp(actor, spell_id, val, op)
    local gid = M.safe_id("spell", spell_id)
    if not (actor and gid) then
        return
    end
    local cur = M.spell_exp(actor, spell_id)
    services.spells.set_experience(actor, gid, math.floor(M.apply_op(cur, val, op or "+=") + 0.5), true)
end

function M.set_spell_adj(actor, prop, school, spell_id, mod_op, val, op)
    if not actor then
        return
    end
    if prop == "level" and school and school ~= "" and (not mod_op or mod_op == "+") then
        local gid = M.safe_id("mutation", school)
        if gid then
            local r = services.spells.school_level_adjustment(actor, gid)
            local cur = (r.ok and r.value) or 0
            local nxt = (op == "=") and val or ((op == "+=") and (cur + val) or (cur - val))
            services.spells.set_school_level_adjustment(actor, gid, nxt)
        end
        return
    end
    local opts = {}
    if mod_op and mod_op ~= "" then
        opts.op = mod_op
    end
    if spell_id and spell_id ~= "" then
        opts.spell = M.safe_id("spell", spell_id)
    end
    if school and school ~= "" then
        opts.school = M.safe_id("mutation", school)
    end
    local delta = (op == "-=") and -val or val
    pcall(services.spells.adjust_casting, actor, prop, delta, opts)
end

function M.cast_spell(actor, spell_id, is_monster, opts)
    local gid = M.safe_id("spell", spell_id)
    if not (actor and gid) then
        return
    end
    if is_monster then
        services.monsters.cast_spell(actor, gid, opts)
    else
        services.characters.cast_spell(actor, gid, opts)
    end
end

function M.creature_cast_spell(caster, spell_id, opts)
    if not caster then
        return
    end
    local cs = M.creature_snap(caster)
    M.cast_spell(caster, spell_id, cs and cs.kind == "monster", opts)
end

function M.skill_level(actor, skill_id)
    if not actor then
        return 0
    end
    local r = services.skills.level(actor, skill_id)
    return (r.ok and r.value) or 0
end

function M.skill_exp(actor, skill_id, raw)
    local gid = M.safe_id("skill", skill_id)
    if not (actor and gid) then
        return 0
    end
    local r = services.skills.get(actor, gid)
    if not r.ok or not r.value then
        return 0
    end
    return raw and (r.value.practical_exercise_raw or 0) or (r.value.practical_exercise_percent or 0)
end

function M.has_proficiency(actor, prof_id)
    if not actor then
        return false
    end
    local r = services.proficiencies.has_id_text(actor, prof_id)
    return r.ok and r.value == true
end

function M.char_proficiency(actor, prof_id, fmt)
    local gid = M.safe_id("proficiency", prof_id)
    if not (actor and gid) then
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
    if fmt == "percent" then return (r.value.practice or 0) * 100 end
    if fmt == "permille" then return math.floor((r.value.practice or 0) * 1000) end
    if fmt == "time_left" then return r.value.remaining and r.value.remaining.turns or 0 end
    return r.value.practiced and r.value.practiced.turns or 0
end

function M.add_proficiency_progress(actor, prof_id, val, fmt, is_direct, op)
    local gid = M.safe_id("proficiency", prof_id)
    if not (actor and gid) then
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
    local cur = M.char_proficiency(actor, prof_id, "time_spent")
    local target = M.apply_op(cur, delta_or_abs, op)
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

require("logic.shared.char_helpers").attach(M)
require("logic.shared.world_helpers").attach(M)

return M
