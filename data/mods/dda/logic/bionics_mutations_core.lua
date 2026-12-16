-- DDA bionics activation/deactivation/malfunction hooks, WearMan, and no-op hooks.

local hooks = require("ccb_hooks")
local H = require("logic.shared.char_bio_helpers")

-- Shared no-op hook (dual query/action for callers)

hooks.define({
    id = "dda:bionics_mutations.none.can",
    kind = "query",
    params = { actor = "creature?" },
    run = function(_)
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.none",
    kind = "action",
    params = { actor = "creature?" },
    run = function(_)
        return true
    end,
})

-- WearMan MP3 / Radio CBM

hooks.define({
    id = "dda:bionics_mutations.bionic_wearman_activate_music",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        H.spawn_item(H.resolve_actor(p), "internal_mp3_music_group", 1, true, true)
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.bionic_wearman_activate_radio",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        H.spawn_item(H.resolve_actor(p), "internal_mp3_radio_group", 1, true, true)
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.bionic_wearman_removal",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        H.remove_item_type(actor, "internal_mp3_music")
        H.remove_item_type(actor, "internal_mp3_radio")
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.bionic_wearman_selector",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        H.choose_menu(actor, {
            title = "Pick the action",
            allow_cancel = true,
            choices = {
                {
                    id = "music",
                    label = "Music",
                    description = "Activate the WearMan in music mode.",
                    run = "dda:bionics_mutations.bionic_wearman_activate_music",
                },
                {
                    id = "radio",
                    label = "Radio",
                    description = "Activate the WearMan in radio mode.",
                    run = "dda:bionics_mutations.bionic_wearman_activate_radio",
                },
            },
        }, p)
        return true
    end,
})

-- Active / passive bionics

