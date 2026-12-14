-- DDA hair, facial hair, hair dye, artificial hair cyberware, and growth tracking hooks.

local hooks = require("ccb_hooks")
local H = require("logic.shared.char_bio_helpers")

local HAIR_STYLES = {
    "hair_buzzcut", "hair_crewcut", "hair_short", "hair_short_no_fringe",
    "hair_short_over_eye", "hair_medium", "hair_mohawk", "hair_long",
    "hair_long_mohawk", "hair_mullet", "hair_long_over_eye", "hair_messy",
    "hair_very_long", "hair_extremely_long", "hair_body_length", "hair_modern",
    "hair_puff", "hair_beaded", "hair_curls", "hair_bun", "hair_punk_long",
    "hair_braid", "hair_detective", "hair_super_princess", "hair_twintails",
    "hair_bald", "hair_fro", "hair_ponytail",
}

local ARTIFICIAL_HAIR_STYLES = {
    "artificial_hair_buzzcut", "artificial_hair_crewcut", "artificial_hair_short",
    "artificial_hair_short_no_fringe", "artificial_hair_short_over_eye",
    "artificial_hair_medium", "artificial_hair_mohawk", "artificial_hair_long",
    "artificial_hair_long_mohawk", "artificial_hair_mullet",
    "artificial_hair_long_over_eye", "artificial_hair_messy",
    "artificial_hair_very_long", "artificial_hair_extremely_long",
    "artificial_hair_body_length", "artificial_hair_modern",
    "artificial_hair_puff", "artificial_hair_beaded", "artificial_hair_curls",
    "artificial_hair_bun", "artificial_hair_punk_long", "artificial_hair_braid",
    "artificial_hair_detective", "artificial_hair_super_princess",
    "artificial_hair_twintails", "artificial_hair_bald", "artificial_hair_fro",
    "artificial_hair_ponytail",
}

local DYEABLE_HAIR_STYLES = {
    "hair_buzzcut", "hair_crewcut", "hair_short", "hair_short_no_fringe",
    "hair_short_over_eye", "hair_medium", "hair_mohawk", "hair_long",
    "hair_long_mohawk", "hair_mullet", "hair_long_over_eye", "hair_messy",
    "hair_very_long", "hair_extremely_long", "hair_body_length",
}

local DYEABLE_ARTIFICIAL_STYLES = {
    "artificial_hair_buzzcut", "artificial_hair_crewcut", "artificial_hair_short",
    "artificial_hair_short_no_fringe", "artificial_hair_short_over_eye",
    "artificial_hair_medium", "artificial_hair_mohawk", "artificial_hair_long",
    "artificial_hair_long_mohawk", "artificial_hair_mullet",
    "artificial_hair_long_over_eye", "artificial_hair_messy",
    "artificial_hair_very_long", "artificial_hair_extremely_long",
    "artificial_hair_body_length",
}

local BEARD_STYLES = {
    "FACIAL_HAIR_NECKBEARD", "FACIAL_HAIR_SIDEBURNS", "FACIAL_HAIR_SOUL_PATCH",
    "FACIAL_HAIR_CHIN_STRIP", "FACIAL_HAIR_3DAYSTUBBLE", "FACIAL_HAIR_TOOTHBRUSH",
    "FACIAL_HAIR_CHIN_STRAP", "FACIAL_HAIR_MUSTACHE", "FACIAL_HAIR_WALRUS",
    "FACIAL_HAIR_ZAPPA", "FACIAL_HAIR_GOATEE", "FACIAL_HAIR_CIRCLE",
    "FACIAL_HAIR_SHORTBOXED", "FACIAL_HAIR_HORSESHOE", "FACIAL_HAIR_MUTTONCHOPS",
    "FACIAL_HAIR_GUNSLINGER", "FACIAL_HAIR_CHIN_CURTAIN", "FACIAL_HAIR_HANDLEBAR",
    "FACIAL_HAIR_VANDYKE", "FACIAL_HAIR_BEARD", "FACIAL_HAIR_ANCHOR",
    "FACIAL_HAIR_ROYALE", "FACIAL_HAIR_SHENANDOAH", "FACIAL_HAIR_BEARD_LONG",
    "FACIAL_HAIR_BEARD_VERY_LONG",
}

