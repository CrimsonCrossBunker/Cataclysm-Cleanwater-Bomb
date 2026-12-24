local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services

return function(core)

function core.safe_id(kind, name)
    if type(name) ~= "string" or name == "" then
        return nil
    end
    local ok, gid = pcall(services.types.id, kind, name)
    if not ok or not gid or not gid:is_valid() then
        return nil
    end
    return gid
end

function core.resolve_actor(p)
    if type(p) ~= "table" then
        return services.characters.avatar()
    end
    return p.actor or p.u or p.character or p.speaker or p.caster or services.characters.avatar()
end

function core.resolve_target(p)
    if type(p) ~= "table" then
        return nil
    end
    return p.target or p.npc or p.interlocutor or p.victim or p.item or p.target_creature
end

function core.char_snap(actor)
    if not actor then
        return nil
    end
    local r = services.characters.snapshot(actor)
    if not r.ok then
        return nil
    end
    return r.value
end

function core.creature_snap(actor)
    if not actor then
        return nil
    end
    local r = services.creatures.snapshot(actor)
    if not r.ok then
        return nil
    end
    return r.value
end

function core.item_snap(item)
    if not item then
        return nil
    end
    local r = services.items.snapshot(item)
    if not r.ok then
        return nil
    end
    return r.value
end

function core.npc_snap(npc)
    if not npc then
        return nil
    end
    local r = services.npcs.get(npc)
    if not r.ok then
        return nil
    end
    return r.value
end

function core.is_avatar(actor)
    if not actor then
        return false
    end
    if actor.subtype ~= nil then
        return actor.subtype == "avatar"
    end
    local s = core.char_snap(actor)
    return s ~= nil and s.avatar == true
end

function core.is_npc(actor)
    if not actor then
        return false
    end
    if actor.subtype ~= nil then
        return actor.subtype == "npc"
    end
    local s = core.char_snap(actor)
    return s ~= nil and s.npc == true
end

function core.apply_op(cur, val, op)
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

function core.round_half_away(v)
    if v >= 0 then
        return math.floor(v + 0.5)
    end
    return math.ceil(v - 0.5)
end

function core.truthy(v)
    return v ~= false and v ~= nil and v ~= 0
end

-- Variable helpers
function core.deact_char(actor, deact_key)
    if actor and deact_key and deact_key ~= "" then
        services.variables.set(actor, deact_key, 1)
    end
    return false
end

function core.var_exists(actor, key)
    if not actor then
        return false
    end
    local r = services.variables.get(actor, key)
    return r.ok and r.value and r.value.exists == true
end

function core.var_num(actor, key, default_val)
    if not actor then
        return default_val or 0
    end
    local r = services.variables.get_number(actor, key)
    if not r.ok or not r.value or not r.value.exists or r.value.value == nil then
        return default_val or 0
    end
    return r.value.value
end

function core.var_num_opt(actor, key)
    if not actor then
        return nil
    end
    local r = services.variables.get_number(actor, key)
    if not r.ok or not r.value or not r.value.exists or r.value.value == nil then
        return nil
    end
    return r.value.value
end

function core.var_str(actor, key, default_val)
    if not actor then
        return default_val or ""
    end
    local r = services.variables.get_string(actor, key)
    if r.ok and r.value and r.value.exists and r.value.value ~= nil then
        return r.value.value
    end
    return default_val or ""
end

function core.var_tripoint(actor, key)
    if not actor then
        return nil
    end
    local r = services.variables.get_tripoint(actor, key)
    if r.ok and r.value and r.value.exists then
        return r.value.value
    end
    return nil
end

function core.set_var(actor, key, val)
    if not actor then
        return
    end
    if val == nil then
        services.variables.remove(actor, key)
        return
    end
    local out = type(val) == "boolean" and (val and 1 or 0) or val
    services.variables.set(actor, key, out)
end

function core.global_exists(key)
    local r = services.variables.get_global(key)
    return r.ok and r.value and r.value.exists == true
end

function core.global_num(key, default_val)
    local r = services.variables.get_global_number(key)
    if not r.ok or not r.value or not r.value.exists or r.value.value == nil then
        return default_val or 0
    end
    return r.value.value
