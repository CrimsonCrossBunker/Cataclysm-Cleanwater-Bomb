-- Shared pure-Lua helpers for dda items, vehicles, RoboFac/Exodii, factions, and spells modules.

local ccb = require("ccb")
local services = ccb.services

local M = {}

local function ok_val(r) return (r and r.ok) and r.value or nil end
local function ok_true(r) return r ~= nil and r.ok and r.value == true end
local function creature_or_nil(h) return (h ~= nil and h.kind ~= "item") and h or nil end

function M.safe_id(kind, name)
    if type(name) ~= "string" or name == "" then return nil end
    local ok, gid = pcall(services.types.id, kind, name)
    if not ok or not gid or not gid:is_valid() then return nil end
    return gid
end

function M.id_str(id_obj)
    if type(id_obj) == "string" then return id_obj end
    if type(id_obj) == "userdata" or type(id_obj) == "table" then return id_obj.value or tostring(id_obj) end
    return nil
end

function M.resolve_actor(p, fallback_to_avatar)
    local actor = type(p) == "table" and p.actor or nil
    if actor ~= nil and actor.kind ~= "item" then return actor end
    if fallback_to_avatar == false then return nil end
    if services.characters and services.characters.avatar then
        local ok, av = pcall(services.characters.avatar)
        if ok then return av end
    end
    return nil
end

function M.resolve_target(p)
    local tgt = type(p) == "table" and p.target or nil
    return (tgt ~= nil and tgt.kind ~= "item") and tgt or nil
end

function M.resolve_item(p)
    if type(p) ~= "table" then return nil end
    if p.target_item ~= nil and p.target_item.kind == "item" then return p.target_item end
    if p.item ~= nil and p.item.kind == "item" then return p.item end
    if p.target ~= nil and p.target.kind == "item" then return p.target end
    return nil
end

function M.truthy(v) return v ~= false and v ~= nil and v ~= 0 end
function M.clamp(v, lo, hi) return v < lo and lo or (v > hi and hi or v) end
function M.round_half_away(v) return v >= 0 and math.floor(v + 0.5) or math.ceil(v - 0.5) end

function M.apply_op(cur, val, op)
    if op == "=" then return val end
    if op == "+=" then return cur + val end
    if op == "-=" then return cur - val end
    if op == "*=" then return cur * val end
    return cur / val
end

function M.rand_int(lo, hi)
    local a, b = math.floor(lo or 0), math.floor(hi or 0)
    if b < a then a, b = b, a end
    return services.random.native_int(a, b)
end

function M.prob(num, den) return services.random.native_probability(num, den) end

function M.char_snap(actor) return creature_or_nil(actor) and ok_val(services.characters.snapshot(actor)) or nil end
function M.creature_snap(actor) return creature_or_nil(actor) and ok_val(services.creatures.snapshot(actor)) or nil end
function M.npc_snap(actor) return creature_or_nil(actor) and ok_val(services.npcs.get(actor)) or nil end
function M.item_snap(item_handle, rel_limit) return item_handle and ok_val(services.items.snapshot(item_handle, rel_limit)) or nil end

function M.is_avatar(actor)
    if not creature_or_nil(actor) then return false end
    if actor.subtype ~= nil then return actor.subtype == "avatar" end
    local s = M.char_snap(actor)
    return s ~= nil and s.avatar == true
end

function M.creature_pos(actor)
    local cs = M.creature_snap(actor)
    return cs and cs.position or nil
end

local function read_unit_value(uv, unit_name)
    local ut = type(uv)
    if ut == "number" then return uv end
    if ut ~= "table" and ut ~= "userdata" then return nil end
    if type(uv.value) == "function" then return uv:value(unit_name) end
    if type(uv.value) == "number" then return uv.value end
    return nil
end

function M.entity_volume(target)
    if not target then return 0 end
    if target.kind ~= "item" then
        local r = services.creatures.volume_ml(target)
        return (r.ok and r.value ~= nil) and r.value or 0
    end
    local snap = M.item_snap(target, 0)
    return snap and (read_unit_value(snap.volume, "milliliter") or snap.volume_ml or 0) or 0
end

