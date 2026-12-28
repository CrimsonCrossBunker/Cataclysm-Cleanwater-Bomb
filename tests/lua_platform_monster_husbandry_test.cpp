#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <algorithm>
#include <cstdint>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "activities/player_activity.h"
#include "avatar.h"
#include "cata_catch.h"
#include "domains/crafting/butchery.h"
#include "domains/crafting/butchery_internal.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/item_location.h"
#include "domains/map/map.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/type_id.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "options_helpers.h"
#include "player_helpers.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_hooks.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "sim/world/world_runtime.h"

namespace
{
namespace platform = cata::lua_platform;

const efftype_id effect_pet( "pet" );
const efftype_id effect_sheared( "sheared" );
const itype_id itype_egg_chicken( "egg_chicken" );
const itype_id itype_jug_plastic( "jug_plastic" );
const itype_id itype_milk_raw( "milk_raw" );
const itype_id itype_wool_staple( "wool_staple" );
const itype_id itype_bone( "bone" );
const itype_id itype_knife_combat( "knife_combat" );
const mtype_id mon_chicken( "mon_chicken" );
const mtype_id mon_chicken_chick( "mon_chicken_chick" );
const mtype_id mon_sheep( "mon_sheep" );
const mtype_id mon_sheep_lamb( "mon_sheep_lamb" );
const skill_id skill_survival( "survival" );

struct lua_test_env {
    sol::state lua;
    std::shared_ptr<platform::runtime> owner;
    std::vector<std::shared_ptr<platform::runtime>> previous;
    bool active = false;

    lua_test_env( const std::string &mod_id )
        : previous( platform::detail::active_runtime_values() ) {
        lua.open_libraries( sol::lib::base, sol::lib::table, sol::lib::string );
        sol::table ccb = lua.create_named_table( "ccb" );
        owner = platform::make_runtime( mod_id, 1, lua );
        owner->world_runtime = &g->runtime();
        platform::install_runtime_api( owner, lua, ccb );
    }

    ~lua_test_env() {
        if( active ) {
            platform::set_active_runtimes( previous );
        }
    }

    void run_and_activate( const char *script ) {
        const auto loaded = lua.safe_script( script, sol::script_pass_on_error );
        REQUIRE( loaded.valid() );
        owner->world_is_ready = true;
        platform::set_active_runtimes( { owner } );
        active = true;
    }
};

bool has_field( const std::vector<std::string_view> &fields, const std::string_view target )
{
    return std::find( fields.begin(), fields.end(), target ) != fields.end();
}
} // namespace

TEST_CASE( "lua_platform_husbandry_hook_specs", "[lua][platform][husbandry]" )
{
    const auto *death = platform::find_script_hook_spec( "on_mon_death" );
    REQUIRE( death != nullptr );
    CHECK( death->mode == platform::script_hook_mode::observe );
    CHECK( has_field( death->payload_fields, "corpse" ) );
    CHECK( has_field( death->payload_fields, "monster_vars" ) );

    const auto *milk = platform::find_script_hook_spec( "on_monster_milk" );
    REQUIRE( milk != nullptr );
    CHECK( milk->mode == platform::script_hook_mode::observe );
    CHECK( has_field( milk->payload_fields, "amount" ) );
    CHECK( has_field( milk->payload_fields, "remaining" ) );

    const auto *refill = platform::find_script_hook_spec( "on_monster_refill_udders" );
    REQUIRE( refill != nullptr );
    CHECK( refill->mode == platform::script_hook_mode::intercept );
    CHECK( has_field( refill->result_fields, "amount" ) );
    CHECK( has_field( refill->result_fields, "cooldown_turns" ) );

    const auto *shear = platform::find_script_hook_spec( "on_monster_shear" );
    REQUIRE( shear != nullptr );
    CHECK( shear->mode == platform::script_hook_mode::intercept );
    CHECK( has_field( shear->result_fields, "drops" ) );
    CHECK( has_field( shear->result_fields, "cooldown_turns" ) );

    const auto *butcher = platform::find_script_hook_spec( "on_butchery_harvest" );
    REQUIRE( butcher != nullptr );
    CHECK( butcher->mode == platform::script_hook_mode::intercept );
    CHECK( has_field( butcher->result_fields, "products" ) );

    const auto *before_rep = platform::find_script_hook_spec( "on_monster_before_reproduce" );
    REQUIRE( before_rep != nullptr );
    CHECK( before_rep->mode == platform::script_hook_mode::intercept );
    CHECK( has_field( before_rep->result_fields, "allow" ) );
    CHECK( has_field( before_rep->result_fields, "count" ) );
    CHECK( has_field( before_rep->result_fields, "next_interval_turns" ) );

    const auto *after_rep = platform::find_script_hook_spec( "on_monster_reproduce" );
    REQUIRE( after_rep != nullptr );
    CHECK( after_rep->mode == platform::script_hook_mode::observe );
    CHECK( has_field( after_rep->payload_fields, "offspring" ) );
    CHECK( has_field( after_rep->payload_fields, "eggs" ) );

    const auto *hatch = platform::find_script_hook_spec( "on_egg_hatch" );
    REQUIRE( hatch != nullptr );
    CHECK( hatch->mode == platform::script_hook_mode::observe );
    CHECK( has_field( hatch->payload_fields, "egg" ) );
    CHECK( has_field( hatch->payload_fields, "offspring" ) );
}

