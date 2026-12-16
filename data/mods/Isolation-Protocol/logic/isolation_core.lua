local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services

local DEACT_ROBOLOVE = "eoc_deact:iso_robolove"

local VAMPIRE_FLAG_BONUSES = {
    { flag = "PUSH_VEH",           mj = 50 },
    { flag = "CORNERED_FIGHTER",   mj = 0.5 },
    { flag = "PRIORITIZE_TARGETS", mj = 15 },
    { flag = "DROPS_AMMO",         mj = 35 },
    { flag = "STUN_IMMUNE",        mj = 2 },
    { flag = "HAS_MIND",           mj = 10 },
    { flag = "ELECTRIC",           mj = 5 },
    { flag = "HARDTOSHOOT",        mj = 20 },
}

local VAMPIRE_SPECIES_BONUSES = {
    { species = "NETHER", mj = 25 },
    { species = "MIGO",   mj = 20 },
    { species = "ROBOT",  mj = 5 },
}

local REGEN_BODY_PARTS = {
    "torso",
    "head",
    "arm_l",
    "arm_r",
    "leg_l",
    "leg_r",
}

local function safe_id(kind, name)
    local ok, gid = pcall(services.types.id, kind, name)
    if ok and gid and gid:is_valid() then
        return gid
    end
    return nil
end

local function resolve_actor(p)
    return (p and p.actor) or services.characters.avatar()
end

local function actor_num(actor, key)
    if not actor then
        return 0
    end
    local r = services.variables.get_number(actor, key)
    if r.ok and r.value and r.value.exists and r.value.value ~= nil then
        return r.value.value
    end
    return 0
end

local function actor_var_exists(actor, key)
    if not actor then
        return false
    end
    local r = services.variables.get(actor, key)
    return r.ok and r.value and r.value.exists == true
end

local function has_trait(actor, trait_id)
    if not actor then
        return false
    end
    local r = services.mutations.has_id_text(actor, trait_id)
    return r.ok and r.value == true
end

local function has_effect(actor, eff_id)
    if not actor then
        return false
    end
    local eg = safe_id("effect", eff_id)
    if not eg then
        return false
    end
    local r = services.effects.has(actor, eg)
    return r.ok and r.value == true
end

local function add_effect(actor, eff_id, turns, bp_id)
    local eg = safe_id("effect", eff_id)
    if not actor or not eg then
        return
    end
    local opts = {}
    if bp_id and bp_id ~= "" then
        opts.body_part = safe_id("body_part", bp_id)
    end
    services.effects.add(actor, eg, services.time.duration_from_turns(math.floor(turns)), opts)
end

local function char_pain(actor)
    if not actor then
        return 0
    end
    local r = services.characters.snapshot(actor)
    return (r.ok and r.value and r.value.creature and r.value.creature.pain) or 0
end

local function creature_position(creature)
    if not creature then
        return nil
    end
    local r = services.creatures.snapshot(creature)
    return (r.ok and r.value and r.value.position) or nil
end

local function chebyshev_distance(p1, p2)
    if not p1 or not p2 then
        return 0
    end
    return math.max(math.abs((p1.x or 0) - (p2.x or 0)), math.abs((p1.y or 0) - (p2.y or 0)))
end

local function add_bionic_millijoules(actor, mj)
    local r = services.bionics.summary(actor)
    local cur = (r.ok and r.value and r.value.power and r.value.power:value("millijoule")) or 0
    local next_mj = math.floor(cur + (mj * 1000000) + 0.5)
    services.bionics.set_power(actor, services.units.new("energy", next_mj, "millijoule"))
end

local function danger_clock_blocked(actor)
    local pos = creature_position(actor)
    if not pos then
        return true
    end
    local omt = pos:project_to("omt")
    return services.overmap.matches_location(omt, "iso_hallway_safe")
        or services.overmap.matches_location(omt, "iso_elevator_safe")
        or actor_num(actor, "bossfight_complete") == 1
end

local function spawn_danger_monsters(actor, monster_id, count, warning_text)
    local pos = creature_position(actor)
    local mg = safe_id("monster", monster_id) or safe_id("monster_group", monster_id)
    if not pos or not mg then
        return
    end
    local r = services.spawns.population(mg, pos, { count = count, min_radius = 20, max_radius = 40 })
    if r.ok and r.value and (r.value.spawned or 0) > 0 then
        services.messages.add(services.translate(warning_text), "warning")
    end
