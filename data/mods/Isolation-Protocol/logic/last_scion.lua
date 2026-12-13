local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services

local DEACT_RECORD_MANA = "eoc_deact:EOC_ISO_RECORD_MANA_FOR_LAST_SCION"
local DEACT_STORE_LEVELS = "eoc_deact:EOC_ISO_LAST_SCION_STORE_SPELL_LEVELS_RECURRING"

local GUN_SKILL_CRITERIA = {
    "pistol",
    "rifle",
    "shotgun",
    "smg",
    "launcher",
    "gun",
}

local STORED_SPELLS = {
    "iso_eldritch_stun_blind_deaf",
    "iso_eldritch_summon_hindering_darkness",
    "iso_eldritch_blink",
    "iso_eldritch_damage_shield",
    "iso_eldritch_line_biting_acid",
    "iso_eldritch_cone_lightning",
    "iso_eldritch_cold_damage_over_time",
    "iso_eldritch_cold_damage_blast",
    "iso_eldritch_summon_shadows",
    "iso_eldritch_invisibile_and_intangible",
    "iso_eldritch_cure_poison_disease_gas",
    "iso_eldritch_polymorph",
    "iso_eldritch_destroy_nether",
    "iso_eldritch_imprisonment",
    "iso_eldritch_mass_aoe_zombie_destruction",
}

local GUN_ABSORPTION_RULES = {
    { ammo = "9mm",     skill = "pistol", spell = "iso_eldritch_stun_blind_deaf",            name = "Inescapable Tesseract of Thought" },
    { ammo = "9mm",     skill = "smg",    spell = "iso_eldritch_summon_hindering_darkness",    name = "The Crawling Tendrils of Utternight" },
    { ammo = "9mm",     skill = "rifle",  spell = "iso_eldritch_stun_blind_deaf",            name = "Inescapable Tesseract of Thought" },
    { ammo = "22",      skill = "pistol", spell = "iso_eldritch_blink",                      name = "The Transportations of Immenar" },
    { ammo = "22",      skill = "rifle",  spell = "iso_eldritch_damage_shield",              name = "Impenetrable Coruscating Scales of Vishkan" },
    { ammo = "223",     skill = nil,      spell = "iso_eldritch_line_biting_acid",           name = "The Thousandfold Maws of the Black Goat" },
    { ammo = "45",      skill = nil,      spell = "iso_eldritch_cone_lightning",             name = "Stormtenders' Fulminating Fury" },
    { ammo = "380",     skill = nil,      spell = "iso_eldritch_cold_damage_over_time",      name = "Ebon Bands of Ynthyr" },
    { ammo = "762",     skill = nil,      spell = "iso_eldritch_cold_damage_blast",          name = "The Frozen Heart of R'shothai" },
    { ammo = "308",     skill = nil,      spell = "iso_eldritch_invisibile_and_intangible",  name = "The Umbral Transfiguration" },
    { ammo = "44",      skill = nil,      spell = "iso_eldritch_cure_poison_disease_gas",    name = "To Walk Amidst the Fens" },
    { ammo = "3006",    skill = nil,      spell = "iso_eldritch_polymorph",                  name = "Tsath's Horrific Metamorphosis" },
    { ammo = "45colt",  skill = nil,      spell = "iso_eldritch_destroy_nether",             name = "Thricefold Abjuration of the Outside" },
    { ammo = "762R",    skill = nil,      spell = "iso_eldritch_imprisonment",               name = "The Adamantine Gaol of Emthys" },
    { ammo = "270win",  skill = nil,      spell = "iso_eldritch_summon_shadows",             name = "The Adamantine Gaol of Emthys" },
    { ammo = "40x46mm", skill = nil,      spell = "iso_eldritch_mass_aoe_zombie_destruction", name = "The Most Excellent Obliteration of Blasphemies" },
}