TEST_CASE( "lua_platform_husbandry_ammo_refill_and_milk_hook", "[lua][platform][husbandry]" )
{
    clear_avatar();
    clear_map_without_vision();
    clear_creatures();
    avatar &player = get_avatar();
    monster &sheep = spawn_test_monster( mon_sheep.str(), player.pos_bub() + tripoint::north );
    sheep.ammo[itype_milk_raw] = 5;

    lua_test_env env( "husbandry-milk-test" );
    bool allow_refill = true;
    int milk_hook_calls = 0;
    int milked_amount = 0;
    int milked_remaining = -1;
    env.lua.set_function( "t_allow_refill", [&]() {
        return allow_refill;
    } );
    env.lua.set_function( "t_on_milk", [&]( const int amt, const int rem ) {
        ++milk_hook_calls;
        milked_amount = amt;
        milked_remaining = rem;
    } );
    env.run_and_activate( R"lua(
ccb.runtime.handler("refill_h", function(p)
    local ammo_res = ccb.services.monsters.get_ammo(p.monster, p.item)
    assert(ammo_res.ok and ammo_res.value.exists)
    if not t_allow_refill() then
        return { allow = false }
    end
    return { amount = 12, cooldown_turns = 100 }
end, 1)
ccb.runtime.hook("on_monster_refill_udders", "refill_h")

ccb.runtime.handler("milk_h", function(p)
    assert(p.item.value == "milk_raw")
    t_on_milk(p.amount, p.remaining)
end, 1)
ccb.runtime.hook("on_monster_milk", "milk_h")

ccb.runtime.handler("ammo_api_h", function(p)
    local set_res = ccb.services.monsters.set_ammo(p.monster, ccb.services.types.id("item", "milk_raw"), 3)
    assert(set_res.ok and set_res.value.after == 3)
    local all_res = ccb.services.monsters.get_all_ammo(p.monster)
    assert(all_res.ok and all_res.value["milk_raw"] == 3)
end, 1)
ccb.runtime.hook("on_monster_do_turn", "ammo_api_h")
)lua" );

    platform::dispatch_native_hook( "on_monster_do_turn", { { "monster", static_cast<const Creature *>( &sheep ) } } );
    CHECK( sheep.ammo[itype_milk_raw] == 3 );

    calendar::turn += 200_turns;
    allow_refill = false;
    sheep.refill_udders();
    CHECK( sheep.ammo[itype_milk_raw] == 3 );

    allow_refill = true;
    sheep.refill_udders();
    CHECK( sheep.ammo[itype_milk_raw] == 12 );

    sheep.ammo[itype_milk_raw] = 4;
    item jug( itype_jug_plastic );
    REQUIRE( player.wield( jug ) );
    item_location jug_loc = player.get_wielded_item();
    REQUIRE( jug_loc );
    liquid_dest_opt dest;
    dest.dest_opt = LD_ITEM;
    dest.item_loc = jug_loc;
    player_activity act;
    milk_activity_actor actor( 4 * 3000, 3000, sheep.pos_abs(), dest, false );
    actor.finish( act, player );

    CHECK( milk_hook_calls == 1 );
    CHECK( milked_amount == 4 );
    CHECK( milked_remaining == 0 );
}

