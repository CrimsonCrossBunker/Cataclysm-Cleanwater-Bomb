local ccb = require("ccb")
local hooks = require("ccb_hooks")

local function track(key)
    ccb.runtime.handler("mark_" .. key, function(context)
        ccb.services.variables.set_string_notifying(context.character, key, "yes")
    end)
end

track("eoc_sample_item_transporter_set_coordinates")
track("flag_death_lighthouse_girl_dead")
track("flag_death_lighthouse_wife_dead")
track("found_refugee_center")
track("knows_xedra_field_station_1")
track("knows_xedra_field_station_2")
track("mission_BGSS_hospital_2_started_quest")
track("mission_BGSS_rural_1_started_quest")
track("mission_completed_anusfetick")
track("mission_completed_exodii_mission_chop_shop")
track("mission_completed_exodii_mission_meet_free_merchants")
track("mission_completed_u_scouted_bunker")
track("dialogue_artisans_artisans_made_up")
track("general_completed_theresa_going_away")
track("knowledge_flag_tacoma_started")
track("mission_completed_u_returned_string_dimension_data")
track("mission_flag_FMBroker_Mission1")
track("mission_flag_FMShopkeep_Mission2")
track("mission_flag_FMShopkeep_Mission3")
track("mission_flag_FMShopkeep_Mission5")
track("mission_meeting_zachary_willing_to_follow")
track("talk_flag_TALK_ARSONIST_SUPPLIED")
track("u_did_claire_missions")
track("u_did_jack_missions")
track("u_found_chris_for_carlos")
track("dialogue_artisans_blacksmith_completed_quest")
track("dialogue_intercom_accepted_robofac_intercom_mws_4")
track("dialogue_intercom_completed_robofac_intercom_2")
track("dialogue_intercom_completed_robofac_intercom_3")
track("dialogue_intercom_completed_robofac_intercom_ivas")
track("dialogue_intercom_completed_robofac_intercom_lixa_sm_1")
track("dialogue_intercom_completed_robofac_intercom_mws_1")
track("dialogue_intercom_completed_robofac_intercom_mws_2")
track("dialogue_intercom_completed_robofac_intercom_mws_3")
track("dialogue_intercom_completed_robofac_intercom_mws_4")
track("dialogue_intercom_completed_robofac_intercom_mws_monster_corpse")
track("dialogue_intercom_completed_robofac_intercom_portal_sm_1")
track("dialogue_intercom_completed_robofac_intercom_robot_sm_1")
track("general_mission_NC_REFUGEE_Draco_has_guitar")
track("global_portal_storms_u_heard_of_portal_storms")
track("knows_xedra_field_station_3")
track("knows_xedra_field_station_3_passcode")
track("mission_completed_Boris_mission_2")
track("mission_completed_Boris_mission_3")
track("mission_completed_Jenny_mission_2")
track("mission_completed_u_found_warehouse")
track("mission_flag_Fatima_Mission1")
track("mission_flag_Uyen_Mission1")
track("mission_flag_Uyen_Mission2")
track("mission_flag_Uyen_Mission3")
track("u_did_luke_missions")

local variables = ccb.services.variables

local function checked(result)
    if not result.ok then error(result.error.message) end
    return result.value
end

local function set_state(handler, key, value)
    ccb.runtime.handler(handler, function(context)
        variables.set_string_notifying(context.character, key, value)
    end)
end

set_state("set_BOSS_mission_directions_to_Brigitte_LaCroix", "BOSS_mission_directions", "Brigitte_LaCroix")
set_state("set_BOSS_mission_directions_to_chef", "BOSS_mission_directions", "chef")
set_state("set_BOSS_mission_directions_to_farmer", "BOSS_mission_directions", "farmer")
set_state("set_BOSS_mission_directions_to_lapin", "BOSS_mission_directions", "lapin")
set_state("set_Jenny_pneumatics_to_mission_complete", "Jenny_pneumatics", "mission_complete")
set_state("set_dialogue_intercom_completed_robofac_intercom_robot_sm_1_to_no", "dialogue_intercom_completed_robofac_intercom_robot_sm_1", "no")
set_state("set_factional_questline_mission_oldguard-exodii_to_encountered_base", "factional_questline_mission_oldguard-exodii", "encountered_base")
set_state("set_mission_flag_Bartender_rewarded_to_no", "mission_flag_Bartender_rewarded", "no")
set_state("set_teamster_mission_directions_to_artisans", "teamster_mission_directions", "artisans")
set_state("set_teamster_mission_directions_to_exodii", "teamster_mission_directions", "exodii")
set_state("set_teamster_mission_directions_to_hub01", "teamster_mission_directions", "hub01")
set_state("set_teamster_mission_directions_to_isherwood", "teamster_mission_directions", "isherwood")

