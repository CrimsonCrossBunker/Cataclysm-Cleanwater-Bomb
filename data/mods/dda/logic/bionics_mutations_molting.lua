-- DDA chitin molting and lupine/ursine fur shedding/regrowth hooks.

local hooks = require("ccb_hooks")
local H = require("logic.shared.char_bio_helpers")

for _, spec in ipairs({
    { id = "dda:bionics_mutations.chitin2_molt_timer1", t3 = false },
    { id = "dda:bionics_mutations.chitin3_molt_timer1", t3 = true },
}) do
    local function can_m1(p)
        local a = H.resolve_actor(p)
        local t3 = H.has_trait(a, "CHITIN3") or H.has_trait(a, "CRUSTACEAN_CARAPACE")
        return H.has_trait(a, "CHITIN2")
            and (spec.t3 == t3)
            and not H.has_effect(a, "molting")
            and not H.has_effect(a, "molting_imminent")
    end
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        when = can_m1,
        run = function(p)
            if not can_m1(p) then
                return false
            end
            H.add_effect(H.resolve_actor(p), "molting", -1, nil, 1)
            return true
        end,
    })
end

for _, spec in ipairs({
    { id = "dda:bionics_mutations.chitin2_molt_timer2", req_t3 = false },
    { id = "dda:bionics_mutations.chitin3_molt_timer2", req_t3 = true },
}) do
    local function can_m2(p)
        local a = H.resolve_actor(p)
        local has_t3 = H.has_trait(a, "CHITIN3") or H.has_trait(a, "CRUSTACEAN_CARAPACE")
        if spec.req_t3 and not (H.has_trait(a, "CHITIN2") and has_t3) then
            return false
        end
        if not spec.req_t3 and has_t3 then
            return false
        end
        return H.has_effect(a, "molting") and not H.has_effect(a, "molting_imminent")
    end
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        when = can_m2,
        run = function(p)
            if not can_m2(p) then
                return false
            end
            local a = H.resolve_actor(p)
            H.add_effect(a, "molting_imminent", -1, nil, 1)
            H.remove_effect(a, "molting")
            return true
        end,
    })
end

local CHITIN_STAGE3_MSG = "Your exoskeleton locks up around you like a straitjacket, completely immobilizing you.  As you try to move, you begin to feel it painlessly rip, opening a hole through which you can slowly emerge, raw, soft, and vulnerable."

for _, spec in ipairs({
    {
        id = "dda:bionics_mutations.chitin2_molt_timer_3",
        check = function(a) return H.has_effect(a, "molting_imminent") and not H.has_effect(a, "molting") and not H.has_trait(a, "CHITIN3") and not H.has_trait(a, "CRUSTACEAN_CARAPACE") end,
        dur = 300,
        msg = "Your exoskeleton grows steadily more rigid until you can no longer move.  You strain against it for a few minutes, and it peels and cracks away in chunks like a plaster mold, revealing a soft and tender new layer beneath.",
        lose = { "CHITIN2", "CHITIN" },
        pieces = 3,
        grant = { "CHITIN_MOLTED", "CHITIN2_MOLTED" },
    },
    {
        id = "dda:bionics_mutations.chitin3_molt_timer3",
        check = function(a) return H.has_trait(a, "CHITIN2") and H.has_trait(a, "CHITIN3") and H.has_effect(a, "molting_imminent") and not H.has_effect(a, "molting") end,
        dur = 900,
        msg = CHITIN_STAGE3_MSG,
        lose = { "CHITIN3", "CHITIN2", "CHITIN" },
        pieces = 4,
        grant = { "CHITIN_MOLTED", "CHITIN2_MOLTED", "CHITIN3_MOLTED" },
    },
    {
        id = "dda:bionics_mutations.chitin_carapace_molt_timer3",
        check = function(a) return H.has_trait(a, "CHITIN2") and H.has_trait(a, "CRUSTACEAN_CARAPACE") and H.has_effect(a, "molting_imminent") and not H.has_effect(a, "molting") end,
        dur = 900,
        msg = CHITIN_STAGE3_MSG,
        lose = { "CRUSTACEAN_CARAPACE", "CHITIN2", "CHITIN" },
        pieces = 5,
        grant = { "CHITIN_MOLTED", "CHITIN2_MOLTED", "CRUSTACEAN_CARAPACE_MOLTED" },
    },
}) do
    local function can_m3(p)
        return spec.check(H.resolve_actor(p))
    end
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        when = can_m3,
        run = function(p)
            if not can_m3(p) then
                return false
            end
            local a = H.resolve_actor(p)
            H.add_effect(a, "narcosis", spec.dur)
            H.add_effect(a, "sleep", spec.dur)
            H.msg(spec.msg, "bad", a)
            for j = 1, #spec.lose do H.lose_trait(a, spec.lose[j]) end
            H.remove_effect(a, "molting_imminent")
            H.spawn_item(a, "chitin_piece", spec.pieces, false, false)
            for j = 1, #spec.grant do H.grant_trait(a, spec.grant[j]) end
            return true
        end,
    })