function M.entity_weight(target)
    if not target then return 0 end
    if target.kind == "item" then
        local snap = M.item_snap(target, 0)
        if not snap then return 0 end
        local w = read_unit_value(snap.weight, "milligram")
        return w ~= nil and w or ((snap.weight_grams or 0) * 1000)
    end
    local s = M.char_snap(target)
    return (s and s.carrying and s.carrying.weight_grams) and (s.carrying.weight_grams * 1000) or 0
end

local function expand_item_tag(text, item_handle)
    if not (item_handle ~= nil and item_handle.kind == "item" and text:find("<npc_name>", 1, true)) then
        return text, nil
    end
    local snap = M.item_snap(item_handle, 0)
    local name = snap and (snap.display_name or snap.name or M.id_str(snap.id)) or ""
    local iid = snap and M.id_str(snap.id) or nil
    if name ~= "" then text = text:gsub("<npc_name>", name) end
    return text, iid
end

function M.expand_text(text, speaker, interlocutor, vars, item_id)
    local item_handle = (interlocutor ~= nil and interlocutor.kind == "item") and interlocutor or nil
    local tr, resolved_iid = expand_item_tag(services.translate(text), item_handle)
    if not (services.text and services.text.expand_for) then return tr end
    local iid = item_id or resolved_iid
    if not iid and item_handle then
        local snap = M.item_snap(item_handle, 0)
        iid = snap and M.id_str(snap.id) or nil
    end
    local r = services.text.expand_for(tr, creature_or_nil(speaker), creature_or_nil(interlocutor), iid, vars, true)
    return (r and r.ok and r.value ~= nil) and r.value or tr
end

function M.msg(text, msg_type, speaker, interlocutor, vars, item_id)
    services.messages.add(M.expand_text(text, speaker, interlocutor, vars, item_id), msg_type or "neutral")
end

function M.notice(text, speaker, interlocutor, vars, item_id)
    ccb.presentation.notice(M.expand_text(text, speaker, interlocutor, vars, item_id))
end

function M.emit_sound_at(pos, volume, kind, message, ambient)
    if pos then
        local msg = type(message) == "string" and services.translate(message) or message
        services.sound.emit(pos, volume, kind, msg, ambient)
    end
end

function M.var_num_opt(actor, key)
    if not actor then return nil end
    if actor.kind == "item" then
        local r = services.items.get_var(actor, key)
        return (r.ok and r.value ~= nil) and tonumber(r.value) or nil
    end
    local r = services.variables.get_number(actor, key)
    return (r.ok and r.value and r.value.exists) and r.value.value or nil
end

function M.var_num(actor, key) return M.var_num_opt(actor, key) or 0 end

function M.var_str(actor, key, default_val)
    if not actor then return default_val or "" end
    if actor.kind == "item" then
        local r = services.items.get_var(actor, key)
        return (r.ok and r.value ~= nil) and tostring(r.value) or (default_val or "")
    end
    local r = services.variables.get_string(actor, key)
    return (r.ok and r.value and r.value.exists and r.value.value ~= nil) and r.value.value or (default_val or "")
end

function M.var_exists(actor, key)
    if not actor then return false end
    if actor.kind == "item" then return services.items.get_var(actor, key).ok == true end
    local r = services.variables.get(actor, key)
    return r.ok and r.value and r.value.exists == true
end

function M.get_tripoint(actor, key)
    if not actor then return nil end
    if actor.kind == "item" then
        local r = services.items.get_var(actor, key)
        return (r.ok and r.value ~= nil) and r.value or nil
    end
    local r = services.variables.get_tripoint(actor, key)
    return (r.ok and r.value and r.value.exists) and r.value.value or nil
end

function M.set_var(actor, key, val)
    if not actor then return end
    local out = type(val) == "boolean" and (val and 1 or 0) or val
    if actor.kind == "item" then
        if out == nil then services.items.erase_var(actor, key) else services.items.set_var(actor, key, out) end
        return
    end
    if out == nil then services.variables.remove(actor, key) else services.variables.set(actor, key, out) end
end

function M.global_num(key)
    local r = services.variables.get_global_number(key)
    return (r.ok and r.value and r.value.exists and r.value.value ~= nil) and r.value.value or 0
end

function M.global_str(key, default_val)
    local r = services.variables.get_global_string(key)
    return (r.ok and r.value and r.value.exists and r.value.value ~= nil) and r.value.value or (default_val or "")
