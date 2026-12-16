local ccb = require("ccb")
local hooks = require("ccb_hooks")
local core = require("logic.shared.core")
local formulas = require("logic.shared.formulas")
local services = ccb.services

local function can_ruach_drain_follower(u, npc)
    return core.has_trait_bool(u, "LILIN_TRAITS")
        and not core.has_trait_bool(npc, "LILIN_TRAITS")
        and not core.has_trait_bool(npc, "BLOOD_OF_SAINTS")
        and not core.has_trait_bool(u, "TURN_INTO_OWL_TRAITS")
        and not core.has_trait_bool(u, "LILIN_WAR_OWL_FORM_TRAITS")
end

local function cast_follower_produce_dreamdross(u, npc)
    local is_wearing_necklace = core.is_wearing(npc, "dream_attuning_necklace")
    local base_amt = is_wearing_necklace and 3.5 or 1
    local lvl = core.spell_level(npc, "create_dream_dross")
    core.receive_item(u, "scrap_dreamdross", base_amt + (0.5 * lvl))
    if npc then
        services.spells.set_mana_raw(npc, math.floor(core.mana(npc, "current") - 1000))
        local sg = core.safe_id("skill", "deduction")
        if sg then
            local speed = services.gameplay.options.get_number("SKILL_TRAINING_SPEED")
            services.skills.set(npc, sg, {
                exercise_raw = math.floor(core.skill_exp(npc, "deduction", true) + (250 * speed)),
            })
        end
        local spg = core.safe_id("spell", "create_dream_dross")
        if spg then
            local next_exp = core.spell_exp_for_level("create_dream_dross", math.floor(lvl + 1))
            local cur_exp = core.spell_exp_for_level("create_dream_dross", math.floor(lvl))
            local factor = formulas.spell_train_factor(u, 200)
            services.spells.set_experience(npc, spg, math.floor(core.spell_exp(npc, "create_dream_dross") + ((next_exp - cur_exp) / factor)), true)
        end
    end
end

ccb.runtime.handler("dlg_cond_friend_follower_cast_spell_produce_dreamdross", function(dctx)
    local npc = dctx:interlocutor()
    return core.has_trait_bool(npc, "DREAMER") and core.mana(npc, "current") >= 1000
end)

ccb.runtime.handler("dlg_cond_friend_follower_cast_spell_cannot_produce_dreamdross_mana", function(dctx)
    local npc = dctx:interlocutor()
    return core.has_trait_bool(npc, "DREAMER") and core.mana(npc, "current") < 1000
end)

ccb.runtime.handler("dlg_cond_produce_dreamdross_cannot_produce_dreamdross_mana", function(dctx)
    local npc = dctx:interlocutor()
    return core.has_trait_bool(npc, "DREAMER") and core.mana(npc, "current") < 1000
end)

ccb.runtime.handler("dlg_cond_friend_friend_follower_ruach_drain_nope", function(dctx)
    local u = dctx:speaker()
    local npc = dctx:interlocutor()
    return (core.npc_opinion(npc, "trust") <= 0 or core.npc_opinion(npc, "value") <= 0)
        and can_ruach_drain_follower(u, npc)
end)

ccb.runtime.handler("dlg_cond_friend_ttalk_friend_follower_ruach_drain_yes", function(dctx)
    local u = dctx:speaker()
    local npc = dctx:interlocutor()
    return can_ruach_drain_follower(u, npc)
        and core.npc_opinion(npc, "trust") >= 10
        and core.npc_opinion(npc, "value") >= 10
end)

ccb.runtime.handler("dlg_cond_friend_friend_follower_ruach_drain_kinda", function(dctx)
    local u = dctx:speaker()
    local npc = dctx:interlocutor()
    local trust = core.npc_opinion(npc, "trust")
    local value = core.npc_opinion(npc, "value")
    return can_ruach_drain_follower(u, npc)
        and not (trust >= 10 and value >= 10)
        and trust > 0
        and value > 0
end)

ccb.runtime.handler("dlg_act_friend_follower_cast_spell_skill_deduction", function(dctx)
    cast_follower_produce_dreamdross(dctx:speaker(), dctx:interlocutor())
end)

ccb.runtime.handler("dlg_act_friend_follower_cast_spell_effect_follower_summoned_dross", function(dctx)
    local u = dctx:speaker()
    local npc = dctx:interlocutor()
    core.receive_item(u, "scrap_dreamdross", services.random.native_float(1, 4))
    local dur = (core.has_trait_bool(npc, "THRESH_HOMULLUS") or core.has_trait_bool(npc, "THRESH_FAIR_FOLK_NOBLE"))
        and 432000 or 864000
    core.add_effect(npc, "effect_follower_summoned_dross", dur)
end)

ccb.runtime.handler("dlg_act_produce_dreamdross_skill_deduction_spell", function(dctx)
    cast_follower_produce_dreamdross(dctx:speaker(), dctx:interlocutor())
end)

ccb.runtime.handler("dlg_act_ttalk_friend_follower_ruach_drain_yes_lilin_ruach_drain", function(dctx)
    hooks.call("xedra:lilin_werewolf.lilin_ruach_drain_dialogue", {
        actor = dctx:interlocutor(),
        target = services.characters.avatar(),
    })
end)