hooks.define({
    id = "dda:bionics_mutations.refund_power",
    kind = "action",
    params = { act_cost = "any?", actor = "creature?" },
    run = function(p)
        H.adjust_bionic_power(H.resolve_actor(p), tonumber(p and p.act_cost) or 0)
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.bio_adrenaline",
    kind = "action",
    params = { actor = "creature?", act_cost = "number?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if H.has_effect(actor, "adrenaline") then
            H.msg("Safeguards kicks in, and the bionic refuses to activate!", "bad", actor)
            hooks.call("dda:bionics_mutations.refund_power", {
                actor = actor,
                act_cost = (p and p.act_cost) or 0,
            })
            return true
        end
        H.add_effect(actor, "adrenaline", 1200)
        return false
    end,
})

local BLOOD_FILTER_PURGE_EFFECTS = {
    "fungus", "dermatik", "bloodworms", "tetanus", "poison", "badpoison",
    "pkill1_generic", "pkill1_acetaminophen", "pkill1_nsaid", "pkill2", "pkill3",
    "pkill_l", "drunk", "cig", "high", "hallu", "visuals", "pblue", "iodine",
    "datura", "took_xanax", "took_prozac", "took_prozac_bad", "took_flumed",
    "antifungal", "venom_weaken", "venom_dmg", "paralyzepoison",
}

hooks.define({
    id = "dda:bionics_mutations.bio_blood_filter",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if H.has_effect(actor, "adrenaline") then
            H.remove_effect(actor, "adrenaline")
            H.add_effect(actor, "adrenaline", 150)
        end
        if H.has_effect(actor, "meth") then
            H.remove_effect(actor, "meth")
            H.add_effect(actor, "meth", 200)
        end
        for i = 1, #BLOOD_FILTER_PURGE_EFFECTS do
            H.remove_effect(actor, BLOOD_FILTER_PURGE_EFFECTS[i])
        end
        if actor then
            local services = require("ccb").services
            services.needs.set(actor, { painkiller = 0, stimulant = 0 })
        end
        H.adjust_char(actor, { moves = -100 })
        return true
    end,
})

local function can_bio_hydraulics_act(p)
    return H.has_effect(H.resolve_actor(p), "bio_hydraulics_eff")
end

hooks.define({
    id = "dda:bionics_mutations.bio_hydraulics_act",
    kind = "action",
    params = { actor = "creature?" },
    when = can_bio_hydraulics_act,
    run = function(p)
        if not can_bio_hydraulics_act(p) then
            return false
        end
        local actor = H.resolve_actor(p)
        H.emit_sound(H.creature_pos(actor), 19, "activity", "HISISSS!", false)
        hooks.schedule(1, "dda:bionics_mutations.bio_hydraulics_act", { actor = actor }, actor and { scope = "character", actor = actor } or nil)
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.bio_hydraulics",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        H.msg("Your muscles hiss as hydraulic strength fills them!", "good", actor)
        H.emit_sound(H.creature_pos(actor), 19, "activity", "HISISSS!", false)
        hooks.schedule(1, "dda:bionics_mutations.bio_hydraulics_act", { actor = actor }, actor and { scope = "character", actor = actor } or nil)
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.bio_hydraulics_activated",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        H.set_var(actor, "bio_hydraulics_strength_adjustment", H.char_stat(actor, "strength"))
        H.add_effect(actor, "effect_bio_hydraulics_active", -1)
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.bio_hydraulics_deactivated",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        H.remove_effect(H.resolve_actor(p), "effect_bio_hydraulics_active")
        return true
    end,
})

local function can_bio_sonar_activated(p)
    local actor = H.resolve_actor(p)
    return not H.has_effect(actor, "subaquatic_sonar") and H.has_bionic(actor, "bio_sonar")
end

hooks.define({
    id = "dda:bionics_mutations.bio_sonar_activated",
    kind = "action",
    params = { actor = "creature?" },
    when = can_bio_sonar_activated,
    run = function(p)
        if not can_bio_sonar_activated(p) then
            return false
        end
        H.add_effect(H.resolve_actor(p), "subaquatic_sonar", -1)
        return true
    end,
})

local function can_bio_sonar_deactivated(p)
    return H.has_effect(H.resolve_actor(p), "subaquatic_sonar")
end

hooks.define({
    id = "dda:bionics_mutations.bio_sonar_deactivated",
    kind = "action",
    params = { actor = "creature?" },
    when = can_bio_sonar_deactivated,
    run = function(p)
        if not can_bio_sonar_deactivated(p) then
            return false
        end
        H.remove_effect(H.resolve_actor(p), "subaquatic_sonar")
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.bio_nl_blood_factory",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        for _, vit in ipairs({ "redcells", "blood" }) do
            if H.vitamin(actor, vit) < -1 then
                H.adjust_vitamin(actor, vit, 2)
                H.adjust_calories(actor, -2, false)
            end
        end
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.bio_nl_dimensional_anchor",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        H.spawn_item(H.resolve_actor(p), "integrated_nl_dimensional_anchor", 1, false, true)
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.bio_nl_dimensional_anchor_removal",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        H.remove_item_type(H.resolve_actor(p), "integrated_nl_dimensional_anchor")
        return true
    end,
})

-- Malfunctioning bionics and bionic noises (no `when` on deact-guarded recurring hooks)

hooks.define({
    id = "dda:bionics_mutations.bio_drain",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if not H.has_bionic(actor, "bio_drain") then
            return H.deact_char(actor, "eoc_deact:bio_drain")
        end
        if H.bionic_power(actor, "power") < 25000000 then
            return false
        end
        H.msg("Your batteries discharge slightly.", "bad", actor)
        H.play_sound_if_audible("elec_crackle_low", "bionics", 100)
        H.adjust_bionic_power(actor, -25000000)
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.bio_glowy",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if not H.has_bionic(actor, "bio_glowy") then
            return H.deact_char(actor, "eoc_deact:bio_glowy")
        end
        if H.has_effect(actor, "glowy_led") or H.bionic_power(actor, "power") < 1000000 then
            return false
        end
        H.msg("Your malfunctioning bionic starts to glow!", "bad", actor)
        H.add_effect(actor, "glowy_led", 300)
        H.adjust_bionic_power(actor, -1000000)
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.bio_itchy",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if not H.has_bionic(actor, "bio_itchy") then
            return H.deact_char(actor, "eoc_deact:bio_itchy")
        end
        if H.has_effect(actor, "formication")
            or H.has_effect(actor, "narcosis")
            or (H.has_effect(actor, "sleep") and H.has_bionic(actor, "bio_sleep_shutdown")) then
            return false
        end
        H.msg("Your malfunctioning bionic itches!", "bad", actor)
        H.add_effect(actor, "formication", 600, "RANDOM")
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.bio_leaky",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if not H.has_bionic(actor, "bio_leaky") then
            return H.deact_char(actor, "eoc_deact:bio_leaky")
        end
        H.adjust_health(actor, -1)
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.bio_shakes",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if not H.has_bionic(actor, "bio_shakes") then
            return H.deact_char(actor, "eoc_deact:bio_shakes")
        end
        if H.bionic_power(actor, "power") < 25000000 then
            return false
        end
        H.msg("Your bionics short-circuit, causing you to tremble and shiver.", "bad", actor)
        H.play_sound_if_audible("elec_crackle_med", "bionics", 100)
        H.add_effect(actor, "shakes", 300)
        H.adjust_bionic_power(actor, -25000000)
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.bio_sleepy",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if not H.has_bionic(actor, "bio_sleepy") then
            return H.deact_char(actor, "eoc_deact:bio_sleepy")
        end
        if H.has_effect(actor, "sleep") then
            return false
        end
        H.adjust_needs(actor, "sleepiness", 1)
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.bio_spasm",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if not H.has_bionic(actor, "bio_spasm") then
            return H.deact_char(actor, "eoc_deact:bio_spasm")
        end
        if H.has_effect(actor, "downed") or H.has_effect(actor, "narcosis") then
            return false
        end
        H.msg("Your malfunctioning bionic causes you to spasm and fall to the floor!", "bad", actor)
        H.play_sound_if_audible("elec_crackle_high", "bionics", 100)
        H.adjust_char(actor, { pain = 1 })
        H.add_effect(actor, "stunned", 1)
        H.add_effect(actor, "downed", 1, nil, nil, true)
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.bio_trip",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if not H.has_bionic(actor, "bio_trip") then
            return H.deact_char(actor, "eoc_deact:bio_trip")
        end
        if H.has_effect(actor, "visuals") or H.has_effect(actor, "narcosis") then
            return false
        end
        H.msg("Your vision pixelates!", "bad", actor)
        H.play_sound_if_audible("pixelated", "bionics", 100)
        H.add_effect(actor, "visuals", 600)
        return true
    end,
})

local NOISE_REACTIONS = {
    { id = "dda:bionics_mutations.bio_noise_deaf", deaf = true, msg = "You feel your faulty bionic shuddering.", s_id = "elec_blast_muffled", s_var = "bionics", s_vol = 100 },
    { id = "dda:bionics_mutations.bio_noise_hearing", deaf = false, msg = "Your faulty bionic emits a crackle of noise!", s_id = "elec_blast", s_var = "bionics", s_vol = 100 },
    { id = "dda:bionics_mutations.bio_noise_quiet_burn_deaf", deaf = true, msg = "You feel a bubbling inside your body." },
    { id = "dda:bionics_mutations.bio_noise_quiet_burn_hearing", deaf = false, msg = "You hear and feel a bubbling inside your body." },
    { id = "dda:bionics_mutations.bio_noise_quiet_digestive_deaf", deaf = true, msg = "Your stomach gurgles and churns." },
    { id = "dda:bionics_mutations.bio_noise_quiet_digestive_hearing", deaf = false, msg = "Your stomach gurgles and churns loudly." },
}

for i = 1, #NOISE_REACTIONS do
    local spec = NOISE_REACTIONS[i]
    local function matches_hearing(p)
        return H.is_deaf(H.resolve_actor(p)) == spec.deaf
    end
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        when = matches_hearing,
        run = function(p)
            if not matches_hearing(p) then
                return false
            end
            local actor = H.resolve_actor(p)
            H.msg(spec.msg, "bad", actor)
            if spec.s_id then
                H.play_sound_if_audible(spec.s_id, spec.s_var, spec.s_vol)
            end
            return true
        end,
    })
