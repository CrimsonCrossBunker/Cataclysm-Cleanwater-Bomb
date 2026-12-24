-- Shared ccb.services and ccb_hooks helper utilities for DDA character, bionics,
-- mutations, needs, and martial arts native logic modules.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local jmath = require("jmath")
local services = ccb.services

local M = {}

local CREATURE_SIZES = { tiny = 1, small = 2, medium = 3, large = 4, huge = 5 }

function M.safe_id(kind, name)
    if type(name) ~= "string" or name == "" then
        return nil
    end
    local ok, gid = pcall(services.types.id, kind, name)
    return (ok and gid and gid:is_valid()) and gid or nil
end

local function actor_typed_bool(actor, kind, name, fn)
    local gid = actor and M.safe_id(kind, name) or nil
    if not gid then
        return false
    end
    local r = fn(actor, gid)
    return r.ok and r.value == true
end

local function actor_typed_call(actor, kind, name, fn, ...)
    local gid = actor and M.safe_id(kind, name) or nil
    if gid then
        return fn(actor, gid, ...)
    end
end

local function get_effect_snap(actor, eff_id, bp_id)
    local gid = actor and M.safe_id("effect", eff_id) or nil
    if not gid then
        return nil
    end
    local bpg = (bp_id and bp_id ~= "") and M.safe_id("body_part", bp_id) or nil
    local r = services.effects.get(actor, gid, bpg)
    return (r.ok and r.value) or nil
end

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
    return (tgt ~= nil and tgt.kind ~= "item") and tgt or nil
end

function M.char_snap(actor)
    if not actor or actor.kind == "item" then return nil end
    local r = services.characters.snapshot(actor)
    return r.ok and r.value or nil
end

function M.creature_snap(actor)
    if not actor or actor.kind == "item" then return nil end
    local r = services.creatures.snapshot(actor)
    return r.ok and r.value or nil
end

function M.creature_pos(actor)
    local cs = M.creature_snap(actor)
    return cs and cs.position or nil
end

function M.creature_size(actor)
    local cs = M.creature_snap(actor)
    return (cs and cs.size and CREATURE_SIZES[cs.size]) or 3
end

function M.adjust_char(actor, adjustments)
    if actor and type(adjustments) == "table" then services.characters.adjust(actor, adjustments) end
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

function M.is_monster(actor)
    if not actor or actor.kind == "item" then
        return false
    end
    if actor.subtype ~= nil then
        return actor.subtype == "monster"
    end
    local cs = M.creature_snap(actor)
    return cs ~= nil and cs.kind == "monster"
end

function M.can_see(actor)
    local s = M.char_snap(actor)
    return not (s and s.senses and s.senses.can_see == false)
end

function M.is_deaf(actor)
    local s = M.char_snap(actor)
    return s ~= nil and s.senses ~= nil and s.senses.deaf == true
end

function M.is_outside(actor)
    local s = M.char_snap(actor)
    return s ~= nil and s.creature ~= nil and s.creature.outside == true
end

function M.char_pain(actor)
    local s = M.char_snap(actor)
    return (s and s.creature and s.creature.pain) or 0
end

function M.char_base_pain(actor)
    if not actor then return 0 end
    local r = services.needs.get_base_pain(actor)
    return (r and r.ok and r.value) or 0
end

function M.mod_base_pain(actor, delta)
    if not actor then return 0 end
    local r = services.needs.modify_base_pain(actor, math.floor(delta + 0.5))
    return (r and r.ok and r.value) or 0
end

function M.char_stat(actor, field)
    local s = M.char_snap(actor)
    return (s and s.stats and s.stats[field]) or 0
end

function M.char_need(actor, field)
    local s = M.char_snap(actor)
    return (s and s.needs and s.needs[field]) or 0
end

local function unwrap_var(r, fallback)
    if r and r.ok and r.value and r.value.exists and r.value.value ~= nil then
        return r.value.value
    end
    return fallback
