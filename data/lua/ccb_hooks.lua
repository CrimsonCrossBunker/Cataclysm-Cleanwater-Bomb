local ccb = require("ccb")

local native = ccb._hooks_native
if type(native) ~= "table" then
    error("ccb_hooks requires native C++ HookRegistry bindings on ccb._hooks_native")
end

local services = ccb.services
local state = ccb.state

local MAX_DEPTH = (native.max_depth and native.max_depth()) or 64

local hooks = {}

local defs = {}
local slots = {}
local fast_call = {}
local fast_when = {}
local fast_query = {}
local fast_emit = {}
local fast_validators = {}

local frozen = false
local dev_mode = false
local has_validators = false

local entry_depth = 0
local entry_chain = nil
local local_depth = 0
local local_stack = {}
local pure_query_depth = 0

local world_every_list = {}
local world_every_seen = {}
local world_ready_listener_attached = false

if native.set_entry_depth_sink then
    native.set_entry_depth_sink(function(depth, chain)
        entry_depth = depth or 0
        entry_chain = chain
    end)
end

local function is_game_handle(v)
    local vt = type(v)
    return (vt == "userdata" or vt == "table")
        and v.kind ~= nil
        and v.locator ~= nil
        and v.identity_generation ~= nil
end

local function is_coord(v)
    return type(v) == "userdata"
        and type(v.type) == "string"
        and v.x ~= nil
        and v.y ~= nil
end

local TYPE_CHECKS = {
    any = function(v) return v ~= nil end,
    ["nil"] = function(v) return v == nil end,
    boolean = function(v) return type(v) == "boolean" end,
    bool = function(v) return type(v) == "boolean" end,
    number = function(v) return type(v) == "number" end,
    integer = function(v) return type(v) == "number" and math.tointeger(v) ~= nil end,
    int = function(v) return type(v) == "number" and math.tointeger(v) ~= nil end,
    string = function(v) return type(v) == "string" end,
    table = function(v) return type(v) == "table" end,
    ["function"] = function(v) return type(v) == "function" end,
    userdata = function(v) return type(v) == "userdata" end,
    handle = is_game_handle,
    game_handle = is_game_handle,
    creature = function(v) return is_game_handle(v) and v.kind == "creature" end,
    character = function(v)
        return is_game_handle(v) and v.kind == "creature"
            and (v.subtype == "character" or v.subtype == "avatar" or v.subtype == "npc")
    end,
    avatar = function(v)
        return is_game_handle(v) and v.kind == "creature" and v.subtype == "avatar"
    end,
    npc = function(v)
        return is_game_handle(v) and v.kind == "creature" and v.subtype == "npc"
    end,
    monster = function(v)
        return is_game_handle(v) and v.kind == "creature" and v.subtype == "monster"
    end,
    item = function(v) return is_game_handle(v) and v.kind == "item" end,
    vehicle = function(v) return is_game_handle(v) and v.kind == "vehicle" end,
    vehicle_part = function(v) return is_game_handle(v) and v.kind == "vehicle_part" end,
    camp = function(v) return is_game_handle(v) and v.kind == "camp" end,
    point = function(v) return is_coord(v) and v.z == nil end,
    tripoint = function(v) return is_coord(v) and v.z ~= nil end,
    coord = is_coord,
    duration = function(v)
        return type(v) == "userdata" and v.turns ~= nil and type(v.scale) == "function"
    end,
    time_duration = function(v)
        return type(v) == "userdata" and v.turns ~= nil and type(v.scale) == "function"
    end,
    time_point = function(v)
        return type(v) == "userdata" and v.turn ~= nil and type(v.hour_of_day) == "function"
    end,
    game_id = function(v)
        return type(v) == "userdata"
            and type(v.kind) == "string"
            and type(v.value) == "string"
            and type(v.is_valid) == "function"
    end,
    unit = function(v)
        return type(v) == "userdata" and v.kind ~= nil and v.canonical_unit ~= nil
    end,
    unit_value = function(v)
        return type(v) == "userdata" and v.kind ~= nil and v.canonical_unit ~= nil
    end,
    zone = function(v)
        local vt = type(v)
        return (vt == "userdata" or vt == "table")
            and v.faction ~= nil
            and v.start ~= nil
            and v["end"] ~= nil
            and v.kind ~= nil
    end,
    null = function(v) return type(v) == "userdata" and tostring(v) == "null" end,
}

