--- Labs, dungeons, lab bot alarms, overmap triggers, and ambient underground hooks for dda.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.world_portal_helpers")
local services = ccb.services

local MIGO_OMTS = {
    "mi-go_portal", "mi-go_camp1", "mi-go_camp2", "mi-go_camp2-1", "mi-go_camp2-2",
    "mi-go_scout_tower_1", "mi-go_scout_tower_2", "mi-go_scout_tower_3", "mi-go_scout_tower_4",
    "barry_mi-go_scout_tower_1", "barry_mi-go_scout_tower_2", "barry_mi-go_scout_tower_3", "barry_mi-go_scout_tower_4",
}

local LABYRINTH_DIMS = {
    netherum_labyrinth = true,
    netherum_labyrinth2 = true,
    netherum_labyrinth_safehouse = true,
    scarlet = true,
}

local SEWER_OMTS = { "sewer", "pump_station_3", "pump_station_4", "pump_station_5" }
local CONCOURSE_CARDS = {
    "id_science_maintenance_yellow", "id_science_transport_1", "id_science_visitor_1",
    "id_science_maintenance_green", "id_science_maintenance_blue", "id_science_security_yellow",
    "id_science_security_magenta", "id_science_security_black", "id_science_mutagen_green",
    "id_science_mutagen_pink", "id_science_mutagen_cyan", "id_science_medical_red",
}

local function has_any_item(actor, items)
    for i = 1, #items do
        if helpers.has_item(actor, items[i]) then
            return true
        end
    end
    return false
end

local function near_any_omt(actor, omts, radius)
    for i = 1, #omts do
        if helpers.near_om_loc(actor, omts[i], radius) then
            return true
        end
    end
    return false
end

local function at_any_omt(actor, omts)
    for i = 1, #omts do
        if helpers.at_om_location(actor, omts[i]) then
            return true
        end
    end
    return false
end

-- Lab security alarms
local ALARMS = {
    {
        id = "dda:labs_dungeons.black_security_alarm",
        card = "id_science_security_black",
        updates = {
            { "toxic_gas_corridor", "underground_lab_central_-6W" },
            { "lab_security_corridor_c", "underground_lab_central_-6W" },
            { "lab_security_corridor_d", "underground_lab_central_-6E" },
        },
    },
    {
        id = "dda:labs_dungeons.blue_maintenance_alarm",
        card = "id_science_maintenance_blue",
        snippet = "lab_safety_maintenance_snippets",
        updates = {
            { "concrete_wall_o_lab_res_8_NW", "lab_2x2_cargo_NW" },
            { "concrete_wall_o_lab_res_8_NE", "lab_2x2_cargo_NE" },
        },
    },
    {
        id = "dda:labs_dungeons.blue_maintenance_alarm2",
        card = "id_science_maintenance_blue",
        snippet = "lab_safety_maintenance_snippets",
        updates = {
            { "lab_security_corridor_e", "underground_lab_central_-6W" },
            { "lab_security_corridor_f", "underground_lab_central_-6E" },
        },
    },
    {
        id = "dda:labs_dungeons.green_maintenance_alarm",
        card = "id_science_maintenance_green",
        snippet = "lab_safety_maintenance_snippets",
        updates = { { "bots_center_garage", "lab_CORE_2x1_EC_ground" } },
    },
    {
        id = "dda:labs_dungeons.green_researcher_alarm",
        card = "id_science_mutagen_green",
        updates = {
            { "bot_release_rearcher_green", "lab_res_8_NW" },
            { "bot_release_rearcher_green_2", "lab_res_8_NE" },
            { "bot_release_rearcher_green", "lab_res_8_NWD" },
        },
    },
    {
        id = "dda:labs_dungeons.yellow_maintenance_alarm",
        card = "id_science_maintenance_yellow",
        snippet = "lab_safety_maintenance_snippets",
        updates = {
            { "concrete_wall_o_lab_res_8_NW", "lab_res_8_NWD" },
            { "concrete_wall_o_lab_res_8_NE", "lab_res_8_NED" },
        },
    },
}

