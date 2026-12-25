--- Active combat, attack/suppressor, empath, resonance, dice, movement, and rage hooks.
local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.helpers")
local services = ccb.services

local EMPATH_SPECS = {
    { hook_id = "bombastic_perks:perk_combat.empath_animal", faction = "animal", effect = "effect_animal" },
    { hook_id = "bombastic_perks:perk_combat.empath_fungus", faction = "fungus", effect = "effect_fungus" },
    { hook_id = "bombastic_perks:perk_combat.empath_insect", faction = "insect", effect = "effect_insect" },
    { hook_id = "bombastic_perks:perk_combat.empath_nether", faction = "nether", effect = "effect_nether" },
    { hook_id = "bombastic_perks:perk_combat.empath_zombie", faction = "zombie", effect = "effect_zombie" },
}

local RESONANCE_MESSAGES = {
    [0] = { msg = "The artifact barely hums at all (resonance 0-250)." },
    [251] = { msg = "The artifact hums gently (resonance 251-750)." },
    [751] = { msg = "The artifact hums with a steady pulsing (resonance 751-1500)." },
    [1501] = { msg = "The artifact hums strongly and your skin tingles (resonance 1501-2500)." },
    [2501] = { msg = "The artifact hums loudly enough that it's almost vibrating (resonance 2501-5000)" },
    [5001] = { msg = "The artifact's hum drowns out all other sounds for a moment (resonance 5001+)" },
}

local DUCK_RESET_MODES = {
    walk = true,
    crouch = true,
    prone = true,
}

local function apply_bellringer(attacker, target)
    if target == nil then
        return false
    end
    if not helpers.has_trait(attacker, "perk_bellringer") then
        return false
    end
    if not (helpers.has_effect(target, "dazed") or helpers.has_effect(target, "stunned")) then
        return false
    end
    helpers.add_effect(target, "effect_perk_bellringer", 1)
    return true
end

local function apply_boomstick_blast(victim, attacker, damage)
    if victim == nil or attacker == nil then
        return false
    end
    if helpers.has_trait(attacker, "perk_boomstick_blast") and helpers.wielded_has_skill(attacker, "shotgun") then
        local victim_snap = helpers.creature_snap(victim)
        local attacker_snap = helpers.creature_snap(attacker)
        local victim_pos = victim_snap and victim_snap.position
        local attacker_pos = attacker_snap and attacker_snap.position
        if victim_pos and attacker_pos and helpers.rl_dist(victim_pos, attacker_pos) <= 2 then
            local char_handle = (victim.subtype ~= "monster" and victim)
                or (attacker.subtype ~= "monster" and attacker)
                or nil
            if char_handle then
                services.characters.knockback(char_handle, {
                    force = math.floor(math.max((damage or 0) / 25, 5)),
                    stun = 0,
                    dam_mult = math.floor(0.5),
                    target = victim_pos,
                    direction = attacker_pos,
                })
            end
            helpers.add_effect(victim, "downed", 1)
        end
    end
    return true
end

local function run_rage_against_unnatural(actor, target, require_non_nether_target)
    if not helpers.has_trait(actor, "perk_rage_against_unnatural") then
        return false
    end
    if not hooks.query("bombastic_perks:perk_progression.perk_rage_against_the_unnatural_nether_list", { actor = actor }) then
        return false
    end
    if require_non_nether_target and helpers.has_species(target, "NETHER") then
        return false
    end
    helpers.add_effect(actor, "effect_perk_rage_against_the_unnatural_penalty", 3 + services.random.native_int(0, 9))
    return true
end

