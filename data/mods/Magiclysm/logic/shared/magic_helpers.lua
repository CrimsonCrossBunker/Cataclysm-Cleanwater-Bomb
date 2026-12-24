-- Shared pure-Lua helpers for Magiclysm hooks and runtime entrypoints.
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

function M.rand_int(a, b)
    local lo = math.floor(a or 0)
    local hi = math.floor(b or 0)
    if lo > hi then
        lo, hi = hi, lo
    end
    return services.random.native_int(lo, hi)
end

function M.round_half_away(v)
    if v >= 0 then
        return math.floor(v + 0.5)
    end
    return math.ceil(v - 0.5)
end

function M.clamp(v, lo, hi)
    if v < lo then
        return lo
    end
    if v > hi then
        return hi
    end
    return v
end

function M.trunc_div(v)
    if v >= 0 then
        return math.floor(v)
    end
    return math.ceil(v)
end

function M.char_snap(actor)
    if not actor then
        return nil
    end
    local r = services.characters.snapshot(actor)
    return (r and r.ok) and r.value or nil
end

function M.creature_snap(actor)
    if not actor then
        return nil
    end
    local r = services.creatures.snapshot(actor)
    return (r and r.ok) and r.value or nil
end

function M.is_monster(actor)
    local cs = M.creature_snap(actor)
    return cs ~= nil and cs.kind == "monster"
end

function M.is_avatar(actor)
    if not actor then
        return false
    end
    local av = services.characters.avatar()
    return av ~= nil and av == actor
end

function M.creature_pos(actor)
    local cs = M.creature_snap(actor)
    return cs and cs.position or nil
end

function M.creature_z(actor)
    local p = M.creature_pos(actor)
    return (p and p.z) or 0
end

function M.creature_name(entity)
    if not entity then
        return ""
    end
    local cs = M.creature_snap(entity)
    if cs and cs.name then
        return cs.name
    end
    local ir = services.items.snapshot(entity)
    if ir and ir.ok and ir.value and ir.value.name then
        return ir.value.name
    end
    return ""
end

function M.creature_weight_mg(actor)
    local s = M.char_snap(actor)
    if s and s.carrying and s.carrying.weight_grams then
        return s.carrying.weight_grams * 1000
    end
    local ir = actor and services.items.snapshot(actor)
    local w = ir and ir.ok and ir.value and ir.value.weight or nil
    if type(w) == "number" then
        return w
    elseif w ~= nil then
        if type(w.value) == "function" then
            return w:value("milligram")
        elseif type(w.value) == "number" then
            return w.value
        end
    end
    return 0
end

function M.char_pain(actor)
    local s = M.char_snap(actor)
    return (s and s.creature and s.creature.pain) or 0
end

function M.var_num(actor, key, default)
    if not actor then
        return default or 0
    end
    local r = services.variables.get_number(actor, key)
    if r and r.ok and r.value and r.value.exists and r.value.value ~= nil then
        return r.value.value
    end
    return default or 0
end

function M.var_str(actor, key, default)
    if not actor then
        return default or ""
    end
    local r = services.variables.get_string(actor, key)
    if r and r.ok and r.value and r.value.exists and r.value.value ~= nil then
        return r.value.value
    end
    return default or ""
end

function M.var_tripoint(actor, key)
    if not actor then
        return nil
    end
    local r = services.variables.get_tripoint(actor, key)
    if r and r.ok and r.value and r.value.exists then
        return r.value.value
    end
    return nil
end

function M.set_var(actor, key, val)
    if not actor then
        return
    end
    if val == nil then
        services.variables.remove(actor, key)
        return
    end
    local out = val
    if type(out) == "boolean" then
        out = out and 1 or 0
    end
    services.variables.set(actor, key, out)
end

function M.global_num(key, default)
    local r = services.variables.get_global_number(key)
    if r and r.ok and r.value and r.value.exists and r.value.value ~= nil then
        return r.value.value
    end
    return default or 0
end

function M.global_exists(key)
    local r = services.variables.get_global(key)
    return r ~= nil and r.ok == true and r.value ~= nil and r.value.exists == true
end

function M.global_tripoint(key)
    local r = services.variables.get_global_tripoint(key)
    if r and r.ok and r.value and r.value.exists then
        return r.value.value
    end
    return nil
end

function M.set_global(key, val)
    if val == nil then
        services.variables.remove_global(key)
        return
    end
    local out = val
    if type(out) == "boolean" then
        out = out and 1 or 0
    end
    services.variables.set_global(key, out)
end