TEST_CASE( "lua_platform_husbandry_shear_hook", "[lua][platform][husbandry]" )
{
    clear_avatar();
    clear_map_without_vision();
    clear_creatures();
    avatar &player = get_avatar();
    map &here = get_map();
    monster &sheep = spawn_test_monster( mon_sheep.str(), player.pos_bub() + tripoint::north );

    lua_test_env env( "husbandry-shear-test" );
    bool allow_shear = true;
    env.lua.set_function( "t_allow_shear", [&]() {
        return allow_shear;
    } );
    env.run_and_activate( R"lua(
ccb.runtime.handler("shear_h", function(p)
    if not t_allow_shear() then
        return { allow = false }
    end
    return {
        drops = {
            { item = "wool_staple", amount = 7 },
            { item = "bone", amount = 1 },
        },
        cooldown_turns = 500,
    }
end, 1)
ccb.runtime.hook("on_monster_shear", "shear_h")
)lua" );

    player_activity act;
    shearing_activity_actor actor( sheep.pos_bub(), false );

    allow_shear = false;
    actor.finish( act, player );
    CHECK_FALSE( sheep.has_effect( effect_sheared ) );
    CHECK( here.i_at( player.pos_bub() ).empty() );

    allow_shear = true;
    actor.finish( act, player );
    CHECK( sheep.has_effect( effect_sheared ) );
    int wool_count = 0;
    int bone_count = 0;
    for( const item &it : here.i_at( player.pos_bub() ) ) {
        if( it.typeId() == itype_wool_staple ) {
            wool_count += it.count_by_charges() ? it.charges : 1;
        } else if( it.typeId() == itype_bone ) {
            bone_count += it.count_by_charges() ? it.charges : 1;
        }
    }
    CHECK( wool_count == 7 );
    CHECK( bone_count == 1 );
}

TEST_CASE( "lua_platform_husbandry_death_corpse_and_butchery_hook", "[lua][platform][husbandry]" )
{
    clear_avatar();
    clear_map_without_vision();
    clear_creatures();
    avatar &player = get_avatar();
    map &here = get_map();
    item knife( itype_knife_combat );
    REQUIRE( player.wield( knife ) );
    player.set_skill_level( skill_survival, 6 );

    lua_test_env env( "husbandry-butcher-test" );
    bool saw_corpse = false;
    bool suppress_products = false;
    env.lua.set_function( "t_saw_corpse", [&]( const bool v ) {
        saw_corpse = v;
    } );
    env.lua.set_function( "t_suppress_products", [&]() {
        return suppress_products;
    } );
    env.run_and_activate( R"lua(
ccb.runtime.handler("death_h", function(p)
    if p.corpse ~= nil and p.monster_vars["gene_grade"] == "prime" then
        local wr = ccb.services.items.set_var(p.corpse, "corpse_grade", "prime")
        assert(wr.ok)
        t_saw_corpse(true)
    end
end, 1)
ccb.runtime.hook("on_mon_death", "death_h")

ccb.runtime.handler("butcher_h", function(p)
    if t_suppress_products() then
        return { allow = false }
    end
    local gv = ccb.services.items.get_var(p.corpse, "corpse_grade")
    if gv.ok and gv.value.kind == "string" and gv.value.value == "prime" then
        return {
            products = {
                { item = "wool_staple", amount = 5 },
            },
        }
    end
end, 1)
ccb.runtime.hook("on_butchery_harvest", "butcher_h")
)lua" );

    const tripoint_bub_ms sheep_pos = player.pos_bub() + tripoint::north;
    monster &sheep = spawn_test_monster( mon_sheep.str(), sheep_pos );
    sheep.set_value( "gene_grade", std::string( "prime" ) );
    sheep.die( &here, nullptr );
    REQUIRE( saw_corpse );

    item_location corpse;
    for( item &it : here.i_at( sheep_pos ) ) {
        if( it.is_corpse() ) {
            corpse = item_location( map_cursor( here, sheep_pos ), &it );
            break;
        }
    }
    REQUIRE( corpse );

    butchery_data bt( corpse, butcher_type::QUICK );
    bt.time_to_butcher = 1_seconds;
    std::vector<butchery_product> products;
    REQUIRE( butchery_detail::collect_butchery_products( bt, player, products ).value_or( false ) );
    REQUIRE( products.size() == 1 );
    CHECK( products[0].value.typeId() == itype_wool_staple );
    CHECK( products[0].value.charges == 5 );

    suppress_products = true;
    products.clear();
    REQUIRE( butchery_detail::collect_butchery_products( bt, player, products ).value_or( false ) );
    CHECK( products.empty() );
}

