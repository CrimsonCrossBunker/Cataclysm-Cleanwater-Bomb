local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services

return function(core)
function core.vitamin(actor, vit_id)
    if not actor then
        return 0
    end
    local gid = core.safe_id("vitamin", vit_id)
    if not gid then
        return 0
    end
    local r = services.needs.get_vitamin(actor, gid)
    if not r.ok then
        return 0
    end
    return r.value or 0
end

function core.adjust_vitamin(actor, vit_id, val, op)
    local gid = core.safe_id("vitamin", vit_id)
    if not (actor and gid) then
        return
    end
    local cur = core.vitamin(actor, vit_id)
    services.needs.set_vitamin(actor, gid, math.floor(core.apply_op(cur, val, op) + 0.5))
end

function core.adjust_calories(actor, val, op, ignore_weariness)
    if not actor then
        return
    end
    if op == "=" then
        services.needs.set_calories(actor, math.floor(val + 0.5))
        return
    end
    local s = core.char_snap(actor)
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

function core.char_hp(actor, bp, is_max)
    if not actor then
        return 0
    end
    local cs = core.creature_snap(actor)
    if cs and cs.kind == "monster" then
        return is_max and (cs.hp_max or 0) or (cs.hp or 0)
    end
    if bp == "ALL" or bp == "ALL_MAJOR" or bp == "ALL_MINOR" then
        if is_max then
            local s = core.char_snap(actor)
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
    local gid = core.safe_id("body_part", bp)
    if not gid then
        return 0
    end
    local r = is_max and services.characters.hp_max(actor, gid) or services.characters.hp(actor, gid)
    return (r.ok and r.value) or 0
end

function core.set_char_hp(actor, bp, val, op)
    if not actor then
        return
    end
    local cs = core.creature_snap(actor)
    if cs and cs.kind == "monster" then
        local cur = cs.hp or 0
        local nxt = core.apply_op(cur, val, op)
        services.monsters.set_hp(actor, math.floor(nxt + 0.5))
        return
    end
    if bp == "ALL" or bp == "ALL_MAJOR" or bp == "ALL_MINOR" then
        if op == "=" then
            services.characters.set_hp_group(actor, bp, math.floor(val + 0.5))
        else
            local cur = core.char_hp(actor, bp, false)
            local nxt = core.apply_op(cur, val, op)
            services.characters.set_hp_group(actor, bp, math.floor(nxt + 0.5))
        end
        return
    end
    local gid = core.safe_id("body_part", bp)
    if not gid then
        return
    end
    local cur = core.char_hp(actor, bp, false)
    local nxt = core.apply_op(cur, val, op)
    services.characters.set_hp(actor, gid, math.floor(nxt + 0.5), true)
end

function core.char_pain(actor)
    local s = core.char_snap(actor)
    if not s or not s.creature then
        return 0
    end
    return s.creature.pain or 0
end

function core.char_base_pain(actor)
    if not actor then
        return 0
    end
    local r = services.needs.get_base_pain(actor)
    return (r.ok and r.value) or 0
end

function core.set_base_pain(actor, amount)
    if not actor then
        return 0
    end
    local r = services.needs.set_base_pain(actor, math.floor(tonumber(amount) or 0))
    return (r.ok and r.value) or 0
end

function core.mod_base_pain(actor, delta)
    if not actor then
        return 0
    end
    local r = services.needs.modify_base_pain(actor, math.floor(tonumber(delta) or 0))
    return (r.ok and r.value) or 0
end

function core.relieve_pain(actor, amount, thermal_relief_id, duration_turns)
    if not actor then
        return false
    end
    local budget = math.floor(tonumber(amount) or 0)
    if budget < 1 then
        return false
    end
    local eff_gid = core.safe_id("effect", thermal_relief_id)
    if not eff_gid then
        return false
    end
    local dur = services.time.duration_from_turns(math.max(0, math.floor(tonumber(duration_turns) or 0)))
    local r = services.needs.relieve_pain(actor, budget, eff_gid, dur)
    return r.ok == true
end

function core.set_pain(actor, val, op)
    if not actor then
        return
    end
    local cur = core.char_pain(actor)
    local nxt = core.apply_op(cur, val, op)
    services.characters.adjust(actor, { pain = math.floor(nxt - cur + 0.5) })
end

function core.char_health(actor)
    if not actor then
        return 0
    end
    local r = services.needs.get(actor)
    return (r.ok and r.value and r.value.lifestyle) or 0
end

function core.set_char_health(actor, val, op)
    if not actor then
        return
    end
    local cur = core.char_health(actor)
    local nxt = core.apply_op(cur, val, op)
    services.needs.modify_health(actor, { lifestyle = math.floor(nxt - cur + 0.5) })
