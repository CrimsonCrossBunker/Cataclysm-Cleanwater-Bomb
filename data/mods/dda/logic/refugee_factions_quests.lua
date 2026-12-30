-- Refugee quest, Isherwood, Labyrinth, random encounter, stare/fear, and vitrified farm hooks.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services
local H = require("logic.shared.items_factions_helpers")

local ACTOR_PARAM = { actor = "creature?" }
local ACTOR_TARGET_PARAM = { actor = "creature?", target = "creature?" }

local ISHERWOOD_TEAM_UIDS = {
    "CHRIS_MISSION", "LISA_MISSION", "CARLOS_MISSION",
    "EDDIE_MISSION", "LUKE_MISSION", "JESSE_MISSION",
}

local function is_driving(actor)
    local s = H.char_snap(actor)
    return s ~= nil and s.movement ~= nil and s.movement.driving == true
end

local function return_to_isherwood_sofa(actor)
    local loc = H.find_location(actor, {
        om_sel = { terrain = "horse_farm_isherwood_13" }, om_opts = { z = 0 },
        wsel = { kind = "furniture", id = H.safe_id("furniture", "f_chair") },
        wopts = { min_radius = 0, max_radius = 0, target_max_radius = 30 },
    })
    if loc then
        H.set_global("isherwood_mission_success_return_map", loc)
        H.teleport(actor, loc, { force = true })
    end
end

local function for_isherwood_team(hook_id, player)
    for i = 1, #ISHERWOOD_TEAM_UIDS do
        local npc = H.find_unique_npc(ISHERWOOD_TEAM_UIDS[i])
        if npc then hooks.call(hook_id, { actor = npc, target = player }) end
    end
end

-- Isherwood family rescue quest

hooks.define {
    id = "dda:refugee_factions.isherwoods_player_leave_flee", kind = "action", params = ACTOR_TARGET_PARAM,
    run = function(p)
        local actor = H.resolve_actor(p)
        local pos = H.get_global_tripoint("_teleport_pos")
        if pos then H.teleport(actor, pos, { force = true }) end
        H.run_mapgen_update(H.creature_pos(actor), { "isherwood_rescue_remove_npcs" }, "isherwood_barry_rescue_field", "Barry's Mi-Go Scout Tower")
        return true
    end,
}
hooks.define {
    id = "dda:refugee_factions.isherwoods_teleport_all", kind = "action", params = ACTOR_TARGET_PARAM,
    run = function(p)
        local pos = H.get_global_tripoint("invasion_map")
        if pos then H.teleport(H.resolve_actor(p), pos, { force = true }) end
        return true
    end,
}
hooks.define {
    id = "dda:refugee_factions.isherwood_mission_damage_flee_message", kind = "action", params = ACTOR_PARAM,
    run = function(p)
        local actor = H.resolve_actor(p)
        H.notice("You hear a horn honk, and one of the Isherwoods calling out from their truck.  \"We're swarmed out here!  We're going to have to head back and regroup!\"  The horn bleats again, and there's a sound of an engine revving, followed by the fleshy 'smack' of something large hitting a windshield.", actor)
        return_to_isherwood_sofa(actor)
        return true
    end,
}
local function can_isherwood_too_much_damage_flee(p)
    local actor = H.resolve_actor(p)
    return H.entity_hp(actor, "ALL", false) <= (H.entity_hp(actor, "bp_null", true) * 0.7) or H.effect_intensity(actor, "bleed") >= 3