TEST_CASE( "lua_platform_husbandry_make_pet_and_upgrade_apis", "[lua][platform][husbandry]" )
{
    clear_avatar();
    clear_map_without_vision();
    clear_creatures();
    avatar &player = get_avatar();
    monster &chick = spawn_test_monster( mon_chicken_chick.str(), player.pos_bub() + tripoint::east );
    monster &sheep = spawn_test_monster( mon_sheep.str(), player.pos_bub() + tripoint::south );
    chick.set_value( "bloodline", std::string( "fast" ) );

    lua_test_env env( "husbandry-pet-upgrade-test" );
    int tamed = 0;
    bool pet_without_actor = false;
    env.lua.set_function( "t_tamed", [&]() {
        ++tamed;
    } );
    env.lua.set_function( "t_pet_without_actor", [&]() {
        return pet_without_actor;
    } );
    env.run_and_activate( R"lua(
ccb.runtime.handler("tame_h", function(p)
    t_tamed()
end, 1)
ccb.runtime.hook("on_monster_tame", "tame_h")

ccb.runtime.handler("api_h", function(p)
    if t_pet_without_actor() then
        local pet_res = ccb.services.monsters.make_pet(p.monster)
        assert(pet_res.ok and pet_res.value.friendly and pet_res.value.pet and not pet_res.value.tracked)
        return
    end
    local pet_res = ccb.services.monsters.make_pet(p.monster, ccb.services.creatures.avatar())
    assert(pet_res.ok and pet_res.value.friendly and pet_res.value.pet and pet_res.value.tracked)
    local st = ccb.services.monsters.get_upgrade_state(p.monster)
    assert(st.ok and st.value.upgrades)
    local abs_res = ccb.services.monsters.set_upgrade_time(p.monster, st.value.current_day + 5)
    assert(abs_res.ok and abs_res.value.after == st.value.current_day + 5)
    local set_res = ccb.services.monsters.set_upgrade_in_days(p.monster, 0)
    assert(set_res.ok)
    local up_res = ccb.services.monsters.try_upgrade(p.monster, true)
    assert(up_res.ok and up_res.value.upgraded and up_res.value.after_type.value == "mon_chicken")
end, 1)
ccb.runtime.hook("on_monster_do_turn", "api_h")
)lua" );

    platform::dispatch_native_hook( "on_monster_do_turn", { { "monster", static_cast<const Creature *>( &chick ) } } );
    CHECK( tamed == 1 );
    CHECK( chick.friendly == -1 );
    CHECK( chick.has_effect( effect_pet ) );
    CHECK( chick.type->id == mon_chicken );
    CHECK( chick.get_reproduces() );
    REQUIRE( chick.get_baby_timer().has_value() );
    CHECK( chick.get_value( "bloodline" ).str() == "fast" );

    pet_without_actor = true;
    platform::dispatch_native_hook( "on_monster_do_turn", { { "monster", static_cast<const Creature *>( &sheep ) } } );
    CHECK( sheep.friendly == -1 );
    CHECK( sheep.has_effect( effect_pet ) );
}