end

function core.char_val_extra(actor, aspect)
    if not actor then
        return 0
    end
    local s = core.char_snap(actor)
    if s then
        if aspect == "fine_detail_vision_mod" then
            return s.senses and s.senses.fine_detail_vision_modifier or 0
        elseif aspect == "activity_level" then
            return s.activity and s.activity.level_index or 0
        elseif aspect == "morale" then
            return s.needs and s.needs.morale or 0
        elseif aspect == "focus" then
            return s.needs and s.needs.focus or 0
        elseif aspect == "instant_thirst" or aspect == "thirst" then
            return s.needs and (s.needs.instant_thirst or s.needs.thirst) or 0
        elseif aspect == "exp" then
            return s.progression and s.progression.kill_xp or 0
        elseif aspect == "sleep_deprivation" then
            local nr = services.needs.get(actor)
            return (nr.ok and nr.value and nr.value.sleep_deprivation) or 0
        elseif aspect == "stim" then
            local nr = services.needs.get(actor)
            return (nr.ok and nr.value and nr.value.stimulant) or 0
        elseif aspect == "pkill" then
            local nr = services.needs.get(actor)
            return (nr.ok and nr.value and nr.value.painkiller) or 0
        elseif aspect == "rad" then
            local nr = services.needs.get(actor)
            return (nr.ok and nr.value and nr.value.radiation) or 0
        end
    end
    local cs = core.creature_snap(actor)
    if cs then
        if aspect == "size" then
            local sz = { tiny = 1, small = 2, medium = 3, large = 4, huge = 5 }
            return sz[cs.size] or 3
        elseif aspect == "difficulty" then
            return cs.difficulty or 0
        elseif aspect == "anger" then
            return cs.anger or 0
        elseif aspect == "morale" then
            return cs.morale or 0
        end
    end
    return 0
end

function core.set_char_val_extra(actor, aspect, val, op)
    if not actor then
        return
    end
    if aspect == "rad" or aspect == "stim" or aspect == "pkill" or aspect == "sleep_deprivation"
        or aspect == "sleepiness" or aspect == "thirst" or aspect == "instant_thirst"
        or aspect == "focus" or aspect == "stamina" then
        local nr = services.needs.get(actor)
        local nkey = (aspect == "rad") and "radiation"
            or ((aspect == "stim") and "stimulant"
            or ((aspect == "pkill") and "painkiller"
            or ((aspect == "instant_thirst") and "thirst" or aspect)))
        local cur = (nr.ok and nr.value and nr.value[nkey]) or 0
        local nxt = core.apply_op(cur, val, op)
        services.needs.set(actor, { [nkey] = math.floor(nxt + 0.5) })
        return
    end
    if aspect == "anger" or aspect == "morale" then
        local cs = core.creature_snap(actor)
        if cs and cs.kind == "monster" then
            local cur = cs[aspect] or 0
            local nxt = core.apply_op(cur, val, op)
            services.monsters.set_disposition(actor, { [aspect] = math.floor(nxt + 0.5) })
        end
    end
end

function core.addiction(actor, add_id, field)
    if not actor then
        return 0
    end
    local gid = core.safe_id("addiction", add_id)
    if not gid then
        return 0
    end
    local r = services.addictions.get(actor, gid)
    if not r.ok or not r.value then
        return 0
    end
    if field == "turns" then
        return r.value.turns or 0
    end
    return r.value.intensity or 0
end

function core.mana(actor, which)
    if not actor then
        return 0
    end
    local r = services.spells.mana(actor)
    if not r.ok or not r.value then
        return 0
    end
    return r.value[which] or 0
end

function core.spell_level(actor, spell_id)
    if not actor then
        return -1
    end
    local r = services.spells.effective_level(actor, spell_id)
    if not r.ok or r.value == nil then
        return -1
    end
    return r.value
end

function core.spell_count(actor, school_id)
    if not actor then
        return 0
    end
    local gid = nil
    if school_id and school_id ~= "" then
        gid = core.safe_id("mutation", school_id)
        if not gid then
            return 0
        end
    end
    local r = services.spells.count(actor, gid)
    if not r.ok then
        return 0
    end
    return r.value or 0
end

function core.spell_difficulty(actor, spell_id, baseline)
    if not actor then
        return 0
    end
    local gid = core.safe_id("spell", spell_id)
    if not gid then
        return 0
    end
    local r = services.spells.difficulty(actor, gid, baseline == true)
    if not r.ok or r.value == nil then
        return 0
    end
    return r.value
end