end

function M.global_exists(key)
    local r = services.variables.get_global(key)
    return r.ok and r.value and r.value.exists == true
end

function M.get_global_tripoint(key)
    local r = services.variables.get_global_tripoint(key)
    return (r.ok and r.value and r.value.exists) and r.value.value or nil
end

function M.set_global(key, val)
    if val == nil then services.variables.remove_global(key)
    elseif type(val) == "boolean" then services.variables.set_global(key, val and 1 or 0)
    else services.variables.set_global(key, val) end
end

function M.time_since(point_turns, unit_div)
    if point_turns == nil then return -1 end
    local diff = services.turn() - point_turns
    return (unit_div and unit_div ~= 1) and (diff / unit_div) or diff
end

function M.days_since_cataclysm() return services.time.calendar().now.turns_since_cataclysm / 86400 end
function M.weather_id() local cur = services.weather.current(); return (cur and cur.weather and cur.weather.value) or "" end
function M.season_id() local ts = services.time_snapshot(); return (ts and ts.season_id) or "" end

function M.has_trait(actor, trait_id)
    return creature_or_nil(actor) ~= nil and ok_true(services.mutations.has_id_text(actor, trait_id))
end

function M.has_any_trait(actor, ids)
    if not creature_or_nil(actor) then return false end
    for i = 1, #ids do
        if M.has_trait(actor, ids[i]) then return true end
    end
    return false
end

function M.grant_trait(actor, trait_id)
    local gid = M.safe_id("mutation", trait_id)
    if creature_or_nil(actor) and gid then services.mutations.replace(actor, gid) end
end

function M.lose_trait(actor, trait_id)
    local gid = M.safe_id("mutation", trait_id)
    if creature_or_nil(actor) and gid then services.mutations.erase(actor, gid) end
end

function M.has_bionic(actor, bid)
    if not creature_or_nil(actor) then return false end
    if bid == "ANY" then
        local s = services.bionics.summary(actor)
        return s.ok and s.value and (s.value.installed_count or 0) > 0
    end
    local gid = M.safe_id("bionic", bid)
    return gid ~= nil and ok_true(services.bionics.has(actor, gid))
end

function M.bionic_power(target, which)
    if not target then return 0 end
    if target.kind == "item" then
        local snap = M.item_snap(target, 0)
        local res = snap and snap.resources
        if not res then return 0 end
        local cur = res.ammo_remaining or 0
        local mx = cur + (res.ammo_capacity_remaining or 0)
        if which == "power" then return cur end
        if which == "power_max" then return mx end
        return mx == 0 and 0 or (cur * 100.0 / mx)
    end
    local r = services.bionics.summary(target)
    if not (r.ok and r.value) then return 0 end
    local cur = read_unit_value(r.value.power, "millijoule") or 0
    local mx = read_unit_value(r.value.maximum_power, "millijoule") or 0
    if which == "power" then return cur end
    if which == "power_max" then return mx end
    return mx == 0 and 0 or (cur * 100.0 / mx)
end

function M.has_flag(actor, flag_id)
    if not (actor and type(flag_id) == "string" and flag_id ~= "") then return false end
    if actor.kind == "item" then
        local gid = M.safe_id("json_flag", flag_id)
        if not gid then return false end
        return ok_true(services.items.has_flag(actor, gid))
    end
    return ok_true(services.creatures.has_flag_text(actor, flag_id))
end

function M.has_worn_flag(actor, flag_id)
    local gid = M.safe_id("json_flag", flag_id)
    return creature_or_nil(actor) ~= nil and gid ~= nil and ok_true(services.inventory.has_worn_flag(actor, gid))
end

function M.has_species(target, species_id)
    local gid = M.safe_id("species", species_id)
    return creature_or_nil(target) ~= nil and gid ~= nil and ok_true(services.creatures.has_species(target, gid))
end

function M.has_item(actor, item_id)
    local gid = M.safe_id("item", item_id)
    return actor ~= nil and gid ~= nil and ok_true(services.inventory.has_type(actor, gid))
end

function M.has_items(actor, item_id, count, charges)
    local gid = M.safe_id("item", item_id)
    return actor ~= nil and gid ~= nil and ok_true(services.inventory.has_items(actor, gid, count, charges))
end

