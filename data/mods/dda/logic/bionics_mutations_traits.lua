-- DDA mutations, dermatik, marloss, changing/radiation, mutes, ink, chitin, fur, and quadraphract hooks.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local H = require("logic.shared.char_bio_helpers")
local services = ccb.services

-- Dermatik parasite lifecycle

local function is_dermatik_event(p)
    return type(p) == "table" and p.effect == "dermatik"
end

hooks.define({
    id = "dda:bionics_mutations.dermatik_visible_init",
    kind = "action",
    params = { actor = "creature?", bodypart = "any?", effect = "any?" },
    when = is_dermatik_event,
    run = function(p)
        if not is_dermatik_event(p) then
            return false
        end
        H.set_global("IMPREGNATED_BODYPART", p.bodypart ~= nil and tostring(p.bodypart) or "")
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.dermatik_birth_init",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if H.vitamin(actor, "dermatik_larva_size") < 1440 or not H.prob(1, 3) then
            return false
        end
        H.remove_effect(actor, "dermatik")
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.dermatik_birth",
    kind = "action",
    params = { actor = "creature?", effect = "any?" },
    when = is_dermatik_event,
    run = function(p)
        if not is_dermatik_event(p) then
            return false
        end
        local actor = H.resolve_actor(p)
        if H.vitamin(actor, "dermatik_larva_size") >= 1440 then
            if H.has_effect(actor, "sleep") then
                H.remove_effect(actor, "sleep")
            end
            local n_larva = H.creature_size(actor)
            H.set_global("NUM_LARVA", n_larva)
            H.msg("<global_val:NUM_LARVA> dermatik larvae bursts out of the bulge of flesh on your <global_val:IMPREGNATED_BODYPART>!", "bad", actor)
            local pos = H.creature_pos(actor)
            local mg = H.safe_id("monster", "mon_dermatik_larva") or H.safe_id("monster_group", "mon_dermatik_larva")
            if pos and mg then
                services.spawns.population(mg, pos, {
                    count = math.floor(n_larva),
                    min_radius = 1,
                    max_radius = 4,
                })
            end
            if pos then
                H.add_field_area(pos, "fd_blood", { radius = 1, intensity = 3 })
            end
            H.adjust_char(actor, { moves = -600 })
            local suck = H.rand_float(21, 30)
            H.set_global("HOW_MUCH_WILL_THIS_SUCK", suck)
            H.adjust_vitamin(actor, "blood", -(suck * 100))
            H.adjust_vitamin(actor, "redcells", -(suck * 100))
            local bp = H.global_str("IMPREGNATED_BODYPART", "")
            H.add_effect(actor, "bleed", suck * 60, bp)
            H.adjust_char(actor, { pain = math.floor(suck * 2) })
            H.adjust_hp(actor, bp, -(suck * 2))
        else
            H.adjust_vitamin(actor, "mutant_toxin", H.vitamin(actor, "dermatik_larva_size") / 3)
        end
        H.remove_effect(actor, "dermatik_visible")
        H.set_vitamin(actor, "dermatik_larva_size", 0)
        return true
    end,
})

-- Marloss addictions

for _, spec in ipairs({
    { id = "dda:bionics_mutations.marloss_b_addiction", add = "marloss_b", msg = "You daydream about nutty cyan seeds as big as your hand." },
    { id = "dda:bionics_mutations.marloss_r_addiction", add = "marloss_r", msg = "You daydream about luscious pink berries as big as your fist." },
    { id = "dda:bionics_mutations.marloss_y_addiction", add = "marloss_y", msg = "You daydream about succulent, pale golden gel, sweet but light." },
}) do
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = H.resolve_actor(p)
            local intensity = H.addiction_intensity(actor, spec.add)
            if H.rand_int(0, 800) > H.addiction_rational(800, 20, intensity) then
                return false
            end
            H.add_morale(actor, "morale_craving_marloss", -5, -30, 3600, 1800)
            H.msg(spec.msg, "info", actor)
            if H.char_need(actor, "focus") > 40 then
                H.adjust_needs(actor, "focus", -1)
            end
            return true
        end,
    })
end

-- Changing mutation progression & radiation