end

hooks.define({
    id = "isolation_protocol:isolation.iso_bio_vampire_restore",
    kind = "action",
    params = { actor = "character?", victim = "creature?" },
    when = function(p)
        local actor = resolve_actor(p)
        return actor_num(actor, "bionic_in_melee") == 1 and has_trait(actor, "iso_bionic_vampire")
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if actor_num(actor, "bionic_in_melee") ~= 1 or not has_trait(actor, "iso_bionic_vampire") then
            return false
        end
        local bonus_mj = 1.75
        local victim = p and p.victim or nil
        if victim then
            for _, entry in ipairs(VAMPIRE_FLAG_BONUSES) do
                local fr = services.creatures.has_flag_text(victim, entry.flag)
                if fr.ok and fr.value == true then
                    bonus_mj = bonus_mj + entry.mj
                end
            end
            for _, entry in ipairs(VAMPIRE_SPECIES_BONUSES) do
                local sg = safe_id("species", entry.species)
                if sg then
                    local sr = services.creatures.has_species(victim, sg)
                    if sr.ok and sr.value == true then
                        bonus_mj = bonus_mj + entry.mj
                    end
                end
            end
        end
        add_bionic_millijoules(actor, bonus_mj)
        return true
    end,
})

hooks.define({
    id = "isolation_protocol:isolation.iso_bio_vampire_restore_at_range",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return has_trait(resolve_actor(p), "iso_bionic_vampire")
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if not has_trait(actor, "iso_bionic_vampire") then
            return false
        end
        services.variables.set(actor, "bionic_in_melee", 0)
        return true
    end,
})

hooks.define({
    id = "isolation_protocol:isolation.iso_bio_vampire_restore_in_melee",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return has_trait(resolve_actor(p), "iso_bionic_vampire")
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if not has_trait(actor, "iso_bionic_vampire") then
            return false
        end
        services.variables.set(actor, "bionic_in_melee", 1)
        return true
    end,
})

hooks.define({
    id = "isolation_protocol:isolation.geas_monster",
    kind = "action",
    params = { avatar = "character", monster = "monster" },
    run = function(p)
        local avatar = p.avatar
        local monster = p.monster
        local avatar_pos = creature_position(avatar)
        local monster_pos = creature_position(monster)
        local dist = chebyshev_distance(monster_pos, avatar_pos)

        services.variables.set(monster, "new_distance", dist)
        if monster_pos then
            services.variables.set(monster, "monster_pos", monster_pos)
        end

        local can_see = false
        if monster_pos then
            local sr = services.characters.can_see_location(avatar, monster_pos)
            can_see = sr.ok and sr.value == true
        end

        if actor_var_exists(monster, "old_distance") and dist > actor_num(monster, "old_distance") and can_see then
            local old_r = services.variables.get_tripoint(avatar, "avatar_old_pos")
            if old_r.ok and old_r.value and old_r.value.exists and old_r.value.value then
                services.relocation.teleport_character(avatar, old_r.value.value)
            end
            services.messages.add(services.translate("You cannot flee from the abomination."), "neutral")
        else
            services.messages.add(services.translate("Oh ho!  Then come as close as you like."), "neutral")
        end

        add_effect(avatar, "iso_eff_geas_buff", 10)
        services.variables.set(monster, "old_distance", chebyshev_distance(monster_pos, creature_position(avatar)))
        return true
    end,
})

hooks.define({
    id = "isolation_protocol:isolation.iso_geas_target",
    kind = "action",
    params = { avatar = "character", monster = "monster" },
    when = function(p)
        local r = services.creatures.snapshot(p.monster)
        return ((r.ok and r.value and r.value.difficulty) or 0) >= 30
    end,
    run = function(p)
        local r = services.creatures.snapshot(p.monster)
        if ((r.ok and r.value and r.value.difficulty) or 0) < 30 then
            return false
        end
        return hooks.call("isolation_protocol:isolation.geas_monster", {
            avatar = p.avatar,
            monster = p.monster,
        })
    end,
})

