--- Pure-Lua domain helpers for BombasticPerks (ccb.services wrappers only).
local ccb = require("ccb")
local services = ccb.services

local M = {}

--- Resolve a typed GameId safely, returning nil for unknown or invalid IDs.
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

--- Return the explicit actor handle or fall back to the active avatar.
function M.resolve_actor(actor)
    if actor ~= nil then
        return actor
    end
    local ok, avatar = pcall(services.characters.avatar)
    if ok then
        return avatar
    end
    return nil
end

--- Round a number half away from zero to match EOC integer truncation rules.
function M.round_half_away(val)
    if val >= 0 then
        return math.floor(val + 0.5)
    end
    return math.ceil(val - 0.5)
end

--- Snapshot a character, returning nil on failure.
function M.char_snap(actor)
    if not actor then
        return nil
    end
    local r = services.characters.snapshot(actor)
    if r and r.ok then
        return r.value
    end
    return nil
end

--- Snapshot any creature (character or monster), returning nil on failure.
function M.creature_snap(actor)
    if not actor then
        return nil
    end
    local r = services.creatures.snapshot(actor)
    if r and r.ok then
        return r.value
    end
    return nil
end

--- Read a numeric persistent variable on an actor (default 0).
function M.var_num(actor, key)
    if not actor then
        return 0
    end
    local r = services.variables.get_number(actor, key)
    if r and r.ok and r.value and r.value.exists and r.value.value ~= nil then
        return r.value.value
    end
    return 0
end

--- Read a string persistent variable on an actor.
function M.var_str(actor, key, default_val)
    if not actor then
        return default_val or ""
    end
    local r = services.variables.get_string(actor, key)
    if r and r.ok and r.value and r.value.exists and r.value.value ~= nil then
        return r.value.value
    end
    return default_val or ""
end

--- Check whether a persistent variable exists on an actor.
function M.var_exists(actor, key)
    if not actor then
        return false
    end
    local r = services.variables.get(actor, key)
    return r and r.ok and r.value and r.value.exists == true
end

--- Read a tripoint persistent variable on an actor.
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

--- Set or remove a persistent variable on an actor (converting booleans to 1/0).
function M.set_actor_var(actor, key, val)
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

--- Read a string global variable.
function M.global_str(key, default_val)
    local r = services.variables.get_global_string(key)
    if r and r.ok and r.value and r.value.exists and r.value.value ~= nil then
        return r.value.value
    end
    return default_val or ""
end

--- Read a numeric global variable (default 0).
function M.global_num(key)
    local r = services.variables.get_global_number(key)
    if r and r.ok and r.value and r.value.exists and r.value.value ~= nil then
        return r.value.value
    end
    return 0
end

--- Set or remove a persistent global variable (converting booleans to 1/0).
function M.set_global_var(key, val)
    if val == nil then
        services.variables.remove_global(key)
        return
    end
    local out = type(val) == "boolean" and (val and 1 or 0) or val
    services.variables.set_global(key, out)
end

--- Check whether a character has a specific trait/mutation ID.
function M.has_trait(actor, trait_id)
    if not actor or type(trait_id) ~= "string" then
        return false
    end
    local r = services.mutations.has_id_text(actor, trait_id)
    return r and r.ok and r.value == true
end

--- Check whether a character has any trait from the list.
function M.has_any_trait(actor, trait_ids)
    if not actor then
        return false
    end
    for _, trait_id in ipairs(trait_ids) do
        if M.has_trait(actor, trait_id) then
            return true
        end
    end
    return false
end

--- Grant a trait directly by ID string using native replace semantics (no gains_mutation event).
function M.grant_trait(actor, trait_id)
    if not actor then
        return
    end
    local gid = M.safe_id("mutation", trait_id)
    if gid then
        services.mutations.replace(actor, gid)
    end
end

--- Mutate towards a specific trait ID inside an optional category ("ANY" = nil).
function M.mutate_towards(actor, trait_id, cat_id, use_vitamins)
    if not actor then
        return
    end
    local tgid = M.safe_id("mutation", trait_id)
    if not tgid then
        return
    end
    local cgid = nil
    if type(cat_id) == "string" and cat_id ~= "" and cat_id ~= "ANY" then
        cgid = M.safe_id("mutation_category", cat_id)
    end
    services.mutations.mutate_towards(actor, tgid, cgid, use_vitamins == true)
end

--- Deactivate an active mutation ability.
function M.deactivate_mutation(actor, trait_id)
    if not actor then
        return
    end
    local gid = M.safe_id("mutation", trait_id)
    if gid then
        services.mutations.invoke_activation(actor, gid, false)
    end
end

--- Read a character's skill level (default 0).
function M.skill_level(actor, skill_id)
    if not actor then
        return 0
    end
    local r = services.skills.level(actor, skill_id)
    return (r and r.ok and r.value) or 0
end

--- Sum two numeric character snapshot stat fields (e.g. "strength_base" + "strength_bonus").
function M.stat_sum(actor, stat_base, stat_bonus)
    local snap = M.char_snap(actor)
    if not snap or not snap.stats then
        return 0
    end
    return (snap.stats[stat_base] or 0) + (snap.stats[stat_bonus] or 0)