end
hooks.define {
    id = "dda:refugee_factions.isherwoods_too_much_damage_flee", kind = "action", params = ACTOR_TARGET_PARAM,
    when = can_isherwood_too_much_damage_flee,
    run = function(p)
        if not can_isherwood_too_much_damage_flee(p) then return false end
        local actor = H.resolve_actor(p)
        local pos = H.get_global_tripoint("_teleport_pos")
        if pos then H.teleport(actor, pos, { force = true }) end
        H.run_mapgen_update(H.creature_pos(actor), { "isherwood_rescue_remove_npcs" }, "isherwood_barry_rescue_field", "Barry's Mi-Go Scout Tower")
        H.set_global("currently_invading_map", 0)
        local target = H.resolve_target(p) or services.characters.avatar()
        hooks.schedule(1, "dda:refugee_factions.isherwood_mission_damage_flee_message", { actor = target }, { scope = "character", actor = target })
        return true
    end,
}
local function can_isherwood_large_damage_retreat() return H.global_num("currently_invading_map") == 1 end
hooks.define {
    id = "dda:refugee_factions.isherwood_mission_large_damage_retreat", kind = "action", params = ACTOR_PARAM,
    when = can_isherwood_large_damage_retreat,
    run = function(p)
        local actor = H.resolve_actor(p)
        if H.global_num("isherwood_barry_rescued") == 1 then
            if actor then H.set_var(actor, "eoc_deact:isherwood_mission_large_damage_retreat", 1) end
            return false
        end
        if not can_isherwood_large_damage_retreat() then return false end
        if H.global_num("isherwood_family_coming") == 1 then
            for_isherwood_team("dda:refugee_factions.isherwoods_too_much_damage_flee", actor)
        end
        return true
    end,
}
hooks.define {
    id = "dda:refugee_factions.isherwood_mission_chris_spawn_eoc", kind = "action", params = ACTOR_PARAM,
    run = function(p)
        local upd = H.global_num("isherwood_gear_status") == 1 and "nest_Isherwood_chris_swat_add" or "nest_Isherwood_chris_add"
        H.run_mapgen_update(H.creature_pos(H.resolve_actor(p)), { upd }, "isherwood_barry_rescue_field", "Barry's Mi-Go Scout Tower")
        return true
    end,
}
hooks.define { id = "dda:refugee_factions.isherwood_mission_lisa_coming", kind = "action", params = ACTOR_PARAM, run = function(_p) H.set_global("isherwood_lisa_coming", 1); return true end }
hooks.define {
    id = "dda:refugee_factions.isherwood_mission_lisa_spawn_eoc", kind = "action", params = ACTOR_PARAM,
    run = function(p)
        if H.global_num("isherwood_lisa_coming") == 1 then
            local upd = H.global_num("isherwood_gear_status") == 1 and "nest_Isherwood_lisa_swat_add" or "nest_Isherwood_lisa_add"
            H.run_mapgen_update(H.creature_pos(H.resolve_actor(p)), { upd }, "isherwood_barry_rescue_field", "Barry's Mi-Go Scout Tower")
        end
        return true
    end,
}
hooks.define {
    id = "dda:refugee_factions.isherwood_mission_set_teleport_position_effect", kind = "action", params = ACTOR_PARAM,
    run = function(p) local loc = H.find_location(H.resolve_actor(p), {}); if loc then H.set_global("_teleport_pos", loc) end; return true end,
}
hooks.define {
    id = "dda:refugee_factions.isherwood_mission_set_teleport_position", kind = "action", params = ACTOR_PARAM,
    run = function(p) for_isherwood_team("dda:refugee_factions.isherwood_mission_set_teleport_position_effect", H.resolve_actor(p)); return true end,
}

