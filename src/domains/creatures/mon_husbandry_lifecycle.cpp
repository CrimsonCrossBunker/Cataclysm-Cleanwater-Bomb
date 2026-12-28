#include "mon_internal.h"
#include "domains/creatures/monster.h"
#include "domains/game/init.h"
#include "domains/map/map.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/options.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_sim_ops.h"

namespace
{

const itype_id itype_milk( "milk" );
const itype_id itype_milk_raw( "milk_raw" );

map &target_map( const Creature &who )
{
    cata_assert( who.world() != nullptr && who.world()->active_map_context() != nullptr );
    return who.world()->current_map();
}

bool lays_eggs( const mtype &type )
{
    return !type.baby_type.baby_egg.is_null() || !type.baby_type.baby_egg_group.is_null();
}

float reproduction_speed( const mtype &type, const ccb::sim::WorldRuntime *world )
{
    const options_manager *const opts = ( world != nullptr && world->options() != nullptr ) ?
                                        world->options() : DynamicDataLoader::get_instance().options();
    return options_manager::get_option<float>( opts,
            lays_eggs( type ) ? "EGG_LAYING_SPEED" : "LIVE_BIRTH_SPEED" );
}

time_duration reproduction_interval( const mtype &type, const ccb::sim::WorldRuntime *world )
{
    const time_duration base_interval = *type.baby_timer;
    const float speed = reproduction_speed( type, world );
    if( speed <= 0.0f ) {
        return base_interval;
    }
    return std::max( 1_turns, base_interval / speed );
}

std::string_view reproduction_season_name( const season_type season )
{
    switch( season ) {
        case SPRING:
            return "spring";
        case SUMMER:
            return "summer";
        case AUTUMN:
            return "autumn";
        case WINTER:
            return "winter";
        case NUM_SEASONS:
            break;
    }
    return "spring";
}

bool reproduction_season_matches(
    const mtype &type, const season_type baby_season, const bool season_spawn )
{
    if( !season_spawn ) {
        return true;
    }
    for( const std::string &elem : type.baby_flags ) {
        if( ( baby_season == SUMMER && elem == "SUMMER" ) ||
            ( baby_season == WINTER && elem == "WINTER" ) ||
            ( baby_season == SPRING && elem == "SPRING" ) ||
            ( baby_season == AUTUMN && elem == "AUTUMN" ) ) {
            return true;
        }
    }
    return false;
}

void spawn_reproduce_monsters(
    monster &parent, map &here, const mtype_id &baby_id, const int count,
    const bool has_after, std::vector<const Creature *> &spawned_offspring )
{
    if( !has_after || parent.world() == nullptr || parent.world()->sim_ops() == nullptr ) {
        here.add_spawn( baby_id, count, parent.pos_bub(), parent.friendly );
        return;
    }
    const ccb::protocol::world_coord origin{
        parent.pos_bub().x(), parent.pos_bub().y(), parent.pos_bub().z()
    };
    for( int i = 0; i < count; ++i ) {
        monster *placed = parent.world()->sim_ops()->place_critter_around(
                              baby_id.str(), origin, 3 );
        if( placed != nullptr ) {
            if( parent.friendly != 0 ) {
                placed->make_pet();
            }
            spawned_offspring.push_back( placed );
        } else {
            here.add_spawn( baby_id, 1, parent.pos_bub(), parent.friendly );
        }
    }
}

bool spawn_reproduce_cycle(
    monster &parent, map &here, const time_point &cycle_due, int spawn_cnt,
    const bool has_after, ccb::sim::scripting::IDomainScriptPort &script_port )
{
    std::vector<const Creature *> spawned_offspring;
    std::vector<const item *> spawned_eggs;
    const auto record_egg = [&]( item & placed_egg ) {
        if( std::find( spawned_eggs.begin(), spawned_eggs.end(), &placed_egg ) ==
            spawned_eggs.end() ) {
            spawned_eggs.push_back( &placed_egg );
        }
    };
    if( !parent.type->baby_type.baby_monster.is_null() ) {
        spawn_reproduce_monsters(
            parent, here, parent.type->baby_type.baby_monster, spawn_cnt,
            has_after, spawned_offspring );
    }
    if( !parent.type->baby_type.baby_monster_group.is_null() ) {
        std::vector<MonsterGroupResult> babies = MonsterGroupManager::GetResultFromGroup(
                    parent.type->baby_type.baby_monster_group, &spawn_cnt,
                    nullptr, false, nullptr, true, here.world() );
        for( const MonsterGroupResult &mgr : babies ) {
            spawn_reproduce_monsters(
                parent, here, mgr.id, std::max( 1, spawn_cnt * mgr.pack_size ),
                has_after, spawned_offspring );
        }
    }
    if( !parent.type->baby_type.baby_egg.is_null() ) {
        const item egg( parent.type->baby_type.baby_egg, cycle_due );
        for( int i = 0; i < spawn_cnt; i++ ) {
            item &placed_egg = here.add_item_or_charges( parent.pos_bub(), egg, true );
            if( has_after ) {
                record_egg( placed_egg );
            }
        }
    }
    if( !parent.type->baby_type.baby_egg_group.is_null() ) {
        std::vector<item> eggs = item_group::items_from( parent.type->baby_type.baby_egg_group,
                                 here.world() );
        if( !has_after ) {
            here.spawn_items( parent.pos_bub(), eggs );
        } else {
            for( const item &egg_item : eggs ) {
                record_egg( here.add_item_or_charges( parent.pos_bub(), egg_item, true ) );
            }
        }
    }
    if( !has_after || ( spawned_offspring.empty() && spawned_eggs.empty() ) ) {
        return true;
    }
    const safe_reference<Creature> self_ref = parent.get_safe_reference();
    const safe_reference<map> map_ref = here.get_context_reference();
    script_port.dispatch_monster_reproduce(
        parent, spawned_offspring, spawned_eggs,
        ccb::sim::scripting::to_domain_point3( parent.pos_abs() ),
        to_turns<std::int64_t>( cycle_due - calendar::turn_zero ) );
    return self_ref && !parent.is_dead() && map_ref.get() == &here;
}

} // namespace