end

--- Check whether an actor has a proficiency by text ID.
function M.has_proficiency(actor, prof_id)
    if not actor then
        return false
    end
    local r = services.proficiencies.has_id_text(actor, prof_id)
    return r and r.ok and r.value == true
end

--- Read a character's proficiency practice percentage (0..100).
function M.proficiency_percent(actor, prof_id)
    if not actor then
        return 0
    end
    local gid = M.safe_id("proficiency", prof_id)
    if not gid then
        return 0
    end
    local r = services.proficiencies.get(actor, gid)
    if not r or not r.ok or not r.value then
        return 0
    end
    return (r.value.practice or 0) * 100
end

--- Read effective spell level on a character (default -1).
function M.spell_level(actor, spell_id)
    if not actor then
        return -1
    end
    local r = services.spells.effective_level(actor, spell_id)
    if not r or not r.ok or r.value == nil then
        return -1
    end
    return r.value
end

--- Read a numeric field from character snapshot needs (default 0).
function M.char_need(actor, field)
    local snap = M.char_snap(actor)
    if not snap or not snap.needs then
        return 0
    end
    return snap.needs[field] or 0
end

--- Read kill XP on a character (default 0).
function M.kill_xp(actor)
    local snap = M.char_snap(actor)
    if not snap or not snap.progression then
        return 0
    end
    return snap.progression.kill_xp or 0
end

--- Read a character's needs field via services.needs.get (sleep_deprivation, sleepiness, etc.).
function M.get_need_value(actor, field)
    if not actor then
        return 0
    end
    local r = services.needs.get(actor)
    if r and r.ok and r.value and r.value[field] ~= nil then
        return r.value[field]
    end
    return 0
end

--- Adjust a character's needs field relatively (delta added to current value).
function M.adjust_need(actor, field, delta)
    if not actor then
        return
    end
    local cur = M.get_need_value(actor, field)
    services.needs.set(actor, { [field] = M.round_half_away(cur + delta) })
end

--- Adjust a vitamin level by signed delta.
function M.adjust_vitamin(actor, vitamin_id, delta)
    if not actor then
        return
    end
    local gid = M.safe_id("vitamin", vitamin_id)
    if not gid then
        return
    end
    local r = services.needs.get_vitamin(actor, gid)
    local cur = (r and r.ok and r.value) or 0
    services.needs.set_vitamin(actor, gid, math.floor(cur + delta + 0.5))
end

--- Check whether a creature currently has an effect.
function M.has_effect(actor, eff_id)
    if not actor then
        return false
    end
    local gid = M.safe_id("effect", eff_id)
    if not gid then
        return false
    end
    local r = services.effects.has(actor, gid, nil, nil)
    return r and r.ok and r.value == true
end

--- Apply an effect to a creature (negative turns sets permanent = true).
function M.add_effect(actor, eff_id, turns)
    if not actor then
        return
    end
    local gid = M.safe_id("effect", eff_id)
    if not gid then
        return
    end
    if turns < 0 then
        services.effects.add(actor, gid, services.time.duration_from_turns(1), { permanent = true })
    else
        services.effects.add(actor, gid, services.time.duration_from_turns(math.floor(turns)))
    end
end

--- Remove an effect across all body parts or one specific body part.
function M.remove_effect(actor, eff_id, bp)
    if not actor then
        return
    end
    local gid = M.safe_id("effect", eff_id)
    if not gid then
        return
    end
    local bp_gid = nil
    if type(bp) == "string" and bp ~= "" and bp ~= "ALL" then
        bp_gid = M.safe_id("body_part", bp)
    end
    services.effects.remove(actor, gid, bp_gid)
end

--- Read current or maximum HP of a character body part.
function M.char_hp(actor, bp, is_max)
    if not actor then
        return 0
    end
    local gid = M.safe_id("body_part", bp)
    if not gid then
        return 0
    end
    local r = is_max and services.characters.hp_max(actor, gid) or services.characters.hp(actor, gid)
    return (r and r.ok and r.value) or 0
end

--- Check whether a character body part is currently below its maximum HP.
function M.body_part_below_max_hp(actor, bp)
    return M.char_hp(actor, bp, false) < M.char_hp(actor, bp, true)
end

--- Set or add HP on a character body part (supports "ALL_MINOR" for absolute assignment).
function M.set_char_hp(actor, bp, val, op)
    if not actor then
        return
    end
    if bp == "ALL_MINOR" then
        services.characters.set_hp_group(actor, "ALL_MINOR", M.round_half_away(val))
        return
    end
    local gid = M.safe_id("body_part", bp)
    if not gid then
        return
    end
    local target = val
    if op == "+=" then
        target = M.char_hp(actor, bp, false) + val
    end
    services.characters.set_hp(actor, gid, M.round_half_away(target), true)
end