hooks.define {
    id = "bombastic_perks:perk_combat.ewwww_de_zombie_attack_zombie_suppressor",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    when = function(p)
        return p.target ~= nil
    end,
    run = function(p)
        if p.target == nil then
            return false
        end
        if p.actor ~= nil
            and helpers.has_species(p.actor, "ZOMBIE")
            and helpers.has_effect(p.target, "effect_ewwww_de_zombie") then
            helpers.add_effect(p.target, "effect_ewwww_de_zombie_canceller", 120)
        end
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.hive_queen_attack_insect_suppressor",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    when = function(p)
        return p.target ~= nil
    end,
    run = function(p)
        if p.target == nil then
            return false
        end
        if p.actor ~= nil
            and (helpers.has_species(p.actor, "INSECT") or helpers.has_species(p.actor, "INSECT_FLYING"))
            and helpers.has_trait(p.target, "perk_hive_queen") then
            helpers.add_effect(p.target, "effect_hive_queen_canceller", 120)
        end
        return true
    end,
}

local function has_empath(p)
    return helpers.has_trait(helpers.resolve_actor(p.actor), "perk_empath")
end

local function has_praise(p)
    return helpers.has_trait(helpers.resolve_actor(p.actor), "perk_praise")
end

for _, spec in ipairs(EMPATH_SPECS) do
    local function can_apply_empath_faction(p)
        local actor = helpers.resolve_actor(p.actor)
        local mtype = p.victim_type or ""
        return helpers.has_trait(actor, "perk_empath")
            and mtype ~= ""
            and services.registry.monster_default_faction(mtype) == spec.faction
    end
    hooks.define {
        id = spec.hook_id,
        kind = "action",
        params = { actor = "creature?", victim_type = "string?" },
        when = can_apply_empath_faction,
        run = function(p)
            if not can_apply_empath_faction(p) then
                return false
            end
            helpers.add_effect(helpers.resolve_actor(p.actor), spec.effect, 30)
            return true
        end,
    }
end

hooks.define {
    id = "bombastic_perks:perk_combat.empath",
    kind = "action",
    params = { actor = "creature?", victim_type = "string?" },
    when = has_empath,
    run = function(p)
        if not has_empath(p) then
            return false
        end
        local actor = helpers.resolve_actor(p.actor)
        for _, spec in ipairs(EMPATH_SPECS) do
            hooks.call(spec.hook_id, { actor = actor, victim_type = p.victim_type })
        end
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.praise",
    kind = "action",
    params = { actor = "creature?" },
    when = has_praise,
    run = function(p)
        if not has_praise(p) then
            return false
        end
        if not services.random.native_probability(1, 10) then
            return false
        end
        services.messages.add(services.snippets.native_random("<good_job>") or "", "good")
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.troubleseek_off",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        helpers.msg("You stop seeking trouble for now.", "neutral", helpers.resolve_actor(p.actor))
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.troubleseek_on",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        helpers.msg("You start seeking trouble.", "neutral", helpers.resolve_actor(p.actor))
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.troubleseeking",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p.actor)
        local snap = helpers.creature_snap(actor)
        local pos = snap and snap.position
        if pos then
            services.hordes.broadcast_signal(pos, math.floor(services.random.native_int(0, 50) + 30))
        end
        helpers.msg("You suddenly feel that you have found some trouble.", "mixed", actor)
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.perk_artifact_resonance_detection_active",
    kind = "action",
    params = { actor = "character?", item = "item?" },
    run = function(p)
        local actor = helpers.resolve_actor(p.actor)
        if p.item then
            services.items.snapshot(p.item)
        end
        local item_resonance = 0
        local snap = helpers.char_snap(actor)
        local total_resonance = (snap and snap.combat and snap.combat.artifact_resonance) or 0
        local ctx_vars = {
            artifact_resonance = item_resonance,
            your_total_resonance = total_resonance,
        }
        helpers.msg("Exact resonance is <context_val:artifact_resonance>.", "debug", actor, ctx_vars)
        helpers.msg("Your actual resonance is <context_val:your_total_resonance>.", "debug", actor, ctx_vars)
        local tier_msg = RESONANCE_MESSAGES[item_resonance]
        if tier_msg then
            helpers.msg(tier_msg.msg, "neutral", actor)
        end
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.perk_artifact_resonance_detection",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p.actor)
        if not actor then
            return false
        end
        local wr = services.inventory.wielded(actor)
        if wr and wr.ok and wr.value then
            hooks.call("bombastic_perks:perk_combat.perk_artifact_resonance_detection_active", {
                actor = actor,
                item = wr.value,
            })
        end
        return true
    end,
}