function M.consume_item(actor, item_id, count, charges)
    local gid = M.safe_id("item", item_id)
    if actor and gid then services.inventory.consume_by_type(actor, gid, math.floor(count or 0), math.floor(charges or 0)) end
end

function M.has_effect(actor, eff_id, bp_id, intensity)
    local eg = M.safe_id("effect", eff_id)
    if not (creature_or_nil(actor) and eg) then return false end
    local bpg = (bp_id and bp_id ~= "") and M.safe_id("body_part", bp_id) or nil
    return ok_true(services.effects.has(actor, eg, bpg, intensity))
end

function M.effect_intensity(actor, eff_id, bp_id)
    local gid = M.safe_id("effect", eff_id)
    if not (creature_or_nil(actor) and gid) then return -1 end
    local bpg = (bp_id and bp_id ~= "") and M.safe_id("body_part", bp_id) or nil
    local r = services.effects.exact_intensity(actor, gid, bpg)
    return (r.ok and r.value ~= nil) and r.value or -1
end

function M.add_effect(actor, eff_id, turns, bp_id, intensity, force)
    local gid = M.safe_id("effect", eff_id)
    if not (creature_or_nil(actor) and gid) then return end
    local opts = {}
    if bp_id and bp_id ~= "" then opts.body_part = M.safe_id("body_part", bp_id) end
    if intensity ~= nil then opts.intensity = math.floor(intensity) end
    if force ~= nil then opts.force = (force == true) end
    if turns < 0 then
        opts.permanent = true
        services.effects.add(actor, gid, services.time.duration_from_turns(1), opts)
    else
        services.effects.add(actor, gid, services.time.duration_from_turns(math.floor(turns)), opts)
    end
end

function M.remove_effect(actor, eff_id, bp_id)
    local eg = M.safe_id("effect", eff_id)
    if not (creature_or_nil(actor) and eg) then return end
    services.effects.remove(actor, eg, (bp_id and bp_id ~= "") and M.safe_id("body_part", bp_id) or nil)
end

function M.add_morale(actor, morale_id, bonus, max_bonus, dur_turns, decay_turns)
    local gid = M.safe_id("morale", morale_id)
    if not (actor and gid) then return end
    local opts = {}
    if dur_turns then opts.duration = services.time.duration_from_turns(math.floor(dur_turns)) end
    if decay_turns then opts.decay_start = services.time.duration_from_turns(math.floor(decay_turns)) end
    services.morale.add(actor, gid, math.floor(bonus), math.floor(max_bonus), opts)
end

function M.vitamin(target, vit_id)
    if not target then return 0 end
    if target.kind == "item" then
        local snap = M.item_snap(target, 0)
        local vits = snap and snap.nutrition and snap.nutrition.vitamins
        return (vits and vits[vit_id]) or 0
    end
    local gid = M.safe_id("vitamin", vit_id)
    if not gid then return 0 end
    local r = services.needs.get_vitamin(target, gid)
    return (r.ok and r.value) or 0
end

local function body_part_list(char_snap)
    local bp = char_snap and char_snap.body_parts
    return bp and (bp.items or bp) or {}
end

function M.entity_hp(target, bp, is_max)
    if not target then return 0 end
    if target.kind == "item" then
        local cond = (M.item_snap(target, 0) or {}).condition
        if not cond then return 0 end
        local max_d = cond.max_damage or 0
        return is_max and max_d or math.max(0, max_d - (cond.damage or 0))
    end
    local cs = M.creature_snap(target)
    if cs and cs.kind == "monster" then return is_max and (cs.hp_max or 0) or (cs.hp or 0) end
    if bp == "ALL" or bp == "ALL_MAJOR" or bp == "ALL_MINOR" then
        if is_max then
            local sum = 0
            for _, p in ipairs(body_part_list(M.char_snap(target))) do
                local main = (p.main == true or p.is_main == true)
                if bp == "ALL" or (bp == "ALL_MAJOR" and main) or (bp == "ALL_MINOR" and not main) then
                    sum = sum + (p.hp_max or 0)
                end
            end
            return sum
        end
        local r = services.characters.hp_group(target, bp)
        return (r.ok and r.value) or 0
    end
    local gid = M.safe_id("body_part", bp)
    if not gid then return 0 end
    local r = is_max and services.characters.hp_max(target, gid) or services.characters.hp(target, gid)
    return (r.ok and r.value) or 0
