#include "domains/creatures/mongroup.h"
#include "domains/creatures/mongroup_internal.h"

#include "domains/worldgen/mapgen_primitives.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/debug.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/game/init.h"
#include "domains/systems/options.h"

static const mtype_id mon_null( "mon_null" );

namespace
{

struct monster_group_layer {
    MonsterGroup values;
    std::string source;
    bool replace = false;
    std::optional<mtype_id> default_monster;
    mtype_id fallback_monster = mon_null;
    std::optional<time_duration> replacement_time;
    std::optional<int> frequency_total;
    bool auto_total = false;
};

std::map<mongroup_id, std::vector<monster_group_layer>> monster_group_layers;
std::map<std::string, int> monster_group_evolution_multipliers;

int monster_group_evolution_multiplier()
{
    const float factor = options_manager::get_option<float>(
                             DynamicDataLoader::get_instance().options(),
                             "EVOLUTION_INVERSE_MULTIPLIER" );
    return factor > 0 ? static_cast<int>( factor ) : 1;
}

int checked_group_frequency( const mongroup_id &id, const std::int64_t frequency )
{
    if( frequency < std::numeric_limits<int>::min() ||
        frequency > std::numeric_limits<int>::max() ) {
        throw std::runtime_error( "monster group '" + id.str() + "' exceeds the native weight range" );
    }
    return static_cast<int>( frequency );
}

void apply_monster_group_layer( MonsterGroup &group, bool extending,
                                const monster_group_layer &layer )
{
    const MonsterGroup &values = layer.values;
    if( !extending || layer.replace ) {
        group = MonsterGroup{};
        group.id = values.id;
        group.defaultMonster = layer.fallback_monster;
    }
    if( layer.default_monster ) {
        group.defaultMonster = *layer.default_monster;
    }
    std::int64_t frequency = group.freq_total;
    for( const MonsterGroupEntry &entry : values.monsters ) {
        if( entry.event == holiday::none ) {
            frequency += entry.frequency;
        }
        int &event_frequency = group.event_freq[entry.event];
        event_frequency = checked_group_frequency( group.id,
                          static_cast<std::int64_t>( event_frequency ) + entry.frequency );
        group.monsters.push_back( entry );
    }
    group.is_animal = values.is_animal;
    group.replace_monster_group = values.replace_monster_group;
    group.new_monster_group = values.new_monster_group;
    group.is_safe = values.is_safe;
    if( layer.replacement_time ) {
        group.monster_group_time = *layer.replacement_time;
    }
    if( layer.auto_total ) {
        frequency = 0;
        for( const MonsterGroupEntry &entry : group.monsters ) {
            frequency += entry.frequency;
        }
    } else if( layer.frequency_total ) {
        frequency = *layer.frequency_total;
    }
    group.freq_total = checked_group_frequency( group.id, frequency );
}

void register_monster_group_layer( std::map<mongroup_id, MonsterGroup> &registry,
                                   monster_group_layer layer )
{
    const mongroup_id id = layer.values.id;
    auto &layers = monster_group_layers[id];
    const auto &loader = DynamicDataLoader::get_instance();
    const auto position = loader.source_load_order( layer.source );
    MonsterGroup resolved;
    const bool arrives_last = std::none_of( layers.begin(), layers.end(),
    [&loader, &position]( const monster_group_layer & authored ) {
        return loader.source_load_order( authored.source ) > position;
    } );
    if( arrives_last ) {
        const auto previous = registry.find( id );
        const bool extending = previous != registry.end() && !layer.replace;
        if( extending ) {
            resolved = previous->second;
        }
        apply_monster_group_layer( resolved, extending, layer );
    } else {
        // Lua can contribute at an earlier Mod's position after later JSON was read.
        std::vector<const monster_group_layer *> ordered;
        ordered.reserve( layers.size() + 1 );
        for( const monster_group_layer &authored : layers ) {
            ordered.push_back( &authored );
        }
        ordered.push_back( &layer );
        std::stable_sort( ordered.begin(), ordered.end(), [&loader]( const auto *lhs, const auto *rhs ) {
            return loader.source_load_order( lhs->source ) < loader.source_load_order( rhs->source );
        } );
        bool extending = false;
        for( const monster_group_layer *authored : ordered ) {
            apply_monster_group_layer( resolved, extending, *authored );
            extending = true;
        }
    }
    layers.push_back( std::move( layer ) );
    registry[id] = std::move( resolved );
}

spawn_data parse_monster_group_spawn_data( const JsonObject &mon )
{
    spawn_data data;
    if( !mon.has_object( "spawn_data" ) ) {
        return data;
    }
    const JsonObject &sd = mon.get_object( "spawn_data" );
    if( !sd.has_array( "ammo" ) ) {
        return data;
    }
    const JsonArray &ammos = sd.get_array( "ammo" );
    for( const JsonObject adata : ammos ) {
        data.ammo.emplace( itype_id( adata.get_string( "ammo_id" ) ), jmapgen_int( adata, "qty" ) );
    }
    return data;
}

} // namespace

namespace ccb::internal::mongroup_split
{

void clear_platform_monster_group_layers()
{
    monster_group_layers.clear();
    monster_group_evolution_multipliers.clear();
}

} // namespace ccb::internal::mongroup_split

