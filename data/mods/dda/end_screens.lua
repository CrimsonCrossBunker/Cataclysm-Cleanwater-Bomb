local ccb = require("ccb")
local content = ccb.content
local runtime = ccb.runtime

-- Native end-screen definitions
local function has_trait(payload, id)
    return payload.traits ~= nil and payload.traits[id] == true
end

local function has_effect(payload, id)
    return payload.effects ~= nil and payload.effects[id] == true
end

local function has_item(payload, id)
    return payload.items ~= nil and payload.items[id] == true
end

local MUTAGEN_EFFECTS = {
    "mutagen",
    "mutagen_beast",
    "mutagen_bird",
    "mutagen_cattle",
    "mutagen_cephalopod",
    "mutagen_chimera",
    "mutagen_elfa",
    "mutagen_feline",
    "mutagen_fish",
    "mutagen_insect",
    "mutagen_lizard",
    "mutagen_lupine",
    "mutagen_medical",
    "mutagen_plant",
    "mutagen_raptor",
    "mutagen_rat",
    "mutagen_chiropteran",
    "mutagen_slime",
    "mutagen_spider",
    "mutagen_gastropod",
    "mutagen_batrachian",
    "mutagen_troglobite",
    "mutagen_ursine",
    "mutagen_mouse",
    "mutagen_rabbit",
    "mutagen_crustacean",
    "mutagen_alpha",
}

local function has_any_effect(payload, ids)
    if payload.effects == nil then
        return false
    end
    for i = 1, #ids do
        if payload.effects[ids[i]] == true then
            return true
        end
    end
    return false
end

runtime.handler("end_screen_death_tombstone", function(payload)
    return payload.alive == false
end)

runtime.handler("end_screen_death_cross", function(payload)
    return payload.alive == false
        and (
            has_item(payload, "holybook_bible1")
            or has_item(payload, "holybook_bible2")
            or has_item(payload, "holybook_bible3")
        )
        and not (has_trait(payload, "CANNIBAL") and has_trait(payload, "PSYCHOPATH"))
end)

runtime.handler("end_screen_death_inverted_cross", function(payload)
    return payload.alive == false
        and (has_trait(payload, "CANNIBAL") or has_trait(payload, "PSYCHOPATH"))
end)

runtime.handler("end_screen_portal_storm_win", function(payload)
    return payload.alive == false and has_effect(payload, "a_winner_is_u")
end)

runtime.handler("end_screen_mycus_death", function(payload)
    return payload.alive == false and has_trait(payload, "THRESH_MYCUS")
end)

runtime.handler("end_screen_marloss_death", function(payload)
    return payload.alive == false
        and (
            has_trait(payload, "THRESH_MARLOSS")
            or has_trait(payload, "MARLOSS")
            or has_trait(payload, "MARLOSS_BLUE")
            or has_trait(payload, "MARLOSS_YELLOW")
        )
end)

runtime.handler("end_screen_has_mutagen_death", function(payload)
    return payload.alive == false
        and (
            has_any_effect(payload, MUTAGEN_EFFECTS)
            or has_item(payload, "iv_mutagen")
            or has_item(payload, "iv_mutagen_flavor")
        )
end)

runtime.handler("end_screen_medical_death", function(payload)
    return payload.alive == false and has_trait(payload, "THRESH_MEDICAL")
end)

runtime.handler("end_screen_lizard_death", function(payload)
    return payload.alive == false and has_trait(payload, "THRESH_LIZARD")
end)

runtime.handler("end_screen_bird_death", function(payload)
    return payload.alive == false and has_trait(payload, "THRESH_BIRD")
end)

runtime.handler("end_screen_botched_exodii_surgery", function(payload)
    return payload.alive == false and has_effect(payload, "a_turncoat_to_the_end")
end)

local function register_end_screens(entries)
    for _, spec in ipairs(entries) do
        local opts = {}
        for k, v in pairs(spec) do
            if k ~= "calls" then
                opts[k] = v
            end
        end
        local entry = content.EndScreen(opts)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