local NATURAL_COLOR_SPECS = {
    { id = "dda:bionics_mutations.black_hair", trait = "natural_hair_color_black", variant = "black" },
    { id = "dda:bionics_mutations.blond_hair", trait = "natural_hair_color_blond", variant = "blond" },
    { id = "dda:bionics_mutations.brown_hair", trait = "natural_hair_color_brown", variant = "brown" },
    { id = "dda:bionics_mutations.gray_hair", trait = "natural_hair_color_gray", variant = "gray" },
    { id = "dda:bionics_mutations.red_hair", trait = "natural_hair_color_red", variant = "red" },
    { id = "dda:bionics_mutations.white_hair", trait = "natural_hair_color_white", variant = "white" },
}

local NATURAL_HAIR_COLOR_TRAITS = {
    "natural_hair_color_black", "natural_hair_color_blond", "natural_hair_color_brown",
    "natural_hair_color_gray", "natural_hair_color_red", "natural_hair_color_white",
}

local DYE_COLORS = {
    { color = "black", label = "Black Dye", bio_label = "Black", desc = "Dye your hair black.", bio_desc = "Make your artificial hair black.", hotkey = "1" },
    { color = "blond", label = "Blond Dye", bio_label = "Blond", desc = "Dye your hair blond.", bio_desc = "Make your artificial hair blond.", hotkey = "2" },
    { color = "blue", label = "Blue Dye", bio_label = "Blue", desc = "Dye your hair blue.", bio_desc = "Make your artificial hair blue.", hotkey = "3" },
    { color = "brown", label = "Brown Dye", bio_label = "Brown", desc = "Dye your hair brown.", bio_desc = "Make your artificial hair brown.", hotkey = "4" },
    { color = "gray", label = "Gray Dye", bio_label = "Gray", desc = "Dye your hair gray.", bio_desc = "Make your artificial hair gray.", hotkey = "5" },
    { color = "green", label = "Green Dye", bio_label = "Green", desc = "Dye your hair green.", bio_desc = "Make your artificial hair green.", hotkey = "6" },
    { color = "red", label = "Red Dye", bio_label = "Red", desc = "Dye your hair red.", bio_desc = "Make your artificial hair red.", hotkey = "7" },
    { color = "pink", label = "Pink Dye", bio_label = "Pink", desc = "Dye your hair pink.", bio_desc = "Make your artificial hair pink.", hotkey = "8" },
    { color = "white", label = "White Dye", bio_label = "White", desc = "Dye your hair white.", bio_desc = "Make your artificial hair white.", hotkey = "9" },
}

local function can_style_hair(actor)
    return not H.has_trait(actor, "EXODII_BODY_1")
        and not H.has_trait(actor, "EXODII_BODY_1b")
        and not H.has_bionic(actor, "bio_robofac_xmlens")
end

local function recolor_first_matching(actor, traits, color_id)
    for i = 1, #traits do
        local tr = traits[i]
        if H.has_trait(actor, tr) then
            H.lose_trait(actor, tr)
            H.grant_trait(actor, tr, color_id)
            return
        end
    end
end

local function has_color_id(p)
    return type(p) == "table" and p.color_id ~= nil
end

hooks.define({
    id = "dda:bionics_mutations.apply_hair_dye",
    kind = "action",
    params = { actor = "creature?", color_id = "any?" },
    when = has_color_id,
    run = function(p)
        if not has_color_id(p) then
            return false
        end
        recolor_first_matching(H.resolve_actor(p), DYEABLE_HAIR_STYLES, tostring(p.color_id))
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.bio_change_hair_color",
    kind = "action",
    params = { actor = "creature?", color_id = "any?" },
    when = has_color_id,
    run = function(p)
        if not has_color_id(p) then
            return false
        end
        recolor_first_matching(H.resolve_actor(p), DYEABLE_ARTIFICIAL_STYLES, tostring(p.color_id))
        return true
    end,
})

