-- Magiclysm encounters, monster spells, classless spells, perks, and Sky Islands hooks.
local ccb = require("ccb")
local hooks = require("ccb_hooks")
local transition = require("ccb_hooks_transition")
local MH = require("logic.shared.magic_helpers")

local services = ccb.services

local CATOBLEPAS_BODY_PARTS = { "head", "torso", "arm_l", "arm_r", "leg_l", "leg_r" }

local function on_sky_island(actor)
    local z = MH.creature_z(actor)
    local open_air = MH.char_at_om_location(actor, "open_air")
    return ((open_air or MH.char_near_om_loc(actor, "sky_island_subcore", 1)) and z == 6)
        or (MH.char_near_om_loc(actor, "sky_island_core", 1) and z == 7)
        or (open_air and (z == 8 or z == 9))
end

local function is_blind_target(actor)
    return MH.char_has_flag(actor, "BLIND")
        or MH.has_effect(actor, "BLIND")
        or MH.has_worn_flag(actor, "BLIND")
end

local function has_invis_to_strip(actor)
    return MH.has_effect(actor, "effect_shape_of_dust")
        or MH.has_effect(actor, "effect_technomancer_invisibility")
        or MH.has_effect(actor, "telepathic_ignorance_self")
end

local function strip_melee_invisibility(actor, target)
    if not has_invis_to_strip(actor) then
        return
    end
    MH.remove_effect(actor, "effect_shape_of_dust")
    MH.remove_effect(actor, "effect_technomancer_invisibility")
    if target then
        MH.remove_effect(target, "telepathic_ignorance")
    end
end

local function has_rustable_equipment(actor)
    return #MH.worn_items(actor) > 0 or #MH.wielded_items(actor) > 0
end