hooks.define({
    id = "isolation_protocol:isolation.iso_geas",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return has_trait(resolve_actor(p), "iso_geas")
    end,
    run = function(p)
        local avatar = resolve_actor(p)
        if not has_trait(avatar, "iso_geas") then
            return false
        end
        local pos = creature_position(avatar)
        if pos then
            services.variables.set(avatar, "avatar_new_pos", pos)
            local nearby_r = services.monsters.nearby(pos, 65, nil)
            for _, monster in ipairs((nearby_r.ok and nearby_r.value) or {}) do
                hooks.call("isolation_protocol:isolation.iso_geas_target", {
                    avatar = avatar,
                    monster = monster,
                })
            end
            services.variables.set(avatar, "avatar_old_pos", pos)
        end
        return true
    end,
})

hooks.define({
    id = "isolation_protocol:isolation.iso_robolove",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local actor = resolve_actor(p)
        if not has_trait(actor, "iso_robolove") then
            if actor then
                services.variables.set(actor, DEACT_ROBOLOVE, 1)
            end
            return false
        end
        -- Probability roll stays inside action run so query callers never draw RNG.
        if not services.random.native_probability(1, 6) then
            return false
        end
        local spell_gid = safe_id("spell", "iso_robolove_charm_1")
        if spell_gid then
            services.characters.cast_spell(actor, spell_gid, { hit_self = true })
        end
        return true
    end,
})

local function apply_iso_pain_ceiling(actor)
    if not actor or has_effect(actor, "iso_thermal_pain_ceiling") then
        return false
    end
    local eg = safe_id("effect", "iso_thermal_pain_ceiling")
    if not eg then
        return false
    end
    services.effects.add(actor, eg, services.time.duration_from_turns(1), { intensity = 40, permanent = true })
    return true
end

hooks.define({
    id = "isolation_protocol:isolation.iso_apply_pain_ceiling",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return not has_effect(resolve_actor(p), "iso_thermal_pain_ceiling")
    end,
    run = function(p)
        return apply_iso_pain_ceiling(resolve_actor(p))
    end,
})

hooks.define({
    id = "isolation_protocol:isolation.iso_maintain_pain_ceiling",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        apply_iso_pain_ceiling(resolve_actor(p))
        return true
    end,
})

hooks.define({
    id = "isolation_protocol:isolation.iso_pain_ceiling",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local actor = resolve_actor(p)
        if not actor then
            return false
        end
        local br = services.needs.get_base_pain(actor)
        local base_pain = (br.ok and br.value) or 0
        if base_pain > 40 then
            services.needs.set_base_pain(actor, 40)
        end
        apply_iso_pain_ceiling(actor)
        return true
    end,
})

hooks.define({
    id = "isolation_protocol:isolation.iso_hypo_dam",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return has_trait(resolve_actor(p), "iso_hypo_o")
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if not has_trait(actor, "iso_hypo_o") then
            return false
        end
        add_effect(actor, "iso_eff_hypo_o", 2)
        return true
    end,
})

hooks.define({
    id = "isolation_protocol:isolation.iso_hypo_o",
    kind = "action",
    params = { actor = "character?", effect = "string?", bodypart = "string?" },
    when = function(p)
        local actor = resolve_actor(p)
        local eff = p and p.effect or ""
        return has_trait(actor, "iso_hypo_o") and (eff == "bandaged" or eff == "disinfected")
    end,
    run = function(p)
        local actor = resolve_actor(p)
        local eff = p and p.effect or ""
        if not (has_trait(actor, "iso_hypo_o") and (eff == "bandaged" or eff == "disinfected")) then
            return false
        end
        local bp = p and p.bodypart or ""
        services.variables.set(actor, "heal_part", bp)
        add_effect(actor, "iso_heal", 1, bp)
        return true
    end,
})

hooks.define({
    id = "isolation_protocol:isolation.iso_eldritch_damage_shield_counter",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return has_effect(resolve_actor(p), "effect_iso_eldritch_damage_shield")
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if not has_effect(actor, "effect_iso_eldritch_damage_shield") then
            return false
        end
        local hits = actor_num(actor, "iso_eldritch_damage_shield_counter") + 1
        services.variables.set(actor, "iso_eldritch_damage_shield_counter", hits)
        local sr = services.spells.effective_level(actor, "iso_eldritch_damage_shield")
        local spell_lvl = (sr.ok and sr.value ~= nil) and sr.value or -1
        if hits > ((spell_lvl / 4) + 1) then
            local eg = safe_id("effect", "effect_iso_eldritch_damage_shield")
            if eg then
                services.effects.remove(actor, eg, nil)
            end
        end
        return true
    end,
})

