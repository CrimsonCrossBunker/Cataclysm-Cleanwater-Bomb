--- Level progression, initialization, recipe unlock, and blood-drinking heal hooks.
local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.helpers")
local services = ccb.services

local BLOOD_ITEMS = {
    blood = true,
    animal_blood = true,
    demihuman_blood = true,
    mutant_human_blood = true,
}

local BLOOD_HEAL_PARTS = {
    { index = 0, part = "arm_l", hook_id = "bombastic_perks:perk_combat.perk_blood_drinking_heal_arm_l" },
    { index = 1, part = "arm_r", hook_id = "bombastic_perks:perk_combat.perk_blood_drinking_heal_arm_r" },
    { index = 2, part = "leg_l", hook_id = "bombastic_perks:perk_combat.perk_blood_drinking_heal_leg_l" },
    { index = 3, part = "leg_r", hook_id = "bombastic_perks:perk_combat.perk_blood_drinking_heal_leg_r" },
    { index = 4, part = "torso", hook_id = "bombastic_perks:perk_combat.perk_blood_drinking_heal_torso" },
    { index = 5, part = "head", hook_id = "bombastic_perks:perk_combat.perk_blood_drinking_heal_head" },
}

local function is_falsy_flag(v)
    return v == nil or v == false or v == 0
end

local function any_limb_below_max_hp(actor)
    for _, entry in ipairs(BLOOD_HEAL_PARTS) do
        if helpers.body_part_below_max_hp(actor, entry.part) then
            return true
        end
    end
    return false
end

local function heal_blood_drinking_part(actor, part)
    if helpers.body_part_below_max_hp(actor, part) then
        helpers.set_char_hp(actor, part, 2, "+=")
        return true
    end
    hooks.call("bombastic_perks:perk_progression.perk_blood_drinking_heal_hp_check", { actor = actor })
    return false
end

for _, entry in ipairs(BLOOD_HEAL_PARTS) do
    hooks.define {
        id = entry.hook_id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            return heal_blood_drinking_part(helpers.resolve_actor(p.actor), entry.part)
        end,
    }
end

local function needs_version_upgrade(p)
    return helpers.var_num(helpers.resolve_actor(p.actor), "upgraded_to_new_bombastic_version") ~= 1
end

local function missing_perk_menu(p)
    return not helpers.has_trait(helpers.resolve_actor(p.actor), "perk_perk_menu")
end

local function should_init_new_avatar(p)
    return missing_perk_menu(p)
        and is_falsy_flag(p.is_new_game)
        and is_falsy_flag(p.is_debug)
end

hooks.define {
    id = "bombastic_perks:perk_combat.existing_character_update_bombastic_perks",
    kind = "action",
    params = { actor = "creature?" },
    when = needs_version_upgrade,
    run = function(p)
        if not needs_version_upgrade(p) then
            return false
        end
        local actor = helpers.resolve_actor(p.actor)
        helpers.set_actor_var(actor, "upgraded_to_new_bombastic_version", 1)
        helpers.set_actor_var(actor, "perks_toward_playstyle_setting", 6)
        helpers.set_actor_var(actor, "playstyle_perks_available", 0)
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_progression.give_perk_menu",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    when = missing_perk_menu,
    run = function(p)
        if not missing_perk_menu(p) then
            return false
        end
        local actor = helpers.resolve_actor(p.actor)
        helpers.set_actor_var(actor, "num_perks", 0)
        helpers.set_actor_var(actor, "exp_to_perk", 100)
        helpers.set_actor_var(actor, "exp_per_level", 300)
        helpers.set_actor_var(actor, "available_exp", 0)
        helpers.set_actor_var(actor, "current_level", 0)
        helpers.set_actor_var(actor, "no_playstyle", 0)
        helpers.set_actor_var(actor, "perks_toward_playstyle_setting", 6)
        helpers.set_actor_var(actor, "playstyle_perks_available", 0)
        helpers.set_actor_var(actor, "no_prerecs", 0)
        helpers.set_actor_var(actor, "upgraded_to_new_bombastic_version", 1)
        helpers.grant_trait(actor, "perk_perk_menu")
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.avatar_new",
    kind = "action",
    params = {
        actor = "creature?",
        is_new_game = "boolean?|number?",
        is_debug = "boolean?|number?",
    },
    when = should_init_new_avatar,
    run = function(p)
        if not should_init_new_avatar(p) then
            return false
        end
        return hooks.call("bombastic_perks:perk_progression.give_perk_menu", {
            actor = helpers.resolve_actor(p.actor),
        })
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.try_configure",
    kind = "action",
    params = { actor = "creature?" },
    when = missing_perk_menu,
    run = function(p)
        if not missing_perk_menu(p) then
            return false
        end
        local actor = helpers.resolve_actor(p.actor)
        if actor then
            services.characters.open_topic(actor, "TALK_PERK_MENU_WELCOME")
        end
        hooks.schedule(30, "bombastic_perks:perk_combat.try_configure", { actor = actor }, {
            scope = "character",
            actor = actor,
        })
        helpers.msg("Configuration menu closed, if Bombastic Perks was not properly configured menu will open again in 30 seconds.", "neutral", actor)
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.initialize",
    kind = "action",
    params = { actor = "creature?" },
    when = missing_perk_menu,
    run = function(p)
        if not missing_perk_menu(p) then
            return false
        end
        local actor = helpers.resolve_actor(p.actor)
        helpers.msg("Bombastic Perks is loaded, configuration menu should appear.  If the mod is properly loaded you should have a new mutation called \"perk menu\".  If you do not, you can enable the mod manually by activating the \"EOC_bombastic_perks_try_configure\" EOC in debug.", "neutral", actor)
        hooks.call("bombastic_perks:perk_combat.try_configure", { actor = actor })
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_progression.give_perk_point",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p.actor)
        helpers.set_actor_var(actor, "num_perks", helpers.var_num(actor, "num_perks") + 1)
        return true
    end,
}