void MonsterGroupManager::LoadMonsterGroup( const JsonObject &jo, const std::string &source )
{
    const int upgrade_mult = monster_group_evolution_multiplier();
    monster_group_layer layer;
    layer.source = source;
    layer.replace = jo.get_bool( "override", false );
    MonsterGroup &g = layer.values;

    //TODO: Remove after 0.I
    if( !jo.has_string( "id" ) && jo.has_string( "name" ) ) {
        g.id = mongroup_id( jo.get_string( "name" ) );
        debugmsg( R"((safely ignorable) monstergroup %s's "name" member should be renamed "id" before 0.I stable, you can use /tools/json-tools/monstergroup_name_to_id.py to automate this change)",
                  g.id.c_str() );
    } else {
        g.id = mongroup_id( jo.get_string( "id" ) );
    }

    if( jo.has_string( "default" ) ) {
        layer.default_monster.emplace( jo.get_string( "default" ) );
    }
    g.is_animal = jo.get_bool( "is_animal", false );
    if( jo.has_array( "monsters" ) ) {
        int highest_frequency = 0;
        for( JsonObject mon : jo.get_array( "monsters" ) ) {
            bool isgroup = false;
            std::string id_name;
            if( mon.has_string( "group" ) ) {
                isgroup = true;
                id_name = mon.get_string( "group" );
            } else {
                id_name = mon.get_string( "monster" );
            }

            holiday event = mon.get_enum_value<holiday>( "event", holiday::none );

            int freq = mon.get_int( "weight", 1 );
            if( mon.has_int( "freq" ) ) {
                freq = mon.get_int( "freq" );
            }
            if( !isgroup && event == holiday::none && freq > highest_frequency ) {
                layer.fallback_monster = mtype_id( id_name );
                highest_frequency = freq;
            }
            int cost = mon.get_int( "cost_multiplier", 1 );
            int pack_min = 1;
            int pack_max = 1;
            if( mon.has_member( "pack_size" ) ) {
                JsonArray packarr = mon.get_array( "pack_size" );
                pack_min = packarr.next_int();
                pack_max = packarr.next_int();
            }
            const time_duration starts = mon.has_member( "starts" )
                                         ? read_from_json_string<time_duration>( mon.get_member( "starts" ),
                                                 time_duration::units ) * upgrade_mult
                                         : 0_turns;
            const time_duration ends = mon.has_member( "ends" )
                                       ? read_from_json_string<time_duration> ( mon.get_member( "ends" ),
                                               time_duration::units ) * upgrade_mult
                                       : 0_turns;
            const spawn_data data = parse_monster_group_spawn_data( mon );
            MonsterGroupEntry new_mon_group = isgroup ?
                                              MonsterGroupEntry( mongroup_id( id_name ), freq, cost,
                                                      pack_min, pack_max, data, starts, ends, event ) :
                                              MonsterGroupEntry( mtype_id( id_name ), freq, cost, pack_min,
                                                      pack_max, data, starts, ends, event );
            if( mon.has_member( "conditions" ) ) {
                for( const std::string line : mon.get_array( "conditions" ) ) {
                    new_mon_group.conditions.push_back( line );
                }
            }

            g.monsters.push_back( std::move( new_mon_group ) );
        }
    }
    g.replace_monster_group = jo.get_bool( "replace_monster_group", false );
    g.new_monster_group = mongroup_id( jo.get_string( "new_monster_group_id",
                                       mongroup_id::NULL_ID().str() ) );
    if( jo.has_member( "replacement_time" ) ) {
        time_duration value = 0_turns;
        mandatory( jo, false, "replacement_time", value, time_bound_reader{ 1_days } );
        layer.replacement_time = value;
    }
    g.is_safe = jo.get_bool( "is_safe", false );
    if( jo.has_member( "freq_total" ) ) {
        layer.frequency_total = jo.get_int( "freq_total" );
    }
    layer.auto_total = jo.get_bool( "auto_total", false );
    register_monster_group_layer( monsterGroupMap, std::move( layer ) );
}

void MonsterGroupManager::RecordPlatformMonsterGroupSource( const std::string &source )
{
    // Lua layers are applied after JSON loading. Keep the value that was active at this source.
    monster_group_evolution_multipliers.try_emplace( source, monster_group_evolution_multiplier() );
}

void MonsterGroupManager::AddPlatformMonsterGroup( MonsterGroup group, const std::string &source,
        bool extend, std::optional<mtype_id> default_monster )
{
    monster_group_layer layer;
    layer.values = std::move( group );
    layer.source = source;
    layer.replace = !extend;
    layer.default_monster = std::move( default_monster );
    layer.values.new_monster_group = mongroup_id::NULL_ID();
    const auto recorded = monster_group_evolution_multipliers.find( source );
    const int upgrade_mult = recorded == monster_group_evolution_multipliers.end() ?
                             monster_group_evolution_multiplier() : recorded->second;
    int highest_frequency = 0;
    for( MonsterGroupEntry &entry : layer.values.monsters ) {
        entry.starts *= upgrade_mult;
        entry.ends *= upgrade_mult;
        if( !entry.is_group() && entry.event == holiday::none && entry.frequency > highest_frequency ) {
            highest_frequency = entry.frequency;
            layer.fallback_monster = entry.mtype;
        }
    }
    register_monster_group_layer( monsterGroupMap, std::move( layer ) );
}

void MonsterGroupManager::RemovePlatformMonsterGroupLayer( const mongroup_id &id )
{
    const auto found = monster_group_layers.find( id );
    cata_assert( found != monster_group_layers.end() && !found->second.empty() );
    found->second.pop_back();
    if( found->second.empty() ) {
        monster_group_layers.erase( found );
    }
}