local SPELL_SLOTS = {
    {
        index = 1,
        hotkey = "1",
        min_slots = 0,
        hook = "isolation_protocol:last_scion.choose_slot_1",
        can_hook = "isolation_protocol:last_scion.choose_slot_1.can",
        name_key = "last_scion_spell_name_slot_one",
        id_key = "last_scion_spell_id_slot_one",
        choice_label = "Add <global_val:new_last_scion_spell_name> to Slot 1: <u_val:last_scion_spell_name_slot_one>",
        name_debug = "Spell name for slot 1 is <u_val:last_scion_spell_name_slot_one>",
        id_debug = "Spell id for slot 1 is <u_val:last_scion_spell_id_slot_one>",
    },
    {
        index = 2,
        hotkey = "2",
        min_slots = 0,
        hook = "isolation_protocol:last_scion.choose_slot_2",
        can_hook = "isolation_protocol:last_scion.choose_slot_2.can",
        name_key = "last_scion_spell_name_slot_two",
        id_key = "last_scion_spell_id_slot_two",
        choice_label = "Add <global_val:new_last_scion_spell_name> to Slot 2: <u_val:last_scion_spell_name_slot_two>",
        name_debug = "Spell name for slot 2 is <u_val:last_scion_spell_name_slot_two>",
        id_debug = "Spell id for slot 2 is <u_val:last_scion_spell_id_slot_two>",
    },
    {
        index = 3,
        hotkey = "3",
        min_slots = 3,
        hook = "isolation_protocol:last_scion.choose_slot_3",
        can_hook = "isolation_protocol:last_scion.choose_slot_3.can",
        name_key = "last_scion_spell_name_slot_three",
        id_key = "last_scion_spell_id_slot_three",
        choice_label = "Add <global_val:new_last_scion_spell_name> to Slot 3: <u_val:last_scion_spell_name_slot_three>",
        name_debug = "Spell name for slot 3 is <u_val:last_scion_spell_name_slot_three>",
        id_debug = "Spell id for slot 3 is <u_val:last_scion_spell_id_slot_three>",
    },
    {
        index = 4,
        hotkey = "4",
        min_slots = 4,
        hook = "isolation_protocol:last_scion.choose_slot_4",
        can_hook = "isolation_protocol:last_scion.choose_slot_4.can",
        name_key = "last_scion_spell_name_slot_four",
        id_key = "last_scion_spell_id_slot_four",
        choice_label = "Add <global_val:new_last_scion_spell_name> to Slot 4: <u_val:last_scion_spell_name_slot_four>",
        name_debug = "Spell name for slot 4 is <u_val:last_scion_spell_name_slot_four>",
        id_debug = "Spell id for slot 4 is <u_val:last_scion_spell_id_slot_four>",
    },
    {
        index = 5,
        hotkey = "5",
        min_slots = 5,
        hook = "isolation_protocol:last_scion.choose_slot_5",
        can_hook = "isolation_protocol:last_scion.choose_slot_5.can",
        name_key = "last_scion_spell_name_slot_five",
        id_key = "last_scion_spell_id_slot_five",
        choice_label = "Add <global_val:new_last_scion_spell_name> to Slot 5: <u_val:last_scion_spell_name_slot_five>",
        name_debug = "Spell name for slot 5 is <u_val:last_scion_spell_name_slot_five>",
        id_debug = "Spell id for slot 5 is <u_val:last_scion_spell_id_slot_five>",
    },
    {
        index = 6,
        hotkey = "6",
        min_slots = 6,
        hook = "isolation_protocol:last_scion.choose_slot_6",
        can_hook = "isolation_protocol:last_scion.choose_slot_6.can",
        name_key = "last_scion_spell_name_slot_six",
        id_key = "last_scion_spell_id_slot_six",
        choice_label = "Add <global_val:new_last_scion_spell_name> to Slot 6: <u_val:last_scion_spell_name_slot_six>",
        name_debug = "Spell name for slot 6 is <u_val:last_scion_spell_name_slot_six>",
        id_debug = "Spell id for slot 6 is <u_val:last_scion_spell_id_slot_six>",
    },
}

local function safe_id(kind, name)
    local ok, gid = pcall(services.types.id, kind, name)
    if ok then
        return gid
    end
    return nil
end