hooks.define {
    id = "dda:refugee_factions.isherwood_mission_family_included_eoc",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        local inv_loc = H.find_location(actor, { om_sel = { terrain = "barry_mi-go_scout_tower_1" }, om_opts = { z = 0 } })
        if inv_loc then
            H.set_global("invasion_map", inv_loc)
            H.teleport(actor, inv_loc, { force = true })
        end
        local pos = H.creature_pos(actor)
        local gear = H.global_num("isherwood_gear_status")
        if gear < 1 then
            H.run_mapgen_update(pos, { "nest_Isherwood_firing_line_add" }, "isherwood_barry_rescue_field", "Barry's Mi-Go Scout Tower")
        elseif gear == 1 then
            H.run_mapgen_update(pos, { "nest_Isherwood_firing_line_swat_add" }, "isherwood_barry_rescue_field", "Barry's Mi-Go Scout Tower")
        end
        if H.global_num("isherwood_wall_status") == 1 then
            H.run_mapgen_update(pos, { "nest_Isherwood_firing_wall_add" }, "isherwood_barry_rescue_field", "Barry's Mi-Go Scout Tower")
        end
        hooks.call("dda:refugee_factions.isherwood_mission_chris_spawn_eoc", { actor = actor })
        hooks.call("dda:refugee_factions.isherwood_mission_lisa_spawn_eoc", { actor = actor })
        local spawn_loc = H.find_location(actor, {
            wsel = { kind = "terrain", id = H.safe_id("terrain", "t_dirt_isherwood_player_spawnpoint") },
            wopts = { min_radius = 0, max_radius = 0, target_max_radius = 60 },
        })
        if spawn_loc then
            H.set_global("invasion_map_proper_place", spawn_loc)
            H.teleport(actor, spawn_loc, { force = true })
        end
        return true
    end,
}

hooks.define {
    id = "dda:refugee_factions.isherwood_mission_initialization_eoc",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        local ret_loc = H.find_location(actor, {})
        if ret_loc then
            H.set_var(actor, "mission_return_position", ret_loc)
        end
        if H.global_num("isherwood_family_coming") == 1 then
            hooks.call("dda:refugee_factions.isherwood_mission_family_included_eoc", { actor = actor })
            hooks.call("dda:refugee_factions.isherwood_mission_set_teleport_position", { actor = actor })
            H.set_global("currently_invading_map", 1)
        else
            local inv_loc = H.find_location(actor, { om_sel = { terrain = "barry_mi-go_scout_tower_1" }, om_opts = { z = 0 } })
            if inv_loc then
                H.set_global("invasion_map", inv_loc)
                H.teleport(actor, inv_loc, { force = true })
            end
            hooks.call("dda:refugee_factions.isherwood_mission_chris_spawn_eoc", { actor = actor })
            hooks.call("dda:refugee_factions.isherwood_mission_lisa_spawn_eoc", { actor = actor })
            local back = H.get_tripoint(actor, "mission_return_position")
            if back then
                H.teleport(actor, back, { force = true })
            end
            H.set_global("is_isherwood_flee_eoc_activated", 0)
        end
        if H.global_num("isherwood_luke_truck_coming") == 1 then
            H.run_mapgen_update(H.creature_pos(actor), { "truck_bomb_spawn" }, "barry_mi-go_scout_tower_1", "Barry's Mi-Go Scout Tower")
        end
        return true
    end,
}

hooks.define {
    id = "dda:refugee_factions.isherwood_mission_remove_all_isherwoods",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        for_isherwood_team("dda:refugee_factions.isherwoods_teleport_all", actor)
        local pos = H.creature_pos(actor)
        if H.global_num("isherwood_family_coming") == 1 then
            H.run_mapgen_update(pos, { "isherwood_rescue_remove_npcs" }, "isherwood_barry_rescue_field")
        end
        H.run_mapgen_update(pos, { "isherwood_rescue_remove_npcs" }, "barry_mi-go_scout_tower_1", "Barry's Mi-Go Scout Tower")
        H.set_global("currently_invading_map", 0)
        H.set_global("is_isherwood_flee_eoc_activated", 0)
        return true
    end,
}

local function can_barry_return_home(p)
    local actor = H.resolve_actor(p)
    return H.global_num("isherwood_barry_rescued") ~= 1
        and H.global_num("isherwood_family_coming") ~= 1
        and H.var_str(actor, "general_meeting_barry_following", "") == "yes"
        and H.near_om_loc(actor, "horse_farm_isherwood_13", 30)
end

