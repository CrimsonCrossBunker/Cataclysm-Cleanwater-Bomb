local ccb = require("ccb")
local hooks = require("ccb_hooks")
local content = ccb.content
local state = require("raid_state")
local difficulty = require("raid_services")

hooks.define {
    id = "skyisland:island_start.on_start",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        if p.actor.subtype ~= "avatar" then return false end
        hooks.schedule(1, "skyisland:island_start.start_due", { actor = p.actor })
        return true
    end,
}

ccb.runtime.handler("sky_island_start", function(payload)
    return hooks.call("skyisland:island_start.on_start", { actor = payload.character })
end)

hooks.define {
    id = "skyisland:island_start.start_due",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        if character.subtype ~= "avatar" then return false end
        state.message(character, ccb.services.translate("Welcome to Sky Islands.\n\nSpeak to the Heart of the Island to get your bearings, accept missions, manage upgrades, change your difficulty settings, and more."), "neutral", true)
        state.set("OM_HQ_origin", state.position(character))
        difficulty.defaults(character)
        state.set("currentpulselength", state.number("sicknessintervals"))
        for _, setting in ipairs {
            { "timeawayfromhome", 0 },
            { "raidstotal", 0 },
            { "raidswon", 0 },
            { "raidslost", 0 },
            { "islandrank", 0 },
            { "missionswon", 0 },
            { "slaughterswon", 0 },
            { "hardmissions", 0 },
            { "hardermissions", 0 },
            { "hardestmissions", 0 },
            { "scoutingdistancetargets", 0 },
            { "scoutingdistancelanding", 0 },
            { "missiondistancemax", 30 },
            { "missiondistancemin", 5 },
            { "exfildistancemax", 35 },
            { "exfildistancemin", 10 },
            { "invistime", 60 },
            { "bonusexits", 0 },
            { "versionupdate", 1 },
            { "slaughterunlocked", 0 },
            { "bonusmissions", 0 },
            { "bonuspulses", 0 },
            { "longerraids", 0 },
            { "basementsunlocked", 0 },
            { "roofsunlocked", 0 },
            { "labsunlocked", 0 },
            { "goingtolabs", 0 },
            { "skyisland_build_base", 0 },
            { "skyisland_build_bigroom", 0 },
            { "skyisland_warped_harness_upgrade", 0 },
        } do
            state.set(setting[1], setting[2])
        end
        return true
    end,
}

ccb.runtime.handler("sky_island_start_due", function(payload)
    return hooks.call("skyisland:island_start.start_due", { actor = payload.character })
end)

local location = content.StartLocation { id = "sloc_skyisland", name = ccb.content.text("Sky Island") }
location:terrain("sky_island_core")
content.add(location)

content.add(content.Scenario {
    id = "scenario_warper",
    name = ccb.content.text("Warper", "scenario_male"),
    female_name = ccb.content.text("Warper", "scenario_female"),
    description = ccb.content.text("As if the world ending wasn't enough, it seems some kind of extradimensional powers that be have taken an interest in you.  You have been placed on a floating island high above the Earth, safe but isolated.  Only by using the reality-bending powers of warp technology can you visit the world below in brief, randomly-targeted excursions.  Venture down, gather supplies, and return with only what you can carry to upgrade your home base and your stash over time.  The powers of the warp make you unable to ever truly die, so on failing such an expedition, you will simply lose all items and equipment you were carrying and be swiftly returned home at low health.", "scen_desc_male"),
    female_description = ccb.content.text("As if the world ending wasn't enough, it seems some kind of extradimensional powers that be have taken an interest in you.  You have been placed on a floating island high above the Earth, safe but isolated.  Only by using the reality-bending powers of warp technology can you visit the world below in brief, randomly-targeted excursions.  Venture down, gather supplies, and return with only what you can carry to upgrade your home base and your stash over time.  The powers of the warp make you unable to ever truly die, so on failing such an expedition, you will simply lose all items and equipment you were carrying and be swiftly returned home at low health.", "scen_desc_female"),
    start_name = ccb.content.text("Warper", "start_name"),
    points = 0, locations = { "sloc_skyisland" },
    flags = { "LONE_START", "CHALLENGE" },
    on_start = "sky_island_start",
})

if content.is_mod_active("xedra_evolved") then
    require("mod_interactions.xedra_evolved.scenarios")
end
content.replace(content.Blacklist { kind = "scenario", whitelist = true }:entry("scenario_warper"))
