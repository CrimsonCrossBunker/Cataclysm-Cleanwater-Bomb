-- Core teleportation gateway hooks: Hounds of Tindalos, Nether misjumps, Portal Storm dungeons, oubliette, Obsidian Ring, and remote transporter.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.helpers")
local menus = require("logic.shared.menus")
local psionics = require("logic.shared.psionics")
local services = ccb.services

local MISJUMP_TERRAINS = {
    [0] = { om_sel = { terrain = "field", match = "CONTAINS" }, z = 0, use_clamp_min = true },
    [10] = { om_sel = { terrain = "forest", match = "CONTAINS" }, z = 0, use_clamp_min = true },
    [20] = { om_sel = { terrain = "house", match = "CONTAINS" }, z = 0, use_clamp_min = true },
    [30] = { om_sel = { terrain = "nether_glass_deep" }, z = -10, use_clamp_min = false },
}

local function portal_storm_teleport_check(actor, school, spell, warn_msg)
    if (services.gameplay.environment.dimension() == "portal_storm_dungeon_dimension") == false then
        return false
    end
    if school ~= nil then
        if helpers.has_trait(actor, "TELEPORTER") ~= 1 or school ~= "TELEPORTER" then
            return false
        end
        if spell == "teleport_slow" or spell == "teleport_stride" or spell == "teleport_collapse" then
            return false
        end
    end
    if helpers.has_effect(actor, "psi_nether_attention") then
        helpers.add_effect(actor, "tindrift", 600)
    else
        if helpers.prob(15 - helpers.skill_level(actor, "metaphysics"), 15) then
            helpers.add_effect(actor, "psi_nether_attention", 43200 + helpers.rand_int(0, 43200))
            helpers.msg(warn_msg, "bad", actor)
        end
    end
    return true
end

