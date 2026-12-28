#include "domains/savegame/savegame_internal.h"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/color_grading_mask.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/character/effect.h"
#include "domains/npc/faction.h"
#include "domains/game/world_ops.h"
#include "domains/savegame/savegame.h"
#include "domains/items/itype.h"
#include "domains/map/map_query_ops.h"
#include "domains/creatures/mattack_common.h"
#include "domains/missions/mission.h"
#include "domains/creatures/monster.h"
#include "domains/character/morale.h"
#include "domains/creatures/mtype.h"
#include "domains/character/pimpl.h"
#include "domains/map/point.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/type_id.h"
#include "domains/systems/value_ptr.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/global_vars.h"
#include "domains/systems/rng.h"
#include "domains/creatures/monster_pet_ops.h"
#include "domains/creatures/monster_weather_dormancy.h"

static const mfaction_str_id monfaction_factionless( "factionless" );

static const mtype_id mon_breather( "mon_breather" );

////////////////////////////////////////////////////////////////////////////////////////////////////
///// monster.h

// TEMPORARY until 0.G
void monster::deserialize( const JsonObject &data, const tripoint_abs_sm &submap_loc )
{
    data.allow_omitted_members();
    load( data, submap_loc );
}

void monster::deserialize( const JsonObject &data )
{
    data.allow_omitted_members();
    load( data );
}

// TEMPORARY until 0.G
void monster::load( const JsonObject &data, const tripoint_abs_sm &submap_loc )
{
    load( data );
    if( !data.has_member( "location" ) ) {
        // When loading an older save in which the monster's absolute location is not serialized
        // and the monster is not in the current map, the submap location inferred by load()
        // will be wrong. Use the supplied argument to fix it.
        const tripoint_abs_ms old_loc = pos_abs();
        point_abs_sm wrong_submap;
        tripoint_sm_ms_ib local_pos;
        std::tie( wrong_submap, local_pos ) = project_remain<coords::sm>( pos_abs() );
        set_pos_abs_only( project_combine( submap_loc.xy(), local_pos ) );
        // adjust other relative coordinates that would be subject to the same error
        wander_pos = wander_pos - old_loc + pos_abs();
        if( goal ) {
            *goal = *goal - old_loc + pos_abs();
        }
    }
}