hooks.define {
    id = "dda:refugee_factions.isherwood_mission_barry_return_home",
    kind = "action",
    params = { actor = "creature?" },
    when = can_barry_return_home,
    run = function(p)
        if not can_barry_return_home(p) then
            return false
        end
        local actor = H.resolve_actor(p)
        H.notice(
            "Barry raises a hand to signal you to stop.  \"This is it.  Thank you so much.  I can't believe I'm here, alive.  It almost feels like I'm dreaming, like it can't be real.\"  He stares at you, his eyes glistening.  \"Whoever you are, thank you.  I'm going to head the rest of the way now and catch up to my family.  Come by and talk to me later when I've had a moment to rest.\"",
            actor
        )
        H.set_var(actor, "general_knowledge_u_dont_know_about_farm", nil)
        if H.has_mission(actor, "MISSION_ISHERWOOD_CHRIS_1") then
            for _, uid in ipairs({ "CHRIS_MISSION", "LISA_MISSION" }) do
                local npc = H.find_unique_npc(uid)
                if npc then
                    hooks.call("dda:exodii_robofac.barry_leave", { actor = npc })
                end
            end
        end
        if not H.has_mission(actor, "MISSION_ISHERWOOD_CHRIS_1")
           and not H.has_mission(actor, "MISSION_ISHERWOOD_BARRY_RETURN_TO_FARM") then
            H.assign_mission(actor, "MISSION_ISHERWOOD_BARRY_RETURN_TO_FARM")
            H.finish_mission(actor, "MISSION_ISHERWOOD_BARRY_RETURN_TO_FARM")
        end
        if H.has_mission(actor, "MISSION_ISHERWOOD_CHRIS_1") then
            H.finish_mission(actor, "MISSION_ISHERWOOD_CHRIS_1")
        end
        if H.has_mission(actor, "MISSION_ISHERWOOD_BARRY_RETURN_TO_FARM") then
            H.finish_mission(actor, "MISSION_ISHERWOOD_BARRY_RETURN_TO_FARM")
        end
        local barry = H.find_unique_npc("BARRY_MISSION")
        if barry then
            hooks.call("dda:exodii_robofac.barry_travel_home", { actor = barry })
        end
        H.set_global("barry_travelling_home", 1)
        return true
    end,
}

local function can_player_leave_tower(p)
    local actor = H.resolve_actor(p)
    if not H.has_mission(actor, "MISSION_ISHERWOOD_CHRIS_1")
       or H.var_str(actor, "general_meeting_barry_following", "") == "yes"
       or H.global_num("currently_invading_map") ~= 1 then
        return false
    end
    for i = 1, 4 do
        if H.near_om_loc(actor, "barry_mi-go_scout_tower_" .. i, 2) then
            return false
        end
    end
    return true
end

hooks.define {
    id = "dda:refugee_factions.isherwood_mission_player_leaves_map",
    kind = "action",
    params = { actor = "creature?" },
    when = can_player_leave_tower,
    run = function(p)
        if not can_player_leave_tower(p) then
            return false
        end
        local actor = H.resolve_actor(p)
        H.notice(
            "Chris sees you leaving the tower, and gives you a harsh look.  \"Where are you going?  Dammit, we're backing out?  Fine.  I'll make sure everyone knows.\"",
            actor
        )
        for_isherwood_team("dda:refugee_factions.isherwoods_player_leave_flee", actor)
        H.set_global("currently_invading_map", 0)
        H.set_global("is_isherwood_flee_eoc_activated", 0)
        return_to_isherwood_sofa(actor)
        return true
    end,
}

local function can_player_leave_tower_setup(p)
    local actor = H.resolve_actor(p)
    return H.has_mission(actor, "MISSION_ISHERWOOD_CHRIS_1")
        and H.global_num("isherwood_family_coming") == 0
        and H.near_om_loc(actor, "barry_mi-go_scout_tower_1", 2)
        and H.global_num("is_isherwood_flee_eoc_activated") == 0
end