for _, cfg in ipairs(ALARMS) do
    hooks.define {
        id = cfg.id,
        kind = "action",
        params = { actor = "creature?", target = "creature?", spell_level = "number?" },
        returns = "boolean",
        run = function(p)
            local actor = helpers.resolve_actor(p)
            if helpers.has_item(actor, cfg.card) then
                helpers.notice("Hello, valued employee.", actor)
                if cfg.snippet then
                    services.messages.add(services.snippets.native_random(cfg.snippet) or "", "neutral")
                end
            else
                helpers.notice("Remain in place, unauthorized person.  Security has been activated.", actor)
                local pos = helpers.creature_pos(actor)
                for _, upd in ipairs(cfg.updates) do
                    helpers.run_mapgen_update(pos, { upd[1] }, upd[2])
                end
            end
            return true
        end,
    }
end

-- Simple mapgen / turret / BEM / scenario actions
hooks.define {
    id = "dda:labs_dungeons.balthazar_turret_death",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    returns = "boolean",
    run = function(p)
        helpers.set_global("balthazar_power", helpers.global_num("balthazar_power") - 2)
        hooks.call("dda:exodii_robofac.balthazar_check_progress", { actor = helpers.opt_actor(p) })
        return true
    end,
}

hooks.define {
    id = "dda:labs_dungeons.bem_anchor_seller_gone",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.run_mapgen_update(helpers.creature_pos(actor), { "nest_ancilla_bar_remove_BEM_anchor_seller" })
        return true
    end,
}

hooks.define {
    id = "dda:labs_dungeons.bem_human_sample_buy",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.run_mapgen_update(helpers.creature_pos(actor), { "EOC_BEM_HUMAN_SAMPLE_BUY_MAP" }, "robofachq_subline_a1")
        return true
    end,
}

hooks.define {
    id = "dda:labs_dungeons.lab_mutant_friends",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        helpers.creature_cast_spell(helpers.resolve_actor(p), "SPELL_ALLY_WITH_MUTANTS")
        return true
    end,
}

hooks.define {
    id = "dda:labs_dungeons.lab_mutant_no_mutagens",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.run_map_items(actor, {
            mode = "all",
            min_r = 0,
            max_r = 50,
            criteria = { { id = "box_small_plastic" } },
            on_item = function(item_handle)
                hooks.call("dda:random_encounters.delete_starter_mutagens", { actor = actor, target_item = item_handle })
            end,
        })
        return true
    end,
}

for _, id in ipairs({
    "dda:labs_dungeons.lixa_experiment_computer",
    "dda:labs_dungeons.msu14_computer",
    "dda:labs_dungeons.ret_comm_home",
    "dda:labs_dungeons.ret_comm_office",
    "dda:labs_dungeons.sd_computer",
    "dda:labs_dungeons.train_data_computer",
}) do
    hooks.define {
        id = id,
        kind = "action",
        params = { actor = "creature?", target = "creature?" },
        returns = "boolean",
        run = function(p)
            local target = helpers.resolve_target(p)
            if target then
                services.npcs.open_dialogue(target, helpers.resolve_actor(p))
            end
            return true
        end,
    }
end

hooks.define {
    id = "dda:labs_dungeons.lixa_presentation_computer",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if actor then
            services.characters.open_topic(actor, "LIXA_presentation_computer_main")
        end
        return true
    end,
}

hooks.define {
    id = "dda:labs_dungeons.prepper_1_computer",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if actor then
            services.characters.open_topic(actor, "COMP_PREPPER_1_MAIN")
        end
        return true
    end,
}

for _, spec in ipairs({
    { id = "dda:labs_dungeons.scenario_blood", update = "SCENARIO_BLOOD" },
    { id = "dda:labs_dungeons.scenario_fire", update = "SCENARIO_FIRE" },
    { id = "dda:labs_dungeons.scenario_smoke", update = "SCENARIO_SMOKE" },
}) do
    hooks.define {
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        returns = "boolean",
        run = function(p)
            helpers.run_mapgen_update(helpers.creature_pos(helpers.resolve_actor(p)), { spec.update })
            return true
        end,
    }
end

