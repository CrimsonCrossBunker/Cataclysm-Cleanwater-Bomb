local ccb = require("ccb")
local hooks = require("ccb_hooks")
local weather_glamour = require("logic.shared.weather_glamour")
local core = require("logic.shared.core")
local chrono_state = require("logic.shared.chronomancer_state")
local services = ccb.services

local SI_PRE_TELEPORT_SPELLS = {
    xedra_chronomancer_revert_location = true,
    sylph_wind_translocation_spell = true,
    homullus_road_translocate_spell = true,
    arvore_forest_translocate = true,
    ierde_tunnel_translocation_spell = true,
    changeling_teleport_home_spell = true,
}

local function is_on_sky_island(actor)
    local z = core.creature_z(actor)
    if (core.at_om_location(actor, "open_air") or core.near_om_loc(actor, "sky_island_subcore", 1)) and z == 6 then
        return true
    end
    if core.near_om_loc(actor, "sky_island_core", 1) and z == 7 then
        return true
    end
    if core.at_om_location(actor, "open_air") and (z == 8 or z == 9) then
        return true
    end
    return false
end

hooks.define({
    id = "xedra:conditions.no_fun_check",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_trait_bool(actor, "VAMPIRE_WEAKNESS_NO_FUN") then
            return core.deact_char(actor, "eoc_deact:EOC_NO_FUN_CHECK")
        end
        if not core.has_effect(actor, "effect_drank_blood_recently") then
            core.remove_morale(actor, "morale_vw_no_fun")
            local neg = math.floor(-(15 + core.char_val_extra(actor, "morale")))
            core.set_var(actor, "morale_vw_no_fun", -neg)
            core.add_morale(actor, "morale_vw_no_fun", neg, neg, 3600, 3600)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:conditions.absit_invidia_salt",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_trait_bool(actor, "perk_absit_invidia") then
            core.remove_effect(actor, "effect_evil_eye")
            core.msg("You toss the salt over your shoulder and mutter under your breath the words that you remember from your childhood.", "mixed", actor)
            return true
        end
        core.msg("You toss the salt over your shoulder.  Hey, any luck you can get, right?", "mixed", actor)
        return false
    end,
})

hooks.define({
    id = "xedra:conditions.perk_gracken_friendship_aggression_adjustment",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        core.set_char_val_extra(core.resolve_actor(p), "anger", 9, "+=")
        return true
    end,
})

hooks.define({
    id = "xedra:conditions.return_summons",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local target = core.resolve_target(p)
        local pos_nearby = core.find_location(target, nil, nil, nil, { min_radius = 1, max_radius = 7, passable_only = true })
        core.teleport_actor(actor, pos_nearby)
        return true
    end,
})