local function resolve_actor(p)
    return (p and p.actor) or services.characters.avatar()
end

local function global_num(key)
    local r = services.variables.get_global_number(key)
    if r.ok and r.value and r.value.exists and r.value.value ~= nil then
        return r.value.value
    end
    return 0
end

local function global_str(key)
    local r = services.variables.get_global_string(key)
    if r.ok and r.value and r.value.exists and r.value.value ~= nil then
        return r.value.value
    end
    return ""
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

local function actor_str(actor, key)
    if not actor then
        return ""
    end
    local r = services.variables.get_string(actor, key)
    if r.ok and r.value and r.value.exists and r.value.value ~= nil then
        return r.value.value
    end
    return ""
end

local function has_trait(actor, trait_id)
    if not actor then
        return false
    end
    local r = services.mutations.has_id_text(actor, trait_id)
    return r.ok and r.value == true
end

local function has_flag(actor, flag_id)
    if not actor then
        return false
    end
    local gid = safe_id("json_flag", flag_id)
    if not gid then
        return false
    end
    local r = services.characters.has_flag(actor, gid)
    return r.ok and r.value == true
end

local function has_effect(actor, eff_id, bp_id)
    if not actor then
        return false
    end
    local eg = safe_id("effect", eff_id)
    if not eg then
        return false
    end
    local bpg = bp_id and safe_id("body_part", bp_id) or nil
    local r = services.effects.has(actor, eg, bpg)
    return r.ok and r.value == true
end

local function effect_intensity(actor, eff_id, bp_id)
    if not actor then
        return -1
    end
    local eg = safe_id("effect", eff_id)
    local bpg = safe_id("body_part", bp_id)
    if not eg or not bpg then
        return -1
    end
    local r = services.effects.exact_intensity(actor, eg, bpg)
    return (r.ok and r.value) or -1
end

local function spell_level(actor, spell_id)
    if not actor then
        return -1
    end
    local r = services.spells.effective_level(actor, spell_id)
    if not r.ok or r.value == nil then
        return -1
    end
    return r.value
end

local function wielded_matches(actor, kind, id)
    if not actor then
        return false
    end
    local gid = safe_id(kind, id)
    if not gid then
        return false
    end
    local r = services.inventory.wielded_matches(actor, gid)
    return r.ok and r.value == true
end

local function wielding_any_gun(actor)
    for _, skill_id in ipairs(GUN_SKILL_CRITERIA) do
        if wielded_matches(actor, "skill", skill_id) then
            return true
        end
    end
    return false
end

local function expand_for_actor(text, actor)
    local tr = services.translate(text)
    local r = services.text.expand_for(tr, actor, nil, nil, nil, actor == nil)
    if r.ok and type(r.value) == "string" then
        return r.value
    end
    return tr
end

local function set_slot_spell(actor, spell_id, level)
    if not actor or spell_id == "" then
        return
    end
    local gid = safe_id("spell", spell_id)
    if gid then
        services.spells.set_level(actor, gid, level)
    end
end

local function slot_is_unlocked(slot)
    if slot.min_slots <= 0 then
        return true
    end
    return global_num("last_scion_number_of_spell_slots") >= slot.min_slots
end

local function apply_spell_slot(actor, slot)
    if not actor or not slot_is_unlocked(slot) then
        return false
    end
    services.variables.set(actor, slot.name_key, global_str("new_last_scion_spell_name"))
    services.messages.add(expand_for_actor(slot.name_debug, actor), "debug")

    local prev_spell_id = actor_str(actor, slot.id_key)
    set_slot_spell(actor, prev_spell_id, -1)

    services.variables.set(actor, slot.id_key, global_str("new_last_scion_spell_id"))
    services.messages.add(expand_for_actor(slot.id_debug, actor), "debug")

    local new_spell_id = actor_str(actor, slot.id_key)
    set_slot_spell(actor, new_spell_id, math.floor(global_num("new_last_scion_spell_level")))
    return true
end

