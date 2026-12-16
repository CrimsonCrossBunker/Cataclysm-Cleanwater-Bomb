-- Exodii and RoboFac faction, Balthazar, Barry, Pat AR, and recurring hooks migrated from eoc_exodii_robofac.lua.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services
local H = require("logic.shared.items_factions_helpers")

local ACTOR_PARAM = { actor = "creature?" }
local ACTOR_TARGET_PARAM = { actor = "creature?", target = "creature?" }
local ITEM_OR_ACTOR_PARAMS = { actor = "creature?", target = "creature?", target_item = "item?", item = "item?" }

local ARMOR_SETS = {
    robofac_armor_pieces_rig = { "robofac_armor_rig", "robofac_head_rig" },
    robofac_armor_pieces_basic = { "robofac_basic_mantle", "robofac_basic_skirt", "robofac_basic_vambraces", "robofac_basic_greaves", "robofac_basic_helmet" },
    robofac_armor_pieces_nomex = { "robofac_nomex_mantle", "robofac_nomex_skirt", "robofac_nomex_vambraces", "robofac_nomex_greaves", "robofac_nomex_helmet" },
    robofac_armor_pieces_kevlar = { "robofac_kevlar_mantle", "robofac_kevlar_skirt", "robofac_kevlar_vambraces", "robofac_kevlar_greaves", "robofac_kevlar_helmet" },
    robofac_armor_pieces_rubber = { "robofac_rubber_skirt", "robofac_rubber_vambraces", "robofac_rubber_greaves", "robofac_rubber_mantle", "robofac_rubber_helmet" },
    robofac_armor_pieces_military = { "robofac_military_skirt", "robofac_military_vambraces", "robofac_military_greaves", "robofac_military_mantle", "robofac_military_helmet" },
}

local ELECTRIC_SPECIES = { "ROBOT", "CYBORG", "ROBOT_FLYING", "LEECH_PLANT" }
local EXODII_ELECTRIC_TRAITS = { "EXODII_BODY_1", "EXODII_BODY_2", "EXODII_BODY_9" }

local PAT_AR_POIS = {
    { loc = "unvitrified_orchard", r = 3, flag = "robofac_pat_saw_vitrified", topic = "TALK_ROBOFAC_MERC_PAT_POI_unvitrified_orchard" },
    { loc = "LIXA_surface_1a", r = 3, flag = "robofac_pat_saw_lixa", topic = "TALK_ROBOFAC_MERC_PAT_POI_LIXA_surface_1a" },
    { loc = "temple_stairs", r = 3, flag = "robofac_pat_saw_strange_temple", topic = "TALK_ROBOFAC_MERC_PAT_POI_temple_stairs" },
    { loc = "mine_amigara_finale_central", r = 3, flag = "robofac_pat_saw_amigara", topic = "TALK_ROBOFAC_MERC_PAT_POI_mine_amigara_finale_central" },
    { loc = "highlands", r = 3, flag = "robofac_pat_saw_highlands", lost = "robofac_pat_lost_signal_highlands" },
    { loc = "exodii_base_x0y0z0", r = 5, flag = "robofac_pat_saw_exodii", topic = "TALK_ROBOFAC_MERC_PAT_POI_exodii_base_x0y0z0" },
    { loc = "microlab_portal_security1", r = 3, flag = "robofac_pat_saw_physics_lab", topic = "TALK_ROBOFAC_MERC_PAT_POI_microlab_portal_security1" },
    { loc = "labyrinth_entrance", r = 3, flag = "robofac_pat_saw_labyrinth", lost = "robofac_pat_lost_signal_labyrinth" },
    { loc = "corpse_surface", r = 3, flag = "robofac_pat_saw_monster_corpse", topic = "TALK_ROBOFAC_MERC_PAT_POI_corpse_surface" },
    { loc = "xedra_rural_church", r = 3, flag = "robofac_pat_saw_rural_church", topic = "TALK_ROBOFAC_MERC_PAT_POI_xedra_rural_church" },
    { loc = "morgantown_2b", r = 10, flag = "robofac_pat_saw_morgantown", topic = "TALK_ROBOFAC_MERC_PAT_POI_morgantown_2b_far" },
    { loc = "morgantown_2b", r = 2, skip_scan_list = true, flag = "robofac_pat_saw_morgantown_2", topic = "TALK_ROBOFAC_MERC_PAT_POI_morgantown_2b_close" },
    { loc = "cabin_3_reverberation", r = 3, flag = "robofac_pat_saw_cabin_reverb", lost = "robofac_pat_lost_signal_cabin_reverb" },
    { loc = "radio_tower_reverberation_mp3", r = 10, scan_r = 3, flag = "robofac_pat_saw_radio_tower_reverberation_mp3", topic = "TALK_ROBOFAC_MERC_PAT_POI_radio_tower_reverberation_mp3" },
    { loc = "mine_spiral_finale_s", r = 3, flag = "robofac_pat_saw_spiral_mine", topic = "TALK_ROBOFAC_MERC_PAT_POI_mine_spiral_finale_s" },
    { loc = "cabin_3_reverberation_hint", r = 10, scan_r = 3, flag = "robofac_pat_saw_cabin_reverb_hint", topic = "TALK_ROBOFAC_MERC_PAT_POI_cabin_3_reverberation_hint" },
    { loc = "radiosphere_radio_tower_top", r = 3, flag = "robofac_pat_saw_radiosphere", lost = "robofac_pat_lost_signal_radiosphere" },
    { loc = "string_dimension_crossroads", r = 3, flag = "robofac_pat_saw_string_dimension", lost = "robofac_pat_lost_signal_string_dimension" },
    { loc = "void_spider_lair", r = 3, flag = "robofac_pat_saw_spider_dimension", lost = "robofac_pat_lost_signal_spider_dimension" },
    { loc = "default_portal_storm_dungeon_overmap", r = 3, flag = "robofac_pat_saw_portal_storm_dungeon", lost = "robofac_pat_lost_signal_portal_storm_dungeon" },
}