function core.spell_exp(actor, spell_id)
    if not actor then
        return -1
    end
    local gid = core.safe_id("spell", spell_id)
    if not gid then
        return -1
    end
    local r = services.spells.get(actor, gid)
    if not r.ok or not r.value then
        return -1
    end
    return r.value.experience or 0
end

function core.spell_exp_for_level(spell_id, level)
    local gid = core.safe_id("spell", spell_id)
    return (gid and services.spells.experience_for_level(gid, math.floor(level))) or 0
end

function core.adjust_spell_exp(actor, spell_id, val, op)
    local gid = core.safe_id("spell", spell_id)
    if not (actor and gid) then
        return
    end
    local cur = core.spell_exp(actor, spell_id)
    services.spells.set_experience(actor, gid, math.floor(core.apply_op(cur, val, op) + 0.5), true)
end

function core.set_spell_adj(actor, prop, school, spell_id, mod_op, val, op)
    if not actor then
        return
    end
    if prop == "level" and school and school ~= "" and (not mod_op or mod_op == "+") then
        local gid = core.safe_id("mutation", school)
        if gid then
            local cur = 0
            local r = services.spells.school_level_adjustment(actor, gid)
            if r.ok and r.value then
                cur = r.value
            end
            local nxt = core.apply_op(cur, val, op)
            services.spells.set_school_level_adjustment(actor, gid, nxt)
        end
        return
    end
    local opts = {}
    if mod_op and mod_op ~= "" then
        opts.op = mod_op
    end
    if spell_id and spell_id ~= "" then
        opts.spell = core.safe_id("spell", spell_id)
    end
    if school and school ~= "" then
        opts.school = core.safe_id("mutation", school)
    end
    local delta = (op == "-=") and -val or val
    pcall(services.spells.adjust_casting, actor, prop, delta, opts)
end

function core.cast_spell(actor, spell_id, is_monster, opts)
    if not actor then
        return
    end
    local gid = core.safe_id("spell", spell_id)
    if not gid then
        return
    end
    if is_monster then
        services.monsters.cast_spell(actor, gid, opts)
    else
        services.characters.cast_spell(actor, gid, opts)
    end
end

function core.creature_cast_spell(caster, spell_id, opts)
    if not caster then
        return
    end
    local cs = core.creature_snap(caster)
    core.cast_spell(caster, spell_id, (cs and cs.kind == "monster"), opts)
end

function core.learn_recipe(actor, rid)
    local gid = core.safe_id("recipe", rid)
    if actor and gid then
        services.recipes.learn(actor, gid)
    end
end

function core.know_recipe(actor, rid)
    local gid = core.safe_id("recipe", rid)
    if not (actor and gid) then
        return false
    end
    local r = services.recipes.knows(actor, gid)
    return r.ok and r.value == true
end

function core.add_morale(actor, mid, bonus, max_bonus, dur_turns, decay_turns)
    local gid = core.safe_id("morale", mid)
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

function core.remove_morale(actor, mid)
    local gid = core.safe_id("morale", mid)
    if actor and gid then
        services.morale.remove(actor, gid)
    end
end

function core.assign_activity(actor, act_id, turns)
    local gid = core.safe_id("activity", act_id)
    if actor and gid then
        services.activities.assign_timed(actor, gid, services.time.duration_from_turns(math.floor(turns)))
    end
end

function core.damage_creature(actor, damage_type, amount, body_part)
    local gid = core.safe_id("damage_type", damage_type)
    if gid and actor then
        services.creatures.damage(actor, gid, amount, { body_part = core.safe_id("body_part", body_part) })
    end
end

function core.kill_creature(target)
    if not target then
        return
    end
    local cs = core.creature_snap(target)
    if cs and cs.kind == "monster" then
        services.monsters.die(target)
    else
        services.characters.die(target)
    end
end

function core.creature_pos(actor)
    local cs = core.creature_snap(actor)
    return cs and cs.position
end

function core.creature_z(actor)
    local cs = core.creature_snap(actor)
    return cs and cs.position and cs.position.z or 0
end

function core.creature_volume(actor)
    if not actor then
        return 0
    end
    local r = services.creatures.volume_ml(actor)
    if r.ok and r.value then
        return r.value
    end
    local ir = services.items.snapshot(actor)
    if ir.ok and ir.value then
        local v = ir.value.volume
        if type(v) == "number" then
            return v
        elseif v ~= nil and type(v.value) == "function" then
            return v:value("milliliter")
        elseif v ~= nil and type(v.value) == "number" then
            return v.value
        elseif ir.value.volume_ml then
            return ir.value.volume_ml
        end
    end
    return 0