-- Map condition debug test
hooks.define {
    id = "dda:labs_dungeons.map_condition_test",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local origin = helpers.creature_pos(actor)
        if not origin then
            return false
        end
        if services.overmap.is_in_city(origin) == true then
            helpers.notice("Inside city", actor)
        else
            helpers.notice("Outside city", actor)
        end
        local dirs = {
            { name = "North", dx = 0, dy = -1 },
            { name = "East", dx = 1, dy = 0 },
            { name = "South", dx = 0, dy = 1 },
            { name = "West", dx = -1, dy = 0 },
        }
        for _, d in ipairs(dirs) do
            local pos = services.coords.tripoint_abs_ms(origin.x + d.dx, origin.y + d.dy, origin.z)
            local ter_msg = helpers.pos_terrain_has_flag(pos, "TRANSPARENT")
                and (d.name .. " terrain: TRANSPARENT")
                or (d.name .. " terrain: Not TRANSPARENT")
            local furn_msg = helpers.pos_furniture_has_flag(pos, "TRANSPARENT")
                and (d.name .. " furniture: TRANSPARENT")
                or (d.name .. " furniture: Not TRANSPARENT")
            helpers.notice(ter_msg, actor)
            helpers.notice(furn_msg, actor)
        end
        return true
    end,
}

-- OMT discovery events (migrated from event -> action; subscribed on avatar_enters_omt)
local OMT_DISCOVERY = {
    {
        id = "dda:labs_dungeons.have_u_been_to_migos",
        omts = MIGO_OMTS,
        var = "u_been_to_migos",
    },
    {
        id = "dda:labs_dungeons.barricaded_church_nearby",
        omts = { "xedra_rural_church_parking", "xedra_rural_church" },
        var = "knows_xedra_field_station_1",
    },
    {
        id = "dda:labs_dungeons.fishing_shack_nearby",
        omts = { "xedra_fishing_shack_0" },
        var = "knows_xedra_field_station_3",
    },
    {
        id = "dda:labs_dungeons.morgantown_nearby",
        omts = { "morgantown_forest_fence_s", "morgantown_forest_fence_corner", "morgantown_forest_fence_entry" },
        var = "knows_xedra_field_station_2",
    },
}

for _, spec in ipairs(OMT_DISCOVERY) do
    local function can_discover(p)
        local actor = helpers.resolve_actor(p)
        return near_any_omt(actor, spec.omts, 1) and helpers.var_str(actor, spec.var) ~= "yes"
    end
    -- Migo discovery uses radius 3
    if spec.var == "u_been_to_migos" then
        can_discover = function(p)
            local actor = helpers.resolve_actor(p)
            return near_any_omt(actor, spec.omts, 3) and helpers.var_str(actor, spec.var) ~= "yes"
        end
    end
    hooks.define {
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        when = can_discover,
        run = function(p)
            if not can_discover(p) then
                return false
            end
            helpers.set_var(helpers.resolve_actor(p), spec.var, "yes")
            return true
        end,
    }
end