local function store_all_spell_levels(actor)
    if not has_trait(actor, "iso_eldritch_sorcery") then
        return false
    end
    for _, spell_id in ipairs(STORED_SPELLS) do
        local lvl = spell_level(actor, spell_id)
        if lvl > 0 then
            services.variables.set(actor, spell_id .. "_stored_level", lvl)
        end
    end
    return true
end

local function adjust_sorcery_casting(actor, property, amount)
    local school_gid = safe_id("mutation", "iso_eldritch_sorcery")
    if actor and school_gid then
        services.spells.adjust_casting(actor, property, amount, { school = school_gid })
    end
end

for _, slot in ipairs(SPELL_SLOTS) do
    hooks.define({
        id = slot.can_hook,
        kind = "query",
        params = { actor = "character?" },
        run = function(_)
            return slot_is_unlocked(slot)
        end,
    })

    hooks.define({
        id = slot.hook,
        kind = "action",
        params = { actor = "character?" },
        when = function(_)
            return slot_is_unlocked(slot)
        end,
        run = function(p)
            return apply_spell_slot(resolve_actor(p), slot)
        end,
    })
end

hooks.define({
    id = "isolation_protocol:last_scion.spell_gaining_choose_slot",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local actor = resolve_actor(p)
        local choices = {}
        local slot_by_id = {}
        for _, slot in ipairs(SPELL_SLOTS) do
            if hooks.query(slot.can_hook, { actor = actor }) then
                local key = tostring(slot.index)
                choices[#choices + 1] = {
                    id = key,
                    label = expand_for_actor(slot.choice_label, actor),
                    enabled = true,
                    hotkey = slot.hotkey,
                }
                slot_by_id[key] = slot
            end
        end
        if #choices > 0 then
            local res = services.interaction.choose(choices, {
                title = services.translate("Select an option"),
                allow_cancel = false,
            })
            if res and res.accepted and res.id and slot_by_id[res.id] then
                hooks.call(slot_by_id[res.id].hook, { actor = actor })
            end
        end
        return true
    end,
})

local function wielded_entry(actor)
    if not actor then
        return nil
    end
    local page_r = services.items.page({
        kind = "character",
        character = actor,
        slot = "wielded",
    }, { recursive = false })
    local items = page_r.ok and page_r.value and page_r.value.items or nil
    return items and items[1] or nil
end

local function find_item_entry(actor, target_uid)
    for _, slot in ipairs({ "wielded", "worn", "inventory" }) do
        local continuation = nil
        repeat
            local page_r = services.items.page({
                kind = "character",
                character = actor,
                slot = slot,
            }, { page_size = 256, recursive = true }, continuation)
            local value = page_r.ok and page_r.value or nil
            for _, entry in ipairs((value and value.items) or {}) do
                if entry.uid == target_uid then
                    return entry
                end
            end
            continuation = value and (value.continuation or value.next) or nil
        until not continuation
    end
    return nil
end