function M.has_trait(actor, trait_id)
    local gid = M.safe_id("mutation", trait_id)
    if not (actor and gid) then
        return false
    end
    local r = services.mutations.has(actor, gid)
    return r ~= nil and r.ok == true and r.value == true
end

function M.has_any_trait(actor, trait_ids)
    for _, tid in ipairs(trait_ids) do
        if M.has_trait(actor, tid) then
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

function M.activate_mutation(actor, trait_id)
    local gid = M.safe_id("mutation", trait_id)
    if actor and gid then
        services.mutations.invoke_activation(actor, gid, true)
    end
end

function M.char_has_flag(actor, flag_id)
    local gid = M.safe_id("json_flag", flag_id)
    if not (actor and gid) then
        return false
    end
    local r = services.creatures.has_flag(actor, gid)
    if r and r.ok then
        return r.value == true
    end
    return false
end

function M.item_has_flag(item, flag_id)
    local gid = M.safe_id("json_flag", flag_id)
    if not (item and gid) then
        return false
    end
    local r = services.items.has_flag(item, gid)
    return r ~= nil and r.ok == true and r.value == true
end

function M.set_item_flag(item, flag_id, enabled)
    local gid = M.safe_id("json_flag", flag_id)
    if item and gid then
        services.items.set_flag(item, gid, enabled == true)
    end
end

function M.has_worn_flag(actor, flag_id)
    local gid = M.safe_id("json_flag", flag_id)
    if not (actor and gid) then
        return false
    end
    local r = services.inventory.has_worn_flag(actor, gid)
    return r ~= nil and r.ok == true and r.value == true
end

function M.has_effect(actor, eff_id, bp)
    local gid = M.safe_id("effect", eff_id)
    if not (actor and gid) then
        return false
    end
    local bpg = (bp and bp ~= "") and M.safe_id("body_part", bp) or nil
    local r = services.effects.has(actor, gid, bpg)
    return r ~= nil and r.ok == true and r.value == true
end

function M.effect_intensity(actor, eff_id, bp)
    local gid = M.safe_id("effect", eff_id)
    if not (actor and gid) then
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
    if not r or not r.ok or r.value == nil then
        return -1
    end
    return r.value
end

function M.add_effect(actor, eff_id, turns, bp, intensity, force)
    local gid = M.safe_id("effect", eff_id)
    if not (actor and gid) then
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
    local gid = M.safe_id("effect", eff_id)
    if not (actor and gid) then
        return
    end
    local bpg = (bp and bp ~= "") and M.safe_id("body_part", bp) or nil
    services.effects.remove(actor, gid, bpg)
end

function M.remove_morale(actor, morale_id)
    local gid = M.safe_id("morale", morale_id)
    if actor and gid then
        services.morale.remove(actor, gid)
    end
end

function M.add_morale(actor, morale_id, bonus, max_bonus, dur_turns, decay_turns)
    local gid = M.safe_id("morale", morale_id)
    if not (actor and gid) then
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

function M.vitamin(actor, vid)
    local gid = M.safe_id("vitamin", vid)
    if not (actor and gid) then
        return 0
    end
    local r = services.needs.get_vitamin(actor, gid)
    return (r and r.ok and r.value) or 0
end

function M.adjust_vitamin(actor, vid, val, op)
    local gid = M.safe_id("vitamin", vid)
    if not (actor and gid) then
        return
    end
    local cur = M.vitamin(actor, vid)
    local nxt = val
    if op == "+=" then
        nxt = cur + val
    elseif op == "-=" then
        nxt = cur - val
    elseif op == "*=" then
        nxt = cur * val
    elseif op == "/=" then
        nxt = cur / val
    end
    services.needs.set_vitamin(actor, gid, math.floor(nxt + 0.5))
end

function M.char_hp(actor, bp)
    local s = M.char_snap(actor)
    if not (s and s.body_parts) then
        return 0
    end
    for _, part in ipairs(s.body_parts) do
        if part.id and part.id.value == bp then
            return part.hp or 0
        end
    end
    return 0
end

function M.char_val_extra(actor, aspect)
    if not actor then
        return 0
    end
    local s = M.char_snap(actor)
    if s then
        if aspect == "focus" then
            return (s.needs and s.needs.focus) or 0
        end
        if aspect == "morale" then
            return (s.needs and s.needs.morale) or 0
        end
    end
    local cs = M.creature_snap(actor)
    if cs then
        if aspect == "size" then
            local sizes = { tiny = 1, small = 2, medium = 3, large = 4, huge = 5 }
            return sizes[cs.size] or 3
        end
        if aspect == "anger" then
            return cs.anger or 0
        end
        if aspect == "morale" then
            return cs.morale or 0
        end
    end
    return 0
