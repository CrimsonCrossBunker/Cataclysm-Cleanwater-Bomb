local ccb = require("ccb")
local content = ccb.content

local function register_entries(entries)
    for _, spec in ipairs(entries) do
        content.add(content.MathFunction(spec))
    end
end

register_entries {
    -- Native jmath functions
    {
        id = "scaling_factor",
        arguments = 1,
        expression = "( ( _0 + 10) / 20 )",
    },
    {
        id = "time_since_cata_start",
        arguments = 1,
        expression = "time_since('cataclysm', 'unit':'days') < _0 ? 0 : 1",
    },
    {
        id = "time_since_cata_end",
        arguments = 1,
        expression = "time_since('cataclysm', 'unit':'days') < _0 ? 1 : 0",
    },
    {
        id = "time_since_cata_linear_pos",
        arguments = 1,
        expression = "time_since('cataclysm', 'unit':'days') < _0 ? time_since('cataclysm', 'unit':'days') / _0 : 1",
    },
    {
        id = "time_since_cata_linear_neg",
        arguments = 1,
        expression = "time_since('cataclysm', 'unit':'days') < _0 ? 1 - ( time_since('cataclysm', 'unit':'days') / _0 ) : 0",
    },
    {
        id = "time_since_cata_quadratic_pos",
        arguments = 1,
        expression = "time_since('cataclysm', 'unit':'days') < _0 ? ( time_since('cataclysm', 'unit':'days') / _0 ) ^ 2 : 1",
    },
    {
        id = "time_since_cata_quadratic_neg",
        arguments = 1,
        expression = "time_since('cataclysm', 'unit':'days') < _0 ? 1 - ( ( time_since('cataclysm', 'unit':'days') / _0 ) ^ 2 ) : 0",
    },
    {
        id = "time_since_cata_quadratic_u_pos",
        arguments = 1,
        expression = "time_since('cataclysm', 'unit':'days') < ( _0 * 2 ) ? ( 1 / ( _0 ^ 2 ) ) * ( ( time_since('cataclysm', 'unit':'days') - _0 ) ^ 2 ) : 1",
    },
    {
        id = "time_since_cata_quadratic_u_neg",
        arguments = 1,
        expression = "time_since('cataclysm', 'unit':'days') < ( _0 * 2 ) ? 1 - ( ( 1 / ( _0 ^ 2 ) ) * ( ( time_since('cataclysm', 'unit':'days') - _0 ) ^ 2 ) ) : 0",
    },
    {
        id = "alpha_stat_bonus",
        arguments = 1,
        expression = "_0 < 18 ? 13 - (_0 / 2) : 4",
    },
    {
        id = "temperature_speed_mod",
        arguments = 2,
        expression = "min((fahrenheit(weather('temperature')) - _0 + u_climate_control_str_heat()) * _1, 0)",
    },
    {
        id = "temperature_speed_mod_bipolar",
        arguments = 2,
        expression = "(fahrenheit(weather('temperature')) - _0 + u_climate_control_str_heat()) * _1",
    },
    {
        id = "spent_to_ingested_ratio",
        arguments = 0,
        expression = "max( get_calories_daily('type':'spent', 'day':1), 1 ) / max( get_calories_daily('type':'ingested', 'day':1), 1 )",
    },
    {
        id = "addiction_rational",
        arguments = 3,
        expression = "(_0 / max(1, (_0 - (_1 * _2)))) - 1",
    },
}