for _, spec in ipairs({
    { id = "dda:bionics_mutations.reset_all_hair_types", list = HAIR_STYLES },
    { id = "dda:bionics_mutations.reset_all_artificial_hair_types", list = ARTIFICIAL_HAIR_STYLES },
    { id = "dda:bionics_mutations.reset_all_beard_types", list = BEARD_STYLES },
}) do
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?", target = "creature?" },
        run = function(p)
            local actor = H.resolve_actor(p)
            for i = 1, #spec.list do
                H.lose_trait(actor, spec.list[i])
            end
            return true
        end,
    })
end

for i = 1, #NATURAL_COLOR_SPECS do
    local spec = NATURAL_COLOR_SPECS[i]
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            H.grant_trait(H.resolve_actor(p), spec.trait)
            return true
        end,
    })
end

local function can_assign_random_natural_hair_color(p)
    return not H.has_any_trait(H.resolve_actor(p), NATURAL_HAIR_COLOR_TRAITS)
end

hooks.define({
    id = "dda:bionics_mutations.assign_random_natural_hair_color",
    kind = "action",
    params = { actor = "creature?" },
    when = can_assign_random_natural_hair_color,
    run = function(p)
        if not can_assign_random_natural_hair_color(p) then
            return false
        end
        local entries = {}
        for i = 1, #NATURAL_COLOR_SPECS do
            entries[i] = { weight = 1, run = NATURAL_COLOR_SPECS[i].id }
        end
        H.pick_weighted(entries, H.resolve_actor(p), p)
        return true
    end,
})

local function has_trait_id(p)
    return type(p) == "table" and p.trait_id ~= nil
end

hooks.define({
    id = "dda:bionics_mutations.reset_natural_hair_color",
    kind = "action",
    params = { actor = "creature?", target = "creature?", trait_id = "any?" },
    when = has_trait_id,
    run = function(p)
        if not has_trait_id(p) then
            return false
        end
        local actor = H.resolve_actor(p)
        hooks.call("dda:bionics_mutations.assign_random_natural_hair_color", { actor = actor })
        for i = 1, #NATURAL_COLOR_SPECS do
            local spec = NATURAL_COLOR_SPECS[i]
            if H.has_trait(actor, spec.trait) then
                H.grant_trait(actor, tostring(p.trait_id), spec.variant)
                break
            end
        end
        return true
    end,
})

for i = 1, #DYE_COLORS do
    local d = DYE_COLORS[i]
    local item_id = "hair_dye_" .. d.color
    hooks.define({
        id = "dda:bionics_mutations." .. d.color .. "_hair_dye.can",
        kind = "query",
        params = { actor = "creature?" },
        run = function(p)
            return H.has_item(H.resolve_actor(p), item_id)
        end,
    })
    hooks.define({
        id = "dda:bionics_mutations." .. d.color .. "_hair_dye",
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = H.resolve_actor(p)
            if H.has_item(actor, item_id) then
                H.msg("You finish dyeing your hair.", "neutral", actor)
                hooks.call("dda:bionics_mutations.apply_hair_dye", { actor = actor, color_id = d.color })
                return true
            end
            H.msg("You don't have any " .. d.color .. " hair dye!", "neutral", actor)
            return false
        end,
    })
    hooks.define({
        id = "dda:bionics_mutations.bio_" .. d.color .. "_hair_dye",
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = H.resolve_actor(p)
            H.msg("You adjust the color of your artificial hair.", "neutral", actor)
            hooks.call("dda:bionics_mutations.bio_change_hair_color", { actor = actor, color_id = d.color })
            return true
        end,
    })
end

