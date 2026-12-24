#include "domains/creatures/mongroup.h"
#include "domains/creatures/mongroup_internal.h"

#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/missions/mission.h"

#include "domains/systems/enums.h"
#include "domains/worldgen/mapgen_primitives.h"
#include "domains/creatures/monster.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <string>
#include <utility>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/game/init.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/options.h"
#include "domains/systems/rng.h"
#include "sim/scripting/domain_content_registries.h"
#include "sim/world/world_runtime.h"

//  Frequency: If you don't use the whole 1000 points of frequency for each of
//     the monsters, the remaining points will go to the defaultMonster.
//     I.e. a group with 1 monster at frequency 500 will have 50% chance to spawn
//     the default monster.
//     In the same spirit, if you have a total point count of over 1000, the
//     default monster will never get picked, and nor will the others past the
//     monster that makes the point count go over 1000

std::map<mongroup_id, MonsterGroup> MonsterGroupManager::monsterGroupMap;
MonsterGroupManager::t_string_set MonsterGroupManager::monster_blacklist;
MonsterGroupManager::t_string_set MonsterGroupManager::monster_whitelist;
MonsterGroupManager::t_string_set MonsterGroupManager::monster_categories_blacklist;
MonsterGroupManager::t_string_set MonsterGroupManager::monster_categories_whitelist;
MonsterGroupManager::t_string_set MonsterGroupManager::monster_species_blacklist;
MonsterGroupManager::t_string_set MonsterGroupManager::monster_species_whitelist;

struct ccb::domains::registries::monster_whitelist_filter_state {
    bool exclusive = false;
};

namespace
{
bool &monster_whitelist_is_exclusive()
{
    return DynamicDataLoader::get_instance()
           .domain_state<ccb::domains::registries::monster_whitelist_filter_state>().exclusive;
}

bool monster_whitelist_is_exclusive_read()
{
    const auto *state = DynamicDataLoader::get_instance()
                        .find_domain_state<ccb::domains::registries::monster_whitelist_filter_state>();
    return state != nullptr && state->exclusive;
}
} // namespace

/** @relates string_id */
template<>
bool string_id<MonsterGroup>::is_valid() const
{
    return MonsterGroupManager::isValidMonsterGroup( *this );
}

/** @relates string_id */
template<>
const MonsterGroup &string_id<MonsterGroup>::obj() const
{
    return MonsterGroupManager::GetMonsterGroup( *this );
}

namespace io
{

template<>
std::string enum_to_string<mongroup::horde_behaviour>( mongroup::horde_behaviour data )
{
    switch( data ) {
        // *INDENT-OFF*
        case mongroup::horde_behaviour::none: return "none";
        case mongroup::horde_behaviour::city: return "city";
        case mongroup::horde_behaviour::roam: return "roam";
        case mongroup::horde_behaviour::nemesis: return "nemesis";
        // *INDENT-ON*
        case mongroup::horde_behaviour::last:
            break;
    }
    cata_fatal( "Invalid mongroup::horde_behaviour" );
}

} // namespace io

mongroup::mongroup( const mongroup_id &ptype, const tripoint_abs_sm &ppos,
                    unsigned int ppop )
    : type( ptype )
    , abs_pos( ppos )
    , population( ppop )
    , target( abs_pos.xy() )
{
}

mongroup::mongroup( const std::string &ptype, const tripoint_abs_sm &ppos,
                    unsigned int ppop, point_abs_sm ptarget, int pint, bool pdie, bool phorde )
    : type( ptype ), abs_pos( ppos ), population( ppop ), target( ptarget ),
      interest( pint ), dying( pdie ), horde( phorde )
{
}

mongroup::mongroup() = default;
mongroup::mongroup( const mongroup & ) = default;
mongroup::mongroup( mongroup && ) noexcept = default;
mongroup &mongroup::operator=( const mongroup & ) = default;
mongroup &mongroup::operator=( mongroup && ) noexcept = default;
mongroup::~mongroup() = default;

bool mongroup::is_safe() const
{
    return type.obj().is_safe;
}

bool mongroup::empty() const
{
    return population <= 0 && monsters.empty();
}

