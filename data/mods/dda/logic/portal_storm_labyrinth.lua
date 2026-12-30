--- Labyrinthine Structure, Safehouse updates, earth jaunt, and dimension portal hooks for dda.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.world_portal_helpers")
local services = ccb.services

local function is_driving(actor)
    local s = helpers.char_snap(actor)
    return s ~= nil and s.movement ~= nil and s.movement.driving == true
end

local function can_planar_travel(actor)
    return hooks.query("dda:portal_storm.condition_flag_dimensional_anchor", { actor = actor }) and not is_driving(actor)
end

local function travel_dimension(dim_id, actor, ok_msg, fail_msg)
    local dr = services.relocation.travel_to_dimension(dim_id, { npc_travel_radius = 0, npc_travel_filter = "none" })
    local accepted = dr and dr.ok and dr.value and dr.value.accepted
    if accepted and ok_msg then
        helpers.msg(ok_msg, "good", actor)
    elseif not accepted and fail_msg then
        helpers.msg(fail_msg, "bad", actor)
    end
    return accepted == true
end

local function ensure_safehouse_enclosure(actor)
    if not helpers.var_exists(actor, "safehouse_floor_portal_enclosure") then
        local pos = helpers.find_location(actor, {
            om_sel = "labyrinth_safehouse",
            om_opts = { special = helpers.safe_id("overmap_special", "labyrinth_safehouse"), create_special = true, z = 0 },
            wsel = { kind = "furniture", id = helpers.safe_id("furniture", "f_exodii_floor_portal_enclosure") },
            wopts = { target_max_radius = 250 },
        })
        if pos then
            helpers.set_var(actor, "safehouse_floor_portal_enclosure", pos)
        end
    end
    helpers.teleport(actor, helpers.get_tripoint(actor, "safehouse_floor_portal_enclosure"))
end

hooks.define {
    id = "dda:portal_storm.lixa_personal_computer",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if actor then
            services.characters.open_topic(actor, "LIXA_personal_computer_main")
        end
        return true
    end,
}