-- Lab security / mutant room OMT checks (18 hooks)
local LAB_CHECKS = {
    { id = "dda:labs_dungeons.lab_1x1x2_res_8_check_maint", omt = "lab_1x1_RES_8_commons_MAINT", missing = { "id_science_maintenance_yellow" }, updates = { { "release_bots_3", "lab_1x1_RES_8_commons_MAINT" } } },
    { id = "dda:labs_dungeons.lab_1x1x2_res_8_check_sec", omt = "lab_1x1_RES_8_commons_SEC", missing = { "id_science_security_yellow" }, updates = { { "release_bots_3", "lab_1x1_RES_8_commons_SEC" } } },
    { id = "dda:labs_dungeons.lab_concourse_bot_release", omt = "lab_CORE_2x1_1DN", missing = CONCOURSE_CARDS, updates = { { "release_bots_concourse", "lab_CORE_2x1_1DN" } } },
    { id = "dda:labs_dungeons.lab_concourse_bot_release_2", omt = "lab_CORE_2x1_2DN", missing = CONCOURSE_CARDS, updates = { { "release_bots_concourse_2", "lab_CORE_2x1_2DN" } } },
    { id = "dda:labs_dungeons.lab_cyan_mutagen_check", omt = "lab_2x2_MUT_tier_2_NE", missing = { "id_science_mutagen_cyan" }, updates = { { "release_bots_5", "lab_2x2_MUT_tier_2_NE" } } },
    { id = "dda:labs_dungeons.lab_cyan_mutagen_check_2", omt = "lab_2x2_MUT_tier_2_NW_final_flr", missing = { "id_science_mutagen_cyan" }, updates = { { "release_bots_6", "lab_2x2_MUT_tier_2_NW_final_flr" } } },
    { id = "dda:labs_dungeons.lab_cyan_mutagen_check_3", omt = "lab_2x2_MUT_tier_2_SW", missing = { "id_science_mutagen_cyan" }, updates = { { "release_bots_7", "lab_2x2_MUT_tier_2_SW" } } },
    { id = "dda:labs_dungeons.lab_cyan_mutagen_check_4", omt = "lab_2x2_MUT_tier_2_SE", missing = { "id_science_mutagen_cyan" }, updates = { { "release_bots_8", "lab_2x2_MUT_tier_2_SE" } } },
    { id = "dda:labs_dungeons.lab_magenta_security_check", omt = "lab_security_z-5", missing = { "id_science_security_magenta" }, updates = { { "release_bots_4", "lab_security_z-5" } } },
    { id = "dda:labs_dungeons.lab_pink_mutagen_check", omt = "lab_2x2_MUT_tier_1_NE", missing = { "id_science_mutagen_pink" }, updates = { { "release_bots_5", "lab_2x2_MUT_tier_1_NE" } } },
    { id = "dda:labs_dungeons.lab_pink_mutagen_check_2", omt = "lab_2x2_MUT_tier_1_NW", missing = { "id_science_mutagen_pink" }, updates = { { "release_bots_6", "lab_2x2_MUT_tier_1_NW" } } },
    { id = "dda:labs_dungeons.lab_pink_mutagen_check_3", omt = "lab_2x2_MUT_tier_1_SW", missing = { "id_science_mutagen_pink" }, updates = { { "release_bots_7", "lab_2x2_MUT_tier_1_SW" } } },
    { id = "dda:labs_dungeons.lab_pink_mutagen_check_4", omt = "lab_2x2_MUT_tier_1_SE", missing = { "id_science_mutagen_pink" }, updates = { { "release_bots_8", "lab_2x2_MUT_tier_1_SE" } } },
    { id = "dda:labs_dungeons.lab_security_check", omt = "lab_1x1x2_RES_8_apartments_lower", missing = { "id_science_medical_red" }, updates = { { "release_the_bots", "lab_health_z-3_A" } } },
    {
        id = "dda:labs_dungeons.lab_security_check_surface_1",
        omt = "lab_CORE_2x1_WC_ground",
        missing = { "id_science_maintenance_green" },
        updates = { { "release_bots_garage", "lab_security_z0" }, { "open_walls_garage", "lab_CORE_2x1_WC_ground" } },
    },
    { id = "dda:labs_dungeons.lab_security_check_surface_2", omt = "lab_res_8_SWD_ground", missing = { "id_science_maintenance_green" }, updates = { { "release_the_bots_2", "lab_res_8_SED_ground" } } },
    { id = "dda:labs_dungeons.lab_security_check_surface_3", omt = "lab_res_8_SWU_ground", missing = { "id_science_maintenance_green" }, updates = { { "release_the_bots_2", "lab_res_8_SEU_ground" } } },
}

for _, spec in ipairs(LAB_CHECKS) do
    local function can_run(p)
        local actor = helpers.resolve_actor(p)
        return helpers.at_om_location(actor, spec.omt) and not has_any_item(actor, spec.missing)
    end
    hooks.define {
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        when = can_run,
        run = function(p)
            if not can_run(p) then
                return false
            end
            local pos = helpers.creature_pos(helpers.resolve_actor(p))
            for _, upd in ipairs(spec.updates) do
                helpers.run_mapgen_update(pos, { upd[1] }, upd[2])
            end
            return true
        end,
    }
end

local function can_magenta_drop(p)
    local actor = helpers.resolve_actor(p)
    return helpers.at_om_location(actor, "lab_security_z-1")
        and helpers.has_item(actor, "id_science_security_yellow")
        and helpers.var_str(actor, "check_trap_trigger_valid_security_employee") ~= "yes"
end

hooks.define {
    id = "dda:labs_dungeons.lab_check_magenta_security_drop",
    kind = "action",
    params = { actor = "creature?" },
    when = can_magenta_drop,
    run = function(p)
        if not can_magenta_drop(p) then
            return false
        end
        local actor = helpers.resolve_actor(p)
        helpers.run_mapgen_update(helpers.creature_pos(actor), { "magenta_security_card_spawn" }, "lab_security_z-1")
        helpers.set_var(actor, "check_trap_trigger_valid_security_employee", "yes")
        return true
    end,
}

