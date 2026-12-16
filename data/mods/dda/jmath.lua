local ccb = require("ccb")
local services = ccb.services

local TURNS_PER_DAY = 86400

local M = {}

local function days_since_cataclysm()
    local cal = services.time.calendar()
    return (cal.now.turns_since_cataclysm or 0) / TURNS_PER_DAY
end

local function resolve_actor(actor)
    if actor ~= nil then
        return actor
    end
    if services.characters and services.characters.avatar then
        local ok, av = pcall(services.characters.avatar)
        if ok then
            return av
        end
    end
    return nil
end

local function weather_fahrenheit()
    local cur = services.weather.current()
    local temp = (cur.precise and cur.precise.temperature) or cur.temperature
    return temp:value("fahrenheit")
end

local function climate_control_heat(actor)
    local resolved = resolve_actor(actor)
    if not resolved then
        return 0
    end
    local r = services.characters.snapshot(resolved)
    return (r.ok and r.value and r.value.environment and r.value.environment.climate_control_heat) or 0
end

local function daily_calories(actor, day, kind)
    local resolved = resolve_actor(actor)
    if not resolved then
        return 0
    end
    local r = services.needs.daily_calories(resolved, day, kind)
    return (r.ok and r.value and r.value.calories) or 0
end

local function time_since_cata_progress(days, invert, power)
    local d = days_since_cataclysm()
    if days <= 0 or d >= days then
        return invert and 0 or 1
    end
    local frac = (d / days) ^ (power or 1)
    return invert and (1 - frac) or frac
end

local function time_since_cata_u_progress(days, invert)
    local d = days_since_cataclysm()
    if days <= 0 or d >= (days * 2) then
        return invert and 0 or 1
    end
    local val = ((d - days) / days) ^ 2
    return invert and (1 - val) or val
end

local function temperature_delta(threshold_f, mult, actor)
    return (weather_fahrenheit() - threshold_f + climate_control_heat(actor)) * mult
end

function M.scaling_factor(val)
    return ((val or 0) + 10) / 20
end

function M.time_since_cata_start(days)
    return (days_since_cataclysm() < days) and 0 or 1
end

function M.time_since_cata_end(days)
    return (days_since_cataclysm() < days) and 1 or 0
end

function M.time_since_cata_linear_pos(days)
    return time_since_cata_progress(days, false, 1)
end

function M.time_since_cata_linear_neg(days)
    return time_since_cata_progress(days, true, 1)
end

function M.time_since_cata_quadratic_pos(days)
    return time_since_cata_progress(days, false, 2)
end

function M.time_since_cata_quadratic_neg(days)
    return time_since_cata_progress(days, true, 2)
end

function M.time_since_cata_quadratic_u_pos(days)
    return time_since_cata_u_progress(days, false)
end

function M.time_since_cata_quadratic_u_neg(days)
    return time_since_cata_u_progress(days, true)
end

function M.alpha_stat_bonus(stat)
    local v = stat or 0
    return (v < 18) and (13 - (v / 2)) or 4
end

function M.temperature_speed_mod(threshold_f, mult, actor)
    return math.min(temperature_delta(threshold_f, mult, actor), 0)
end

function M.temperature_speed_mod_bipolar(threshold_f, mult, actor)
    return temperature_delta(threshold_f, mult, actor)
end

function M.spent_to_ingested_ratio(actor)
    return math.max(daily_calories(actor, 1, "spent"), 1)
        / math.max(daily_calories(actor, 1, "ingested"), 1)
end

function M.addiction_rational(max_value, scale, intensity)
    local mv = max_value or 2000
    local sc = scale or 20
    local int_v = intensity or 0
    return (mv / math.max(1, mv - (sc * int_v))) - 1
end

return M