ccb.runtime.handler("record_timer_luke_isherwood_books", function(context)
    checked(variables.set(context.character, "timer_luke_isherwood_books", ccb.services.time.now().turn, { include_before = false }))
end)

local function advance_actor_progress(handler, key, amount)
    ccb.runtime.handler(handler, function(context)
        local current = checked(variables.get_number(context.character, key, { strict = true })).value or 0
        checked(variables.set(context.character, key, current + amount, { include_before = false }))
    end)
end

advance_actor_progress("advance_counter_refugee_center_refugee_happiness_by_1", "counter_refugee_center_refugee_happiness", 1)
advance_actor_progress("advance_counter_refugee_center_refugee_happiness_by_2", "counter_refugee_center_refugee_happiness", 2)
advance_actor_progress("advance_counter_refugee_center_refugee_happiness_by_3", "counter_refugee_center_refugee_happiness", 3)
advance_actor_progress("advance_hub01_completed_missions_by_1", "hub01_completed_missions", 1)

local function set_world_progress(handler, key, value)
    ccb.runtime.handler(handler, function()
        checked(variables.set_global(key, value, { include_before = false }))
    end)
end

set_world_progress("set_world_exodii_mission_wh_chance_to_6", "exodii_mission_wh_chance", 6)
set_world_progress("set_world_free_merchants_hub_trade_route_to_1", "free_merchants_hub_trade_route", 1)
set_world_progress("set_world_godco_julian_wedding_to_1", "godco_julian_wedding", 1)
set_world_progress("set_world_godco_julian_wedding_to_2", "godco_julian_wedding", 2)
set_world_progress("set_world_isherwood_barry_rescued_to_1", "isherwood_barry_rescued", 1)
set_world_progress("set_world_isherwood_gear_status_to_1", "isherwood_gear_status", 1)
set_world_progress("set_world_old_guard_rep_scouting_to_1", "old_guard_rep_scouting", 1)

ccb.runtime.handler("advance_world_isherwood_luke_truck_coming_by_1", function()
    local current = checked(variables.get_global_number("isherwood_luke_truck_coming", { strict = true })).value or 0
    checked(variables.set_global("isherwood_luke_truck_coming", current + 1, { include_before = false }))
end)
track("mission_flag_FMShopkeep_Mission4")
track("mission_tacoma_ranch_doctor_anesthetic_scrappers_helped")
track("general_mission_NC_SEER_MISSION_1")
set_world_progress("set_world_godco_has_canningpots_to_1", "godco_has_canningpots", 1)
set_world_progress("set_world_godco_met_merchants_to_0", "godco_met_merchants", 0)
track("u_saved_barry_isherwood")

ccb.runtime.handler("lose_exodii_trust_for_riot_gear", function()
    checked(ccb.services.factions.modify_reputation(ccb.services.types.id("faction", "exodii"), { trusts = -20 }))
end)

ccb.runtime.handler("lose_robofac_trust_for_riot_gear", function()
    checked(ccb.services.factions.modify_reputation(ccb.services.types.id("faction", "robofac"), { trusts = -20 }))
end)
track("mission_flag_Alonso_pants")
set_state("set_mission_flag_Doctor_rewarded_to_no", "mission_flag_Doctor_rewarded", "no")

ccb.runtime.handler("advance_world_dave_castle_stage_by_1", function()
    local stage = checked(variables.get_global_number("dave_castle_stage", { strict = true })).value or 0
    checked(variables.set_global("dave_castle_stage", stage + 1, { include_before = false }))
end)

advance_actor_progress("advance_favor_owed_to_u_robofac_merc_1_favor_by_1", "favor_owed_to_u_robofac_merc_1_favor", 1)