void mongroup::clear()
{
    population = 0;
    monsters.clear();
}

/**
 * The average speed of the monsters in the group.
 * If monsters vector is empty, the average speed of the group is calculated.
 */
float mongroup::avg_speed() const
{
    float avg_speed = 0.0f;
    if( monsters.empty() ) {
        const MonsterGroup &g = type.obj();
        int remaining_frequency = g.freq_total;
        for( const MonsterGroupEntry &elem : g.monsters ) {
            if( elem.is_group() ) {
                // TODO: recursively derive average speed from subgroups
                avg_speed += elem.frequency * 100;
            } else {
                avg_speed += elem.frequency * elem.mtype->speed;
            }
            remaining_frequency -= elem.frequency;
        }
        if( remaining_frequency > 0 ) {
            avg_speed += g.defaultMonster.obj().speed * remaining_frequency;
        }
        avg_speed /= g.freq_total;
    } else {
        for( const monster &it : monsters ) {
            avg_speed += it.type->speed;
        }
        avg_speed /= monsters.size();
    }
    return avg_speed;
}

static bool is_spawn_valid(
    const ccb::sim::WorldRuntime *const world,
    const MonsterGroupEntry &entry, const time_point &now, const time_point &sunset,
    const time_point &sunrise,
    const season_type season, const bool can_spawn_events )
{
    // If an event was specified for this entry, check if it matches the current holiday
    if( entry.event != holiday::none && ( !can_spawn_events ||
                                          entry.event != get_holiday_from_time() ) ) {
        return false;
    }

    //Insure that the time is not before the spawn first appears or after it stops appearing
    const time_point cataclysm_start = calendar::start_of_cataclysm_for( world );
    if( now < cataclysm_start + entry.starts ) {
        return false;
    }
    if( !entry.lasts_forever() && now >= cataclysm_start + entry.ends ) {
        return false;
    }

    std::vector<std::pair<time_point, time_point> > valid_times_of_day;
    bool season_limited = false;
    bool season_matched = false;
    //Collect the various spawn conditions, and then insure they are met appropriately
    for( const std::string &elem : entry.conditions ) {
        //Collect valid time of day ranges
        if( elem == "DAY" || elem == "NIGHT" || elem == "DUSK" || elem == "DAWN" ) {
            if( elem == "DAY" ) {
                valid_times_of_day.emplace_back( sunrise, sunset );
            } else if( elem == "NIGHT" ) {
                valid_times_of_day.emplace_back( sunset, sunrise );
            } else if( elem == "DUSK" ) {
                valid_times_of_day.emplace_back( sunset - 1_hours, sunset + 1_hours );
            } else if( elem == "DAWN" ) {
                valid_times_of_day.emplace_back( sunrise - 1_hours, sunrise + 1_hours );
            }
        }

        //If we have any seasons listed, we know to limit by season, and if any season matches this season, we are good to spawn
        if( elem == "SUMMER" || elem == "WINTER" || elem == "SPRING" || elem == "AUTUMN" ) {
            season_limited = true;
            if( ( season == SUMMER && elem == "SUMMER" ) ||
                ( season == WINTER && elem == "WINTER" ) ||
                ( season == SPRING && elem == "SPRING" ) ||
                ( season == AUTUMN && elem == "AUTUMN" ) ) {
                season_matched = true;
            }
        }
    }

    //Make sure the current time of day is within one of the valid time ranges for this spawn
    bool is_valid_time_of_day = false;
    if( valid_times_of_day.empty() ) {
        //Then it can spawn whenever, since no times were defined
        is_valid_time_of_day = true;
    } else {
        //Otherwise, it's valid if it matches any of the times of day
        for( auto &elem : valid_times_of_day ) {
            if( now > elem.first && now < elem.second ) {
                is_valid_time_of_day = true;
            }
        }
    }
    if( !is_valid_time_of_day ) {
        return false;
    }

    //If we are limited by season, make sure we matched a season
    if( season_limited && !season_matched ) {
        return false;
    }

    return true;
}

