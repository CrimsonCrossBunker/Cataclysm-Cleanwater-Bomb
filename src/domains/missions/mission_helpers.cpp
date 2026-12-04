#include "domains/missions/mission_internal.h"

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "basecamp.h"
#include "cata_utility.h"
#include "coordinates.h"
#include "debug.h"
#include "enum_conversions.h"
#include "flexbuffer_json.h"
#include "json.h"
#include "npc.h"
#include "overmapbuffer.h"
#include "point.h"
#include "game.h"
#include "sim/world/world_runtime.h"
#include "skill.h"
#include "translation.h"
#include "type_id.h"

static const skill_id skill_bashing( "bashing" );
static const skill_id skill_cutting( "cutting" );
static const skill_id skill_dodge( "dodge" );
static const skill_id skill_gun( "gun" );
static const skill_id skill_melee( "melee" );
static const skill_id skill_stabbing( "stabbing" );
static const skill_id skill_survival( "survival" );
static const skill_id skill_unarmed( "unarmed" );

//  Legacy faction camp mission strings used to translate tasks in progress when upgrading.
static const std::string camp_upgrade_npc_string = "_faction_upgrade_camp";
static const std::string camp_upgrade_expansion_npc_string = "_faction_upgrade_exp_";

namespace io
{

template<>
std::string enum_to_string<mission_kind>( mission_kind data )
{
    switch( data ) {
        // *INDENT-OFF*
        case mission_kind::No_Mission: return "No_Mission";
        case mission_kind::Scavenging_Patrol_Job: return "Scavenging_Patrol_Job";
        case mission_kind::Scavenging_Raid_Job: return "Scavenging_Raid_Job";
        case mission_kind::Hospital_Raid_Job: return "Hospital_Raid_Job";
        case mission_kind::Menial_Job: return "Menial_Job";
        case mission_kind::Carpentry_Job: return "Carpentry_Job";
        case mission_kind::Forage_Job: return "Forage_Job";
        case mission_kind::Caravan_Commune_Center_Job: return "Caravan_Commune_Center_Job";
        case mission_kind::Camp_Distribute_Food: return "Camp_Distribute_Food";
		case mission_kind::Camp_Determine_Leadership: return "Camp_Determine_Leadership";
		case mission_kind::Camp_Have_Meal: return "Camp_Have_Meal";
        case mission_kind::Camp_Hide_Mission: return "Camp_Hide_Mission";
        case mission_kind::Camp_Reveal_Mission: return "Camp_Reveal_Mission";
        case mission_kind::Camp_Assign_Jobs: return "Camp_Assign_Jobs";
        case mission_kind::Camp_Assign_Workers: return "Camp_Assign_Workers";
        case mission_kind::Camp_Abandon: return "Camp_Abandon";
        case mission_kind::Camp_Upgrade: return "Camp_Upgrade";
        case mission_kind::Camp_Emergency_Recall: return "Camp_Emergency_Recall";
        case mission_kind::Camp_Crafting: return "Camp_Crafting";
        case mission_kind::Camp_Gather_Materials: return "Camp_Gather_Materials";
        case mission_kind::Camp_Collect_Firewood: return "Camp_Collect_Firewood";
        case mission_kind::Camp_Menial: return "Camp_Menial";
        case mission_kind::Camp_Survey_Field: return "Camp_Survey_Field";
        case mission_kind::Camp_Survey_Expansion: return "Camp_Survey_Expansion";
        case mission_kind::Camp_Cut_Logs: return "Camp_Cut_Logs";
        case mission_kind::Camp_Clearcut: return "Camp_Clearcut";
        case mission_kind::Camp_Setup_Hide_Site: return "Camp_Setup_Hide_Site";
        case mission_kind::Camp_Relay_Hide_Site: return "Camp_Relay_Hide_Site";
        case mission_kind::Camp_Foraging: return "Camp_Foraging";
        case mission_kind::Camp_Trapping: return "Camp_Trapping";
        case mission_kind::Camp_Hunting: return "Camp_Hunting";
        case mission_kind::Camp_OM_Fortifications: return "Camp_OM_Fortifications";
        case mission_kind::Camp_Recruiting: return "Camp_Recruiting";
        case mission_kind::Camp_Scouting: return "Camp_Scouting";
        case mission_kind::Camp_Combat_Patrol: return "Camp_Combat_Patrol";
        case mission_kind::Camp_Plow: return "Camp_Plow";
        case mission_kind::Camp_Plant: return "Camp_Plant";
        case mission_kind::Camp_Harvest: return "Camp_Harvest";
        // *INDENT-ON*
        case mission_kind::last_mission_kind:
            break;
    }
    cata_fatal( "Invalid event_type" );
}

} // namespace io