end

function M.set_char_val_extra(actor, aspect, val, op)
    if not actor then
        return
    end
    if aspect == "rad" or aspect == "thirst" then
        local nr = services.needs.get(actor)
        local nkey = (aspect == "rad") and "radiation" or "thirst"
        local cur = (nr and nr.ok and nr.value and nr.value[nkey]) or 0
        local nxt = val
        if op == "+=" then
            nxt = cur + val
        elseif op == "-=" then
            nxt = cur - val
        elseif op == "*=" then
            nxt = cur * val
        elseif op == "/=" then
            nxt = cur / val
        end
        services.needs.set(actor, { [nkey] = math.floor(nxt + 0.5) })
        return
    end
    if aspect == "anger" or aspect == "morale" then
        local cs = M.creature_snap(actor)
        if cs and cs.kind == "monster" then
            local cur = cs[aspect] or 0
            local nxt = (op == "=") and val or ((op == "+=") and (cur + val) or (cur - val))
            services.monsters.set_disposition(actor, { [aspect] = math.floor(nxt + 0.5) })
        end
    end
end

function M.adjust_calories(actor, val, op, ignore_weariness)
    if not actor then
        return
    end
    if op == "=" then
        services.needs.set_calories(actor, math.floor(val + 0.5))
        return
    end
    local s = M.char_snap(actor)
    local cur = (s and s.needs and s.needs.stored_kcal) or 0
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
    services.needs.modify_calories(actor, math.floor(delta + 0.5), ignore_weariness == true)
end

function M.apply_size_calories(actor, size_index, factors, op)
    local factor = factors[size_index]
    if factor then
        M.adjust_calories(actor, factor, op, false)
    end
end

function M.spell_level(actor, spell_id)
    local gid = M.safe_id("spell", spell_id)
    if not (actor and gid) then
        return 0
    end
    local r = services.spells.effective_level(actor, spell_id)
    return (r and r.ok and r.value) or 0
end

function M.school_level(actor, school_id)
    local gid = M.safe_id("mutation", school_id)
    if not (actor and gid) then
        return 0
    end
    local r = services.spells.school_level(actor, gid)
    return (r and r.ok and r.value) or 0
end

function M.school_level_sum(actor, school_id)
    local gid = M.safe_id("mutation", school_id)
    if not (actor and gid) then
        return 0
    end
    local r = services.spells.level_sum(actor, gid)
    return (r and r.ok and r.value) or 0
end

function M.spell_exp(actor, spell_id)
    local gid = M.safe_id("spell", spell_id)
    if not (actor and gid) then
        return 0
    end
    local r = services.spells.get(actor, gid)
    return (r and r.ok and r.value and r.value.experience) or 0
end

function M.spell_exp_for_level(spell_id, level)
    local gid = M.safe_id("spell", spell_id)
    return (gid and services.spells.experience_for_level(gid, math.floor(level))) or 0
end

function M.adjust_spell_exp(actor, spell_id, delta)
    local gid = M.safe_id("spell", spell_id)
    if not (actor and gid) then
        return
    end
    local cur = M.spell_exp(actor, spell_id)
    services.spells.set_experience(actor, gid, math.floor(cur + delta + 0.5), true)
end

function M.char_skill(actor, skill_id)
    local gid = M.safe_id("skill", skill_id)
    if not (actor and gid) then
        return 0
    end
    local r = services.skills.get(actor, gid)
    return (r and r.ok and r.value and r.value.level) or 0
end

function M.char_mana(actor, which)
    if not actor then
        return 0
    end
    local r = services.spells.mana(actor)
    return (r and r.ok and r.value and r.value[which]) or 0
end

function M.add_mana_raw(actor, delta)
    if not actor then
        return
    end
    local cur = M.char_mana(actor, "current")
    services.spells.set_mana_raw(actor, math.floor(cur + delta))
end

function M.cast_spell(actor, spell_id, opts)
    local gid = M.safe_id("spell", spell_id)
    if not (actor and gid) then
        return
    end
    if M.is_monster(actor) then
        services.monsters.cast_spell(actor, gid, opts)
    else
        services.characters.cast_spell(actor, gid, opts)
    end
end

function M.adjust_casting(actor, prop, amount, opts)
    if not actor then
        return
    end
    pcall(services.spells.adjust_casting, actor, prop, amount, opts or {})
end

require("logic.shared.magic_world").attach(M)

return M
