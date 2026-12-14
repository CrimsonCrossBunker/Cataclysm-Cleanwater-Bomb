-- DDA character needs, addictions, afflictions, social traits, allergies, and directional helpers.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local H = require("logic.shared.char_bio_helpers")
local services = ccb.services

-- Addictions and afflictions

hooks.define({
    id = "dda:character_needs.caffeine_addiction",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        local intensity = H.addiction_intensity(actor, "caffeine")
        if H.rand_int(0, 2000) > H.addiction_rational(2000, 20, intensity) then
            return false
        end
        H.msg("You want some caffeine.", "warning", actor)
        H.add_morale(actor, "morale_craving_caffeine", -5, -30, 3600, 1800)
        if H.needs_val(actor, "stimulant") > intensity * -10 and H.rand_int(0, 10) < intensity then
            H.adjust_needs(actor, "stimulant", -1)
        end
        if intensity >= 8 and H.rand_int(0, 392) < intensity then
            H.msg("Your hands start shaking… you need it bad!", "bad", actor)
            H.add_effect(actor, "shakes", 120)
        end
        return true
    end,
})

local NOOP_NEEDS_HOOKS = {
    "dda:character_needs.conjunctivitis",
    "dda:character_needs.pre_conjunctivitis_bacterial",
    "dda:character_needs.pre_conjunctivitis_viral",
    "dda:character_needs.conjunctivitis_itch",
    "dda:character_needs.bile_in_eyes",
    "dda:character_needs.bile_stink",
    "dda:character_needs.bile_unstink",
}

for i = 1, #NOOP_NEEDS_HOOKS do
    hooks.define({
        id = NOOP_NEEDS_HOOKS[i],
        kind = "action",
        params = { actor = "creature?" },
        run = function(_)
            return true
        end,
    })
end

hooks.define({
    id = "dda:character_needs.dermatik_formication",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if not H.has_effect(actor, "dermatik")
            or H.has_effect(actor, "formication")
            or H.has_effect(actor, "took_antihistamine") then
            return false
        end
        local denom = math.max(360, 2000 - H.vitamin(actor, "dermatik_larva_size"))
        if not H.prob(1, denom) then
            return false
        end
        local bp = H.global_str("IMPREGNATED_BODYPART", "")
        H.msg("The growth in your " .. bp .. " itches!", "bad", actor)
        local vis_int = H.effect_intensity(actor, "dermatik_visible", bp)
        H.add_effect(actor, "formication", 360, bp, vis_int > 0 and vis_int or 1)
        return true
    end,
})

-- Social / Asocial traits

for _, spec in ipairs({
    { id = "dda:character_needs.asocial1_bonus", flag = "ASOCIAL1", dur = 7200, forbid = { "took_prozac", "narcosis" }, clear = { "asocial_dissatisfied", "asocial_satisfied" }, add = "asocial_satisfied", any = 0 },
    { id = "dda:character_needs.asocial2_bonus", flag = "ASOCIAL2", dur = 21600, forbid = { "valium", "took_xanax", "took_prozac", "narcosis", "sleep", "drunk" }, clear = { "asocial_dissatisfied" }, add = "asocial_satisfied", any = 0 },
    { id = "dda:character_needs.social1_bonus", flag = "SOCIAL1", not_flag = "PSYCHOPATH", dur = 7200, forbid = { "took_prozac", "narcosis" }, clear = { "social_dissatisfied", "social_satisfied" }, add = "social_satisfied", att = "any", gt = 0 },
    { id = "dda:character_needs.social2_bonus", flag = "SOCIAL2", not_flag = "PSYCHOPATH", dur = 21600, forbid = { "took_prozac", "narcosis" }, clear = { "social_dissatisfied", "social_satisfied" }, add = "social_satisfied", att = "allies", gt = 0 },
}) do
    local function can_bonus(p)
        local actor = H.resolve_actor(p)
        if not H.has_flag(actor, spec.flag) or (spec.not_flag and H.has_flag(actor, spec.not_flag)) or H.has_any_effect(actor, spec.forbid) then
            return false
        end
        local near = H.chars_nearby(actor, 30, spec.att or "any")
        return spec.gt and (near > spec.gt) or (near == spec.any)
    end
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        when = can_bonus,
        run = function(p)
            if not can_bonus(p) then
                return false
            end
            local actor = H.resolve_actor(p)
            for j = 1, #spec.clear do
                H.remove_effect(actor, spec.clear[j])
            end
            H.add_effect(actor, spec.add, spec.dur)
            return true
        end,
    })
