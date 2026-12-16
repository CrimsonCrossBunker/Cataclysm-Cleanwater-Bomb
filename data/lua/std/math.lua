--- Pure numeric, distance, and calendar turn helpers shared across Lua modules.
local ccb = require("ccb")
local services = ccb.services

local M = {}

--- Applies an arithmetic assignment operator (`=`, `+=`, `-=`, `*=`, `/=`, `%=`).
function M.apply_op(cur, val, op)
    if op == "=" or op == nil then
        return val
    elseif op == "+=" then
        return cur + val
    elseif op == "-=" then
        return cur - val
    elseif op == "*=" then
        return cur * val
    elseif op == "%=" then
        return cur % val
    end
    return cur / val
end

--- Rounds `v` to the nearest integer, half away from zero.
function M.round_half_away(v)
    if v >= 0 then
        return math.floor(v + 0.5)
    end
    return math.ceil(v - 0.5)
end

--- Clamps `v` into `[lo, hi]`.
function M.clamp(v, lo, hi)
    if v < lo then
        return lo
    end
    if v > hi then
        return hi
    end
    return v
end

--- Returns 2D Chebyshev distance between tripoints on the same z-level, or 999999.
function M.rl_dist(a, b)
    if not a or not b or a.z ~= b.z then
        return 999999
    end
    return math.max(math.abs(a.x - b.x), math.abs(a.y - b.y))
end

--- Returns turns elapsed since `point_turns`, optionally divided by `unit_div`, or -1 when nil.
function M.time_since(point_turns, unit_div)
    if point_turns == nil then
        return -1
    end
    local diff = services.turn() - point_turns
    if unit_div and unit_div ~= 1 then
        return diff / unit_div
    end
    return diff
end

--- Returns turns until (or, when `is_since` is true, since) a named time of day.
function M.time_until_named(kind, is_since)
    local snap = services.time.snapshot()
    if not snap then
        return 0
    end
    local now = snap.turn or 0
    if kind == "midnight" then
        return is_since and (now % 86400) or (86400 - (now % 86400))
    elseif kind == "noon" then
        local ret = now - ((snap.noon and snap.noon.turn) or 0)
        if not is_since and ret < 0 then
            ret = ret + 86400
        end
        return ret
    end
    local target = (kind == "sunset" and snap.sunset and snap.sunset.turn)
        or (kind == "sunrise" and snap.sunrise and snap.sunrise.turn)
        or (kind == "night_time" and snap.nightfall and snap.nightfall.turn)
        or (kind == "daylight_time" and snap.daylight and snap.daylight.turn)
        or nil
    if not target then
        return 0
    end
    local ret = is_since and (now - target) or (target - now)
    if ret < 0 then
        ret = ret + 86400
    end
    return ret
end

return M