-- Recurring Refugee Center / Caravan / Ancilla / Theresa / Ambient / Labyrinth hooks
local function can_rc_add(actor, timer_var, denom)
    return helpers.var_str(actor, "mission_flag_FMShopkeep_Mission1") == "yes"
        and not services.gameplay.environment.is_night()
        and helpers.time_since(helpers.var_num(actor, timer_var), 1) >= (denom == 15 and 259200 or 86400)
        and helpers.near_om_loc(actor, "evac_center_13", 30)
        and not helpers.near_om_loc(actor, "evac_center_13", 2)
        and helpers.prob(1, denom)
end

local function can_rc_remove(actor, timer_var, global_flag)
    return (helpers.time_since(helpers.var_num(actor, timer_var), 1) > 21600 or services.gameplay.environment.is_night())
        and helpers.global_num(global_flag) == 1
        and not helpers.near_om_loc(actor, "evac_center_13", 2)
end

-- No `when` on JohnBailey_add / Shoppers_add because eligibility includes RNG roll.
hooks.define {
    id = "dda:labs_dungeons.randenc_rc_johnbailey_add",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not can_rc_add(actor, "timer_JohnBailey_RandEnc", 15) then
            return false
        end
        helpers.run_mapgen_update(helpers.creature_pos(actor), { "nest_RandEnc_RC_JohnBailey_add" }, "evac_center_13")
        helpers.set_var(actor, "timer_JohnBailey_RandEnc", services.turn())
        local pos = helpers.find_location(actor, { om_sel = "evac_center_13" })
        if pos then
            helpers.set_global("randenc_johnbailey_loc", pos)
        end
        helpers.set_global("RC_JohnBailey_visiting", 1)
        return true
    end,
}

hooks.define {
    id = "dda:labs_dungeons.randenc_rc_johnbailey_remove",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    when = function(p)
        return can_rc_remove(helpers.resolve_actor(p), "timer_JohnBailey_RandEnc", "RC_JohnBailey_visiting")
    end,
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not can_rc_remove(actor, "timer_JohnBailey_RandEnc", "RC_JohnBailey_visiting") then
            return false
        end
        helpers.run_mapgen_update(helpers.get_global_tripoint("randenc_johnbailey_loc"), { "nest_RandEnc_RC_Shoppers_remove" }, "evac_center_13")
        helpers.set_global("RC_JohnBailey_visiting", 0)
        return true
    end,
}

hooks.define {
    id = "dda:labs_dungeons.randenc_rc_shoppers_add",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not can_rc_add(actor, "timer_RC_Shoppers_RandEnc", 10) then
            return false
        end
        helpers.run_mapgen_update(helpers.creature_pos(actor), { "nest_RandEnc_RC_Shoppers_add" }, "evac_center_13")
        helpers.set_var(actor, "timer_RC_Shoppers_RandEnc", services.turn())
        local pos = helpers.find_location(actor, { om_sel = "evac_center_13" })
        if pos then
            helpers.set_global("randenc_shoppers_loc", pos)
        end
        helpers.set_global("RC_Shoppers_visiting", 1)
        return true
    end,
}

hooks.define {
    id = "dda:labs_dungeons.randenc_rc_shoppers_remove",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    when = function(p)
        return can_rc_remove(helpers.resolve_actor(p), "timer_RC_Shoppers_RandEnc", "RC_Shoppers_visiting")
    end,
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not can_rc_remove(actor, "timer_RC_Shoppers_RandEnc", "RC_Shoppers_visiting") then
            return false
        end
        helpers.run_mapgen_update(helpers.get_global_tripoint("randenc_shoppers_loc"), { "nest_RandEnc_RC_Shoppers_remove" }, "evac_center_13")
        helpers.set_global("RC_Shoppers_visiting", 0)
        return true
    end,
}

local function can_randenc_remove(p)
    if helpers.global_num("RandEnc") ~= 1 then
        return false
    end
    local omt = helpers.global_str("random_encounter_omt")
    if omt == "" then
        return false
    end
    local actor = helpers.resolve_actor(p)
    return helpers.time_since(helpers.var_num(actor, "timer_caravan_RandEnc"), 1) > 3600
        and not helpers.near_om_loc(actor, omt, 2)
end

hooks.define {
    id = "dda:labs_dungeons.randenc_remove",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    when = can_randenc_remove,
    run = function(p)
        if not can_randenc_remove(p) then
            return false
        end
        helpers.run_mapgen_update(
            helpers.get_global_tripoint("randenc_loc"),
            { helpers.global_str("random_encounter_map_remove") },
            helpers.global_str("random_encounter_omt")
        )
        helpers.set_global("RandEnc", 0)
        return true
    end,
}