local SCARLET_STORMS = {
    scarlet_storm_1 = true, scarlet_storm_2 = true, scarlet_storm_3 = true,
    scarlet_storm_4 = true, scarlet_storm_5 = true,
}

local function lock_robofac_intercom(actor)
    H.run_mapgen_update(H.creature_pos(actor), { "remove_robofac_intercom" }, "robofachq_surface_entrance")
    H.set_global("hub01_intercom_locked", 1)
end

local function make_robofac_hostile(actor)
    lock_robofac_intercom(actor)
    H.adjust_faction_standing("robofac", -100, "=")
    H.adjust_faction_standing("robofac_auxiliaries_chop_shop", -100, "=")
    H.adjust_faction_standing("robofac_auxiliaries", -100, "=")
end

hooks.define {
    id = "dda:exodii_robofac.balthazar_gone", kind = "action", params = ACTOR_PARAM,
    run = function(p)
        H.run_mapgen_update(H.creature_pos(H.resolve_actor(p)), { "remove_balthazar_intercom" }, "balthazar_bunker_01")
        H.set_global("balthazar_power", 0); H.set_global("balthazar_destroyed", 1); H.set_global("balthazar_daily_power_gain", 0)
        return true
    end,
}
hooks.define {
    id = "dda:exodii_robofac.balthazar_set_up_solar", kind = "action", params = ACTOR_PARAM,
    run = function(p)
        local pos = H.creature_pos(H.resolve_actor(p))
        H.run_mapgen_update(pos, { "balthazar_bunker_solar_panel_row_l" }, "balthazar_bunker_02")
        H.run_mapgen_update(pos, { "balthazar_bunker_solar_panel_row_r" }, "balthazar_bunker_03")
        H.set_global("balthazar_power", H.global_num("balthazar_power") + 20)
        H.set_global("balthazar_daily_power_gain", H.global_num("balthazar_daily_power_gain") + 1)
        H.set_global("balthazar_solar_power", 1)
        return true
    end,
}

local function can_barry_check_if_home() return H.global_num("barry_travelling_home") == 1 end
hooks.define {
    id = "dda:exodii_robofac.barry_check_if_home", kind = "action", params = ACTOR_PARAM,
    when = can_barry_check_if_home,
    run = function(p)
        if not can_barry_check_if_home() then return false end
        local barry = H.find_unique_npc("BARRY_MISSION")
        if barry then hooks.call("dda:exodii_robofac.barry_check_if_home_true_effect", { actor = barry, target = H.resolve_actor(p) }) end
        return true
    end,
}
hooks.define {
    id = "dda:exodii_robofac.barry_check_if_home_deactivate", kind = "action", params = ACTOR_PARAM,
    run = function(p)
        H.set_global("barry_travelling_home", 2)
        local actor = H.resolve_actor(p)
        if actor then H.set_var(actor, "eoc_deact:EOC_BARRY_CHECK_IF_HOME", 1) end
        return true
    end,
}
hooks.define {
    id = "dda:exodii_robofac.barry_leave", kind = "action", params = ACTOR_PARAM,
    run = function(p)
        local actor = H.resolve_actor(p)
        local loc = H.find_location(actor, { om_sel = { terrain = "horse_farm_isherwood_13" }, om_opts = { z = 0 } })
        if loc then H.set_global("invasion_map", loc); H.teleport(actor, loc, { force = true }) end
        H.run_mapgen_update(H.creature_pos(actor), { "remove_barry_and_company" }, "horse_farm_isherwood_13", "Isherwood Farm Mutable")
        return true
    end,
}
hooks.define {
    id = "dda:exodii_robofac.barry_teleport_home", kind = "action", params = ACTOR_TARGET_PARAM,
    run = function(p)
        local actor = H.resolve_actor(p)
        local loc = H.find_location(actor, {
            om_sel = { terrain = "horse_farm_isherwood_14" }, om_opts = { special_id = "Isherwood Farm Mutable", z = 0 },
            wsel = { kind = "terrain", id = H.safe_id("terrain", "t_dirt") }, wopts = { min_radius = 0, max_radius = 0, target_max_radius = 30 },
        })
        if loc then H.set_global("barry_return_home_map", loc); H.teleport(actor, loc) end
        return true
    end,
}
hooks.define {
    id = "dda:exodii_robofac.barry_travel_home", kind = "action", params = ACTOR_PARAM,
    run = function(p)
        local actor = H.resolve_actor(p)
        local pos = H.creature_pos(actor)
        if actor and pos then
            local omt = services.overmap.find_target(pos:project_to("omt"), "horse_farm_isherwood_14", { special = H.safe_id("overmap_special", "Isherwood Farm Mutable") })
            if omt then services.npcs.set_goal(actor, omt) end
        end
        return true
    end,
}
hooks.define {
    id = "dda:exodii_robofac.exodii_merchant_hates_hub_cyborgs", kind = "query", params = ACTOR_PARAM,
    run = function(p)
        local actor = H.resolve_actor(p)
        return H.has_bionic(actor, "bio_robofac_xmarm") or H.has_bionic(actor, "bio_robofac_xmleg")
            or H.has_bionic(actor, "bio_robofac_xmback") or H.has_bionic(actor, "bio_robofac_xmlens")
    end,
}

