#include "mon_internal.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/monster_weather_dormancy.h"
#include "domains/game/world_ops.h"
#include "domains/map/map.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/options.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/world/world_runtime.h"

namespace
{

// Limit the number of iterations for next upgrade_time calculations.
// This also sets the percentage of monsters that will never upgrade.
// The rough formula is 2^(-x), e.g. for x = 5 it's 0.03125 (~ 3%).
constexpr int UPGRADE_MAX_ITERS = 5;

map &target_map( const Creature &who )
{
    cata_assert( who.world() != nullptr && who.world()->active_map_context() != nullptr );
    return who.world()->current_map();
}

void spawn_multi_upgrade_pack( monster &self, map &here,
                               const std::vector<MonsterGroupResult> &res )
{
    ccb::sim::WorldRuntime *const rt = self.world() != nullptr ? self.world() : here.world();
    cata_assert( rt != nullptr );
    for( const MonsterGroupResult &mgr : res ) {
        if( !mgr.id ) {
            continue;
        }
        for( int i = 0; i < mgr.pack_size; i++ ) {
            tripoint_bub_ms spawn_pos;
            if( ccb::domains::game::find_nearby_spawn_point( *rt, self.pos_bub(), mgr.id, 1,
                    *self.type->upgrade_multi_range, spawn_pos, false, false ) ) {
                monster *spawned = ccb::domains::game::place_critter_at( *rt, mgr.id, spawn_pos );
                if( spawned ) {
                    spawned->friendly = self.friendly;
                    ccb::domains::creatures::inherit_weather_exposure( *spawned, self );
                }
            }
        }
    }
}

bool try_group_upgrade( monster &self, map &here )
{
    mtype_id new_type;
    if( self.type->upgrade_multi_range ) {
        bool ret_default = false;
        std::vector<MonsterGroupResult> res = MonsterGroupManager::GetResultFromGroup(
                self.type->upgrade_group, nullptr, nullptr, false, &ret_default, false, here.world() );
        if( !res.empty() && !ret_default ) {
            // Set the type to poly the current monster (preserves inventory)
            new_type = res.front().id;
            res.front().pack_size--;
            spawn_multi_upgrade_pack( self, here, res );
        }
    } else {
        new_type = MonsterGroupManager::GetRandomMonsterFromGroup( self.type->upgrade_group, here.world() );
    }
    if( new_type.is_empty() ) {
        return true;
    }
    if( new_type ) {
        self.poly( new_type );
        return true;
    }
    // "upgrading" to mon_null
    if( self.type->upgrade_null_despawn ) {
        const ccb::sim::WorldRuntime *const rt = self.world() != nullptr ? self.world() : here.world();
        if( rt != nullptr && rt->creatures() != nullptr ) {
            rt->creatures()->remove( self );
        }
    } else {
        self.die( &here, nullptr );
    }
    return false;
}

bool dispatch_monster_upgraded_hook( monster &self, map &here,
                                     const mtype_id &from_type,
                                     const bool was_age_grow )
{
    const ccb::sim::WorldRuntime *const rt =
        self.world() != nullptr ? self.world() : here.world();
    ccb::sim::scripting::IDomainScriptPort &script_port =
        ccb::sim::scripting::domain_script_port( rt );
    if( !script_port.has_native_hook( "on_monster_upgraded" ) ) {
        return true;
    }
    const safe_reference<Creature> self_ref = self.get_safe_reference();
    const safe_reference<map> context = here.get_context_reference();
    const bool was_present = rt != nullptr && rt->creatures() != nullptr &&
                             rt->creatures()->is_present( &self );
    const ccb::sim::scripting::DomainCallbackArgs payload = {
        { "monster", static_cast<const Creature *>( &self ) },
        { "from_type", ccb::sim::scripting::DomainCallbackId { "monster", from_type.str() } },
        { "to_type", ccb::sim::scripting::DomainCallbackId { "monster", self.type->id.str() } },
        { "position", ccb::sim::scripting::DomainCallbackPoint( "abs_ms", self.pos_abs() ) },
        { "reason", std::string( was_age_grow ? "age_grow" : "half_life" ) }
    };
    script_port.dispatch_native_hook( "on_monster_upgraded", payload );
    if( !self_ref || context.get() != &here ) {
        return false;
    }
    if( was_present && ( rt == nullptr || rt->creatures() == nullptr ||
                         !rt->creatures()->is_present( &self ) ) ) {
        return false;
    }
    return !self.is_dead();
}

} // namespace