local function can_reroll_mercs(p)
    local actor = helpers.resolve_actor(p)
    return helpers.global_num("ancilla_bar_exists") == 1
        and not helpers.near_om_loc(actor, "robofachq_subcc_a2", 1)
end

hooks.define {
    id = "dda:labs_dungeons.reroll_bar_mercs",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    when = can_reroll_mercs,
    run = function(p)
        if not can_reroll_mercs(p) then
            return false
        end
        local loc = helpers.get_global_tripoint("ancilla_bar_loc")
        helpers.run_mapgen_update(loc, { "nest_ancilla_bar_remove_BEMs" }, "robofachq_subcc_a2")
        helpers.run_mapgen_update(loc, { "nest_ancilla_bar_place_BEMs" }, "robofachq_subcc_a2")
        return true
    end,
}

for _, spec in ipairs({
    { id = "dda:labs_dungeons.ambient_lab_subway", omt = "lab_subway", snippet = "<AMBIENT_LAB_SUBWAY>" },
    { id = "dda:labs_dungeons.ambient_sewer", omt = "sewer", snippet = "<AMBIENT_SEWER>" },
    { id = "dda:labs_dungeons.ambient_subway", omt = "subway", snippet = "<AMBIENT_SUBWAY>" },
}) do
    local function can_amb(p)
        return helpers.at_om_location(helpers.resolve_actor(p), spec.omt)
    end
    hooks.define {
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        returns = "boolean",
        when = can_amb,
        run = function(p)
            if not can_amb(p) then
                return false
            end
            services.messages.add(services.snippets.native_random(spec.snippet) or "", "neutral")
            return true
        end,
    }
end

local function can_sewer_debuff(p)
    return at_any_omt(helpers.resolve_actor(p), SEWER_OMTS)
end

hooks.define {
    id = "dda:labs_dungeons.sewer_morale_debuff",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    when = can_sewer_debuff,
    run = function(p)
        if not can_sewer_debuff(p) then
            return false
        end
        local actor = helpers.resolve_actor(p)
        services.messages.add(services.snippets.native_random("<SEWER_MORALE_DEBUFF>") or "", "neutral")
        if helpers.has_trait(actor, "SQUEAMISH") then
            helpers.add_morale(actor, "morale_hates_sewer", -20, -40, 3600, 3600)
        else
            helpers.add_morale(actor, "morale_dislikes_sewer", -10, -20, 3600, 3600)
        end
        return true
    end,
}

local function can_trapped_labyrinth(p)
    local actor = helpers.resolve_actor(p)
    local dim = services.gameplay.environment.dimension()
    return helpers.var_str(actor, "scenario_trapped_in_labyrinth") == "yes"
        and not helpers.has_trait(actor, "NL_MUTE")
        and helpers.has_bionic(actor, "bio_nl_collar")
        and not LABYRINTH_DIMS[dim]
end

hooks.define {
    id = "dda:labs_dungeons.scenario_trapped_in_labyrinth_recurring",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    when = can_trapped_labyrinth,
    run = function(p)
        if not can_trapped_labyrinth(p) then
            return false
        end
        local actor = helpers.resolve_actor(p)
        helpers.lose_bionic(actor, "bio_nl_collar")
        helpers.add_bionic(actor, "bio_nl_collar_deactivated")
        ccb.presentation.notice(helpers.expand_text(
            services.translate("You feel very far away from AltarOS and the labyrinthine structures it inhabits.  Freedom feels within reach."),
            actor
        ))
        return true
    end,
}

local function can_theresa_remove(p)
    local actor = helpers.resolve_actor(p)
    return helpers.var_str(actor, "general_completed_theresa_going_away") == "yes"
        and helpers.near_om_loc(actor, "godco_3", 12)
end

hooks.define {
    id = "dda:labs_dungeons.theresa_remove",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    when = can_theresa_remove,
    run = function(p)
        if not can_theresa_remove(p) then
            return false
        end
        local actor = helpers.resolve_actor(p)
        helpers.run_mapgen_update(helpers.creature_pos(actor), { "theresa_remove" }, "godco_3")
        helpers.set_var(actor, "general_completed_theresa_going_away", nil)
        helpers.set_var(actor, "general_completed_theresa_gone", "yes")
        return true
    end,
}