local function near_exodii_not_close(actor)
    return H.om_closest(actor, { types = { "exodii_base_x0y3z0" }, radius = 180, radius_z = 0 })
        and not H.near_om_loc(actor, "exodii_base_x0y3z0", 2)
end

local function near_evac_not_close(actor)
    return H.om_closest(actor, { types = { "evac_center_17" }, radius = 180, radius_z = 0 })
        and not H.near_om_loc(actor, "evac_center_17", 2)
end

hooks.define {
    id = "dda:exodii_robofac.exodii_fm_updates_recurrance_event_exodii", kind = "action", params = ACTOR_PARAM,
    when = function(p) return near_exodii_not_close(H.resolve_actor(p)) end,
    run = function(p)
        local actor = H.resolve_actor(p)
        if not near_exodii_not_close(actor) then return false end
        local days, pos = H.days_since_cataclysm(), H.creature_pos(actor)
        if days >= 60 and H.global_num("FM_exodii_caravan_placed") ~= 1 then
            H.set_global("FM_exodii_caravan_placed", 1)
            H.run_mapgen_update(pos, { "EXODII_FM_UPDATE_PLACE_TENTS" }, "exodii_base_x0y3z0")
        end
        if days >= 120 and H.global_num("FM_exodii_butte_building_placed") ~= 1 then
            H.set_global("FM_exodii_butte_building_placed", 1)
            H.run_mapgen_update(pos, { "EXODII_FM_UPDATE_PLACE_WAREHOUSE" }, "exo_base_safehouse_stone_0")
        end
        return true
    end,
}
hooks.define {
    id = "dda:exodii_robofac.exodii_fm_updates_recurrance_event_fm", kind = "action", params = ACTOR_PARAM,
    when = function(p) return near_evac_not_close(H.resolve_actor(p)) end,
    run = function(p)
        local actor = H.resolve_actor(p)
        if not near_evac_not_close(actor) then return false end
        if H.days_since_cataclysm() >= 360 and H.global_num("FM_exodii_autodoc_placed") ~= 1 then
            H.set_global("FM_exodii_autodoc_placed", 1)
            H.run_mapgen_update(H.creature_pos(actor), { "EXODII_FM_UPDATE_PLACE_AUTODOC" }, "evac_center_17")
        end
        return true
    end,
}
hooks.define {
    id = "dda:exodii_robofac.exodii_fm_update_build_base_at_exodii", kind = "action", params = ACTOR_PARAM,
    run = function(p)
        local actor = H.resolve_actor(p)
        if near_exodii_not_close(actor) then
            local pos = H.creature_pos(actor)
            H.set_global("FM_exodii_caravan_placed", 1)
            H.run_mapgen_update(pos, { "EXODII_FM_UPDATE_PLACE_TENTS" }, "exodii_base_x0y3z0")
            if H.global_num("exodii_FM_butte_building") == 1 then
                H.set_global("FM_exodii_butte_building_placed", 1)
                H.run_mapgen_update(pos, { "EXODII_FM_UPDATE_PLACE_WAREHOUSE" }, "exo_base_safehouse_stone_0")
            end
            return true
        end
        hooks.schedule(43200, "dda:exodii_robofac.exodii_fm_update_build_base_at_exodii", {}, { scope = "world" })
        return false
    end,
}
hooks.define {
    id = "dda:exodii_robofac.exodii_fm_update_place_autodoc", kind = "action", params = ACTOR_PARAM,
    run = function(p)
        local actor = H.resolve_actor(p)
        if near_evac_not_close(actor) then
            if H.global_num("exodii_FM_autodoc") == 1 then
                H.set_global("FM_exodii_autodoc_placed", 1)
                H.run_mapgen_update(H.creature_pos(actor), { "EXODII_FM_UPDATE_PLACE_AUTODOC" }, "evac_center_17")
            end
            return true
        end
        hooks.schedule(43200, "dda:exodii_robofac.exodii_fm_update_place_autodoc", {}, { scope = "world" })
        return false
    end,
}
hooks.define {
    id = "dda:exodii_robofac.exodii_hates_you", kind = "action", params = ACTOR_PARAM,
    run = function(p) H.adjust_faction_standing("exodii", -100, "="); H.grant_trait(H.resolve_actor(p), "EXODII_WRATH"); return true end,
}
hooks.define {
    id = "dda:exodii_robofac.exodii_merchant_exodize_cyberframe_done", kind = "action", params = ACTOR_PARAM,
    run = function(p) local actor = H.resolve_actor(p); if actor then services.characters.open_topic(actor, "TALK_EXODII_MERCHANT_Exodize_Cyberframe_done") end; return true end,
}
hooks.define {
    id = "dda:exodii_robofac.intercom_maybe_add_free_merchant_camp", kind = "action", params = ACTOR_TARGET_PARAM,
    run = function(p)
        local actor = H.resolve_actor(p)
        if H.global_num("free_merchants_hub_trade_route") == 1 then
            H.run_mapgen_update(H.creature_pos(actor), { "nest_robofac_add_free_merchant_camp" }, "robofachq_surface_parking")
            H.set_global("free_merchants_hub_trade_route", 2)
            H.add_effect(actor, "robofac_surveillance", 1209600)
            return true
        end
        H.add_effect(actor, "robofac_surveillance", 1209600)
        return false
    end,
}
local function can_spawn_armor_set(p) return type(p) == "table" and p.armor_type ~= nil end
hooks.define {
    id = "dda:exodii_robofac.intercom_spawn_armor_set", kind = "action", params = { actor = "creature?", target = "creature?", armor_type = "any?" },
    when = can_spawn_armor_set,
    run = function(p)
        if not can_spawn_armor_set(p) then return false end
        local actor = H.resolve_actor(p)
        for _, item_id in ipairs(ARMOR_SETS[tostring(p.armor_type)] or {}) do H.spawn_item(actor, item_id, 1, false, false, nil) end
        return true
    end,
}