bool monster::can_upgrade() const
{
    return upgrades &&
           options_manager::get_option<float>( ( world() != nullptr ? world()->options() : nullptr ),
                   "EVOLUTION_INVERSE_MULTIPLIER" ) > 0.0;
}

// For master special attack.
void monster::hasten_upgrade()
{
    if( !can_upgrade() || upgrade_time < 1 ) {
        return;
    }

    const int scaled_half_life = type->half_life * options_manager::get_option<float>(
                                     ( world() != nullptr ? world()->options() : nullptr ),
                                     "EVOLUTION_INVERSE_MULTIPLIER" );
    upgrade_time -= ccb::sim::random::range( world(),  1, scaled_half_life );
    if( upgrade_time < 0 ) {
        upgrade_time = 0;
    }
}

bool monster::get_upgrades() const
{
    return upgrades;
}

void monster::set_upgrades( const bool value )
{
    upgrades = value;
}

int monster::get_upgrade_time() const
{
    return upgrade_time;
}

void monster::set_upgrade_time( const int day )
{
    upgrade_time = day;
}

// Sets time to upgrade to 0.
void monster::allow_upgrade()
{
    upgrade_time = 0;
}

// This will disable upgrades in case max iters have been reached.
// Checking for return value of -1 is necessary.
int monster::next_upgrade_time()
{
    if( type->age_grow > 0 ) {
        return type->age_grow;
    }
    const int scaled_half_life = type->half_life * options_manager::get_option<float>(
                                     ( world() != nullptr ? world()->options() : nullptr ),
                                     "EVOLUTION_INVERSE_MULTIPLIER" );
    int day = 1; // 1 day of guaranteed evolve time
    for( int i = 0; i < UPGRADE_MAX_ITERS; i++ ) {
        if( ccb::sim::random::chance( world(),  2 ) ) {
            day += ccb::sim::random::range( world(),  0, scaled_half_life );
            return day;
        } else {
            day += scaled_half_life;
        }
    }
    // didn't manage to upgrade, shouldn't ever then
    upgrades = false;
    return -1;
}

void monster::try_upgrade( bool pin_time )
{
    map &here = target_map( *this );

    if( !can_upgrade() ) {
        return;
    }

    const int current_day = to_days<int>( calendar::now( world() ) - calendar::turn_zero );
    //This should only occur when a monster is created or upgraded to a new form
    if( upgrade_time < 0 ) {
        upgrade_time = next_upgrade_time();
        if( upgrade_time < 0 ) {
            return;
        }
        if( pin_time || type->age_grow > 0 ) {
            // offset by today, always true for growing creatures
            upgrade_time += current_day;
        } else {
            // offset by starting season
            // TODO: revisit this and make it simpler
            upgrade_time += to_days<int>(
                                calendar::start_of_cataclysm_for( world() ) - calendar::turn_zero );
        }
    }

    // Here we iterate until we either are before upgrade_time or can't upgrade any more.
    // This is so that late into game new monsters can 'catch up' with all that half-life
    // upgrades they'd get if we were simulating whole world.
    while( true ) {
        if( upgrade_time > current_day ) {
            // not yet
            return;
        }

        const mtype_id from_type = type->id;
        const bool was_age_grow = type->age_grow > 0;
        if( type->upgrade_into ) {
            //If we upgrade into a blacklisted monster, treat it as though we are non-upgradeable
            if( MonsterGroupManager::monster_is_blacklisted( type->upgrade_into ) ) {
                return;
            }
            poly( type->upgrade_into );
        } else if( !try_group_upgrade( *this, here ) ) {
            return;
        }

        if( type->id != from_type &&
            !dispatch_monster_upgraded_hook( *this, here, from_type, was_age_grow ) ) {
            return;
        }

        if( !upgrades ) {
            // upgraded into a non-upgradeable monster
            return;
        }

        const int next_upgrade = next_upgrade_time();
        if( next_upgrade < 0 ) {
            // hit never_upgrade
            return;
        }
        upgrade_time += next_upgrade;
    }
}