end

hooks.define({
    id = "dda:bionics_mutations.bio_noise",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if not H.has_bionic(actor, "bio_noise") then
            return H.deact_char(actor, "eoc_deact:bio_noise")
        end
        if H.has_effect(actor, "narcosis") then
            return false
        end
        H.emit_sound(H.creature_pos(actor), 60, "movement", "Crackle!", false)
        hooks.call("dda:bionics_mutations.bio_noise_hearing", { actor = actor })
        hooks.call("dda:bionics_mutations.bio_noise_deaf", { actor = actor })
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.bio_noise_gasoline",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if not H.has_bionic(actor, "bio_fuel_cell_gasoline")
            or H.has_effect(actor, "effect_bio_noise_gasoline_cooldown")
            or not H.prob(1, 900) then
            return false
        end
        H.add_effect(actor, "effect_bio_noise_gasoline_cooldown", 600)
        H.emit_sound(H.creature_pos(actor), 15, "movement", "*ENGINE IDLES*", false)
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.bio_noise_quiet_burn",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if not (H.has_bionic(actor, "bio_ethanol") or H.has_bionic(actor, "bio_lampoil"))
            or H.has_effect(actor, "effect_bio_noise_quiet_burn_cooldown")
            or not H.prob(1, 480) then
            return false
        end
        H.emit_sound(H.creature_pos(actor), 6, "movement", "Hiss!!!", false)
        H.add_effect(actor, "effect_bio_noise_quiet_burn_cooldown", 600)
        hooks.call("dda:bionics_mutations.bio_noise_quiet_burn_hearing", { actor = actor })
        hooks.call("dda:bionics_mutations.bio_noise_quiet_burn_deaf", { actor = actor })
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.bio_noise_digestive",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if not H.has_bionic(actor, "bio_metabolics")
            or H.has_effect(actor, "effect_bio_noise_digestive_cooldown")
            or not H.prob(1, 1800) then
            return false
        end
        H.emit_sound(H.creature_pos(actor), 14, "movement", "*STOMACH GURGLING NOISES*", false)
        H.add_effect(actor, "effect_bio_noise_digestive_cooldown", 600)
        hooks.call("dda:bionics_mutations.bio_noise_quiet_digestive_hearing", { actor = actor })
        hooks.call("dda:bionics_mutations.bio_noise_quiet_digestive_deaf", { actor = actor })
        return true
    end,
})

