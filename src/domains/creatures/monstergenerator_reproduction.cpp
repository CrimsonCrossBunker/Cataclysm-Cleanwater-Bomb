#include "domains/creatures/mtype.h"

#include <string>

#include "domains/creatures/monstergenerator_split_internal.h"
#include "domains/systems/calendar.h"
#include "domains/systems/debug.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/type_id.h"

namespace ccb::internal::monstergenerator_split
{

void load_mtype_upgrades_and_reproduction( mtype &mon, const JsonObject &jo )
{
    // Disable upgrading when JSON contains `"upgrades": false`, but fallback to the
    // normal behavior (including error checking) if "upgrades" is not boolean or not `false`.
    if( jo.has_bool( "upgrades" ) && !jo.get_bool( "upgrades" ) ) {
        mon.upgrade_group = mongroup_id::NULL_ID();
        mon.upgrade_into = mtype_id::NULL_ID();
        mon.upgrades = false;
        mon.upgrade_null_despawn = false;
    } else if( jo.has_member( "upgrades" ) ) {
        JsonObject up = jo.get_object( "upgrades" );
        optional( up, mon.was_loaded, "half_life", mon.half_life, -1 );
        optional( up, mon.was_loaded, "age_grow", mon.age_grow, -1 );
        if( up.has_string( "into_group" ) ) {
            if( up.has_string( "into" ) ) {
                jo.throw_error_at( "upgrades", "Cannot specify both into_group and into." );
            }
            mandatory( up, mon.was_loaded, "into_group", mon.upgrade_group,
                       string_id_reader<::MonsterGroup> {} );
            mon.upgrade_into = mtype_id::NULL_ID();
        } else if( up.has_string( "into" ) ) {
            mandatory( up, mon.was_loaded, "into", mon.upgrade_into, string_id_reader<::mtype> {} );
            mon.upgrade_group = mongroup_id::NULL_ID();
        }
        bool multi = !!mon.upgrade_multi_range;
        optional( up, mon.was_loaded, "multiple_spawns", multi, false );
        if( multi && jo.has_bool( "multiple_spawns" ) ) {
            mandatory( up, mon.was_loaded, "spawn_range", mon.upgrade_multi_range );
        } else if( multi ) {
            optional( up, mon.was_loaded, "spawn_range", mon.upgrade_multi_range );
        } else {
            jo.get_int( "spawn_range", 0 ); // ignore if defined
        }
        optional( up, mon.was_loaded, "despawn_when_null", mon.upgrade_null_despawn, false );
        mon.upgrades = true;
    }

    //Reproduction
    if( jo.has_member( "reproduction" ) ) {
        JsonObject repro = jo.get_object( "reproduction" );
        optional( repro, mon.was_loaded, "baby_count", mon.baby_count, -1 );
        if( repro.has_int( "baby_timer" ) ) {
            mon.baby_timer = time_duration::from_days( repro.get_int( "baby_timer" ) );
        } else if( repro.has_string( "baby_timer" ) ) {
            mon.baby_timer = read_from_json_string<time_duration>( repro.get_member( "baby_timer" ),
                             time_duration::units );
        }

        if( repro.has_object( "baby_type" ) ) {
            JsonObject jo_type = repro.get_object( "baby_type" );
            if( jo_type.has_member( "baby_monster" ) ) {
                mandatory( jo_type, mon.was_loaded, "baby_monster", mon.baby_type.baby_monster );
                mon.baby_type.baby_monster_group = mongroup_id::NULL_ID();
                mon.baby_type.baby_egg = itype_id::NULL_ID();
                mon.baby_type.baby_egg_group = item_group_id::NULL_ID();
            } else if( jo_type.has_member( "baby_monster_group" ) ) {
                mandatory( jo_type, mon.was_loaded, "baby_monster_group", mon.baby_type.baby_monster_group );
                mon.baby_type.baby_monster = mtype_id::NULL_ID();
                mon.baby_type.baby_egg = itype_id::NULL_ID();
                mon.baby_type.baby_egg_group = item_group_id::NULL_ID();
            } else if( jo_type.has_member( "baby_egg" ) ) {
                mandatory( jo_type, mon.was_loaded, "baby_egg", mon.baby_type.baby_egg );
                mon.baby_type.baby_monster = mtype_id::NULL_ID();
                mon.baby_type.baby_monster_group = mongroup_id::NULL_ID();
                mon.baby_type.baby_egg_group = item_group_id::NULL_ID();
            } else if( jo_type.has_member( "baby_egg_group" ) ) {
                mandatory( jo_type, mon.was_loaded, "baby_egg_group", mon.baby_type.baby_egg_group );
                mon.baby_type.baby_monster = mtype_id::NULL_ID();
                mon.baby_type.baby_monster_group = mongroup_id::NULL_ID();
                mon.baby_type.baby_egg = itype_id::NULL_ID();
            }
            if( jo_type.has_member( "baby_monster" ) + jo_type.has_member( "baby_monster_group" ) +
                jo_type.has_member( "baby_egg" ) + jo_type.has_member( "baby_egg_group" ) > 1 ) {
                debugmsg( "Reproduction has more than one baby_type defined, which is prohibited" );
            }
            mon.reproduces = true;
        }
    }

    if( jo.has_member( "baby_flags" ) ) {
        mon.baby_flags.clear();
        for( const std::string line : jo.get_array( "baby_flags" ) ) {
            mon.baby_flags.push_back( line );
        }
    }

    if( jo.has_member( "biosignature" ) ) {
        JsonObject biosig = jo.get_object( "biosignature" );
        if( biosig.has_int( "biosig_timer" ) ) {
            mon.biosig_timer = time_duration::from_days( biosig.get_int( "biosig_timer" ) );
        } else if( biosig.has_string( "biosig_timer" ) ) {
            mon.biosig_timer = read_from_json_string<time_duration>( biosig.get_member( "biosig_timer" ),
                               time_duration::units );
        }

        optional( biosig, mon.was_loaded, "biosig_item", mon.biosig_item,
                  string_id_reader<::itype> {}, itype_id::NULL_ID() );
        mon.biosignatures = true;
    }
}

} // namespace ccb::internal::monstergenerator_split