local function check_is_electric(p)
    local tgt = H.resolve_target(p) or H.resolve_actor(p, false)
    if not tgt then return false end
    for i = 1, #ELECTRIC_SPECIES do
        if H.has_species(tgt, ELECTRIC_SPECIES[i]) then return true end
    end
    return H.has_flag(tgt, "ELECTRIC") or H.has_any_trait(tgt, EXODII_ELECTRIC_TRAITS) or H.has_effect(tgt, "absorbed_electric")
end

hooks.define {
    id = "dda:exodii_robofac.is_electric",
    kind = "action",
    params = ACTOR_TARGET_PARAM,
    when = check_is_electric,
    run = check_is_electric,
}

hooks.define {
    id = "dda:exodii_robofac.robofac_chop_shop_clean_up_mercs",
    kind = "action",
    params = ACTOR_PARAM,
    run = function(p)
        local pos = H.creature_pos(H.resolve_actor(p))
        for y = 0, 1 do
            for x = 0, 4 do
                H.run_mapgen_update(pos, { "remove_robofac_mercs" }, string.format("robofac_strip_mall_x%dy%d", x, y))
            end
        end
        return true
    end,
}

hooks.define {
    id = "dda:exodii_robofac.robofac_chop_shop_hates_you",
    kind = "action",
    params = ACTOR_PARAM,
    run = function(_p) H.adjust_faction_standing("robofac_auxiliaries_chop_shop", -100, "="); return true end,
}

hooks.define {
    id = "dda:exodii_robofac.robofac_hates_exodii_cyborgs",
    kind = "action",
    params = ACTOR_TARGET_PARAM,
    run = function(p)
        if H.days_since_cataclysm() >= 87 or H.global_num("ancilla_bionic_garage_placed") == 1 then
            make_robofac_hostile(H.resolve_actor(p))
        else
            H.adjust_faction_standing("robofac_auxiliaries_chop_shop", -100, "=")
        end
        return true
    end,
}

