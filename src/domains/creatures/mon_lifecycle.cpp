#include "mon_internal.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/char_movement_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/game/init.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/world/world_runtime.h"

#include "domains/systems/options.h"
#include "domains/systems/rng.h"
#include "domains/creatures/monster_weather_dormancy.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/creatures/monster.h"
namespace
{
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
                    ccb::domains::creatures::inherit_weather_exposure( *spawned,  self );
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

void recover_morale_and_anger_on_load( monster &self, const time_duration &dt )
{
    if( self.morale != self.type->morale ) {
        int dt_left_m = to_turns<int>( dt );
        if( std::abs( self.morale - self.type->morale ) > 15 ) {
            const int adjust_by_m = std::min( dt_left_m / 4,
                                              std::abs( self.morale - self.type->morale ) - 15 );
            dt_left_m -= adjust_by_m * 4;
            self.morale += self.morale < self.type->morale ? adjust_by_m : -adjust_by_m;
        }
        if( self.morale < self.type->morale ) {
            self.morale += std::min( static_cast<int>( std::ceil( dt_left_m / 8.0 ) ),
                                     std::abs( self.morale - self.type->morale ) );
        } else {
            self.morale -= std::min( dt_left_m / 8, std::abs( self.morale - self.type->morale ) );
        }
    }
    if( self.anger != self.type->agro ) {
        int dt_left_a = to_turns<int>( dt );
        if( std::abs( self.anger - self.type->agro ) > 15 ) {
            const int adjust_by_a = std::min( dt_left_a / 4,
                                              std::abs( self.anger - self.type->agro ) - 15 );
            dt_left_a -= adjust_by_a * 4;
            self.anger += self.anger < self.type->agro ? adjust_by_a : -adjust_by_a;
        }
        if( self.anger > self.type->agro ) {
            self.anger -= std::min( static_cast<int>( std::ceil( dt_left_a / 8.0 ) ),
                                    std::abs( self.anger - self.type->agro ) );
        } else {
            self.anger += std::min( dt_left_a / 8, std::abs( self.anger - self.type->agro ) );
        }
        if( self.aggro_character && !self.type->aggro_character &&
            !ccb::sim::random::ratio( self.world(), self.anger, 100 ) ) {
            add_msg_debug( debugmode::DF_MONSTER, "%s's character aggro reset", self.name() );
            self.aggro_character = false;
        }
    }
}
} // namespace

static const anatomy_id anatomy_default_anatomy( "default_anatomy" );
static const efftype_id effect_has_bag( "has_bag" );
static const efftype_id effect_leashed( "leashed" );
static const efftype_id effect_monster_armor( "monster_armor" );
static const efftype_id effect_monster_saddled( "monster_saddled" );
static const efftype_id effect_onfire( "onfire" );
static const efftype_id effect_ridden( "ridden" );
static const itype_id itype_milk( "milk" );
static const itype_id itype_milk_raw( "milk_raw" );
static const material_id material_flesh( "flesh" );
static const material_id material_iflesh( "iflesh" );
static const material_id material_veggy( "veggy" );

// Limit the number of iterations for next upgrade_time calculations.
// This also sets the percentage of monsters that will never upgrade.
// The rough formula is 2^(-x), e.g. for x = 5 it's 0.03125 (~ 3%).
static constexpr int UPGRADE_MAX_ITERS = 5;

static bool lays_eggs( const mtype &type )
{
    return !type.baby_type.baby_egg.is_null() || !type.baby_type.baby_egg_group.is_null();
}

static float reproduction_speed( const mtype &type, const ccb::sim::WorldRuntime *world )
{
    const options_manager *const opts = ( world != nullptr && world->options() != nullptr ) ?
                                        world->options() : DynamicDataLoader::get_instance().options();
    return options_manager::get_option<float>( opts,
            lays_eggs( type ) ? "EGG_LAYING_SPEED" : "LIVE_BIRTH_SPEED" );
}

static time_duration reproduction_interval( const mtype &type, const ccb::sim::WorldRuntime *world )
{
    const time_duration base_interval = *type.baby_timer;
    const float speed = reproduction_speed( type, world );
    if( speed <= 0.0f ) {
        return base_interval;
    }
    return std::max( 1_turns, base_interval / speed );
}

