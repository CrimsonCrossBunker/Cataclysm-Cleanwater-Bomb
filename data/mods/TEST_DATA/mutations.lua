local ccb = require("ccb")
local content = ccb.content
local services = ccb.services
local std_math = require("std.math")

local MOON_PHASE_INDEX = {
    new = 0,
    waxing_crescent = 1,
    waxing_half = 2,
    waxing_gibbous = 3,
    full = 4,
    waning_gibbous = 5,
    waning_half = 6,
    waning_crescent = 7,
}

local function char_snapshot_value(payload, key)
    local actor = payload and payload.speaker
    if not actor then
        return nil
    end
    local r = services.characters.snapshot(actor)
    if not (r.ok and r.value) then
        return nil
    end
    return r.value[key]
end

local function needs_value(payload, key)
    local actor = payload and payload.speaker
    if not actor then
        return nil
    end
    local r = services.needs.get(actor)
    if not (r.ok and r.value) then
        return nil
    end
    return r.value[key]
end

local function current_moon_phase_index()
    local r = services.time.snapshot()
    if not r then
        return nil
    end
    return MOON_PHASE_INDEX[r.moon_phase]
end

local function pain_value(payload)
    local actor = payload and payload.speaker
    if not actor then
        return nil
    end
    local r = services.characters.snapshot(actor)
    if not (r.ok and r.value and r.value.creature) then
        return nil
    end
    return r.value.creature.pain
end

local function is_full_moon()
    local phase = current_moon_phase_index()
    return phase ~= nil and phase > 3 and phase < 5
end

local function is_not_full_moon()
    local phase = current_moon_phase_index()
    return phase ~= nil and (phase < 3 or phase > 5)
end

local function is_pain_above_110(payload)
    local pain = pain_value(payload)
    return pain ~= nil and pain > 110
end

local function is_pain_below_110(payload)
    local pain = pain_value(payload)
    return pain ~= nil and pain < 110
end

ccb.runtime.handler("test_trigger_morale_high", function(payload)
    local morale = char_snapshot_value(payload, "needs")
    morale = morale and morale.morale
    return morale ~= nil and morale > 20
end)

ccb.runtime.handler("test_trigger_full_moon", function(_)
    return is_full_moon()
end)

ccb.runtime.handler("test_trigger_hunger_high", function(payload)
    local hunger = needs_value(payload, "hunger")
    return hunger ~= nil and hunger > 110
end)

ccb.runtime.handler("test_trigger_pain_high", is_pain_above_110)

ccb.runtime.handler("test_trigger_thirst_high", function(payload)
    local thirst = needs_value(payload, "thirst")
    return thirst ~= nil and thirst > 110
end)

ccb.runtime.handler("test_trigger_stamina_low", function(payload)
    local stamina = needs_value(payload, "stamina")
    return stamina ~= nil and stamina < 1
end)

ccb.runtime.handler("test_trigger_after_2am", function(_)
    local hours = std_math.time_until_named("midnight", true) / 3600
    return hours > 1 and hours < 3
end)

ccb.runtime.handler("test_trigger_morale_low", function(payload)
    local morale = char_snapshot_value(payload, "needs")
    morale = morale and morale.morale
    return morale ~= nil and morale < 20
end)

ccb.runtime.handler("test_trigger_not_full_moon", function(_)
    return is_not_full_moon()
end)

ccb.runtime.handler("test_trigger_hunger_low", function(payload)
    local hunger = needs_value(payload, "hunger")
    return hunger ~= nil and hunger < 110
end)

ccb.runtime.handler("test_trigger_pain_low", is_pain_below_110)

ccb.runtime.handler("test_trigger_thirst_low", function(payload)
    local thirst = needs_value(payload, "thirst")
    return thirst ~= nil and thirst < 110
end)

ccb.runtime.handler("test_trigger_stamina_high", function(payload)
    local stamina = needs_value(payload, "stamina")
    return stamina ~= nil and stamina > 1
end)

ccb.runtime.handler("test_trigger_not_2am", function(_)
    local turns_since_midnight = std_math.time_until_named("midnight", true)
    return turns_since_midnight < 3600 or turns_since_midnight > 7200
end)