end

function M.var_num_opt(actor, key)
    return actor and unwrap_var(services.variables.get_number(actor, key), nil) or nil
end

function M.var_num(actor, key, default_val)
    local v = M.var_num_opt(actor, key)
    return v ~= nil and v or (default_val or 0)
end

function M.set_var(actor, key, val)
    if actor then services.variables.set(actor, key, val) end
end

function M.adjust_var_num(actor, key, delta)
    if actor then M.set_var(actor, key, M.var_num(actor, key, 0) + delta) end
end

function M.global_num(key, default_val)
    return unwrap_var(services.variables.get_global_number(key), default_val or 0)
end

function M.global_str(key, default_val)
    return unwrap_var(services.variables.get_global_string(key), default_val or "")
end

function M.set_global(key, val)
    services.variables.set_global(key, val)
end

function M.deact_char(actor, deact_key)
    if actor and deact_key then
        M.set_var(actor, deact_key, 1)
    end
    return false
end

function M.rand_int(lo, hi)
    local a, b = math.floor(lo or 0), math.floor(hi or 0)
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

function M.pick_weighted(entries, actor, p)
    if type(entries) ~= "table" or #entries == 0 then
        return false
    end
    local eligible, weights, total = {}, {}, 0
    for i = 1, #entries do
        local entry = entries[i]
        if entry.when == nil or entry.when(actor, p) then
            local w = type(entry.weight) == "function" and entry.weight(actor, p) or entry.weight
            w = tonumber(w) or 0
            if w > 0 and w == w then
                eligible[#eligible + 1] = entry
                weights[#weights + 1] = w
                total = total + w
            end
        end
    end
    if #eligible == 0 or total <= 0 then
        return false
    end
    local chosen = eligible[services.random.weighted_index(weights) or 0]
    if not chosen then
        return false
    end
    if type(chosen.run) == "function" then
        return chosen.run(actor, p)
    elseif type(chosen.run) == "string" then
        local args = type(chosen.args) == "function" and chosen.args(actor, p)
            or (type(chosen.args) == "table" and chosen.args or { actor = actor })
        return hooks.call(chosen.run, args)
    end
    return true
end

function M.expand_text(text, speaker, interlocutor, vars)
    if type(text) ~= "string" then
        return ""
    end
    local tr = services.translate(text)
    if tr == "" or not services.text or not services.text.expand_for then
        return tr
    end
    local sp = (speaker ~= nil and speaker.kind ~= "item") and speaker or nil
    local it = (interlocutor ~= nil and interlocutor.kind ~= "item") and interlocutor or nil
    local r = services.text.expand_for(tr, sp, it, nil, vars, true)
    return (r and r.ok and r.value ~= nil) and r.value or tr
end

function M.msg(text, msg_type, speaker)
    if text ~= nil then
        services.messages.add(M.expand_text(text, speaker), msg_type or "neutral")
    end
end

function M.msg_snippet(cat, msg_type, speaker)
    local raw = services.snippets.native_random(cat)
    if raw and raw ~= "" then
        services.messages.add(M.expand_text(raw, speaker), msg_type or "neutral")
    end
end

function M.has_trait(actor, trait_id)
    if not actor then
        return false
    end
    local r = services.mutations.has_id_text(actor, trait_id)
    return r.ok and r.value == true
end

function M.has_any_trait(actor, trait_ids)
    for i = 1, #trait_ids do
        if M.has_trait(actor, trait_ids[i]) then
            return true
        end
    end
    return false
end

function M.grant_trait(actor, trait_id, variant)
    actor_typed_call(actor, "mutation", trait_id, services.mutations.replace, variant)
end

function M.lose_trait(actor, trait_id)
    actor_typed_call(actor, "mutation", trait_id, services.mutations.erase)
end

function M.mutate(actor, true_random_chance, use_vitamins)
    if actor then
        services.mutations.mutate(actor, true_random_chance or 0, use_vitamins ~= false)
    end
end

function M.mutate_category(actor, cat_id, use_vitamins, true_random)
    actor_typed_call(actor, "mutation_category", cat_id, services.mutations.mutate_category, use_vitamins == true, true_random ~= false)
end

function M.has_flag(actor, flag_id)
    if not (actor and type(flag_id) == "string" and flag_id ~= "") then return false end
    local r = services.creatures.has_flag_text(actor, flag_id)
    return r.ok and r.value == true
end

function M.has_worn_flag(actor, flag_id)
    return actor_typed_bool(actor, "json_flag", flag_id, services.inventory.has_worn_flag)
end

function M.has_bionic(actor, bid)
    if not actor then
        return false
    end
    if bid == "ANY" then
        local s = services.bionics.summary(actor)
        return s.ok and s.value and (s.value.installed_count or 0) > 0
    end
    return actor_typed_bool(actor, "bionic", bid, services.bionics.has)
end

function M.bionic_power(actor, which)
    local r = actor and services.bionics.summary(actor) or nil
    if not (r and r.ok and r.value) then
        return 0
    end
    local cur = (r.value.power and r.value.power:value("millijoule")) or 0
    local mx = (r.value.maximum_power and r.value.maximum_power:value("millijoule")) or 0
    if which == "power_max" then
        return mx
    elseif which == "power_percentage" then
        return mx == 0 and 0 or (cur * 100.0 / mx)
    end
    return cur
end

function M.set_bionic_power(actor, millijoules)
    if actor then
        services.bionics.set_power(actor, services.units.new("energy", math.floor((millijoules or 0) + 0.5), "millijoule"))
    end
end

function M.adjust_bionic_power(actor, delta_mj)
    if actor then
        M.set_bionic_power(actor, M.bionic_power(actor, "power") + (delta_mj or 0))
    end
end

function M.learn_recipe(actor, recipe_id)
    actor_typed_call(actor, "recipe", recipe_id, services.recipes.learn)
end

function M.forget_recipe(actor, recipe_id)
    actor_typed_call(actor, "recipe", recipe_id, services.recipes.forget)
end

function M.has_effect(actor, eff_id, bp_id, intensity)
    local gid = actor and M.safe_id("effect", eff_id) or nil
    if not gid then
        return false
    end
    local bpg = (bp_id and bp_id ~= "") and M.safe_id("body_part", bp_id) or nil
    local r = services.effects.has(actor, gid, bpg, intensity)
    return r.ok and r.value == true
end

function M.has_any_effect(actor, eff_ids)
    for i = 1, #eff_ids do
        if M.has_effect(actor, eff_ids[i]) then
            return true
        end
    end
    return false
end

function M.effect_intensity(actor, eff_id, bp_id)
    local v = get_effect_snap(actor, eff_id, bp_id)
    return (v and v.intensity ~= nil) and v.intensity or 0
end

function M.effect_dur_turns(actor, eff_id, bp_id)
    local v = get_effect_snap(actor, eff_id, bp_id)
    return (v and v.duration and v.duration.turns ~= nil) and v.duration.turns or 0
end

function M.add_effect(actor, eff_id, turns, bp_id, intensity, force)
    local gid = actor and M.safe_id("effect", eff_id) or nil
    if not gid then
        return
    end
    local opts = {}
    if bp_id == "RANDOM" then
        local pr = services.characters.pick_body_part(actor)
        if pr.ok and pr.value and pr.value.body_part then
            opts.body_part = pr.value.body_part
        end
    elseif bp_id and bp_id ~= "" then
        opts.body_part = M.safe_id("body_part", bp_id)
    end
    if intensity ~= nil then
        opts.intensity = math.floor(intensity)
    end
    if force ~= nil then
        opts.force = (force == true)
    end
    local t = tonumber(turns) or 0
    if t < 0 then
        opts.permanent = true
        services.effects.add(actor, gid, services.time.duration_from_turns(1), opts)
    else
        services.effects.add(actor, gid, services.time.duration_from_turns(math.floor(t)), opts)
    end
end

function M.remove_effect(actor, eff_id, bp_id)
    local gid = actor and M.safe_id("effect", eff_id) or nil
    if gid then
        services.effects.remove(actor, gid, (bp_id and bp_id ~= "") and M.safe_id("body_part", bp_id) or nil)
    end
end

function M.adjust_effect_intensity(actor, eff_id, delta, bp_id)
    local gid = actor and M.safe_id("effect", eff_id) or nil
    if gid then
        services.effects.adjust_intensity(actor, gid, math.floor(delta + 0.5), (bp_id and bp_id ~= "") and M.safe_id("body_part", bp_id) or nil)
    end
end

function M.add_morale(actor, morale_id, bonus, max_bonus, dur_turns, decay_turns)
    local gid = actor and M.safe_id("morale", morale_id) or nil
    if not gid then
        return
    end
    local opts = {}
    if dur_turns ~= nil then
        opts.duration = services.time.duration_from_turns(math.floor(dur_turns))
    end
    if decay_turns ~= nil then
        opts.decay_start = services.time.duration_from_turns(math.floor(decay_turns))
    end
    services.morale.add(actor, gid, math.floor(bonus), math.floor(max_bonus), opts)
end

function M.remove_morale(actor, morale_id)
    actor_typed_call(actor, "morale", morale_id, services.morale.remove)
end

function M.vitamin(actor, vit_id)
    local gid = actor and M.safe_id("vitamin", vit_id) or nil
    if not gid then
        return 0
    end
    local r = services.needs.get_vitamin(actor, gid)
    return (r.ok and r.value) or 0
end

function M.set_vitamin(actor, vit_id, amount)
    actor_typed_call(actor, "vitamin", vit_id, services.needs.set_vitamin, math.floor(amount + 0.5))
end

function M.adjust_vitamin(actor, vit_id, delta)
    actor_typed_call(actor, "vitamin", vit_id, services.needs.modify_vitamin, math.floor(delta + 0.5))
end

function M.addiction_intensity(actor, add_id)
    local gid = actor and M.safe_id("addiction", add_id) or nil
    local r = gid and services.addictions.get(actor, gid) or nil
    return (r and r.ok and r.value and r.value.intensity) or 0
end

function M.addiction_sated_turns(actor, add_id)
    local gid = actor and M.safe_id("addiction", add_id) or nil
    local r = gid and services.addictions.get(actor, gid) or nil
    if r and r.ok and r.value and r.value.present and r.value.sated then
        return r.value.sated.turns or 0
    end
    return 0
end

function M.set_addiction_sated_turns(actor, add_id, turns)
    actor_typed_call(actor, "addiction", add_id, services.addictions.set, {
        sated = services.time.duration_from_turns(math.floor(turns + 0.5)),
    })
end

M.addiction_rational = jmath.addiction_rational

function M.health(actor)
    return M.needs_val(actor, "lifestyle")
end

function M.adjust_health(actor, delta)
    if actor then services.needs.modify_health(actor, { lifestyle = math.floor(delta + 0.5) }) end
end

function M.adjust_pain(actor, delta, raw)
    if not actor then return end
    local d = math.floor(delta + 0.5)
    if raw then services.needs.modify_raw_pain(actor, d) else services.needs.modify_pain(actor, d) end
end

function M.needs_val(actor, nkey)
    local r = actor and services.needs.get(actor) or nil
    return (r and r.ok and r.value and r.value[nkey]) or 0
end

function M.adjust_needs(actor, nkey, delta)
    if actor then
        services.needs.set(actor, { [nkey] = math.floor(M.needs_val(actor, nkey) + delta + 0.5) })
    end
end

function M.adjust_calories(actor, delta, ignore_weariness)
    if actor then
        services.needs.modify_calories(actor, math.floor(delta + 0.5), ignore_weariness == true)
    end
end

function M.adjust_hp(actor, bp, delta)
    local gid = actor and M.safe_id("body_part", bp) or nil
    if not gid then
        return
    end
    local r = services.characters.hp(actor, gid)
    local cur = (r.ok and r.value) or 0
    services.characters.set_hp(actor, gid, math.floor(cur + delta + 0.5), true)
end

function M.set_moves(actor, target)
    local r = actor and services.characters.adjust(actor, { moves = 0 }) or nil
    if r and r.ok and r.value and r.value.after and r.value.after.moves ~= nil then
        local delta = math.floor(target + 0.5) - r.value.after.moves
        if delta ~= 0 then
            services.characters.adjust(actor, { moves = delta })
        end
    end
end

function M.coverage(actor, bp_id)
    local gid = actor and M.safe_id("body_part", bp_id) or nil
    local r = gid and services.characters.coverage(actor, gid) or nil
    return (r and r.ok and r.value) or 0
end

function M.chars_nearby(actor, radius, attitude)
    local pos = M.creature_pos(actor)
    if not pos then
        return 0
    end
    local r = services.characters.count_nearby(pos, actor, {
        radius = math.floor(radius or 1000),
        attitude = attitude or "any",
    })
    return (r.ok and r.value) or 0
end

local function monster_gid_list(ids)
    if not (ids and #ids > 0) then
        return nil
    end
    local gids = {}
    for i = 1, #ids do
        local g = M.safe_id("monster", ids[i])
        if g then
            gids[#gids + 1] = g
        end
    end
    return gids
end

function M.mons_nearby(actor, ids, radius, attitude, origin)
    local pos = origin or M.creature_pos(actor)
    if not pos then
        return 0
    end
    local r = services.monsters.count_nearby(pos, monster_gid_list(ids), {
        radius = math.floor(radius or 1000),
        attitude = attitude or "both",
    })
    return (r.ok and r.value) or 0
end

function M.nearby_monsters(origin, radius, ids)
    if not origin then
        return {}
    end
    local r = services.monsters.nearby(origin, math.floor(radius or 60), monster_gid_list(ids))
    return (r.ok and r.value) or {}
end

function M.field_strength(pos, field_id)
    local gid = pos and M.safe_id("field", field_id) or nil
    return gid and (services.world.field_strength(pos, gid) or 0) or 0
end

function M.add_field_area(pos, field_id, opts)
    if pos and M.safe_id("field", field_id) then
        services.gameplay.environment.add_field_area(pos, field_id, opts)
    end
end

function M.cast_spell(caster, spell_id, opts)
    local gid = caster and M.safe_id("spell", spell_id) or nil
    if not gid then
        return
    end
    if M.is_monster(caster) then
        services.monsters.cast_spell(caster, gid, opts)
    else
        services.characters.cast_spell(caster, gid, opts)
    end
end

function M.teleport_creature(creature, pos, opts)
    if creature and pos then
        services.relocation.teleport_creature(creature, pos, opts)
    end
end

function M.spawn_item(actor, id_str, count, use_group, force_equip)
    if not actor then
        return
    end
    local opts = force_equip and { force_equip = true } or {}
    local gid = M.safe_id(use_group and "item_group" or "item", id_str)
    if not gid then
        return
    end
    if use_group then
        for _ = 1, math.max(1, math.floor(count or 1)) do
            services.inventory.receive_group(actor, gid, opts)
        end
    else
        services.inventory.receive_item(actor, gid, math.floor(count or 1), opts)
    end
end

function M.has_item(actor, item_id)
    return actor_typed_bool(actor, "item", item_id, services.inventory.has_type)
end

function M.remove_item_type(actor, item_id)
    actor_typed_call(actor, "item", item_id, services.inventory.remove_type)
end

function M.emit_sound(pos, volume, kind, message, ambient)
    if pos then
        services.sound.emit(pos, volume, kind, services.translate(message or ""), ambient == true)
    end
end

function M.play_sound_if_audible(id, variant, volume)
    services.sound.play_if_audible(id, variant, volume)
end

function M.open_topic(actor, topic)
    if actor and topic then
        services.characters.open_topic(actor, topic)
    end
end

function M.has_profession(actor, prof_id)
    if not (actor and prof_id) then
        return false
    end
    local r = services.characters.has_profession(actor, prof_id)
    return r.ok and r.value == true
end

function M.player_can_see(actor)
    local r = actor and services.creatures.player_can_see(actor) or nil
    return r ~= nil and r.ok and r.value == true
end

function M.transform_pos_radius(pos, radius, tr_id)
    local gid = pos and M.safe_id("terrain_furniture_transform", tr_id) or nil
    if gid then
        services.world.transform_radius(pos, radius or 0, gid, nil)
    end
end

function M.offset_passable(pos, dx, dy)
    if not pos then
        return nil
    end
    local pt = services.coords.tripoint_abs_ms((pos.x or 0) + dx, (pos.y or 0) + dy, pos.z or 0)
    return (pt and services.gameplay.environment.is_passable(pt)) and pt or nil
end

function M.time_since(point_turns)
    return point_turns ~= nil and (services.turn() - point_turns) or -1
end

function M.expand_snippet_category(cat, actor)
    local raw = services.snippets.native_random(cat)
    return (raw and raw ~= "") and M.expand_text(raw, actor) or M.expand_text(cat, actor)
end

function M.season_id()
    local s = services.time_snapshot()
    return s and s.season_id or nil
end

function M.weather_id()
    local w = services.weather.current()
    return w and w.weather and w.weather.value or nil
end

function M.dimension()
    return services.gameplay.environment.dimension()
end

function M.time_until_named(kind)
    local snap = services.time.snapshot()
    if not snap then
        return 0
    end
    local now = snap.turn or 0
    local target = (kind == "sunset" and snap.sunset and snap.sunset.turn)
        or (kind == "sunrise" and snap.sunrise and snap.sunrise.turn)
        or nil
    if not target then
        return 0
    end
    local ret = target - now
    return ret < 0 and (ret + 86400) or ret
end

function M.register_char_recurring(specs)
    for i = 1, #specs do
        local s = specs[i]
        hooks.every({
            id = s.id,
            scope = "character",
            interval = s.interval,
            legacy_due_key = s.legacy_due_key,
            deact_key = s.deact_key,
        })
    end
end

function M.choose_menu(actor, spec, p)
    local items, by_id = {}, {}
    for i = 1, #(spec.choices or {}) do
        local c = spec.choices[i]
        if c.when == nil or c.when(actor, p) == true then
            local enabled = (c.enabled == nil or c.enabled(actor, p) == true)
            if enabled or c.show_disabled then
                local cid = c.id or tostring(i)
                items[#items + 1] = {
                    id = cid,
                    label = M.expand_text(c.label, actor),
                    description = c.description and M.expand_text(c.description, actor) or nil,
                    enabled = enabled,
                }
                by_id[cid] = c
            end
        end
    end
    if #items == 0 then
        return false
    end
    local res = services.interaction.choose(items, {
        title = M.expand_text(spec.title or "Pick an option", actor),
        allow_cancel = spec.allow_cancel ~= false,
    })
    local chosen = (res and res.accepted and res.id) and by_id[res.id] or nil
    if not chosen then
        return false
    end
    if type(chosen.run) == "function" then
        chosen.run(actor, p)
    elseif type(chosen.run) == "string" then
        hooks.call(chosen.run, { actor = actor })
    end
    return true
end

return M