end

function core.at_om_location(actor, loc_id)
    if type(loc_id) ~= "string" or loc_id == "" then
        return false
    end
    local s = core.char_snap(actor)
    if not s or not s.creature then
        return false
    end
    return services.overmap.matches_location(s.creature.position:project_to("omt"), loc_id)
end

function core.near_om_loc(actor, loc_id, radius)
    if type(loc_id) ~= "string" or loc_id == "" then
        return false
    end
    local s = core.char_snap(actor)
    if not s or not s.creature then
        return false
    end
    return services.overmap.matches_location_near(s.creature.position:project_to("omt"), loc_id, radius)
end

function core.char_on_furniture(actor, furn_id)
    local s = core.char_snap(actor)
    if not s or not s.creature then
        return false
    end
    return services.gameplay.environment.furniture_id(s.creature.position) == furn_id
end

function core.char_terrain_id(actor)
    local s = core.char_snap(actor)
    if not s or not s.creature then
        return nil
    end
    return services.gameplay.environment.terrain_id(s.creature.position)
end

function core.char_terrain_has_flag(actor, flag)
    local s = core.char_snap(actor)
    local fg = core.safe_id("json_flag", flag)
    if not s or not s.creature or not fg then
        return false
    end
    return services.gameplay.environment.terrain_has_flag(s.creature.position, flag)
end

function core.creature_terrain_has_flag(actor, flag)
    local cs = core.creature_snap(actor)
    local fg = core.safe_id("json_flag", flag)
    if not cs or not cs.position or not fg then
        return false
    end
    return services.gameplay.environment.terrain_has_flag(cs.position, flag)
end

function core.pos_terrain_has_flag(pos, flag)
    local fg = core.safe_id("json_flag", flag)
    return pos ~= nil and fg ~= nil and services.gameplay.environment.terrain_has_flag(pos, flag)
end

function core.char_in_field(actor, field)
    local s = core.char_snap(actor)
    local fg = core.safe_id("field", field)
    if not s or not s.creature or not fg then
        return false
    end
    return services.gameplay.environment.field_exists(s.creature.position, field, true)
end

function core.pos_in_field(pos, field)
    local fg = core.safe_id("field", field)
    return pos ~= nil and fg ~= nil and services.gameplay.environment.field_exists(pos, field, true)
end

function core.pos_is_outside(pos)
    return pos ~= nil and services.gameplay.environment.is_outside(pos) == true
end

function core.species_nearby(actor, species_ids, rad, loc)
    local pos = loc or core.creature_pos(actor)
    if not pos then
        return 0
    end
    local gids = {}
    for _, sp in ipairs(species_ids) do
        local g = core.safe_id("species", sp)
        if g then
            table.insert(gids, g)
        end
    end
    if #gids == 0 then
        return 0
    end
    local r = services.monsters.count_species_nearby(pos, gids, { radius = math.floor(rad or 1000), attitude = "both" })
    return (r.ok and r.value) or 0
end

function core.mons_nearby(actor, ids, rad, loc)
    local pos = loc or core.creature_pos(actor)
    if not pos then
        return 0
    end
    local gids = nil
    if ids and #ids > 0 then
        gids = {}
        for _, id in ipairs(ids) do
            local g = core.safe_id("monster", id)
            if g then
                table.insert(gids, g)
            end
        end
    end
    local r = services.monsters.count_nearby(pos, gids, { radius = math.floor(rad or 1000), attitude = "both" })
    return (r.ok and r.value) or 0
end

function core.chars_nearby(actor, rad, attitude)
    local pos = core.creature_pos(actor)
    if not pos then
        return 0
    end
    local r = services.characters.count_nearby(pos, actor, { radius = math.floor(rad or 1000), attitude = attitude or "any" })
    return (r.ok and r.value) or 0
end

function core.spawn_monster_pop(actor, mon_id, count, min_r, max_r)
    local pos = core.creature_pos(actor)
    if not pos then
        return
    end
    local gid = core.safe_id("monster", mon_id) or core.safe_id("monster_group", mon_id)
    if not gid then
        return
    end
    services.spawns.population(gid, pos, {
        count = math.floor(count),
        min_radius = math.floor(min_r),
        max_radius = math.floor(max_r),
    })
end

function core.spawn_npc(actor, tpl_id, opts, msg)
    local pos = core.creature_pos(actor)
    local gid = core.safe_id("npc_template", tpl_id)
    if not (pos and gid) then
        return
    end
    local r = services.spawns.npc(gid, pos, opts)
    if r.ok and msg and msg ~= "" then
        services.messages.add(msg, "neutral")
    end
end

end