hooks.define({
    id = "xedra:paraclesians.salamander_near_fire_check_spellbook",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_trait_bool(actor, "SALAMANDER") then
            hooks.call("xedra:paraclesians.salamander_near_fire_check", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:cybernetics.wake_up_from_sleep_shield",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_effect(actor, "effect_sleep_shield") then
            core.remove_effect(actor, "effect_sleep_shield")
            core.teleport_actor(actor, core.var_tripoint(actor, "SLEEP_SHIELD_location"), { force = true })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:conditions.wants_to_talk",
    kind = "action",
    params = { actor = "creature?", target = "creature?", effect = "string?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local target = core.resolve_target(p)
        if core.is_npc(actor) and type(p) == "table" and p.effect == "effect_wants_to_talk" then
            core.remove_effect(actor, "effect_wants_to_talk")
            if not core.has_trait_bool(actor, "FINAL_DISCUSSION") then
                core.grant_trait(actor, "FINAL_DISCUSSION")
                if target then
                    services.npcs.request_talk(target)
                end
            else
                core.msg("You cannot lead this person to talk to you anymore.", "neutral", actor)
            end
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:conditions.winch_initial",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local pos = core.find_location(actor, nil, nil, nil, { min_radius = 0, max_radius = 0 })
        if pos then
            core.set_var(actor, "winch_teleport", pos)
        end
        core.msg("You draw coordinates in a constructed beam.", "good", actor)
        return true
    end,
})

hooks.define({
    id = "xedra:teleportation.winch_teleport",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        core.teleport_actor(actor, core.var_tripoint(actor, "winch_teleport"))
        core.schedule(1, "xedra:teleportation.xe_si_post_teleport_followup", { actor = actor })
        return true
    end,
})

hooks.define({
    id = "xedra:chronomancer.stable_timeloop_gain_effect",
    kind = "action",
    params = { actor = "creature?", effect = "string?" },
    run = function(p)
        if type(p) ~= "table" or p.effect ~= "effect_xedra_chronomancer_stable_timeloop" then
            return false
        end
        local actor = core.resolve_actor(p)
        core.save_thermal_wounds(actor, "xedra_stable_timeloop", false)
        chrono_state.snapshot_legacy_last_damage(actor, "stable_timeloop", "save")
        hooks.call("xedra:chronomancer.time_save_variables_dynamic", {
            actor = actor,
            xedra_chronomancer_prefix = "stable_timeloop",
        })
        return true
    end,
})

hooks.define({
    id = "xedra:chronomancer.stable_timeloop_lose_effect",
    kind = "action",
    params = { actor = "creature?", effect = "string?" },
    run = function(p)
        if type(p) ~= "table" or p.effect ~= "effect_xedra_chronomancer_stable_timeloop" then
            return false
        end
        local actor = core.resolve_actor(p)
        core.notice("Time rewinds!", actor)
        services.activities.offer_interruption(core.expand_text(services.translate("Time rewinds!"), actor))
        hooks.call("xedra:chronomancer.time_load_variables_dynamic", {
            actor = actor,
            xedra_chronomancer_prefix = "stable_timeloop",
        })
        core.restore_thermal_wounds(actor, "xedra_stable_timeloop", {
            discard_last_damage_if_missing = true,
            fallback_hit = {
                part = core.var_str(actor, "xedra_last_damage_part_before_stable_timeloop", ""),
                amount = core.var_num(actor, "xedra_last_damage_before_stable_timeloop"),
                pain = core.var_num(actor, "xedra_last_pain_before_stable_timeloop"),
            },
        })
        chrono_state.snapshot_legacy_last_damage(actor, "stable_timeloop", "restore")
        return true
    end,
})

hooks.define({
    id = "xedra:conditions.xe_got_a_spell_lvl",
    kind = "action",
    params = { actor = "creature?", school = "string?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local school = type(p) == "table" and p.school or ""
        if services.random.native_probability(1, 16) and services.time.calendar().now.turns_since_cataclysm > 2 then
            if core.has_trait_bool(actor, "EATER") and school == "EATER" then
                core.set_global("xe_eater_leveling", core.global_num("xe_eater_leveling") + 1)
                core.msg("Got a new level for eater, xe_eater_leveling: <global_val:xe_eater_leveling>", "debug", actor)
            end
            if core.has_trait_bool(actor, "DREAMER") and school == "DREAMER" then
                core.set_global("xe_dreamer_leveling", core.global_num("xe_dreamer_leveling") + 1)
                core.msg("Got a new level for dreamer, xe_dreamer_leveling: <global_val:xe_dreamer_leveling>", "debug", actor)
            end
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:conditions.xe_magic_potential_conducts",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if (core.char_hp(actor, "ALL", false) / 6) == (core.char_hp(actor, "torso", true) / 2) then
            weather_glamour.grant_magic_potential_conduct(actor, "Got magic potential from wounds, magic_potential: <global_val:magic_potential>")
        end
        if core.char_pain(actor) > 250 then
            weather_glamour.grant_magic_potential_conduct(actor, "Got magic potential from pain, magic_potential: <global_val:magic_potential>")
        end
        if core.char_val_extra(actor, "morale") < -100 then
            weather_glamour.grant_magic_potential_conduct(actor, "Got magic potential from depression, magic_potential: <global_val:magic_potential>")
        end
        if core.var_num(actor, "counter_portal_storm_counter") > 0 and core.global_num("magic_potential_from_ps") == 0 then
            weather_glamour.grant_magic_potential_conduct(actor, "Got magic potential from witnessing the portal storm, magic_potential: <global_val:magic_potential>", true)
        end
        if core.has_effect(actor, "taint") then
            weather_glamour.grant_magic_potential_conduct(actor, "Got magic potential from tainted mind, magic_potential: <global_val:magic_potential>")
        end
        return true
    end,
})

hooks.define({
    id = "xedra:teleportation.xe_si_pre_teleport_location_checking",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local pos = core.find_location(actor)
        if is_on_sky_island(actor) then
            if pos then
                core.set_var(actor, "XE_si_on_sky_island_location", pos)
            end
            core.set_var(actor, "started_teleport_on_island", 1)
        else
            if pos then
                core.set_var(actor, "XE_si_on_ground_location", pos)
            end
            core.set_var(actor, "started_teleport_on_island", 0)
        end
        return true
    end,
})

hooks.define({
    id = "xedra:teleportation.xe_si_pre_teleport_post_teleport_followup",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        core.teleport_actor(actor, core.global_tripoint("OM_HQ_origin"), { force = true })
        core.notice("With an internal twist, you're suddenly back on the island.", actor)
        core.remove_effect(actor, "warpsickness")
        return true
    end,
})

hooks.define({
    id = "xedra:teleportation.xe_si_post_teleport_followup",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local started = core.var_num(actor, "started_teleport_on_island")
        local on_island = is_on_sky_island(actor)
        if started == 0 and on_island then
            if core.has_trait_bool(actor, "awayfromhome") then
                core.teleport_actor(actor, core.var_tripoint(actor, "XE_si_on_ground_location"), { force = true })
                core.notice("You briefly see the familiar sights of the floating island before you feel a wrenching sensation and you're suddenly back on the surface.  Whatever powers have put you in this situation must not be happy with you trying to circumvent the rules.", actor)
                core.set_global("timeawayfromhome", core.global_num("timeawayfromhome") + 1)
            end
            return true
        end
        if started == 1 and not on_island then
            core.notice("As you come out of the darkness and the cold and see the surface, you feel a sudden wrenching sensation.  Pain washes over your entire body as your vision goes red, and the air burns as you take in a ragged breath.  The powers behind your situation are not happy at your attempt to circumvent their rules.", actor)
            core.add_effect(actor, "warpsickness", -1, nil, 3)
            local pulses = core.global_num("bonuspulses")
            local mult = pulses > 0 and (pulses * 60) or 1
            core.schedule(math.floor(180 * mult), "xedra:teleportation.xe_si_pre_teleport_post_teleport_followup", { actor = actor })
        end
        return false
    end,
})

hooks.define({
    id = "xedra:teleportation.xe_si_pre_teleport_power_checking",
    kind = "action",
    params = { actor = "creature?", spell = "string?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local spell = type(p) == "table" and p.spell or nil
        if spell and SI_PRE_TELEPORT_SPELLS[spell] then
            core.schedule(1, "xedra:teleportation.xe_si_post_teleport_followup", { actor = actor })
            return true
        end
        return false
    end,
})

local DESTINY_REMOVAL_SPECS = {
    { id = "xedra:changeling.destiny_goblin_removal", thresh = "THRESH_TROGLOBITE", trait = "MANIFESTED_DESTINY_GOBLIN" },
    { id = "xedra:monsters.destiny_goblin_spider", thresh = "THRESH_SPIDER", trait = "MANIFESTED_DESTINY_SPIDER" },
}

for _, spec in ipairs(DESTINY_REMOVAL_SPECS) do
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        when = function(p)
            return core.has_trait_bool(core.resolve_actor(p), spec.thresh)
        end,
        run = function(p)
            local actor = core.resolve_actor(p)
            if core.has_trait_bool(actor, spec.thresh) then
                core.lose_trait(actor, spec.trait)
                return true
            end
            return false
        end,
    })
end

local DESTINY_COMPLETE_SPECS = {
    { id = "xedra:changeling.manifest_destiny_goblin_complete", thresh = "THRESH_TROGLOBITE", lose = "MANIFEST_DESTINY_GOBLIN", gain = "MANIFESTED_DESTINY_GOBLIN" },
    { id = "xedra:monsters.manifest_destiny_spider_complete", thresh = "THRESH_SPIDER", lose = "MANIFEST_DESTINY_SPIDER", gain = "MANIFESTED_DESTINY_SPIDER" },
}

for _, spec in ipairs(DESTINY_COMPLETE_SPECS) do
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        when = function(p)
            return core.has_trait_bool(core.resolve_actor(p), spec.thresh)
        end,
        run = function(p)
            local actor = core.resolve_actor(p)
            if core.has_trait_bool(actor, spec.thresh) then
                core.lose_trait(actor, spec.lose)
                core.grant_trait(actor, spec.gain)
                return true
            end
            return false
        end,
    })
