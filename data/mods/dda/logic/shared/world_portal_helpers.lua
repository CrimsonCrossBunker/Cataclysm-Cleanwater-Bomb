--- Shared native helpers for dda portal storm, random encounters, labs/dungeons, mapgen, tiles, and monsters.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services

local M = {}

local function read_unit_value(val, unit)
    if type(val) == "number" then
        return val
    end
    if val ~= nil then
        if type(val.value) == "function" then
            return val:value(unit)
        elseif type(val.value) == "number" then
            return val.value
        end
    end
    return nil
end

local function apply_op(cur, val, op)
    if op == "+=" then return cur + val end
    if op == "-=" then return cur - val end
    if op == "*=" then return cur * val end
    if op == "/=" then return (val ~= 0) and (cur / val) or cur end
    return val
end

function M.safe_id(kind, name)
    if type(name) ~= "string" or name == "" then
        return nil
    end
    local ok, gid = pcall(services.types.id, kind, name)
    return ok and gid or nil
end

local function check_actor_id(fn, actor, kind, name)
    local gid = M.safe_id(kind, name)
    if not (actor and gid) then
        return false
    end
    local r = fn(actor, gid)
    return r.ok and r.value == true
end

local function apply_actor_id(fn, actor, kind, name)
    local gid = M.safe_id(kind, name)
    if actor and gid then
        fn(actor, gid)
    end
end

function M.rand_int(lo, hi)
    local a, b = math.floor(lo), math.floor(hi)
    if b < a then a, b = b, a end
    return services.random.native_int(a, b)
end

function M.rand_float(lo, hi)
    if hi < lo then lo, hi = hi, lo end
    return services.random.native_float(lo, hi)
end

function M.prob(num, den)
    return services.random.native_probability(math.floor(num), math.floor(den or 100))
end