bool monster::get_reproduces() const
{
    return reproduces;
}

void monster::set_reproduces( const bool value )
{
    reproduces = value;
}

void monster::set_baby_timer( const time_point &time )
{
    baby_timer.emplace( time );
}

void monster::clear_baby_timer()
{
    baby_timer.reset();
}

void monster::init_baby_timer_if_unset()
{
    if( !baby_timer.has_value() && type != nullptr && type->baby_timer ) {
        baby_timer.emplace( calendar::now( world() ) + reproduction_interval( *type, world() ) );
    }
}

const std::optional<time_point> &monster::get_baby_timer() const
{
    return baby_timer;
}

void monster::try_reproduce()
{
    if( !reproduces || !type->baby_timer ) {
        return;
    }
    if( reproduction_speed( *type, world() ) <= 0.0f ) {
        baby_timer.emplace( calendar::now( world() ) + *type->baby_timer );
        return;
    }
    bool season_spawn = false;
    const bool female = ccb::sim::random::chance( world(), 2 );
    for( const std::string &elem : type->baby_flags ) {
        if( elem == "SUMMER" || elem == "WINTER" || elem == "SPRING" || elem == "AUTUMN" ) {
            season_spawn = true;
        }
    }
    map &here = target_map( *this );
    ccb::sim::scripting::IDomainScriptPort &script_port =
        ccb::sim::scripting::domain_script_port( world() );
    const bool has_before = script_port.has_native_hook( "on_monster_before_reproduce" );
    const bool has_after = script_port.has_native_hook( "on_monster_reproduce" );
    // add a decreasing chance of additional spawns when "catching up" an existing animal.
    int chance = -1;
    while( baby_timer.has_value() && *baby_timer <= calendar::now( world() ) ) {
        const time_point cycle_due = *baby_timer;
        const season_type baby_season = season_of_year( here.world(), cycle_due );
        const bool season_match = reproduction_season_matches( *type, baby_season, season_spawn );
        chance += 2;
        const bool native_will_spawn =
            season_match && female && ccb::sim::random::chance( here.world(), chance );
        int spawn_cnt = ccb::sim::random::range( here.world(), 1, std::max( 1, type->baby_count ) );
        int next_interval_turns = std::max( 1, to_turns<int>( reproduction_interval( *type, world() ) ) );
        bool will_spawn = native_will_spawn;
        if( has_before ) {
            const safe_reference<Creature> self_ref = get_safe_reference();
            const safe_reference<map> map_ref = here.get_context_reference();
            const ccb::sim::scripting::MonsterBeforeReproducePlan plan =
                script_port.dispatch_monster_before_reproduce(
                    *this, to_turns<std::int64_t>( cycle_due - calendar::turn_zero ),
                    reproduction_season_name( baby_season ), season_match,
                    native_will_spawn, spawn_cnt, next_interval_turns );
            if( !self_ref || is_dead() || map_ref.get() != &here ) {
                return;
            }
            will_spawn = plan.will_spawn;
            spawn_cnt = plan.count;
            next_interval_turns = std::max( 1, plan.next_interval_turns );
        }
        *baby_timer = cycle_due + time_duration::from_turns( next_interval_turns );
        if( will_spawn && spawn_cnt > 0 &&
            !spawn_reproduce_cycle( *this, here, cycle_due, spawn_cnt, has_after, script_port ) ) {
            return;
        }
    }
}