// Quantity is adjusted directly as a side effect of this function
// is_recursive is only true when called recursively from this function
std::vector<MonsterGroupResult> MonsterGroupManager::GetResultFromGroup(
    const mongroup_id &group_name, int *quantity, bool *mon_found, bool is_recursive,
    bool *returned_default, bool use_pack_size, const ccb::sim::WorldRuntime *world )
{
    const MonsterGroup &group = GetMonsterGroup( group_name );
    int spawn_chance = ccb::sim::random::range( world, 1,
                       group.event_adjusted_freq_total( holiday::num_holiday, world ) );
    //Our spawn details specify, by default, a single instance of the default monster
    std::vector<MonsterGroupResult> spawn_details;

    bool monster_found = false;
    // Loop invariant values
    const time_point now = calendar::now( world );
    const time_point sunset = ::sunset( world, now );
    const time_point sunrise = ::sunrise( world, now );
    const season_type season = season_of_year( world, now );
    const options_manager *const opts = ( world != nullptr && world->options() != nullptr )
                                        ? world->options()
                                        : DynamicDataLoader::get_instance().options();
    std::string opt = options_manager::get_option<std::string>( opts, "EVENT_SPAWNS" );
    const bool can_spawn_events = opt == "monsters" || opt == "both";

    // Step through spawn definitions from the monster group until one is found or
    for( const MonsterGroupEntry &entry : group.monsters ) {
        if( !is_spawn_valid( world, entry, now, sunset, sunrise, season, can_spawn_events ) ) {
            continue;
        }

        // Only keep if the monsters frequency is at least the spawn_chance
        if( entry.frequency < spawn_chance ) {
            spawn_chance -= entry.frequency;
            continue;
        }

        const int pack_size =
            entry.pack_maximum > 1 ? ccb::sim::random::range( world,  entry.pack_minimum,
                    entry.pack_maximum ) : 1;

        if( entry.is_group() ) {
            // Check for monsters within subgroup
            for( int i = 0; i < pack_size; i++ ) {
                std::vector<MonsterGroupResult> tmp_grp =
                    GetResultFromGroup( entry.group, quantity, &monster_found, true, nullptr, false, world );
                spawn_details.insert( spawn_details.end(), tmp_grp.begin(), tmp_grp.end() );
            }
        } else {
            if( use_pack_size ) {
                for( int i = 0; i < pack_size; i++ ) {
                    spawn_details.emplace_back( entry.mtype, pack_size, entry.data );
                    // And if a quantity pointer with remaining value was passed, will modify the external
                    // value as a side effect.  We will reduce it by the spawn rule's cost multiplier.
                    if( quantity ) {
                        *quantity -= std::max( 1, entry.cost_multiplier * pack_size );
                    }
                }
            } else {
                spawn_details.emplace_back( entry.mtype, pack_size, entry.data );
                // And if a quantity pointer with remaining value was passed, will modify the external
                // value as a side effect.  We will reduce it by the spawn rule's cost multiplier.
                if( quantity ) {
                    *quantity -= std::max( 1, entry.cost_multiplier * pack_size );
                }
            }
            monster_found = true;
        }
        break;
    }

    if( mon_found ) {
        ( *mon_found ) = monster_found;
    }

    if( !is_recursive && !monster_found ) {
        spawn_details.emplace_back( group.defaultMonster, 1, spawn_data() );
        if( returned_default ) {
            ( *returned_default ) = true;
        }
        // Force quantity to decrement regardless of whether we found a monster.
        if( quantity ) {
            ( *quantity )--;
        }
    }

    return spawn_details;
}

bool MonsterGroup::IsMonsterInGroup( const mtype_id &mtypeid ) const
{
    for( const MonsterGroupEntry &m : monsters ) {
        if( m.mtype == mtypeid ) {
            return true;
        }
    }
    return false;
}

int MonsterGroup::event_adjusted_freq_total( holiday event,
        const ccb::sim::WorldRuntime *const world ) const
{
    const options_manager *const opts = ( world != nullptr && world->options() != nullptr )
                                        ? world->options()
                                        : DynamicDataLoader::get_instance().options();
    std::string opt = options_manager::get_option<std::string>( opts, "EVENT_SPAWNS" );
    if( opt != "monsters" && opt != "both" ) {
        return freq_total;
    } else if( event == holiday::num_holiday ) {
        event = get_holiday_from_time();
    }

    if( event == holiday::none ) {
        return freq_total;
    }

    auto iter = event_freq.find( event );
    return freq_total + ( iter == event_freq.end() ? 0 : iter->second );
}