register_end_screens {
    {
        id = "death_tombstone",
        priority = 0,
        picture = "ascii_tombstone",
        last_words_label = "Last Words:",
        calls = {
            { "condition", "end_screen_death_tombstone" },
            { "info", 6, 8, "In memory of: <u_name>" },
            { "info", 13, 9, "Survived: <time_survived>" },
            { "info", 15, 10, "Kills: <total_kills>" },
        },
    },
    {
        id = "death_cross",
        priority = 100,
        picture = "ascii_rip_cross",
        last_words_label = "Last Words:",
        calls = {
            { "condition", "end_screen_death_cross" },
            { "info", 8, 8, "In memory of: <color_green><u_name></color>" },
            { "info", 15, 9, "Survived: <time_survived>" },
            { "info", 17, 10, "Kills: <total_kills>" },
        },
    },
    {
        id = "death_inverted_cross",
        priority = 100,
        picture = "ascii_rip_inverted_cross",
        last_words_label = "Last Words:",
        calls = {
            { "condition", "end_screen_death_inverted_cross" },
            { "info", 8, 14, "In memory of: <color_green><u_name></color>" },
            { "info", 15, 15, "Survived: <time_survived>" },
            { "info", 17, 16, "Kills: <total_kills>" },
        },
    },
    {
        id = "portal_storm_win",
        priority = 200,
        picture = "ascii_portal_storm_win",
        calls = {
            { "condition", "end_screen_portal_storm_win" },
            { "info", 6, 6, "You <color_pink>won</color>" },
            { "info", 8, 7, "<u_name>..." },
            { "info", 4, 10, "...<u_name>, who's that?" },
            { "info", 15, 11, "Not your problem anymore." },
            { "info", 9, 15, "What a <color_pink>success</color>." },
            { "info", 4, 21, "Something struggled for: <time_survived>" },
        },
    },
    {
        id = "mycus_death",
        priority = 150,
        picture = "ascii_mycus_death",
        last_words_label = "Last Words:",
        calls = {
            { "condition", "end_screen_mycus_death" },
            { "info", 1, 2, "...<u_name>, do you feel complete?" },
            { "info", 3, 4, "Of course you do." },
            { "info", 4, 5, "It was <color_pink>beautiful</color>." },
            { "info", 5, 6, "You spread joy for: <time_survived>" },
        },
    },
    {
        id = "marloss_death",
        priority = 140,
        picture = "ascii_marloss_death",
        last_words_label = "Last Words:",
        calls = {
            { "condition", "end_screen_marloss_death" },
            { "info", 1, 2, "...<u_name>, do you feel incomplete?" },
            { "info", 2, 3, "Of course you do." },
            { "info", 3, 4, "what a <color_red>waste</color>." },
            { "info", 4, 5, "You wandered for: <time_survived>" },
        },
    },
    {
        id = "has_mutagen_death",
        priority = 110,
        picture = "ascii_has_mutagen_death",
        last_words_label = "Last Words:",
        calls = {
            { "condition", "end_screen_has_mutagen_death" },
            { "info", 10, 10, "Subject: <color_green><u_name></color>" },
            { "info", 15, 11, "Survived: <time_survived>" },
            { "info", 17, 13, "Kills: <total_kills>" },
        },
    },
    {
        id = "medical_death",
        priority = 150,
        picture = "ascii_thresh_medical_death",
        last_words_label = "Last Words:",
        calls = {
            { "condition", "end_screen_medical_death" },
            { "info", 1, 1, "Patient: <color_blue><u_name></color>" },
            { "info", 28, 4, "Survived: <time_survived>" },
            { "info", 5, 14, "Kills: <total_kills>" },
        },
    },
    {
        id = "lizard_death",
        priority = 150,
        picture = "ascii_thresh_lizard_death",
        last_words_label = "Last Words:",
        calls = {
            { "condition", "end_screen_lizard_death" },
            { "info", 1, 1, "In memory of: <color_green><u_name></color>" },
            { "info", 3, 2, "Survived: <time_survived>" },
            { "info", 5, 3, "Kills: <total_kills>" },
        },
    },
    {
        id = "bird_death",
        priority = 150,
        picture = "ascii_thresh_bird_death",
        last_words_label = "Last Words:",
        calls = {
            { "condition", "end_screen_bird_death" },
            { "info", 1, 1, "In memory of: <color_light_blue><u_name></color>" },
            { "info", 3, 2, "Survived: <time_survived>" },
            { "info", 5, 3, "Kills: <total_kills>" },
        },
    },
    {
        id = "botched_exodii_surgery",
        priority = 200,
        picture = "ascii_tombstone",
        last_words_label = "Last Words:",
        calls = {
            { "condition", "end_screen_botched_exodii_surgery" },
            { "info", 6, 6, "In memory of: <u_name>" },
            { "info", 6, 7, "Survived: <time_survived>" },
            { "info", 6, 8, "Kills: <total_kills>" },
            { "info", 7, 10, "When the birds and the beasts" },
            { "info", 7, 11, "had made peace," },
            { "info", 7, 12, "the fraud appeared" },
            { "info", 7, 13, "to both kinds;" },
            { "info", 7, 14, "therefore," },
            { "info", 8, 15, "condemned," },
            { "info", 9, 16, "he fled from both," },
            { "info", 10, 17, "and from that time on" },
            { "info", 11, 18, "flew only at night." },
        },
    },
}