namespace
{

void read_optional_monster_item( const JsonObject &data, const char *key,
                                 cata::value_ptr<item> &out )
{
    if( data.has_object( key ) ) {
        JsonValue item_json = data.get_member( key );
        item newitem;
        newitem.deserialize( item_json );
        out = cata::make_value<item>( newitem );
    }
}

void load_monster_special_attacks( monster &mon, const JsonObject &data, const mtype *type,
                                   std::map<std::string, mon_special_attack, std::less<>> &special_attacks )
{
    // sp_timeout indicates an old save, prior to the special_attacks refactor
    if( data.has_array( "sp_timeout" ) ) {
        JsonArray parray = data.get_array( "sp_timeout" );
        size_t index = 0;
        int ptimeout = 0;
        while( parray.has_more() && index < type->special_attacks_names.size() ) {
            if( parray.read_next( ptimeout ) ) {
                const std::string &aname = type->special_attacks_names[index++];
                auto &entry = special_attacks[aname];
                if( ptimeout >= 0 ) {
                    entry.cooldown = ptimeout;
                } else {
                    ccb::sim::WorldRuntime *const world = mon.world();
                    dialogue d( talker::create( &mon ),
                                ( world != nullptr && world->primary_avatar() != nullptr ) ?
                                talker::create( world->primary_avatar() ) :
                                std::make_unique<talker>() );
                    d.bind_world( world );
                    entry.cooldown = type->special_attacks.at( aname )->cooldown.evaluate( d );
                    entry.enabled = false;
                }
            }
        }
    }

    // special_attacks indicates a save after the special_attacks refactor
    if( data.has_object( "special_attacks" ) ) {
        for( const JsonMember member : data.get_object( "special_attacks" ) ) {
            JsonObject saobject = member.get_object();
            saobject.allow_omitted_members();
            auto &entry = special_attacks[member.name()];
            entry.cooldown = saobject.get_int( "cooldown" );
            entry.enabled = saobject.get_bool( "enabled" );
        }
    }

    // make sure the loaded monster has every special attack its type says it should have
    for( const auto &sa : type->special_attacks ) {
        const std::string &aname = sa.first;
        if( special_attacks.find( aname ) == special_attacks.end() ) {
            auto &entry = special_attacks[aname];
            ccb::sim::WorldRuntime *const world = mon.world();
            dialogue d( talker::create( &mon ),
                        ( world != nullptr && world->primary_avatar() != nullptr ) ?
                        talker::create( world->primary_avatar() ) :
                        std::make_unique<talker>() );
            d.bind_world( world );
            entry.cooldown = ccb::sim::random::range( world, 0, sa.second->cooldown.evaluate( d ) );
        }
    }
}

void load_monster_lifecycle_fields( monster &mon, const JsonObject &data, const mtype *type,
                                    bool &upgrades, int &upgrade_time,
                                    bool &reproduces, std::optional<time_point> &baby_timer,
                                    bool &biosignatures, std::optional<time_point> &biosig_timer )
{
    upgrades = data.get_bool( "upgrades", type->upgrades && ( type->half_life || type->age_grow ) );
    upgrade_time = data.get_int( "upgrade_time", -1 );

    reproduces = data.get_bool( "reproduces",
                                type->reproduces && type->baby_timer &&
                                !mon.has_flag( mon_flag_NO_BREED ) );
    baby_timer.reset();
    data.read( "baby_timer", baby_timer );
    if( baby_timer && *baby_timer == calendar::before_time_starts ) {
        baby_timer.reset();
    } else if( reproduces && type->baby_timer && !baby_timer ) {
        mon.init_baby_timer_if_unset();
    }

    biosignatures = data.get_bool( "biosignatures", type->biosignatures );
    biosig_timer.reset();
    data.read( "biosig_timer", biosig_timer );
    if( biosig_timer && *biosig_timer == calendar::before_time_starts ) {
        biosig_timer.reset();
    }
}

void load_monster_mission_ids( const JsonObject &data, std::set<int> &mission_ids )
{
    if( data.has_member( "mission_ids" ) ) {
        data.read( "mission_ids", mission_ids );
    } else if( data.has_member( "mission_id" ) ) {
        const int mission_id = data.get_int( "mission_id" );
        if( mission_id > 0 ) {
            mission_ids = { mission_id };
        } else {
            mission_ids.clear();
        }
    }
}

void load_monster_pet_equipment( monster &mon, const JsonObject &data )
{
    if( !data.has_array( "pet_equipment" ) ) {
        return;
    }
    JsonArray equipment_entries = data.get_array( "pet_equipment" );
    while( equipment_entries.has_more() ) {
        JsonObject entry = equipment_entries.next_object();
        const pet_slot_id slot( entry.get_string( "slot" ) );
        item equipment;
        equipment.deserialize( entry.get_member( "item" ) );
        if( !slot.is_valid() || !ccb::domains::creatures::equip_pet_equipment( mon,  slot, equipment ) ) {
            // Preserve equipment from removed or incompatible mods instead of deleting it.
            mon.inv.push_back( std::move( equipment ) );
        }
    }
}

} // namespace

namespace
{
void load_legacy_monster_location( monster &mon, const JsonObject &data,
                                   std::optional<tripoint_abs_ms> &goal,
                                   tripoint_abs_ms &wander_pos )
{
    const tripoint_bub_ms legacy_pos = ccb::internal::savegame_split::read_legacy_creature_pos( data );
    tripoint_bub_ms wand;
    data.read( "wandx", wand.x() );
    data.read( "wandy", wand.y() );
    data.read( "wandz", wand.z() );
    if( mon.world() != nullptr && mon.world()->active_map_context() != nullptr ) {
        const map &here = mon.world()->current_map();
        mon.set_pos_abs_only( ccb::domains::maps::get_abs( here, legacy_pos ) );
        wander_pos = ccb::domains::maps::get_abs( here, wand );
    }
    tripoint_rel_ms destination;
    data.read( "destination", destination );
    if( destination != tripoint_rel_ms::zero ) {
        goal = mon.pos_abs() + destination;
    }
}
} // namespace