bool MonsterGroupManager::IsMonsterInGroup( const mongroup_id &group, const mtype_id &monster )
{
    return group.obj().IsMonsterInGroup( monster );
}

const mongroup_id &MonsterGroupManager::Monster2Group( const mtype_id &monster )
{
    for( auto &g : monsterGroupMap ) {
        if( g.second.IsMonsterInGroup( monster ) ) {
            return g.second.id;
        }
    }
    return mongroup_id::NULL_ID();
}

std::vector<mtype_id> MonsterGroupManager::GetMonstersFromGroup( const mongroup_id &group,
        bool from_subgroups, const ccb::sim::WorldRuntime *const world )
{
    const MonsterGroup &g = group.obj();
    std::vector<mtype_id> monsters;
    const options_manager *const opts = ( world != nullptr && world->options() != nullptr )
                                        ? world->options()
                                        : DynamicDataLoader::get_instance().options();
    std::string opt = options_manager::get_option<std::string>( opts, "EVENT_SPAWNS" );
    const bool can_spawn_events = opt == "monsters" || opt == "both";

    for( const MonsterGroupEntry &elem : g.monsters ) {
        if( elem.event != holiday::none && ( !can_spawn_events ||
                                             elem.event != get_holiday_from_time() ) ) {
            continue;
        }
        if( elem.is_group() ) {
            if( from_subgroups ) {
                std::vector<mtype_id> submons = GetMonstersFromGroup( elem.group, from_subgroups, world );
                monsters.reserve( monsters.size() + submons.size() );
                monsters.insert( monsters.end(), submons.begin(), submons.end() );
            }
        } else {
            monsters.push_back( elem.mtype );
        }
    }
    return monsters;
}

bool MonsterGroupManager::isValidMonsterGroup( const mongroup_id &group )
{
    return monsterGroupMap.count( group ) > 0;
}

const MonsterGroup &MonsterGroupManager::GetMonsterGroup( const mongroup_id &group )
{
    const auto it = monsterGroupMap.find( group );
    if( it == monsterGroupMap.end() ) {
        debugmsg( "Unable to get the group '%s'", group.c_str() );
        // Initialize the group with a null-monster, it's ignored while spawning,
        // but it prevents further messages about invalid monster type id
        auto &g = monsterGroupMap[group];
        g.id = group;
        g.defaultMonster = mtype_id::NULL_ID();
        return g;
    } else {
        return it->second;
    }
}

void MonsterGroupManager::LoadMonsterBlacklist( const JsonObject &jo )
{
    add_array_to_set( monster_blacklist, jo, "monsters" );
    add_array_to_set( monster_categories_blacklist, jo, "categories" );
    add_array_to_set( monster_species_blacklist, jo, "species" );
}

void MonsterGroupManager::LoadMonsterWhitelist( const JsonObject &jo )
{
    if( jo.has_string( "mode" ) && jo.get_string( "mode" ) == "EXCLUSIVE" ) {
        monster_whitelist_is_exclusive() = true;
    }
    add_array_to_set( monster_whitelist, jo, "monsters" );
    add_array_to_set( monster_categories_whitelist, jo, "categories" );
    add_array_to_set( monster_species_whitelist, jo, "species" );

}

void ccb::domains::registries::insert_platform_monster_blacklist(
    const PlatformBlacklistData &value )
{
    auto &monsters = value.whitelist ? MonsterGroupManager::monster_whitelist :
                     MonsterGroupManager::monster_blacklist;
    auto &categories = value.whitelist ? MonsterGroupManager::monster_categories_whitelist :
                       MonsterGroupManager::monster_categories_blacklist;
    auto &species = value.whitelist ? MonsterGroupManager::monster_species_whitelist :
                    MonsterGroupManager::monster_species_blacklist;
    monsters.insert( value.entries.begin(), value.entries.end() );
    categories.insert( value.categories.begin(), value.categories.end() );
    species.insert( value.species.begin(), value.species.end() );
    if( value.exclusive ) {
        monster_whitelist_is_exclusive() = true;
    }
}