hooks.define {
    id = "dda:portal_storm.ls_computer",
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

for idx = 0, 3 do
    hooks.define {
        id = "dda:portal_storm.ls_bridge_control_deadend_1_passcode" .. idx,
        kind = "action",
        params = { actor = "creature?", target = "creature?" },
        returns = "boolean",
        run = function(p)
            local pos = helpers.creature_pos(helpers.resolve_actor(p))
            helpers.run_mapgen_update(pos, { "UM_Bridge_control_deadend_1_extend" })
            helpers.run_mapgen_update(pos, { "UM_LS_deadend_1_room" .. idx })
            return true
        end,
    }
end

for _, spec in ipairs({
    { id = "dda:portal_storm.ls_lock", update = "UM_LS_Lock" },
    { id = "dda:portal_storm.ls_unlock", update = "UM_LS_Unlock" },
}) do
    hooks.define {
        id = spec.id,
        kind = "action",
        params = { actor = "creature?", target = "creature?" },
        returns = "boolean",
        run = function(p)
            helpers.run_mapgen_update(helpers.creature_pos(helpers.resolve_actor(p)), { spec.update })
            return true
        end,
    }
end

hooks.define {
    id = "dda:portal_storm.ls_passcode_randomize",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function()
        helpers.set_global("LS_Passcode_Selector", helpers.rand_int(1, 3))
        return true
    end,
}

hooks.define {
    id = "dda:portal_storm.ls_passcode_selector",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        for idx = 3, 1, -1 do
            if helpers.global_num("LS_Passcode_Selector") == idx and helpers.has_trait(actor, "LS_Passcode_" .. idx) then
                helpers.set_global("LS_Passcode_Selector", helpers.global_num("LS_Passcode_Selector") - 1)
            end
        end
        return true
    end,
}

hooks.define {
    id = "dda:portal_storm.ls_passcode_generator",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    returns = "boolean",
    run = function(p)
        local sel = helpers.global_num("LS_Passcode_Selector")
        if sel >= 0 and sel <= 3 then
            helpers.run_mapgen_update(helpers.creature_pos(helpers.resolve_actor(p)), { "UM_LS_Passcode_Generator_" .. sel })
        end
        return true
    end,
}

-- Omit `when` because eligibility rolls 1/5 RNG.
hooks.define {
    id = "dda:portal_storm.ls_roll_for_string_dimension_encounter",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.prob(1, 5) and helpers.var_str(actor, "ls_used_holographic_shard") ~= "yes" then
            local loc = helpers.find_location(actor, {
                om_sel = "labyrinth_hall",
                om_opts = { special = helpers.safe_id("overmap_special", "labyrinthine_structure"), create_special = true, search_range = 20, min_distance = 5, random = true },
            })
            if loc then
                helpers.set_global("LS_STRING_DIMENSION_ENCOUNTER_LOC", loc)
                helpers.run_mapgen_update(loc, { "labyrinth_nl_string_dimension_encounter" })
            end
            return true
        end
        return false
    end,
}

for _, spec in ipairs({
    { id = "dda:portal_storm.ls_safehouse_update_autodoc_obelisk", update = "labyrinth_safehouse_autodoc_obelisk", flag = "nl_autodoc_obelisk_placed" },
    { id = "dda:portal_storm.ls_safehouse_update_boiler", update = "labyrinth_safehouse_boiler", flag = "nl_boiler_placed" },
    { id = "dda:portal_storm.ls_safehouse_update_living_space_1_obelisk", update = "labyrinth_safehouse_living_space_1_obelisk", flag = "nl_living_space_1_obelisk_placed" },
    { id = "dda:portal_storm.ls_safehouse_update_utility_space_obelisk", update = "labyrinth_safehouse_utility_space_obelisk", flag = "nl_utility_space_obelisk_placed" },
}) do
    hooks.define {
        id = spec.id,
        kind = "action",
        params = { actor = "creature?", target = "creature?" },
        returns = "boolean",
        run = function(p)
            local pos = helpers.find_location(helpers.resolve_actor(p), { om_sel = "labyrinth_safehouse" })
            if pos then
                helpers.set_global("LS_SAFEHOUSE_1", pos)
                helpers.run_mapgen_update(pos, { spec.update })
            end
            helpers.set_global(spec.flag, 1)
            return true
        end,
    }
end

-- Omit `when` on water cooler refill because else branch reschedules next poll.
hooks.define {
    id = "dda:portal_storm.ls_safehouse_water_cooler_refill_check",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local dim = services.gameplay.environment.dimension()
        if helpers.var_num(actor, "nl_safehouse_water_stock") < 5 and (dim == "netherum_labyrinth" or dim == "netherum_labyrinth_safehouse") then
            helpers.set_var(actor, "nl_safehouse_water_stock", helpers.var_num(actor, "nl_safehouse_water_stock") + 1)
            if dim == "netherum_labyrinth_safehouse" then
                helpers.notice("You hear water bubbling.", actor)
            end
            hooks.schedule(64800, "dda:portal_storm.ls_safehouse_water_cooler_refill_check", { actor = actor })
            return true
        end
        hooks.schedule(64800, "dda:portal_storm.ls_safehouse_water_cooler_refill_check", { actor = actor })
        return false
    end,
}

hooks.define {
    id = "dda:portal_storm.ls_safehouse_update_water_cooler",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local pos = helpers.find_location(actor, { om_sel = "labyrinth_safehouse" })
        if pos then
            helpers.set_global("LS_SAFEHOUSE_1", pos)
            helpers.run_mapgen_update(pos, { "labyrinth_safehouse_water_cooler" })
        end
        helpers.set_var(actor, "nl_safehouse_water_stock", 1)
        helpers.set_global("nl_water_cooler_placed", 1)
        hooks.schedule(64800, "dda:portal_storm.ls_safehouse_water_cooler_refill_check", { actor = actor })
        return true
    end,
}

hooks.define {
    id = "dda:portal_storm.ls_sd_enter_tunnel",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        ccb.presentation.notice(helpers.expand_text(
            services.translate("You smell something acrid, then your mind reels - you suddenly find yourself standing upon a landscape, yourself and it completely flat.  You try to find your footing."),
            actor
        ))
        travel_dimension("netherum_labyrinth", actor, "Zwoink.", "Nope!")
        local dst = helpers.find_location(actor, {
            om_sel = "labyrinth_string_dimension_tunnel_start",
            om_opts = { special = helpers.safe_id("overmap_special", "labyrinth_string_dimension_tunnel"), create_special = true, z = 0 },
            wsel = { kind = "furniture", id = helpers.safe_id("furniture", "f_exodii_lamp_string_warped") },
            wopts = { target_max_radius = 24 },
        })
        helpers.teleport(actor, dst)
        return true
    end,
}

local function enter_labyrinth_hall(actor)
    travel_dimension("netherum_labyrinth", actor, "Zwoink.", "Nope!")
    local portal = helpers.find_location(actor, {
        om_sel = "labyrinth_entrance",
        om_opts = { special = helpers.safe_id("overmap_special", "labyrinthine_structure"), create_special = true, z = 0 },
        wsel = { kind = "furniture", id = helpers.safe_id("furniture", "f_scrap_antenna") },
        wopts = { target_max_radius = 24 },
        adj = { dx = 1 },
    })
    if portal then
        helpers.set_global("original_labyrinth_portal_loc", portal)
        helpers.teleport(actor, portal, { force = true })
    end
end

-- Omit `when` on all LS/Safehouse/SD/earth_jaunt portal hooks because anchored/driving else branches send feedback.
hooks.define {
    id = "dda:portal_storm.test_portal_to_labyrinth_safehouse",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not can_planar_travel(actor) then
            helpers.notice("Something tickles at the edge of your senses.", actor)
            return false
        end
        ccb.presentation.notice(helpers.expand_text(services.translate("Kuhhh-wunk."), actor))
        services.relocation.travel_to_dimension("netherum_labyrinth_safehouse", { npc_travel_radius = 0, npc_travel_filter = "none" })
        local dst = helpers.find_location(actor, {
            om_sel = "labyrinth_safehouse",
            om_opts = { special = helpers.safe_id("overmap_special", "labyrinth_safehouse"), create_special = true, z = 0 },
            wsel = { kind = "furniture", id = helpers.safe_id("furniture", "f_exodii_floor_portal_enclosure") },
            wopts = { target_max_radius = 100 },
        })
        helpers.teleport(actor, dst)
        return true
    end,
}

hooks.define {
    id = "dda:portal_storm.ls_safehouse_exit_labyrinth",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not can_planar_travel(actor) then
            helpers.notice("You feel a prickle at the edge of your senses.", actor)
            return false
        end
        if helpers.var_str(actor, "traveled_safehouse_to_labyrinth") == "yes" then
            ccb.presentation.notice(helpers.expand_text(services.translate("Zworunk."), actor))
            travel_dimension("netherum_labyrinth_safehouse", actor, "Your surroundings warp and fold into a familiar place.", "You feel a prickle at the edge of your senses.")
            helpers.teleport(actor, helpers.get_tripoint(actor, "player_location_safehouse_before_labyrinth"), { force = true })
            services.gameplay.environment.clear_saved_dimension("netherum_labyrinth")
            services.gameplay.environment.clear_saved_dimension("netherum_labyrinth2")
        else
            services.relocation.travel_to_dimension("netherum_labyrinth_safehouse", { npc_travel_radius = 0, npc_travel_filter = "none" })
            ensure_safehouse_enclosure(actor)
            ccb.presentation.notice(helpers.expand_text(services.translate("The world around you folds in on itself - zwoink.  Then, you hear three soft chimes, and find yourself standing in a metal ring.  A tall, bulbous computer screen looms before you, slightly too tall to comfortably look at without craning your neck.  Text starts to populate the screen."), actor))
            services.characters.open_topic(actor, "COMP_labyrinthine_safehouse_computer_meeting")
        end
        return true
    end,
}

hooks.define {
    id = "dda:portal_storm.ls_safehouse_exit_labyrinth_temp",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not can_planar_travel(actor) then
            helpers.notice("You feel a prickle at the edge of your senses.", actor)
            return false
        end
        ccb.presentation.notice(helpers.expand_text(services.translate("Zworunk."), actor))
        local pos = helpers.creature_pos(actor)
        if pos then
            helpers.set_var(actor, "player_location_temp_labyrinth_return_loc", pos)
        end
        travel_dimension("netherum_labyrinth_safehouse", actor, "Your surroundings warp and fold into a familiar place.", "You feel a prickle at the edge of your senses.")
        helpers.teleport(actor, helpers.get_tripoint(actor, "player_location_safehouse_before_labyrinth"), { force = true })
        return true
    end,
}

hooks.define {
    id = "dda:portal_storm.ls_safehouse_teleport_to_labyrinth",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not can_planar_travel(actor) then
            helpers.notice("You feel a prickle at the edge of your senses.", actor)
            return false
        end
        ccb.presentation.notice(helpers.expand_text(services.translate("Zwoink."), actor))
        local pos = helpers.creature_pos(actor)
        if pos then
            helpers.set_var(actor, "player_location_safehouse_before_labyrinth", pos)
        end
        helpers.set_var(actor, "traveled_safehouse_to_labyrinth", "yes")
        enter_labyrinth_hall(actor)
        hooks.call("dda:portal_storm.ls_roll_for_string_dimension_encounter", { actor = actor })
        return true
    end,
}

hooks.define {
    id = "dda:portal_storm.ls_safehouse_teleport_to_labyrinth_reenter",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not can_planar_travel(actor) then
            helpers.notice("You feel a prickle at the edge of your senses.", actor)
            return false
        end
        ccb.presentation.notice(helpers.expand_text(services.translate("Zwoink."), actor))
        local pos = helpers.creature_pos(actor)
        if pos then
            helpers.set_var(actor, "player_location_safehouse_before_labyrinth", pos)
        end
        helpers.set_var(actor, "traveled_safehouse_to_labyrinth", "yes")
        local ret_dim = helpers.var_str(actor, "player_location_temp_labyrinth_return_dimension")
        if ret_dim == "netherum_labyrinth" or ret_dim == "netherum_labyrinth2" then
            travel_dimension(ret_dim, actor, "Zwoink.", "Nope!")
        end
        helpers.teleport(actor, helpers.get_tripoint(actor, "player_location_temp_labyrinth_return_loc"), { force = true })
        return true
    end,
}

local function define_labyrinth_entry(id, return_var, flag_var, reschedule_lights)
    hooks.define {
        id = id,
        kind = "action",
        params = { actor = "creature?", target = "creature?" },
        returns = "boolean",
        run = function(p)
            local actor = helpers.resolve_actor(p)
            if not can_planar_travel(actor) then
                helpers.notice("You feel a prickle at the edge of your senses.", actor)
                return false
            end
            local to_sh = helpers.var_str(actor, "traveled_to_labyrinth_safehouse") == "yes"
            ccb.presentation.notice(helpers.expand_text(services.translate("Zwoink."), actor))
            local pos = helpers.creature_pos(actor)
            if pos then
                helpers.set_var(actor, return_var, pos)
            end
            helpers.set_var(actor, flag_var, "yes")
            if to_sh then
                services.relocation.travel_to_dimension("netherum_labyrinth_safehouse", { npc_travel_radius = 0, npc_travel_filter = "none" })
                ensure_safehouse_enclosure(actor)
                if reschedule_lights then
                    services.time.reschedule("string_dimension_lights_on", services.time.duration_from_turns(0))
                end
            else
                enter_labyrinth_hall(actor)
                if reschedule_lights then
                    services.time.reschedule("string_dimension_lights_on", services.time.duration_from_turns(0))
                end
                hooks.call("dda:portal_storm.ls_roll_for_string_dimension_encounter", { actor = actor })
            end
            return true
        end,
    }
end

define_labyrinth_entry("dda:portal_storm.ls_sd_teleport_to_labyrinth", "player_location_string_dimension_before_labyrinth", "traveled_string_dimension_to_labyrinth", true)
define_labyrinth_entry("dda:portal_storm.ls_teleport_to_labyrinth", "player_location_home_before_labyrinth", "traveled_home_to_labyrinth", false)

hooks.define {
    id = "dda:portal_storm.ls_earth_jaunt_4hours",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not can_planar_travel(actor) then
            helpers.notice("You feel a prickle at the edge of your senses.", actor)
            return false
        end
        ccb.presentation.notice(helpers.expand_text(services.translate("Zworunk."), actor))
        travel_dimension("default", actor, "Your surroundings warp and fold into the recesses of the world you know.  For now.", "You feel a prickle at the edge of your senses.")
        local dst = helpers.find_location(actor, { om_sel = "field", om_opts = { search_range = 1000, min_distance = 0, random = true } })
        if dst then
            helpers.set_var(actor, "earth_jaunt_loc", dst)
            helpers.teleport(actor, dst, { force = true })
        end
        helpers.grant_trait(actor, "NL_MUTE")
        hooks.schedule(14400, "dda:portal_storm.ls_earth_jaunt_extraction", { actor = actor })
        return true
    end,
}

local function finish_collar_liberation(actor, text)
    helpers.lose_trait(actor, "NL_MUTE")
    helpers.lose_bionic(actor, "bio_nl_collar")
    helpers.add_bionic(actor, "bio_nl_collar_deactivated")
    ccb.presentation.notice(helpers.expand_text(services.translate(text), actor))
end

hooks.define {
    id = "dda:portal_storm.ls_earth_jaunt_extraction",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if hooks.query("dda:portal_storm.condition_flag_dimensional_anchor", { actor = actor }) then
            local pos = helpers.creature_pos(actor)
            local ter = pos and services.gameplay.environment.terrain_id(pos)
            if services.gameplay.environment.dimension() == "default"
                and not helpers.has_effect(actor, "VITRIFYING")
                and not helpers.has_effect(actor, "LIXA_unfolded_eff")
                and ter ~= "t_floor_warped"
                and not helpers.at_om_location(actor, "nether_glass")
                and not helpers.at_om_location(actor, "nether_glass_deep")
                and not helpers.at_om_location(actor, "microlab_portal_elevator_nether_glass") then
                ccb.presentation.notice(helpers.expand_text(services.translate("There is a tightening in your throat as the world folds in around you."), actor))
                services.relocation.travel_to_dimension("netherum_labyrinth_safehouse", { npc_travel_radius = 0, npc_travel_filter = "none" })
                helpers.teleport(actor, helpers.get_tripoint(actor, "safehouse_floor_portal_enclosure"))
                helpers.lose_trait(actor, "NL_MUTE")
                helpers.set_global("scenario_trapped_in_labyrinth_anchor_counter", 0)
            else
                finish_collar_liberation(actor, "Your body tenses in expectation of the tightening in your throat, but it doesn't come.  Your voice has returned, and you feel a bit lighter.")
            end
            return true
        end
        if helpers.global_num("scenario_trapped_in_labyrinth_anchor_counter") < 1440 then
            helpers.set_global("scenario_trapped_in_labyrinth_anchor_counter", helpers.global_num("scenario_trapped_in_labyrinth_anchor_counter") + 1)
            if helpers.prob(1, 2000) then
                helpers.notice("You feel mentally and physically liberated under the effects of the anchor.", actor)
            end
            if helpers.prob(1, 2000) then
                helpers.notice("Your neck feels less stiff.", actor)
            end
            if helpers.prob(1, 2000) then
                helpers.notice("You feel a tickle at the edge of your senses.", actor)
            end
            hooks.schedule(60, "dda:portal_storm.ls_earth_jaunt_extraction", { actor = actor })
        else
            finish_collar_liberation(actor, "You suddenly feel a sharp pinch in the nape of your neck.  Your voice has returned and you once again feel at home.")
        end
        return false
    end,
}