content.add(content.Mutation {
    id = "TEST_TRIGGER",
    name = content.text_without_extraction("OR Test trigger"),
    points = 1,
    description = content.text_without_extraction("This mutation is meant to test the trigger system.  It is currently off."),
    transform = {
        target = "TEST_TRIGGER_active",
        message = content.text_without_extraction("The trigger is triggered."),
        active = true,
        moves = 10,
    },
}:reflex({
    {
        handler = "test_trigger_morale_high",
        message_on = content.text_without_extraction("Your mood is above 20 and triggers the trigger."),
        message_on_type = "mixed",
    },
    {
        handler = "test_trigger_full_moon",
        message_on = content.text_without_extraction("This is the full moon and it triggers the trigger."),
        message_on_type = "mixed",
    },
    {
        handler = "test_trigger_hunger_high",
        message_on = content.text_without_extraction("You're very hungry and it triggers the trigger."),
        message_on_type = "mixed",
    },
    {
        handler = "test_trigger_pain_high",
        message_on = content.text_without_extraction("You're in pain and it triggers the trigger."),
        message_on_type = "mixed",
    },
    {
        handler = "test_trigger_thirst_high",
        message_on = content.text_without_extraction("You're thirsty and it triggers the trigger."),
        message_on_type = "mixed",
    },
    {
        handler = "test_trigger_stamina_low",
        message_on = content.text_without_extraction("You're low on stamina and it triggers the trigger."),
        message_on_type = "mixed",
    },
    {
        handler = "test_trigger_after_2am",
        message_on = content.text_without_extraction("It's 2 am and it triggers the trigger."),
        message_on_type = "mixed",
    },
}))

content.add(content.Mutation {
    id = "TEST_TRIGGER_active",
    name = content.text_without_extraction("OR Test trigger (on)"),
    points = 1,
    description = content.text_without_extraction("This mutation is meant to test the trigger system.  It is currently on."),
    transform = {
        target = "TEST_TRIGGER",
        message = content.text_without_extraction("The trigger (active) is triggered."),
        active = false,
        moves = 10,
    },
}:reflex({
    {
        handler = "test_trigger_morale_low",
        message_off = content.text_without_extraction("Your mood is below 20 and triggers the trigger."),
        message_off_type = "mixed",
    },
    {
        handler = "test_trigger_not_full_moon",
        message_on = content.text_without_extraction("This is not the full moon anymore and it triggers the trigger."),
        message_on_type = "mixed",
    },
    {
        handler = "test_trigger_hunger_low",
        message_on = content.text_without_extraction("You're no longer very hungry and it triggers the trigger."),
        message_on_type = "mixed",
    },
    {
        handler = "test_trigger_pain_low",
        message_on = content.text_without_extraction("You're no longer in pain and it triggers the trigger."),
        message_on_type = "mixed",
    },
    {
        handler = "test_trigger_thirst_low",
        message_on = content.text_without_extraction("You're no longer thirsty and it triggers the trigger."),
        message_on_type = "mixed",
    },
    {
        handler = "test_trigger_stamina_high",
        message_on = content.text_without_extraction("You're no longer low on stamina and it triggers the trigger."),
        message_on_type = "mixed",
    },
    {
        handler = "test_trigger_not_2am",
        message_on = content.text_without_extraction("It's no longer 2 am and it triggers the trigger."),
        message_on_type = "mixed",
    },
}))

content.add(content.Mutation {
    id = "TEST_TRIGGER_2",
    name = content.text_without_extraction(" AND Test trigger"),
    points = 1,
    description = content.text_without_extraction("This mutation is meant to test the trigger system.  It is currently off."),
    transform = {
        target = "TEST_TRIGGER_2_active",
        message = content.text_without_extraction("The trigger is triggered."),
        active = true,
        moves = 10,
    },
}:reflex({
    { handler = "test_trigger_full_moon" },
}):reflex({
    { handler = "test_trigger_pain_high" },
}))

content.add(content.Mutation {
    id = "TEST_TRIGGER_2_active",
    name = content.text_without_extraction("AND Test trigger (on)"),
    points = 1,
    description = content.text_without_extraction("This mutation is meant to test the trigger system.  It is currently on."),
    transform = {
        target = "TEST_TRIGGER_2",
        message = content.text_without_extraction("The trigger (active) is triggered."),
        active = false,
        moves = 10,
    },
}:reflex({
    {
        handler = "test_trigger_not_full_moon",
        message_on = content.text_without_extraction("This is not the full moon anymore and it triggers the trigger."),
        message_on_type = "mixed",
    },
    {
        handler = "test_trigger_pain_low",
        message_on = content.text_without_extraction("You're no longer in pain and it triggers the trigger."),
        message_on_type = "mixed",
    },
}))