namespace ccb::internal::mission_split
{

static const std::array < miss_data, Camp_Harvest + 1 > miss_info = { {
        {
            //  No_Mission
            "",
            no_translation( "" )
        },
        {
            "Scavenging_Patrol_Job",
            no_translation( "" )
        },
        {
            "Scavenging_Raid_Job",
            no_translation( "" )
        },
        {
            "Hospital_Raid_Job",
            no_translation( "" )
        },
        {
            "Menial_Job",
            no_translation( "" )
        },
        {
            "Carpentry_Job",
            no_translation( "" )
        },
        {
            "Forage_Job",
            no_translation( "" )
        },
        {
            "Caravan_Commune_Center_Job",
            no_translation( "" )
        },
        //  Faction camp missions
        {
            "Camp_Distribute_Food",
            no_translation( "" )
        },
        {
            "Camp_Determine_Leadership",
            no_translation( "" )
        },
        {
            "Camp_Have_Meal",
            no_translation( "" )
        },
        {
            "Hide_Mission",
            no_translation( "" )
        },
        {
            "Reveal_Mission",
            no_translation( "" )
        },
        {
            "Camp_Assign_Jobs",
            no_translation( "" )
        },
        {
            "Camp_Assign_Workers",
            no_translation( "" )
        },
        {
            "Camp_Abandon",
            no_translation( "" )
        },
        {
            "Camp_Upgrade ",  //  Want to add the blueprint after the space
            to_translation( "Working to expand your camp!\n" )
        },
        {
            "Camp_Emergency_Recall",
            to_translation( "Lost in the ether!\n" )
        },
        {
            "Camp_Crafting ",  //  Want to add the recipe after the space
            to_translation( "Busy crafting!\n" )
        },
        {
            "Camp_Gather_Materials",
            to_translation( "Searching for materials to upgrade the camp.\n" )
        },
        {
            "Camp_Collect_Firewood",
            to_translation( "Searching for firewood.\n" )
        },
        {
            "Camp_Menial",
            to_translation( "Performing menial labor…\n" )
        },
        {
            "Camp_Survey_Field",
            to_translation( "Surveying for suitable fields…\n" )
        },
        {
            "Camp_Survey_Expansion",
            to_translation( "Surveying for expansion…\n" )
        },
        {
            "Camp_Cut_Logs",
            to_translation( "Cutting logs in the woods…\n" )
        },
        {
            "Camp_Clearcut",
            to_translation( "Clearing a forest…\n" )
        },
        {
            "Camp_Setup_Hide_Site",
            to_translation( "Setting up a hide site…\n" )
        },
        {
            "Camp_Relay_Hide_Site",
            to_translation( "Transferring gear to a hide site…\n" )
        },
        {
            "Camp Foraging",
            to_translation( "Foraging for edible plants.\n" )
        },
        {
            "Camp_Trapping",
            to_translation( "Trapping Small Game.\n" )
        },
        {
            "Camp_Hunting",
            to_translation( "Hunting large animals.\n" )
        },
        {
            "Camp_OM_Fortifications",
            to_translation( "Constructing fortifications…\n" )
        },
        {
            "Camp_Recruiting",
            to_translation( "Searching for recruits.\n" )
        },
        {
            "Camp_Scouting",
            to_translation( "Scouting the region.\n" )
        },
        {
            "Camp_Combat Patrol",
            to_translation( "Patrolling the region.\n" )
        },
        {
            "Camp_Plow",
            to_translation( "Working to plow your fields!\n" )
        },
        {
            "Camp_Plant",
            to_translation( "Working to plant your fields!\n" )
        },
        {
            "Camp_Harvest",
            to_translation( "Working to harvest your fields!\n" )
        }
    }
};

const std::array < miss_data, Camp_Harvest + 1 > &get_miss_info()
{
    return miss_info;
}

int scavenging_combat_skill( npc &p, int bonus, bool guns )
{
    // the following doxygen aliases do not yet exist. this is marked for future reference
    ///\EFFECT_MELEE_NPC affects scavenging_patrol results
    ///\EFFECT_SURVIVAL_NPC affects scavenging_patrol results
    ///\EFFECT_BASHING_NPC affects scavenging_patrol results
    ///\EFFECT_CUTTING_NPC affects scavenging_patrol results
    ///\EFFECT_GUN_NPC affects scavenging_patrol results
    ///\EFFECT_STABBING_NPC affects scavenging_patrol results
    ///\EFFECT_UNARMED_NPC affects scavenging_patrol results
    ///\EFFECT_DODGE_NPC affects scavenging_patrol results
    return bonus + p.get_skill_level( skill_melee ) + .5 * p.get_skill_level( skill_survival ) +
           p.get_skill_level( skill_bashing ) + p.get_skill_level( skill_cutting ) +
           ( guns ? p.get_skill_level( skill_gun ) : 0 ) + p.get_skill_level( skill_stabbing ) +
           p.get_skill_level( skill_unarmed ) + p.get_skill_level( skill_dodge );
}

} // namespace ccb::internal::mission_split