void monster::refill_udders()
{
    if( type->starting_ammo.empty() ) {
        debugmsg( "monster %s has no starting ammo to refill udders", get_name() );
        return;
    }
    const itype_id milk_id = type->starting_ammo.begin()->first;
    const int default_amount = type->starting_ammo.begin()->second;
    if( ammo.empty() ) {
        // legacy animals got empty ammo map, fill them up now if needed.
        ammo[milk_id] = default_amount;
    }
    auto current_milk = ammo.find( itype_milk_raw );
    if( current_milk == ammo.end() ) {
        auto old_milk = ammo.find( itype_milk );
        if( old_milk != ammo.end() ) {
            // take this opportunity to update milk udders to raw_milk
            ammo[itype_milk_raw] = old_milk->second;
            // Erase old key-value from map
            ammo.erase( old_milk );
            current_milk = ammo.find( itype_milk_raw );
        }
    }
    if( current_milk == ammo.end() ) {
        current_milk = ammo.find( milk_id );
    }
    if( current_milk == ammo.end() ) {
        current_milk = ammo.emplace( milk_id, 0 ).first;
    }
    const itype_id active_milk_id = current_milk->first;
    int target_amount = default_amount;
    int cooldown_turns = to_turns<int>( 1_days );
    bool allowed = true;
    bool cooldown_overridden = false;
    ccb::sim::scripting::IDomainScriptPort &script_port =
        ccb::sim::scripting::domain_script_port( world() );
    if( script_port.has_native_hook( "on_monster_refill_udders" ) ) {
        const safe_reference<Creature> self_ref = get_safe_reference();
        const ccb::sim::scripting::MonsterRefillUddersPlan plan =
            script_port.dispatch_monster_refill_udders(
                *this, active_milk_id.str(), current_milk->second,
                default_amount, cooldown_turns );
        if( !self_ref || is_dead() ) {
            return;
        }
        allowed = plan.allowed;
        target_amount = std::max( 0, plan.amount );
        cooldown_turns = std::max( 0, plan.cooldown_turns );
        cooldown_overridden = plan.cooldown_overridden;
        current_milk = ammo.find( active_milk_id );
        if( current_milk == ammo.end() ) {
            current_milk = ammo.emplace( active_milk_id, 0 ).first;
        }
    }
    if( !allowed || current_milk->second >= target_amount ) {
        return;
    }
    const time_duration elapsed = calendar::now( world() ) - udder_timer;
    const bool ready = cooldown_overridden ?
                       ( elapsed >= time_duration::from_turns( cooldown_turns ) ) :
                       ( elapsed > 1_days );
    if( ready ) {
        current_milk->second = target_amount;
        udder_timer = calendar::now( world() );
    }
}

void monster::try_biosignature()
{
    if( is_hallucination() || !biosignatures || !type->biosig_timer ) {
        return;
    }

    if( !biosig_timer || *biosig_timer == calendar::before_time_starts ) {
        biosig_timer.emplace( calendar::now( world() ) + *type->biosig_timer );
    }
    map &here = target_map( *this );
    int counter = 0;
    while( true ) {
        // don't catch up too much, otherwise on some scenarios,
        // we could have years worth of poop just deposited on the floor.
        if( *biosig_timer > calendar::now( world() ) || counter > 50 ) {
            return;
        }
        here.add_item_or_charges( pos_bub(), item( type->biosig_item, *biosig_timer, 1 ), true );
        *biosig_timer += *type->biosig_timer;
        counter += 1;
    }
}