local function wants_level_up_notification(p)
    return helpers.var_num(helpers.resolve_actor(p.actor), "no_notifications") ~= 1
end

hooks.define {
    id = "bombastic_perks:perk_progression.level_up_notification",
    kind = "action",
    params = { actor = "creature?" },
    when = wants_level_up_notification,
    run = function(p)
        if not wants_level_up_notification(p) then
            return false
        end
        local actor = helpers.resolve_actor(p.actor)
        if actor then
            services.characters.open_topic(actor, "TALK_PERK_MENU_MAIN")
        end
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_progression.level_up_exec",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p.actor)
        hooks.call("bombastic_perks:perk_progression.give_perk_point", { actor = actor })
        helpers.set_actor_var(actor, "bperk_leveled_up", 1)
        local used = helpers.var_num(actor, "used_exp") + helpers.var_num(actor, "exp_to_perk")
        helpers.set_actor_var(actor, "used_exp", used)
        helpers.set_actor_var(actor, "available_exp", (helpers.kill_xp(actor) + helpers.var_num(actor, "bonus_exp")) - used)
        helpers.set_actor_var(actor, "exp_to_perk", helpers.var_num(actor, "exp_to_perk") + helpers.var_num(actor, "exp_per_level"))
        helpers.set_actor_var(actor, "current_level", helpers.var_num(actor, "current_level") + 1)
        local towards = helpers.var_num(actor, "perks_toward_playstyle") + 1
        local setting = helpers.var_num(actor, "perks_toward_playstyle_setting")
        helpers.set_actor_var(actor, "perks_toward_playstyle", towards)
        if towards >= setting then
            helpers.set_actor_var(actor, "playstyle_perks_available", helpers.var_num(actor, "playstyle_perks_available") + 1)
            helpers.set_actor_var(actor, "perks_toward_playstyle", towards - setting)
        end
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_progression.level_up",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p.actor)
        local available = (helpers.kill_xp(actor) + helpers.var_num(actor, "bonus_exp")) - helpers.var_num(actor, "used_exp")
        helpers.set_actor_var(actor, "available_exp", available)
        if available > helpers.var_num(actor, "exp_to_perk") then
            hooks.call("bombastic_perks:perk_progression.level_up_exec", { actor = actor })
        end
        if helpers.var_num(actor, "bperk_leveled_up") == 1 then
            helpers.set_actor_var(actor, "bperk_leveled_up", 0)
            hooks.call("bombastic_perks:perk_progression.level_up_notification", { actor = actor })
        end
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_progression.on_kill_check_exp",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        hooks.call("bombastic_perks:perk_progression.level_up", { actor = helpers.resolve_actor(p.actor) })
        return true
    end,
}

local function is_ewwww_trait(p)
    return p.trait == "perk_ewwww_de_zombie"
end

local function has_hurt_limb(p)
    return any_limb_below_max_hp(helpers.resolve_actor(p.actor))
end

local function can_blood_drink_heal(p)
    return BLOOD_ITEMS[p.itype] == true and helpers.has_trait(helpers.resolve_actor(p.actor), "perk_blood_drinking_heal")
end

hooks.define {
    id = "bombastic_perks:perk_progression.perk_learn_ewwww_de_zombie_gain_recipe",
    kind = "action",
    params = { actor = "creature?", trait = "string?" },
    when = is_ewwww_trait,
    run = function(p)
        if not is_ewwww_trait(p) then
            return false
        end
        local actor = helpers.resolve_actor(p.actor)
        helpers.msg("With a flash of insight you now understand how to mix zombie guts into a disguise!", "neutral", actor)
        local recipe_gid = helpers.safe_id("recipe", "item_ewwww_de_zombie")
        if actor and recipe_gid then
            services.recipes.learn(actor, recipe_gid)
        end
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_progression.perk_blood_drinking_heal_hp_check",
    kind = "action",
    params = { actor = "creature?" },
    when = has_hurt_limb,
    run = function(p)
        if not has_hurt_limb(p) then
            return false
        end
        local actor = helpers.resolve_actor(p.actor)
        local idx = services.random.native_int(0, 5)
        for _, entry in ipairs(BLOOD_HEAL_PARTS) do
            if entry.index == idx then
                hooks.call(entry.hook_id, { actor = actor })
                break
            end
        end
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.perk_blood_drinking_heal",
    kind = "action",
    params = { actor = "creature?", itype = "string?" },
    when = can_blood_drink_heal,
    run = function(p)
        if not can_blood_drink_heal(p) then
            return false
        end
        local actor = helpers.resolve_actor(p.actor)
        if actor then
            services.needs.relieve_pain(
                actor,
                2,
                services.types.id("effect", "effect_perk_blood_drinking_thermal_relief"),
                services.time.duration_from_turns(120)
            )
        end
        hooks.call("bombastic_perks:perk_progression.perk_blood_drinking_heal_hp_check", { actor = actor })
        return true
    end,
}