hooks.define({
    id = "isolation_protocol:isolation.iso_eldritch_mass_aoe_zombie_destruction_take_damage",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local actor = resolve_actor(p)
        if not has_effect(actor, "effect_iso_eldritch_mass_aoe_zombie_destruction") then
            return false
        end
        -- Probability roll stays inside action run so query callers never draw RNG.
        if not services.random.native_probability(char_pain(actor) / 2, 100) then
            return false
        end
        local eg = safe_id("effect", "effect_iso_eldritch_mass_aoe_zombie_destruction")
        if eg then
            services.effects.remove(actor, eg, nil)
        end
        return true
    end,
})

hooks.define({
    id = "isolation_protocol:isolation.iso_regen_clock",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        local pos = creature_position(resolve_actor(p))
        if not pos then
            return false
        end
        local r = services.monsters.count_nearby(pos, nil, { radius = 10, attitude = "both" })
        return ((r.ok and r.value) or 0) == 0
    end,
    run = function(p)
        local actor = resolve_actor(p)
        local pos = creature_position(actor)
        if not pos then
            return false
        end
        local nr = services.monsters.count_nearby(pos, nil, { radius = 10, attitude = "both" })
        if ((nr.ok and nr.value) or 0) ~= 0 then
            return false
        end
        for _, bp_id in ipairs(REGEN_BODY_PARTS) do
            local bp_gid = safe_id("body_part", bp_id)
            if bp_gid then
                local hr = services.characters.hp(actor, bp_gid)
                local cur_hp = (hr.ok and hr.value) or 0
                services.characters.set_hp(actor, bp_gid, math.floor(cur_hp + 2 + 0.5), true)
            end
        end
        services.needs.modify_base_pain(actor, -4)
        local bleed_gid = safe_id("effect", "bleed")
        if bleed_gid then
            services.effects.remove(actor, bleed_gid, nil)
        end
        if has_trait(actor, "iso_eldritch_sorcery") then
            local mr = services.spells.mana(actor)
            local cur_mana = (mr.ok and mr.value and mr.value.current) or 0
            services.spells.set_mana_raw(actor, math.floor(cur_mana + 25))
        end
        return true
    end,
})

hooks.define({
    id = "isolation_protocol:isolation.iso_danger_clock",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return not danger_clock_blocked(resolve_actor(p))
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if danger_clock_blocked(actor) then
            return false
        end
        services.variables.set(actor, "ISO_CURRENT_LEVEL_DANGER", actor_num(actor, "ISO_CURRENT_LEVEL_DANGER") + 1)
        services.variables.set(actor, "ISO_DANGER", actor_num(actor, "ISO_DANGER") + 1)
        return true
    end,
})

hooks.define({
    id = "isolation_protocol:isolation.iso_current_level_danger_low",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return actor_num(resolve_actor(p), "ISO_CURRENT_LEVEL_DANGER") >= 15
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if actor_num(actor, "ISO_CURRENT_LEVEL_DANGER") < 15 then
            return false
        end
        spawn_danger_monsters(actor, "mon_shadow", 10, "The lab grows unnaturally dark.")
        return true
    end,
})

hooks.define({
    id = "isolation_protocol:isolation.iso_current_level_danger_medium",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return actor_num(resolve_actor(p), "ISO_CURRENT_LEVEL_DANGER") >= 20
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if actor_num(actor, "ISO_CURRENT_LEVEL_DANGER") >= 20 then
            spawn_danger_monsters(actor, "mon_darkman", 3, "The room's shadows merge into menacing shapes.")
            return true
        else
            hooks.call("isolation_protocol:isolation.iso_current_level_danger_low", { actor = actor })
            return false
        end
    end,
})

hooks.define({
    id = "isolation_protocol:isolation.iso_danger_level_spawner",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return actor_num(resolve_actor(p), "ISO_CURRENT_LEVEL_DANGER") >= 25
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if actor_num(actor, "ISO_CURRENT_LEVEL_DANGER") >= 25 then
            spawn_danger_monsters(actor, "mon_tindalos", 2, "Hungry shadows peer at you from the darkness.")
            return true
        else
            hooks.call("isolation_protocol:isolation.iso_current_level_danger_medium", { actor = actor })
            return false
        end
    end,
})