local function can_apply_bellringer(p)
    local actor = helpers.resolve_actor(p.actor)
    return p.target ~= nil
        and helpers.has_trait(actor, "perk_bellringer")
        and (helpers.has_effect(p.target, "dazed") or helpers.has_effect(p.target, "stunned"))
end

local function has_dice_addition_perk(p)
    return helpers.has_trait(helpers.resolve_actor(p.actor), "perk_dice_addition_damage")
end

local function has_percussive_entry(p)
    return helpers.has_trait(helpers.resolve_actor(p.actor), "perk_percussive_entry")
end

local function has_percussive_entry_effect(p)
    return helpers.has_effect(helpers.resolve_actor(p.actor), "effect_perk_percussive_entry")
end

local function can_duck_and_weave(p)
    return helpers.has_trait(helpers.resolve_actor(p.actor), "perk_duck_and_weave")
        and p.movement_mode == "run"
end

local function can_reset_duck_and_weave(p)
    return helpers.has_trait(helpers.resolve_actor(p.actor), "perk_duck_and_weave")
        and DUCK_RESET_MODES[p.movement_mode] == true
end

hooks.define {
    id = "bombastic_perks:perk_combat.perk_bellringer_application_character",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    when = can_apply_bellringer,
    run = function(p)
        if not can_apply_bellringer(p) then
            return false
        end
        return apply_bellringer(helpers.resolve_actor(p.actor), p.target)
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.perk_bellringer_application_monster",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    when = can_apply_bellringer,
    run = function(p)
        if not can_apply_bellringer(p) then
            return false
        end
        return apply_bellringer(helpers.resolve_actor(p.actor), p.target)
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.perk_boomstick_blast_character",
    kind = "action",
    params = { actor = "creature?", target = "creature?", damage = "number?" },
    when = function(p)
        return p.target ~= nil
    end,
    run = function(p)
        if p.target == nil then
            return false
        end
        return apply_boomstick_blast(p.actor, p.target, p.damage)
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.perk_boomstick_blast_monster",
    kind = "action",
    params = { actor = "creature?", target = "creature?", damage = "number?" },
    when = function(p)
        return p.target ~= nil
    end,
    run = function(p)
        if p.target == nil then
            return false
        end
        return apply_boomstick_blast(p.actor, p.target, p.damage)
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.perk_dice_addition_damage",
    kind = "action",
    params = { actor = "creature?", target = "creature?", ammo = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p.actor)
        local dice_sides = 0
        if p.ammo == "plastic_six_dice" then
            dice_sides = 6
        elseif p.ammo == "RPG_die" or p.ammo == "metal_RPG_die" then
            dice_sides = (services.random.native_int(0, 4) + 2) * 2
        end
        if dice_sides <= 0 then
            return false
        end
        local dice_result = services.random.native_int(0, dice_sides - 1) + 1
        helpers.msg("Damage dice result: 1D<context_val:dice_side_nums> = <context_val:dice_result>", "neutral", actor, {
            dice_side_nums = dice_sides,
            dice_result = dice_result,
        })
        local dmg_gid = helpers.safe_id("damage_type", "pure")
        if dmg_gid and p.target then
            services.creatures.damage(p.target, dmg_gid, dice_result, nil)
        end
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.event_perk_dice_addition_damage_ranged_attacks_character",
    kind = "action",
    params = { actor = "creature?", target = "creature?", ammo = "string?" },
    when = has_dice_addition_perk,
    run = function(p)
        if not has_dice_addition_perk(p) then
            return false
        end
        return hooks.call("bombastic_perks:perk_combat.perk_dice_addition_damage", {
            actor = helpers.resolve_actor(p.actor),
            target = p.target,
            ammo = p.ammo,
        })
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.event_perk_dice_addition_damage_ranged_attacks_monster",
    kind = "action",
    params = { actor = "creature?", target = "creature?", ammo = "string?" },
    when = has_dice_addition_perk,
    run = function(p)
        if not has_dice_addition_perk(p) then
            return false
        end
        return hooks.call("bombastic_perks:perk_combat.perk_dice_addition_damage", {
            actor = helpers.resolve_actor(p.actor),
            target = p.target,
            ammo = p.ammo,
        })
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.perk_percussive_entry_smashing",
    kind = "action",
    params = { actor = "creature?" },
    when = has_percussive_entry,
    run = function(p)
        if not has_percussive_entry(p) then
            return false
        end
        helpers.add_effect(helpers.resolve_actor(p.actor), "effect_perk_percussive_entry", 2)
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.perk_percussive_entry_lose_bonus_when_moving",
    kind = "action",
    params = { actor = "creature?" },
    when = has_percussive_entry_effect,
    run = function(p)
        if not has_percussive_entry_effect(p) then
            return false
        end
        helpers.remove_effect(helpers.resolve_actor(p.actor), "effect_perk_percussive_entry")
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.perk_duck_and_weave_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p.actor)
        local count = helpers.var_num(actor, "duck_and_weave_counter")
        if count >= 3 then
            helpers.add_effect(actor, "effect_perk_duck_and_weave", 1)
            return true
        end
        helpers.set_actor_var(actor, "duck_and_weave_counter", count + 1)
        return false
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.perk_duck_and_weave",
    kind = "action",
    params = { actor = "creature?", movement_mode = "string?" },
    when = can_duck_and_weave,
    run = function(p)
        if not can_duck_and_weave(p) then
            return false
        end
        hooks.call("bombastic_perks:perk_combat.perk_duck_and_weave_2", {
            actor = helpers.resolve_actor(p.actor),
        })
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_progression.perk_duck_and_weave_reset",
    kind = "action",
    params = { actor = "creature?", movement_mode = "string?" },
    when = can_reset_duck_and_weave,
    run = function(p)
        if not can_reset_duck_and_weave(p) then
            return false
        end
        local actor = helpers.resolve_actor(p.actor)
        helpers.set_actor_var(actor, "duck_and_weave_counter", 0)
        helpers.remove_effect(actor, "effect_perk_duck_and_weave")
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_progression.perk_rage_against_the_unnatural_nether_list",
    kind = "query",
    params = { actor = "creature?" },
    run = function(p)
        return helpers.species_nearby(helpers.resolve_actor(p.actor), { "NETHER" }, 1) > 0
    end,
}