local function rand_range(lo, hi)
    return function(_)
        return H.rand_int(lo, hi)
    end
end

H.register_char_recurring({
    { id = "dda:bionics_mutations.bio_drain", interval = rand_range(1800, 5400), legacy_due_key = "__ccb_recurring_13527200995058700806", deact_key = "eoc_deact:bio_drain" },
    { id = "dda:bionics_mutations.bio_trip", interval = rand_range(1500, 4500), legacy_due_key = "__ccb_recurring_17815690206074756188", deact_key = "eoc_deact:bio_trip" },
    { id = "dda:bionics_mutations.bio_spasm", interval = rand_range(9000, 27000), legacy_due_key = "__ccb_recurring_4407512356542417102", deact_key = "eoc_deact:bio_spasm" },
    { id = "dda:bionics_mutations.bio_shakes", interval = rand_range(3600, 10800), legacy_due_key = "__ccb_recurring_6648117581063575992", deact_key = "eoc_deact:bio_shakes" },
    { id = "dda:bionics_mutations.bio_glowy", interval = rand_range(1500, 4500), legacy_due_key = "__ccb_recurring_808283647551245010", deact_key = "eoc_deact:bio_glowy" },
    { id = "dda:bionics_mutations.bio_sleepy", interval = rand_range(1500, 4500), legacy_due_key = "__ccb_recurring_12480420064191980526", deact_key = "eoc_deact:bio_sleepy" },
    { id = "dda:bionics_mutations.bio_itchy", interval = rand_range(1500, 4500), legacy_due_key = "__ccb_recurring_16642664966581594774", deact_key = "eoc_deact:bio_itchy" },
    { id = "dda:bionics_mutations.bio_noise", interval = rand_range(1800, 5400), legacy_due_key = "__ccb_recurring_8414962613682920298", deact_key = "eoc_deact:bio_noise" },
    { id = "dda:bionics_mutations.bio_leaky", interval = rand_range(180, 540), legacy_due_key = "__ccb_recurring_7206368559072308322", deact_key = "eoc_deact:bio_leaky" },
})