local function event_actor(payload)
    local actors = (payload and payload.actors) or {}
    return actors.speaker or actors.avatar_id or actors.character
        or actors.attacker or actors.killer or actors.npc or services.characters.avatar()
end

ccb.runtime.handler("isolation_protocol:ev_avatar_moves", function(payload)
    hooks.call("isolation_protocol:isolation.iso_geas", { actor = event_actor(payload) })
end)
ccb.runtime.on("game:avatar_moves", "isolation_protocol:ev_avatar_moves")

ccb.runtime.handler("isolation_protocol:ev_character_gains_effect", function(payload)
    local data = (payload and payload.data) or {}
    hooks.call("isolation_protocol:isolation.iso_hypo_o", {
        actor = event_actor(payload),
        effect = type(data.effect) == "string" and data.effect or nil,
        bodypart = type(data.bodypart) == "string" and data.bodypart or nil,
    })
end)
ccb.runtime.on("game:character_gains_effect", "isolation_protocol:ev_character_gains_effect")

ccb.runtime.handler("isolation_protocol:ev_bio_vampire_kill", function(payload)
    local actors = (payload and payload.actors) or {}
    hooks.call("isolation_protocol:isolation.iso_bio_vampire_restore", {
        actor = event_actor(payload),
        victim = actors.interlocutor or actors.item or actors.victim or nil,
    })
end)
ccb.runtime.on("game:character_kills_monster", "isolation_protocol:ev_bio_vampire_kill")

ccb.runtime.handler("isolation_protocol:ev_bio_vampire_melee", function(payload)
    hooks.call("isolation_protocol:isolation.iso_bio_vampire_restore_in_melee", { actor = event_actor(payload) })
end)
ccb.runtime.on("game:character_melee_attacks_monster", "isolation_protocol:ev_bio_vampire_melee")

ccb.runtime.handler("isolation_protocol:ev_bio_vampire_range", function(payload)
    hooks.call("isolation_protocol:isolation.iso_bio_vampire_restore_at_range", { actor = event_actor(payload) })
end)
ccb.runtime.on("game:character_ranged_attacks_monster", "isolation_protocol:ev_bio_vampire_range")

ccb.runtime.handler("isolation_protocol:ev_character_takes_damage", function(payload)
    local actor = event_actor(payload)
    hooks.call("isolation_protocol:isolation.iso_pain_ceiling", { actor = actor })
    hooks.call("isolation_protocol:isolation.iso_hypo_dam", { actor = actor })
    hooks.call("isolation_protocol:isolation.iso_eldritch_damage_shield_counter", { actor = actor })
    hooks.call("isolation_protocol:isolation.iso_eldritch_mass_aoe_zombie_destruction_take_damage", { actor = actor })
end)
ccb.runtime.on("game:character_takes_damage", "isolation_protocol:ev_character_takes_damage")

hooks.every({
    id = "isolation_protocol:isolation.iso_robolove",
    scope = "character",
    avatar_only = true,
    interval = 20,
    deact_key = DEACT_ROBOLOVE,
    legacy_due_key = "__ccb_recurring_3265910892330629555",
})

hooks.every({
    id = "isolation_protocol:isolation.iso_regen_clock",
    scope = "world",
    interval = 15,
    start_key = "eoc_glob_started:ISO_REGEN_CLOCK",
    deact_key = "eoc_deact:ISO_REGEN_CLOCK",
})

hooks.every({
    id = "isolation_protocol:isolation.iso_danger_clock",
    scope = "world",
    interval = 180,
    start_key = "eoc_glob_started:ISO_DANGER_CLOCK",
    deact_key = "eoc_deact:ISO_DANGER_CLOCK",
})

hooks.every({
    id = "isolation_protocol:isolation.iso_danger_level_spawner",
    scope = "world",
    interval = 300,
    start_key = "eoc_glob_started:ISO_DANGER_LEVEL_SPAWNER",
    deact_key = "eoc_deact:ISO_DANGER_LEVEL_SPAWNER",
})

hooks.every({
    id = "isolation_protocol:isolation.iso_maintain_pain_ceiling",
    scope = "world",
    interval = 15,
    start_key = "eoc_glob_started:ISO_MAINTAIN_PAIN_CEILING",
    deact_key = "eoc_deact:ISO_MAINTAIN_PAIN_CEILING",
})