end

local function can_asocial2_penalty(p)
    local actor = H.resolve_actor(p)
    if not H.has_flag(actor, "ASOCIAL2")
        or H.has_any_effect(actor, { "took_prozac", "valium", "took_xanax", "narcosis" }) then
        return false
    end
    local asleep_or_drunk = H.has_effect(actor, "sleep") or H.has_effect(actor, "drunk")
    if asleep_or_drunk then
        return H.chars_nearby(actor, 1, "any") > 0
    end
    return H.chars_nearby(actor, 30, "any") > 0
end

hooks.define({
    id = "dda:character_needs.asocial2_penalty",
    kind = "action",
    params = { actor = "creature?" },
    when = can_asocial2_penalty,
    run = function(p)
        if not can_asocial2_penalty(p) then
            return false
        end
        local actor = H.resolve_actor(p)
        H.remove_effect(actor, "asocial_satisfied")
        local cur = H.effect_intensity(actor, "asocial_dissatisfied")
        if cur > 0 then
            H.adjust_effect_intensity(actor, "asocial_dissatisfied", 1)
        else
            H.add_effect(actor, "asocial_dissatisfied", -1, nil, 1)
        end
        H.msg("You'd really rather be by yourself.", "bad", actor)
        return true
    end,
})

local function can_asocial2_penalty_reset(p)
    local actor = H.resolve_actor(p)
    if not H.has_flag(actor, "ASOCIAL2") then
        return false
    end
    if H.has_any_effect(actor, { "took_prozac", "valium", "took_xanax", "narcosis" }) then
        return true
    end
    local asleep_or_drunk = H.has_effect(actor, "sleep") or H.has_effect(actor, "drunk")
    if asleep_or_drunk then
        return H.chars_nearby(actor, 1, "any") == 0
    end
    return H.chars_nearby(actor, 30, "any") == 0
end

hooks.define({
    id = "dda:character_needs.asocial2_penalty_reset",
    kind = "action",
    params = { actor = "creature?" },
    when = can_asocial2_penalty_reset,
    run = function(p)
        if not can_asocial2_penalty_reset(p) then
            return false
        end
        H.remove_effect(H.resolve_actor(p), "asocial_dissatisfied")
        return true
    end,
})

-- Social bonus/penalty continuation

local function can_social2_penalty(p)
    local actor = H.resolve_actor(p)
    return H.has_flag(actor, "SOCIAL2")
        and H.chars_nearby(actor, 30, "allies") == 0
        and not H.has_any_effect(actor, { "took_prozac", "valium", "took_xanax", "drunk", "narcosis" })
end

hooks.define({
    id = "dda:character_needs.social2_penalty",
    kind = "action",
    params = { actor = "creature?" },
    when = can_social2_penalty,
    run = function(p)
        if not can_social2_penalty(p) then
            return false
        end
        local actor = H.resolve_actor(p)
        H.remove_effect(actor, "social_satisfied")
        local cur = H.effect_intensity(actor, "social_dissatisfied")
        if cur > 0 then
            H.adjust_effect_intensity(actor, "social_dissatisfied", 1)
        else
            H.add_effect(actor, "social_dissatisfied", -1, nil, 1)
        end
        H.msg("You could use some friendly company.", "bad", actor)
        return true
    end,
})

for _, spec in ipairs({
    { id = "dda:character_needs.social_reset_drugs", effs = { "valium", "took_xanax" } },
    { id = "dda:character_needs.social_reset_sleep", effs = { "narcosis", "sleep" } },
}) do
    local function can_reset(p)
        local actor = H.resolve_actor(p)
        return H.has_any_effect(actor, spec.effs) and H.has_effect(actor, "social_dissatisfied")
    end
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        when = can_reset,
        run = function(p)
            if not can_reset(p) then
                return false
            end
            local actor = H.resolve_actor(p)
            H.remove_effect(actor, "asocial_dissatisfied")
            H.remove_effect(actor, "social_dissatisfied")
            return true
        end,
    })