end

local DESTINY_TICK_SPECS = {
    { id = "xedra:changeling.manifest_destiny_goblin", trait = "MANIFEST_DESTINY_GOBLIN", vit = "mutagen_troglobite", base = 750, followup = "xedra:changeling.manifest_destiny_goblin_complete", deact_key = "eoc_deact:manifest_destiny_goblin", deact_trait = "MANIFEST_DESTINY_GOBLIN", deact_when = false },
    { id = "xedra:changeling.manifested_destiny_goblin", trait = "MANIFESTED_DESTINY_GOBLIN", vit = "mutagen_troglobite", base = 1750, followup = "xedra:changeling.destiny_goblin_removal", deact_key = "eoc_deact:manifested_destiny_goblin", deact_trait = "MANIFESTED_DESTINY_GOBLIN", deact_when = true },
    { id = "xedra:monsters.manifest_destiny_spider", trait = "MANIFEST_DESTINY_SPIDER", vit = "mutagen_spider", base = 750, followup = "xedra:monsters.manifest_destiny_spider_complete", deact_key = "eoc_deact:manifest_destiny_spider", deact_trait = "MANIFESTED_DESTINY_SPIDER", deact_when = true },
    { id = "xedra:monsters.manifested_destiny_spider", trait = "MANIFESTED_DESTINY_SPIDER", vit = "mutagen_spider", base = 1750, followup = "xedra:monsters.destiny_goblin_spider", deact_key = "eoc_deact:manifested_destiny_spider", deact_trait = "MANIFESTED_DESTINY_SPIDER", deact_when = false },
}