hooks.define {
    id = "dda:refugee_factions.isherwood_mission_player_leaves_map_setup",
    kind = "action",
    params = { actor = "creature?" },
    when = can_player_leave_tower_setup,
    run = function(p)
        if not can_player_leave_tower_setup(p) then
            return false
        end
        H.set_global("currently_invading_map", 1)
        H.set_global("is_isherwood_flee_eoc_activated", 1)
        return true
    end,
}

-- Directions, Old Guard scouting, Nunez travel, Ancilla bar drunk, LS safehouse, and RandEnc

hooks.define {
    id = "dda:refugee_factions.hospital_2_make_mission", kind = "action", params = ACTOR_TARGET_PARAM,
    run = function(p) H.assign_mission(H.resolve_actor(p), "directions_hospital_2_CABIN"); return true end,
}
hooks.define {
    id = "dda:refugee_factions.prepper_1_make_mission", kind = "action", params = ACTOR_TARGET_PARAM,
    run = function(p)
        local actor = H.resolve_actor(p)
        H.assign_mission(actor, "directions_prepper_1_SHELTER")
        H.set_var(actor, "mission_BGSS_prepper_1_started_quest", "yes")
        return true
    end,
}
hooks.define {
    id = "dda:refugee_factions.rural_1_make_mission", kind = "action", params = ACTOR_TARGET_PARAM,
    run = function(p) H.assign_mission(H.resolve_actor(p), "directions_rural_1_FARM"); return true end,
}
local function can_old_guard_rep3(p)
    return H.global_num("old_guard_rep_scouting") == 1 and H.near_om_loc(H.resolve_actor(p), "exodii_base_x0y3z0", 0)
end
hooks.define {
    id = "dda:refugee_factions.mission_old_guard_rep_3_check", kind = "action", params = ACTOR_PARAM,
    when = can_old_guard_rep3,
    run = function(p)
        if not can_old_guard_rep3(p) then return false end
        H.set_global("old_guard_rep_scouting", 0)
        H.set_var(H.resolve_actor(p), "missions_old_guard_u_scouted_exodii", "yes")
        return true
    end,
}

hooks.define {
    id = "dda:refugee_factions.exodii_mission_wh_directions_chance",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local npc = H.resolve_target(p)
        local chance = math.floor(H.global_num("exodii_mission_wh_chance"))
        if chance >= 1 and H.prob(1, chance) then
            H.set_var(npc, "exodii_mission_wh_correct", "yes")
            return true
        end
        if H.prob(1, 4) then
            H.set_var(npc, "exodii_mission_wh_correct", "alternate")
        else
            H.set_var(npc, "exodii_mission_wh_correct", "no")
        end
        return false
    end,
}

hooks.define {
    id = "dda:refugee_factions.nunez_travel",
    kind = "action",
    params = { actor = "creature?" },
    run = function(_p) return true end,
}

local function to_tripoint(v)
    if type(v) == "userdata" and v.project_to ~= nil then
        return v
    end
    if type(v) == "string" and services.coords and services.coords.tripoint_abs_ms then
        local x, y, z = v:match("(-?%d+)%s*,%s*(-?%d+)%s*,%s*(-?%d+)")
        if x ~= nil then
            return services.coords.tripoint_abs_ms(tonumber(x), tonumber(y), tonumber(z))
        end
    end
    return nil
end

hooks.define {
    id = "dda:refugee_factions.nunez_travel_to_tacoma",
    kind = "action",
    params = {
        actor = "character?",
        refcenter_nunez_departure = "tripoint|string?",
        tacoma_nunez_trailer_arrive = "tripoint|string?",
    },
    run = function(p)
        local actor = H.resolve_actor(p)
        if actor then
            H.set_var(actor, "counter_refugee_center_refugee_happiness", H.var_num(actor, "counter_refugee_center_refugee_happiness") + 1)
        end
        local arr_p = to_tripoint(type(p) == "table" and p.tacoma_nunez_trailer_arrive or nil)
        if arr_p then
            H.run_mapgen_update(arr_p, { "tacoma_nunez_trailer_arrive" }, "ranch_camp_55")
        end
        local dep_p = to_tripoint(type(p) == "table" and p.refcenter_nunez_departure or nil)
        if dep_p then
            H.run_mapgen_update(dep_p, { "refcenter_nunez_departure" }, "evac_center_7")
        end
        return true
    end,
}

