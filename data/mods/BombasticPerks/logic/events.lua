--- Native game event subscriptions and on_avatar_fatal hook for BombasticPerks.
local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.helpers")

local function register_event(event_name, handler_suffix, fn)
    local handler_id = "bombastic_perks:ev:" .. handler_suffix
    ccb.runtime.handler(handler_id, fn)
    ccb.runtime.on("game:" .. event_name, handler_id)
end

local function alpha_actor(payload, allow_avatar_fallback)
    local actors = (payload and payload.actors) or {}
    local actor = actors.speaker or actors.avatar_id or actors.character
        or actors.attacker or actors.killer or actors.npc
    if not actor and allow_avatar_fallback then
        return helpers.resolve_actor(nil)
    end
    return actor
end

local function beta_actor(payload)
    local actors = (payload and payload.actors) or {}
    return actors.interlocutor or actors.item or actors.victim
end

register_event("avatar_moves", "avatar_moves", function(payload)
    local actor = alpha_actor(payload, true)
    local data = (payload and payload.data) or {}
    hooks.call("bombastic_perks:perk_combat.perk_duck_and_weave", {
        actor = actor,
        movement_mode = data.movement_mode,
    })
    hooks.call("bombastic_perks:perk_progression.perk_duck_and_weave_reset", {
        actor = actor,
        movement_mode = data.movement_mode,
    })
    hooks.call("bombastic_perks:perk_combat.perk_percussive_entry_lose_bonus_when_moving", {
        actor = actor,
    })
end)

register_event("character_consumes_item", "character_consumes_item", function(payload)
    local actor = alpha_actor(payload, true)
    local data = (payload and payload.data) or {}
    hooks.call("bombastic_perks:perk_combat.perk_soup_for_soul_effects", {
        actor = actor,
        itype = data.itype,
    })
end)

register_event("character_eats_item", "character_eats_item", function(payload)
    local actor = alpha_actor(payload, true)
    local data = (payload and payload.data) or {}
    hooks.call("bombastic_perks:perk_combat.perk_blood_drinking_heal", {
        actor = actor,
        itype = data.itype,
    })
end)

register_event("character_gains_effect", "character_gains_effect", function(payload)
    local actor = alpha_actor(payload, true)
    local data = (payload and payload.data) or {}
    local args = { actor = actor, effect = data.effect }
    hooks.call("bombastic_perks:perk_combat.absit_invidia_holy_symbol", args)
    hooks.call("bombastic_perks:perk_combat.perk_closetland_fall_asleep_in_closetland", args)
    hooks.call("bombastic_perks:perk_combat.perk_closetland_fall_asleep_in_closetland_but_has_dream_armor", args)
    hooks.call("bombastic_perks:perk_combat.perk_quick_recovery_init", args)
end)

register_event("character_kills_monster", "character_kills_monster", function(payload)
    local actor = alpha_actor(payload, true)
    local data = (payload and payload.data) or {}
    hooks.call("bombastic_perks:perk_progression.on_kill_check_exp", { actor = actor })
    hooks.call("bombastic_perks:perk_combat.empath", {
        actor = actor,
        victim_type = data.victim_type,
    })
    hooks.call("bombastic_perks:perk_combat.praise", { actor = actor })
end)

register_event("character_melee_attacks_character", "character_melee_attacks_character", function(payload)
    local actor = alpha_actor(payload, true)
    local target = beta_actor(payload)
    hooks.call("bombastic_perks:perk_combat.perk_bellringer_application_character", {
        actor = actor,
        target = target,
    })
    hooks.call("bombastic_perks:perk_progression.perk_rage_against_the_unnatural_checker_character", {
        actor = actor,
    })
end)

register_event("character_melee_attacks_monster", "character_melee_attacks_monster", function(payload)
    local actor = alpha_actor(payload, true)
    local target = beta_actor(payload)
    hooks.call("bombastic_perks:perk_combat.perk_bellringer_application_monster", {
        actor = actor,
        target = target,
    })
    hooks.call("bombastic_perks:perk_progression.perk_rage_against_the_unnatural_checker_monster", {
        actor = actor,
        target = target,
    })
end)