void monster::load( const JsonObject &data )
{
    if( world() != nullptr && data.world() == nullptr ) {
        data.bind_world( world() );
    } else if( world() == nullptr && data.world() != nullptr ) {
        bind_world( data.world() );
    }
    data.read( "weather_body_temperature_c", weather_body_temperature_c );
    data.read( "weather_exposure_initialized", weather_exposure_initialized );
    data.read( "last_weather_update", last_weather_update );
    if( !weather_exposure_initialized ) {
        // Older ambient spawns may have never caught up with world weather.
        last_weather_update = std::min( calendar::start_of_cataclysm_for( world() ),
                                        calendar::now( world() ) );
        weather_exposure_initialized = true;
    }
    Creature::load( data );

    int64_t loaded_uid = 0;
    if( data.read( "uid", loaded_uid ) ) {
        uid_.deserialize( loaded_uid );
        if( world() != nullptr ) {
            ccb::domains::game::observe_monster_uid( *world(), uid_.get_value() );
        }
    }

    // TEMPORARY until 0.G
    if( !data.has_member( "location" ) ) {
        load_legacy_monster_location( *this, data, goal, wander_pos );
    }

    const mtype_id montype( data.get_string( "typeid", "invalid*type" ) );
    if( montype.is_valid() ) {
        type = &montype.obj();
    } else { // type is invalid (monster deleted from data - replace with something neutral)
        type = &mon_breather.obj();
        DebugLog( D_WARNING, DC_ALL ) << "mtype '" << montype.str() << "' is invalid, set to mon_breather";
    }

    data.read( "unique_name", unique_name );
    data.read( "nickname", nickname );
    data.read( "goal", goal );
    data.read( "provocative_sound", provocative_sound );
    data.read( "wandf", wandf );
    data.read( "wander_pos", wander_pos );
    if( data.has_int( "next_patrol_point" ) ) {
        data.read( "next_patrol_point", next_patrol_point );
        data.read( "patrol_route", patrol_route );
    }
    read_optional_monster_item( data, "tied_item", tied_item );
    read_optional_monster_item( data, "tack_item", tack_item );
    read_optional_monster_item( data, "armor_item", armor_item );
    read_optional_monster_item( data, "storage_item", storage_item );
    read_optional_monster_item( data, "battery_item", battery_item );
    data.read( "hp", hp );

    load_monster_special_attacks( *this, data, type, special_attacks );

    int saved_friendly = friendly;
    data.read( "friendly", saved_friendly );
    friendly = saved_friendly;
    load_monster_mission_ids( data, mission_ids );
    data.read( "mission_fused", mission_fused );
    data.read( "no_extra_death_drops", no_extra_death_drops );
    data.read( "dead", dead );
    data.read( "anger", anger );
    data.read( "morale", morale );
    data.read( "hallucination", hallucination );
    data.read( "aggro_character", aggro_character );
    data.read( "fish_population", fish_population );
    std::optional<time_duration> summon_time_limit;
    data.read( "summon_time_limit", summon_time_limit );
    if( summon_time_limit ) {
        set_summon_time( *summon_time_limit );
    }

    load_monster_lifecycle_fields( *this, data, type, upgrades, upgrade_time, reproduces,
                                   baby_timer, biosignatures, biosig_timer );

    data.read( "udder_timer", udder_timer );
    data.read( "times_combatted_player", times_combatted_player );
    horde_attraction = static_cast<monster_horde_attraction>( data.get_int( "horde_attraction", 0 ) );

    data.read( "inv", inv );
    load_monster_pet_equipment( *this, data );
    data.read( "dissectable_inv", dissectable_inv );
    data.read( "dragged_foe_id", dragged_foe_id );
    data.read( "ammo", ammo );

    const mfaction_str_id mfac( data.get_string( "faction", "invalid*faction" ) );
    if( mfac.is_valid() ) {
        faction = mfac;
    } else {
        faction = monfaction_factionless;
        DebugLog( D_WARNING, DC_ALL ) << "mfaction " << mfac.str() << "' is invalid, set to factionless";
    }

    data.read( "mounted_player_id", mounted_player_id );
    data.read( "path", path );
    data.read( "grabbed_limbs", grabbed_limbs );

    // Material filtering left some zombies at the default body temperature without cooling.
    if( data.get_int( "weather_exposure_version", 0 ) < 2 &&
        type->in_species( species_id( "ZOMBIE" ) ) &&
        !made_of_any( Creature::cmat_flesh ) &&
        weather_body_temperature_c == 20.0 && !ccb::domains::creatures::is_weather_frozen( *this ) ) {
        weather_exposure_initialized = false;
    }

    ensure_uid();
}

