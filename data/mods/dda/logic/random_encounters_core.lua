--- Random encounter monster, combat, banishment, yugg, star vampire, and item hooks for dda.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.world_portal_helpers")
local services = ccb.services

local function chebyshev_dist(a, b)
    local p1 = helpers.creature_pos(a)
    local p2 = helpers.creature_pos(b)
    if not p1 or not p2 then
        return 0
    end
    return math.max(math.abs((p1.x or 0) - (p2.x or 0)), math.abs((p1.y or 0) - (p2.y or 0)))
end

local function spawn_population(kind, id_str, pos, opts)
    if not pos then
        return false
    end
    local mg = (kind == "group") and helpers.safe_id("monster_group", id_str)
        or (helpers.safe_id("monster", id_str) or helpers.safe_id("monster_group", id_str))
    if not mg then
        return false
    end
    local sr = services.spawns.population(mg, pos, opts)
    return sr.ok and sr.value and (sr.value.spawned or 0) > 0
end

local function resolve_monster_and_viewer(p)
    local a = helpers.opt_actor(p)
    local t = helpers.resolve_target(p)
    local as = a and helpers.creature_snap(a)
    local ts = t and helpers.creature_snap(t)
    local mon = (as and as.kind == "monster" and a)
        or (ts and ts.kind == "monster" and t)
        or t or a
    local viewer = (a ~= mon and a) or (t ~= mon and t) or services.characters.avatar()
    return mon, viewer
end

-- Pure combat state query
hooks.define {
    id = "dda:random_encounters.is_disarmed",
    kind = "query",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        return not helpers.has_effect(actor, "maimed_arm") and not helpers.has_effect(actor, "disarmed")
    end,
}

-- Banishment
hooks.define {
    id = "dda:random_encounters.banish_mansion_monsters",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local center = helpers.get_tripoint(actor, "mansion_centre")
        helpers.creature_cast_spell(actor, "SPELL_BANISH_MONSTERS_AROUND_MANSION_CENTER", { target = center })
        helpers.creature_cast_spell(actor, "SPELL_BANISH_MANSION_CIVILIANS", { target = center })
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.banish_self",
    kind = "action",
    params = { actor = "creature?", target = "creature?", spell_level = "number?" },
    returns = "boolean",
    run = function(p)
        helpers.creature_cast_spell(helpers.resolve_actor(p), "SPELL_BANISH_SELF")
        return true
    end,
}

-- Omit `when` because eligibility rolls 50% coin flip.
hooks.define {
    id = "dda:random_encounters.banish_monsters_around_mansion_center",
    kind = "action",
    params = { actor = "creature?", target = "creature?", spell_level = "number?" },
    returns = "boolean",
    run = function(p)
        if helpers.rand_int(0, 1) == 0 then
            hooks.call("dda:random_encounters.banish_self", { actor = helpers.resolve_actor(p) })
            return true
        end
        return false
    end,
}

hooks.define {
    id = "dda:random_encounters.banish_monsters_around_player",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        hooks.call("dda:random_encounters.banish_self", { actor = helpers.resolve_actor(p) })
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.banish_target_monster",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    returns = "boolean",
    run = function(p)
        local target = helpers.resolve_target(p) or helpers.resolve_actor(p)
        helpers.creature_cast_spell(target, "SPELL_BANISH_SELF")
        return true
    end,
}

-- Monster special attacks, deaths, and combat reactions
hooks.define {
    id = "dda:random_encounters.blank_body_avatar_copy",
    kind = "action",
    params = { actor = "creature?", target = "creature?", spell_level = "number?" },
    returns = "boolean",
    when = function(p) return helpers.opt_actor(p) ~= nil end,
    run = function(p)
        local actor = helpers.opt_actor(p)
        if not actor then
            return false
        end
        local target = helpers.resolve_target(p)
        if helpers.is_avatar(actor) and helpers.prob(1, 50) then
            helpers.creature_cast_spell(target, "blank_body_avatar_copy_polymorph", { hit_self = true })
        end
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.daitya_spawn_clones",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.msg("Devourer can spawn clones until it's hp goes too low.", "debug", actor)
        helpers.creature_cast_spell(actor, "CLONE_DAMAGE")
        spawn_population("monster", "mon_devourer_daitya_clone", helpers.creature_pos(actor), { count = 1, min_radius = 1, max_radius = 3 })
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.devourer_spawn_raptors",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local intensity = helpers.effect_intensity(actor, "grown_of_fuse")
        local lo = math.max(intensity / 160, 1)
        local hi = math.max(intensity / 80, 1)
        helpers.msg("Devourer can spawn between <context_val:raptor_spawn_lower> and <context_val:raptor_spawn_upper> flesh raptors.", "debug", actor, nil, {
            raptor_spawn_lower = lo,
            raptor_spawn_upper = hi,
        })
        spawn_population("monster", "mon_spawn_raptor", helpers.creature_pos(actor), {
            count = math.floor(helpers.rand_float(lo, hi)),
            min_radius = 1,
            max_radius = 3,
        })
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.feral_armus_take_armus",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    returns = "boolean",
    run = function(p)
        helpers.add_effect(helpers.resolve_actor(p), "effect_mon_feral_serum_user_armus", 86400)
        return true
    end,
}