end

hooks.define({
    id = "dda:character_needs.asocial_dissatisfied",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if H.has_effect(actor, "asocial_dissatisfied") then
            local inten = H.effect_intensity(actor, "asocial_dissatisfied")
            H.add_morale(actor, "morale_social", inten * -7, -21, 86400, 86400)
            return true
        end
        H.remove_morale(actor, "morale_asocial_dissatisfied")
        return false
    end,
})

hooks.define({
    id = "dda:character_needs.asocial_satisfied",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if H.has_effect(actor, "asocial_satisfied") then
            H.add_morale(actor, "morale_asocial", 10, 10, 86400, 86400)
            return true
        end
        H.remove_morale(actor, "morale_asocial")
        return false
    end,
})

hooks.define({
    id = "dda:character_needs.social_dissatisfied",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if H.has_effect(actor, "social_dissatisfied") then
            local inten = H.effect_intensity(actor, "social_dissatisfied")
            H.add_morale(actor, "morale_asocial", inten * -7, -21, 86400, 86400)
            return true
        end
        H.remove_morale(actor, "morale_social_dissatisfied")
        return false
    end,
})

hooks.define({
    id = "dda:character_needs.social_satisfied",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if H.has_trait(actor, "CANNIBAL") and H.has_trait(actor, "PSYCHOPATH") then
            H.add_morale(actor, "morale_social", 6, 6, 86400, 86400)
            return true
        end
        H.remove_morale(actor, "morale_social")
        return false
    end,
})

-- Bile, eyes, portal attacks, ink, and time dilation

local function is_boomered_event(p)
    return type(p) == "table" and p.effect == "boomered"
end

hooks.define({
    id = "dda:character_needs.boomer_bile_affliction",
    kind = "action",
    params = { actor = "creature?", effect = "any?" },
    when = is_boomered_event,
    run = function(p)
        if not is_boomered_event(p) then
            return false
        end
        local actor = H.resolve_actor(p)
        local cur_stink = H.effect_dur_turns(actor, "bile_stink")
        local stink_dur = cur_stink > 0 and (cur_stink + 300) or 600
        local mult = H.has_trait(actor, "SQUEAMISH") and -2 or -1
        H.add_effect(actor, "bile_stink", stink_dur)
        if not (H.has_flag(actor, "IRRITANT_IMMUNE") or H.has_worn_flag(actor, "IRRITANT_IMMUNE")) then
            local cur_irr = H.effect_dur_turns(actor, "bile_irritant")
            local irr_dur = cur_irr > 0 and (cur_irr + 120 + H.rand_int(0, 90)) or (240 + H.rand_int(0, 180))
            mult = mult * (H.has_trait(actor, "SQUEAMISH") and 4 or 2)
            H.add_effect(actor, "bile_irritant", irr_dur)
        end
        if not H.has_any_trait(actor, { "SAPROVORE", "EATDEAD", "THRESH_SLIME" }) then
            H.add_morale(actor, "morale_bile", mult * 3, mult * 6, stink_dur, math.floor(stink_dur / 2))
        else
            H.add_morale(actor, "morale_bile", mult, mult * 2, math.floor(stink_dur / 2), math.floor(stink_dur / 4))
        end
        return true
    end,
})

hooks.define({
    id = "dda:character_needs.boomered_apply_conjunctivitis",
    kind = "action",
    params = { actor = "creature?", bodypart = "any?", effect = "any?" },
    run = function(p)
        if type(p) ~= "table" or p.effect ~= "boomered" or p.bodypart ~= "eyes" then
            return false
        end
        local actor = H.resolve_actor(p)
        if H.has_trait(actor, "COMPOUND_EYES")
            or H.has_trait(actor, "SEESLEEP")
            or H.has_bionic(actor, "armor_bio_eyes") then
            return false
        end
        local cov = H.coverage(actor, "eyes")
        if cov >= H.rand_int(0, 100) or not H.prob(2, 3) then
            return false
        end
        H.remove_effect(actor, "conjunctivitis", "eyes")
        local dur = math.floor(((1 - (cov / 100)) * H.rand_int(0, 345600)) + 86400)
        H.add_effect(actor, "conjunctivitis", dur, "eyes")
        return true
    end,
})