end

function core.global_str(key, default_val)
    local r = services.variables.get_global_string(key)
    if r.ok and r.value and r.value.exists and r.value.value ~= nil then
        return r.value.value
    end
    return default_val or ""
end

function core.global_tripoint(key)
    local r = services.variables.get_global_tripoint(key)
    if r.ok and r.value and r.value.exists then
        return r.value.value
    end
    return nil
end

function core.set_global(key, val)
    if val == nil then
        services.variables.remove_global(key)
        return
    end
    local out = type(val) == "boolean" and (val and 1 or 0) or val
    services.variables.set_global(key, out)
end

-- Character traits, effects, species, flags, bionics, needs
function core.has_trait(actor, trait_id)
    if not actor then
        return 0
    end
    local r = services.mutations.has_id_text(actor, trait_id)
    if not r.ok or not r.value then
        return 0
    end
    return 1
end

function core.has_trait_bool(actor, trait_id)
    return core.has_trait(actor, trait_id) == 1
end

function core.has_any_trait(actor, ids)
    if not actor then
        return false
    end
    for _, id in ipairs(ids) do
        if core.has_trait(actor, id) == 1 then
            return true
        end
    end
    return false
end

function core.sum_traits_cat(actor, category_id, count_type)
    if not actor then
        return 0
    end
    local gid = core.safe_id("mutation_category", category_id)
    if not gid then
        return 0
    end
    local r = services.mutations.category_count(actor, gid, count_type or "ALL", true)
    if not r.ok then
        return 0
    end
    return r.value or 0
end

function core.grant_trait(actor, trait_id)
    local gid = core.safe_id("mutation", trait_id)
    if actor and gid then
        services.mutations.replace(actor, gid)
    end
end

function core.lose_trait(actor, trait_id)
    local gid = core.safe_id("mutation", trait_id)
    if actor and gid then
        services.mutations.erase(actor, gid)
    end
end

function core.activate_trait(actor, trait_id)
    local gid = core.safe_id("mutation", trait_id)
    if actor and gid then
        services.mutations.invoke_activation(actor, gid, true)
    end
end

function core.deactivate_trait(actor, trait_id)
    local gid = core.safe_id("mutation", trait_id)
    if actor and gid then
        services.mutations.invoke_activation(actor, gid, false)
    end
end

function core.has_effect(actor, eff_id, bp_id, intensity)
    if not actor then
        return false
    end
    local eg = core.safe_id("effect", eff_id)
    if not eg then
        return false
    end
    local bpg = (bp_id and bp_id ~= "") and core.safe_id("body_part", bp_id) or nil
    if bp_id and bp_id ~= "" and not bpg then
        return false
    end
    local r = services.effects.has(actor, eg, bpg, intensity)
    return r.ok and r.value == true
end

function core.effect_dur(actor, eff_id, bp_id)
    if not actor then
        return 0
    end
    local gid = core.safe_id("effect", eff_id)
    if not gid then
        return 0
    end
    local bpg = (bp_id and bp_id ~= "") and core.safe_id("body_part", bp_id) or nil
    local r = services.effects.get(actor, gid, bpg)
    if not r.ok or not r.value or not r.value.duration then
        return 0
    end
    return r.value.duration.turns or 0
end

function core.effect_intensity(actor, eff_id, bp_id)
    if not actor then
        return -1
    end
    local gid = core.safe_id("effect", eff_id)
    if not gid then
        return -1
    end
    local r
    if bp_id and bp_id ~= "" then
        local bpg = core.safe_id("body_part", bp_id)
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

function core.add_effect(actor, eff_id, turns, bp_id, intensity, force)
    if not actor then
        return
    end
    local gid = core.safe_id("effect", eff_id)
    if not gid then
        return
    end
    local opts = {}
    if bp_id and bp_id ~= "" then
        opts.body_part = core.safe_id("body_part", bp_id)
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

