-- Domain EOC handlers: aftershock_exoplanet / eoc_missions_encounters
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_return_to_partyleader_do

    COND["EOC_AFS_UPGRADE_ESPERS_ON_GAME_START"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "ESPER") == 1) and (H.var_num(H.u(ctx), "afs_esper_heritage_updated") ~= 1)
    end

    EOC["EOC_AFS_UPGRADE_ESPERS_ON_GAME_START"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "ESPER") == 1) and (H.var_num(H.u(ctx), "afs_esper_heritage_updated") ~= 1) then
        H.set_var("actor", H.u(ctx), ctx, "afs_esper_heritage_updated", 1)
        return true
    end
    return false
    end

    COND["EOC_AFS_UPGRADE_ESPERS_ON_LOAD"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "ESPER") == 1) and (not (H.char_has_any_trait(H.u(ctx), { "ESPER_ADVANCEMENT_OKAY", "ESPER_STARTER_ADVANCEMENT_OKAY" }))) and (H.var_num(H.u(ctx), "afs_esper_heritage_updated") ~= 1)
    end

    EOC["EOC_AFS_UPGRADE_ESPERS_ON_LOAD"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "ESPER") == 1) and (not (H.char_has_any_trait(H.u(ctx), { "ESPER_ADVANCEMENT_OKAY", "ESPER_STARTER_ADVANCEMENT_OKAY" }))) and (H.var_num(H.u(ctx), "afs_esper_heritage_updated") ~= 1) then
        H.grant_mutation(H.u(ctx), "ESPER_STARTER_ADVANCEMENT_OKAY")
        H.set_var("actor", H.u(ctx), ctx, "afs_esper_heritage_updated", 1)
        return true
    end
    return false
    end

    EOC["EOC_BALTHAZAR_CHECK_PROGRESS"] = function(ctx)
    return true
    end

    EOC["EOC_COMPUTER_GENERIC_SALVAGE_FAIL"] = function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("The computer shuts down for a final time.")))
    H.transform_pos_radius(H.creature_pos(H.u(ctx)), 1, "afs_computer_off")
    return true
    end

    COND["EOC_CONDITION_CAN_DATA_SALVAGE"] = function(ctx)
        return ((H.has_software(H.u(ctx), "software_archiving", 5, "afs_wrist_computer")) or (H.has_software(H.u(ctx), "software_archiving", 5, "afs_bio_deck_jack")) or (H.has_software(H.u(ctx), "software_archiving", 5, "afs_wrist_computer"))) == true
    end

    EOC["EOC_CONDITION_CAN_DATA_SALVAGE"] = function(ctx)
    if (H.has_software(H.u(ctx), "software_archiving", 5, "afs_wrist_computer")) or (H.has_software(H.u(ctx), "software_archiving", 5, "afs_bio_deck_jack")) or (H.has_software(H.u(ctx), "software_archiving", 5, "afs_wrist_computer")) then
        return true
    end
    return false
    end

    COND["EOC_DATA_SALVAGE"] = function(ctx)
        return (H.var_exists('context', nil, ctx, "data_type")) == true
    end

    EOC["EOC_DATA_SALVAGE"] = function(ctx)
    if H.var_exists('context', nil, ctx, "data_type") then
        H.set_var("global", nil, ctx, "computer_salvageable", (H.global_var_num("computer_salvageable")) - (1))
        services.messages.add(ctx:expand_text(services.translate("Data salvaged from the drive has been copied to your inventory.")), "neutral")
        if (H.var_str("context", nil, ctx, "data_type", "")) == "generic_ruin" then
            H.eoc_spawn_item(H.u(ctx), "generated_ruin_data", 1, true, true, nil)
        end
        return true
    end
    return false
    end

    EOC["EOC_GENERIC_SALVAGE_COMPUTER"] = function(ctx)
    if H.npc(ctx) then services.npcs.open_dialogue(H.npc(ctx), H.u(ctx)) end
    return true
    end

    EOC["EOC_QUARTERMASTER_DID_NOT_PAY_BRIBE"] = function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "player_can_trade", "no")
    return true
    end

    EOC["EOC_UICA_VEHICLE_BUY"] = function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "player_has_bought_car", "yes")
    H.run_mapgen_update(H.creature_pos(H.u(ctx)), { "afs_shuttlepad_salvors_garage_open_and_remove_lynx", "afs_shuttlepad_salvors_garage_place_lynx" }, "afs_shuttlepad_salvors_a1_1")
    return true
    end

    eoc_return_to_partyleader_do = function(ctx)
    H.run_eoc("follow", ctx)
    H.set_var("global", nil, ctx, "afs_leadership_act", 0)
    H.run_eoc("take_control", ctx)
    return true
    end
    EOC["_EOC_return_to_partyleader_do"] = eoc_return_to_partyleader_do

    EOC["EOC_return_to_partyleader"] = function(ctx)
    eoc_return_to_partyleader_do(H.sub_ctx(ctx, nil, services.characters.avatar(), (services.characters.by_id(math.floor(H.global_var_num("party_leader_id") or 0)).value)))
    return true
    end

end