local function can_conjunctivitis_sting(p)
    local actor = H.resolve_actor(p)
    return H.has_effect(actor, "conjunctivitis", "eyes") and not H.has_effect(actor, "sleep")
end

hooks.define({
    id = "dda:character_needs.conjunctivitis_sting",
    kind = "action",
    params = { actor = "creature?" },
    when = can_conjunctivitis_sting,
    run = function(p)
        if not can_conjunctivitis_sting(p) then
            return false
        end
        local actor = H.resolve_actor(p)
        local cur = H.effect_intensity(actor, "smoke_eyes", "eyes")
        H.add_effect(actor, "smoke_eyes", 300, "eyes", cur + 1)
        return true
    end,
})

hooks.define({
    id = "dda:character_needs.guilt_attack",
    kind = "action",
    params = { actor = "creature?", target = "creature?", spell_level = "number?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        H.set_global("portal_dungeon_carry_strength", math.max(H.global_num("portal_dungeon_carry_strength", 0) - 1, -75))
        H.add_effect(actor, "strengthened_gravity", H.rand_int(14400, 21600))
        return true
    end,
})

hooks.define({
    id = "dda:character_needs.sloth_attack",
    kind = "action",
    params = { actor = "creature?", target = "creature?", spell_level = "number?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        H.set_global("portal_dungeon_slow_strength", math.max(H.global_num("portal_dungeon_slow_strength", 0) - 1, -75))
        H.add_effect(actor, "slowed_time", H.rand_int(14400, 21600))
        return true
    end,
})

hooks.define({
    id = "dda:character_needs.impossible_shape_attack",
    kind = "action",
    params = { actor = "creature?", target = "creature?", spell_level = "number?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        local visible = H.can_see(actor)
        if visible and not H.has_trait(actor, "anti_shape") then
            if H.var_num(actor, "madness", 0) >= 10 then
                H.add_effect(actor, "nightmares", 64800)
                H.add_effect(actor, "disrupted_sleep", 64800)
                H.add_morale(actor, "morale_impossible_shape", -20, -60, 129600, 86400)
                H.adjust_pain(actor, 3, true)
                H.set_var(actor, "madness", 0)
                H.msg("Your mind lurches, the shapes and figures dance across your vision, you feel like your head is going to explode.", "neutral", actor)
            else
                H.adjust_pain(actor, 3, true)
                H.adjust_var_num(actor, "madness", 1)
                H.msg("You can't look away from the impossible shape, staring at it is making you feel sick, you have to get away!", "neutral", actor)
            end
            return true
        end
        if visible then
            H.msg("You could never describe its appearance, but you perceive the impossible shape as you would any other.", "neutral", actor)
        end
        return false
    end,
})

local function can_ink_grand_spray(p)
    return H.effect_intensity(H.resolve_actor(p), "ink_gland_ink") > 1
end

hooks.define({
    id = "dda:character_needs.ink_grand_spray",
    kind = "action",
    params = { actor = "creature?", target = "creature?", spell_level = "number?" },
    when = can_ink_grand_spray,
    run = function(p)
        if not can_ink_grand_spray(p) then
            return false
        end
        local actor = H.resolve_actor(p)
        local tgt = H.resolve_target(p)
        local opts = { min_level = p and p.spell_level or 0 }
        local tpos = tgt and H.creature_pos(tgt) or nil
        if tpos then
            opts.target = tpos
        end
        H.cast_spell(actor, "ink_gland_spray", opts)
        H.msg("Your ink glands spray some ink into your attacker's eyes!", "good", actor)
        H.adjust_effect_intensity(actor, "ink_gland_ink", -1)
        return true
    end,
})

hooks.define({
    id = "dda:character_needs.time_freeze",
    kind = "action",
    params = { actor = "creature?", act_cost = "number?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if H.has_effect(actor, "riding") then
            H.msg("You cannot activate Time Dilation while mounted.", "info", actor)
            hooks.call("dda:bionics_mutations.refund_power", {
                actor = actor,
                act_cost = (p and p.act_cost) or 0,
            })
            return true
        end
        H.msg("You activate your Time Dilation.", "info", actor)
        local pwr = H.bionic_power(actor, "power")
        H.set_moves(actor, -math.floor((pwr / -100000000) * 100))
        H.set_bionic_power(actor, 0)
        H.msg("Your speed suddenly increases!", "good", actor)
        if H.prob(1, 3) then
            H.msg("Your muscles tear with the strain!", "good", actor)
        end
        H.adjust_hp(actor, "arm_l", -H.rand_float(5, 10))
        H.adjust_hp(actor, "arm_r", -H.rand_float(5, 10))
        H.adjust_hp(actor, "leg_l", -H.rand_float(7, 12))
        H.adjust_hp(actor, "leg_r", -H.rand_float(7, 12))
        H.adjust_hp(actor, "torso", -H.rand_float(5, 15))
        if H.prob(1, 5) then
            H.add_effect(actor, "teleglow", H.rand_int(300, 2400))
        end
        return false
    end,
})

-- Pain tolerance, allergies, skin, seasonal affective, vitrified, and helpers

for _, spec in ipairs({
    { id = "dda:character_needs.painrec1_eoc", trait = "PAINREC1", delta = -3, deact = "eoc_deact:PAINREC1_EOC" },
    { id = "dda:character_needs.painrec2_eoc", trait = "PAINREC2", delta = -4, deact = "eoc_deact:PAINREC2_EOC" },
    { id = "dda:character_needs.painrec3_eoc", trait = "PAINREC3", delta = -5, deact = "eoc_deact:PAINREC3_EOC" },
}) do
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = H.resolve_actor(p)
            if not H.has_trait(actor, spec.trait) then
                return H.deact_char(actor, spec.deact)
            end
            if H.char_pain(actor) <= 0 then
                return false
            end
            H.adjust_pain(actor, spec.delta, true)
            return true
        end,
    })
end

hooks.define({
    id = "dda:character_needs.add_effect",
    kind = "action",
    params = { actor = "creature?", duration = "any?", effect = "any?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if p and type(p.effect) == "string" then
            H.add_effect(actor, p.effect, tonumber(p.duration) or 0)
        end
        return true
    end,
})

hooks.define({
    id = "dda:character_needs.bad_food_mood_debuff",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if H.has_effect(actor, "bad_food_ennui") then
            local v = H.vitamin(actor, "bad_food")
            H.add_morale(actor, "morale_bad_protein_bar", math.floor(v / -10), math.floor(v / -4), 86400, 86400)
            return true
        end
        H.remove_morale(actor, "morale_bad_protein_bar")
        return false
    end,
})

for _, dir in ipairs({ "north", "south", "east", "west" }) do
    hooks.define({
        id = "dda:character_needs.going_" .. dir,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = H.resolve_actor(p)
            H.set_var(actor, "dialogue_travel_direction_travel_direction", dir)
            H.set_var(actor, "dialogue_travel_direction_picked_direction", "yes")
            return true
        end,
    })
end

hooks.define({
    id = "dda:character_needs.scenario_paralyzepoison",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        H.add_effect(H.resolve_actor(p), "paralyzepoison", 600, nil, 3)
        return true
    end,
})

for _, spec in ipairs({
    { id = "dda:character_needs.hay_fever_spring_fall", seasons = { spring = true, autumn = true } },
    { id = "dda:character_needs.hay_fever_summer", seasons = { summer = true } },
}) do
    local function can_hay_fever(p)
        local actor = H.resolve_actor(p)
        return H.has_trait(actor, "SEASONAL_ALLERGIES")
            and spec.seasons[H.season_id() or ""] == true
            and not H.has_any_effect(actor, { "took_flumed", "took_antihistamine", "hay_fever" })
    end
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        when = can_hay_fever,
        run = function(p)
            if not can_hay_fever(p) then
                return false
            end
            local actor = H.resolve_actor(p)
            H.msg("Your eyes water and your nose itches.", "bad", actor)
            H.add_effect(actor, "hay_fever", H.rand_int(0, 28800) + 600)
            return true
        end,
    })
end

local function can_sneeze(p)
    local actor = H.resolve_actor(p)
    return H.has_effect(actor, "hay_fever")
        and not H.has_effect(actor, "took_antihistamine")
        and not H.has_effect(actor, "narcosis")
end

hooks.define({
    id = "dda:character_needs.sneeze",
    kind = "action",
    params = { actor = "creature?" },
    when = can_sneeze,
    run = function(p)
        if not can_sneeze(p) then
            return false
        end
        local actor = H.resolve_actor(p)
        H.msg("You sneeze!", "bad", actor)
        H.add_effect(actor, "sneezing", 1)
        H.emit_sound(H.creature_pos(actor), 10, "speech", "a sneeze!", false)
        return true
    end,
})

local function can_rashy_skin(p)
    local actor = H.resolve_actor(p)
    return H.has_trait(actor, "SKIN_RASHY") and not H.has_effect(actor, "formication")
end

hooks.define({
    id = "dda:character_needs.rashy_skin",
    kind = "action",
    params = { actor = "creature?" },
    when = can_rashy_skin,
    run = function(p)
        if not can_rashy_skin(p) then
            return false
        end
        H.add_effect(H.resolve_actor(p), "formication", 600, "RANDOM")
        return true
    end,
})

for _, spec in ipairs({
    {
        id = "dda:character_needs.seasonal_affective_fall",
        season = "autumn",
        msg = "It's only fall, but you already miss the summer sun.",
        max_extra = 216000,
    },
    {
        id = "dda:character_needs.seasonal_affective_winter",
        season = "winter",
        msg = "The long, cold nights really get you feeling down.",
        max_extra = 432000,
    },
}) do
    local function can_sad(p)
        local actor = H.resolve_actor(p)
        return H.has_trait(actor, "SEASONAL_AFFECTIVE")
            and H.season_id() == spec.season
            and not H.has_effect(actor, "took_prozac")
    end
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        when = can_sad,
        run = function(p)
            if not can_sad(p) then
                return false
            end
            local actor = H.resolve_actor(p)
            H.msg(spec.msg, "bad", actor)
            H.add_morale(actor, "morale_feeling_bad", -15, -15, H.rand_int(0, spec.max_extra) + 86400, 1800)
            return true
        end,
    })