end

function M.set_entity_hp(target, bp, val, op)
    if not target then return end
    if target.kind == "item" then
        local cond = (M.item_snap(target, 0) or {}).condition
        if not cond then return end
        local max_d = cond.max_damage or 0
        local nxt_hp = M.apply_op(math.max(0, max_d - (cond.damage or 0)), val, op)
        services.items.update(target, { damage = M.clamp(M.round_half_away(max_d - nxt_hp), 0, max_d) })
        return
    end
    local cs = M.creature_snap(target)
    if cs and cs.kind == "monster" then
        services.monsters.set_hp(target, M.round_half_away(M.apply_op(cs.hp or 0, val, op)))
        return
    end
    if bp == "ALL" or bp == "ALL_MAJOR" or bp == "ALL_MINOR" then
        if op == "=" then services.characters.set_hp_group(target, bp, M.round_half_away(val)); return end
        for _, p in ipairs(body_part_list(M.char_snap(target))) do
            local main = (p.main == true or p.is_main == true)
            local p_id = M.id_str(p.id)
            local gid = p_id and M.safe_id("body_part", p_id) or p.id
            if gid and (bp == "ALL" or (bp == "ALL_MAJOR" and main) or (bp == "ALL_MINOR" and not main)) then
                services.characters.set_hp(target, gid, M.round_half_away(M.apply_op(p.hp or 0, val, op)), true)
            end
        end
        return
    end
    local gid = M.safe_id("body_part", bp)
    if gid then services.characters.set_hp(target, gid, M.round_half_away(M.apply_op(M.entity_hp(target, bp, false), val, op)), true) end
end

local NEEDS_KEY_MAP = {
    rad = "radiation",
    stim = "stimulant",
    pkill = "painkiller",
    instant_thirst = "thirst",
}

function M.char_val_extra(actor, aspect)
    if not creature_or_nil(actor) then return 0 end
    local s = M.char_snap(actor)
    if s and s.needs and s.needs[aspect] ~= nil then return s.needs[aspect] end
    local nr = services.needs.get(actor)
    local nkey = NEEDS_KEY_MAP[aspect] or aspect
    return (nr.ok and nr.value and nr.value[nkey]) or 0
end

function M.set_char_val_extra(actor, aspect, val, op)
    if not creature_or_nil(actor) then return end
    if aspect == "anger" or aspect == "morale" then
        local cs = M.creature_snap(actor)
        if cs and cs.kind == "monster" then
            services.monsters.set_disposition(actor, { [aspect] = M.round_half_away(M.apply_op(cs[aspect] or 0, val, op)) })
        end
        return
    end
    local nr = services.needs.get(actor)
    local nkey = NEEDS_KEY_MAP[aspect] or aspect
    local cur = (nr.ok and nr.value and nr.value[nkey]) or 0
    services.needs.set(actor, { [nkey] = M.round_half_away(M.apply_op(cur, val, op)) })
end

function M.char_coverage(actor, bp)
    local gid = M.safe_id("body_part", bp)
    if not (creature_or_nil(actor) and gid) then return 0 end
    local r = services.characters.coverage(actor, gid)
    return (r.ok and r.value) or 0
end

function M.char_encumbrance(actor, bp)
    for _, p in ipairs(body_part_list(M.char_snap(actor))) do
        if M.id_str(p.id) == bp then return p.encumbrance or 0 end
    end
    return 0
end

function M.faction_rep(faction_id, field)
    local g = M.safe_id("faction", faction_id)
    local r = g and services.factions.get(g)
    return (r and r.ok and r.value and r.value.reputation and r.value.reputation[field]) or 0
end

function M.adjust_faction_rep(faction_id, field, val, op)
    local g = M.safe_id("faction", faction_id)
    if not g then return end
    local r = services.factions.get(g)
    local cur = (r and r.ok and r.value and r.value.reputation and r.value.reputation[field]) or 0
    services.factions.set_reputation(g, { [field] = M.round_half_away(M.apply_op(cur, val, op)) })
end

function M.adjust_faction_standing(faction_id, val, op)
    M.adjust_faction_rep(faction_id, "likes", val, op)
    M.adjust_faction_rep(faction_id, "respects", val, op)
    M.adjust_faction_rep(faction_id, "trusts", val, op)