local function collect_rust_monster_targets(victim)
    local pool = {}
    for _, item in ipairs(MH.worn_items(victim)) do
        pool[#pool + 1] = { item = item, slot = "worn" }
    end
    for _, item in ipairs(MH.wielded_items(victim)) do
        pool[#pool + 1] = { item = item, slot = "wielded" }
    end
    return pool
end

hooks.define({
    id = "magiclysm:encounters_perks.biomancy_is_disturbing",
    kind = "action",
    params = { actor = "character?", difficulty = "number?", school = "string?" },
    when = function(p)
        return p.school == "BIOMANCER" and MH.chars_nearby(p.actor, 30, "any") > 0
    end,
    run = function(p)
        if p.school == "BIOMANCER" and MH.chars_nearby(p.actor, 30, "any") > 0 then
            local diff = p.difficulty or 0
            MH.add_effect(p.actor, "effect_biomancer_disturbing", diff * 8, nil, diff * 1.5)
        end
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.bio_caustic_blood_mutation",
    kind = "action",
    params = { actor = "character?" },
    run = function(_)
        return true
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.bio_caustic_blood_mutation_remove",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        services.messages.add(services.translate("The faint burning sensation fades."), "bad")
        MH.lose_trait(p.actor, "ACIDBLOOD")
        MH.lose_trait(p.actor, "ACIDPROOF")
        return true
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.bio_eat_tons_of_food_mutation_remover",
    kind = "action",
    params = { actor = "character?" },
    run = function(_)
        return true
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.bio_get_more_blood",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    run = function(p)
        local delta = 300 + (MH.spell_level(p.actor, "biomancer_get_more_blood") * 150)
        if MH.vitamin(p.actor, "blood") < 0 then
            MH.adjust_vitamin(p.actor, "blood", delta, "+=")
        end
        if MH.vitamin(p.actor, "redcells") < 0 then
            MH.adjust_vitamin(p.actor, "redcells", delta, "+=")
        end
        return true
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.catoblepas_gaze_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        if p.actor and not MH.is_monster(p.actor) then
            for _, bp in ipairs(CATOBLEPAS_BODY_PARTS) do
                MH.add_effect(
                    p.actor,
                    "effect_catoblepas_gaze",
                    services.random.native_int(0, 10) + 5,
                    bp,
                    MH.effect_intensity(p.actor, "effect_catoblepas_gaze", bp) + 1
                )
            end
            return true
        end
        if p.actor then
            MH.add_effect(
                p.actor,
                "effect_catoblepas_gaze_monster",
                services.random.native_int(0, 10) + 5,
                nil,
                MH.effect_intensity(p.actor, "effect_catoblepas_gaze_monster") + 1
            )
        end
        return false
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.catoblepas_gaze",
    kind = "action",
    params = { actor = "creature?", spell_level = "number?", target = "creature?" },
    when = function(p)
        return not is_blind_target(p.actor)
    end,
    run = function(p)
        if is_blind_target(p.actor) then
            return false
        end
        hooks.call("magiclysm:encounters_perks.catoblepas_gaze_2", { actor = p.actor })
        return true
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.classless_clean_clothing_and_self",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    run = function(p)
        for _, eff_id in ipairs({ "bile_irritant", "bile_stink", "boomered", "skunk_spray", "wet" }) do
            MH.remove_effect(p.actor, eff_id, "ALL")
        end
        MH.remove_morale(p.actor, "morale_bile")
        for _, item in ipairs(MH.carried_items(p.actor)) do
            hooks.call("magiclysm:conjuration_items.classless_clean_clothing_and_self_items", {
                actor = p.actor,
                target_item = item,
            })
        end
        return true
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.classless_create_orb_of_light",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    run = function(p)
        if not MH.has_effect(p.actor, "effect_classless_magic_light") then
            local dur = ((MH.spell_level(p.actor, "create_atomic_light") * 450) + 1000)
                * MH.jm_proficiency_modifier(p.actor, "prof_magic_summon")
            MH.add_effect(p.actor, "effect_classless_magic_light", dur)
            return true
        end
        MH.remove_effect(p.actor, "effect_classless_magic_light")
        return false
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.classless_ethereal_grasp",
    kind = "action",
    params = { actor = "creature?", target = "creature?", caster = "creature?", spell_level = "number?" },
    when = function(p)
        return p.actor ~= nil
    end,
    run = function(p)
        if not p.actor then
            return false
        end
        local caster = p.caster or p.target or p.actor
        local lvl = MH.spell_level(caster, "ethereal_grasp")
        local prof_bonus = 1
            + (MH.has_proficiency(caster, "prof_magic_evocation_beginner") and 0.1 or 0)
            + (MH.has_proficiency(caster, "prof_magic_evocation_apprentice") and 0.1 or 0)
            + (MH.has_proficiency(caster, "prof_magic_evocation_master") and 0.1 or 0)
        MH.set_var(p.actor, "ethereal_grasp_affected_level", lvl)
        MH.set_var(p.actor, "evocation_spell_affected_proficiency", prof_bonus)
        MH.add_effect(p.actor, "effect_ethereal_grasp", 10 + (MH.var_num(p.actor, "ethereal_grasp_affected_level") * 2))
        return true
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.dust_reborn_initial",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    run = function(p)
        local loc = MH.find_location(p.actor, nil, nil, nil, { min_radius = 0, max_radius = 0 })
        if loc then
            MH.set_var(p.actor, "dust_reborn_teleport", loc)
        end
        MH.add_effect(p.actor, "effect_dust_reborn", 2592000)
        MH.grant_mutation(p.actor, "DUST_REBORN")
        services.messages.add(services.translate("Part of your body and soul were divorced."), "neutral")
        return true
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.feral_radiation_mage_magic_fissile_irradiates_you",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local victim = p.target or p.actor
        if not victim then
            return false
        end
        MH.set_char_val_extra(victim, "rad", services.random.native_int(0, 10) + 10, "+=")
        if not MH.is_monster(victim) then
            services.characters.emit(victim, "emit_rad_leak", 1)
        end
        return true
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.give_cold_aura_off",
    kind = "action",
    params = { actor = "character?" },
    run = function(_)
        return true
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.lashing_tentacles_mutation",
    kind = "action",
    params = { actor = "character?" },
    run = function(_)
        return true
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.lashing_tentacles_mutation_remove",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        services.messages.add(services.translate("The tentacles recede back into your body."), "bad")
        MH.lose_trait(p.actor, "BIO_LASHING_TENTACLES")
        return true
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.melee_character_remove_invisibility_effects",
    kind = "action",
    params = { actor = "character?", target = "creature?" },
    when = function(p)
        return has_invis_to_strip(p.actor)
    end,
    run = function(p)
        strip_melee_invisibility(p.actor, p.target)
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.melee_monster_remove_invisibility_effects",
    kind = "action",
    params = { actor = "character?", target = "creature?" },
    when = function(p)
        return has_invis_to_strip(p.actor)
    end,
    run = function(p)
        strip_melee_invisibility(p.actor, p.target)
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.orb_of_light_classless_removed_on_damage",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.has_effect(p.actor, "effect_classless_magic_light")
    end,
    run = function(p)
        if MH.has_effect(p.actor, "effect_classless_magic_light") then
            MH.remove_effect(p.actor, "effect_classless_magic_light")
        end
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.si_pre_teleport_location_checking",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local pos = MH.creature_pos(p.actor)
        if on_sky_island(p.actor) then
            if pos then
                MH.set_var(p.actor, "magiclysm_si_on_sky_island_location", pos)
            end
            MH.set_var(p.actor, "started_teleport_on_island", 1)
        else
            if pos then
                MH.set_var(p.actor, "magiclysm_si_on_ground_location", pos)
            end
            MH.set_var(p.actor, "started_teleport_on_island", 0)
        end
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.si_pre_teleport_post_teleport_followup",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        MH.teleport(p.actor, MH.global_tripoint("OM_HQ_origin"), { force = true })
        ccb.presentation.notice(services.translate("With an internal twist, you're suddenly back on the island."))
        MH.remove_effect(p.actor, "warpsickness")
        return true
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.si_post_teleport_followup",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local on_island = on_sky_island(p.actor)
        if MH.var_num(p.actor, "started_teleport_on_island") == 0 and on_island then
            if MH.has_trait(p.actor, "awayfromhome") then
                MH.teleport(p.actor, MH.var_tripoint(p.actor, "magiclysm_si_on_ground_location"), { force = true })
                ccb.presentation.notice(services.translate("You briefly see the familiar sights of the floating island before you feel a wrenching sensation and you're suddenly back on the surface.  Whatever powers have put you in this situation must not be happy with you trying to circumvent the rules."))
                MH.set_global("timeawayfromhome", MH.global_num("timeawayfromhome") + 1)
            end
            return true
        end
        if MH.var_num(p.actor, "started_teleport_on_island") == 1 and not on_island then
            ccb.presentation.notice(services.translate("As you come out of the darkness and the cold and see the surface, you feel a sudden wrenching sensation.  Pain washes over your entire body as your vision goes red, and the air burns as you take in a ragged breath.  The powers behind your situation are not happy at your attempt to circumvent their rules."))
            MH.add_effect(p.actor, "warpsickness", -1, nil, 3)
            local bonus = MH.global_num("bonuspulses")
            local delay = math.floor(180 * (bonus > 0 and (bonus * 60) or 1))
            hooks.schedule(delay, "magiclysm:encounters_perks.si_pre_teleport_post_teleport_followup", { actor = p.actor }, p.actor and {
                scope = "character",
                actor = p.actor,
            } or nil)
        end
        return false
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.si_pre_teleport_power_checking",
    kind = "action",
    params = { actor = "character?", spell = "string?" },
    when = function(p)
        return p.spell == "translocate_self" or p.spell == "magus_word_of_recall"
    end,
    run = function(p)
        if p.spell == "translocate_self" or p.spell == "magus_word_of_recall" then
            hooks.schedule(1, "magiclysm:encounters_perks.si_post_teleport_followup", { actor = p.actor }, p.actor and {
                scope = "character",
                actor = p.actor,
            } or nil)
        end
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.will_o_the_wisp_draining_attack",
    kind = "action",
    params = { actor = "creature?", target = "creature?", caster = "creature?", spell_level = "number?" },
    run = function(p)
        if p.actor and not MH.is_monster(p.actor) then
            local val = 100 + services.random.native_int(0, 100)
            MH.adjust_calories(p.actor, val, "-=", false)
            local caster = p.caster or p.target
            if caster and caster ~= p.actor and not MH.is_monster(caster) then
                MH.adjust_calories(caster, val, "+=", false)
            end
            return true
        end
        if p.actor then
            MH.add_effect(p.actor, "effect_will_o_wisp_draining_monsters", MH.rand_int(7200, 360000))
        end
        return false
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.no_casting_for_empty",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.has_trait(p.actor, "MAGIC_EMPTY")
    end,
    run = function(p)
        if MH.has_trait(p.actor, "MAGIC_EMPTY") then
            local opts = MH.magiclysm_mod_opts()
            MH.adjust_casting(p.actor, "difficulty", 999, opts)
            MH.adjust_casting(p.actor, "cost", 999, opts)
        end
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.rock_troll_turn_to_stone",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local pos = MH.creature_pos(p.target or p.actor)
        local tg = MH.safe_id("terrain_furniture_transform", "ter_rock_troll_death")
        if pos and tg then
            services.world.transform_radius(pos, 0, tg)
        end
        return true
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.rust_monster_detect_metal_true",
    kind = "action",
    params = { actor = "character?", loc = "tripoint?" },
    run = function(p)
        if p.actor and p.loc then
            MH.cast_spell(p.actor, "rust_monster_polymorph_to_hostile", { target = p.loc })
            MH.cast_spell(p.actor, "rust_monster_increase_aggression", { target = p.loc })
        end
        return true
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.rust_monster_detect_metal",
    kind = "action",
    params = { actor = "creature?", target = "creature?", caster = "creature?", spell_level = "number?" },
    when = function(p)
        return p.actor ~= nil
    end,
    run = function(p)
        if not p.actor then
            return false
        end
        local loc = MH.creature_pos(p.caster or p.target or p.actor)
        if not MH.is_monster(p.actor) and has_rustable_equipment(p.actor) and loc then
            hooks.call("magiclysm:encounters_perks.rust_monster_detect_metal_true", {
                actor = p.actor,
                loc = loc,
            })
        end
        return true
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.rust_monster_increase_aggression",
    kind = "action",
    params = { actor = "creature?", spell_level = "number?", target = "creature?" },
    run = function(p)
        MH.set_char_val_extra(p.actor, "anger", 50, "=")
        return true
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.rust_monster_rusting_false",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        MH.set_char_val_extra(p.actor, "anger", 0, "=")
        return true
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.rust_monster_rusting_true",
    kind = "action",
    params = { actor = "creature?", target_item = "item?", slot = "string?" },
    run = function(p)
        services.messages.add(
            MH.expand_template("Your <npc_name> rusts away to dust!", {
                ["<npc_name>"] = MH.creature_name(p.target_item),
            }),
            "bad"
        )
        MH.destroy_character_item(p.actor, p.target_item, p.slot)
        return true
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.rust_monster_rusting",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        if p.target and not MH.is_monster(p.target) then
            local pool = collect_rust_monster_targets(p.target)
            if #pool > 0 then
                local pick = pool[services.random.native_int(1, #pool)]
                hooks.call("magiclysm:encounters_perks.rust_monster_rusting_true", {
                    actor = p.target,
                    target_item = pick.item,
                    slot = pick.slot,
                })
                return true
            end
        end
        hooks.call("magiclysm:encounters_perks.rust_monster_rusting_false", { actor = p.actor })
        return true
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.soul_afterburner",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    run = function(p)
        if not MH.has_effect(p.actor, "soul_burn") then
            services.messages.add(services.translate("You gain a sudden burst of speed!"), "good")
            MH.cast_spell(p.actor, "soul_afterburner_real")
            return true
        end
        services.messages.add(
            services.translate("Burning your soul before it healed only resulted in some damage to your body."),
            "bad"
        )
        MH.cast_spell(p.actor, "soul_afterburner_cooldown_backlash")
        return false
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.thaumic_zombies_increase_difficulty",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.has_effect(p.actor, "effect_thaumic_zombie_magical_disruption")
    end,
    run = function(p)
        if MH.has_effect(p.actor, "effect_thaumic_zombie_magical_disruption") then
            local opts = MH.magiclysm_mod_opts()
            MH.adjust_casting(p.actor, "difficulty", 2, opts)
            MH.adjust_casting(p.actor, "cost", 0.25, opts)
        end
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.stare1",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        if MH.char_has_flag(p.actor, "MAGICAL_MIND_PROTECTION")
            or MH.has_worn_flag(p.actor, "MAGICAL_MIND_PROTECTION") then
            services.messages.add(
                MH.expand_template("You sense <npc_name> trying to enter your mind, but your magic protects you!", {
                    ["<npc_name>"] = MH.creature_name(p.target),
                }),
                "warning"
            )
            return true
        end
        local next_eoc = (ccb.content.is_mod_active("mindovermatter") or ccb.content.is_mod_active("xedra_evolved"))
            and "EOC_STARE1_5"
            or "EOC_STARE2"
        transition.call_eoc(next_eoc, { actor = p.actor, target = p.target }, { optional = true })
        return false
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.stare",
    kind = "action",
    params = { actor = "creature?", spell_level = "number?", target = "creature?" },
    run = function(p)
        if MH.has_worn_flag(p.actor, "DIMENSIONAL_ANCHOR")
            or MH.char_has_flag(p.target, "DIMENSIONAL_ANCHOR") then
            services.messages.add(services.translate("You feel a strange reverberation across your body."), "warning")
            return true
        end
        if ccb.content.is_mod_active("mindovermatter") or ccb.content.is_mod_active("xedra_evolved") then
            transition.call_eoc("EOC_STARE1", { actor = p.actor, target = p.target }, { optional = true })
        else
            hooks.call("magiclysm:encounters_perks.stare1", { actor = p.actor, target = p.target })
        end
        return false
    end,
})

hooks.define({
    id = "magiclysm:encounters_perks.sun_mage_buff",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        if not p.actor then
            return false
        end
        if not MH.has_trait(p.actor, "SUN_MAGE") then
            services.variables.set(p.actor, "eoc_deact:SUN_MAGE_BUFF", 1)
            return false
        end
        if (not MH.is_night() and MH.is_outside(p.actor))
            or MH.has_items(p.actor, "pocket_sun", 1, 0) then
            MH.add_effect(p.actor, "sun_mage_buff", 600, nil, 1)
            return true
        end
        return false
    end,
})