hooks.define({
    id = "dda:bionics_mutations.changing_failed",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        if not H.prob(1, 4) then
            return false
        end
        local actor = H.resolve_actor(p)
        services.messages.add(H.expand_snippet_category("<CHANGING_FAILED>", actor), "bad")
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.changing_successful",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        services.messages.add(H.expand_snippet_category("<CHANGING_SUCCESS>", actor), "mixed")
        H.grant_trait(actor, "CHANGING")
        H.mutate(actor, 0, true)
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.changing_reqs_not_met",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        if not H.prob(1, 3) then
            return false
        end
        local actor = H.resolve_actor(p)
        services.messages.add(H.expand_snippet_category("<CHANGING_ENDS>", actor), "bad")
        H.lose_trait(actor, "CHANGING")
        H.set_vitamin(actor, "mutagen", 0)
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.changing_mutate2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if H.vitamin(actor, "mutagen") >= 300 then
            H.msg("You feel a deep, churning sensation fill your body.", "mixed", actor)
            H.mutate(actor, 0, true)
            H.adjust_vitamin(actor, "mutagen", -60)
            H.adjust_vitamin(actor, "mutagen", -H.rand_int(0, 80))
            return true
        end
        hooks.call("dda:bionics_mutations.changing_reqs_not_met", { actor = actor })
        return false
    end,
})

hooks.define({
    id = "dda:bionics_mutations.changing_initiate_check",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if H.has_flag(actor, "CHANGING") then
            return H.deact_char(actor, "eoc_deact:changing_initiate_check")
        end
        local mutagen = H.vitamin(actor, "mutagen")
        if mutagen < 450 then
            return false
        end
        H.pick_weighted({
            { weight = 2500, run = "dda:bionics_mutations.changing_failed" },
            { weight = mutagen, run = "dda:bionics_mutations.changing_successful" },
        }, actor, p)
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.changing_mutate",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if not H.has_flag(actor, "CHANGING") then
            return H.deact_char(actor, "eoc_deact:changing_mutate")
        end
        hooks.call("dda:bionics_mutations.changing_mutate2", { actor = actor })
        return true
    end,
})

local function has_actor(p)
    return H.resolve_actor(p) ~= nil
end

hooks.define({
    id = "dda:bionics_mutations.radiation_mutation",
    kind = "action",
    params = { actor = "creature?" },
    when = has_actor,
    run = function(p)
        local actor = H.resolve_actor(p)
        if not actor then
            return false
        end
        local cat = H.expand_snippet_category("<radiation_category>", actor)
        H.mutate_category(actor, cat, false, true)
        return true
    end,
})

-- Spiders, bioluminescence, generic spell mutations, and eyestalks

local function can_pre_threshold_spider_sleep(p)
    local actor = H.resolve_actor(p)
    local pos = H.creature_pos(actor)
    return H.has_trait(actor, "WEB_WALKER")
        and not H.has_trait(actor, "WEB_SPINNER")
        and not H.has_trait(actor, "WEB_WEAVER")
        and pos ~= nil
        and H.field_strength(pos, "fd_web") < 3
end

