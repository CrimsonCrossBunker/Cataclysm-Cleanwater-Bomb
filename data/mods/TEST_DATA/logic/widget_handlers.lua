local ccb = require("ccb")
local services = ccb.services

ccb.runtime.handler("test_widget_custom_var_static_range", function(payload)
    local avatar = payload and payload.avatar
    local snap = avatar and services.characters.snapshot(avatar)
    local focus = (snap and snap.ok and snap.value and snap.value.needs and snap.value.needs.focus) or 0
    return {
        value = math.floor(focus),
        minimum = 0,
        normal_minimum = 90,
        normal_maximum = 110,
        maximum = 200,
    }
end)

ccb.runtime.handler("test_widget_custom_var_dynamic_range", function(payload)
    local avatar = payload and payload.avatar
    local snap = avatar and services.characters.snapshot(avatar)
    local stats = snap and snap.ok and snap.value and snap.value.stats
    local str = (stats and stats.strength) or 0
    local str_base = (stats and stats.strength_base) or 0
    return {
        value = math.floor(str),
        minimum = math.floor(str_base - 3),
        normal_minimum = math.floor(str_base),
        normal_maximum = math.floor(str_base),
        maximum = math.floor(str_base + 3),
    }
end)