end

function M.npc_mood_read(npc, field)
    local ns = M.npc_snap(npc)
    return (ns and ns.opinion and ns.opinion[field]) or 0
end

function M.npc_mood_write(npc, field, val, op)
    if not creature_or_nil(npc) then return end
    local cur = M.npc_mood_read(npc, field)
    local delta = M.round_half_away(M.apply_op(cur, val, op) - cur)
    services.npcs.modify_opinion(npc, { [field] = delta })
end

function M.find_unique_npc(uid)
    local snap = ok_val(services.npcs.find_unique(uid))
    return (type(snap) == "table" and snap.handle) or snap
end

function M.has_mission(actor, mission_id)
    local gid = M.safe_id("mission", mission_id)
    return actor ~= nil and gid ~= nil and ok_true(services.missions.has_active(actor, gid))
end

function M.assign_mission(actor, mission_id)
    local gid = M.safe_id("mission", mission_id)
    if not (actor and gid) then return end
    local res = services.missions.reserve(gid)
    if res and res.ok and res.value and res.value.token then services.missions.assign(actor, res.value.token) end
end

local function with_active_mission(actor, mission_id, fn)
    if not actor then return end
    local page = services.missions.active(actor, { limit = 64 })
    for _, m in ipairs((page and page.items) or {}) do
        if M.id_str(m.id) == mission_id and m.token then fn(actor, m.token); break end
    end
end

function M.abandon_mission(actor, mission_id) with_active_mission(actor, mission_id, services.missions.abandon) end
function M.finish_mission(actor, mission_id, step)
    with_active_mission(actor, mission_id, function(a, tok) services.missions.finish(a, tok, step or false) end)
end

function M.spawn_item(actor, id_str, cnt, use_group, force_eq, cont_str)
    if not actor then return end
    local opts = {}
    if force_eq then opts.force_equip = true end
    if cont_str and cont_str ~= "" then opts.container = M.safe_id("item", cont_str) end
    if use_group then
        local gid = M.safe_id("item_group", id_str)
        if gid then
            for _ = 1, math.max(1, math.floor(cnt or 1)) do services.inventory.receive_group(actor, gid, opts) end
        end
    else
        local gid = M.safe_id("item", id_str)
        if gid then services.inventory.receive_item(actor, gid, math.floor(cnt or 1), opts) end
    end
end

function M.spawn_world_item(pos, item_id, count)
    local g = M.safe_id("item", item_id)
    if pos and g then services.world.spawn_item(pos, g, count or 1) end
end

function M.transform_item(item, target_id, opts)
    local g = M.safe_id("item", target_id)
    if item and g then services.items.transform(item, g, opts) end
end

function M.spawn_npc(actor, tpl_id, opts, msg)
    local pos = M.creature_pos(actor)
    local gid = M.safe_id("npc_template", tpl_id)
    if not (pos and gid) then return end
    local r = services.spawns.npc(gid, pos, opts)
    if r.ok and msg and msg ~= "" then M.msg(msg, "neutral", actor) end
end

local function matches_item_search(snap, crit, item_handle)
    if not crit then return true end
    if crit.id and (not snap or M.id_str(snap.id) ~= crit.id) then return false end
    if crit.category then
        local cat = snap and (type(snap.category) == "table" and snap.category.id or snap.category) or nil
        if cat ~= crit.category then return false end
    end
    for _, fl in ipairs(crit.flags or {}) do
        if not item_handle or not M.has_flag(item_handle, fl) then return false end
    end
    for _, fl in ipairs(crit.excluded_flags or {}) do
        if item_handle and M.has_flag(item_handle, fl) then return false end
    end
    return true
end