-- Event bridge: game:avatar_enters_omt
local ENTER_OMT_HOOKS = {
    "dda:labs_dungeons.barricaded_church_nearby",
    "dda:labs_dungeons.fishing_shack_nearby",
    "dda:labs_dungeons.have_u_been_to_migos",
    "dda:labs_dungeons.morgantown_nearby",
    "dda:labs_dungeons.lab_check_magenta_security_drop",
}
for _, spec in ipairs(LAB_CHECKS) do
    ENTER_OMT_HOOKS[#ENTER_OMT_HOOKS + 1] = spec.id
end

ccb.runtime.on("game:avatar_enters_omt", function(payload)
    local actor = (type(payload) == "table" and payload.character) or services.characters.avatar()
    if not actor then
        return
    end
    for i = 1, #ENTER_OMT_HOOKS do
        hooks.call(ENTER_OMT_HOOKS[i], { actor = actor })
    end
end)

-- Recurring schedules (preserving eoc_glob_started / eoc_deact / __ccb_recurring_* save keys)
helpers.register_char_recurring({
    {
        hook = "dda:labs_dungeons.scenario_trapped_in_labyrinth_recurring",
        interval = 43200,
        deact_key = "eoc_deact:scenario_trapped_in_labyrinth_recurring",
        legacy_due_key = "__ccb_recurring_8422811612247969906",
    },
    {
        hook = "dda:labs_dungeons.sewer_morale_debuff",
        interval = { 1200, 3600 },
        deact_key = "eoc_deact:sewer_morale_debuff",
        legacy_due_key = "__ccb_recurring_7284497120317201706",
    },
})

helpers.register_world_recurring({
    { hook = "dda:labs_dungeons.randenc_remove", interval = 200, start_key = "eoc_glob_started:EOC_RandEnc_remove", deact_key = "eoc_deact:EOC_RandEnc_remove" },
    { hook = "dda:labs_dungeons.randenc_rc_shoppers_add", interval = 3000, start_key = "eoc_glob_started:EOC_RandEnc_RC_Shoppers_add", deact_key = "eoc_deact:EOC_RandEnc_RC_Shoppers_add" },
    { hook = "dda:labs_dungeons.randenc_rc_shoppers_remove", interval = 200, start_key = "eoc_glob_started:EOC_RandEnc_RC_Shoppers_remove", deact_key = "eoc_deact:EOC_RandEnc_RC_Shoppers_remove" },
    { hook = "dda:labs_dungeons.randenc_rc_johnbailey_add", interval = 3200, start_key = "eoc_glob_started:EOC_RandEnc_RC_JohnBailey_add", deact_key = "eoc_deact:EOC_RandEnc_RC_JohnBailey_add" },
    { hook = "dda:labs_dungeons.randenc_rc_johnbailey_remove", interval = 200, start_key = "eoc_glob_started:EOC_RandEnc_RC_JohnBailey_remove", deact_key = "eoc_deact:EOC_RandEnc_RC_JohnBailey_remove" },
    { hook = "dda:labs_dungeons.ambient_subway", interval = { 3600, 7200 }, start_key = "eoc_glob_started:ambient_subway", deact_key = "eoc_deact:ambient_subway" },
    { hook = "dda:labs_dungeons.ambient_lab_subway", interval = { 3600, 7200 }, start_key = "eoc_glob_started:ambient_lab_subway", deact_key = "eoc_deact:ambient_lab_subway" },
    { hook = "dda:labs_dungeons.ambient_sewer", interval = { 3600, 7200 }, start_key = "eoc_glob_started:ambient_sewer", deact_key = "eoc_deact:ambient_sewer" },
    {
        hook = "dda:labs_dungeons.theresa_remove",
        interval = 100,
        start_key = "eoc_glob_started:theresa_remove",
        deact_key = "eoc_deact:theresa_remove",
        stop_when = function()
            local av = services.characters.avatar()
            return av ~= nil and helpers.var_str(av, "general_completed_theresa_gone") == "yes"
        end,
    },
    { hook = "dda:labs_dungeons.reroll_bar_mercs", interval = 43200, start_key = "eoc_glob_started:EOC_reroll_bar_mercs", deact_key = "eoc_deact:EOC_reroll_bar_mercs" },
})
