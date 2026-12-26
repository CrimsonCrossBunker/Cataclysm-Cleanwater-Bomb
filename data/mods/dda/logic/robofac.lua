-- RoboFac item activation and Balthazar radio hooks migrated from eoc_items.lua.

local hooks = require("ccb_hooks")
local H = require("logic.shared.items_factions_helpers")

local ROBOFAC_ITEM_PARAMS = {
    actor = "creature?",
    target_item = "item?",
    item = "item?",
}

local function transform_with_msg(p, target_item_id, msg_text)
    local actor = H.resolve_actor(p)
    local item_handle = H.resolve_item(p)
    H.transform_item(item_handle, target_item_id, { active = true })
    H.msg(msg_text, "neutral", actor, item_handle)
    return true
end

local function has_lens_interface(actor)
    return H.has_bionic(actor, "bio_robofac_xmlens")
        and H.has_worn_flag(actor, "BLIND")
        and H.has_worn_flag(actor, "DEAF")
end

local LENS_OK_MSG = {
    msg = "You flick on your LENS system.\n\"HELLO CEP#03\".\nVisual systems:   ONLINE.\nRadio systems:    ONLINE.\nTargeting HUD:    ONLINE.",
}
local LENS_PAT_OK_MSG = {
    msg = "You flick on your LENS system.\n\"HELLO CEP#03\".\nVisual systems:   ONLINE.\nRadio systems:    ONLINE.\nPat's Frequency:  ONLINE.\nTargeting HUD:    ONLINE.",
}

hooks.define {
    id = "dda:robofac.activate_robofac_lens_helmet",
    kind = "action",
    params = ROBOFAC_ITEM_PARAMS,
    run = function(p)
        local actor = H.resolve_actor(p)
        if has_lens_interface(actor) then
            return transform_with_msg(p, "robofac_lens_helmet_on", LENS_OK_MSG.msg)
        end
        H.msg("ERROR: NO LENS SYSTEM DETECTED", "neutral", actor, H.resolve_item(p))
        return false
    end,
}

hooks.define {
    id = "dda:robofac.activate_robofac_lens_helmet_pat",
    kind = "action",
    params = ROBOFAC_ITEM_PARAMS,
    run = function(p)
        local actor = H.resolve_actor(p)
        if has_lens_interface(actor) then
            return transform_with_msg(p, "robofac_lens_helmet_pat_on", LENS_PAT_OK_MSG.msg)
        end
        H.msg("ERROR: NO LENS SYSTEM DETECTED", "neutral", actor, H.resolve_item(p))
        return false
    end,
}

hooks.define {
    id = "dda:robofac.activate_robofac_arm",
    kind = "action",
    params = ROBOFAC_ITEM_PARAMS,
    run = function(p)
        local actor = H.resolve_actor(p)
        if H.has_bionic(actor, "bio_robofac_xmarm") then
            return transform_with_msg(p, "integrated_bio_robofac_xmarm_on", ({ msg = "You activate your Hub 01 XM-ARM system." }).msg)
        end
        H.msg("ERROR: NO XM-ARM INTERFACE DETECTED", "neutral", actor, H.resolve_item(p))
        return false
    end,
}

hooks.define {
    id = "dda:robofac.activate_robofac_back",
    kind = "action",
    params = ROBOFAC_ITEM_PARAMS,
    run = function(p)
        local actor = H.resolve_actor(p)
        local item_handle = H.resolve_item(p)
        local has_back = H.has_bionic(actor, "bio_robofac_xmback")
        local has_arm = H.has_worn_flag(actor, "ROBOFAC_ARM")
        local has_leg = H.has_worn_flag(actor, "ROBOFAC_LEG")
        if has_back and has_arm and has_leg then
            return transform_with_msg(p, "integrated_bio_robofac_xmback_on", ({ msg = "You activate your Hub 01 XM-BACK system." }).msg)
        end
        if not has_back then
            H.msg("ERROR: NO XM-BACK INTERFACE DETECTED", "neutral", actor, item_handle)
        end
        if not has_arm then
            H.msg("ERROR: NO ARM EXOSKELETON EQUIPPED", "neutral", actor, item_handle)
        end
        if not has_leg then
            H.msg("ERROR: NO LEG EXOSKELETON EQUIPPED", "neutral", actor, item_handle)
        end
        return false
    end,
}

hooks.define {
    id = "dda:robofac.activate_robofac_leg",
    kind = "action",
    params = ROBOFAC_ITEM_PARAMS,
    run = function(p)
        local actor = H.resolve_actor(p)
        if H.has_bionic(actor, "bio_robofac_xmleg") then
            return transform_with_msg(p, "integrated_bio_robofac_xmleg_on", ({ msg = "You activate your Hub 01 XM-LEG system." }).msg)
        end
        H.msg("ERROR: NO XM-LEG INTERFACE DETECTED", "neutral", actor, H.resolve_item(p))
        return false
    end,
}

local function can_balthazar_radio_false(p)
    local actor = H.resolve_actor(p)
    return actor ~= nil and H.has_mission(actor, "MISSION_FIND_BALTHAZAR_BUNKER")
end

hooks.define {
    id = "dda:robofac.balthazar_radio_false",
    kind = "action",
    params = ROBOFAC_ITEM_PARAMS,
    when = can_balthazar_radio_false,
    run = function(p)
        if not can_balthazar_radio_false(p) then
            return false
        end
        H.notice("You turn the radio on.\n\nJust static.", H.resolve_actor(p), H.resolve_item(p))
        return true
    end,
}

local function can_balthazar_radio_true(p)
    local actor = H.resolve_actor(p)
    return actor ~= nil and not H.has_mission(actor, "MISSION_FIND_BALTHAZAR_BUNKER")
end

hooks.define {
    id = "dda:robofac.balthazar_radio_true",
    kind = "action",
    params = ROBOFAC_ITEM_PARAMS,
    when = can_balthazar_radio_true,
    run = function(p)
        if not can_balthazar_radio_true(p) then
            return false
        end
        local actor = H.resolve_actor(p)
        local item_handle = H.resolve_item(p)
        if H.global_num("balthazar_power") < 50 then
            H.notice(
                "You turn on the radio.  You hear a broadcast:\n\"If anyone can hear, I'm stuck in a bunker and need help.  I'm also transmitting my coordinates.  This message will repeat.\"\nYou note down the coordinates.",
                actor, item_handle
            )
        else
            H.notice(
                "You turn on the radio.  You hear a broadcast:\n\"If anyone who is listening to this broadcast is willing to do work for weapons, head to the transmitted coordinates.  This message will repeat.\"\nYou write down the coordinates.",
                actor, item_handle
            )
        end
        H.assign_mission(actor, "MISSION_FIND_BALTHAZAR_BUNKER")
        return true
    end,
}