end

for _, spec in ipairs({
    {
        id = "dda:bionics_mutations.chitin2_molt_timer4",
        check = function(a) return H.has_trait(a, "CHITIN2_MOLTED") and not H.has_effect(a, "molting") and not H.has_effect(a, "molting_imminent") and not H.has_trait(a, "CHITIN3_MOLTED") and not H.has_trait(a, "CRUSTACEAN_CARAPACE_MOLTED") end,
        lose = { "CHITIN_MOLTED", "CHITIN2_MOLTED" },
        grant = { "CHITIN", "CHITIN2" },
    },
    {
        id = "dda:bionics_mutations.chitin3_molt_timer4",
        check = function(a) return H.has_trait(a, "CHITIN2_MOLTED") and H.has_trait(a, "CHITIN3_MOLTED") and not H.has_effect(a, "molting") and not H.has_effect(a, "molting_imminent") end,
        lose = { "CHITIN3_MOLTED", "CHITIN2_MOLTED", "CHITIN_MOLTED" },
        grant = { "CHITIN", "CHITIN2", "CHITIN3" },
    },
    {
        id = "dda:bionics_mutations.chitin_carapace_molt_timer4",
        check = function(a) return H.has_trait(a, "CHITIN2_MOLTED") and H.has_trait(a, "CRUSTACEAN_CARAPACE_MOLTED") and not H.has_effect(a, "molting") and not H.has_effect(a, "molting_imminent") end,
        lose = { "CRUSTACEAN_CARAPACE_MOLTED", "CHITIN2_MOLTED", "CHITIN_MOLTED" },
        grant = { "CHITIN", "CHITIN2", "CRUSTACEAN_CARAPACE" },
    },
}) do
    local function can_m4(p)
        return spec.check(H.resolve_actor(p))
    end
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        when = can_m4,
        run = function(p)
            if not can_m4(p) then
                return false
            end
            local a = H.resolve_actor(p)
            H.msg("Your exoskeleton has finished hardening.", "good", a)
            for j = 1, #spec.lose do H.lose_trait(a, spec.lose[j]) end
            for j = 1, #spec.grant do H.grant_trait(a, spec.grant[j]) end
            return true
        end,
    })
end

for _, spec in ipairs({
    { id = "dda:bionics_mutations.shed_summer_timer_lupine", summer = true, from = "LUPINE_FUR", to = "LUPINE_FUR_SUMMER", msg = "You've been shedding for a while, and your coat feels noticeably lighter." },
    { id = "dda:bionics_mutations.shed_summer_timer_ursine", summer = true, from = "URSINE_FUR", to = "URSINE_FUR_SUMMER", msg = "You've been shedding for a while, and your coat feels noticeably lighter." },
    { id = "dda:bionics_mutations.regrow_timer_lupine", summer = false, from = "LUPINE_FUR_SUMMER", to = "LUPINE_FUR", msg = "It looks like your coat has grown back in for the colder seasons." },
    { id = "dda:bionics_mutations.regrow_timer_ursine", summer = false, from = "URSINE_FUR_SUMMER", to = "URSINE_FUR", msg = "It looks like your coat has grown back in for the colder seasons." },
}) do
    local function can_fur(p)
        return ((H.season_id() == "summer") == spec.summer) and H.has_trait(H.resolve_actor(p), spec.from)
    end
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        when = can_fur,
        run = function(p)
            if not can_fur(p) then
                return false
            end
            local a = H.resolve_actor(p)
            H.msg(spec.msg, "good", a)
            H.lose_trait(a, spec.from)
            H.grant_trait(a, spec.to)
            return true
        end,
    })