monster::monster() : uid_( 0 ), type( nullptr )
{
    unset_dest();
    moves = 0;
    faction = mfaction_id( 0 );
    last_updated = calendar::turn_zero;
    biosig_timer = calendar::before_time_starts;
    udder_timer = calendar::now( world() );
    set_anatomy( anatomy_default_anatomy );
    set_body();
}

monster::monster( const mtype_id &id ) : monster()
{
    type = &id.obj();
    moves = type->speed;
    Creature::set_speed_base( type->speed );
    hp = type->hp;
    const ccb::sim::WorldRuntime *const rt = world();
    dialogue d( talker::create( this ),
                ( rt != nullptr && rt->primary_character() != nullptr ) ?
                talker::create( rt->primary_character() ) : nullptr );
    d.bind_world( world() );
    for( const auto &sa : type->special_attacks ) {
        mon_special_attack &entry = special_attacks[sa.first];
        entry.cooldown = ccb::sim::random::range( world(),  0, sa.second->cooldown.evaluate( d ) );
    }
    anger = type->agro;
    morale = type->morale;
    faction = type->default_faction;
    upgrades = type->upgrades && ( type->half_life || type->age_grow );
    reproduces = type->reproduces && type->baby_timer && !monster::has_flag( mon_flag_NO_BREED );
    if( reproduces && type->baby_timer ) {
        baby_timer.emplace( calendar::now( world() ) + reproduction_interval( *type, world() ) );
    }
    biosignatures = type->biosignatures;
    if( monster::has_flag( mon_flag_AQUATIC ) ) {
        fish_population = dice( world(),  1, 20 );
    }
    if( monster::has_flag( mon_flag_RIDEABLE_MECH ) ) {
        itype_id mech_bat = itype_id( type->mech_battery );
        const itype &type = *item::find_type( mech_bat );
        int max_charge = type.magazine->capacity;
        item mech_bat_item = item( mech_bat, calendar::turn_zero );
        ccb::domains::items::bind_item_world( mech_bat_item, world() );
        map *const here = ( world() != nullptr && world()->active_map_context() != nullptr )
                          ? &world()->current_map()
                          : nullptr;
        ccb::domains::items::ammo_consume( mech_bat_item, ccb::sim::random::range( world(), 0,
                max_charge ), here, tripoint_bub_ms::zero, nullptr );
        battery_item = cata::make_value<item>( mech_bat_item );
    }
    if( monster::has_flag( mon_flag_PET_MOUNTABLE ) ) {
        if( !type->mount_items.tied.is_empty() ) {
            itype_id tied_item_id = itype_id( type->mount_items.tied );
            item tied_item_item = item( tied_item_id, calendar::turn_zero );
            add_effect( effect_leashed, 1_turns, true );
            tied_item = cata::make_value<item>( tied_item_item );
        }
        if( !type->mount_items.tack.is_empty() ) {
            itype_id tack_item_id = itype_id( type->mount_items.tack );
            item tack_item_item = item( tack_item_id, calendar::turn_zero );
            add_effect( effect_monster_saddled, 1_turns, true );
            tack_item = cata::make_value<item>( tack_item_item );
        }
        if( !type->mount_items.armor.is_empty() ) {
            itype_id armor_item_id = itype_id( type->mount_items.armor );
            item armor_item_item = item( armor_item_id, calendar::turn_zero );
            add_effect( effect_monster_armor, 1_turns, true );
            armor_item = cata::make_value<item>( armor_item_item );
        }
        if( !type->mount_items.storage.is_empty() ) {
            itype_id storage_item_id = itype_id( type->mount_items.storage );
            item storage_item_item = item( storage_item_id, calendar::turn_zero );
            add_effect( effect_has_bag, 1_turns, true );
            storage_item = cata::make_value<item>( storage_item_item );
        }
    }
    aggro_character = type->aggro_character;
}

monster::monster( map &here, const mtype_id &id, const tripoint_bub_ms &p ) : monster( id )
{
    bind_world( here.world() );
    set_pos_bub_only( here, p );
    unset_dest();
}

monster::~monster() = default;

