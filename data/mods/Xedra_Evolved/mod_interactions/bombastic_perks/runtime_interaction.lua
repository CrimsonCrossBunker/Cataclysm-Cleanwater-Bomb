local ccb = require("ccb")
local hooks = require("ccb_hooks")
local core = require("logic.shared.core")
local content = ccb.content

local random = ccb.services.random

local function clamp(value, minimum, maximum)
    return math.min(math.max(value, minimum), maximum)
end

local function native_random(maximum)
    local rounded = maximum < 0 and math.ceil(maximum - 0.5) or math.floor(maximum + 0.5)
    return random.native_int(math.min(0, rounded), math.max(0, rounded))
end

-- mod_interactions/bombastic_perks/perks/perks.json
ccb.runtime.handler("interaction_enchantment_inline_ench_perk_low_int_mana_0_value_0_add", function(ctx)
    return ((16 - clamp(ctx.character_inputs.stats.intelligence, 8, 16)) * 62.5)
end)

content.upsert_enchantment(content.Enchantment {
    id = "INLINE_ENCH_perk_LOW_INT_MANA_0", condition = "ALWAYS",
    load_character_inputs = { stats = true },
    native_modifier_order = true,
}
    :value("MAX_MANA", {
        add_handler = "interaction_enchantment_inline_ench_perk_low_int_mana_0_value_0_add",
        load_skills = {}
    }))

ccb.runtime.handler("interaction_enchantment_inline_ench_perk_xe_vampire_killer_0_melee_damage_0_add", function(ctx)
    return random.native_float(2, 10)
end)

ccb.runtime.handler("interaction_enchantment_inline_ench_perk_xe_vampire_killer_0_melee_damage_1_add", function(ctx)
    return random.native_float(25, 35)
end)

ccb.runtime.handler("interaction_enchantment_inline_ench_perk_xe_vampire_killer_0_melee_damage_2_add", function(ctx)
    return native_random(1)
end)

ccb.runtime.handler("interaction_enchantment_active_inline_ench_perk_xe_vampire_killer_0", function(ctx)
    return (ctx.character_inputs.wielded_flags["WHIP"] and
        ((ctx.character_inputs.nearby_monsters["monsters_1"] >= 1) or
        (ctx.character_inputs.nearby_monsters["monsters_2"] >= 1)))
end)

content.upsert_enchantment(content.Enchantment {
    id = "INLINE_ENCH_perk_xe_vampire_killer_0",
    condition_handler = "interaction_enchantment_active_inline_ench_perk_xe_vampire_killer_0",
    load_character_inputs = {
        nearby_monsters = {
            monsters_1 = {
                attitude = "both",
                radius = 3,
                species = { "RENFIELD" }
            },
            monsters_2 = {
                attitude = "both",
                radius = 3,
                species = { "VAMPIRE" }
            }
        },
        wielded_flags = { "WHIP" }
    },
    native_modifier_order = true,
}
    :value("WEAKPOINT_ACCURACY", { multiply = 2.5 })
    :melee_damage("bash", {
        add_handler = "interaction_enchantment_inline_ench_perk_xe_vampire_killer_0_melee_damage_0_add",
        load_skills = {}
    })
    :melee_damage("cut", {
        add_handler = "interaction_enchantment_inline_ench_perk_xe_vampire_killer_0_melee_damage_1_add",
        load_skills = {}
    })
    :melee_damage("heat", {
        add_handler = "interaction_enchantment_inline_ench_perk_xe_vampire_killer_0_melee_damage_2_add",
        load_skills = {}
    }))

ccb.runtime.handler("perk_grack_pack", function(context)
    local services = ccb.services
    local id = services.types.id
    local character = context.character
    local activity = services.activities.assign_timed(
        character, id("activity", "ACT_GENERIC_EOC"), services.time.duration_from_turns(1))
    if not activity.ok then error(activity.error.message) end
    local adjusted = services.characters.adjust(character, { moves = -50 })
    if not adjusted.ok then error(adjusted.error.message) end
    local cast = services.characters.cast_spell(
        character, id("spell", "perk_GRACKEN_FRIENDSHIP_spell"), { targeted = true })
    if not cast.ok then error(cast.error.message) end
end)

-- Extend BombasticPerks Absit Invidia hooks with Xedra's effect_evil_eye handling.
hooks.wrap("bombastic_perks:perk_combat.absit_invidia_holy_symbol", function(next_fn, p)
    local res = next_fn(p)
    local actor = core.resolve_actor(p)
    if core.has_trait_bool(actor, "perk_absit_invidia")
        and type(p) == "table" and p.effect == "effect_evil_eye"
        and core.worn_has_flag(actor, "ANTI_EVIL_EYE_GEAR")
    then
        core.remove_effect(actor, "effect_evil_eye")
        return true
    end
    return res
end)

hooks.wrap("bombastic_perks:perk_combat.absit_invidia_salt", function(next_fn, p)
    local actor = core.resolve_actor(p)
    if core.has_trait_bool(actor, "perk_absit_invidia") then
        core.remove_effect(actor, "effect_evil_eye")
    end
    return next_fn(p)
end)