std::string action_of( mission_kind kind )
{
    return ccb::internal::mission_split::get_miss_info()[kind].action.translated();
}

bool is_equal( const mission_id &first, const mission_id &second )
{
    return first.id == second.id &&
           first.parameters == second.parameters &&
           first.mapgen_args == second.mapgen_args &&
           first.dir == second.dir;
}

void reset_miss_id( mission_id &miss_id )
{
    miss_id = {};
}

void mission_id::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member_as_string( "id", id );
    jsout.member( "parameters", parameters );
    jsout.member( "mapgen_args", mapgen_args );
    jsout.member( "dir", dir );
    jsout.end_object();
}

void mission_id::deserialize( const JsonValue &val )
{
    const auto &miss_info = ccb::internal::mission_split::get_miss_info();
    *this = { No_Mission, "", {}, std::nullopt };
    if( val.test_object() ) {
        JsonObject obj = val.get_object();
        obj.read( "id", id );
        obj.read( "parameters", parameters );
        obj.read( "mapgen_args", mapgen_args );
        obj.read( "dir", dir );
    } else if( val.test_string() ) {
        // Legacy values are stored as a string where the pieces need to be
        // parsed out.  Replaced during 0.G.
        std::string str = val.get_string();
        size_t id_size = str.length();

        if( id_size == 0 ) {
            return;
        }

        for( const auto &direction : base_camps::all_directions ) {
            if( string_ends_with( str, direction.second.id ) ) {
                dir = direction.first;
                id_size = str.length() - direction.second.id.length();
                break;
            }
        }

        std::string st = str.substr( 0, id_size );

        for( int i = No_Mission + 1; i <= Camp_Harvest; i++ ) {
            if( st.length() >= miss_info[i].serialize_id.length() &&
                st.substr( 0, miss_info[i].serialize_id.length() ) == miss_info[i].serialize_id ) {
                if( st.length() == miss_info[i].serialize_id.length() ) {
                    id = static_cast<mission_kind>( i );
                    return;
                } else {
                    id = static_cast<mission_kind>( i );
                    parameters = st.substr( miss_info[i].serialize_id.length() );
                    return;
                }
            }
        }

        // Even older legacy definition matching (replaced during 0.F)
        if( str == "_scavenging_patrol" ) {
            id = Scavenging_Patrol_Job;
        } else if( str == "_scavenging_raid" ) {
            id = Scavenging_Raid_Job;
        } else if( str == "_labor" ) {
            id = Menial_Job;
        } else if( str == "_carpenter" ) {
            id = Carpentry_Job;
        } else if( str == "_forage" ) {
            id = Forage_Job;
        } else if( str == "_commune_refugee_caravan" ) {
            id = Caravan_Commune_Center_Job;
        }
        //  The farm field actions do not result in npc missions

        else if( string_ends_with( str, camp_upgrade_npc_string ) ) {  //  blueprint + id
            id = Camp_Upgrade;
            parameters = str.substr( 0, str.length() - camp_upgrade_npc_string.length() );
            dir = base_camps::base_dir;
        }  //  Camp_Emergency_Recall is an immediate action, and so isn't serialized

        else if( st == "_faction_camp_crafting_" ) { //  id + dir
            id = Camp_Crafting;
            dir = base_camps::base_dir;
        } else if( str == "_faction_camp_gathering" ) {
            id = Camp_Gather_Materials;
            dir = base_camps::base_dir;
        } else if( str == "_faction_camp_firewood" ) {
            id = Camp_Collect_Firewood;
            dir = base_camps::base_dir;
        } else if( str == "_faction_camp_menial" ) {
            id = Camp_Menial;
            dir = base_camps::base_dir;
        } else if( str == "_faction_camp_field" ) {
            id = Camp_Survey_Field;
            dir = base_camps::base_dir;
        } else if( str == "_faction_camp_expansion" ) {
            id = Camp_Survey_Expansion;
            dir = base_camps::base_dir;
        } else if( str == "_faction_camp_cut_log" ) {
            id = Camp_Cut_Logs;
            dir = base_camps::base_dir;
        } else if( str == "_faction_camp_clearcut" ) {
            id = Camp_Clearcut;
            dir = base_camps::base_dir;
        } else if( str == "_faction_camp_hide_site" ) {
            id = Camp_Setup_Hide_Site;
            dir = base_camps::base_dir;
        } else if( str == "_faction_camp_hide_trans" ) {
            id = Camp_Relay_Hide_Site;
            dir = base_camps::base_dir;
        } else if( str == "_faction_camp_foraging" ) {
            id = Camp_Foraging;
            dir = base_camps::base_dir;
        } else if( str == "_faction_camp_trapping" ) {
            id = Camp_Trapping;
            dir = base_camps::base_dir;
        } else if( str == "_faction_camp_hunting" ) {
            id = Camp_Hunting;
            dir = base_camps::base_dir;
        } else if( str == "_faction_camp_om_fortifications" ) {
            //  This legacy mission version hides the blueprint as a mission role rather than a string component
            id = Camp_OM_Fortifications;
            dir = base_camps::base_dir;
        } else if( str == "_faction_camp_recruit_0" ) {
            id = Camp_Recruiting;
            dir = base_camps::base_dir;
        } else if( str == "_faction_camp_scout_0" ) {
            id = Camp_Scouting;
            dir = base_camps::base_dir;
        } else if( str == "_faction_camp_combat_0" ) {
            id = Camp_Combat_Patrol;
            dir = base_camps::base_dir;
        } else if( id_size >= camp_upgrade_expansion_npc_string.length() &&
                   st.substr( id_size - camp_upgrade_expansion_npc_string.length() ) ==
                   camp_upgrade_expansion_npc_string ) { // blueprint + id + dir
            id = Camp_Upgrade;
            parameters = st.substr( 0, id_size - camp_upgrade_expansion_npc_string.length() );
        } else if( st == "_faction_exp_kitchen_cooking_" ||   // id + dir
                   st == "_faction_exp_blacksmith_crafting_" ||
                   st == "_faction_exp_farm_crafting_" ) {
            id = Camp_Crafting;
        } else if( st == "_faction_exp_plow_" ) {             // id + dir
            id = Camp_Plow;
        } else if( st == "_faction_exp_plant_" ) {            // id + dir
            id = Camp_Plant;
        } else if( st == "_faction_exp_harvest_" ) {          // id + dir
            id = Camp_Harvest;
        }

        if( id == No_Mission ) {
            debugmsg(
                "Unrecognized npc mission id string encountered: '%s'", str );
        }
    } else {
        debugmsg( "Mission id in JSON should be either a string or object, but was neither" );
    }
}