hooks.define({
    id = "isolation_protocol:last_scion.destroy_gun",
    kind = "action",
    params = { actor = "character", item = "item?" },
    run = function(p)
        local wielded = wielded_entry(p.actor)
        if not p.item then
            if not (wielded and wielded.snapshot and wielded.snapshot.id) then
                return false
            end
            local prev_uid = wielded.snapshot.uid
            local res = services.inventory.consume(p.actor, wielded.snapshot.id, 1, 0)
            local after = wielded_entry(p.actor)
            return res.ok == true and not (after and after.snapshot and after.snapshot.uid == prev_uid)
        end

        local contains_r = services.inventory.contains(p.actor, p.item)
        local snap_r = services.items.snapshot(p.item)
        if not (contains_r.ok and contains_r.value == true and snap_r.ok and snap_r.value and snap_r.value.id) then
            return false
        end
        local snap = snap_r.value

        -- Character::use_amount consumes inventory_.weapon before worn/inventory.
        if wielded and wielded.snapshot and wielded.snapshot.uid == snap.uid then
            local res = services.inventory.consume(p.actor, snap.id, 1, 0)
            local after = wielded_entry(p.actor)
            return res.ok == true and not (after and after.snapshot and after.snapshot.uid == snap.uid)
        end

        -- Move a non-wielded exact target instance into the wielded slot first so
        -- consume() cannot hit a different copy of the same item type.
        local entry = find_item_entry(p.actor, snap.uid)
        if not entry then
            return false
        end
        local inv_holder = { kind = "character", character = p.actor, slot = "inventory" }
        local target_handle = entry.handle
        local src_holder = entry.holder
        if src_holder.kind == "container_pocket" then
            local tr_r = services.items.transfer(target_handle, src_holder, inv_holder)
            if not (tr_r.ok and tr_r.value and tr_r.value.accepted) then
                return false
            end
            target_handle = tr_r.value.handle
            src_holder = inv_holder
        end
        local wield_r = services.equipment.wield(p.actor, target_handle, src_holder, inv_holder)
        if not (wield_r.ok and wield_r.value and wield_r.value.accepted) then
            return false
        end
        local res = services.inventory.consume(p.actor, snap.id, 1, 0)
        local after = wielded_entry(p.actor)
        local removed = res.ok == true and not (after and after.snapshot and after.snapshot.uid == snap.uid)
        local displaced = wield_r.value.displaced
        if displaced and displaced[1] and displaced[1].handle then
            services.equipment.wield(p.actor, displaced[1].handle, inv_holder, inv_holder)
        end
        return removed
    end,
})

hooks.define({
    id = "isolation_protocol:last_scion.remove_gun",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return has_trait(resolve_actor(p), "iso_eldritch_sorcery")
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if not has_trait(actor, "iso_eldritch_sorcery") then
            return false
        end
        local wielded = wielded_entry(actor)
        if not (wielded and wielded.handle) then
            return false
        end
        return hooks.call("isolation_protocol:last_scion.destroy_gun", {
            actor = actor,
            item = wielded.handle,
        })
    end,
})

hooks.define({
    id = "isolation_protocol:last_scion.spell_gaining_when_pick_up_gun",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        local actor = resolve_actor(p)
        return wielding_any_gun(actor) and has_trait(actor, "iso_eldritch_sorcery")
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if not (wielding_any_gun(actor) and has_trait(actor, "iso_eldritch_sorcery")) then
            return false
        end
        for _, rule in ipairs(GUN_ABSORPTION_RULES) do
            if wielded_matches(actor, "ammunition", rule.ammo)
                and (not rule.skill or wielded_matches(actor, "skill", rule.skill))
                and spell_level(actor, rule.spell) == -1
            then
                services.variables.set_global("new_last_scion_spell_id", rule.spell)
                services.variables.set_global("new_last_scion_spell_name", rule.name)
                services.variables.set_global("new_last_scion_spell_level", actor_num(actor, rule.spell .. "_stored_level"))
                hooks.call("isolation_protocol:last_scion.spell_gaining_choose_slot", { actor = actor })
            end
        end
        hooks.schedule(0, "isolation_protocol:last_scion.remove_gun", { actor = actor }, actor and {
            scope = "character",
            actor = actor,
        } or nil)
        return true
    end,
})

hooks.define({
    id = "isolation_protocol:last_scion.store_spell_levels",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return has_trait(resolve_actor(p), "iso_eldritch_sorcery")
    end,
    run = function(p)
        return store_all_spell_levels(resolve_actor(p))
    end,
})

hooks.define({
    id = "isolation_protocol:last_scion.store_spell_levels_recurring",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return has_trait(resolve_actor(p), "iso_eldritch_sorcery")
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if not has_trait(actor, "iso_eldritch_sorcery") then
            if actor then
                services.variables.set(actor, DEACT_STORE_LEVELS, 1)
            end
            return false
        end
        return store_all_spell_levels(actor)
    end,
})