for _, spec in ipairs({
    { id = "dda:random_encounters.flee", delta = 15 },
    { id = "dda:random_encounters.flee_strong", delta = 25 },
    { id = "dda:random_encounters.flee_weak", delta = 5 },
}) do
    local function can_flee(p)
        return helpers.resolve_target(p) ~= nil
    end
    hooks.define {
        id = spec.id,
        kind = "action",
        params = { actor = "creature?", target = "creature?" },
        returns = "boolean",
        when = can_flee,
        run = function(p)
            if not can_flee(p) then
                return false
            end
            local actor = helpers.resolve_actor(p)
            helpers.set_char_val_extra(actor, "morale", helpers.char_val_extra(actor, "morale") + spec.delta, "-=")
            helpers.set_char_val_extra(actor, "anger", helpers.char_val_extra(actor, "anger") + spec.delta, "-=")
            return true
        end,
    }
end

hooks.define {
    id = "dda:random_encounters.hurt_weaver_2",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        helpers.damage_creature(helpers.resolve_actor(p), "pure", 20, "torso")
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.hurt_weaver",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    returns = "boolean",
    when = function(p) return helpers.opt_actor(p) ~= nil end,
    run = function(p)
        local actor = helpers.opt_actor(p)
        if not actor then
            return false
        end
        local mon, viewer = resolve_monster_and_viewer(p)
        if helpers.is_avatar(viewer) then
            helpers.msg("The limb shatters like a pane of glass!", "good", viewer)
            local pos = helpers.creature_pos(mon or viewer)
            if pos then
                local mr = services.monsters.nearby(pos, 36, nil)
                for _, entry in ipairs((mr.ok and mr.value) or {}) do
                    hooks.call("dda:random_encounters.hurt_weaver_2", { actor = entry })
                end
            end
        end
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.remove_amigara_effect",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        helpers.remove_effect(helpers.resolve_actor(p), "effect_amigara")
        return true
    end,
}

local function can_last_amigara(p)
    local ref = helpers.resolve_target(p) or helpers.resolve_actor(p)
    return helpers.mons_nearby(ref, { "mon_amigara_horror" }, 1000) < 1
end

hooks.define {
    id = "dda:random_encounters.last_amigara_death",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    returns = "boolean",
    when = can_last_amigara,
    run = function(p)
        if not can_last_amigara(p) then
            return false
        end
        local ref = helpers.resolve_target(p) or helpers.resolve_actor(p)
        local drop_loc = helpers.find_location(ref, { wopts = { max_radius = 2, passable_only = true } })
        local grp = helpers.safe_id("item_group", "amigara_drops")
        if drop_loc and grp then
            services.items.possible_from_group(grp)
            services.world.spawn_item(drop_loc, grp, 1)
        end
        local actor = helpers.opt_actor(p)
        local av = services.characters.avatar()
        hooks.call("dda:random_encounters.remove_amigara_effect", { actor = actor or av })
        if actor then
            helpers.remove_effect(actor, "effect_amigara")
            helpers.set_var(actor, "general_talk_clearead_amigara_mine", "yes")
            helpers.msg("As the last of the horrors fell dead, you notice a strange thing popped up from nowhere and dropped on the ground.", "info", actor)
        end
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.nemesis_died",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    returns = "boolean",
    run = function()
        helpers.set_global("Nemesis_iteration", helpers.global_num("Nemesis_iteration") + 1)
        return true
    end,
}