local function can_place_ancilla_autodoc() return H.global_num("ancilla_bar_exists") == 1 and H.global_num("ancilla_autodoc_placed") ~= 1 and H.days_since_cataclysm() >= 80 end
hooks.define {
    id = "dda:exodii_robofac.robofac_hq_place_ancilla_autodoc", kind = "action", params = ACTOR_PARAM,
    when = can_place_ancilla_autodoc,
    run = function(p)
        if not can_place_ancilla_autodoc() then return false end
        local actor = H.resolve_actor(p)
        H.run_mapgen_update(H.creature_pos(actor), { "robofachq_ancilla_bar_autodoc" }, "robofachq_subcc_a1")
        local loc = H.find_location(actor, { om_sel = { terrain = "robofachq_subcc_a1" } })
        if loc then H.set_global("ancilla_autodoc_loc", loc) end
        H.set_global("ancilla_autodoc_placed", 1); H.set_global("ancilla_autodoc_placed_when", services.turn())
        return true
    end,
}
local function can_place_ancilla_bar() return H.global_num("ancilla_bar_placed") ~= 1 and H.days_since_cataclysm() >= 60 end
hooks.define {
    id = "dda:exodii_robofac.robofac_hq_place_ancilla_bar", kind = "action", params = ACTOR_PARAM,
    when = can_place_ancilla_bar,
    run = function(p)
        if not can_place_ancilla_bar() then return false end
        local actor = H.resolve_actor(p)
        H.run_mapgen_update(H.creature_pos(actor), { "robofachq_ancilla_bar_basic" }, "robofachq_subcc_a2")
        local loc = H.find_location(actor, { om_sel = { terrain = "robofachq_subcc_a2" } })
        if loc then H.set_global("ancilla_bar_loc", loc) end
        H.set_global("ancilla_bar_exists", 1); H.set_global("ancilla_bar_placed", 1)
        hooks.call("dda:labs_dungeons.reroll_bar_mercs", { actor = actor })
        return true
    end,
}
local function can_place_ancilla_garage() return H.global_num("ancilla_autodoc_placed") == 1 and H.global_num("ancilla_bionic_garage_placed") ~= 1 and H.days_since_cataclysm() >= 87 end
hooks.define {
    id = "dda:exodii_robofac.robofac_hq_place_ancilla_bionic_garage", kind = "action", params = ACTOR_PARAM,
    when = can_place_ancilla_garage,
    run = function(p)
        if not can_place_ancilla_garage() then return false end
        local actor = H.resolve_actor(p)
        H.run_mapgen_update(H.creature_pos(actor), { "robofachq_ancilla_bionic_garage" }, "robofachq_surface_car_entrance")
        local loc = H.find_location(actor, { om_sel = { terrain = "robofachq_surface_car_entrance" } })
        if loc then H.set_global("ancilla_bionic_garage_loc", loc) end
        H.set_global("ancilla_bionic_garage_placed", 1)
        if not (H.var_num(actor, "hub01_completed_missions") >= 1) and H.has_trait(actor, "EXODII_CYBERFRAME_GENERIC") then make_robofac_hostile(actor) end
        return true
    end,
}
local function can_place_ancilla_fortress() return H.global_num("ancilla_fortress_placed") ~= 1 and H.days_since_cataclysm() >= 45 end
hooks.define {
    id = "dda:exodii_robofac.robofac_hq_place_ancilla_fortress", kind = "action", params = ACTOR_PARAM,
    when = can_place_ancilla_fortress,
    run = function(p)
        if not can_place_ancilla_fortress() then return false end
        H.run_mapgen_update(H.creature_pos(H.resolve_actor(p)), { "robofachq_ancilla_fortress_basic" }, "robofachq_meteorology2")
        H.set_global("ancilla_fortress_placed", 1)
        return true
    end,
}
local function can_place_hq_sandbags() return H.days_since_cataclysm() >= 20 end
hooks.define {
    id = "dda:exodii_robofac.robofac_hq_surface_sandbags", kind = "action", params = ACTOR_PARAM,
    when = can_place_hq_sandbags,
    run = function(p)
        if not can_place_hq_sandbags() then return false end
        local pos = H.creature_pos(H.resolve_actor(p))
        H.run_mapgen_update(pos, { "window_sandbags_meteorology1" }, "robofachq_meteorology1")
        H.run_mapgen_update(pos, { "window_sandbags_meteorology2" }, "robofachq_meteorology2")
        H.run_mapgen_update(pos, { "window_sandbags_surface_road2" }, "robofachq_surface_road2")
        return true
    end,
}
hooks.define { id = "dda:exodii_robofac.robofac_lock_intercom", kind = "action", params = ACTOR_TARGET_PARAM, run = function(p) lock_robofac_intercom(H.resolve_actor(p)); return true end }

hooks.define {
    id = "dda:exodii_robofac.robofac_pat_chatting_on_radio",
    kind = "action",
    params = ITEM_OR_ACTOR_PARAMS,
    run = function(p)
        local actor = H.resolve_actor(p)
        if H.global_num("robofac_pat_is_dead") ~= 1 and services.gameplay.environment.dimension() == "default" then
            H.set_var(actor, "robofac_pat_chatting_on_radio", "yes")
            if actor then services.characters.open_topic(actor, "TALK_ROBOFAC_MERC_PAT") end
            H.set_var(actor, "robofac_pat_chatting_on_radio", nil)
            return true
        end
        H.msg("You chirp Pat's frequency twice, but nobody responds.", "neutral", actor)
        return false
    end,
}

local function can_advance_cbm_knowledge()
    return H.global_num("ancilla_autodoc_placed") == 1 and H.global_num("robofac_exodii_cbm_knowledge") <= 99
end

hooks.define {
    id = "dda:exodii_robofac.robofac_scientist_garage_advance_exodii_cbm_knowledge",
    kind = "action",
    params = ACTOR_PARAM,
    when = can_advance_cbm_knowledge,
    run = function(_p)
        if not can_advance_cbm_knowledge() then return false end
        if H.global_num("robofac_chop_shop_scientist_1_is_dead") ~= 1 then
            H.set_global("robofac_exodii_cbm_knowledge", H.global_num("robofac_exodii_cbm_knowledge") + 1)
        end
        if H.global_num("ancilla_bionic_garage_placed") == 1 then
            H.set_global("robofac_exodii_cbm_knowledge", H.global_num("robofac_exodii_cbm_knowledge") + 1)
        end
        return true
    end,
}