hooks.define({
    id = "dda:bionics_mutations.pre_threshold_spider_sleep_mutation",
    kind = "action",
    params = { actor = "creature?" },
    when = can_pre_threshold_spider_sleep,
    run = function(p)
        if not can_pre_threshold_spider_sleep(p) then
            return false
        end
        H.transform_pos_radius(H.creature_pos(H.resolve_actor(p)), 0, "spider_clear_webs")
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.cellar_spider_leg",
    kind = "action",
    params = { actor = "creature?", target = "creature?", spell_level = "number?" },
    run = function(p)
        if not H.prob(1, 2) then
            return false
        end
        local actor = H.resolve_actor(p)
        local pos = H.creature_pos(actor)
        local mg = H.safe_id("monster", "mon_spider_cellar_leg") or H.safe_id("monster_group", "mon_spider_cellar_leg")
        if pos and mg then
            local sr = services.spawns.population(mg, pos, {
                count = H.rand_int(1, 4),
                min_radius = 1,
                max_radius = 3,
            })
            if sr.ok and sr.value and (sr.value.spawned or 0) > 0 then
                H.msg("The maimed leg wriggles loose!", "warning", actor)
            end
        end
        H.remove_effect(actor, "maimed_leg")
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.generic_spell_mutation_act",
    kind = "action",
    params = { actor = "creature?", message_success = "any?", spell_to_cast = "any?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        local spell_id = p and type(p.spell_to_cast) == "string" and p.spell_to_cast or ""
        local msg = p and type(p.message_success) == "string" and H.expand_text(p.message_success, actor) or ""
        H.cast_spell(actor, spell_id, { targeted = true, message = msg })
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.generic_spell_mutation",
    kind = "action",
    params = {
        actor = "creature?",
        energy_amount = "any?",
        message_fail = "any?",
        prep_time = "any?",
        spell_to_cast = "any?",
        message_success = "any?",
    },
    run = function(p)
        local actor = H.resolve_actor(p)
        local energy = tonumber(p and p.energy_amount) or 0
        if type(p) == "table"
            and p.prep_time ~= nil
            and type(p.spell_to_cast) == "string"
            and p.message_success ~= nil
            and p.message_fail ~= nil
            and H.char_need(actor, "stamina") > energy then
            H.adjust_char(actor, { moves = -math.floor((tonumber(p.prep_time) or 0) * 100) })
            H.adjust_needs(actor, "stamina", -energy)
            hooks.call("dda:bionics_mutations.generic_spell_mutation_act", {
                actor = actor,
                spell_to_cast = p.spell_to_cast,
                message_success = p.message_success,
            })
            return true
        end
        H.msg(p and type(p.message_fail) == "string" and p.message_fail or "", "bad", actor)
        return false
    end,
})

hooks.define({
    id = "dda:bionics_mutations.biolum3_activated",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        hooks.call("dda:bionics_mutations.generic_spell_mutation", {
            actor = H.resolve_actor(p),
            prep_time = 3,
            spell_to_cast = "spell_spit_flare",
            message_success = "You launch a glob of bioluminescent material!",
            message_fail = "Your body is too starved to activate your bioluminescent flare.",
        })
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.insect_wings_shutoff",
    kind = "action",
    params = { actor = "creature?" },
    run = function(_)
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.mut_eyestalk",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if not H.has_trait(actor, "EYESTALKS1") then
            return H.deact_char(actor, "eoc_deact:mut_eyestalk")
        end
        if H.has_effect(actor, "visuals") or H.has_effect(actor, "narcosis") then
            return false
        end
        H.msg("Your vision inverts!", "bad", actor)
        H.play_sound_if_audible("pixelated", "bionics", 50)
        H.add_effect(actor, "visuals", 600)
        return true
    end,
})

-- Mutes and ink glands

local function is_trait_match(p, names)
    local tr = type(p) == "table" and p.trait or nil
    for i = 1, #names do
        if tr == names[i] then
            return true
        end
    end
    return false
end

hooks.define({
    id = "dda:bionics_mutations.dextrous_paws_lose",
    kind = "action",
    params = { actor = "creature?", trait = "any?" },
    when = function(p) return is_trait_match(p, { "PAWS_LITTLE", "PAWS_RAT" }) end,
    run = function(p)
        if not is_trait_match(p, { "PAWS_LITTLE", "PAWS_RAT" }) then
            return false
        end
        local actor = H.resolve_actor(p)
        H.forget_recipe(actor, "prac_dextrous_paws")
        H.set_var(actor, "progress_dextrous_paws_usage", 0)
        H.msg("You've got your old fingers back.  They feel almost hypermobile compared to before.", "neutral", actor)
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.mute_dexterous_paws_gain",
    kind = "action",
    params = { actor = "creature?", trait = "any?" },
    when = function(p) return is_trait_match(p, { "PAWS_LITTLE", "PAWS_RAT" }) end,
    run = function(p)
        if not is_trait_match(p, { "PAWS_LITTLE", "PAWS_RAT" }) then
            return false
        end
        H.learn_recipe(H.resolve_actor(p), "prac_dextrous_paws")
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.mute_beak_lose_1",
    kind = "action",
    params = { actor = "creature?", trait = "any?" },
    when = function(p) return is_trait_match(p, { "BEAK" }) end,
    run = function(p)
        if not is_trait_match(p, { "BEAK" }) then
            return false
        end
        local actor = H.resolve_actor(p)
        hooks.schedule(1, "dda:bionics_mutations.mute_beak_lose_2", { actor = actor }, actor and { scope = "character", actor = actor } or nil)
        return true
    end,
})

local function can_mute_beak_lose_2(p)
    return not H.has_any_trait(H.resolve_actor(p), { "BEAK_HUM", "BEAK_PECK" })
end

hooks.define({
    id = "dda:bionics_mutations.mute_beak_lose_2",
    kind = "action",
    params = { actor = "creature?" },
    when = can_mute_beak_lose_2,
    run = function(p)
        if not can_mute_beak_lose_2(p) then
            return false
        end
        local actor = H.resolve_actor(p)
        H.forget_recipe(actor, "prac_unmute_bird")
        H.forget_recipe(actor, "prac_unmute_ceph")
        H.lose_trait(actor, "MUTE_BIRD")
        H.lose_trait(actor, "MUTE_BIRD_OK")
        H.lose_trait(actor, "MUTE_CEPH")
        H.lose_trait(actor, "MUTE_CEPH_OK")
        H.set_var(actor, "progress_unmute_bird", 0)
        H.set_var(actor, "progress_unmute_ceph", 0)
        H.msg("You grasp at the base of your beak and feel the familiar contours of your old mouth.  You give it a try and your voice sounds almost like before.", "neutral", actor)
        return true
    end,
})

local function can_mute_bird_gain(p)
    local actor = H.resolve_actor(p)
    return is_trait_match(p, { "BEAK" })
        and H.vitamin(actor, "mutagen_bird") > H.vitamin(actor, "mutagen_cephalopod")
end

hooks.define({
    id = "dda:bionics_mutations.mute_bird_gain",
    kind = "action",
    params = { actor = "creature?", trait = "any?" },
    when = can_mute_bird_gain,
    run = function(p)
        if not can_mute_bird_gain(p) then
            return false
        end
        local actor = H.resolve_actor(p)
        H.learn_recipe(actor, "prac_unmute_bird")
        H.grant_trait(actor, "MUTE_BIRD")
        return true
    end,
})

local function can_mute_cephalopod_gain(p)
    local actor = H.resolve_actor(p)
    return is_trait_match(p, { "BEAK" })
        and H.vitamin(actor, "mutagen_bird") < H.vitamin(actor, "mutagen_cephalopod")
end

hooks.define({
    id = "dda:bionics_mutations.mute_cephalopod_gain",
    kind = "action",
    params = { actor = "creature?", trait = "any?" },
    when = can_mute_cephalopod_gain,
    run = function(p)
        if not can_mute_cephalopod_gain(p) then
            return false
        end
        local actor = H.resolve_actor(p)
        H.learn_recipe(actor, "prac_unmute_ceph")
        H.grant_trait(actor, "MUTE_CEPH")
        return true
    end,
})

local function can_mute_gastropod_gain(p)
    local actor = H.resolve_actor(p)
    return is_trait_match(p, { "GASTROPOD_EXTREMITY2" })
        and not H.has_trait(actor, "MUTE_GASTROPOD_OK")
        and not H.has_trait(actor, "MUTE_GASTROPOD")
end

hooks.define({
    id = "dda:bionics_mutations.mute_gastropod_gain",
    kind = "action",
    params = { actor = "creature?", trait = "any?" },
    when = can_mute_gastropod_gain,
    run = function(p)
        if not can_mute_gastropod_gain(p) then
            return false
        end
        local actor = H.resolve_actor(p)
        H.learn_recipe(actor, "prac_unmute_gastropod")
        H.grant_trait(actor, "MUTE_GASTROPOD")
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.mute_gastropod_lose_1",
    kind = "action",
    params = { actor = "creature?", trait = "any?" },
    when = function(p) return is_trait_match(p, { "GASTROPOD_EXTREMITY2", "GASTROPOD_EXTREMITY3" }) end,
    run = function(p)
        if not is_trait_match(p, { "GASTROPOD_EXTREMITY2", "GASTROPOD_EXTREMITY3" }) then
            return false
        end
        local actor = H.resolve_actor(p)
        hooks.schedule(1, "dda:bionics_mutations.mute_gastropod_lose_2", { actor = actor }, actor and { scope = "character", actor = actor } or nil)
        return true
    end,
})

local function can_mute_gastropod_lose_2(p)
    local actor = H.resolve_actor(p)
    return not H.has_trait(actor, "GASTROPOD_EXTREMITY3")
        and not H.has_trait(actor, "GASTROPOD_EXTREMITY_2")
end

hooks.define({
    id = "dda:bionics_mutations.mute_gastropod_lose_2",
    kind = "action",
    params = { actor = "creature?" },
    when = can_mute_gastropod_lose_2,
    run = function(p)
        if not can_mute_gastropod_lose_2(p) then
            return false
        end
        local actor = H.resolve_actor(p)
        H.forget_recipe(actor, "prac_unmute_gastropod")
        H.lose_trait(actor, "MUTE_GASTROPOD")
        H.lose_trait(actor, "MUTE_GASTROPOD_OK")
        H.msg("You cough up a lot of off-color blood, but you swear in your own old voice again afterwards.", "neutral", actor)
        H.set_var(actor, "progress_unmute_gastropod", 0)
        return true
    end,
})

for _, spec in ipairs({
    { id = "dda:bionics_mutations.mute_insect_gain", trait = "PROBOSCIS", recipe = "prac_unmute_insect", mut = "MUTE_INSECT" },
    { id = "dda:bionics_mutations.mute_slime_gain", trait = "AMORPHOUS", recipe = "prac_unmute_slime", mut = "MUTE_SLIME" },
}) do
    local function can_gain(p)
        return is_trait_match(p, { spec.trait })
    end
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?", trait = "any?" },
        when = can_gain,
        run = function(p)
            if not can_gain(p) then
                return false
            end
            local actor = H.resolve_actor(p)
            H.learn_recipe(actor, spec.recipe)
            H.grant_trait(actor, spec.mut)
            return true
        end,
    })