hooks.define({
    id = "dda:bionics_mutations.use_hair_dye_kit",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if not can_style_hair(actor) then
            H.msg("You don't have any hair to dye!", "neutral", actor)
            return false
        end
        local choices = {}
        for i = 1, #DYE_COLORS do
            local d = DYE_COLORS[i]
            choices[#choices + 1] = {
                id = d.color,
                label = d.label,
                description = d.desc,
                show_disabled = true,
                enabled = function(a)
                    return hooks.query("dda:bionics_mutations." .. d.color .. "_hair_dye.can", { actor = a }) == true
                end,
                run = "dda:bionics_mutations." .. d.color .. "_hair_dye",
            }
        end
        choices[#choices + 1] = {
            id = "nevermind",
            label = "Nevermind",
            description = "Don't do anything.",
            run = "dda:bionics_mutations.none",
        }
        H.choose_menu(actor, { title = "Select an option", allow_cancel = false, choices = choices }, p)
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.bio_use_hair_dye_kit",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        local choices = {}
        for i = 1, #DYE_COLORS do
            local d = DYE_COLORS[i]
            choices[#choices + 1] = {
                id = d.color,
                label = d.bio_label,
                description = d.bio_desc,
                run = "dda:bionics_mutations.bio_" .. d.color .. "_hair_dye",
            }
        end
        choices[#choices + 1] = {
            id = "nevermind",
            label = "Nevermind",
            description = "Don't change anything.",
            run = "dda:bionics_mutations.none",
        }
        H.choose_menu(actor, { title = "Select an option", allow_cancel = false, choices = choices }, p)
        return true
    end,
})

for _, spec in ipairs({
    { id = "dda:bionics_mutations.barber_beard", topic = "TALK_CUT_YOUR_BEARD" },
    { id = "dda:bionics_mutations.barber_hair", topic = "TALK_CUT_YOUR_HAIR" },
    { id = "dda:bionics_mutations.barber_hair_and_beard", topic = "TALK_CUT_HAIR_OR_BEARD" },
}) do
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = H.resolve_actor(p)
            if can_style_hair(actor) then
                H.open_topic(actor, spec.topic)
                return true
            end
            H.msg("You don't have any hair to style!", "neutral", actor)
            return false
        end,
    })
end

hooks.define({
    id = "dda:bionics_mutations.bio_barber_beard",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        H.open_topic(H.resolve_actor(p), "TALK_BIO_ADJUST_YOUR_BEARD")
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.bio_barber_hair",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        H.open_topic(H.resolve_actor(p), "TALK_BIO_ADJUST_YOUR_HAIR")
        return true
    end,
})

hooks.define({
    id = "dda:bionics_mutations.bio_nl_hair",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        H.choose_menu(actor, {
            title = "Pick an action",
            allow_cancel = true,
            choices = {
                { id = "hairstyle", label = "Hairstyle", description = "Change the length and style of your hair.", run = "dda:bionics_mutations.bio_barber_hair" },
                { id = "facial_hair", label = "Facial Hair", description = "Change the length and style of your facial hair", run = "dda:bionics_mutations.bio_barber_beard" },
                { id = "hair_color", label = "Hair Color", description = "Change the color of your hair.", run = "dda:bionics_mutations.bio_use_hair_dye_kit" },
            },
        }, p)
        return true
    end,
})

-- Hair & beard growth progression

local HAIR_GROWTH_STAGES = {
    { from = { "hair_buzzcut" }, to = "hair_crewcut" },
    { from = { "hair_crewcut" }, to = "hair_short" },
    { from = { "hair_short", "hair_short_no_fringe", "hair_short_over_eye", "hair_modern", "hair_detective" }, to = "hair_medium" },
    { from = { "hair_medium", "hair_puff", "hair_beaded", "hair_curls" }, to = "hair_long" },
    { from = { "hair_mohawk" }, to = "hair_long_mohawk" },
    { from = { "hair_super_princess", "hair_long_mohawk", "hair_long", "hair_long_over_eye", "hair_mullet", "hair_bun" }, to = "hair_messy" },
    { from = { "hair_messy", "hair_punk_long" }, to = "hair_very_long" },
    { from = { "hair_very_long", "hair_twintails", "hair_braid" }, to = "hair_extremely_long" },
    { from = { "hair_extremely_long" }, to = "hair_body_length" },
}