function core.remove_effect(actor, eff_id, bp_id)
    if not actor then
        return
    end
    local gid = core.safe_id("effect", eff_id)
    if not gid then
        return
    end
    local bpg = (bp_id and bp_id ~= "") and core.safe_id("body_part", bp_id) or nil
    services.effects.remove(actor, gid, bpg)
end

function core.remove_wounds_all(actor, wound_id, body_part_id)
    if not actor then
        return false
    end
    local wid = core.safe_id("wound", wound_id)
    if not wid then
        return false
    end
    local bpid = nil
    if body_part_id and body_part_id ~= "" and body_part_id ~= "ALL" and body_part_id ~= "bp_null" then
        bpid = core.safe_id("body_part", body_part_id)
        if not bpid then
            return false
        end
    end
    local r = services.wounds.remove_all_parts(actor, wid, bpid)
    return r.ok == true and r.value == true
end

function core.save_thermal_wounds(actor, slot, include_hp)
    if not actor then
        return false
    end
    local r = services.wounds.save_thermal_snapshot(actor, tostring(slot or ""), include_hp == true)
    return r.ok == true
end

function core.restore_thermal_wounds(actor, slot, opts)
    if not actor then
        return { restored = false, has_hp_baseline = false }
    end
    local r = services.wounds.restore_thermal_snapshot(actor, tostring(slot or ""), opts)
    if not r.ok or not r.value then
        return { restored = false, has_hp_baseline = false }
    end
    return r.value
end

function core.record_last_damage(actor, part_id, amount, pain)
    if not actor then
        return "bp_null"
    end
    local bpid = core.safe_id("body_part", tostring(part_id or "bp_null"))
    if not bpid then
        return "bp_null"
    end
    local r = services.wounds.record_last_damage(actor, bpid, math.floor(tonumber(amount) or 0), math.floor(tonumber(pain) or 0))
    if not r.ok or r.value == nil then
        return "bp_null"
    end
    return r.value
end

function core.revert_last_damage(actor, revert)
    if not actor then
        return { recorded = false, amount = 0, pain = 0, body_part = "bp_null", burn_reverted = false }
    end
    local r = services.wounds.revert_last_damage(actor, revert == true)
    if not r.ok or not r.value then
        return { recorded = false, amount = 0, pain = 0, body_part = "bp_null", burn_reverted = false }
    end
    return r.value
end

local FATAL_DEBUFF_EFFECTS = {
    "corroding",
    "onfire",
    "dazed",
    "stunned",
    "venom_blind",
    "formication",
    "frostbite",
    "frostbite_recovery",
    "wet",
    "slimed",
    "migo_atmosphere",
    "fetid_goop",
    "sap",
    "nausea",
    "bleed",
}

function core.clear_fatal_debuffs(actor, include_downed)
    if include_downed then
        core.remove_effect(actor, "downed")
    end
    core.remove_wounds_all(actor, "thermal_blister")
    core.remove_wounds_all(actor, "thermal_burn")
    for _, eff in ipairs(FATAL_DEBUFF_EFFECTS) do
        core.remove_effect(actor, eff)
    end
end

function core.has_flag(actor, flag_id)
    if not actor then
        return false
    end
    local gid = core.safe_id("json_flag", flag_id)
    if not gid then
        return false
    end
    local r = services.characters.has_flag(actor, gid)
    return r.ok and r.value == true
end

function core.worn_has_flag(actor, flag_id)
    if not actor then
        return false
    end
    local gid = core.safe_id("json_flag", flag_id)
    if not gid then
        return false
    end
    local r = services.inventory.has_worn_flag(actor, gid)
    return r.ok and r.value == true
end

function core.wielded_has_flag(actor, flag_id)
    local gid = core.safe_id("json_flag", flag_id)
    return actor ~= nil and gid ~= nil and services.inventory.wielded_matches(actor, gid).value == true
end

function core.wielded_has_skill(actor, skill_id)
    local gid = core.safe_id("skill", skill_id)
    return actor ~= nil and gid ~= nil and services.inventory.wielded_matches(actor, gid).value == true
end

