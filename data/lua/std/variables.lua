--- Persistent variable, type-id lookup, and tripoint coordinate helpers.
local ccb = require("ccb")
local services = ccb.services
local math_std = require("std.math")

local M = {}

--- Resolves a CCB content ID safely, returning nil if invalid or unknown.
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

local function extract_value(r, default_val)
    if r and r.ok and r.value and r.value.exists and r.value.value ~= nil then
        return r.value.value
    end
    return default_val
end

--- Reads a global numeric variable, defaulting to `default_val` (0 if omitted).
function M.global_num(key, default_val)
    local r = services.variables.get_global_number(key)
    return extract_value(r, default_val or 0)
end

--- Reads a global string variable, defaulting to `default_val` ("" if omitted).
function M.global_str(key, default_val)
    local r = services.variables.get_global_string(key)
    return extract_value(r, default_val or "")
end

--- Reads an actor numeric variable, defaulting to `default_val` (0 if omitted).
function M.get_num(actor, key, default_val)
    if not actor then
        return default_val or 0
    end
    local r = services.variables.get_number(actor, key)
    return extract_value(r, default_val or 0)
end

--- Reads an actor numeric variable, returning nil when unset.
function M.get_num_opt(actor, key)
    if not actor then
        return nil
    end
    local r = services.variables.get_number(actor, key)
    return extract_value(r, nil)
end

--- Reads an actor string variable, defaulting to `default_val` ("" if omitted).
function M.get_str(actor, key, default_val)
    if not actor then
        return default_val or ""
    end
    local r = services.variables.get_string(actor, key)
    return extract_value(r, default_val or "")
end

--- Sets or removes a persistent variable on `"global"` or `actor` (converts booleans to 1/0).
function M.set_var(scope, actor, key, val)
    if val == nil then
        if scope == "global" then
            services.variables.remove_global(key)
        elseif actor then
            services.variables.remove(actor, key)
        end
        return
    end
    local out = type(val) == "boolean" and (val and 1 or 0) or val
    if scope == "global" then
        services.variables.set_global(key, out)
    elseif actor then
        services.variables.set(actor, key, out)
    end
end

--- Returns true when a persistent variable exists on `"global"` or `actor`.
function M.var_exists(scope, actor, key)
    if scope == "global" then
        local r = services.variables.get_global(key)
        return r and r.ok and r.value and r.value.exists == true or false
    end
    if not actor then
        return false
    end
    local r = services.variables.get(actor, key)
    return r and r.ok and r.value and r.value.exists == true or false
end

--- Reads a tripoint variable from `"global"` or `actor`, or nil when unset.
function M.get_tripoint(scope, actor, key)
    local r
    if scope == "global" then
        r = services.variables.get_global_tripoint(key)
    elseif actor then
        r = services.variables.get_tripoint(actor, key)
    end
    if r and r.ok and r.value and r.value.exists then
        return r.value.value
    end
    return nil
end

--- Parses a legacy `(x, y, z)` tripoint string into `tripoint_abs_ms`, or passes userdata through.
function M.parse_tripoint_if_string(v)
    if type(v) == "userdata" and v.project_to ~= nil then
        return v
    end
    if type(v) == "string" and services and services.coords and services.coords.tripoint_abs_ms then
        local x, y, z = v:match("(-?%d+)%s*,%s*(-?%d+)%s*,%s*(-?%d+)")
        if x ~= nil then
            return services.coords.tripoint_abs_ms(tonumber(x), tonumber(y), tonumber(z))
        end
    end
    return v
end

--- Adjusts one coordinate axis (`"x"`, `"y"`, `"z"`) of a stored tripoint variable.
function M.adjust_tripoint_axis(scope, actor, key, axis, val, op)
    local tp = M.get_tripoint(scope, actor, key)
    local x = tp and tp.x or 0
    local y = tp and tp.y or 0
    local z = tp and tp.z or 0
    local cur = (axis == "x" and x) or (axis == "y" and y) or z
    local nxt = math_std.round_half_away(math_std.apply_op(cur, val, op))
    if axis == "x" then
        x = nxt
    elseif axis == "y" then
        y = nxt
    else
        z = nxt
    end
    M.set_var(scope, actor, key, services.coords.tripoint_abs_ms(x, y, z))
end

return M