for _, spec in ipairs(DESTINY_TICK_SPECS) do
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = core.resolve_actor(p)
            if core.has_trait_bool(actor, spec.deact_trait) == spec.deact_when then
                return core.deact_char(actor, spec.deact_key)
            end
            if core.has_trait_bool(actor, spec.trait) then
                core.adjust_vitamin(actor, spec.vit, spec.base + services.random.native_int(0, 100), "+=")
                core.adjust_vitamin(actor, "mutagen", spec.base + services.random.native_int(0, 100), "+=")
                hooks.call(spec.followup, { actor = actor })
                return true
            end
            return false
        end,
    })
end

local function trigger_eggsac_emergence(actor, target, remove_trait)
    local is_survivable = core.has_trait_bool(actor, "EGGSAC_SURVIVABLE")
    core.creature_cast_spell(target, is_survivable and "spider_emergence_weak" or "spider_emergence_strong")
    if remove_trait then
        core.lose_trait(actor, is_survivable and "EGGSAC_SURVIVABLE" or "EGGSAC_FATAL")
    end
    core.msg("Spiders erupt from your body!", "bad", actor)
    return is_survivable
end

hooks.define({
    id = "xedra:conditions.eggsac_remove_survivable_or_fatal",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        return trigger_eggsac_emergence(core.resolve_actor(p), core.resolve_target(p), true)
    end,
})

hooks.define({
    id = "xedra:conditions.eggsac_survivable_or_fatal",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        return trigger_eggsac_emergence(core.resolve_actor(p), core.resolve_target(p), false)
    end,
})

hooks.define({
    id = "xedra:conditions.eggsac_remove",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        hooks.call("xedra:conditions.eggsac_remove_survivable_or_fatal", {
            actor = core.resolve_actor(p),
            target = core.resolve_target(p),
        })
        return true
    end,
})

hooks.define({
    id = "xedra:conditions.eggsac_mantain",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        hooks.call("xedra:conditions.eggsac_survivable_or_fatal", {
            actor = core.resolve_actor(p),
            target = core.resolve_target(p),
        })
        return true
    end,
})

hooks.define({
    id = "xedra:conditions.poppy_intensity_changed",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_effect(actor, "opiate_eff") and core.has_effect(actor, "consumed_minoan_orchid") then
            core.add_effect(actor, "minoan_orchid_effect", -1, nil, core.effect_intensity(actor, "opiate_eff"))
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:conditions.magic_weather_lightning",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.weather_id() == "magic_weather_lightning"
            and services.random.native_probability(1, 600)
            and core.creature_z(actor) >= 0
        then
            core.msg("A flash of lightning illuminates your surroundings!", "neutral", actor)
            services.sound.play_if_audible("thunder_near", "environment", 80)
            services.weather.activate_lightning()
            services.weather.override_light(100, services.time.duration_from_turns(1), "")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:conditions.magic_weather_thunder",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local w = core.weather_id()
        if (w == "magic_weather_thunder" or w == "magic_weather_lightning")
            and services.random.native_probability(1, 50)
            and core.creature_z(actor) >= 0
        then
            core.msg("You hear a distant rumble of thunder.", "neutral", actor)
            services.sound.play_from_outdoors("thunder_far", "environment", 80)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:conditions.xe_test_remove_category",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local gid = core.safe_id("mutation_category", "URSINE")
        if actor and gid then
            services.mutations.remove_category(actor, gid)
        end
        return true
    end,
})
