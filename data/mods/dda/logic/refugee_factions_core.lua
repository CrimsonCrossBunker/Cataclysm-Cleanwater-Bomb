-- Core refugee/faction hooks: assassins, traders, Godco, succession, beggar, guards, and NPC control.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services
local H = require("logic.shared.items_factions_helpers")

local ACTOR_PARAM = { actor = "creature?" }
local ACTOR_TARGET_PARAM = { actor = "creature?", target = "creature?" }
local ITEM_OR_ACTOR_PARAMS = { actor = "creature?", target = "creature?", target_item = "item?", item = "item?" }

local ASSASSIN_SAFE_ZONES = {
    { "godco_enter", 8 }, { "evac_center_18", 4 }, { "pagan_cult_enter", 4 },
    { "lumbermill_0_0_ocu", 4 }, { "smallscrapyard_ocu", 4 },
}

local ASSASSIN_SPECS = {
    { id = "dda:refugee_factions.bandit_assassin", faction = "hells_raiders", min_likes = -60, max_likes = -40, var = "bandit_assassins_sent", max_sent = 10, min_days = 9, tpl = "hells_raiders_assassin", count = 1 },
    { id = "dda:refugee_factions.bandit_assassin_2", faction = "hells_raiders", min_likes = -90, max_likes = -60, var = "bandit_assassins_sent", max_sent = 10, min_days = 15, tpl = "hells_raiders_assassin", count = 2 },
    { id = "dda:refugee_factions.bandit_assassin_3", faction = "hells_raiders", max_likes = -90, var = "bandit_assassins_sent", max_sent = 10, min_days = 21, tpl = "hells_raiders_assassin", count = 3 },
    { id = "dda:refugee_factions.old_guard_assassin", faction = "old_guard", max_likes = -45, var = "government_assassins_sent", max_sent = 6, min_days = 9, tpl = "old_guard_assassin", count = 2 },
}

local function can_send_assassin(actor, spec)
    local likes = H.faction_rep(spec.faction, "likes")
    if likes >= spec.max_likes or (spec.min_likes and likes <= spec.min_likes) then return false end
    if H.var_num(actor, spec.var) > spec.max_sent or H.days_since_cataclysm() < spec.min_days then return false end
    if H.weather_id() == "portal_storm" then return false end
    for i = 1, #ASSASSIN_SAFE_ZONES do
        local z = ASSASSIN_SAFE_ZONES[i]
        if H.near_om_loc(actor, z[1], z[2]) then return false end
    end
    return true
end

for i = 1, #ASSASSIN_SPECS do
    local spec = ASSASSIN_SPECS[i]
    hooks.define {
        id = spec.id, kind = "action", params = ACTOR_PARAM,
        when = function(p) return can_send_assassin(H.resolve_actor(p), spec) end,
        run = function(p)
            local actor = H.resolve_actor(p)
            if not can_send_assassin(actor, spec) then return false end
            for _ = 1, spec.count do
                H.spawn_npc(actor, spec.tpl, { min_radius = 15, max_radius = 25 }, nil)
            end
            H.set_var(actor, spec.var, H.var_num(actor, spec.var) + spec.count)
            return true
        end,
    }
end

local BRIBE_DEBT_VARS = {
    { id = "dda:refugee_factions.bribe_150_false_effect", var = "general_trade_u_owe_150" },
    { id = "dda:refugee_factions.bribe_20_false_effect", var = "general_trade_u_owe_20" },
    { id = "dda:refugee_factions.bribe_50_false_effect", var = "general_trade_u_owe_50" },
}

for i = 1, #BRIBE_DEBT_VARS do
    local spec = BRIBE_DEBT_VARS[i]
    hooks.define {
        id = spec.id, kind = "action", params = ACTOR_TARGET_PARAM,
        run = function(p)
            local actor, npc = H.resolve_actor(p), H.resolve_target(p)
            H.set_var(npc, spec.var, "yes")
            H.emit_sound_at(H.creature_pos(npc), 2, "speech", H.expand_text("Come back later when you have the money, then we'll talk.", actor, npc), false)
            return true
        end,
    }
end