ccb::domains::registries::MonsterFilterState
ccb::domains::registries::capture_platform_monster_filter()
{
    return {
        MonsterGroupManager::monster_blacklist,
        MonsterGroupManager::monster_whitelist,
        MonsterGroupManager::monster_categories_blacklist,
        MonsterGroupManager::monster_categories_whitelist,
        MonsterGroupManager::monster_species_blacklist,
        MonsterGroupManager::monster_species_whitelist,
        monster_whitelist_is_exclusive_read()
    };
}

void ccb::domains::registries::restore_platform_monster_filter( MonsterFilterState &&state )
{
    MonsterGroupManager::monster_blacklist = std::move( state.blocked_monsters );
    MonsterGroupManager::monster_whitelist = std::move( state.allowed_monsters );
    MonsterGroupManager::monster_categories_blacklist = std::move( state.blocked_categories );
    MonsterGroupManager::monster_categories_whitelist = std::move( state.allowed_categories );
    MonsterGroupManager::monster_species_blacklist = std::move( state.blocked_species );
    MonsterGroupManager::monster_species_whitelist = std::move( state.allowed_species );
    monster_whitelist_is_exclusive() = state.exclusive;
}

std::vector<std::string> ccb::domains::registries::monster_blacklist_snapshot()
{
    return std::vector<std::string>(
               MonsterGroupManager::monster_blacklist.begin(),
               MonsterGroupManager::monster_blacklist.end() );
}

std::vector<std::string> ccb::domains::registries::monster_whitelist_snapshot()
{
    return std::vector<std::string>(
               MonsterGroupManager::monster_whitelist.begin(),
               MonsterGroupManager::monster_whitelist.end() );
}

bool MonsterGroupManager::monster_is_blacklisted( const mtype_id &m )
{
    if( monster_whitelist.count( m.str() ) > 0 ) {
        return false;
    }
    const mtype &mt = m.obj();
    for( const auto &elem : monster_categories_whitelist ) {
        if( mt.categories.count( elem ) > 0 ) {
            return false;
        }
    }
    for( const auto &elem : monster_species_whitelist ) {
        if( mt.in_species( species_id( elem ) ) ) {
            return false;
        }
    }
    for( const auto &elem : monster_categories_blacklist ) {
        if( mt.categories.count( elem ) > 0 ) {
            return true;
        }
    }
    for( const auto &elem : monster_species_blacklist ) {
        if( mt.in_species( species_id( elem ) ) ) {
            return true;
        }
    }
    if( monster_blacklist.count( m.str() ) > 0 ) {
        return true;
    }
    // Return true if the whitelist mode is exclusive and any whitelist is populated.
    return monster_whitelist_is_exclusive_read() &&
           ( !monster_whitelist.empty() || !monster_categories_whitelist.empty() ||
             !monster_species_whitelist.empty() );
}

void MonsterGroupManager::FinalizeMonsterGroups()
{
    for( const std::string &mtid : monster_whitelist ) {
        if( !mtype_id( mtid ).is_valid() ) {
            debugmsg( "monster on whitelist %s does not exist", mtid.c_str() );
        }
    }
    for( const std::string &mtid : monster_blacklist ) {
        if( !mtype_id( mtid ).is_valid() ) {
            debugmsg( "monster on blacklist %s does not exist", mtid.c_str() );
        }
    }
    // Further, remove all blacklisted monsters
    for( auto &elem : monsterGroupMap ) {
        MonsterGroup &mg = elem.second;
        for( FreqDef::iterator c = mg.monsters.begin(); c != mg.monsters.end(); ) {
            if( !c->is_group() && MonsterGroupManager::monster_is_blacklisted( c->mtype ) ) {
                c = mg.monsters.erase( c );
            } else {
                ++c;
            }
        }
        if( MonsterGroupManager::monster_is_blacklisted( mg.defaultMonster ) ) {
            mg.defaultMonster = mtype_id::NULL_ID();
        }
    }
}