function M.run_inv_items(actor, opts)
    if not creature_or_nil(actor) then return end
    local entries = {}
    if opts.slot == "wielded" or opts.slot == "worn" then
        local cont = nil
        while true do
            local pr = services.items.page({ kind = "character", character = actor, slot = opts.slot }, { recursive = false, page_size = 256 }, cont)
            if not (pr.ok and pr.value and pr.value.items) then break end
            for _, row in ipairs(pr.value.items) do
                if row.handle then entries[#entries + 1] = { handle = row.handle, snap = row.snapshot } end
            end
            if not pr.value.has_more or not pr.value.continuation then break end
            cont = pr.value.continuation
        end
    else
        local lr = services.inventory.carried_items(actor)
        for _, item_handle in ipairs((lr.ok and lr.value) or {}) do entries[#entries + 1] = { handle = item_handle } end
    end
    local matches = {}
    for _, entry in ipairs(entries) do
        local snap = entry.snap or ((opts.criteria or opts.filter) and M.item_snap(entry.handle, 0) or nil)
        local ok = (opts.criteria == nil)
        if not ok then
            for _, crit in ipairs(opts.criteria) do
                if matches_item_search(snap, crit, entry.handle) then ok = true; break end
            end
        end
        if ok and opts.filter then ok = opts.filter(entry.handle, snap) == true end
        if ok then matches[#matches + 1] = entry.handle end
    end
    if #matches == 0 then
        if opts.on_empty then opts.on_empty(actor) end
        return
    end
    local picked, mode = {}, opts.mode or "all"
    if mode == "all" then picked = matches
    elseif mode == "random" then picked = { matches[M.rand_int(1, #matches)] }
    elseif mode == "manual" then
        local r = services.inventory.choose(actor, matches, opts.title and M.expand_text(opts.title, actor) or nil)
        if r.ok and r.value and r.value.item then picked = { r.value.item } end
    elseif mode == "manual_mult" then
        local r = services.inventory.choose_many(actor, matches, opts.title and M.expand_text(opts.title, actor) or nil)
        if r.ok and r.value and r.value.items then picked = r.value.items end
    end
    if #picked == 0 then
        if opts.on_empty then opts.on_empty(actor) end
        return
    end
    for i = 1, #picked do if opts.on_item then opts.on_item(picked[i]) end end
end

function M.run_map_items(actor, opts)
    local origin = opts.pos or M.creature_pos(actor)
    if not origin then return end
    local min_r, max_r = math.floor(opts.min_r or 0), math.floor(opts.max_r or 0)
    local r = services.items.on_map(origin, min_r, max_r)
    if not (r.ok and r.value) then return end
    local matches = {}
    for _, item in ipairs(r.value) do
        local ok = (opts.criteria == nil)
        if not ok then
            local snap = M.item_snap(item, 0)
            for _, crit in ipairs(opts.criteria) do
                if matches_item_search(snap, crit, item) then ok = true; break end
            end
        end
        if ok then matches[#matches + 1] = item end
    end
    if #matches == 0 then return end
    local picked, mode = matches, opts.mode or "all"
    local title = opts.title and { title = M.expand_text(opts.title, actor) } or nil
    if mode == "manual" then
        local cr = services.inventory.choose_map(actor, matches, title)
        picked = (cr.ok and cr.value and cr.value.item) and { cr.value.item } or {}
    elseif mode == "manual_mult" then
        local cr = services.inventory.choose_many_map(actor, matches, title)
        picked = (cr.ok and cr.value and cr.value.items) or {}
    elseif mode == "random" then
        picked = { matches[M.rand_int(1, #matches)] }
    end
    local pos_by_uid = nil
    if opts.need_positions and #picked > 0 then
        pos_by_uid = {}
        local ox, oy, oz = origin.x or 0, origin.y or 0, origin.z or 0
        for dx = -max_r, max_r do
            for dy = -max_r, max_r do
                local dist = math.max(math.abs(dx), math.abs(dy))
                if dist >= min_r and dist <= max_r then
                    local tile_pos = services.coords.tripoint_abs_ms(ox + dx, oy + dy, oz)
                    local tr = services.items.on_map(tile_pos, 0, 0)
                    for _, tile_item in ipairs((tr.ok and tr.value) or {}) do
                        local ts = M.item_snap(tile_item, 0)
                        if ts and ts.uid then pos_by_uid[ts.uid] = tile_pos end
                    end
                end
            end
        end
    end
    for _, it in ipairs(picked) do
        local item_pos = pos_by_uid and ((M.item_snap(it, 0) or {}).uid and pos_by_uid[M.item_snap(it, 0).uid]) or nil
        if opts.on_item then opts.on_item(it, item_pos) end
    end
end

function M.mons_nearby(actor, ids, rad, loc)
    local pos = loc or M.creature_pos(actor)
    if not pos then return 0 end
    local gids = nil
    if ids and #ids > 0 then
        gids = {}
        for _, id in ipairs(ids) do local g = M.safe_id("monster", id); if g then gids[#gids + 1] = g end end
    end
    local r = services.monsters.count_nearby(pos, gids, { radius = math.floor(rad or 1000), attitude = "both" })
    return (r.ok and r.value) or 0
end

function M.near_om_loc(actor, loc_id, radius, fallback_actor)
    if type(loc_id) ~= "string" or loc_id == "" then return false end
    local pos = M.creature_pos(actor) or M.creature_pos(fallback_actor)
    return pos ~= nil and services.overmap.matches_location_near(pos:project_to("omt"), loc_id, radius)
end

function M.at_om_location(actor, loc_id)
    if type(loc_id) ~= "string" or loc_id == "" then return false end
    local pos = M.creature_pos(actor)
    return pos ~= nil and services.overmap.matches_location(pos:project_to("omt"), loc_id)
end

function M.om_closest(actor, opts)
    local pos = M.creature_pos(actor)
    return pos ~= nil and services.overmap.closest(pos:project_to("omt"), opts).ok == true
end

function M.find_location(actor, opts)
    opts = opts or {}
    local base_pos = opts.base_pos or M.creature_pos(actor)
    if not base_pos then return nil end
    if opts.om_sel ~= nil then
        local resolved_opts = nil
        if opts.om_opts then
            resolved_opts = {}
            for k, v in pairs(opts.om_opts) do resolved_opts[k] = v end
            if opts.om_opts.special_id then
                resolved_opts.special = M.safe_id("overmap_special", opts.om_opts.special_id)
                resolved_opts.special_id = nil
            end
        end
        local tgt = services.overmap.find_target(base_pos:project_to("omt"), opts.om_sel, resolved_opts)
        if not tgt then return nil end
        base_pos = tgt:project_to("ms")
    end
    local need_world = opts.wsel ~= nil or (opts.wopts and ((opts.wopts.min_radius or 0) > 0
        or (opts.wopts.max_radius or 0) > 0 or opts.wopts.outdoor_only or opts.wopts.passable_only))
    if need_world then
        local wr = services.world.find_location(base_pos, opts.wsel, opts.wopts or {})
        if not (wr and wr.found and wr.position) then return nil end
        base_pos = wr.position
    end
    if opts.adj then
        local x = (base_pos.x or 0) + (opts.adj.dx or 0)
        local y = (base_pos.y or 0) + (opts.adj.dy or 0)
        local z = opts.z_ovr and (opts.adj.dz or 0) or ((base_pos.z or 0) + (opts.adj.dz or 0))
        base_pos = services.coords.tripoint_abs_ms(x, y, z)
    end
    return base_pos
end

function M.run_mapgen_update(pos, update_ids, om_target, om_special, delay, om_search_opts)
    if not pos then return end
    local omt = pos:project_to("omt")
    if om_target and om_target ~= "" then
        local opts = (om_special or om_search_opts) and {} or nil
        if opts then
            for k, v in pairs(om_search_opts or {}) do opts[k] = v end
            if om_special then opts.special = M.safe_id("overmap_special", om_special) end
        end
        omt = services.overmap.find_target(omt, om_target, opts)
    end
    local tile = omt and services.overmap.tile_token(omt) or nil
    if not (tile and tile.ok and tile.value) then return end
    for _, uid in ipairs(update_ids) do
        local ug = M.safe_id("update_mapgen", uid)
        local ur = ug and services.mapgen.update_token(ug) or nil
        if ur and ur.ok and ur.value then
            if delay then services.mapgen.schedule_update(tile.value, ur.value, services.time.duration_from_turns(math.max(1, math.floor(delay))))
            else services.mapgen.run_update(tile.value, ur.value) end
        end
    end
end

function M.teleport(target, pos, opts)
    if not (target and pos) then return end
    if target.kind == "item" then services.relocation.teleport_item(target, pos); return end
    local cs = M.creature_snap(target)
    if cs and cs.kind == "monster" then services.relocation.teleport_creature(target, pos, opts)
    else services.relocation.teleport_character(target, pos, opts) end
end

return M
