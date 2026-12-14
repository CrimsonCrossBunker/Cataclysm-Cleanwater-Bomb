local ccb = require("ccb")
local services = ccb.services

ccb.runtime.handler("test_mission_goal_condition1_complete", function(payload)
    local speaker = payload and payload.speaker
    if not speaker then
        return false
    end
    local r = services.inventory.has_type(speaker, services.types.id("item", "test_rock"))
    return r.ok and r.value == true
end)

ccb.runtime.handler("test_mission_goal_condition1_finish", function(payload)
    local character = payload and payload.character
    if not character then
        return
    end
    services.morale.add(
        character,
        services.types.id("morale", "morale_feeling_good"),
        10,
        50,
        {
            duration = services.time.duration(60, "minute"),
            decay_start = services.time.duration(60, "minute"),
        }
    )
end)