std::map<mongroup_id, MonsterGroup> &MonsterGroupManager::Get_all_Groups()
{
    return MonsterGroupManager::monsterGroupMap;
}

bool MonsterGroupManager::is_animal( const mongroup_id &group_name )
{
    const MonsterGroup *groupptr = &group_name.obj();
    return groupptr->is_animal;
}

void MonsterGroupManager::ClearMonsterGroups()
{
    monsterGroupMap.clear();
    ccb::internal::mongroup_split::clear_platform_monster_group_layers();
    monster_blacklist.clear();
    monster_whitelist.clear();
    if( auto *state = DynamicDataLoader::get_instance()
                      .find_domain_state<ccb::domains::registries::monster_whitelist_filter_state>() ) {
        state->exclusive = false;
    }
    monster_categories_blacklist.clear();
    monster_categories_whitelist.clear();
    monster_species_blacklist.clear();
    monster_species_whitelist.clear();
}

static void check_group_def( const mongroup_id &g )
{
    for( const MonsterGroupEntry &m : g.obj().monsters ) {
        if( m.is_group() ) {
            if( !m.group.is_valid() ) {
                debugmsg( "monster group %s contains unknown subgroup %s", g.c_str(), m.group.c_str() );
            } else {
                check_group_def( m.group );
            }
        } else if( !m.mtype.is_valid() ) {
            debugmsg( "monster group %s contains unknown monster %s", g.c_str(), m.mtype.c_str() );
        }
    }
}

void MonsterGroupManager::check_group_definitions()
{
    for( const auto &e : monsterGroupMap ) {
        check_group_def( e.first );
    }
}

const mtype_id &MonsterGroupManager::GetRandomMonsterFromGroup( const mongroup_id &group,
        const ccb::sim::WorldRuntime *world )
{
    int spawn_chance = ccb::sim::random::range( world, 1,
                       group->event_adjusted_freq_total( holiday::num_holiday, world ) );
    const options_manager *const opts = ( world != nullptr && world->options() != nullptr )
                                        ? world->options()
                                        : DynamicDataLoader::get_instance().options();
    std::string opt = options_manager::get_option<std::string>( opts, "EVENT_SPAWNS" );
    const bool can_spawn_events = opt == "monsters" || opt == "both";
    for( const MonsterGroupEntry &monster_type : group->monsters ) {
        if( monster_type.event != holiday::none && ( !can_spawn_events ||
                monster_type.event != get_holiday_from_time() ) ) {
            continue;
        }
        if( monster_type.frequency >= spawn_chance ) {
            if( monster_type.is_group() ) {
                return GetRandomMonsterFromGroup( monster_type.group, world );
            }
            return monster_type.mtype;
        } else {
            spawn_chance -= monster_type.frequency;
        }
    }

    return group->defaultMonster;
}

bool mongroup::nemesis_targets( const character_id who,
                                const ccb::sim::WorldRuntime *const world ) const
{
    if( !who.is_valid() || behaviour != horde_behaviour::nemesis ) {
        return false;
    }
    if( world == nullptr ) {
        return false;
    }
    if( nemesis_mission_id < 0 ) {
        return world->primary_character() != nullptr && who == world->primary_character()->getID();
    }
    auto *missions = world->missions();
    const mission *task = missions != nullptr ? missions->find( nemesis_mission_id,
                          true ) : nullptr;
    return task && task->get_type().goal == MGOAL_KILL_NEMESIS &&
           task->get_assigned_player_id() == who;
}

bool mongroup::nemesis_orphaned( const ccb::sim::WorldRuntime *const world ) const
{
    if( behaviour != horde_behaviour::nemesis || nemesis_mission_id < 0 ) {
        return false;
    }
    auto *missions = world != nullptr ? world->missions() : nullptr;
    const mission *task = missions != nullptr ? missions->find( nemesis_mission_id,
                          true ) : nullptr;
    return !task || task->get_type().goal != MGOAL_KILL_NEMESIS || !task->is_assigned();
}