void monster::on_move( const tripoint_abs_ms &old_pos )
{
    Creature::on_move( old_pos );
    if( old_pos == pos_abs() ) {
        return;
    }
    ccb::sim::WorldRuntime *const rt = world();
    if( rt != nullptr && rt->creatures() != nullptr ) {
        rt->creatures()->update_pos( *this, old_pos, pos_abs() );
    }
    if( has_flag( mon_flag_PET_MOUNTABLE ) && rt != nullptr && rt->overmaps() != nullptr ) {
        if( mounted_player != nullptr ) {
            rt->overmaps()->update_tracked_pet( *this, *mounted_player );
        } else if( rt->primary_character() != nullptr && rt->active_map_context() != nullptr &&
                   rt->primary_character()->sees( target_map( *this ), *this ) ) {
            rt->overmaps()->update_tracked_pet( *this, *rt->primary_character() );
        }
    }
    if( has_effect( effect_onfire ) ||
        calculate_by_enchantment( type->luminance, enchant_vals::mod::LUMINATION, true ) > 0 ) {
        map &here = target_map( *this );
        ccb::domains::maps::set_lightmap_cache_dirty( here,  old_pos.z() );
        ccb::domains::maps::set_lightmap_cache_dirty( here,  pos_bub().z() );
    }
    if( has_effect( effect_ridden ) && mounted_player &&
        mounted_player->pos_abs() != pos_abs() ) {
        add_msg_debug( debugmode::DF_MONSTER, "Ridden monster %s moved independently and dumped player",
                       get_name() );
        ccb::domains::character::forced_dismount( *( mounted_player ) );
    }
    if( has_dest() && pos_abs() == get_dest() ) {
        unset_dest();
    }
}

void monster::on_effect_int_change( const efftype_id &eid, int /*intensity*/,
                                    const bodypart_id &/*bp*/ )
{
    if( world() == nullptr || world()->active_map_context() == nullptr ) {
        return;
    }
    if( eid != effect_onfire && !( eid.is_valid() && !eid->enchantments.empty() ) ) {
        return;
    }
    map &here = target_map( *this );
    if( here.inbounds( pos_bub() ) ) {
        ccb::domains::maps::set_lightmap_cache_dirty( here,  posz() );
    }
}

void monster::poly( const mtype_id &id )
{
    change_type( id, true );
}

void monster::restore_replica_type( const mtype_id &id )
{
    change_type( id, false );
}

void monster::change_type( const mtype_id &id, bool simulate )
{
    double hp_percentage = static_cast<double>( hp ) / static_cast<double>( type->hp );
    if( simulate && !no_extra_death_drops ) {
        generate_inventory();
    }
    type = &id.obj();
    moves = 0;
    Creature::set_speed_base( type->speed );
    anger = type->agro;
    morale = type->morale;
    hp = static_cast<int>( hp_percentage * type->hp );
    special_attacks.clear();
    if( simulate ) {
        const ccb::sim::WorldRuntime *const rt = world();
        dialogue d( talker::create( this ),
                    ( rt != nullptr && rt->primary_character() != nullptr ) ?
                    talker::create( rt->primary_character() ) : nullptr );
        d.bind_world( world() );
        for( const auto &sa : type->special_attacks ) {
            mon_special_attack &entry = special_attacks[sa.first];
            entry.cooldown = sa.second->cooldown.evaluate( d );
        }
    }
    faction = type->default_faction;
    upgrades = type->upgrades;
    reproduces = type->reproduces;
    biosignatures = type->biosignatures;
    aggro_character = type->aggro_character;
    ccb::domains::creatures::refresh_weather_exposure_if_initialized( *this );
}

bool monster::can_upgrade() const
{
    return upgrades &&
           options_manager::get_option<float>( ( world() != nullptr ? world()->options() : nullptr ),
                   "EVOLUTION_INVERSE_MULTIPLIER" ) > 0.0;
}

void monster::gravity_check()
{
    monster::gravity_check( &target_map( *this ) );
}