local function can_rage_against_unnatural(p, require_non_nether_target)
    local actor = helpers.resolve_actor(p.actor)
    return helpers.has_trait(actor, "perk_rage_against_unnatural")
        and hooks.query("bombastic_perks:perk_progression.perk_rage_against_the_unnatural_nether_list", { actor = actor })
        and (not require_non_nether_target or not helpers.has_species(p.target, "NETHER"))
end

hooks.define {
    id = "bombastic_perks:perk_progression.perk_rage_against_the_unnatural_checker_character",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return can_rage_against_unnatural(p, false)
    end,
    run = function(p)
        return run_rage_against_unnatural(helpers.resolve_actor(p.actor), nil, false)
    end,
}

hooks.define {
    id = "bombastic_perks:perk_progression.perk_rage_against_the_unnatural_checker_character_ranged",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return can_rage_against_unnatural(p, false)
    end,
    run = function(p)
        return run_rage_against_unnatural(helpers.resolve_actor(p.actor), nil, false)
    end,
}

hooks.define {
    id = "bombastic_perks:perk_progression.perk_rage_against_the_unnatural_checker_monster",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    when = function(p)
        return can_rage_against_unnatural(p, true)
    end,
    run = function(p)
        return run_rage_against_unnatural(helpers.resolve_actor(p.actor), p.target, true)
    end,
}

hooks.define {
    id = "bombastic_perks:perk_progression.perk_rage_against_the_unnatural_checker_monster_ranged",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    when = function(p)
        return can_rage_against_unnatural(p, true)
    end,
    run = function(p)
        return run_rage_against_unnatural(helpers.resolve_actor(p.actor), p.target, true)
    end,
}