end

local VITRIFIED_BLEED_SNIPPETS = {
    [0] = "Vitrifaction_Bleed_1",
    [3] = "Vitrifaction_Bleed_2",
    [5] = "Vitrifaction_Bleed_3",
}

local function can_vitrified_bleed_check(p)
    local actor = H.resolve_actor(p)
    return H.has_effect(actor, "VITRIFYING") and H.has_effect(actor, "bleed")
end

hooks.define({
    id = "dda:character_needs.vitrified_bleed_check",
    kind = "action",
    params = { actor = "creature?" },
    when = can_vitrified_bleed_check,
    run = function(p)
        if not can_vitrified_bleed_check(p) then
            return false
        end
        local actor = H.resolve_actor(p)
        local cat = VITRIFIED_BLEED_SNIPPETS[H.var_num(actor, "vitri_vitrified", 0)]
        if cat then
            H.msg_snippet(cat, "good", actor)
        end
        return true
    end,
})

local function rand_range(lo, hi)
    return function(_)
        return H.rand_int(lo, hi)
    end
end

H.register_char_recurring({
    { id = "dda:character_needs.asocial1_bonus", interval = rand_range(600, 1800), legacy_due_key = "__ccb_recurring_5955292826427846810", deact_key = "eoc_deact:EOC_asocial1_bonus" },
    { id = "dda:character_needs.asocial2_bonus", interval = rand_range(600, 1800), legacy_due_key = "__ccb_recurring_12568130935599670820", deact_key = "eoc_deact:EOC_asocial2_bonus" },
    { id = "dda:character_needs.asocial2_penalty", interval = rand_range(1800, 5400), legacy_due_key = "__ccb_recurring_369069920942109396", deact_key = "eoc_deact:EOC_asocial2_penalty" },
    { id = "dda:character_needs.asocial2_penalty_reset", interval = rand_range(600, 1800), legacy_due_key = "__ccb_recurring_2782766831919777820", deact_key = "eoc_deact:EOC_asocial2_penalty_reset" },
    { id = "dda:character_needs.social1_bonus", interval = rand_range(600, 1800), legacy_due_key = "__ccb_recurring_13417985214491984398", deact_key = "eoc_deact:EOC_social1_bonus" },
    { id = "dda:character_needs.social2_bonus", interval = rand_range(600, 1800), legacy_due_key = "__ccb_recurring_7891476707689744266", deact_key = "eoc_deact:EOC_social2_bonus" },
    { id = "dda:character_needs.social2_penalty", interval = rand_range(1800, 5400), legacy_due_key = "__ccb_recurring_18163068190062782414", deact_key = "eoc_deact:EOC_social2_penalty" },
    { id = "dda:character_needs.social_reset_drugs", interval = 1, legacy_due_key = "__ccb_recurring_12694388860064035650", deact_key = "eoc_deact:EOC_social_reset_drugs" },
    { id = "dda:character_needs.social_reset_sleep", interval = rand_range(1800, 2700), legacy_due_key = "__ccb_recurring_9647720023066674082", deact_key = "eoc_deact:EOC_social_reset_sleep" },
    { id = "dda:character_needs.asocial_dissatisfied", interval = rand_range(60, 300), legacy_due_key = "__ccb_recurring_1477222777202951666", deact_key = "eoc_deact:eoc_asocial_dissatisfied" },
    { id = "dda:character_needs.asocial_satisfied", interval = rand_range(60, 300), legacy_due_key = "__ccb_recurring_1894589480087146050", deact_key = "eoc_deact:eoc_asocial_satisfied" },
    { id = "dda:character_needs.social_dissatisfied", interval = rand_range(60, 300), legacy_due_key = "__ccb_recurring_9404780941044515966", deact_key = "eoc_deact:eoc_social_dissatisfied" },
    { id = "dda:character_needs.social_satisfied", interval = rand_range(60, 300), legacy_due_key = "__ccb_recurring_13145532225753098640", deact_key = "eoc_deact:eoc_social_satisfied" },
    { id = "dda:character_needs.conjunctivitis_sting", interval = rand_range(2700, 7200), legacy_due_key = "__ccb_recurring_2517071729314370196", deact_key = "eoc_deact:eoc_conjunctivitis_sting" },
    { id = "dda:character_needs.painrec1_eoc", interval = 60, legacy_due_key = "__ccb_recurring_14832342435374591810", deact_key = "eoc_deact:PAINREC1_EOC" },
    { id = "dda:character_needs.painrec2_eoc", interval = 60, legacy_due_key = "__ccb_recurring_1863168061333070400", deact_key = "eoc_deact:PAINREC2_EOC" },
    { id = "dda:character_needs.painrec3_eoc", interval = 60, legacy_due_key = "__ccb_recurring_5402683396016475594", deact_key = "eoc_deact:PAINREC3_EOC" },
    { id = "dda:character_needs.bad_food_mood_debuff", interval = rand_range(3600, 7200), legacy_due_key = "__ccb_recurring_2049500107700372102", deact_key = "eoc_deact:bad_food_mood_debuff" },
    { id = "dda:character_needs.hay_fever_spring_fall", interval = rand_range(21600, 345600), legacy_due_key = "__ccb_recurring_535579552449428662", deact_key = "eoc_deact:hay_fever_spring_fall" },
    { id = "dda:character_needs.hay_fever_summer", interval = rand_range(28800, 691200), legacy_due_key = "__ccb_recurring_17495165712168376578", deact_key = "eoc_deact:hay_fever_summer" },
    { id = "dda:character_needs.sneeze", interval = rand_range(45, 1800), legacy_due_key = "__ccb_recurring_16536136479283034288", deact_key = "eoc_deact:sneeze" },
    { id = "dda:character_needs.rashy_skin", interval = rand_range(7200, 86400), legacy_due_key = "__ccb_recurring_16434436343424730106", deact_key = "eoc_deact:rashy_skin" },
    { id = "dda:character_needs.seasonal_affective_fall", interval = rand_range(432000, 1728000), legacy_due_key = "__ccb_recurring_11146758185379078382", deact_key = "eoc_deact:seasonal_affective_fall" },
    { id = "dda:character_needs.seasonal_affective_winter", interval = rand_range(259200, 1036800), legacy_due_key = "__ccb_recurring_8482954171574872026", deact_key = "eoc_deact:seasonal_affective_winter" },
    { id = "dda:character_needs.vitrified_bleed_check", interval = 10, legacy_due_key = "__ccb_recurring_8712398287979388886", deact_key = "eoc_deact:vitrified_bleed_check" },
})