TEST_CASE( "lua_platform_husbandry_reproduce_and_egg_hatch_hooks", "[lua][platform][husbandry]" )
{
    clear_avatar();
    clear_map_without_vision();
    clear_creatures();
    avatar &player = get_avatar();
    map &here = get_map();
    monster &sheep = spawn_test_monster( mon_sheep.str(), player.pos_bub() + tripoint::north );
    sheep.set_value( "coat_gene", std::string( "merino" ) );
    sheep.set_baby_timer( calendar::turn - 1_turns );
    monster &chicken = spawn_test_monster( mon_chicken.str(), player.pos_bub() + tripoint::east );
    chicken.set_baby_timer( calendar::turn - 1_turns );

    lua_test_env env( "husbandry-repro-hatch-test" );
    int repro_count = 2;
    int reproduced_offspring = 0;
    int laid_eggs = 0;
    int hatched_chicks = 0;
    env.lua.set_function( "t_repro_count", [&]() {
        return repro_count;
    } );
    env.lua.set_function( "t_reproduced", [&]( const int count ) {
        reproduced_offspring += count;
    } );
    env.lua.set_function( "t_laid_eggs", [&]( const int count ) {
        laid_eggs += count;
    } );
    env.lua.set_function( "t_hatched", [&]( const int count ) {
        hatched_chicks += count;
    } );
    env.run_and_activate( R"lua(
ccb.runtime.handler("before_rep_h", function(p)
    local rep = ccb.services.monsters.get_reproduction(p.monster)
    assert(rep.ok and rep.value.reproduces)
    local clr = ccb.services.monsters.set_baby_timer(p.monster, nil)
    assert(clr.ok and clr.value.cleared)
    local rst = ccb.services.monsters.set_baby_timer(p.monster, p.due_time)
    assert(rst.ok and not rst.value.cleared)
    local sr = ccb.services.monsters.set_reproduces(p.monster, true)
    assert(sr.ok and sr.value.after)
    return { allow = true, count = t_repro_count(), next_interval_turns = 1234 }
end, 1)
ccb.runtime.hook("on_monster_before_reproduce", "before_rep_h")

ccb.runtime.handler("after_rep_h", function(p)
    if #p.offspring > 0 then
        local gene = ccb.services.variables.get_string(p.monster, "coat_gene")
        assert(gene.ok and gene.value.exists and gene.value.value == "merino")
        for i = 1, #p.offspring do
            local wr = ccb.services.variables.set(p.offspring[i], "coat_gene", gene.value.value)
            assert(wr.ok)
        end
        t_reproduced(#p.offspring)
    end
    if #p.eggs > 0 then
        local wr = ccb.services.items.set_var(p.eggs[1], "laid_gene", "silkie")
        assert(wr.ok)
        t_laid_eggs(#p.eggs)
    end
end, 1)
ccb.runtime.hook("on_monster_reproduce", "after_rep_h")

ccb.runtime.handler("hatch_h", function(p)
    local gv = ccb.services.items.get_var(p.egg, "egg_gene")
    assert(gv.ok and gv.value.kind == "string" and gv.value.value == "golden")
    for i = 1, #p.offspring do
        local wr = ccb.services.variables.set(p.offspring[i], "egg_gene", gv.value.value)
        assert(wr.ok)
    end
    t_hatched(#p.offspring)
end, 1)
ccb.runtime.hook("on_egg_hatch", "hatch_h")
)lua" );

    const time_point old_due = *sheep.get_baby_timer();
    sheep.try_reproduce();
    CHECK( reproduced_offspring == 2 );
    CHECK( *sheep.get_baby_timer() == old_due + 1234_turns );
    int inherited_lambs = 0;
    for( monster &m : get_creature_tracker().all_monsters() ) {
        if( m.type->id == mon_sheep_lamb && m.get_value( "coat_gene" ).str() == "merino" ) {
            ++inherited_lambs;
        }
    }
    CHECK( inherited_lambs == 2 );

    repro_count = 1;
    chicken.try_reproduce();
    CHECK( laid_eggs == 1 );
    bool found_silkie_egg = false;
    for( const item &it : here.i_at( chicken.pos_bub() ) ) {
        if( it.typeId() == itype_egg_chicken && it.get_var( "laid_gene" ) == "silkie" ) {
            found_silkie_egg = true;
            break;
        }
    }
    CHECK( found_silkie_egg );

    item egg( itype_egg_chicken );
    egg.set_var( "egg_gene", "golden" );
    const tripoint_bub_ms hatch_pos = player.pos_bub() + tripoint( -5, 5, 0 );
    REQUIRE( get_creature_tracker().creature_at( hatch_pos ) == nullptr );
    for( int attempt = 0; attempt < 32 && hatched_chicks == 0; ++attempt ) {
        ccb::domains::maps::rotten_item_spawn( here, egg, hatch_pos );
    }
    CHECK( hatched_chicks >= 1 );
    int golden_chicks = 0;
    for( monster &m : get_creature_tracker().all_monsters() ) {
        if( m.type->id == mon_chicken_chick && m.get_value( "egg_gene" ).str() == "golden" ) {
            ++golden_chicks;
        }
    }
    CHECK( golden_chicks >= 1 );
}

TEST_CASE( "upgraded_juvenile_reproduces_in_session_and_heals_legacy_save",
           "[lua][platform][husbandry]" )
{
    clear_avatar();
    clear_map_without_vision();
    clear_creatures();
    const restore_on_out_of_scope restore_turn( calendar::turn );
    calendar::turn = calendar::turn_zero + 60_days;
    avatar &player = get_avatar();
    map &here = get_map();

    monster &chick = spawn_test_monster( mon_chicken_chick.str(),
                                         player.pos_bub() + tripoint::east );
    REQUIRE_FALSE( chick.get_reproduces() );
    REQUIRE_FALSE( chick.get_baby_timer().has_value() );

    chick.allow_upgrade();
    chick.try_upgrade( false );
    REQUIRE( chick.type->id == mon_chicken );
    CHECK( chick.get_reproduces() );
    REQUIRE( chick.get_baby_timer().has_value() );
    CHECK( *chick.get_baby_timer() == calendar::turn + 2_days );

    lua_test_env env( "husbandry-upgraded-in-session-repro" );
    env.run_and_activate( R"lua(
ccb.runtime.handler("force_lay_h", function()
    return { allow = true, count = 1 }
end, 1)
ccb.runtime.hook("on_monster_before_reproduce", "force_lay_h")
)lua" );

    calendar::turn += 2_days;
    chick.try_reproduce();
    bool laid_in_same_session = false;
    for( const item &it : here.i_at( chick.pos_bub() ) ) {
        if( it.typeId() == itype_egg_chicken ) {
            laid_in_same_session = true;
            break;
        }
    }
    CHECK( laid_in_same_session );

    override_option fast_eggs( "EGG_LAYING_SPEED", "2.0" );
    chick.clear_baby_timer();
    std::ostringstream saved;
    JsonOut jsout( saved );
    chick.serialize( jsout );

    monster reloaded;
    reloaded.bind_world( &g->runtime() );
    JsonValue jsin = json_loader::from_string( saved.str() );
    reloaded.deserialize( jsin.get_object() );
    CHECK( reloaded.get_reproduces() );
    REQUIRE( reloaded.get_baby_timer().has_value() );
    CHECK( *reloaded.get_baby_timer() == calendar::turn + 1_days );
}

#endif // CATA_ENABLE_LUA_PLATFORM