/*
 * Save, json ed; serialization that won't break as easily. In theory.
 */
void monster::serialize( JsonOut &json ) const
{
    json.start_object();
    // This must be after the json object has been started, so any super class
    // puts their data into the same json object.
    store( json );
    json.end_object();
}

void monster::store( JsonOut &json ) const
{
    json.member( "weather_exposure_version", 2 );
    json.member( "weather_body_temperature_c", weather_body_temperature_c );
    json.member( "weather_exposure_initialized", weather_exposure_initialized );
    json.member( "last_weather_update", last_weather_update );
    Creature::store( json );
    json.member( "uid", uid_ );
    json.member( "typeid", type->id );
    json.member( "unique_name", unique_name );
    json.member( "nickname", nickname );
    json.member( "goal", goal );
    json.member( "wander_pos", wander_pos );
    json.member( "wandf", wandf );
    json.member( "provocative_sound", provocative_sound );
    if( !patrol_route.empty() ) {
        json.member( "patrol_route", patrol_route );
        json.member( "next_patrol_point", next_patrol_point );
    }
    json.member( "hp", hp );
    json.member( "special_attacks", special_attacks );
    json.member( "friendly", static_cast<int>( friendly ) );
    json.member( "fish_population", fish_population );
    json.member( "faction", faction.id().str() );
    json.member( "mission_ids", mission_ids );
    json.member( "mission_fused", mission_fused );
    json.member( "no_extra_death_drops", no_extra_death_drops );
    json.member( "dead", dead );
    json.member( "anger", anger );
    json.member( "morale", morale );
    json.member( "hallucination", hallucination );
    json.member( "aggro_character", aggro_character );
    if( tied_item ) {
        json.member( "tied_item", *tied_item );
    }
    if( tack_item ) {
        json.member( "tack_item", *tack_item );
    }
    if( armor_item ) {
        json.member( "armor_item", *armor_item );
    }
    if( storage_item ) {
        json.member( "storage_item", *storage_item );
    }
    if( !custom_pet_equipment.empty() ) {
        json.member( "pet_equipment" );
        json.start_array();
        for( const auto &[slot, equipment] : custom_pet_equipment ) {
            if( equipment ) {
                json.start_object();
                json.member( "slot", slot.str() );
                json.member( "item", *equipment );
                json.end_object();
            }
        }
        json.end_array();
    }
    if( battery_item ) {
        json.member( "battery_item", *battery_item );
    }
    json.member( "ammo", ammo );
    json.member( "underwater", underwater );
    json.member( "upgrades", upgrades );
    json.member( "upgrade_time", upgrade_time );
    json.member( "reproduces", reproduces );
    json.member( "baby_timer", baby_timer );
    json.member( "biosignatures", biosignatures );
    json.member( "biosig_timer", biosig_timer );
    json.member( "udder_timer", udder_timer );
    json.member( "times_combatted_player", times_combatted_player );

    if( horde_attraction > MHA_NULL && horde_attraction < NUM_MONSTER_HORDE_ATTRACTION ) {
        json.member( "horde_attraction", horde_attraction );
    }
    json.member( "inv", inv );
    json.member( "dissectable_inv", dissectable_inv );

    json.member( "dragged_foe_id", dragged_foe_id );
    // storing the rider
    json.member( "mounted_player_id", mounted_player_id );

    // store grabbed limbs
    json.member( "grabbed_limbs", grabbed_limbs );
}

void mon_special_attack::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "cooldown", cooldown );
    json.member( "enabled", enabled );
    json.end_object();
}