hooks.define {
    id = "dda:refugee_factions.bem_bem_chatting_veterans_drunk_message",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        H.notice("<ANCILLA_BAR_HANGOVER>", H.resolve_actor(p))
        return true
    end,
}

hooks.define {
    id = "dda:refugee_factions.bem_bem_chatting_veterans_drunk_tp",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        local loc = H.find_location(actor, { adj = { dx = 0, dy = 0, dz = -1 } })
        if loc then
            H.set_var(actor, "subway_floor", loc)
            H.teleport(actor, loc)
        end
        return true
    end,
}

hooks.define {
    id = "dda:refugee_factions.ls_reallyunlock",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        H.run_mapgen_update(H.creature_pos(H.resolve_actor(p)), { "UM_LS_ReallyUnlock" })
        return true
    end,
}

local function can_ls_travel(actor)
    return hooks.query("dda:portal_storm.condition_flag_dimensional_anchor", { actor = actor }) == true
        and not is_driving(actor)
end

local function enter_labyrinth_from_safehouse(actor, entry_spec)
    H.notice(entry_spec.msg, actor)
    local before = H.find_location(actor, {})
    if before then
        H.set_var(actor, "player_location_safehouse_before_labyrinth", before)
    end
    H.set_var(actor, "traveled_safehouse_to_labyrinth", "yes")
    local dr = services.relocation.travel_to_dimension("netherum_labyrinth", { npc_travel_radius = 0, npc_travel_filter = "none" })
    if dr and dr.ok and dr.value and dr.value.accepted then
        H.msg("Zwoink.", "good", actor)
    else
        H.msg("Nope!", "bad", actor)
    end
end

local function return_to_safehouse_from_labyrinth(actor, exit_spec, safehouse_hook)
    H.notice(exit_spec.msg, actor)
    local dr = services.relocation.travel_to_dimension("netherum_labyrinth_safehouse", { npc_travel_radius = 0, npc_travel_filter = "none" })
    if dr and dr.ok and dr.value and dr.value.accepted then
        H.msg("Your surroundings warp and fold into a familiar place.", "good", actor)
    else
        H.msg("You feel a prickle at the edge of your senses.", "bad", actor)
    end
    local back = H.get_tripoint(actor, "player_location_safehouse_before_labyrinth")
    if back then
        H.teleport(actor, back, { force = true })
    end
    services.gameplay.environment.clear_saved_dimension("netherum_labyrinth")
    hooks.call(safehouse_hook, { actor = actor })
end

hooks.define {
    id = "dda:refugee_factions.ls_mission_boiler_teleport_to_labyrinth",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if not can_ls_travel(actor) then
            H.msg("You feel a prickle at the edge of your senses.", "neutral", actor)
            return false
        end
        enter_labyrinth_from_safehouse(actor, { msg = "Zwoink." })
        local hall = H.find_location(actor, {
            om_sel = { terrain = "labyrinth_hall" },
            om_opts = { special_id = "labyrinthine_structure_boiler", create_special = true, z = 0 },
        })
        if hall then
            H.set_global("labyrinth_nl_boiler_loc", hall)
            H.run_mapgen_update(hall, { "labyrinth_nl_entry_boiler" })
        end
        local dest = H.find_location(actor, {
            om_sel = { terrain = "labyrinth_hall" },
            om_opts = { special_id = "labyrinthine_structure_boiler", create_special = true, z = 0 },
            wsel = { kind = "terrain", id = H.safe_id("terrain", "t_nl_obelisk_mission_boiler") },
            wopts = { target_max_radius = 500 },
            adj = { dx = 1, dy = 0, dz = 0 },
        })
        if dest then
            H.set_global("labyrinth_nl_boiler_loc", dest)
            H.teleport(actor, dest, { force = true })
        end
        return true
    end,
}

