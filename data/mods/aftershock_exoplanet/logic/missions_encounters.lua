--- Mission, encounter, salvage computer, and faction helper hooks for Aftershock: Exoplanet.
local ccb = require("ccb")
local services = ccb.services
local hooks = require("ccb_hooks")
local H = require("logic.shared.helpers")

local function needs_esper_start_upgrade(p)
    return H.has_trait(p.actor, "ESPER") and H.var_num(p.actor, "afs_esper_heritage_updated") ~= 1
end

local function needs_esper_load_upgrade(p)
    return H.has_trait(p.actor, "ESPER")
        and not H.has_any_trait(p.actor, { "ESPER_ADVANCEMENT_OKAY", "ESPER_STARTER_ADVANCEMENT_OKAY" })
        and H.var_num(p.actor, "afs_esper_heritage_updated") ~= 1
end

hooks.define {
    id = "aftershock_exoplanet:missions_encounters.afs_upgrade_espers_on_game_start",
    kind = "action",
    params = {
        actor = "creature?",
    },
    when = needs_esper_start_upgrade,
    run = function(p)
        if not needs_esper_start_upgrade(p) then
            return false
        end
        H.set_var(p.actor, "afs_esper_heritage_updated", 1)
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:missions_encounters.afs_upgrade_espers_on_load",
    kind = "action",
    params = {
        actor = "creature?",
    },
    when = needs_esper_load_upgrade,
    run = function(p)
        if not needs_esper_load_upgrade(p) then
            return false
        end
        H.grant_mutation(p.actor, "ESPER_STARTER_ADVANCEMENT_OKAY")
        H.set_var(p.actor, "afs_esper_heritage_updated", 1)
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:missions_encounters.computer_generic_salvage_fail",
    kind = "action",
    params = {
        actor = "creature?",
        target = "creature?",
    },
    run = function(p)
        H.notice(H.tr("The computer shuts down for a final time."))
        H.transform_pos_radius(H.creature_pos(p.actor), 1, "afs_computer_off")
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:missions_encounters.can_data_salvage",
    kind = "query",
    params = {
        actor = "creature?",
    },
    run = function(p)
        return H.has_software(p.actor, "software_archiving", 5, "afs_wrist_computer")
            or H.has_software(p.actor, "software_archiving", 5, "afs_bio_deck_jack")
    end,
}

local function has_data_type(p)
    return p.data_type ~= nil
end

hooks.define {
    id = "aftershock_exoplanet:missions_encounters.data_salvage",
    kind = "action",
    params = {
        actor = "creature?",
        data_type = "any?",
        target = "creature?",
    },
    when = has_data_type,
    run = function(p)
        if not has_data_type(p) then
            return false
        end
        H.adjust_global_num("computer_salvageable", -1, "+=")
        H.msg(H.tr("Data salvaged from the drive has been copied to your inventory."), "neutral")
        if p.data_type == "generic_ruin" then
            H.spawn_item(p.actor, "generated_ruin_data", 1, true, true, nil)
        end
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:missions_encounters.generic_salvage_computer",
    kind = "action",
    params = {
        actor = "creature?",
        target = "creature?",
    },
    run = function(p)
        if p.target then
            services.npcs.open_dialogue(p.target, p.actor)
        end
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:missions_encounters.quartermaster_did_not_pay_bribe",
    kind = "action",
    params = {
        actor = "creature?",
        target = "creature?",
    },
    run = function(p)
        local npc = p.target or p.actor
        H.set_var(npc, "player_can_trade", "no")
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:missions_encounters.uica_vehicle_buy",
    kind = "action",
    params = {
        actor = "creature?",
        target = "creature?",
    },
    run = function(p)
        local npc = p.target or p.actor
        H.set_var(npc, "player_has_bought_car", "yes")
        H.run_mapgen_update(
            H.creature_pos(p.actor),
            { "afs_shuttlepad_salvors_garage_open_and_remove_lynx", "afs_shuttlepad_salvors_garage_place_lynx" },
            "afs_shuttlepad_salvors_a1_1"
        )
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:missions_encounters.return_to_partyleader_do",
    kind = "action",
    params = {
        actor = "creature?",
        target = "creature?",
    },
    run = function(p)
        local target = p and p.target or nil
        local snap = target and H.char_snap(target) or nil
        local is_npc = snap and snap.npc == true
        if is_npc then
            local leader = (p and p.actor) or (services.characters and services.characters.avatar())
            if leader then
                services.npcs.follow(target, leader)
            end
        end
        H.set_global("afs_leadership_act", 0)
        if is_npc then
            local avatar = (services.characters and services.characters.avatar()) or (p and p.actor)
            if avatar then
                services.npcs.take_control(target, avatar)
            end
        end
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:missions_encounters.return_to_partyleader",
    kind = "action",
    params = {
        actor = "creature?",
    },
    run = function(_)
        local leader_res = services.characters.by_id(math.floor(H.global_num("party_leader_id", 0)))
        local leader = leader_res.ok and leader_res.value or nil
        return hooks.call("aftershock_exoplanet:missions_encounters.return_to_partyleader_do", {
            actor = services.characters.avatar(),
            target = leader,
        })
    end,
}