local function can_record_labyrinth(p)
    local actor = H.resolve_actor(p, false)
    return actor ~= nil and H.is_avatar(actor) and services.gameplay.environment.dimension() == "default"
end

hooks.define {
    id = "dda:exodii_robofac.exodii_wrist_computer_record_labyrinth_location",
    kind = "action",
    params = ITEM_OR_ACTOR_PARAMS,
    when = can_record_labyrinth,
    run = function(p)
        if not can_record_labyrinth(p) then return false end
        local actor = H.resolve_actor(p, false)
        local weather = H.weather_id()
        local chance = (weather == "distant_portal_storm" and H.prob(1, 7200))
            or ((weather == "close_portal_storm" or weather == "portal_storm") and H.prob(1, 1200))
            or H.prob(1, 604800)
        local snap = H.char_snap(actor)
        if chance and snap and snap.creature and snap.creature.outside == true then
            H.set_global("labyrinth_access_points", H.global_num("labyrinth_access_points") + 1)
            H.msg(
                "Your Exodii wrist computer beeps and displays an unintelligible word.  It has recorded the extradimensional location of a Labyrinth.",
                "info", actor
            )
        end
        return true
    end,
}

local function can_pat_ar_scan(p)
    local actor = H.resolve_actor(p, false)
    if not (actor and H.is_avatar(actor)) then return false end
    if SCARLET_STORMS[H.weather_id()] then return true end
    local loc_ref = H.resolve_target(p)
    for i = 1, #PAT_AR_POIS do
        local poi = PAT_AR_POIS[i]
        if not poi.skip_scan_list and H.near_om_loc(loc_ref, poi.loc, poi.scan_r or poi.r, actor) then
            return true
        end
    end
    return false
end

hooks.define {
    id = "dda:exodii_robofac.pat_ar_scan",
    kind = "action",
    params = ITEM_OR_ACTOR_PARAMS,
    when = can_pat_ar_scan,
    run = function(p)
        if not can_pat_ar_scan(p) then return false end
        local actor = H.resolve_actor(p, false)
        local loc_ref = H.resolve_target(p)
        for i = 1, #PAT_AR_POIS do
            local poi = PAT_AR_POIS[i]
            if H.near_om_loc(loc_ref, poi.loc, poi.r, actor) and H.var_str(actor, poi.flag, "") ~= "yes" then
                if poi.topic then
                    services.characters.open_topic(actor, poi.topic)
                else
                    H.notice("Your comm is filled with static and your HUD glitches.", actor)
                    H.set_global(poi.lost, 1)
                end
                H.set_var(actor, poi.flag, "yes")
            end
        end
        local snap = H.char_snap(actor)
        if snap and snap.creature and snap.creature.outside == true
           and SCARLET_STORMS[H.weather_id()]
           and H.var_str(actor, "robofac_pat_saw_scarlet_storm", "") ~= "yes" then
            services.characters.open_topic(actor, "TALK_ROBOFAC_MERC_PAT_POI_scarlet_storm")
            H.set_var(actor, "robofac_pat_saw_scarlet_storm", "yes")
        end
        return true
    end,
}

local function can_robofac_surveillance(p)
    local actor = H.resolve_actor(p)
    return H.has_trait(actor, "PROF_HUB01_ANCILLIARY") or H.has_effect(actor, "robofac_surveillance")
end

hooks.define {
    id = "dda:exodii_robofac.robofac_surveillance",
    kind = "action",
    params = ACTOR_PARAM,
    when = can_robofac_surveillance,
    run = function(p)
        if not can_robofac_surveillance(p) then return false end
        local pos = H.creature_pos(H.resolve_actor(p))
        local mg = H.safe_id("monster", "mon_robofac_camspy") or H.safe_id("monster_group", "mon_robofac_camspy")
        if pos and mg then
            services.spawns.population(mg, pos, { count = 1, min_radius = 15, max_radius = 40, outdoor_only = true })
        end
        return true
    end,
}

local function can_balthazar_progress() return H.global_num("balthazar_destroyed") ~= 1 end

hooks.define {
    id = "dda:exodii_robofac.balthazar_check_progress",
    kind = "action",
    params = ACTOR_PARAM,
    when = can_balthazar_progress,
    run = function(p)
        if not can_balthazar_progress() then return false end
        local actor = H.resolve_actor(p)
        if H.global_num("balthazar_power") <= 0 then
            hooks.call("dda:exodii_robofac.balthazar_gone", { actor = actor })
        end
        if H.global_num("balthazar_solar_power") ~= 1 and H.global_num("balthazar_power") >= 50 then
            hooks.call("dda:exodii_robofac.balthazar_set_up_solar", { actor = actor })
        end
        return true
    end,
}

local function can_barry_arrived_home(p) return H.near_om_loc(H.resolve_actor(p), "horse_farm_isherwood_14", 0) end