for _, spec in ipairs({
    { id = "dda:random_encounters.star_vampire_coiling_drink_blood", lo = 125, hi = 325 },
    { id = "dda:random_encounters.star_vampire_fanged_drink_blood", lo = 250, hi = 650 },
}) do
    local function has_dmg(p)
        return (type(p) == "table" and (p.damage or 0) > 0)
    end
    hooks.define {
        id = spec.id,
        kind = "action",
        params = { actor = "creature?", target = "creature?", damage = "number?" },
        returns = "boolean",
        when = has_dmg,
        run = function(p)
            if not has_dmg(p) then
                return false
            end
            helpers.rand_float(spec.lo, spec.hi)
            return true
        end,
    }
end

local YUGG_OUTCOMES = {
    [0] = { msg = "As it stops moving, the creature quickly begins to darken and turn translucent, shattering like glass soon after." },
    [1] = { item = "corpse_yugg_rubber", msg = "As it stops moving, the creature's skin turns darker and it falls limp like a pool noodle." },
    [2] = { item = "corpse_yugg_mutflesh", msg = "As it stops moving, the creature seems to lose all detail and falls limply on the ground with a wet thud." },
    [3] = { item = "corpse_yugg_jade", msg = "As it stops moving, the creature seems to stiffen as it skins seems to harden and take a form not dissimilar to stone." },
    [4] = { emit = "emit_fog_plume", msg = "As it falls to the ground, strands of fog seem to tear away from the corpse.  The giant worm dissolves in the air in front of your eyes." },
}