void monster::gravity_check( map *here )
{
    const tripoint_bub_ms pos = here->get_bub( pos_abs() );
    if( ccb::domains::maps::is_open_air( *( here ),  pos ) && !flies() ) {
        ccb::domains::maps::try_fall( *( here ),  pos, this );
    }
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

int monster::get_upgrade_time() const
{
    return upgrade_time;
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

        if( type->upgrade_into ) {
            //If we upgrade into a blacklisted monster, treat it as though we are non-upgradeable
            if( MonsterGroupManager::monster_is_blacklisted( type->upgrade_into ) ) {
                return;
            }
            poly( type->upgrade_into );
        } else if( !try_group_upgrade( *this, here ) ) {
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

void monster::set_baby_timer( const time_point &time )
{
    baby_timer.emplace( time );
}

const std::optional<time_point> &monster::get_baby_timer() const
{
    return baby_timer;
}

void monster::try_reproduce()
{
    if( !reproduces ) {
        return;
    }
    // This can happen if the monster type has changed (from reproducing to non-reproducing monster)
    if( !type->baby_timer ) {
        return;
    }
    if( reproduction_speed( *type, world() ) <= 0.0f ) {
        baby_timer.emplace( calendar::now( world() ) + *type->baby_timer );
        return;
    }

    bool season_spawn = false;
    bool season_match = true;

    // only 50% of animals should reproduce
    bool female = ccb::sim::random::chance( world(),  2 );
    for( const std::string &elem : type->baby_flags ) {
        if( elem == "SUMMER" || elem == "WINTER" || elem == "SPRING" || elem == "AUTUMN" ) {
            season_spawn = true;
        }
    }

    map &here = target_map( *this );
    // add a decreasing chance of additional spawns when "catching up" an existing animal.
    int chance = -1;
    while( true ) {
        if( !baby_timer.has_value() || *baby_timer > calendar::now( world() ) ) {
            return;
        }

        if( season_spawn ) {
            season_match = false;
            const season_type baby_season = season_of_year( here.world(), *baby_timer );
            for( const std::string &elem : type->baby_flags ) {
                if( ( baby_season == SUMMER && elem == "SUMMER" ) ||
                    ( baby_season == WINTER && elem == "WINTER" ) ||
                    ( baby_season == SPRING && elem == "SPRING" ) ||
                    ( baby_season == AUTUMN && elem == "AUTUMN" ) ) {
                    season_match = true;
                }
            }
        }

        chance += 2;
        if( season_match && female && ccb::sim::random::chance( here.world(),  chance ) ) {
            int spawn_cnt = ccb::sim::random::range( here.world(),  1, type->baby_count );
            if( !type->baby_type.baby_monster.is_null() ) {
                here.add_spawn( type->baby_type.baby_monster, spawn_cnt, pos_bub(), friendly );
            }
            if( !type->baby_type.baby_monster_group.is_null() ) {
                std::vector<MonsterGroupResult> babies = MonsterGroupManager::GetResultFromGroup(
                        type->baby_type.baby_monster_group, &spawn_cnt,
                        nullptr, false, nullptr, true, here.world() );
                for( const MonsterGroupResult &mgr : babies ) {
                    here.add_spawn( mgr.id, std::max( 1, spawn_cnt * mgr.pack_size ), pos_bub(), friendly );
                }
            }
            if( !type->baby_type.baby_egg.is_null() ) {
                const item egg( type->baby_type.baby_egg, *baby_timer );
                for( int i = 0; i < spawn_cnt; i++ ) {
                    here.add_item_or_charges( pos_bub(), egg, true );
                }
            }
            if( !type->baby_type.baby_egg_group.is_null() ) {
                here.spawn_items( pos_bub(), item_group::items_from( type->baby_type.baby_egg_group,
                        here.world() ) );
            }
        }
        *baby_timer += reproduction_interval( *type, world() );
    }
}

void monster::refill_udders()
{
    if( type->starting_ammo.empty() ) {
        debugmsg( "monster %s has no starting ammo to refill udders", get_name() );
        return;
    }
    if( ammo.empty() ) {
        // legacy animals got empty ammo map, fill them up now if needed.
        ammo[type->starting_ammo.begin()->first] = type->starting_ammo.begin()->second;
    }
    auto current_milk = ammo.find( itype_milk_raw );
    if( current_milk == ammo.end() ) {
        current_milk = ammo.find( itype_milk );
        if( current_milk != ammo.end() ) {
            // take this opportunity to update milk udders to raw_milk
            ammo[itype_milk_raw] = current_milk->second;
            // Erase old key-value from map
            ammo.erase( current_milk );
        }
    }
    // if we got here, we got milk.
    if( current_milk->second == type->starting_ammo.begin()->second ) {
        // already full up
        return;
    }
    if( calendar::now( world() ) - udder_timer > 1_days ) {
        // You milk once a day.
        ammo.begin()->second = type->starting_ammo.begin()->second;
        udder_timer = calendar::now( world() );
    }
}

void monster::try_biosignature()
{
    if( is_hallucination() ) {
        return;
    }

    if( !biosignatures ) {
        return;
    }
    if( !type->biosig_timer ) {
        return;
    }

    if( !biosig_timer ) {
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

void monster::spawn( const tripoint_bub_ms &p )
{
    map &here = target_map( *this );

    set_pos_bub_only( here, p );
    unset_dest();
}

void monster::spawn( const tripoint_abs_ms &loc )
{
    set_pos_abs_only( loc );
    unset_dest();
}

void monster::on_unload()
{
    last_updated = calendar::now( world() );
}

void monster::on_load()
{
    const auto dispatch_lua_loaded_hooks = [this]() {
        const ccb::sim::scripting::DomainCallbackArgs payload = {
            { "creature", static_cast<const Creature *>( this ) },
            { "monster", static_cast<const Creature *>( this ) }
        };
        ccb::sim::WorldRuntime *const rt = world();
        if( ccb::sim::scripting::domain_script_port( rt ).has_native_hook(
                "on_creature_loaded" ) ) {
            ccb::sim::scripting::domain_script_port( rt ).dispatch_native_hook(
                "on_creature_loaded", payload );
        }
        if( ccb::sim::scripting::domain_script_port( rt ).has_native_hook(
                "on_monster_loaded" ) ) {
            ccb::sim::scripting::domain_script_port( rt ).dispatch_native_hook(
                "on_monster_loaded", payload );
        }
    };

    try_upgrade( false );
    ccb::domains::creatures::initialize_weather_exposure( *this );
    try_reproduce();
    try_biosignature();

    if( has_flag( mon_flag_MILKABLE ) ) {
        refill_udders();
    }

    const time_duration dt = calendar::now( world() ) - last_updated;
    last_updated = calendar::now( world() );
    if( dt <= 0_turns ) {
        dispatch_lua_loaded_hooks();
        return;
    }

    recover_morale_and_anger_on_load( *this, dt );

    // TODO: regen_morale
    float regen = type->regenerates;
    if( regen <= 0 ) {
        if( has_flag( mon_flag_REVIVES ) && !has_flag( mon_flag_DORMANT ) ) {
            regen = 0.02f * type->hp / to_turns<int>( 1_hours );
        } else if( made_of( material_flesh ) || made_of( material_iflesh ) ||
                   made_of( material_veggy ) ) {
            // Most living stuff here
            regen = 0.005f * type->hp / to_turns<int>( 1_hours );
        }
    }
    const int heal_amount = roll_remainder( world(),  regen * to_turns<int>( dt ) );
    const int healed = heal( heal_amount );
    int healed_speed = 0;
    if( get_speed_base() < type->speed ) {
        const int old_speed = get_speed_base();
        if( hp >= type->hp ) {
            set_speed_base( type->speed );
        } else {
            const int speed_delta = std::max( healed * type->speed / type->hp, 1 );
            set_speed_base( std::min( old_speed + speed_delta, type->speed ) );
        }
        healed_speed = get_speed_base() - old_speed;
    }

    // Update special attacks' cooldown
    for( const auto &sp_type : type->special_attacks ) {
        const std::string &special_name = sp_type.first;
        const auto local_iter = special_attacks.find( special_name );
        if( local_iter == special_attacks.end() ) {
            continue;
        }
        mon_special_attack &local_attack_data = local_iter->second;
        if( !local_attack_data.enabled ) {
            continue;
        }

        if( local_attack_data.cooldown > 0 ) {
            local_attack_data.cooldown = std::max( 0, local_attack_data.cooldown - to_turns<int>( dt ) );
        }
    }

    add_msg_debug( debugmode::DF_MONSTER, "on_load() by %s, %d turns, healed %d hp, %d speed",
                   name(), to_turns<int>( dt ), healed, healed_speed );
    dispatch_lua_loaded_hooks();
}