local BEARD_GROWTH_STAGES = {
    { from = { "FACIAL_HAIR_NONE" }, to = "FACIAL_HAIR_NECKBEARD" },
    { from = { "FACIAL_HAIR_NECKBEARD", "FACIAL_HAIR_SIDEBURNS", "FACIAL_HAIR_SOUL_PATCH", "FACIAL_HAIR_CHIN_STRIP" }, to = "FACIAL_HAIR_3DAYSTUBBLE" },
    { from = { "FACIAL_HAIR_3DAYSTUBBLE", "FACIAL_HAIR_TOOTHBRUSH", "FACIAL_HAIR_CHIN_STRAP", "FACIAL_HAIR_MUSTACHE", "FACIAL_HAIR_NECKBEARD", "FACIAL_HAIR_WALRUS", "FACIAL_HAIR_ZAPPA" }, to = "FACIAL_HAIR_GOATEE" },
    { from = { "FACIAL_HAIR_GOATEE", "FACIAL_HAIR_CIRCLE", "FACIAL_HAIR_SHORTBOXED", "FACIAL_HAIR_HORSESHOE", "FACIAL_HAIR_MUTTONCHOPS", "FACIAL_HAIR_GUNSLINGER", "FACIAL_HAIR_CHIN_CURTAIN", "FACIAL_HAIR_HANDLEBAR", "FACIAL_HAIR_VANDYKE" }, to = "FACIAL_HAIR_BEARD" },
    { from = { "FACIAL_HAIR_BEARD", "FACIAL_HAIR_ANCHOR", "FACIAL_HAIR_ROYALE" }, to = "FACIAL_HAIR_SHENANDOAH" },
    { from = { "FACIAL_HAIR_SHENANDOAH" }, to = "FACIAL_HAIR_BEARD_LONG" },
    { from = { "FACIAL_HAIR_BEARD_LONG" }, to = "FACIAL_HAIR_BEARD_VERY_LONG" },
}

local function can_hair_growth(p)
    return H.has_trait(H.resolve_actor(p), "natural_hair_growth")
end

hooks.define({
    id = "dda:bionics_mutations.hair_growth_tracking",
    kind = "action",
    params = { actor = "creature?" },
    when = can_hair_growth,
    run = function(p)
        if not can_hair_growth(p) then
            return false
        end
        local actor = H.resolve_actor(p)
        for i = 1, #HAIR_GROWTH_STAGES do
            local stage = HAIR_GROWTH_STAGES[i]
            if H.has_any_trait(actor, stage.from) then
                for j = 1, #stage.from do
                    H.lose_trait(actor, stage.from[j])
                end
                hooks.call("dda:bionics_mutations.reset_natural_hair_color", {
                    actor = actor,
                    trait_id = stage.to,
                })
                break
            end
        end
        return true
    end,
})

local function can_beard_growth(p)
    return H.has_trait(H.resolve_actor(p), "natural_beard_growth")
end

hooks.define({
    id = "dda:bionics_mutations.beard_growth_tracking",
    kind = "action",
    params = { actor = "creature?" },
    when = can_beard_growth,
    run = function(p)
        if not can_beard_growth(p) then
            return false
        end
        local actor = H.resolve_actor(p)
        for i = 1, #BEARD_GROWTH_STAGES do
            local stage = BEARD_GROWTH_STAGES[i]
            if H.has_any_trait(actor, stage.from) then
                for j = 1, #stage.from do
                    H.lose_trait(actor, stage.from[j])
                end
                H.grant_trait(actor, stage.to)
                break
            end
        end
        return true
    end,
})

H.register_char_recurring({
    { id = "dda:bionics_mutations.hair_growth_tracking", interval = 1728000, legacy_due_key = "__ccb_recurring_9606757280692257212", deact_key = "eoc_deact:EOC_hair_growth_tracking" },
    { id = "dda:bionics_mutations.beard_growth_tracking", interval = 1209600, legacy_due_key = "__ccb_recurring_16580098964270535854", deact_key = "eoc_deact:EOC_beard_growth_tracking" },
})