local function describe_value_type(v)
    if v == nil then return "nil" end
    if is_game_handle(v) then
        return "handle<" .. tostring(v.kind) .. ":" .. tostring(v.subtype) .. ">"
    end
    if is_coord(v) then
        return v.z ~= nil and "tripoint" or "point"
    end
    return type(v)
end

local function parse_param_spec(hook_id, key, spec)
    local raw_type = spec
    local required = true
    if type(spec) == "table" then
        raw_type = spec.type or "any"
        if spec.required ~= nil then
            required = spec.required == true
        end
    end
    if type(raw_type) ~= "string" then
        error(string.format("hook '%s' param '%s' has non-string schema spec", tostring(hook_id), tostring(key)), 3)
    end

    local body = raw_type
    if body:sub(-1) == "?" then
        required = false
        body = body:sub(1, -2)
    end

    local checks = {}
    for token in body:gmatch("[^|]+") do
        local trimmed = token:match("^%s*(.-)%s*$")
        if trimmed:sub(-1) == "?" then
            required = false
            trimmed = trimmed:sub(1, -2)
        end
        local fn = TYPE_CHECKS[trimmed]
        if not fn then
            error(string.format(
                "hook '%s' param '%s' references unknown schema type '%s'",
                tostring(hook_id), tostring(key), tostring(trimmed)), 3)
        end
        checks[#checks + 1] = fn
    end
    if #checks == 0 then
        error(string.format("hook '%s' param '%s' schema cannot be empty", tostring(hook_id), tostring(key)), 3)
    end

    local check_fn
    if #checks == 1 then
        check_fn = checks[1]
    else
        check_fn = function(v)
            for i = 1, #checks do
                if checks[i](v) then return true end
            end
            return false
        end
    end

    return {
        key = key,
        required = required,
        checker = check_fn,
        raw = raw_type,
    }
end

local function compile_validator(hook_id, params_schema)
    if type(params_schema) ~= "table" or next(params_schema) == nil then
        return nil
    end

    local keys = {}
    for k in pairs(params_schema) do
        keys[#keys + 1] = tostring(k)
    end
    table.sort(keys)

    local rules = {}
    for i = 1, #keys do
        local k = keys[i]
        rules[#rules + 1] = parse_param_spec(hook_id, k, params_schema[k] ~= nil and params_schema[k] or params_schema[tonumber(k)])
    end
    local n = #rules
    return function(p)
        for i = 1, n do
            local r = rules[i]
            local val = p[r.key]
            if val == nil then
                if r.required then
                    error(string.format(
                        "hook '%s' invalid param '%s': expected %s, got nil",
                        hook_id, r.key, r.raw), 3)
                end
            elseif not r.checker(val) then
                error(string.format(
                    "hook '%s' invalid param '%s': expected %s, got %s",
                    hook_id, r.key, r.raw, describe_value_type(val)), 3)
            end
        end
    end
end

local function compose_wrappers(base_fn, wrappers)
    local chain = base_fn
    if type(wrappers) == "table" then
        for i = #wrappers, 1, -1 do
            local w = wrappers[i]
            local nxt = chain
            chain = function(p)
                return w(nxt, p)
            end
        end
    end
    return chain
end

local function slice_local_stack()
    if local_depth <= 0 then
        return nil
    end
    local copy = {}
    for i = 1, local_depth do
        copy[i] = local_stack[i]
    end
    return copy
end

local function throw_overflow(id)
    native.throw_depth_error(slice_local_stack() or {}, id)
end

local function finish_fast(idx, ok, ...)
    local_stack[idx] = nil
    local_depth = idx - 1
    if not ok then
        error((...), 0)
    end
    return ...
end

local function finish_pure_fast(idx, ok, ...)
    pure_query_depth = pure_query_depth - 1
    return finish_fast(idx, ok, ...)
end

local function run_fast_query_pair(when_fn, run_chain, args)
    local ok_when = when_fn(args)
    if not ok_when then
        return ok_when
    end
    return run_chain(args)
end

local function normalize_args(id, p)
    if p == nil then
        return {}
    end
    if type(p) ~= "table" then
        error(string.format("hook '%s' expected params table or nil, got %s", tostring(id), type(p)), 3)
    end
    return p
end

local function lookup_slot_entry(id, optional)
    local entry = slots[id]
    if entry then
        return entry, false
    end
    if not frozen and not (native.is_frozen and native.is_frozen()) then
        error(string.format("cannot dispatch hook '%s' before hooks_frozen", tostring(id)), 3)
    end
    local sid = native.slot_of and native.slot_of(id) or nil
    if not sid then
        if optional then
            return nil, true
        end
        error(string.format("unknown hook '%s'", tostring(id)), 3)
    end
    return nil, false
end

local function apply_frozen_snapshot(snapshot)
    frozen = true
    dev_mode = (native.is_dev_mode and native.is_dev_mode()) == true

    local hook_map = snapshot and snapshot.hooks or {}
    for hook_id, entry in pairs(hook_map) do
        local validator = dev_mode and compile_validator(hook_id, entry.params) or nil
        if validator then
            fast_validators[hook_id] = validator
            has_validators = true
        end
        slots[hook_id] = {
            slot_id = entry.slot_id,
            kind = entry.kind,
            validator = validator,
            single_state = entry.single_state == true,
            owner_mod_id = entry.owner_mod_id,
            when_owner_mod_id = entry.when_owner_mod_id,
            run_owner_mod_id = entry.run_owner_mod_id,
        }
        if entry.single_state == true then
            if entry.kind == "action" then
                fast_call[hook_id] = compose_wrappers(entry.run_fn, entry.wrappers)
                fast_when[hook_id] = entry.when_fn or true
            elseif entry.kind == "query" then
                fast_query[hook_id] = {
                    when_fn = entry.when_fn,
                    run_chain = compose_wrappers(entry.run_fn, entry.wrappers),
                }
            elseif entry.kind == "event" then
                local copied = {}
                local src = entry.listeners or {}
                for i = 1, #src do
                    copied[i] = src[i]
                end
                fast_emit[hook_id] = copied
            end
        end
    end
end

ccb.runtime.on("hooks_frozen", apply_frozen_snapshot)

function hooks.define(spec)
    if type(spec) ~= "table" then
        error("hooks.define expects a specification table", 2)
    end
    if type(spec.id) ~= "string" or spec.id == "" then
        error("hooks.define requires non-empty string 'id'", 2)
    end
    if spec.kind ~= "action" and spec.kind ~= "query" and spec.kind ~= "event" then
        error("hooks.define 'kind' must be 'action', 'query', or 'event'", 2)
    end
    if type(spec.params) ~= "table" then
        error(string.format("hooks.define('%s') requires a 'params' schema table", spec.id), 2)
    end
    if spec.kind == "event" then
        if spec.run ~= nil or spec.when ~= nil then
            error(string.format("hooks.define('%s') event hook must not define 'run' or 'when'", spec.id), 2)
        end
    else
        if type(spec.run) ~= "function" then
            error(string.format("hooks.define('%s') requires a 'run' function", spec.id), 2)
        end
        if spec.when ~= nil and type(spec.when) ~= "function" then
            error(string.format("hooks.define('%s') 'when' must be a function or nil", spec.id), 2)
        end
    end

    native.register_define({
        id = spec.id,
        kind = spec.kind,
        params = spec.params,
        when = spec.when,
        run = spec.run,
    })
    defs[spec.id] = spec
end

function hooks.override(id, spec)
    if type(id) ~= "string" or id == "" then
        error("hooks.override requires hook id string", 2)
    end
    if type(spec) ~= "table" then
        error("hooks.override requires specification table", 2)
    end
    if spec.when ~= nil and type(spec.when) ~= "function" then
        error(string.format("hooks.override('%s') 'when' must be a function or nil", id), 2)
    end
    if spec.run ~= nil and type(spec.run) ~= "function" then
        error(string.format("hooks.override('%s') 'run' must be a function or nil", id), 2)
    end
    if spec.when == nil and spec.run == nil then
        error(string.format("hooks.override('%s') requires 'when' and/or 'run'", id), 2)
    end
    native.register_override(id, {
        when = spec.when,
        run = spec.run,
    })
end

function hooks.wrap(id, fn)
    if type(id) ~= "string" or id == "" then
        error("hooks.wrap requires hook id string", 2)
    end
    if type(fn) ~= "function" then
        error(string.format("hooks.wrap('%s') requires wrapper function(next, p)", id), 2)
    end
    native.register_wrap(id, fn)
end

function hooks.on(id, fn)
    if type(id) ~= "string" or id == "" then
        error("hooks.on requires event hook id string", 2)
    end
    if type(fn) ~= "function" then
        error(string.format("hooks.on('%s') requires listener function(p)", id), 2)
    end
    native.register_on(id, fn)
end

function hooks.call(id, p, opts)
    local fn = fast_call[id]
    if fn then
        if p == nil then
            p = {}
        elseif type(p) ~= "table" then
            error(string.format("hook '%s' expected params table or nil, got %s", tostring(id), type(p)), 2)
        end
        if has_validators then
            local v = fast_validators[id]
            if v then
                v(p)
            end
        end
        if entry_depth + local_depth >= MAX_DEPTH then
            throw_overflow(id)
        end
        local idx = local_depth + 1
        local_depth = idx
        local_stack[idx] = id
        return finish_fast(idx, pcall(fn, p))
    end

    local optional = type(opts) == "table" and opts.optional == true
    local entry, missing = lookup_slot_entry(id, optional)
    if missing then
        normalize_args(id, p)
        return nil
    end
    if not entry then
        local args = normalize_args(id, p)
        return native.call_by_id(id, args, slice_local_stack())
    end
    if entry.kind == "event" then
        error(string.format("cannot call event hook '%s'; use hooks.emit", id), 2)
    end
    if entry.kind == "query" then
        return hooks.query(id, p, opts)
    end

    local args = normalize_args(id, p)
    if entry.validator then
        entry.validator(args)
    end
    if entry_depth + local_depth >= MAX_DEPTH then
        throw_overflow(id)
    end
    return native.call_slot(entry.slot_id, args, slice_local_stack())
end

function hooks.query(id, p, opts)
    local fq = fast_query[id]
    if fq then
        if p == nil then
            p = {}
        elseif type(p) ~= "table" then
            error(string.format("hook '%s' expected params table or nil, got %s", tostring(id), type(p)), 2)
        end
        if has_validators then
            local v = fast_validators[id]
            if v then
                v(p)
            end
        end
        if entry_depth + local_depth >= MAX_DEPTH then
            throw_overflow(id)
        end
        local idx = local_depth + 1
        local_depth = idx
        local_stack[idx] = id
        if dev_mode then
            pure_query_depth = pure_query_depth + 1
            return finish_pure_fast(idx, pcall(native.with_purity, function()
                if fq.when_fn then
                    local ok_when = fq.when_fn(p)
                    if not ok_when then
                        return ok_when
                    end
                end
                return fq.run_chain(p)
            end))
        end
        if fq.when_fn then
            return finish_fast(idx, pcall(run_fast_query_pair, fq.when_fn, fq.run_chain, p))
        end
        return finish_fast(idx, pcall(fq.run_chain, p))
    end

    local fw = fast_when[id]
    if fw ~= nil then
        if p == nil then
            p = {}
        elseif type(p) ~= "table" then
            error(string.format("hook '%s' expected params table or nil, got %s", tostring(id), type(p)), 2)
        end
        if has_validators then
            local v = fast_validators[id]
            if v then
                v(p)
            end
        end
        if fw == true then
            return true
        end
        if entry_depth + local_depth >= MAX_DEPTH then
            throw_overflow(id)
        end
        local idx = local_depth + 1
        local_depth = idx
        local_stack[idx] = id
        if dev_mode then
            pure_query_depth = pure_query_depth + 1
            return finish_pure_fast(idx, pcall(native.with_purity, function()
                return fw(p)
            end))
        end
        return finish_fast(idx, pcall(fw, p))
    end

    local optional = type(opts) == "table" and opts.optional == true
    local entry, missing = lookup_slot_entry(id, optional)
    if missing then
        normalize_args(id, p)
        return false
    end
    if not entry then
        local args = normalize_args(id, p)
        return native.query_by_id(id, args, slice_local_stack())
    end
    if entry.kind == "event" then
        error(string.format("cannot query event hook '%s'", id), 2)
    end

    local args = normalize_args(id, p)
    if entry.validator then
        entry.validator(args)
    end
    if entry_depth + local_depth >= MAX_DEPTH then
        throw_overflow(id)
    end
    if entry.kind == "action" then
        return native.eval_when_slot(entry.slot_id, args, slice_local_stack())
    end
    return native.query_slot(entry.slot_id, args, slice_local_stack())
end

function hooks.emit(id, p)
    local listeners = fast_emit[id]
    if listeners then
        local args = normalize_args(id, p)
        local entry = slots[id]
        if entry and entry.validator then
            entry.validator(args)
        end
        if entry_depth + local_depth >= MAX_DEPTH then
            throw_overflow(id)
        end
        local idx = local_depth + 1
        local_depth = idx
        local_stack[idx] = id
        local ok, err = pcall(function()
            for i = 1, #listeners do
                listeners[i](args)
            end
        end)
        local_stack[idx] = nil
        local_depth = idx - 1
        if not ok then
            error(err, 0)
        end
        return
    end

    local entry = lookup_slot_entry(id)
    if not entry then
        local args = normalize_args(id, p)
        native.emit_by_id(id, args, slice_local_stack())
        return
    end
    if entry.kind ~= "event" then
        error(string.format("cannot emit %s hook '%s'; expected event hook", entry.kind, id), 2)
    end
    local args = normalize_args(id, p)
    if entry.validator then
        entry.validator(args)
    end
    if entry_depth + local_depth >= MAX_DEPTH then
        throw_overflow(id)
    end
    native.emit_slot(entry.slot_id, args, slice_local_stack())
end

local function is_schedule_game_handle(v)
    return type(v) == "userdata"
        and type(v.is_valid) == "function"
        and v.identity_generation ~= nil
end

local function shallow_copy_table(t)
    local out = {}
    if t ~= nil then
        for k, v in pairs(t) do
            out[k] = v
        end
    end
    return out
end

function hooks.schedule(turns, hook_id, args, opts)
    if pure_query_depth > 0 then
        error("cannot call hooks.schedule inside a pure query/when evaluation", 2)
    end
    if type(turns) ~= "number" or turns ~= turns or math.abs(turns) == math.huge then
        error("hooks.schedule requires finite numeric 'turns'", 2)
    end
    if type(hook_id) ~= "string" or hook_id == "" then
        error("hooks.schedule requires target 'hook_id' string", 2)
    end
    if args ~= nil and type(args) ~= "table" then
        error("hooks.schedule 'args' must be a table or nil", 2)
    end
    if opts ~= nil and type(opts) ~= "table" then
        error("hooks.schedule 'opts' must be a table or nil", 2)
    end

    local resolved_turns = math.max(1, math.floor(turns))
    local clean_args = shallow_copy_table(args)
    local resolved_opts = shallow_copy_table(opts)
    if is_schedule_game_handle(clean_args.actor) then
        if resolved_opts.actor == nil then
            resolved_opts.actor = clean_args.actor
        end
        clean_args.actor = nil
    end
    if is_schedule_game_handle(clean_args.target) then
        if resolved_opts.participants ~= nil and type(resolved_opts.participants) ~= "table" then
            error("hooks.schedule opts.participants must be a table or nil", 2)
        end
        local participants = shallow_copy_table(resolved_opts.participants)
        if participants.target == nil then
            participants.target = clean_args.target
        end
        resolved_opts.participants = participants
        clean_args.target = nil
    end
    local scope = resolved_opts.scope
    if scope == nil then
        scope = resolved_opts.actor ~= nil and "character" or "world"
    end
    if scope ~= "world" and scope ~= "character" then
        error("hooks.schedule opts.scope must be 'world' or 'character'", 2)
    end

    return native.schedule_hook_task(resolved_turns, hook_id, clean_args, {
        scope = scope,
        actor = resolved_opts.actor,
        participants = resolved_opts.participants,
        interval_turns = resolved_opts.interval_turns,
    })
end

local function is_truthy_flag(v)
    return v == true or v == "1" or v == "true" or (type(v) == "number" and v ~= 0)
end

local function is_world_started(start_key)
    if not start_key or start_key == "" then
        return false
    end
    if state and state.world and is_truthy_flag(state.world.get(start_key)) then
        return true
    end
    if services and services.variables and services.variables.get_global then
        local sr = services.variables.get_global(start_key)
        if sr and sr.ok and sr.value and sr.value.exists and is_truthy_flag(sr.value.value) then
            return true
        end
    end
    return false
end

local function is_world_deactivated(deact_key)
    if not deact_key or deact_key == "" then
        return false
    end
    if state and state.world and is_truthy_flag(state.world.get(deact_key)) then
        return true
    end
    if services and services.variables and services.variables.get_global then
        local dr = services.variables.get_global(deact_key)
        if dr and dr.ok and dr.value and dr.value.exists and is_truthy_flag(dr.value.value) then
            return true
        end
    end
    return false
end

local function avatar_or_nil()
    if services and services.characters and services.characters.avatar then
        local ok, av = pcall(services.characters.avatar)
        if ok then return av end
    end
    return nil
end

local function resolve_interval(interval, ctx_arg)
    local raw = interval
    if type(interval) == "function" then
        raw = interval(ctx_arg or {})
    end
    if type(raw) ~= "number" or raw ~= raw or math.abs(raw) == math.huge then
        error("hooks.every interval must resolve to a finite number", 2)
    end
    return math.max(1, math.floor(raw))
end

local function build_every_tick_args(base_args)
    local out = { __ccb_every_tick = true }
    if type(base_args) == "table" then
        for k, v in pairs(base_args) do
            if k ~= "__ccb_every_tick" then
                out[k] = v
            end
        end
    end
    return out
end

local function strip_every_tick_marker(p)
    local clean = {}
    for k, v in pairs(p) do
        if k ~= "__ccb_every_tick" then
            clean[k] = v
        end
    end
    return clean
end

local function attach_world_ready_driver()
    if world_ready_listener_attached then
        return
    end
    world_ready_listener_attached = true
    ccb.runtime.handler("__ccb_hooks_world_ready", function()
        for i = 1, #world_every_list do
            local spec = world_every_list[i]
            if not is_world_deactivated(spec.deact_key) then
                local sk = spec.start_key or ("__ccb_every_started:" .. spec.id)
                if not is_world_started(sk) then
                    state.world.set(sk, true)
                    local first_turns = resolve_interval(spec.interval, { actor = avatar_or_nil() })
                    hooks.schedule(first_turns, spec.id, build_every_tick_args(spec.args), {
                        scope = "world",
                    })
                end
            end
        end
    end)
    ccb.runtime.on("world_ready", "__ccb_hooks_world_ready")
end

function hooks.every(spec)
    if type(spec) ~= "table" then
        error("hooks.every requires specification table", 2)
    end
    if type(spec.id) ~= "string" or spec.id == "" then
        error("hooks.every requires target hook 'id'", 2)
    end
    if spec.scope ~= "world" and spec.scope ~= "character" then
        error("hooks.every 'scope' must be 'world' or 'character'", 2)
    end
    if type(spec.interval) ~= "number" and type(spec.interval) ~= "function" then
        error("hooks.every 'interval' must be a number or function", 2)
    end
    if type(spec.interval) == "number" and (spec.interval ~= spec.interval or math.abs(spec.interval) == math.huge) then
        error("hooks.every numeric 'interval' must be finite", 2)
    end
    if spec.stop_when ~= nil and type(spec.stop_when) ~= "function" then
        error("hooks.every 'stop_when' must be a function or nil", 2)
    end
    if spec.args ~= nil and type(spec.args) ~= "table" then
        error("hooks.every 'args' must be a table or nil", 2)
    end

    if spec.scope == "character" then
        native.register_character_recurring({
            hook_id = spec.id,
            interval = spec.interval,
            deact_key = spec.deact_key,
            legacy_due_key = spec.legacy_due_key,
            avatar_only = spec.avatar_only,
        })
        return
    end

    if world_every_seen[spec.id] then
        error(string.format("duplicate hooks.every world registration for '%s'", spec.id), 2)
    end
    world_every_seen[spec.id] = spec
    world_every_list[#world_every_list + 1] = spec

    attach_world_ready_driver()

    native.register_wrap(spec.id, function(next_fn, p)
        if type(p) ~= "table" or p.__ccb_every_tick ~= true then
            return next_fn(p)
        end
        if is_world_deactivated(spec.deact_key) then
            return false
        end
        local clean_p = strip_every_tick_marker(p)
        local function after_tick(...)
            if not is_world_deactivated(spec.deact_key) and not (spec.stop_when and spec.stop_when(clean_p)) then
                local next_turns = resolve_interval(spec.interval, clean_p)
                hooks.schedule(next_turns, spec.id, build_every_tick_args(spec.args), {
                    scope = "world",
                })
            end
            return ...
        end
        return after_tick(next_fn(clean_p))
    end)
end

function hooks.provider_info(id)
    local entry = slots[id]
    if not entry then
        return nil
    end
    return {
        owner_mod_id = entry.owner_mod_id,
        when_owner_mod_id = entry.when_owner_mod_id,
        run_owner_mod_id = entry.run_owner_mod_id,
        single_state = entry.single_state,
        kind = entry.kind,
    }
end

return hooks