hooks.define({
    id = "isolation_protocol:last_scion.record_mana",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return has_trait(resolve_actor(p), "iso_eldritch_sorcery")
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if not has_trait(actor, "iso_eldritch_sorcery") then
            if actor then
                services.variables.set(actor, DEACT_RECORD_MANA, 1)
            end
            return false
        end
        local mr = services.spells.mana(actor)
        local cur = (mr.ok and mr.value and mr.value.current) or 0
        local max = (mr.ok and mr.value and mr.value.maximum) or 0
        local pct = (max == 0) and 0 or (cur * 100.0 / max)
        services.variables.set(actor, "last_scion_mana", cur)
        services.variables.set(actor, "last_scion_max_mana", max)
        services.variables.set(actor, "last_scion_max_percent", pct)
        return true
    end,
})

local function somatic_grab_penalty(actor, right_part, left_part, divisor)
    local grabbed = has_effect(actor, "grabbed", right_part) or has_effect(actor, "grabbed", left_part)
    if not grabbed or has_flag(actor, "SUBTLE_SPELL") then
        return false
    end
    local intensity = effect_intensity(actor, "grabbed", left_part) + effect_intensity(actor, "grabbed", right_part)
    adjust_sorcery_casting(actor, "difficulty", intensity / divisor)
    return true
end

hooks.define({
    id = "isolation_protocol:last_scion.grabbed_arms_somatic",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        local actor = resolve_actor(p)
        return (has_effect(actor, "grabbed", "arm_r") or has_effect(actor, "grabbed", "arm_l"))
            and not has_flag(actor, "SUBTLE_SPELL")
    end,
    run = function(p)
        return somatic_grab_penalty(resolve_actor(p), "arm_r", "arm_l", 10)
    end,
})

hooks.define({
    id = "isolation_protocol:last_scion.grabbed_hands_somatic",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        local actor = resolve_actor(p)
        return (has_effect(actor, "grabbed", "hand_r") or has_effect(actor, "grabbed", "hand_l"))
            and not has_flag(actor, "SUBTLE_SPELL")
    end,
    run = function(p)
        return somatic_grab_penalty(resolve_actor(p), "hand_r", "hand_l", 5)
    end,
})

hooks.define({
    id = "isolation_protocol:last_scion.not_wielding_staff",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return not wielded_matches(resolve_actor(p), "json_flag", "MAGIC_FOCUS")
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if wielded_matches(actor, "json_flag", "MAGIC_FOCUS") then
            return false
        end
        adjust_sorcery_casting(actor, "cost", 0.5)
        adjust_sorcery_casting(actor, "casting_time", 1)
        return true
    end,
})

ccb.runtime.handler("isolation_protocol:last_scion_wields_item", function(payload)
    local actors = (payload and payload.actors) or {}
    local actor = actors.speaker or actors.avatar_id or actors.character
        or actors.attacker or actors.killer or actors.npc or services.characters.avatar()
    hooks.call("isolation_protocol:last_scion.spell_gaining_when_pick_up_gun", { actor = actor })
end)
ccb.runtime.on("game:character_wields_item", "isolation_protocol:last_scion_wields_item")

ccb.runtime.handler("isolation_protocol:last_scion_opens_spellbook", function(payload)
    local actors = (payload and payload.actors) or {}
    local actor = actors.speaker or actors.avatar_id or actors.character
        or actors.attacker or actors.killer or actors.npc or services.characters.avatar()
    hooks.call("isolation_protocol:last_scion.grabbed_arms_somatic", { actor = actor })
    hooks.call("isolation_protocol:last_scion.grabbed_hands_somatic", { actor = actor })
    hooks.call("isolation_protocol:last_scion.not_wielding_staff", { actor = actor })
end)
ccb.runtime.on("game:opens_spellbook", "isolation_protocol:last_scion_opens_spellbook")

hooks.every({
    id = "isolation_protocol:last_scion.record_mana",
    scope = "character",
    avatar_only = true,
    interval = 1,
    deact_key = DEACT_RECORD_MANA,
    legacy_due_key = "__ccb_recurring_2390011002458415009",
})

hooks.every({
    id = "isolation_protocol:last_scion.store_spell_levels_recurring",
    scope = "character",
    avatar_only = true,
    interval = 60,
    deact_key = DEACT_STORE_LEVELS,
    legacy_due_key = "__ccb_recurring_342088944299730041",
})