end

for _, spec in ipairs({
    { id = "dda:bionics_mutations.mute_bird_start", prof = "mutant_patient_bird", recipe = "prac_unmute_bird" },
    { id = "dda:bionics_mutations.mute_cephalopod_start", prof = "mutant_patient_cephalopod", recipe = "prac_unmute_ceph" },
    { id = "dda:bionics_mutations.mute_insect_start", prof = "mutant_patient_insect", recipe = "prac_unmute_insect" },
}) do
    local function can_start(p)
        return H.has_profession(H.resolve_actor(p), spec.prof)
    end
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        when = can_start,
        run = function(p)
            if not can_start(p) then
                return false
            end
            H.learn_recipe(H.resolve_actor(p), spec.recipe)
            return true
        end,
    })
end

local function can_ink_cleanup(p)
    return H.has_effect(H.resolve_actor(p), "ink_gland_ink") and is_trait_match(p, { "INK_GLANDS" })
end

hooks.define({
    id = "dda:bionics_mutations.ink_gland_ink_cleanup",
    kind = "action",
    params = { actor = "creature?", trait = "any?" },
    when = can_ink_cleanup,
    run = function(p)
        if not can_ink_cleanup(p) then
            return false
        end
        H.remove_effect(H.resolve_actor(p), "ink_gland_ink")
        return true
    end,
})