hooks.define {
    id = "dda:random_encounters.yugg_death",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    returns = "boolean",
    run = function(p)
        local mon, viewer = resolve_monster_and_viewer(p)
        local death_loc = helpers.creature_pos(mon)
        local roll = helpers.rand_int(0, 4)
        local outcome = YUGG_OUTCOMES[roll]
        if roll == 0 and death_loc then
            helpers.spawn_world_item(death_loc, "black_glass_shard", helpers.rand_int(750, 2250))
        elseif outcome and outcome.item and death_loc then
            helpers.spawn_world_item(death_loc, outcome.item, 1)
        elseif outcome and outcome.emit and mon then
            services.characters.emit(mon, outcome.emit, 1)
        end
        local see_target = mon or viewer
        if outcome and see_target and services.creatures.player_can_see(see_target).value == true then
            helpers.msg(outcome.msg, "info", viewer)
        end
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.zombie_summoner_summon_hordes",
    kind = "action",
    params = { actor = "creature?", target = "creature?", spell_level = "number?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local target = helpers.resolve_target(p) or actor
        helpers.add_effect(target, "effect_zombie_summoner_increase_power", 900)
        local power = 200 + (helpers.effect_intensity(target, "effect_zombie_summoner_increase_power") * 50)
        helpers.msg("Summoning power is <context_val:summon_effect>.", "debug", actor, nil, { summon_effect = power })
        local pos = helpers.creature_pos(actor)
        if pos then
            services.hordes.broadcast_signal(pos, math.floor(power))
        end
        return true
    end,
}

-- Special portal / nether monster attacks
local ABSENCE_FALLBACK_POOL = {
    { weight = 2, hook = "dda:random_encounters.shifting_mass_attack" },
    { weight = 2, hook = "dda:portal_storm.portal_teleport_stuck_start" },
    { weight = 1, hook = "dda:portal_storm.portal_incorporeal" },
}

-- Omit `when` because close-range else branch picks fallback attack.
hooks.define {
    id = "dda:random_encounters.absence_capture_attack",
    kind = "action",
    params = { actor = "creature?", target = "creature?", spell_level = "number?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local target = helpers.resolve_target(p)
        if chebyshev_dist(actor, target) > 3 then
            local cage_pos = helpers.creature_pos(actor)
            if cage_pos then
                helpers.set_global("portal_cage", cage_pos)
                helpers.transform_pos_radius(cage_pos, 2, "portal_cage_transform")
                helpers.transform_pos_radius(cage_pos, 2, "portal_cage_revert_transform", {
                    delay = services.time.duration_from_turns(helpers.rand_int(3, 5)),
                })
            end
            helpers.notice("All the empty space around you is suddenly even emptier than should be possible.", actor)
            return true
        end
        local picked = helpers.weighted_pick(ABSENCE_FALLBACK_POOL)
        if picked then
            hooks.call(picked.hook, { actor = actor })
        end
        helpers.notice("For an instant you feel the absence's hunger upon you.", actor)
        return false
    end,
}

hooks.define {
    id = "dda:random_encounters.mon_reflection_attack",
    kind = "action",
    params = { actor = "creature?", target = "creature?", spell_level = "number?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local target = helpers.resolve_target(p)
        local dist = chebyshev_dist(actor, target)
        if dist == 0 or dist == 2 then
            helpers.notice(dist == 0
                and "Your reflection feasts directly on your essence."
                or "Your reflection uses your bond to feast on your essence.", actor)
            local s = helpers.char_snap(actor)
            local cur_sleep = (s and s.needs and s.needs.sleepiness) or 0
            local refl = helpers.global_num("portal_dungeon_reflect_strength")
            helpers.set_char_val_extra(actor, "sleepiness", math.min(cur_sleep + refl, 1200), "=")
            helpers.set_global("portal_dungeon_reflect_strength", refl + (dist == 0 and 3 or 1))
        elseif dist == 8 then
            local roll = helpers.rand_int(0, 10)
            if roll == 0 then
                helpers.notice("Your reflection clears the way between you two.", actor)
                local p1, p2 = helpers.creature_pos(actor), helpers.creature_pos(target)
                local tg = helpers.safe_id("terrain_furniture_transform", "clear_portal_walls")
                if p1 and p2 and tg then
                    helpers.set_global("first", p1)
                    helpers.set_global("second", p2)
                    services.world.transform_line(p1, p2, tg)
                end
            elseif (roll == 5 or roll == 8) and helpers.global_num("portal_dungeon_level") > 0 then
                local mon_id = (roll == 5) and "mon_guilt" or "mon_sloth"
                if helpers.mons_nearby(actor, { mon_id }, 1000, helpers.get_global_tripoint("dungeon_loc")) < 1 then
                    if spawn_population("monster", mon_id, helpers.creature_pos(actor), { count = 1, min_radius = 2, max_radius = 4 }) then
                        helpers.msg("Something deep inside you is manifested physically.", "warning", actor)
                    end
                end
            end
        end
        return true
    end,
}

-- Omit `when` because close-range else branch spawns twisting blades.
hooks.define {
    id = "dda:random_encounters.mon_swarm_structure_attack",
    kind = "action",
    params = { actor = "creature?", target = "creature?", spell_level = "number?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local target = helpers.resolve_target(p)
        if chebyshev_dist(actor, target) > 4 then
            local dst = helpers.find_location(actor, { wopts = { min_radius = 1, max_radius = 2 } })
            if dst then
                helpers.set_var(actor, "swarm_target", dst)
                if target then
                    helpers.teleport(target, dst)
                end
            end
            return true
        end
        spawn_population("monster", "mon_twisting_blade", helpers.creature_pos(actor), {
            count = helpers.rand_int(3, 5),
            hallucinations = helpers.rand_int(5, 10),
            min_radius = 3,
            max_radius = 5,
            lifespan = { minimum = services.time.duration_from_turns(5), maximum = services.time.duration_from_turns(10) },
        })
        return false
    end,
}

local function can_see_actor(p)
    local s = helpers.char_snap(helpers.resolve_actor(p))
    return (s == nil or s.senses == nil or s.senses.can_see ~= false)
end

hooks.define {
    id = "dda:random_encounters.mon_twisting_blade_attack",
    kind = "action",
    params = { actor = "creature?", target = "creature?", spell_level = "number?" },
    returns = "boolean",
    when = can_see_actor,
    run = function(p)
        if not can_see_actor(p) then
            return false
        end
        local actor = helpers.resolve_actor(p)
        helpers.add_effect(actor, "nightmares", 64800)
        if actor then
            services.characters.adjust(actor, { pain = 3 })
        end
        helpers.set_char_val_extra(actor, "stamina", 20, "-=")
        return true
    end,
}

local function can_shifting_mass(p)
    return not helpers.has_worn_flag(helpers.resolve_actor(p), "PORTAL_PROOF")
end

hooks.define {
    id = "dda:random_encounters.shifting_mass_attack",
    kind = "action",
    params = { actor = "creature?", target = "creature?", spell_level = "number?" },
    returns = "boolean",
    when = can_shifting_mass,
    run = function(p)
        if not can_shifting_mass(p) then
            return false
        end
        local actor = helpers.resolve_actor(p)
        local s = helpers.char_snap(actor)
        local cur_sleep = (s and s.needs and s.needs.sleepiness) or 0
        local ps_str = helpers.global_num("ps_str")
        helpers.set_char_val_extra(actor, "sleepiness", math.min(cur_sleep + ps_str + 20, 1200), "=")
        helpers.set_char_val_extra(actor, "stamina", ps_str + 50, "*=")
        helpers.set_var(actor, "sleep_deprivation", helpers.var_num(actor, "sleep_deprivation") + 60)
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.conjure_memories",
    kind = "action",
    params = { actor = "creature?", target = "creature?", spell_level = "number?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if spawn_population("monster", "mon_memory", helpers.creature_pos(actor), {
            count = 10,
            hallucinations = 10,
            outdoor_only = false,
            lifespan = { minimum = services.time.duration_from_turns(5), maximum = services.time.duration_from_turns(30) },
        }) then
            helpers.msg("A flickering silhouette appears nearby.", "warning", actor)
        end
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.veiled_butterfly_irradiate",
    kind = "action",
    params = { actor = "creature?", target = "creature?", spell_level = "number?" },
    returns = "boolean",
    when = function(p) return helpers.opt_actor(p) ~= nil end,
    run = function(p)
        local actor = helpers.opt_actor(p)
        if not actor then
            return false
        end
        helpers.msg("The veiled butterfly's wings move in odd ways and a strange glow envelops you!", "bad", actor)
        helpers.set_char_val_extra(actor, "rad", 20, "+=")
        return true
    end,
}

-- Items, faults, and imperfect doll swaps
hooks.define {
    id = "dda:random_encounters.delete_starter_mutagens",
    kind = "action",
    params = { actor = "creature", target_item = "item?" },
    returns = "boolean",
    run = function(p)
        local item = helpers.resolve_item(p)
        if not item then
            return false
        end
        local actor = helpers.resolve_actor(p)
        local pos = helpers.creature_pos(actor)
        if pos then
            local snap = helpers.item_snap(item)
            local uid = snap and snap.uid
            if uid then
                local nearby = services.world.items_nearby(pos, { radius = 50, limit = 512 })
                for _, row in ipairs((nearby and nearby.items) or {}) do
                    if row.uid == uid and row.position and row.handle then
                        services.world.remove_item(row.position, row.handle)
                        return true
                    end
                end
            end
            services.world.remove_item(pos, item)
        end
        return true
    end,
}

-- Omit `when` because eligibility rolls 1/4 RNG.
hooks.define {
    id = "dda:random_encounters.nl_phase_goo_phased_fault",
    kind = "action",
    params = { actor = "creature", target_item = "item?" },
    returns = "boolean",
    run = function(p)
        local item = helpers.resolve_item(p)
        if item and helpers.prob(1, 4) then
            local fg = helpers.safe_id("fault", "fault_nl_phase_goo")
            if fg then
                services.items.set_fault(item, fg, { force = true, message = true })
            end
            return true
        end
        return false
    end,
}

hooks.define {
    id = "dda:random_encounters.repair_imperfect_doll",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.remove_item(actor, "imperfect_doll_features")
        helpers.remove_item(actor, "imperfect_doll_arms")
        helpers.remove_item(actor, "imperfect_doll_legs")
        helpers.spawn_item(actor, "imperfect_doll_complete", 1)
        helpers.transform_pos_radius(helpers.creature_pos(actor), 5, "imperfect_doll_to_couch")
        return true
    end,
}

for _, spec in ipairs({
    { id = "dda:random_encounters.swap_glass_apple_for_arms", remove_id = "glass_apple", add_id = "imperfect_doll_arms" },
    { id = "dda:random_encounters.swap_glass_boat_for_legs", remove_id = "glass_boat", add_id = "imperfect_doll_legs" },
    { id = "dda:random_encounters.swap_glass_book_for_eyes", remove_id = "glass_book", add_id = "imperfect_doll_features", transform = "glass_book_on_shelf" },
}) do
    hooks.define {
        id = spec.id,
        kind = "action",
        params = { actor = "creature?", target = "creature?" },
        returns = "boolean",
        run = function(p)
            local actor = helpers.resolve_actor(p)
            helpers.remove_item(actor, spec.remove_id)
            helpers.spawn_item(actor, spec.add_id, 1)
            if spec.transform then
                helpers.transform_pos_radius(helpers.creature_pos(actor), 5, spec.transform)
            end
            return true
        end,
    }
end
