local ccb = require("ccb")
local std_math = require("std.math")
local formulas = require("jmath")

local round_half_away = std_math.round_half_away

local function qi_power_mult(payload)
    return formulas.immortal_path_qi_power(payload.speaker) / 100
end

local function polarization_fire(payload)
    return formulas.immortal_path_polarization_fire(payload.speaker)
end

local function polarization_water(payload)
    return formulas.immortal_path_polarization_water(payload.speaker)
end

ccb.runtime.handler("wave14a_immortal_path_stat_1", function(payload)
    return round_half_away((8 * qi_power_mult(payload)) * polarization_fire(payload))
end)

ccb.runtime.handler("wave14a_immortal_path_stat_2", function(payload)
    return round_half_away((16 * qi_power_mult(payload)) * polarization_fire(payload))
end)

ccb.runtime.handler("wave14a_immortal_path_stat_3", function(payload)
    return round_half_away((8 * qi_power_mult(payload)) * polarization_water(payload))
end)

ccb.runtime.handler("wave14a_immortal_path_stat_4", function(payload)
    return round_half_away((16 * qi_power_mult(payload)) * polarization_water(payload))
end)