hooks.define {
    id = "dda:exodii_robofac.barry_check_if_home_true_effect",
    kind = "action",
    params = ACTOR_TARGET_PARAM,
    when = can_barry_arrived_home,
    run = function(p)
        if not can_barry_arrived_home(p) then return false end
        local actor = H.resolve_actor(p)
        local loc = H.find_location(actor, {
            om_sel = { terrain = "horse_farm_isherwood_13" },
            om_opts = { special_id = "Isherwood Farm Mutable", z = 0 },
            wsel = { kind = "furniture", id = H.safe_id("furniture", "f_sofa") },
            wopts = { min_radius = 0, max_radius = 0, target_max_radius = 30 },
        })
        if loc then H.set_global("barry_return_home_map", loc); H.teleport(actor, loc, { force = true }) end
        hooks.schedule(25, "dda:exodii_robofac.barry_check_if_home_deactivate", {}, { scope = "world" })
        H.spawn_item(actor, "NC_Isherwood_Barry_equip", 1, true, true, nil)
        H.spawn_item(actor, "3006", H.rand_int(8, 16), false, false, nil)
        return true
    end,
}

local function should_run_exodii_fm_recurrence()
    return H.global_num("exodii_FM_negotiation_failed") ~= 1
        and (H.global_num("FM_exodii_caravan_placed") ~= 1
            or H.global_num("FM_exodii_butte_building_placed") ~= 1
            or H.global_num("FM_exodii_autodoc_placed") ~= 1)
end

hooks.define {
    id = "dda:exodii_robofac.exodii_fm_updates_recurrance",
    kind = "action",
    params = ACTOR_PARAM,
    when = should_run_exodii_fm_recurrence,
    run = function(p)
        if not should_run_exodii_fm_recurrence() then return false end
        local actor = H.resolve_actor(p)
        hooks.call("dda:exodii_robofac.exodii_fm_updates_recurrance_event_exodii", { actor = actor })
        hooks.call("dda:exodii_robofac.exodii_fm_updates_recurrance_event_fm", { actor = actor })
        return true
    end,
}

hooks.define {
    id = "dda:exodii_robofac.exodii_fm_updates",
    kind = "action",
    params = ACTOR_PARAM,
    run = function(p)
        local actor = H.resolve_actor(p)
        hooks.call("dda:exodii_robofac.exodii_fm_update_build_base_at_exodii", { actor = actor })
        hooks.call("dda:exodii_robofac.exodii_fm_update_place_autodoc", { actor = actor })
        return true
    end,
}

local function can_robofac_hq_update(p)
    local actor = H.resolve_actor(p)
    return H.om_closest(actor, { types = { "robofachq_surface_road1" }, radius = 180, radius_z = 0 })
        and not H.near_om_loc(actor, "robofachq_surface_road1", 4)
        and H.global_num("robofac_destroyed") ~= 1
end

hooks.define {
    id = "dda:exodii_robofac.robofac_hq_update_event", kind = "action", params = ACTOR_PARAM,
    when = can_robofac_hq_update,
    run = function(p)
        if not can_robofac_hq_update(p) then return false end
        local actor = H.resolve_actor(p)
        hooks.call("dda:exodii_robofac.robofac_hq_surface_sandbags", { actor = actor })
        hooks.call("dda:exodii_robofac.robofac_hq_place_ancilla_fortress", { actor = actor })
        hooks.call("dda:exodii_robofac.robofac_hq_place_ancilla_bar", { actor = actor })
        hooks.call("dda:exodii_robofac.robofac_hq_place_ancilla_autodoc", { actor = actor })
        hooks.call("dda:exodii_robofac.robofac_hq_place_ancilla_bionic_garage", { actor = actor })
        return true
    end,
}
local function can_chop_shop_report_to_hub() return H.global_num("robofac_chop_shop_scientist_1_is_dead") ~= 1 end
hooks.define {
    id = "dda:exodii_robofac.robofac_chop_shop_reported_you_to_hub", kind = "action", params = ACTOR_PARAM,
    when = can_chop_shop_report_to_hub,
    run = function(p)
        if not can_chop_shop_report_to_hub() then return false end
        H.adjust_faction_standing("robofac", -100, "=")
        hooks.call("dda:exodii_robofac.robofac_lock_intercom", { actor = H.resolve_actor(p) })
        return true
    end,
}
local function can_chop_shop_sci1_report() return H.global_num("robofac_chop_shop_scientist_1_is_dead") ~= 1 and H.global_num("robofac_chop_shop_scientist_1_kill_orders") ~= 1 end
hooks.define {
    id = "dda:exodii_robofac.robofac_chop_shop_scientist_1_reported_you_to_hub", kind = "action", params = ACTOR_PARAM,
    when = can_chop_shop_sci1_report,
    run = function(p)
        if not can_chop_shop_sci1_report() then return false end
        H.adjust_faction_standing("robofac_auxiliaries_chop_shop", -100, "=")
        H.adjust_faction_standing("robofac", -100, "=")
        hooks.call("dda:exodii_robofac.robofac_lock_intercom", { actor = H.resolve_actor(p) })
        return true
    end,
}
hooks.define {
    id = "dda:exodii_robofac.pat_ar_activate", kind = "action", params = ITEM_OR_ACTOR_PARAMS,
    run = function(p)
        local actor = H.resolve_actor(p)
        if H.global_num("robofac_pat_is_dead") == 1 then
            if H.prob(1, 1000) then H.msg("Your comm is eerily silent.", "neutral", actor) end
            return true
        end
        hooks.call("dda:exodii_robofac.pat_ar_scan", { actor = actor, target = H.resolve_target(p), target_item = H.resolve_item(p) })
        return false
    end,
}
hooks.define {
    id = "dda:exodii_robofac.balthazar_secubot_death", kind = "action", params = ACTOR_TARGET_PARAM,
    run = function(p)
        H.set_global("balthazar_power", H.global_num("balthazar_power") - 5)
        hooks.call("dda:exodii_robofac.balthazar_check_progress", { actor = H.resolve_actor(p) })
        return true
    end,
}
hooks.define {
    id = "dda:exodii_robofac.daily_balthazar_power", kind = "action", params = ACTOR_PARAM,
    run = function(p)
        H.set_global("balthazar_power", H.global_num("balthazar_power") + H.global_num("balthazar_daily_power_gain"))
        hooks.call("dda:exodii_robofac.balthazar_check_progress", { actor = H.resolve_actor(p) })
        return true
    end,
}
hooks.define {
    id = "dda:exodii_robofac.robofac_hq_update_recurrence", kind = "action", params = ACTOR_PARAM,
    run = function(p) hooks.call("dda:exodii_robofac.robofac_hq_update_event", { actor = H.resolve_actor(p) }); return true end,
}