--- Add a morale modifier to a character.
function M.add_morale(actor, mid, bonus, max_bonus, dur_turns, decay_turns)
    if not actor then
        return
    end
    local gid = M.safe_id("morale", mid)
    if not gid then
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

--- Check whether a creature has a given species ID.
function M.has_species(actor, species_id)
    if not actor then
        return false
    end
    local gid = M.safe_id("species", species_id)
    if not gid then
        return false
    end
    local r = services.creatures.has_species(actor, gid)
    return r and r.ok and r.value == true
end

--- Count monsters matching any of species_ids within radius around actor.
function M.species_nearby(actor, species_ids, rad)
    local snap = M.creature_snap(actor)
    local pos = snap and snap.position
    if not pos then
        return 0
    end
    local gids = {}
    for _, sp in ipairs(species_ids) do
        local gid = M.safe_id("species", sp)
        if gid then
            table.insert(gids, gid)
        end
    end
    if #gids == 0 then
        return 0
    end
    local r = services.monsters.count_species_nearby(pos, gids, { radius = math.floor(rad or 1000), attitude = "both" })
    return (r and r.ok and r.value) or 0
end

--- Count nearby characters matching attitude around observer.
function M.chars_nearby(actor, rad, attitude)
    local snap = M.creature_snap(actor)
    local pos = snap and snap.position
    if not pos then
        return 0
    end
    local r = services.characters.count_nearby(pos, actor, { radius = math.floor(rad or 1000), attitude = attitude or "all" })
    return (r and r.ok and r.value) or 0
end

--- Return true when a character's wielded item uses the named weapon skill.
function M.wielded_has_skill(actor, skill_id)
    if not actor then
        return false
    end
    local gid = M.safe_id("skill", skill_id)
    if not gid then
        return false
    end
    local r = services.inventory.wielded_matches(actor, gid)
    return r and r.ok and r.value == true
end

--- Return true when a character wears an item bearing the given json_flag.
function M.has_worn_flag(actor, flag_id)
    if not actor then
        return false
    end
    local gid = M.safe_id("json_flag", flag_id)
    if not gid then
        return false
    end
    local r = services.inventory.has_worn_flag(actor, gid)
    return r and r.ok and r.value == true
end

--- Return the Chebyshev (rl_dist) distance between two tripoints.
function M.rl_dist(a, b)
    if not a or not b or a.z ~= b.z then
        return 999999
    end
    return math.max(math.abs((a.x or 0) - (b.x or 0)), math.abs((a.y or 0) - (b.y or 0)))
end

--- Find a position near actor (with optional terrain selector / z override) and store it on actor.
function M.store_location(actor, key, terrain_id, wopts, z_override)
    local snap = M.creature_snap(actor)
    local base_pos = snap and snap.position
    if not base_pos then
        return nil
    end
    if terrain_id ~= nil then
        local tid = M.safe_id("terrain", terrain_id)
        if not tid then
            return nil
        end
        local wr = services.world.find_location(base_pos, { kind = "terrain", id = tid }, wopts or {})
        if not (wr and wr.found and wr.position) then
            return nil
        end
        base_pos = wr.position
    end
    if z_override ~= nil then
        base_pos = services.coords.tripoint_abs_ms(base_pos.x or 0, base_pos.y or 0, z_override)
    end
    M.set_actor_var(actor, key, base_pos)
    return base_pos
end

--- Teleport a character to a previously saved actor tripoint variable.
function M.teleport_to_var(actor, key)
    if not actor then
        return
    end
    local pos = M.var_tripoint(actor, key)
    if pos then
        services.relocation.teleport_character(actor, pos)
    end
end

--- Return the active weather ID string, or nil.
function M.weather_id()
    local cur = services.weather.current()
    return cur and cur.weather and cur.weather.value or nil
end

--- Compute the current moon phase index (0..7).
function M.moon_phase()
    local cal = services.time.calendar()
    local sl = (cal and cal.season_length and cal.season_length.turns) or 7862400
    local moon_dur = (sl / 7862400.0) * (29.530588 * 86400)
    if moon_dur <= 0 then
        return 0
    end
    local tz = (cal and cal.turn_zero and cal.turn_zero.turn) or 0
    local num_middays = math.floor((services.turn() - tz + 43200) / 86400)
    local phase_change = (num_middays * 86400) / moon_dur
    return math.floor(phase_change * 8 + 0.5) % 8
end

--- Translate and expand a text string for an optional speaker character and context values.
function M.expand_text(raw, actor, ctx_vars)
    local translated = services.translate(raw)
    local r = services.text.expand_for(translated, actor, nil, nil, ctx_vars, true)
    if r and r.ok and type(r.value) == "string" then
        return r.value
    end
    return translated
end

--- Expand a translated message and append it to the message log.
function M.msg(raw, severity, actor, ctx_vars)
    services.messages.add(M.expand_text(raw, actor, ctx_vars), severity)
end

--- Expand a translated notice popup and present it via ccb.presentation.notice.
function M.notice(raw, actor, ctx_vars)
    ccb.presentation.notice(M.expand_text(raw, actor, ctx_vars))
end

return M