hooks.define {
    id = "dda:refugee_factions.ls_mission_boiler_teleport_to_safehouse",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if not can_ls_travel(actor) then
            H.msg("You feel a prickle at the edge of your senses.", "neutral", actor)
            return false
        end
        return_to_safehouse_from_labyrinth(actor, { msg = "Zworunk.  The ground shakes for a moment." }, "dda:portal_storm.ls_safehouse_update_boiler")
        return true
    end,
}

hooks.define {
    id = "dda:refugee_factions.ls_mission_water_cooler_teleport_to_safehouse",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if not can_ls_travel(actor) then
            H.msg("You feel a prickle at the edge of your senses.", "neutral", actor)
            return false
        end
        return_to_safehouse_from_labyrinth(
            actor,
            "You move to prick your palm upon the device, but everything goes black.  Did you ever prick it?\n\nZworunk.  The ground shakes for a moment.  Then you hear water bubbling.",
            "dda:portal_storm.ls_safehouse_update_water_cooler"
        )
        H.finish_mission(actor, "MISSION_nl_water_coolor")
        return true
    end,
}

hooks.define {
    id = "dda:refugee_factions.ls_mission_water_coolor_teleport_to_labyrinth",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if not can_ls_travel(actor) then
            H.msg("You feel a prickle at the edge of your senses.", "neutral", actor)
            return false
        end
        enter_labyrinth_from_safehouse(actor, "Zwoink.  You find yourself in a standard entry room, but instead of a terminal, this one houses an obelisk.")
        local entry_loc = H.find_location(actor, {
            om_sel = { terrain = "labyrinth_flooded_entrance" },
            om_opts = { special_id = "labyrinthine_structure_flooded", create_special = true, z = 0 },
            wsel = { kind = "furniture", id = H.safe_id("furniture", "f_scrap_antenna") },
            wopts = { target_max_radius = 24 },
            adj = { dx = 1, dy = 0, dz = 0 },
        })
        if entry_loc then
            H.set_global("original_labyrinth_portal_loc", entry_loc)
            H.teleport(actor, entry_loc, { force = true })
        end
        local wc_loc = H.find_location(actor, {
            om_sel = { terrain = "labyrinth_flooded_hall" },
            om_opts = { special_id = "labyrinthine_structure_flooded", create_special = true, z = 0, search_range = 20, min_distance = 5, random = true },
        })
        if wc_loc then
            H.set_global("LS_WATER_COOLER_LOC", wc_loc)
            H.run_mapgen_update(wc_loc, { "labyrinth_nl_flooded_water_cooler_location" })
        end
        return true
    end,
}

hooks.define {
    id = "dda:refugee_factions.randenc",
    kind = "action",
    params = {
        actor = "creature?",
        map_update = "any?",
        omt = "any?",
        map_removal = "any?",
        chance = "any?",
        days_till_spawn = "any?",
        random_enc_condition = "boolean?",
    },
    run = function(p)
        if type(p) ~= "table" or not (p.map_update and p.omt and p.map_removal and p.chance and p.days_till_spawn) then
            return false
        end
        if p.random_enc_condition == false then
            return false
        end
        local actor = H.resolve_actor(p)
        local chance = math.floor(tonumber(p.chance) or 0)
        local omt = tostring(p.omt)
        if chance < 1 or not H.prob(1, chance)
           or not H.near_om_loc(actor, omt, 30)
           or H.near_om_loc(actor, omt, 2)
           or H.days_since_cataclysm() < (tonumber(p.days_till_spawn) or 0)
           or H.time_since(H.var_num_opt(actor, "timer_caravan_RandEnc"), 1) < 86400 then
            return false
        end
        H.run_mapgen_update(H.creature_pos(actor), { tostring(p.map_update) }, omt)
        H.set_var(actor, "timer_caravan_RandEnc", services.turn())
        local rloc = H.find_location(actor, { om_sel = { terrain = omt } })
        if rloc then
            H.set_global("randenc_loc", rloc)
        end
        H.set_global("RandEnc", 1)
        H.set_global("random_encounter_omt", omt)
        H.set_global("random_encounter_map_remove", tostring(p.map_removal))
        return true
    end,
}