local function can_pat_advanced_ar(p)
    local actor = H.resolve_actor(p, false)
    return actor ~= nil and H.is_avatar(actor)
end

hooks.define {
    id = "dda:exodii_robofac.pat_advanced_ar_activate",
    kind = "action",
    params = ITEM_OR_ACTOR_PARAMS,
    when = can_pat_advanced_ar,
    run = function(p)
        if not can_pat_advanced_ar(p) then return false end
        local actor = H.resolve_actor(p, false)
        if H.has_item(actor, "military_vis_aug_system_on") or H.has_item(actor, "robofac_head_rig_ar_on")
           or (H.has_item(actor, "integrated_ar") and H.has_trait(actor, "Hub01_CBM_Interface")) then
            hooks.call("dda:exodii_robofac.pat_ar_activate", { actor = actor, target = H.resolve_target(p), target_item = H.resolve_item(p) })
        end
        return true
    end,
}

hooks.define {
    id = "dda:exodii_robofac.start_balthazar_counters",
    kind = "action",
    params = ACTOR_PARAM,
    run = function(p)
        H.set_global("balthazar_power", 10)
        H.set_global("balthazar_daily_power_gain", H.rand_int(0, 2) - 1)
        hooks.call("dda:exodii_robofac.daily_balthazar_power", { actor = H.resolve_actor(p) })
        return true
    end,
}

ccb.runtime.handler("dda:ev_exodii_game_start", function(payload)
    local actors = (payload and payload.actors) or {}
    hooks.call("dda:exodii_robofac.start_balthazar_counters", { actor = actors.character or actors.avatar_id or services.characters.avatar() })
end)
ccb.runtime.on("game:game_start", "dda:ev_exodii_game_start")

hooks.every {
    id = "dda:exodii_robofac.barry_check_if_home",
    scope = "character",
    avatar_only = true,
    interval = 100,
    deact_key = "eoc_deact:EOC_BARRY_CHECK_IF_HOME",
    legacy_due_key = "__ccb_recurring_11981946611131368090",
}

for _, spec in ipairs({
    { id = "dda:exodii_robofac.robofac_surveillance", old_id = "robofac_surveillance", interval = function() return H.rand_int(86400, 604800) end },
    { id = "dda:exodii_robofac.daily_balthazar_power", old_id = "EOC_DAILY_BALTHAZAR_POWER", interval = 86400 },
    {
        id = "dda:exodii_robofac.exodii_fm_updates_recurrance",
        old_id = "EOC_EXODII_FM_UPDATES_RECURRANCE",
        interval = 86400,
        stop_when = function()
            return H.global_num("exodii_FM_negotiation_failed") == 1
                or (H.global_num("FM_exodii_caravan_placed") == 1 and H.global_num("FM_exodii_butte_building_placed") == 1 and H.global_num("FM_exodii_autodoc_placed") == 1)
        end,
    },
    { id = "dda:exodii_robofac.robofac_hq_update_recurrence", old_id = "EOC_ROBOFAC_HQ_UPDATE_RECURRENCE", interval = 43200 },
    { id = "dda:exodii_robofac.robofac_scientist_garage_advance_exodii_cbm_knowledge", old_id = "EOC_ROBOFAC_SCIENTIST_GARAGE_ADVANCE_EXODII_CBM_KNOWLEDGE", interval = 172800 },
}) do
    hooks.every {
        id = spec.id,
        scope = "world",
        interval = spec.interval,
        start_key = "eoc_glob_started:" .. spec.old_id,
        deact_key = "eoc_deact:" .. spec.old_id,
        stop_when = spec.stop_when,
    }
end