register_event("character_ranged_attacks_character", "character_ranged_attacks_character", function(payload)
    local actor = alpha_actor(payload, true)
    local target = beta_actor(payload)
    local data = (payload and payload.data) or {}
    hooks.call("bombastic_perks:perk_combat.event_perk_dice_addition_damage_ranged_attacks_character", {
        actor = actor,
        target = target,
        ammo = data.ammo,
    })
    hooks.call("bombastic_perks:perk_progression.perk_rage_against_the_unnatural_checker_character_ranged", {
        actor = actor,
    })
end)

register_event("character_ranged_attacks_monster", "character_ranged_attacks_monster", function(payload)
    local actor = alpha_actor(payload, true)
    local target = beta_actor(payload)
    local data = (payload and payload.data) or {}
    hooks.call("bombastic_perks:perk_combat.event_perk_dice_addition_damage_ranged_attacks_monster", {
        actor = actor,
        target = target,
        ammo = data.ammo,
    })
    hooks.call("bombastic_perks:perk_progression.perk_rage_against_the_unnatural_checker_monster_ranged", {
        actor = actor,
        target = target,
    })
end)

register_event("character_smashes_tile", "character_smashes_tile", function(payload)
    hooks.call("bombastic_perks:perk_combat.perk_percussive_entry_smashing", {
        actor = alpha_actor(payload, true),
    })
end)

register_event("character_takes_damage", "character_takes_damage", function(payload)
    local actor = alpha_actor(payload, true)
    local target = beta_actor(payload)
    local data = (payload and payload.data) or {}
    hooks.call("bombastic_perks:perk_combat.perk_boomstick_blast_character", {
        actor = actor,
        target = target,
        damage = data.damage,
    })
    hooks.call("bombastic_perks:perk_combat.perk_situational_uncanny_dodge_take_damage", { actor = actor })
    hooks.call("bombastic_perks:perk_combat.perk_firstest_aid", { actor = actor })
    hooks.call("bombastic_perks:perk_combat.perk_twice_shy_take_damage", { actor = actor })
    hooks.call("bombastic_perks:perk_combat.perk_undying_loyalty", { actor = actor })
    hooks.call("bombastic_perks:perk_combat.perk_vengeful_take_damage", { actor = actor })
end)

register_event("character_wakes_up", "character_wakes_up", function(payload)
    hooks.call("bombastic_perks:perk_combat.early_to_rise", {
        actor = alpha_actor(payload, true),
    })
end)

register_event("gains_mutation", "gains_mutation", function(payload)
    local data = (payload and payload.data) or {}
    hooks.call("bombastic_perks:perk_progression.perk_learn_ewwww_de_zombie_gain_recipe", {
        actor = alpha_actor(payload, true),
        trait = data.trait,
    })
end)

register_event("game_avatar_new", "game_avatar_new", function(payload)
    local data = (payload and payload.data) or {}
    hooks.call("bombastic_perks:perk_combat.avatar_new", {
        actor = alpha_actor(payload, true),
        is_new_game = data.is_new_game,
        is_debug = data.is_debug,
    })
end)

register_event("game_begin", "game_begin", function(payload)
    hooks.call("bombastic_perks:perk_combat.initialize", {
        actor = alpha_actor(payload, true),
    })
end)

register_event("game_load", "game_load", function(payload)
    hooks.call("bombastic_perks:perk_combat.existing_character_update_bombastic_perks", {
        actor = alpha_actor(payload, true),
    })
end)

register_event("monster_takes_damage", "monster_takes_damage", function(payload)
    local actor = alpha_actor(payload, false)
    local target = beta_actor(payload)
    local data = (payload and payload.data) or {}
    hooks.call("bombastic_perks:perk_combat.perk_boomstick_blast_monster", {
        actor = actor,
        target = target,
        damage = data.damage,
    })
    hooks.call("bombastic_perks:perk_combat.ewwww_de_zombie_attack_zombie_suppressor", {
        actor = actor,
        target = target,
    })
    hooks.call("bombastic_perks:perk_combat.hive_queen_attack_insect_suppressor", {
        actor = actor,
        target = target,
    })
end)

ccb.runtime.handler("bombastic_perks:on_avatar_fatal", function(payload)
    local actor = helpers.resolve_actor(payload and payload.character or nil)
    local res = hooks.call("bombastic_perks:perk_combat.perk_second_chance_prevention", {
        actor = actor,
    })
    if type(res) == "table" and res.prevent_death == true then
        return false
    end
    return true
end)
ccb.runtime.hook("on_avatar_fatal", "bombastic_perks:on_avatar_fatal")