bool is_equal( const ui_mission_id &first, const ui_mission_id &second )
{
    return first.ret == second.ret &&
           is_equal( first.id, second.id );
}

mission_data::mission_data()
{
    for( int tab_num = base_camps::TAB_MAIN; tab_num != base_camps::TAB_NW + 3; tab_num++ ) {
        std::vector<mission_entry> k;
        entries.push_back( k );
    }
}

void mission_data::add_return( const mission_id &id, const std::string &name_display,
                               const std::string &text, bool possible )
{
    add( { id, true }, name_display, text, true, possible );
}

void mission_data::add_start( const mission_id &id, const std::string &name_display,
                              const std::string &text, bool possible )
{
    add( { id, false }, name_display, text, false, possible );
}

void mission_data::add( const ui_mission_id &id, const std::string &name_display,
                        const std::string &text,
                        bool priority, bool possible )
{
    const ccb::sim::WorldRuntime *const wr =
        world() != nullptr ? world() :
        // WAVE2-CROSS-SHARD: callers construct/add missions before bind_world() (e.g. iexamine_terrain_traps.cpp, tests).
        ( g != nullptr ? &g->runtime() : nullptr );
    add( wr, id, name_display, text, priority, possible );
}

void mission_data::add( const ccb::sim::WorldRuntime *const world_arg,
                        const ui_mission_id &id, const std::string &name_display,
                        const std::string &text,
                        bool priority, bool possible )
{
    if( world_arg != nullptr && world_arg->primary_character() != nullptr &&
        world_arg->overmaps() != nullptr ) {
        Character &player_character = world_arg->player();
        overmapbuffer &omb = *world_arg->overmaps();
        std::optional<basecamp *> bcp = omb.find_camp(
                                            player_character.pos_abs_omt().xy() );
        if( bcp.has_value() && bcp.value()->is_hidden( id ) ) {
            return;
        }
    }

    mission_entry miss;
    miss.id = id;
    if( name_display.empty() ) {  //  Poorly designed if this is the case. Do it properly...
        miss.name_display = ccb::internal::mission_split::get_miss_info()[id.id.id].serialize_id;
    } else {
        miss.name_display = name_display;
    }
    miss.text = text;
    miss.priority = priority;
    miss.possible = possible;

    if( priority ) {
        entries[0].push_back( miss );
    }
    if( !possible ) {
        entries[10].push_back( miss );
    }
    const point_rel_omt direction = id.id.dir ? *id.id.dir : base_camps::base_dir;
    const int tab_order = base_camps::all_directions.at( direction ).tab_order;
    entries[tab_order + 1].emplace_back( miss );
}