local function can_ink_recharge(p)
    local actor = H.resolve_actor(p)
    if not H.has_trait(actor, "INK_GLANDS") or H.has_effect(actor, "ink_gland_ink", nil, 4) then
        return false
    end
    local s = H.char_snap(actor)
    local kcal_pct = (s and s.needs and s.needs.kcal_percent) or 0
    local thirst = (s and s.needs and (s.needs.instant_thirst or s.needs.thirst)) or H.needs_val(actor, "thirst")
    return kcal_pct > 33 and thirst < 240
end

hooks.define({
    id = "dda:bionics_mutations.ink_gland_recharge_timer",
    kind = "action",
    params = { actor = "creature?" },
    when = can_ink_recharge,
    run = function(p)
        if not can_ink_recharge(p) then
            return false
        end
        local actor = H.resolve_actor(p)
        H.adjust_calories(actor, -47, false)
        H.adjust_needs(actor, "thirst", 4)
        local cur = H.effect_intensity(actor, "ink_gland_ink")
        H.add_effect(actor, "ink_gland_ink", -1, nil, cur + 1)
        return true
    end,
})

local function rand_range(lo, hi)
    return function(_)
        return H.rand_int(lo, hi)
    end
end

H.register_char_recurring({
    { id = "dda:bionics_mutations.dermatik_birth_init", interval = rand_range(180, 600), legacy_due_key = "__ccb_recurring_17914958066007315058", deact_key = "eoc_deact:EOC_DERMATIK_BIRTH_INIT" },
    { id = "dda:bionics_mutations.changing_initiate_check", interval = rand_range(1800, 2700), legacy_due_key = "__ccb_recurring_7651306015267333802", deact_key = "eoc_deact:changing_initiate_check" },
    { id = "dda:bionics_mutations.changing_mutate", interval = rand_range(3600, 21600), legacy_due_key = "__ccb_recurring_476679604652635590", deact_key = "eoc_deact:changing_mutate" },
    { id = "dda:bionics_mutations.mut_eyestalk", interval = rand_range(8100, 36900), legacy_due_key = "__ccb_recurring_14087226605988802586", deact_key = "eoc_deact:mut_eyestalk" },
    { id = "dda:bionics_mutations.ink_gland_recharge_timer", interval = rand_range(1080, 1320), legacy_due_key = "__ccb_recurring_3687524266365985242", deact_key = "eoc_deact:EOC_ink_gland_recharge_timer" },
})