hooks.define({
    id = "mom:teleportation_gateways.channel_teleporter_powers_while_the_hounds_are_watching",
    kind = "action",
    params = { actor = "creature?", school = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not ((p and p.school) == "TELEPORTER" and helpers.has_effect(actor, "effect_teleport_mishap_tindrift_warning")) then
            return false
        end
        helpers.remove_effect(actor, "effect_teleport_mishap_tindrift_warning")
        helpers.msg("…but it's because the hunters have found you.", "bad", actor)
        helpers.add_effect(actor, "tindrift", 86400)
        local cs = helpers.creature_snap(actor)
        local mg_hound = helpers.safe_id("monster", "mon_hound_tindalos") or helpers.safe_id("monster_group", "mon_hound_tindalos")
        if cs and mg_hound then
            services.spawns.population(mg_hound, cs.position, { count = helpers.rand_int(0, 3) + 2, min_radius = 2, max_radius = 8 })
        end
        if helpers.rand_int(0, 100) >= 96 then
            local mg_tind = helpers.safe_id("monster", "mon_tindalos") or helpers.safe_id("monster_group", "mon_tindalos")
            if cs and mg_tind then
                services.spawns.population(mg_tind, cs.position, { count = 1, min_radius = 1, max_radius = 4 })
            end
        end
        return true
    end,
})

hooks.define({
    id = "mom:teleportation_gateways.dilated_gateway_activate",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.cast_spell(actor, "teleport_dilated_gateway_teleport_others", false, { message = "" })
        helpers.cast_spell(actor, "teleport_dilated_gateway_teleport_self", false, { message = "" })
        return true
    end,
})

hooks.define({
    id = "mom:teleportation_gateways.mom_teleporting_in_portal_storm_dungeon",
    kind = "action",
    params = { actor = "creature?", school = "string?", spell = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        return portal_storm_teleport_check(
            actor,
            (p and p.school) or "",
            (p and p.spell) or "",
            "As you come out of a cold and the dark of the teleport the hair rises on the back of your neck.  You don't think that was such a good idea."
        )
    end,
})

hooks.define({
    id = "mom:teleportation_gateways.mom_teleporting_phasing_in_portal_storm_dungeon",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        return portal_storm_teleport_check(
            actor,
            nil,
            nil,
            "As you appear on the other side of the barrier the hair rises on the back of your neck.  You don't think that was such a good idea."
        )
    end,
})

hooks.define({
    id = "mom:teleportation_gateways.nether_effect_apply_teleport_misjump",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local spec = MISJUMP_TERRAINS[helpers.rand_int(0, 30)]
        local pos
        if spec then
            local tier = helpers.clamp((helpers.vitamin(actor, "vitamin_psionic_drain") - 149) / 10, 1, 15)
            pos = helpers.find_location(actor, {
                om_sel = spec.om_sel,
                om_opts = {
                    z = spec.z,
                    search_range = math.floor(300 + (50 * tier)),
                    min_distance = spec.use_clamp_min and math.floor(100 + (10 * tier)) or 1,
                    random = true,
                },
            })
        end
        if pos then
            helpers.teleport(actor, pos, { force_safe = true })
        end
        helpers.msg("The world around you abruptly vanishes, and you careen wildly through a darkness so cold you feel like your bones will freeze before abruptly emerging somewhere unfamiliar.", "mixed", actor)
        return true
    end,
})

hooks.define({
    id = "mom:teleportation_gateways.nether_effect_check_summon_hounds",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local gate = (helpers.has_effect(actor, "psi_nether_attention") or helpers.has_effect(actor, "effect_nether_attunement_raiser"))
            and helpers.vitamin(actor, "vitamin_psionic_drain") >= 200
        if gate then
            local num = helpers.clamp(helpers.vitamin(actor, "vitamin_psionic_drain") - 200, 0, 50)
                + psionics.nether_attune_difficulty_scaler(helpers.var_num(actor, "latest_channeled_power_difficulty"))
                + 30
                + psionics.nether_attune_torrential_channeling_influence(actor)
            if helpers.prob(num, 1000) then
                helpers.add_effect(actor, "tindrift", 86400)
                helpers.msg("You feel a horrible sensation of watching eyes.", "bad", actor)
                helpers.complete_achievement("mom_get_the_hounds_on_your_trail")
            end
            return true
        end
        hooks.call("mom:nether_attunement.psionics_nether_attunement_consequences", { actor = actor })
        return false
    end,
})

hooks.define({
    id = "mom:teleportation_gateways.nether_effect_check_teleport_misjump_apply_hounds",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local vit = helpers.vitamin(actor, "vitamin_psionic_drain")
        helpers.add_effect(actor, "effect_teleport_mishap_tindrift_warning", 10800 + (600 * helpers.rand_float(vit / 2, vit * 2)))
        return true
    end,
})

local MISJUMP_SPELLS = {
    teleport_blink = true,
    teleport_phase = true,
    teleport_transpose = true,
    teleport_farstep = true,
    teleport_loci_technique = true,
    teleport_gateway = true,
    teleport_dilated_gateway = true,
}

hooks.define({
    id = "mom:teleportation_gateways.nether_effect_check_teleport_misjump",
    kind = "action",
    params = { actor = "creature?", spell = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if MISJUMP_SPELLS[(p and p.spell) or ""] and helpers.vitamin(actor, "vitamin_psionic_drain") >= 150 then
            helpers.add_effect(actor, "effect_psi_teleport_lock", 1)
            helpers.add_effect(actor, "blind", 1)
            local vit = helpers.vitamin(actor, "vitamin_psionic_drain")
            local num = helpers.clamp((vit - 190) * 2, 0, 60)
                + helpers.clamp((vit - 220) * 4, 0, 375)
                + psionics.nether_attune_difficulty_scaler(helpers.var_num(actor, "latest_channeled_power_difficulty"))
                + 30
                + psionics.nether_attune_torrential_channeling_influence(actor)
            if helpers.prob(num, 1000) then
                hooks.call("mom:teleportation_gateways.nether_effect_apply_teleport_misjump", { actor = actor })
                hooks.schedule(0, "mom:teleportation_gateways.nether_effect_check_teleport_misjump_apply_hounds", { actor = actor }, actor and { scope = "character", actor = actor } or nil)
            end
            return true
        end
        hooks.call("mom:nether_attunement.psionics_nether_attunement_consequences", { actor = actor })
        return false
    end,
})

for _, dlg_id in ipairs({
    "mom:teleportation_gateways.obsidian_ring_computer_clairsentient_dialogue",
    "mom:teleportation_gateways.obsidian_ring_computer_telepath_dialogue",
    "mom:teleportation_gateways.obsidian_ring_computer_teleporter_dialogue",
}) do
    hooks.define({
        id = dlg_id,
        kind = "action",
        params = { actor = "creature?", target = "creature?" },
        run = function(p)
            local actor = helpers.resolve_actor(p)
            local npc = helpers.resolve_target(p)
            if npc and actor then
                services.npcs.open_dialogue(npc, actor)
            end
            return true
        end,
    })
end

hooks.define({
    id = "mom:teleportation_gateways.psi_transporter_remote_teleport_beep",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_items(actor, "psionic_transporter_remote_on", 1, 0) then
            return false
        end
        helpers.msg("The transporter remote emits a small beep.", "neutral", actor)
        helpers.emit_sound_at(helpers.creature_pos(actor), 2, "music", "a small beep", false)
        hooks.schedule(helpers.rand_int(15, 45), "mom:teleportation_gateways.psi_transporter_remote_teleport_beep", { actor = actor }, actor and { scope = "character", actor = actor } or nil)
        return true
    end,
})

hooks.define({
    id = "mom:teleportation_gateways.psi_transporter_remote_teleport_transport_no.can",
    kind = "query",
    params = { actor = "creature?" },
    run = function(p)
        return helpers.has_items(helpers.resolve_actor(p), "psionic_transporter_remote_on", 1, 0)
    end,
})

hooks.define({
    id = "mom:teleportation_gateways.psi_transporter_remote_teleport_transport_no_2",
    kind = "action",
    params = { actor = "creature?", target_item = "item?" },
    run = function(p)
        helpers.activate_item(helpers.resolve_item(p), helpers.resolve_actor(p), "transform")
        return true
    end,
})

hooks.define({
    id = "mom:teleportation_gateways.psi_transporter_remote_teleport_transport_no",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_items(actor, "psionic_transporter_remote_on", 1, 0) then
            return false
        end
        helpers.msg("Instead of confirming the destination, you press the button and turn the transporter remote off.", "neutral", actor)
        helpers.run_inv_items(actor, {
            mode = "random",
            id = "psionic_transporter_remote_on",
            on_item = function(item)
                hooks.call("mom:teleportation_gateways.psi_transporter_remote_teleport_transport_no_2", {
                    actor = actor,
                    target_item = item,
                })
            end,
        })
        return true
    end,
})

hooks.define({
    id = "mom:teleportation_gateways.psi_transporter_remote_teleport_transport_yes_3",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local att_int = helpers.effect_intensity(actor, "psi_nether_attention")
        if helpers.prob(att_int * 2, 100)
            and not helpers.has_effect(actor, "effect_telepathic_psi_armor")
            and helpers.has_trait(actor, "TELEPATHICDAMPENER_SHIELD") ~= 1 then
            helpers.msg("And as you look around, you notice you're not the only one who stepped out of the Nether.", "bad", actor)
            local cs = helpers.creature_snap(actor)
            local mg = helpers.safe_id("monster_group", "GROUP_NETHER_BREACH")
            if cs and mg then
                services.spawns.population(mg, cs.position, { count = helpers.rand_int(1, 3), min_radius = 5, max_radius = 25 })
            end
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:teleportation_gateways.psi_transporter_remote_teleport_transport_yes_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "psi_nether_attention") then
            helpers.cast_spell(actor, "pure_translocate_power", false, { hit_self = true })
            helpers.msg("There is a long moment of darkness and terrible cold that seems like it will freeze your heart, all the while filled with the sensation of watchful eyes, and then you are somewhere else.  When you arrive, you can't help but glance over your shoulder.", "neutral", actor)
            hooks.call("mom:teleportation_gateways.psi_transporter_remote_teleport_transport_yes_3", { actor = actor })
            return true
        end
        helpers.cast_spell(actor, "pure_translocate_power", false, { hit_self = true })
        helpers.msg("There is a long moment of darkness and terrible cold that seems like it will freeze your heart, and then you are somewhere else.", "neutral", actor)
        return false
    end,
})

hooks.define({
    id = "mom:teleportation_gateways.psi_transporter_remote_teleport_transport_yes.can",
    kind = "query",
    params = { actor = "creature?" },
    run = function(p)
        return helpers.has_items(helpers.resolve_actor(p), "psionic_transporter_remote_on", 1, 0)
    end,
})

hooks.define({
    id = "mom:teleportation_gateways.psi_transporter_remote_teleport_transport_yes",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_items(actor, "psionic_transporter_remote_on", 1, 0) then
            return false
        end
        helpers.consume_item(actor, "psionic_transporter_remote_on", 1, 0)
        helpers.spawn_item(actor, "psionic_transporter_remote_broken", 1, false, false, nil)
        hooks.call("mom:teleportation_gateways.psi_transporter_remote_teleport_transport_yes_2", { actor = actor })
        return true
    end,
})

hooks.define({
    id = "mom:teleportation_gateways.psi_transporter_remote_teleport_transport",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_items(actor, "psionic_transporter_remote_on", 1, 0) then
            return false
        end
        menus.choose(actor, {
            title = "Select an option",
            allow_cancel = false,
            choices = {
                {
                    id = "yes",
                    label = "Confirm the Coordinates",
                    description = "Activate the remote and transport yourself to your destination.",
                    hotkey = "1",
                    show_disabled = true,
                    enabled = function(a) return hooks.query("mom:teleportation_gateways.psi_transporter_remote_teleport_transport_yes.can", { actor = a }) end,
                    run = "mom:teleportation_gateways.psi_transporter_remote_teleport_transport_yes",
                },
                {
                    id = "no",
                    label = "Turn the remove off",
                    description = "Turn the remote off for now.",
                    hotkey = "2",
                    show_disabled = true,
                    enabled = function(a) return hooks.query("mom:teleportation_gateways.psi_transporter_remote_teleport_transport_no.can", { actor = a }) end,
                    run = "mom:teleportation_gateways.psi_transporter_remote_teleport_transport_no",
                },
            },
        }, p)
        return true
    end,
})

hooks.define({
    id = "mom:teleportation_gateways.psi_transporter_remote_teleport",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_items(actor, "psionic_transporter_remote_on", 1, 0) then
            return false
        end
        local scope = actor and { scope = "character", actor = actor } or nil
        hooks.schedule(helpers.rand_int(15, 45), "mom:teleportation_gateways.psi_transporter_remote_teleport_beep", { actor = actor }, scope)
        hooks.schedule(helpers.rand_int(240, 420), "mom:teleportation_gateways.psi_transporter_remote_teleport_transport", { actor = actor }, scope)
        return true
    end,
})

hooks.define({
    id = "mom:teleportation_gateways.teleporter_gateway_message",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        helpers.msg("There is a long moment of darkness and terrible cold that seems like it will freeze your heart, and then you are somewhere else.", "neutral", helpers.resolve_actor(p))
        return true
    end,
})

hooks.define({
    id = "mom:teleportation_gateways.teleporter_gateway_message_carrying_too_much",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        helpers.msg("You attempt to teleport to your destination, but your skin merely tingles and nothing happens.  You're carrying too much.", "bad", helpers.resolve_actor(p))
        return true
    end,
})

local function kill_oubliette_victim(victim)
    if not victim then
        return
    end
    local cs = helpers.creature_snap(victim)
    if cs and cs.kind == "monster" then
        services.monsters.die(victim, { remove_corpse = true, suppress_message = true })
    else
        services.characters.die(victim, { remove_corpse = true, suppress_message = true })
    end
end

hooks.define({
    id = "mom:teleportation_gateways.teleporter_oubliette_handling_2",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local victim = p and p.actor or helpers.resolve_actor(p)
        local caster = p and p.target or nil
        local cs_npc = caster and helpers.char_snap(caster) or nil
        local int_val = (cs_npc and cs_npc.stats and cs_npc.stats.intelligence) or 0
        local scale = ((int_val + 10) / 20) * (caster and helpers.var_num(caster, "nether_attunement_power_scaling") or 0)
        local lvl = caster and helpers.spell_level(caster, "teleport_banish") or 0
        local dmg = helpers.rand_float((15 + (lvl * 15)) * scale, (350 + (lvl * 35)) * scale)
        local victim_char = helpers.char_snap(victim)
        local is_npc = (victim_char and victim_char.npc == true) or false
        local speaker = caster or victim
        helpers.set_var(victim, "psi_teleporter_damage", dmg)
        if not is_npc then
            local hp = helpers.char_hp(victim, "ALL", false)
            helpers.set_var(victim, "health_comparison", hp)
            if dmg > hp then
                kill_oubliette_victim(victim)
                helpers.msg("With a tremendous mental exertion, you hurl your target…elsewhere.", "neutral", speaker)
            end
            return true
        end
        local limb_avg = (
            helpers.char_hp(victim, "arm_l", false)
            + helpers.char_hp(victim, "arm_r", false)
            + helpers.char_hp(victim, "leg_l", false)
            + helpers.char_hp(victim, "leg_r", false)
            + helpers.char_hp(victim, "torso", false)
            + helpers.char_hp(victim, "head", false)
        ) / 3
        helpers.set_var(victim, "health_comparison", limb_avg)
        if dmg > limb_avg then
            helpers.msg("With a tremendous mental exertion, you hurl your target…elsewhere.", "neutral", speaker)
            kill_oubliette_victim(victim)
        end
        return false
    end,
})

hooks.define({
    id = "mom:teleportation_gateways.teleporter_oubliette_handling",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local victim = p and p.actor or helpers.resolve_actor(p)
        local caster = p and p.target or nil
        if not helpers.has_flag(victim, "TELESTOP")
            and not helpers.has_flag(victim, "TELEPORT_IMMUNE")
            and not helpers.has_worn_flag(victim, "DIMENSIONAL_ANCHOR") then
            hooks.call("mom:teleportation_gateways.teleporter_oubliette_handling_2", { actor = victim, target = caster })
            return true
        end
        helpers.msg("Your target wavers for a moment, but nothing happens.", "neutral", caster or victim)
        return false
    end,
})

local HOUND_FOLLOW_SPELLS = {
    teleport_blink = true,
    teleport_phase = true,
    teleport_transpose = true,
    teleport_farstep = true,
}

hooks.define({
    id = "mom:teleportation_gateways.teleporter_the_hounds_follow",
    kind = "action",
    params = { actor = "creature?", spell = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_trait(actor, "TELEPORTER") == 1
            and HOUND_FOLLOW_SPELLS[(p and p.spell) or ""]
            and helpers.mons_nearby(actor, { "mon_hound_tindalos" }, 50) > 0
            and not helpers.has_flag(actor, "TEEPSHIELD") then
            helpers.msg("As you come out of the darkness and the cold of the teleport, you feel the prickling sensation of watching eyes and see wisps of swirling fog in the corners of your vision.  They're still on your trail.", "bad", actor)
            helpers.add_effect(actor, "tindrift", 86400)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:teleportation_gateways.teleporter_the_hounds_follow_gateway_3",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        helpers.add_effect(helpers.resolve_actor(p), "tindrift", 86400)
        return true
    end,
})

hooks.define({
    id = "mom:teleportation_gateways.teleporter_the_hounds_follow_gateway_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.msg("As you come out of the darkness and the cold of the teleport, you feel the prickling sensation of watching eyes and see wisps of swirling fog in the corners of your vision.  They're still on your trail.", "bad", actor)
        helpers.add_effect(actor, "tindrift", 86400)
        local npcs = services.npcs.loaded()
        for _, entry in ipairs((npcs and npcs.ok and npcs.value) or {}) do
            local n = entry.handle or entry
            if n then
                hooks.call("mom:teleportation_gateways.teleporter_the_hounds_follow_gateway_3", { actor = n })
            end
        end
        return true
    end,
})

hooks.define({
    id = "mom:teleportation_gateways.teleporter_the_hounds_follow_gateway",
    kind = "action",
    params = { actor = "creature?", spell = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local sp = (p and p.spell) or ""
        if helpers.has_trait(actor, "TELEPORTER") == 1
            and (sp == "teleport_gateway" or sp == "teleport_dilated_gateway")
            and helpers.mons_nearby(actor, { "mon_hound_tindalos" }, 50) > 0
            and not helpers.has_flag(actor, "TEEPSHIELD") then
            hooks.schedule(0, "mom:teleportation_gateways.teleporter_the_hounds_follow_gateway_2", { actor = actor }, actor and { scope = "character", actor = actor } or nil)
            return true
        end
        return false
    end,
})