function core.has_species(actor, species_id)
    if not actor then
        return false
    end
    local gid = core.safe_id("species", species_id)
    if not gid then
        return false
    end
    local r = services.creatures.has_species(actor, gid)
    return r.ok and r.value == true
end

function core.has_profession(actor, prof_id)
    if not actor then
        return false
    end
    local r = services.characters.has_profession(actor, prof_id)
    return r.ok and r.value == true
end

function core.has_bionic(actor, bionic_id)
    if not actor then
        return false
    end
    if bionic_id == "ANY" then
        local s = services.bionics.summary(actor)
        return s.ok and s.value and (s.value.installed_count or 0) > 0
    end
    local gid = core.safe_id("bionic", bionic_id)
    if not gid then
        return false
    end
    local r = services.bionics.has(actor, gid)
    return r.ok and r.value == true
end

function core.add_bionic(actor, bid)
    local gid = core.safe_id("bionic", bid)
    if actor and gid then
        services.bionics.grant(actor, gid)
    end
end

function core.lose_bionic(actor, bid)
    local gid = core.safe_id("bionic", bid)
    if actor and gid then
        services.bionics.remove_type(actor, gid)
    end
end

function core.bionic_power(actor, which)
    if not actor then
        return 0
    end
    if actor.kind == "item" then
        local ir = services.items.snapshot(actor)
        if not ir.ok or not ir.value or not ir.value.resources then
            return 0
        end
        local res = ir.value.resources
        local cur = res.ammo_remaining or 0
        local mx = cur + (res.ammo_capacity_remaining or 0)
        if which == "power" then
            return cur
        elseif which == "power_max" then
            return mx
        end
        return mx == 0 and 0 or (cur * 100.0 / mx)
    end
    local r = services.bionics.summary(actor)
    if not r.ok or not r.value then
        return 0
    end
    local cur = (r.value.power and r.value.power:value("millijoule")) or 0
    local mx = (r.value.maximum_power and r.value.maximum_power:value("millijoule")) or 0
    if which == "power" then
        return cur
    elseif which == "power_max" then
        return mx
    end
    return mx == 0 and 0 or (cur * 100.0 / mx)
end

function core.set_bionic_power(actor, val, op)
    if not actor then
        return
    end
    local cur = core.bionic_power(actor, "power")
    local target = core.apply_op(cur, val, op)
    services.bionics.set_power(actor, services.units.new("energy", math.floor(target + 0.5), "millijoule"))
end

function core.stat(actor, field)
    local s = core.char_snap(actor)
    if not s or not s.stats then
        return 0
    end
    return s.stats[field] or 0
end

function core.skill(actor, skill_id)
    if not actor then
        return 0
    end
    local r = services.skills.level(actor, skill_id)
    if not r.ok then
        return 0
    end
    return r.value or 0
end

function core.skill_exp(actor, skill_id, raw)
    if not actor then
        return 0
    end
    local gid = core.safe_id("skill", skill_id)
    if not gid then
        return 0
    end
    local r = services.skills.get(actor, gid)
    if not r.ok or not r.value then
        return 0
    end
    if raw then
        return r.value.practical_exercise_raw or 0
    end
    return r.value.practical_exercise_percent or 0
end

function core.proficiency(actor, prof_id, fmt)
    if not actor then
        return 0
    end
    local gid = core.safe_id("proficiency", prof_id)
    if not gid then
        return 0
    end
    if fmt == "total_time_required" then
        local def = services.proficiencies.definition(gid)
        if def and def.time_to_learn then
            return def.time_to_learn.turns or 0
        end
        return 0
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

function core.add_proficiency_progress(actor, prof_id, val, fmt, is_direct, op)
    if not actor then
        return
    end
    local gid = core.safe_id("proficiency", prof_id)
    if not gid then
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
    local cur = core.proficiency(actor, prof_id, "time_spent")
    local target = core.apply_op(cur, delta_or_abs, op)
    if not is_direct then
        local delta = target - cur
        if delta < 1 then
            return
        end
        local snap = core.char_snap(actor)
        local eff_focus = (snap and snap.needs and snap.needs.effective_focus) or (snap and snap.needs and snap.needs.focus) or 100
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

end