hooks.define {
    id = "dda:refugee_factions.bribe_later_true_effect", kind = "action", params = ACTOR_TARGET_PARAM,
    run = function(p)
        local actor, npc = H.resolve_actor(p), H.resolve_target(p)
        H.set_var(npc, "general_trade_u_owe_20", nil)
        H.set_var(npc, "general_trade_u_owe_50", nil)
        H.set_var(npc, "general_trade_u_owe_150", nil)
        H.emit_sound_at(H.creature_pos(npc), 1, "speech", H.expand_text("A pleasure doin' business with you.", actor, npc), false)
        return true
    end,
}

local CHEMIST_BUY_SPECS = {
    { id = "dda:refugee_factions.buy_antibio_true_effect", eff = "chemist_waiting_for_antibiotics", turns = 345600 },
    { id = "dda:refugee_factions.buy_antifung_true_effect", eff = "chemist_waiting_for_antifungal", turns = 345600 },
    { id = "dda:refugee_factions.buy_blackpowder_true_effect", eff = "chemist_waiting_for_chem_black_powder", turns = 259200 },
    { id = "dda:refugee_factions.buy_disinfect_true_effect", eff = "chemist_waiting_for_disinfectant", turns = 43200 },
    { id = "dda:refugee_factions.buy_napalm_true_effect", eff = "chemist_waiting_for_napalm", turns = 259200 },
    { id = "dda:refugee_factions.buy_powderfung_true_effect", eff = "chemist_waiting_for_fungicide", turns = 28800 },
    { id = "dda:refugee_factions.buy_sprayfung_true_effect", eff = "chemist_waiting_for_gas_fungicide", turns = 28800 },
}

for i = 1, #CHEMIST_BUY_SPECS do
    local spec = CHEMIST_BUY_SPECS[i]
    hooks.define {
        id = spec.id, kind = "action", params = ACTOR_TARGET_PARAM,
        run = function(p)
            local npc = H.resolve_target(p)
            H.add_effect(npc, spec.eff, spec.turns)
            H.add_effect(npc, "currently_busy", spec.turns)
            return true
        end,
    }
end

hooks.define {
    id = "dda:refugee_factions.faction_succession_change_reinit", kind = "action", params = ACTOR_PARAM,
    run = function(p)
        local actor = H.resolve_actor(p)
        H.abandon_mission(actor, "MISSION_CAMP_LEADERSHIP_CHANGE")
        H.assign_mission(actor, "MISSION_CAMP_LEADERSHIP_CHANGE")
        return true
    end,
}
hooks.define {
    id = "dda:refugee_factions.faction_succession_cooldown", kind = "action", params = ACTOR_PARAM,
    run = function(_p) H.set_global("time_between_succession", 259200); return true end,
}
hooks.define {
    id = "dda:refugee_factions.faction_succession_cooldown_gamebegin_check", kind = "action", params = ACTOR_PARAM,
    run = function(p) hooks.call("dda:refugee_factions.faction_succession_cooldown", { actor = H.resolve_actor(p) }); return true end,
}

local function can_faction_succession_immediate(p)
    local actor = H.resolve_actor(p, false)
    if not (actor and H.is_avatar(actor)) then return false end
    local last = H.var_num_opt(actor, "timer_time_of_last_succession")
    if last == nil or H.time_since(last, 1) >= H.global_num("time_between_succession") then return false end
    return H.entity_hp(actor, "torso", false) ~= 0 and H.entity_hp(actor, "head", false) ~= 0
end

hooks.define {
    id = "dda:refugee_factions.faction_succession_immediate", kind = "action", params = ACTOR_PARAM,
    when = can_faction_succession_immediate,
    run = function(p)
        if not can_faction_succession_immediate(p) then return false end
        local actor = H.resolve_actor(p, false)
        H.abandon_mission(actor, "MISSION_CAMP_LEADERSHIP_CHANGE")
        H.msg("You've been badly wounded.  It might be better to rest for a while and let someone else scavenge.  (Changing characters is now available at any camp board.)", "mixed", actor)
        H.set_var(actor, "timer_time_of_last_succession", H.var_num(actor, "timer_time_of_last_succession") - H.global_num("time_between_succession"))
        return true
    end,
}

