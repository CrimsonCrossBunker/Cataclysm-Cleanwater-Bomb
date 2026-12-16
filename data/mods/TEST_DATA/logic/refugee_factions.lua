local hooks = require("ccb_hooks")

-- Override dda's game_avatar_new succession mission init in test_data worlds (mirrors TEST_DATA/missions.json on master).
hooks.override("dda:refugee_factions.faction_succession_change_reinit", {
    run = function()
        return true
    end,
})