function M.weighted_pick(entries)
    local weights, active, total = {}, {}, 0
    for i = 1, #entries do
        local e = entries[i]
        local w = math.max(0, e.weight or 0)
        if w > 0 then
            total = total + w
            weights[#weights + 1] = w
            active[#active + 1] = e
        end
    end
    if total <= 0 then
        return nil
    end
    return active[services.random.weighted_index(weights)]
end

function M.opt_actor(p) return type(p) == "table" and p.actor or nil end
function M.resolve_actor(p) return (type(p) == "table" and p.actor) or services.characters.avatar() end
function M.resolve_target(p) return type(p) == "table" and p.target or nil end
function M.resolve_item(p) return type(p) == "table" and (p.target_item or p.item) or nil end

function M.to_tripoint(pos)
    if type(pos) == "userdata" then
        return pos
    end
    if type(pos) == "table" and pos.x ~= nil and pos.y ~= nil and pos.z ~= nil then
        return services.coords.tripoint_abs_ms(math.floor(pos.x), math.floor(pos.y), math.floor(pos.z))
    end
    return nil
end

function M.char_snap(actor)
    local r = actor and services.characters.snapshot(actor)
    return (r and r.ok and r.value) or nil
end

function M.creature_snap(actor)
    local r = actor and services.creatures.snapshot(actor)
    return (r and r.ok and r.value) or nil
end

function M.item_snap(item)
    local r = item and services.items.snapshot(item)
    return (r and r.ok and r.value) or nil
end

function M.is_avatar(actor)
    local s = M.char_snap(actor)
    return s ~= nil and s.avatar == true
end

function M.creature_pos(actor)
    local cs = M.creature_snap(actor)
    return cs and cs.position or nil
end

function M.creature_z(actor)
    local pos = M.creature_pos(actor)
    return pos and pos.z or 0
end

function M.creature_volume(target)
    if not target then return 0 end
    local r = services.creatures.volume_ml(target)
    if r.ok and r.value then return r.value end
    local ir = M.item_snap(target)
    return (ir and (read_unit_value(ir.volume, "milliliter") or ir.volume_ml)) or 0
end

function M.creature_weight(target)
    if not target then return 0 end
    if target.kind == "item" then
        local snap = M.item_snap(target)
        return (snap and (read_unit_value(snap.weight, "milligram") or (snap.weight_grams and snap.weight_grams * 1000))) or 0
    end
    local s = M.char_snap(target)
    return (s and s.carrying and s.carrying.weight_grams and (s.carrying.weight_grams * 1000)) or 0
end

function M.expand_text(text, actor, target, vars)
    if type(text) ~= "string" then return "" end
    local resolved = actor or services.characters.avatar()
    if services.text and services.text.expand_for and resolved then
        local ok, res = pcall(services.text.expand_for, text, resolved, target, nil, vars or {}, true)
        if ok and res and res.ok and res.value ~= nil then
            return res.value
        end
    end
    return string.gsub(text, "<context_val:([^>]+)>", function(k)
        local v = vars and vars[k]
        return v == nil and "" or tostring(v)
    end)
end

function M.msg(text, kind, actor, target, vars)
    services.messages.add(M.expand_text(services.translate(text), actor, target, vars), kind or "neutral")
end

function M.notice(text, actor, target, vars)
    services.messages.add(M.expand_text(services.translate(text), actor, target, vars), "neutral")
end

function M.sound_at(pos, volume, kind, message, ambient)
    if pos then
        services.sound.emit(pos, volume, kind, services.translate(message), ambient)
    end
end

local function read_var(fn, target, key, fallback)
    local r = (target == nil) and fn(key) or fn(target, key)
    if r and r.ok and r.value and r.value.exists and r.value.value ~= nil then
        return r.value.value
    end
    return fallback
end

function M.var_num(actor, key, fallback)
    return actor and read_var(services.variables.get_number, actor, key, fallback or 0) or (fallback or 0)
end

function M.var_str(actor, key, fallback)
    return actor and read_var(services.variables.get_string, actor, key, fallback or "") or (fallback or "")
end

function M.var_exists(actor, key)
    local r = actor and services.variables.get(actor, key)
    return r ~= nil and r.ok and r.value and r.value.exists == true
end

function M.get_tripoint(actor, key)
    return actor and read_var(services.variables.get_tripoint, actor, key, nil) or nil
end

function M.set_var(actor, key, val)
    if actor then services.variables.set(actor, key, val) end
end

function M.global_num(key, fallback) return read_var(services.variables.get_global_number, nil, key, fallback or 0) end
function M.global_str(key, fallback) return read_var(services.variables.get_global_string, nil, key, fallback or "") end
function M.get_global_tripoint(key) return read_var(services.variables.get_global_tripoint, nil, key, nil) end
function M.set_global(key, val) services.variables.set_global(key, val) end

function M.global_exists(key)
    local r = services.variables.get_global(key)
    return r.ok and r.value and r.value.exists == true
end

function M.coord_get_global(key, axis)
    local tp = M.get_global_tripoint(key)
    return tp and tp[axis] or 0
end

function M.coord_set_global(key, axis, val, op)
    local tp = M.get_global_tripoint(key)
    local c = { x = tp and tp.x or 0, y = tp and tp.y or 0, z = tp and tp.z or 0 }
    if c[axis] ~= nil then
        c[axis] = math.floor(apply_op(c[axis], val, op))
    end
    services.variables.set_global(key, services.coords.tripoint_abs_ms(c.x, c.y, c.z))
end

function M.has_trait(actor, trait_id) return check_actor_id(services.mutations.has, actor, "mutation", trait_id) end
function M.grant_trait(actor, trait_id) apply_actor_id(services.mutations.replace, actor, "mutation", trait_id) end
function M.lose_trait(actor, trait_id) apply_actor_id(services.mutations.erase, actor, "mutation", trait_id) end
function M.add_bionic(actor, bid) apply_actor_id(services.bionics.grant, actor, "bionic", bid) end
function M.lose_bionic(actor, bid) apply_actor_id(services.bionics.remove_type, actor, "bionic", bid) end
function M.has_flag(actor, flag_id)
    if not (actor and type(flag_id) == "string" and flag_id ~= "") then return false end
    local r = services.creatures.has_flag_text(actor, flag_id)
    return r.ok and r.value == true
end
function M.has_worn_flag(actor, flag_id) return check_actor_id(services.inventory.has_worn_flag, actor, "json_flag", flag_id) end
function M.has_item(actor, item_id) return check_actor_id(services.inventory.has_type, actor, "item", item_id) end
function M.remove_item(actor, item_id) apply_actor_id(services.inventory.remove_type, actor, "item", item_id) end

function M.has_bionic(actor, bid)
    if not actor then return false end
    if bid == "ANY" then
        local r = services.bionics.summary(actor)
        return r.ok and r.value and (r.value.count or 0) > 0
    end
    return check_actor_id(services.bionics.has, actor, "bionic", bid)
end

function M.has_effect(actor, eff_id, bp_id, intensity)
    local eg = M.safe_id("effect", eff_id)
    if not (actor and eg) then return false end
    local bpg = (bp_id and bp_id ~= "") and M.safe_id("body_part", bp_id) or nil
    local r = services.effects.has(actor, eg, bpg, intensity)
    return r.ok and r.value == true
end

function M.effect_dur(actor, eff_id, bp_id)
    local eg = M.safe_id("effect", eff_id)
    if not (actor and eg) then return 0 end
    local bpg = (bp_id and bp_id ~= "") and M.safe_id("body_part", bp_id) or nil
    local r = services.effects.get(actor, eg, bpg)
    return (r.ok and r.value and r.value.duration and r.value.duration.turns) or 0
end

function M.effect_intensity(actor, eff_id, bp_id)
    local eg = M.safe_id("effect", eff_id)
    if not (actor and eg) then return -1 end
    local bpg = (bp_id and bp_id ~= "") and M.safe_id("body_part", bp_id) or nil
    local r = bpg and services.effects.exact_intensity(actor, eg, bpg) or services.effects.exact_intensity(actor, eg)
    return (r.ok and r.value ~= nil) and r.value or -1
end

function M.add_effect(actor, eff_id, turns, bp_id, intensity, force)
    local eg = M.safe_id("effect", eff_id)
    if not (actor and eg) then return end
    local opts = {}
    if bp_id and bp_id ~= "" then opts.body_part = M.safe_id("body_part", bp_id) end
    if intensity ~= nil then opts.intensity = math.floor(intensity) end
    if force ~= nil then opts.force = (force == true) end
    if turns < 0 then
        opts.permanent = true
        services.effects.add(actor, eg, services.time.duration_from_turns(1), opts)
    else
        services.effects.add(actor, eg, services.time.duration_from_turns(math.floor(turns)), opts)
    end
end

function M.remove_effect(actor, eff_id, bp_id)
    local eg = M.safe_id("effect", eff_id)
    if not (actor and eg) then return end
    local bpg = (bp_id and bp_id ~= "") and M.safe_id("body_part", bp_id) or nil
    services.effects.remove(actor, eg, bpg)
end

function M.char_hp(actor, bp, is_max)
    if not actor then return 0 end
    local snap = M.char_snap(actor)
    local bps = snap and snap.creature and snap.creature.body_parts
    if bps then
        if bp == "ALL" then
            local total = 0
            for _, entry in pairs(bps) do
                total = total + (is_max and (entry.hp_max or 0) or (entry.hp or 0))
            end
            return total
        end
        local entry = bps[bp]
        return entry and (is_max and (entry.hp_max or 0) or (entry.hp or 0)) or 0
    end
    local mon = M.creature_snap(actor)
    return mon and (is_max and (mon.hp_max or 0) or (mon.hp or 0)) or 0
end

function M.char_val_extra(actor, aspect)
    if not actor then return 0 end
    local s = M.char_snap(actor)
    if s then
        if aspect == "fine_detail_vision_mod" then return s.senses and s.senses.fine_detail_vision_modifier or 0 end
        if aspect == "activity_level" then return s.activity and s.activity.level_index or 0 end
        if aspect == "morale" then return s.needs and s.needs.morale or 0 end
        if aspect == "focus" then return s.needs and s.needs.focus or 0 end
        if aspect == "instant_thirst" then return s.needs and (s.needs.instant_thirst or s.needs.thirst) or 0 end
        if aspect == "exp" then return s.progression and s.progression.kill_xp or 0 end
        if aspect == "sleep_deprivation" or aspect == "stim" or aspect == "pkill" then
            local nr = services.needs.get(actor)
            local key = (aspect == "stim") and "stimulant" or ((aspect == "pkill") and "painkiller" or "sleep_deprivation")
            return (nr.ok and nr.value and nr.value[key]) or 0
        end
    end
    local cs = M.creature_snap(actor)
    if cs then
        if aspect == "size" then return ({ tiny = 1, small = 2, medium = 3, large = 4, huge = 5 })[cs.size] or 3 end
        if aspect == "difficulty" or aspect == "anger" or aspect == "morale" then return cs[aspect] or 0 end
    end
    return 0
end

local NEED_MAP = {
    rad = "radiation", stim = "stimulant", pkill = "painkiller", instant_thirst = "thirst",
    sleep_deprivation = "sleep_deprivation", sleepiness = "sleepiness", thirst = "thirst", focus = "focus", stamina = "stamina",
}

function M.set_char_val_extra(actor, aspect, val, op)
    if not actor then return end
    local nkey = NEED_MAP[aspect]
    if nkey then
        local nr = services.needs.get(actor)
        local cur = (nr.ok and nr.value and nr.value[nkey]) or 0
        services.needs.set(actor, { [nkey] = math.floor(apply_op(cur, val, op) + 0.5) })
    elseif aspect == "anger" or aspect == "morale" then
        local cs = M.creature_snap(actor)
        if cs and cs.kind == "monster" then
            services.monsters.set_disposition(actor, { [aspect] = math.floor(apply_op(cs[aspect] or 0, val, op) + 0.5) })
        end
    end
end

function M.char_skill(actor, skill_id)
    local r = actor and services.skills.level(actor, skill_id)
    return (r and r.ok and r.value) or 0
end

function M.char_skill_exp(actor, skill_id, raw)
    local gid = M.safe_id("skill", skill_id)
    local r = (actor and gid) and services.skills.get(actor, gid)
    if not (r and r.ok and r.value) then return 0 end
    return raw and (r.value.practical_exercise_raw or 0) or (r.value.practical_exercise_percent or 0)
end

function M.add_morale(actor, morale_id, bonus, max_bonus, dur_turns, decay_turns)
    local gid = M.safe_id("morale", morale_id)
    if not (actor and gid) then return end
    local opts = {}
    if dur_turns then opts.duration = services.time.duration_from_turns(math.floor(dur_turns)) end
    if decay_turns then opts.decay_start = services.time.duration_from_turns(math.floor(decay_turns)) end
    services.morale.add(actor, gid, math.floor(bonus), math.floor(max_bonus), opts)
end

function M.has_items(actor, item_id, count, charges)
    local gid = M.safe_id("item", item_id)
    local r = (actor and gid) and services.inventory.has_items(actor, gid, count, charges)
    return r ~= nil and r.ok and r.value == true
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

function M.activate_item_action(item_handle, user, action)
    local pos = item_handle and user and M.creature_pos(user)
    if pos then services.items.activate(item_handle, user, action, { target = pos }) end
end

local function matches_item_criteria(snap, crit, item_handle)
    if not crit then return true end
    if crit.id and (not snap or not snap.id or snap.id.value ~= crit.id) then return false end
    if crit.category then
        local cat = snap and (type(snap.category) == "table" and snap.category.id or snap.category) or nil
        if cat ~= crit.category then return false end
    end
    if crit.flags and item_handle then
        for i = 1, #crit.flags do
            local fg = M.safe_id("json_flag", crit.flags[i])
            local fr = fg and services.items.has_flag(item_handle, fg)
            if not (fr and fr.ok and fr.value == true) then return false end
        end
    end
    return true
end

local function filter_item_entries(entries, opts)
    local matches = {}
    for i = 1, #entries do
        local entry = entries[i]
        local snap = entry.snap or (opts.criteria ~= nil and M.item_snap(entry.handle) or nil)
        local ok = (opts.criteria == nil)
        if not ok then
            for j = 1, #opts.criteria do
                if matches_item_criteria(snap, opts.criteria[j], entry.handle) then ok = true; break end
            end
        end
        if ok and opts.filter then ok = opts.filter(entry.handle, snap) == true end
        if ok then matches[#matches + 1] = entry.handle end
    end
    return matches
end

local function select_and_dispatch_items(actor, matches, opts, manual_one, manual_many)
    if #matches == 0 then
        if opts.on_empty then opts.on_empty(actor) end
        return
    end
    local picked, mode = matches, opts.mode or "all"
    if mode == "random" then
        picked = { matches[services.random.native_int(1, #matches)] }
    elseif mode == "manual" then
        picked = manual_one(actor, matches)
    elseif mode == "manual_mult" then
        picked = manual_many(actor, matches)
    end
    if #picked == 0 then
        if opts.on_empty then opts.on_empty(actor) end
        return
    end
    for i = 1, #picked do
        if opts.on_item then opts.on_item(picked[i]) end
    end
end

function M.run_inv_items(actor, opts)
    if not actor then return end
    local entries = {}
    if opts.slot == "wielded" or opts.slot == "worn" then
        local pr = services.items.page({ kind = "character", character = actor, slot = opts.slot }, { recursive = false, page_size = 512 })
        for _, row in ipairs((pr.ok and pr.value and pr.value.items) or {}) do
            if row.handle then entries[#entries + 1] = { handle = row.handle, snap = row.snapshot } end
        end
    else
        local lr = services.inventory.carried_items(actor)
        for _, ih in ipairs((lr.ok and lr.value) or {}) do
            entries[#entries + 1] = { handle = ih }
        end
    end
    local title = opts.title and M.expand_text(services.translate(opts.title), actor) or nil
    select_and_dispatch_items(actor, filter_item_entries(entries, opts), opts,
        function(a, m)
            local r = services.inventory.choose(a, m, title)
            return (r.ok and r.value and r.value.item) and { r.value.item } or {}
        end,
        function(a, m)
            local r = services.inventory.choose_many(a, m, title)
            return (r.ok and r.value and r.value.items) or {}
        end)
end

function M.run_map_items(actor, opts)
    local origin = opts.pos or M.creature_pos(actor)
    if not origin then return end
    local r = services.items.on_map(origin, math.floor(opts.min_r or 0), math.floor(opts.max_r or 0))
    if not (r.ok and r.value) then return end
    local entries = {}
    for _, ih in ipairs(r.value) do entries[#entries + 1] = { handle = ih } end
    local title_opts = opts.title and { title = M.expand_text(services.translate(opts.title), actor) } or nil
    select_and_dispatch_items(actor, filter_item_entries(entries, opts), opts,
        function(a, m)
            local cr = services.inventory.choose_map(a, m, title_opts)
            return (cr.ok and cr.value and cr.value.item) and { cr.value.item } or {}
        end,
        function(a, m)
            local cr = services.inventory.choose_many_map(a, m, title_opts)
            return (cr.ok and cr.value and cr.value.items) or {}
        end)
end

function M.at_om_location(actor, loc_id)
    if type(loc_id) ~= "string" or loc_id == "" then return false end
    local pos = M.creature_pos(actor)
    return pos ~= nil and services.overmap.matches_location(pos:project_to("omt"), loc_id)
end

function M.near_om_loc(actor, loc_id, radius)
    if type(loc_id) ~= "string" or loc_id == "" then return false end
    local pos = M.creature_pos(actor)
    return pos ~= nil and services.overmap.matches_location_near(pos:project_to("omt"), loc_id, radius)
end

function M.find_location(actor, opts)
    local base_pos = opts.origin or M.creature_pos(actor)
    if not base_pos then return nil end
    if opts.om_sel ~= nil then
        local tgt = services.overmap.find_target(base_pos:project_to("omt"), opts.om_sel, opts.om_opts)
        if not tgt then return nil end
        base_pos = tgt:project_to("ms")
    end
    local resolved = base_pos
    if opts.wsel ~= nil then
        local wr = services.world.find_location(base_pos, opts.wsel, opts.wopts or {})
        resolved = (wr and wr.found and wr.position) or nil
    elseif opts.wopts and ((opts.wopts.min_radius and opts.wopts.min_radius > 0)
        or (opts.wopts.max_radius and opts.wopts.max_radius > 0)
        or opts.wopts.outdoor_only or opts.wopts.passable_only) then
        local wr = services.world.find_location(base_pos, nil, opts.wopts)
        resolved = (wr and wr.found and wr.position) or nil
    end
    if not resolved then return nil end
    if opts.adj then
        local az = opts.z_ovr and (opts.adj.dz or 0) or ((resolved.z or 0) + (opts.adj.dz or 0))
        return services.coords.tripoint_abs_ms((resolved.x or 0) + (opts.adj.dx or 0), (resolved.y or 0) + (opts.adj.dy or 0), az)
    end
    return resolved
end

function M.teleport(target, pos, opts)
    if not (target and pos) then return end
    if target.kind == "item" then services.relocation.teleport_item(target, pos); return end
    local cs = M.creature_snap(target)
    if cs and cs.kind == "monster" then
        services.relocation.teleport_creature(target, pos, opts)
    else
        services.relocation.teleport_character(target, pos, opts)
    end
end

function M.transform_pos_radius(pos, radius, tr_id, opts)
    local gid = M.safe_id("terrain_furniture_transform", tr_id)
    if pos and gid then services.world.transform_radius(pos, math.floor(radius or 0), gid, opts) end
end

function M.run_mapgen_update(pos, update_ids, om_target, om_special, delay)
    if not pos then return end
    local omt = pos:project_to("omt")
    if om_target and om_target ~= "" then
        omt = services.overmap.find_target(omt, om_target, om_special and { special = M.safe_id("overmap_special", om_special) } or nil)
    end
    local tile = omt and services.overmap.tile_token(omt)
    if not (tile and tile.ok and tile.value) then return end
    for i = 1, #update_ids do
        local ug = M.safe_id("update_mapgen", update_ids[i])
        local ur = ug and services.mapgen.update_token(ug)
        if ur and ur.ok and ur.value then
            if delay then
                services.mapgen.schedule_update(tile.value, ur.value, services.time.duration_from_turns(math.max(1, math.floor(delay))))
            else
                services.mapgen.run_update(tile.value, ur.value)
            end
        end
    end
end

function M.spawn_world_item(pos, item_id, count)
    local gid = M.safe_id("item", item_id)
    if pos and gid then services.world.spawn_item(pos, gid, math.floor(count or 1)) end
end

function M.pos_terrain_has_flag(pos, flag)
    return pos ~= nil and M.safe_id("json_flag", flag) ~= nil and services.gameplay.environment.terrain_has_flag(pos, flag)
end

function M.pos_furniture_has_flag(pos, flag)
    return pos ~= nil and M.safe_id("json_flag", flag) ~= nil and services.gameplay.environment.furniture_has_flag(pos, flag)
end

function M.mons_nearby(actor, ids, rad, loc)
    local pos = loc or M.creature_pos(actor)
    if not pos then return 0 end
    local gids
    if ids and #ids > 0 then
        gids = {}
        for i = 1, #ids do local g = M.safe_id("monster", ids[i]); if g then gids[#gids + 1] = g end end
    end
    local r = services.monsters.count_nearby(pos, gids, { radius = math.floor(rad or 1000), attitude = "both" })
    return (r.ok and r.value) or 0
end

function M.weather_id()
    local w = services.weather.current()
    return w and w.weather and w.weather.value or nil
end

function M.time_since(point_turns, unit_div)
    local d = services.turn() - (point_turns or 0)
    return (unit_div and unit_div > 1) and (d / unit_div) or d
end

local TIME_NAMED_FIELDS = { sunrise = "sunrise", sunset = "sunset", daylight_time = "daylight", night_time = "nightfall" }

function M.time_until_named(kind, is_since)
    local snap = services.time.snapshot()
    if not snap then return 0 end
    local now = snap.turn or 0
    if kind == "midnight" then
        return is_since and (now % 86400) or (86400 - (now % 86400))
    elseif kind == "noon" then
        local ret = now - ((snap.noon and snap.noon.turn) or 0)
        return (not is_since and ret < 0) and (ret + 86400) or ret
    end
    local field = TIME_NAMED_FIELDS[kind]
    if field then
        local target_t = (snap[field] and snap[field].turn) or 0
        return is_since and (now - target_t) or (target_t - now)
    end
    return 0
end

function M.creature_cast_spell(caster, spell_id, opts)
    local gid = caster and M.safe_id("spell", spell_id)
    if not gid then return end
    local cs = M.creature_snap(caster)
    if cs and cs.kind == "monster" then services.monsters.cast_spell(caster, gid, opts)
    else services.characters.cast_spell(caster, gid, opts) end
end

function M.damage_creature(actor, damage_type, amount, body_part)
    local gid = actor and M.safe_id("damage_type", damage_type)
    if gid then services.creatures.damage(actor, gid, amount, { body_part = M.safe_id("body_part", body_part) }) end
end

function M.run_choice_menu(title, specs, actor, target, extra_params, opts)
    local choices, targets = {}, {}
    local base_params = { actor = actor, target = target }
    if extra_params then for k, v in pairs(extra_params) do base_params[k] = v end end
    for i = 1, #specs do
        local spec = specs[i]
        local enabled = true
        if spec.cond_fn then enabled = spec.cond_fn(base_params) == true
        elseif spec.query_hook then enabled = hooks.query(spec.query_hook, base_params) == true end
        if enabled or spec.show_disabled then
            local key = tostring(spec.index or i)
            choices[#choices + 1] = {
                id = key,
                label = M.expand_text(services.translate(spec.label), actor, target, extra_params),
                description = M.expand_text(services.translate(spec.description or spec.label), actor, target, extra_params),
                hotkey = spec.hotkey,
                enabled = enabled,
            }
            targets[key] = spec.hook
        end
    end
    if #choices == 0 then return false end
    local menu_opts = { title = M.expand_text(services.translate(title), actor, target, extra_params) }
    if opts then for k, v in pairs(opts) do menu_opts[k] = v end end
    local res = services.interaction.choose(choices, menu_opts)
    return (res and res.accepted and res.id and targets[res.id]) and hooks.call(targets[res.id], base_params) or false
end

local function resolve_interval(interval)
    if type(interval) == "table" then
        local lo = math.floor(interval[1] or interval.min or 1)
        local hi = math.floor(interval[2] or interval.max or lo)
        if lo > hi then lo, hi = hi, lo end
        return function() return services.random.native_int(lo, hi) end
    end
    return interval
end

function M.register_char_recurring(specs)
    for i = 1, #specs do
        local s = specs[i]
        hooks.every({
            id = s.hook,
            scope = "character",
            avatar_only = true,
            interval = resolve_interval(s.interval),
            deact_key = s.deact_key,
            legacy_due_key = s.legacy_due_key,
        })
    end
end

function M.register_world_recurring(specs)
    for i = 1, #specs do
        local s = specs[i]
        hooks.every({
            id = s.hook,
            scope = "world",
            interval = resolve_interval(s.interval),
            start_key = s.start_key,
            deact_key = s.deact_key,
            stop_when = s.stop_when,
        })
    end
end

return M