hooks.define {
    id = "dda:refugee_factions.randenc_roadstop_add",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        hooks.call("dda:refugee_factions.randenc", {
            actor = H.resolve_actor(p),
            omt = "roadstop_a",
            map_update = "nest_RandEnc_roadstop_a_add",
            map_removal = "nest_RandEnc_roadstop_a_remove",
            chance = 10,
            days_till_spawn = 7,
            random_enc_condition = (H.season_id() ~= "winter") and not services.gameplay.environment.is_night(),
        })
        return true
    end,
}

hooks.define {
    id = "dda:refugee_factions.randenc_roadstop_camper_add",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        hooks.call("dda:refugee_factions.randenc", {
            actor = H.resolve_actor(p),
            omt = "roadstop_a",
            map_update = "nest_RandEnc_campervan_traveler_add",
            map_removal = "nest_RandEnc_campervan_traveler_remove",
            chance = 10,
            days_till_spawn = 7,
            random_enc_condition = true,
        })
        return true
    end,
}

hooks.define {
    id = "dda:refugee_factions.randenc_roadstop_refugee_add", kind = "action", params = ACTOR_PARAM,
    run = function(p)
        hooks.call("dda:refugee_factions.randenc", {
            actor = H.resolve_actor(p), omt = "roadstop_a",
            map_update = "nest_RandEnc_roadstop_a_refugee_add", map_removal = "nest_RandEnc_roadstop_a_refugee_remove",
            chance = 10, days_till_spawn = 7,
            random_enc_condition = (H.season_id() ~= "winter") and not services.gameplay.environment.is_night() and H.days_since_cataclysm() < 45,
        })
        return true
    end,
}

local function bind_avatar_event(ev_name, handler_id, hook_ids)
    ccb.runtime.handler(handler_id, function(payload)
        local actors = (payload and payload.actors) or {}
        local args = { actor = actors.speaker or actors.avatar_id or actors.character or services.characters.avatar() }
        for i = 1, #hook_ids do hooks.call(hook_ids[i], args) end
    end)
    ccb.runtime.on(ev_name, handler_id)
end

bind_avatar_event("game:avatar_enters_omt", "dda:ev_refugee_quests_avatar_enters_omt", {
    "dda:refugee_factions.mission_old_guard_rep_3_check",
    "dda:refugee_factions.isherwood_mission_barry_return_home",
})

bind_avatar_event("game:avatar_moves", "dda:ev_refugee_avatar_moves", {
    "dda:refugee_factions.isherwood_mission_player_leaves_map",
    "dda:refugee_factions.isherwood_mission_player_leaves_map_setup",
})

hooks.every {
    id = "dda:refugee_factions.isherwood_mission_large_damage_retreat",
    scope = "character", avatar_only = true, interval = 1,
    deact_key = "eoc_deact:isherwood_mission_large_damage_retreat",
    legacy_due_key = "__ccb_recurring_9829331413823464870",
}

for _, spec in ipairs({
    { id = "dda:refugee_factions.randenc_roadstop_camper_add", old_id = "EOC_RandEnc_Roadstop_camper_add" },
    { id = "dda:refugee_factions.randenc_roadstop_add", old_id = "EOC_RandEnc_Roadstop_add" },
    { id = "dda:refugee_factions.randenc_roadstop_refugee_add", old_id = "EOC_RandEnc_Roadstop_refugee_add" },
}) do
    hooks.every { id = spec.id, scope = "world", interval = 1800, start_key = "eoc_glob_started:" .. spec.old_id, deact_key = "eoc_deact:" .. spec.old_id }
end