ccb.runtime.handler("reward_robofac_merc_trust", function(context)
    if context.giver then
        checked(ccb.services.npcs.modify_opinion(context.giver, { trust = 2 }))
    end
end)

ccb.runtime.handler("reward_robofac_merc_value", function(context)
    if context.giver then
        checked(ccb.services.npcs.modify_opinion(context.giver, { value = 2 }))
    end
end)

ccb.runtime.handler("reset_lighthouse_man_cleaning_count", function(context)
    if context.giver then
        checked(variables.set(context.giver, "count_cleaning_lighthouse_man", 0, { include_before = false }))
    end
end)

track("dialogue_intercom_completed_robofac_intercom_chop_shop")
track("dialogue_intercom_completed_robofac_intercom_circuit_safari")
set_world_progress("set_world_robofac_chop_shop_scientist_1_kill_orders_to_1", "robofac_chop_shop_scientist_1_kill_orders", 1)
set_world_progress("set_world_hub01_has_cbm_interface_tech_to_1", "hub01_has_cbm_interface_tech", 1)

ccb.runtime.handler("record_balthazar_solar_power", function()
    local power = checked(variables.get_global_number("balthazar_power", { strict = true })).value or 0
    checked(variables.set_global("balthazar_power", power + 20, { include_before = false }))
    local gain = checked(variables.get_global_number("balthazar_daily_power_gain", { strict = true })).value or 0
    checked(variables.set_global("balthazar_daily_power_gain", gain + 1, { include_before = false }))
    checked(variables.set_global("balthazar_solar_power", 1, { include_before = false }))
end)

local succession_mission_id = ccb.services.types.id("mission", "MISSION_CAMP_LEADERSHIP_CHANGE")

local function abandon_active_mission(character, mission_id)
    local offset = 0
    repeat
        local page = ccb.services.missions.active(character, { offset = offset, limit = 256 })
        for _, mission in ipairs(page.items) do
            if mission.id.value == mission_id then
                checked(ccb.services.missions.abandon(character, mission.token))
                return
            end
        end
        offset = offset + page.returned
    until not page.has_more
end

local function has_scheduled_hook(hook_id)
    local page = ccb.tasks.list("__ccb_hook_task", nil, 1024)
    for _, task in ipairs(page.items) do
        if type(task.payload) == "table" and task.payload.hook_id == hook_id then
            return true
        end
    end
    return false
end

hooks.define {
    id = "dda:mission_progress.check_faction_succession_cooldown",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local character = p.actor or ccb.services.characters.avatar()
        if not character or character.subtype ~= "avatar" then return end
        if not checked(ccb.services.missions.has_active(character, succession_mission_id)) then return end
        local now = ccb.services.time.now().turn
        local last = checked(variables.get_number(character, "timer_time_of_last_succession", { strict = true })).value or 0
        local cooldown = checked(variables.get_global_number("time_between_succession", { strict = true })).value or 0
        if now - last > cooldown then
            abandon_active_mission(character, "MISSION_CAMP_LEADERSHIP_CHANGE")
            checked(variables.remove(character, "time_of_last_succession", { include_before = false }))
            return
        end
        if not has_scheduled_hook("dda:mission_progress.check_faction_succession_cooldown") then
            hooks.schedule(ccb.services.random.native_int(5 * 60, 20 * 60),
                "dda:mission_progress.check_faction_succession_cooldown", { actor = character })
        end
    end,
}

hooks.define {
    id = "dda:mission_progress.start_faction_succession_cooldown",
    kind = "action",
    params = { actor = "character", mission = "any" },
    run = function(p)
        local now = ccb.services.time.now().turn
        local cooldown = checked(variables.get_global_number("time_between_succession", { strict = true })).value or 0
        local deadline = cooldown ~= 0 and ccb.services.time.point(now + math.modf(cooldown)) or nil
        checked(ccb.services.missions.set_deadline(p.mission, deadline))
        checked(variables.set(p.actor, "timer_time_of_last_succession", now, { include_before = false }))
        hooks.call("dda:mission_progress.check_faction_succession_cooldown", { actor = p.actor })
    end,
}

ccb.runtime.handler("start_faction_succession_cooldown", function(context)
    hooks.call("dda:mission_progress.start_faction_succession_cooldown", {
        actor = context.character,
        mission = context.mission,
    })
end)