hooks.define {
    id = "dda:refugee_factions.camp_rumor_spread", kind = "action",
    params = { actor = "creature?", camp_name = "any?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        local camp_name = p and p.camp_name and tostring(p.camp_name) or ""
        H.msg("Rumors of your takeover of <context_val:camp_name> have begun to spread…", "mixed", actor, nil, { camp_name = camp_name })
        return true
    end,
}

local function can_took_over_camp_notice(p)
    return type(p) == "table" and p.old_owner ~= nil and p.new_owner ~= nil and p.camp_name ~= nil and p.was_violent ~= nil
end

hooks.define {
    id = "dda:refugee_factions.took_over_camp_notice", kind = "action",
    params = { actor = "creature?", old_owner = "any?", new_owner = "any?", camp_name = "any?", was_violent = "any?" },
    when = can_took_over_camp_notice,
    run = function(p)
        if not can_took_over_camp_notice(p) then return false end
        local actor, camp_name = H.resolve_actor(p), tostring(p.camp_name)
        if tostring(p.new_owner) == "your_followers" then
            hooks.schedule(H.rand_int(604800, 1209600), "dda:refugee_factions.camp_rumor_spread", { actor = actor, camp_name = camp_name }, { scope = "character", actor = actor })
        else
            local owned = services.camps and services.camps.has_player_owned_camp()
            if owned and owned.value == true then
                H.notice("While you've been out of contact with the powers of <context_val:camp_name> it's been taken over by its enemies.", actor, nil, { camp_name = camp_name })
            end
        end
        return true
    end,
}

local BEGGAR_PARAMS = { actor = "creature?", target = "creature?", target_item = "item?" }

hooks.define {
    id = "dda:refugee_factions.gave_beggar_cannibal_proof", kind = "action", params = BEGGAR_PARAMS,
    run = function(p)
        local actor, npc = H.resolve_actor(p), H.resolve_target(p)
        H.adjust_faction_rep("free_merchants", "likes", -100, "=")
        H.adjust_faction_rep("lobby_beggars", "likes", -100, "=")
        if npc then H.npc_mood_write(npc, "anger", 100, "="); H.npc_mood_write(npc, "trust", -100, "=") end
        H.notice("They know what you've done.", actor, npc)
        return true
    end,
}

hooks.define {
    id = "dda:refugee_factions.gave_beggar_food", kind = "action", params = BEGGAR_PARAMS,
    run = function(p)
        local actor, npc = H.resolve_actor(p), H.resolve_target(p)
        H.add_effect(npc, "beggar_has_eaten", 3600)
        local mood_target = (npc and H.npc_snap(npc)) and npc or ((actor and H.npc_snap(actor)) and actor or nil)
        if mood_target then
            H.npc_mood_write(mood_target, "trust", 1, "+=")
            H.npc_mood_write(mood_target, "value", 1, "+=")
            H.npc_mood_write(mood_target, "fear", -1, "+=")
            H.npc_mood_write(mood_target, "anger", -1, "+=")
        end
        return true
    end,
}

hooks.define {
    id = "dda:refugee_factions.beggar_test_if_food_cannibal", kind = "action", params = ACTOR_TARGET_PARAM,
    run = function(p)
        local actor, npc = H.resolve_actor(p), H.resolve_target(p)
        H.run_inv_items(npc, {
            mode = "random",
            filter = function(item) return H.vitamin(item, "human_flesh_vitamin") >= 1 end,
            on_item = function(item) hooks.call("dda:refugee_factions.gave_beggar_cannibal_proof", { actor = actor, target = npc, target_item = item }) end,
            on_empty = function() hooks.call("dda:refugee_factions.gave_beggar_food", { actor = actor, target = npc }) end,
        })
        return true
    end,
}

local function can_eddie_canning_mission(p)
    local npc = H.resolve_target(p)
    return H.global_num("godco_has_canningpots") == 1 and H.var_str(npc, "dialogue_missions_got_mission", "") ~= "yes"
end

hooks.define {
    id = "dda:refugee_factions.godco_eddie_canning_mission_add", kind = "action", params = ACTOR_TARGET_PARAM,
    when = can_eddie_canning_mission,
    run = function(p)
        if not can_eddie_canning_mission(p) then return false end
        local npc = H.resolve_target(p)
        local mg = H.safe_id("mission", "MISSION_GODCO_FOOD_GUARD_CANNING_STARTUP")
        if npc and mg then services.npcs.missions.offer(npc, mg) end
        H.set_var(npc, "dialogue_missions_got_mission", "yes")
        return true
    end,
}

local GODCO_MUTANT_THRESHS = {
    "THRESH_LIZARD", "THRESH_GASTROPOD", "THRESH_BIRD", "THRESH_FISH", "THRESH_BEAST", "THRESH_FELINE", "THRESH_LUPINE", "THRESH_URSINE", "THRESH_CATTLE",
    "THRESH_INSECT", "THRESH_PLANT", "THRESH_SLIME", "THRESH_TROGLOBITE", "THRESH_CEPHALOPOD", "THRESH_SPIDER", "THRESH_RAT", "THRESH_ELFA", "THRESH_CHIMERA",
    "THRESH_RAPTOR", "THRESH_BATRACHIAN", "THRESH_MOUSE", "THRESH_MARLOSS", "THRESH_MYCUS", "THRESH_CRUSTACEAN", "THRESH_CHIROPTERAN", "THRESH_RABBIT",
}

local function can_godco_hate_mutant(p) return H.has_any_trait(H.resolve_actor(p), GODCO_MUTANT_THRESHS) end

hooks.define {
    id = "dda:refugee_factions.godco_hate_u_mutant", kind = "action", params = ACTOR_PARAM,
    when = can_godco_hate_mutant,
    run = function(p)
        if not can_godco_hate_mutant(p) then return false end
        local actor = H.resolve_actor(p)
        H.set_var(actor, "dialogue_godco_godco_notalk_to_u", "yes")
        H.set_var(actor, "eoc_deact:EOC_godco_hate_u_mutant", 1)
        return true
    end,
}

local function can_godco_place_trader(p)
    local actor = H.resolve_actor(p)
    return H.global_num("godco_met_merchants") == 0 and H.days_since_cataclysm() >= 7
        and H.near_om_loc(actor, "godco_enter", 2) and not H.near_om_loc(actor, "godco_enter", 1)
end

hooks.define {
    id = "dda:refugee_factions.godco_place_trader", kind = "action", params = ACTOR_PARAM,
    when = can_godco_place_trader,
    run = function(p)
        if not can_godco_place_trader(p) then return false end
        local actor = H.resolve_actor(p)
        H.run_mapgen_update(H.creature_pos(actor), { "godco_permanent_trader_predatory_add" }, "godco_enter")
        H.set_global("godco_met_merchants", 1)
        H.set_var(actor, "eoc_deact:godco_place_trader", 1)
        return true
    end,
}

local function can_godco_change_trader(p)
    local actor = H.resolve_actor(p)
    return H.global_num("freemerch_godco_trader_investigated") == 1
        and H.near_om_loc(actor, "godco_enter", 2) and not H.near_om_loc(actor, "godco_enter", 1)
end

hooks.define {
    id = "dda:refugee_factions.godco_change_trader", kind = "action", params = ACTOR_PARAM,
    when = can_godco_change_trader,
    run = function(p)
        if not can_godco_change_trader(p) then return false end
        local actor = H.resolve_actor(p)
        H.run_mapgen_update(H.creature_pos(actor), { "godco_permanent_trader_change" }, "godco_enter")
        H.set_global("freemerch_godco_trader_investigated", 2)
        H.set_var(actor, "eoc_deact:godco_change_trader", 1)
        return true
    end,
}

local function find_npc_at_pos(pos)
    if not pos or not services.npcs or not services.npcs.loaded then return nil end
    local r = services.npcs.loaded()
    if not (r and r.ok and r.value) then return nil end
    for _, entry in ipairs(r.value) do
        local handle = entry and entry.handle or entry
        local np = (entry and entry.position) or (handle and H.creature_pos(handle) or nil)
        if np and np.x == pos.x and np.y == pos.y and np.z == pos.z then return handle end
    end
    return nil
end

local function transfer_player_control(npc_handle, actor)
    local snap = npc_handle and H.char_snap(npc_handle) or nil
    if not (snap and snap.npc == true) then return false end
    local leader = actor or (services.characters and services.characters.avatar())
    if leader then services.npcs.follow(npc_handle, leader) end
    local avatar = services.characters and services.characters.avatar() or leader
    if avatar then services.npcs.take_control(npc_handle, avatar) end
    return true
end

local CONTROL_PARAMS = { actor = "creature?", target = "creature?", loc = "tripoint?" }

hooks.define {
    id = "dda:refugee_factions.control_npc_do", kind = "action", params = CONTROL_PARAMS,
    run = function(p)
        local actor = H.resolve_actor(p)
        local target = H.resolve_target(p) or (p and p.loc and find_npc_at_pos(p.loc)) or nil
        if not transfer_player_control(target, actor) then H.msg("Please select an NPC.", "neutral", actor) end
        return true
    end,
}
hooks.define { id = "dda:refugee_factions.control_npc.can", kind = "query", params = ACTOR_PARAM, run = function(_p) return true end }

hooks.define {
    id = "dda:refugee_factions.control_npc", kind = "action", params = CONTROL_PARAMS,
    run = function(p)
        local actor = H.resolve_actor(p)
        local snap = H.char_snap(actor)
        if snap and snap.id then H.set_global("player_id", snap.id) end
        local loc = p and p.loc or nil
        if not loc and not H.resolve_target(p) and services.targeting and services.targeting.choose_map_square then
            loc = services.targeting.choose_map_square(services.translate("Select point"), nil, false)
        elseif not loc and not H.resolve_target(p) then
            H.msg("Select point", "neutral", actor)
        end
        if loc or H.resolve_target(p) then
            hooks.call("dda:refugee_factions.control_npc_do", { actor = actor, target = H.resolve_target(p), loc = loc })
        else
            H.msg("Canceled", "neutral", actor)
        end
        return true
    end,
}

hooks.define {
    id = "dda:refugee_factions.return_to_player_do", kind = "action", params = ACTOR_TARGET_PARAM,
    run = function(p) transfer_player_control(H.resolve_target(p), H.resolve_actor(p)); return true end,
}
hooks.define { id = "dda:refugee_factions.return_to_player.can", kind = "query", params = ACTOR_PARAM, run = function(_p) return true end }

hooks.define {
    id = "dda:refugee_factions.return_to_player", kind = "action", params = ACTOR_PARAM,
    run = function(_p)
        local avatar = services.characters and services.characters.avatar() or nil
        local pid = math.floor(H.global_num("player_id") or 0)
        local r = pid ~= 0 and services.characters.by_id(pid) or nil
        hooks.call("dda:refugee_factions.return_to_player_do", { actor = avatar, target = (r and r.ok and r.value) or nil })
        return true
    end,
}

hooks.define {
    id = "dda:refugee_factions.control_npc_test", kind = "action", params = ACTOR_PARAM,
    run = function(p)
        local actor = H.resolve_actor(p)
        local choices = {
            { id = "1", label = H.expand_text("Control an NPC", actor), description = H.expand_text("Control an NPC", actor), enabled = hooks.query("dda:refugee_factions.control_npc.can", { actor = actor }) == true, hotkey = "a" },
            { id = "2", label = H.expand_text("Return to Player", actor), description = H.expand_text("Return to Player", actor), enabled = hooks.query("dda:refugee_factions.return_to_player.can", { actor = actor }) == true, hotkey = "b" },
        }
        local res = services.interaction.choose(choices, { title = H.expand_text("Select an option", actor), allow_cancel = true })
        if res and res.accepted and res.id == "1" then
            hooks.call("dda:refugee_factions.control_npc", { actor = actor })
        elseif res and res.accepted and res.id == "2" then
            hooks.call("dda:refugee_factions.return_to_player", { actor = actor })
        end
        return true
    end,
}

hooks.define { id = "dda:refugee_factions.false_npc_talk", kind = "action", params = ACTOR_PARAM, run = function(p) H.msg("<full_name> says \"<lets_talk>\"", "info", H.resolve_actor(p)); return true end }

hooks.define {
    id = "dda:refugee_factions.dimension_swap_test", kind = "action", params = ACTOR_TARGET_PARAM,
    run = function(p)
        local actor = H.resolve_actor(p)
        local ir = services.interaction.input_text(H.expand_text("teleport to dimension named:", actor), { default = "" })
        if ir and ir.accepted then H.set_var(actor, "destination_dimension", ir.value) end
        local dest = H.var_str(actor, "destination_dimension", "")
        local dr = services.relocation.travel_to_dimension(dest, { npc_travel_radius = 5, npc_travel_filter = "follower" })
        H.msg((dr and dr.ok and dr.value and dr.value.accepted) and "This place feels different." or "your body doesn't move", (dr and dr.ok and dr.value and dr.value.accepted) and "good" or "bad", actor)
        services.messages.add(dest, "neutral")
        if services.gameplay.environment.dimension() == "default" then H.msg("home sweet home", "neutral", actor) end
        return true
    end,
}

hooks.define { id = "dda:refugee_factions.spawn_npc_test", kind = "action", params = ACTOR_PARAM, run = function(p) H.spawn_npc(H.resolve_actor(p), "NPC_debug", { min_radius = 1, max_radius = 3 }, nil); return true end }

hooks.define {
    id = "dda:refugee_factions.variable_weight_volume_test2", kind = "action", params = ITEM_OR_ACTOR_PARAMS,
    run = function(p)
        local actor, tgt = H.resolve_actor(p), H.resolve_item(p) or H.resolve_target(p)
        H.set_var(actor, "weight_test", H.entity_weight(tgt))
        H.set_var(actor, "volume_test", H.entity_volume(tgt))
        H.msg("<npc_name> weight: <u_val:weight_test> volume: <u_val:volume_test>", "neutral", actor, tgt)
        return true
    end,
}

for _, hid in ipairs({
    "dda:refugee_factions.nursing_home_coo", "dda:refugee_factions.nursing_home_receptionist",
    "dda:refugee_factions.nursing_home_recep_manager", "dda:refugee_factions.nursing_home_sci",
    "dda:refugee_factions.refugee_center_computer", "dda:refugee_factions.shills_branch",
}) do
    hooks.define {
        id = hid, kind = "action", params = ACTOR_TARGET_PARAM,
        run = function(p) local npc = H.resolve_target(p); if npc then services.npcs.open_dialogue(npc, H.resolve_actor(p)) end; return true end,
    }
end

local RC_GUARD_UIDS = { "GUARD1", "GUARD2", "GUARD3", "GUARD4", "GUARD5", "GUARD6", "GUARD7" }

local function define_guard_shift(shift_id, suffix)
    hooks.define {
        id = shift_id, kind = "action", params = ACTOR_PARAM,
        run = function(p)
            local guard = H.resolve_actor(p)
            local ns = H.npc_snap(guard)
            if guard and ns and ns.unique_id then
                local pos = H.get_global_tripoint(ns.unique_id .. suffix)
                if pos then services.npcs.set_guard_position(guard, pos) end
            end
            return true
        end,
    }
end

define_guard_shift("dda:refugee_factions.refugee_center_guard_first_shift", "_First")
define_guard_shift("dda:refugee_factions.refugee_center_guard_second_shift", "_Second")

local function define_guard_position_group(pos_id, shift_id)
    hooks.define {
        id = pos_id, kind = "action", params = ACTOR_PARAM,
        run = function(_p)
            for i = 1, #RC_GUARD_UIDS do
                local guard = H.find_unique_npc(RC_GUARD_UIDS[i])
                if guard then hooks.call(shift_id, { actor = guard }) end
            end
            return true
        end,
    }
end

define_guard_position_group("dda:refugee_factions.refugee_center_guard_first_position", "dda:refugee_factions.refugee_center_guard_first_shift")
define_guard_position_group("dda:refugee_factions.refugee_center_guard_second_position", "dda:refugee_factions.refugee_center_guard_second_shift")

local function in_default_dim() return services.gameplay.environment.dimension() == "default" end

hooks.define {
    id = "dda:refugee_factions.refugee_center_npc_movement", kind = "action", params = ACTOR_PARAM,
    when = in_default_dim,
    run = function(p)
        if not in_default_dim() then return false end
        local hour = math.floor((services.turn() % 86400) / 3600)
        if hour % 2 == 0 then
            hooks.call(hour % 4 == 0 and "dda:refugee_factions.refugee_center_guard_first_position" or "dda:refugee_factions.refugee_center_guard_second_position", { actor = H.resolve_actor(p) })
        end
        return true
    end,
}

local function bind_simple_event(ev_name, handler_id, hook_ids)
    ccb.runtime.handler(handler_id, function(payload)
        local actors = (payload and payload.actors) or {}
        local args = { actor = actors.speaker or actors.avatar_id or actors.character or actors.attacker or actors.killer or actors.npc or services.characters.avatar() }
        for i = 1, #hook_ids do hooks.call(hook_ids[i], args) end
    end)
    ccb.runtime.on(ev_name, handler_id)
end

bind_simple_event("game:broken_bone", "dda:ev_refugee_broken_bone", { "dda:refugee_factions.faction_succession_immediate" })
bind_simple_event("game:game_avatar_new", "dda:ev_refugee_game_avatar_new", { "dda:refugee_factions.faction_succession_change_reinit" })
bind_simple_event("game:game_begin", "dda:ev_refugee_game_begin", { "dda:refugee_factions.faction_succession_cooldown_gamebegin_check" })

ccb.runtime.handler("dda:ev_refugee_camp_taken_over", function(payload)
    local actors, data = (payload and payload.actors) or {}, (payload and payload.data) or {}
    hooks.call("dda:refugee_factions.took_over_camp_notice", {
        actor = actors.speaker or actors.avatar_id or actors.character or services.characters.avatar(),
        old_owner = data.old_owner, new_owner = data.new_owner, camp_name = data.camp_name, was_violent = data.was_violent,
    })
end)
ccb.runtime.on("game:camp_taken_over", "dda:ev_refugee_camp_taken_over")

for _, spec in ipairs({
    { id = "dda:refugee_factions.godco_hate_u_mutant", old_id = "EOC_godco_hate_u_mutant", due_key = "__ccb_recurring_9660675120096322294", interval = function() return H.rand_int(20, 40) end },
    { id = "dda:refugee_factions.godco_place_trader", old_id = "godco_place_trader", due_key = "__ccb_recurring_3497486476501501570", interval = 100 },
    { id = "dda:refugee_factions.godco_change_trader", old_id = "godco_change_trader", due_key = "__ccb_recurring_10763484319445322002", interval = 100 },
}) do
    hooks.every { id = spec.id, scope = "character", avatar_only = true, interval = spec.interval, deact_key = "eoc_deact:" .. spec.old_id, legacy_due_key = spec.due_key }
end

for _, spec in ipairs({
    { id = "dda:refugee_factions.bandit_assassin", old_id = "EOC_BANDIT_ASSASSIN", interval = function() return H.rand_int(5184000, 8640000) end },
    { id = "dda:refugee_factions.bandit_assassin_2", old_id = "EOC_BANDIT_ASSASSIN_2", interval = function() return H.rand_int(5184000, 8640000) end },
    { id = "dda:refugee_factions.bandit_assassin_3", old_id = "EOC_BANDIT_ASSASSIN_3", interval = function() return H.rand_int(5184000, 8640000) end },
    { id = "dda:refugee_factions.old_guard_assassin", old_id = "EOC_OLD_GUARD_ASSASSIN", interval = function() return H.rand_int(5184000, 8640000) end },
    { id = "dda:refugee_factions.refugee_center_npc_movement", old_id = "EOC_REFUGEE_CENTER_NPC_MOVEMENT", interval = 3600, stop_when = function() return not in_default_dim() end },
}) do
    hooks.every { id = spec.id, scope = "world", interval = spec.interval, start_key = "eoc_glob_started:" .. spec.old_id, deact_key = "eoc_deact:" .. spec.old_id, stop_when = spec.stop_when }
end
