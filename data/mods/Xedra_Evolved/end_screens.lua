local ccb = require("ccb")
local content = ccb.content
local runtime = ccb.runtime

local function has_trait(payload, id)
    return payload.traits ~= nil and payload.traits[id] == true
end

local function has_effect(payload, id)
    return payload.effects ~= nil and payload.effects[id] == true
end

runtime.handler("end_screen_boann_court_win", function(payload)
    return payload.alive == false
        and has_effect(payload, "a_winner_is_u")
        and has_effect(payload, "march_baron")
end)

runtime.handler("end_screen_vampire_death", function(payload)
    return payload.alive == false and has_trait(payload, "VAMPIRE")
end)

local function add_end_screens(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.EndScreen(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

add_end_screens {
    {
        id = "boann_court_win",
        priority = 200,
        picture = "ascii_portal_storm_win",
        calls = {
            { "condition", "end_screen_boann_court_win" },
            { "info", 6, 6, "You <color_light_green>escaped</color>" },
            { "info", 8, 7, "<u_name> has trod the path to Arcadia." },
            { "info", 4, 10, "...<u_name>, were they ever heard from again?" },
            { "info", 15, 11, "A story for another day." },
            { "info", 9, 15, "<color_blue>Stories</color> are all thats <color_orange>left</color>." },
            { "info", 4, 21, "Mortal striving lasted for: <time_survived>" },
        },
    },
    {
        id = "vampire_death",
        priority = 100,
        picture = "ascii_rip_vampire",
        last_words_label = "Last Words:",
        calls = {
            { "condition", "end_screen_vampire_death" },
            { "info", 25, 3, "The night is over for you: <color_light_red><u_name></color>" },
            { "info", 26, 4, "Survived: <time_survived>" },
            { "info", 27, 5, "Kills: <total_kills>" },
        },
    },
}