end

local function rand_range(lo, hi)
    return function(_)
        return H.rand_int(lo, hi)
    end
end

H.register_char_recurring({
    { id = "dda:bionics_mutations.chitin2_molt_timer1", interval = rand_range(2073600, 3628800), legacy_due_key = "__ccb_recurring_16397981510598202134", deact_key = "eoc_deact:chitin2_molt_timer1" },
    { id = "dda:bionics_mutations.chitin2_molt_timer2", interval = rand_range(86400, 172800), legacy_due_key = "__ccb_recurring_11034986655417849126", deact_key = "eoc_deact:chitin2_molt_timer2" },
    { id = "dda:bionics_mutations.chitin2_molt_timer_3", interval = rand_range(3600, 10800), legacy_due_key = "__ccb_recurring_14427794069365332352", deact_key = "eoc_deact:chitin2_molt_timer_3" },
    { id = "dda:bionics_mutations.chitin2_molt_timer4", interval = rand_range(28800, 43200), legacy_due_key = "__ccb_recurring_9260289826343862666", deact_key = "eoc_deact:chitin2_molt_timer4" },
    { id = "dda:bionics_mutations.chitin3_molt_timer1", interval = rand_range(2073600, 3628800), legacy_due_key = "__ccb_recurring_2011931332146411618", deact_key = "eoc_deact:chitin3_molt_timer1" },
    { id = "dda:bionics_mutations.chitin3_molt_timer2", interval = rand_range(86400, 172800), legacy_due_key = "__ccb_recurring_3152955738910100970", deact_key = "eoc_deact:chitin3_molt_timer2" },
    { id = "dda:bionics_mutations.chitin3_molt_timer3", interval = rand_range(3600, 10800), legacy_due_key = "__ccb_recurring_7691547078494613414", deact_key = "eoc_deact:chitin3_molt_timer3" },
    { id = "dda:bionics_mutations.chitin3_molt_timer4", interval = rand_range(28800, 43200), legacy_due_key = "__ccb_recurring_8662939800731674710", deact_key = "eoc_deact:chitin3_molt_timer4" },
    { id = "dda:bionics_mutations.chitin_carapace_molt_timer3", interval = rand_range(3600, 10800), legacy_due_key = "__ccb_recurring_12204124679562956758", deact_key = "eoc_deact:chitin_carapace_molt_timer3" },
    { id = "dda:bionics_mutations.chitin_carapace_molt_timer4", interval = rand_range(28800, 43200), legacy_due_key = "__ccb_recurring_15888025510297577554", deact_key = "eoc_deact:chitin_carapace_molt_timer4" },
    { id = "dda:bionics_mutations.shed_summer_timer_lupine", interval = rand_range(86400, 604800), legacy_due_key = "__ccb_recurring_9056818277468395656", deact_key = "eoc_deact:shed_summer_timer_lupine" },
    { id = "dda:bionics_mutations.regrow_timer_lupine", interval = rand_range(432000, 1296000), legacy_due_key = "__ccb_recurring_8337207886057705602", deact_key = "eoc_deact:regrow_timer_lupine" },
    { id = "dda:bionics_mutations.shed_summer_timer_ursine", interval = rand_range(86400, 604800), legacy_due_key = "__ccb_recurring_1275410923333657778", deact_key = "eoc_deact:shed_summer_timer_ursine" },
    { id = "dda:bionics_mutations.regrow_timer_ursine", interval = rand_range(432000, 1296000), legacy_due_key = "__ccb_recurring_10297773868832545654", deact_key = "eoc_deact:regrow_timer_ursine" },
})
