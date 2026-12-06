#include "domains/missions/mission_internal.h"

#include <cstdlib>
#include <optional>
#include <string>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/npc/npc.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "sim/prompts/camp_mission_prompt_port.h"
#include "sim/world/world_runtime.h"

static const trait_id trait_NPC_MISSION_LEV_1( "NPC_MISSION_LEV_1" );

static const std::string var_SCAVENGER_HOSPITAL_RAID =
    "mission_tacoma_ranch_scavenger_hospital_raid";

static const std::string omt_evac_center_18 = "evac_center_18";
static const std::string omt_ranch_camp_63 = "ranch_camp_63";

static const std::string return_ally_question_string =
    "\n\nDo you wish to bring your allies back into your party?";

namespace talk_function
{
static void scavenger_patrol( mission_data &mission_key, npc &p );
static void scavenger_raid( mission_data &mission_key, npc &p );
static void hospital_raid( mission_data &mission_key, npc &p );
static void commune_menial( mission_data &mission_key, npc &p );
static void commune_carpentry( mission_data &mission_key, npc &p );
static void commune_forage( mission_data &mission_key, npc &p );
static void commune_refuge_caravan( mission_data &mission_key, npc &p );
static bool handle_outpost_mission( const mission_entry &cur_key, npc &p );
} // namespace talk_function

void talk_function::companion_mission( npc &p )
{
    mission_data mission_key;
    mission_key.bind_world( p.world() );

    std::string role_id = p.companion_mission_role_id;
    const tripoint_abs_omt omt_pos = p.pos_abs_omt();
    std::string title = _( "Outpost Missions" );
    if( role_id == "SCAVENGER" ) {
        title = _( "Junk Shop Missions" );
        scavenger_patrol( mission_key, p );
        if( p.has_trait( trait_NPC_MISSION_LEV_1 ) ) {
            scavenger_raid( mission_key, p );
        }

        cata_assert( p.world() != nullptr && p.world()->primary_character() != nullptr );
        Character &player_character = p.world()->player();
        if( player_character.get_value( var_SCAVENGER_HOSPITAL_RAID ).str() == "yes" ) {
            hospital_raid( mission_key, p );
        }
    } else if( role_id == "COMMUNE CROPS" ) {
        title = _( "Agricultural Missions" );
        commune_forage( mission_key, p );
        commune_refuge_caravan( mission_key, p );
    } else if( role_id == "FOREMAN" ) {
        title = _( "Construction Missions" );
        commune_menial( mission_key, p );
        if( p.has_trait( trait_NPC_MISSION_LEV_1 ) ) {
            commune_carpentry( mission_key, p );
        }
    } else if( role_id == "REFUGEE MERCHANT" ) {
        title = _( "Free Merchant Missions" );
        commune_refuge_caravan( mission_key, p );
    } else if( role_id == "PLANT FIELD" ) {
        field_plant( p, omt_ranch_camp_63 );
        return;
    } else if( role_id == "HARVEST FIELD" ) {
        field_harvest( p, omt_ranch_camp_63 );
        return;
    } else {
        return;
    }
    if( ccb::sim::prompts::display_and_choose_mission_opts( mission_key, ccb::protocol::world_coord{ omt_pos.x(), omt_pos.y(), omt_pos.z() }, role_id, title ) ) {
        handle_outpost_mission( mission_key.cur_key, p );
    }
}

void talk_function::scavenger_patrol( mission_data &mission_key, npc &p )
{
    std::string entry = _( "Profit: 20-75 merch\nDanger: Low\nTime: 10 hour missions\n\n"
                           "Assigning one of your allies to patrol the surrounding wilderness "
                           "and isolated buildings presents the opportunity to build survival "
                           "skills while engaging in relatively safe combat against isolated "
                           "creatures." );
    const mission_id miss_id = { Scavenging_Patrol_Job, "", {}, std::nullopt };
    mission_key.add_start( miss_id, _( "Assign Scavenging Patrol" ), entry );
    std::vector<npc_ptr> npc_list = companion_list( p, miss_id );
    if( !npc_list.empty() ) {
        entry = _( "Profit: 20-75 merch\nDanger: Low\nTime: 10 hour missions\n\nPatrol Roster:\n" );
        bool avail = false;

        for( auto &elem : npc_list ) {
            const bool done = calendar::now( p.world() ) >= elem->companion_mission_time + 10_hours;
            avail |= done;
            if( done ) {
                entry += "  " + elem->get_name() + _( " [DONE]\n" );
            } else {
                entry += "  " + elem->get_name() + " [" + std::to_string( to_hours<int>( calendar::now(
                             p.world() ) -
                         elem->companion_mission_time ) ) + _( " hours / 10 hours]\n" );
            }
        }
        if( avail ) {
            entry += _( return_ally_question_string );
        }
        mission_key.add_return( miss_id, _( "Retrieve Scavenging Patrol" ), entry, avail );
    }
}

void talk_function::scavenger_raid( mission_data &mission_key, npc &p )
{
    std::string entry =
        _( "Profit: 50-100 merch, some items\nDanger: Medium\nTime: 10 hour missions\n\n"
       "Scavenging raids target formerly populated areas to loot as many "
       "valuable items as possible before being surrounded by the undead.  "
       "Combat is to be expected and assistance from the rest of the party "
       "can't be guaranteed.  The rewards are greater and there is a chance "
       "of the companion bringing back items." );
    const mission_id miss_id = {Scavenging_Raid_Job, "", {}, std::nullopt};
    mission_key.add_start( miss_id, _( "Assign Scavenging Raid" ), entry );
    std::vector<npc_ptr> npc_list = companion_list( p, miss_id );
    if( !npc_list.empty() ) {
        entry = _( "Profit: 50-100 merch\nDanger: Medium\nTime: 10 hour missions\n\n"
                   "Raid Roster:\n" );
        bool avail = false;

        for( auto &elem : npc_list ) {
            const bool done = calendar::now( p.world() ) >= elem->companion_mission_time + 10_hours;
            avail |= done;
            if( done ) {
                entry += "  " + elem->get_name() + _( " [DONE]\n" );
            } else {
                entry += "  " + elem->get_name() + " [" + std::to_string( to_hours<int>( calendar::now(
                             p.world() ) -
                         elem->companion_mission_time ) ) + _( " hours / 10 hours]\n" );
            }
        }
        if( avail ) {
            entry += _( return_ally_question_string );
        }
        mission_key.add_return( miss_id, _( "Retrieve Scavenging Raid" ), entry, avail );
    }
}

void talk_function::hospital_raid( mission_data &mission_key, npc &p )
{
    const mission_id miss_id = {Hospital_Raid_Job, "", {}, std::nullopt};
    cata_assert( p.world() != nullptr && p.world()->primary_character() != nullptr );
    if( p.world()->player().get_value(
            ccb::internal::mission_split::var_SCAVENGER_HOSPITAL_RAID_STARTED ).str() !=
        "yes" ) {
        const std::string entry_assign =
            _( "Profit: hospital equipment, some items\nDanger: High\nTime: 20 hour mission\n\n"
           "Scavenging raid targeting a hospital to search for hospital equipment and as many "
           "valuable items as possible before being surrounded by the undead.  "
           "Combat is to be expected and assistance from the rest of the party "
           "can't be guaranteed.  This will be an extremely dangerous mission, "
           "so make sure everyone is prepared before they go." );
        mission_key.add_start( miss_id, _( "Assign Hospital Raid" ), entry_assign );
    }
    std::vector<npc_ptr> npc_list = companion_list( p, miss_id );
    if( !npc_list.empty() ) {
        std::string entry_return = _( "Profit: hospital materials\nDanger: High\nTime: 20 hour missions\n\n"
                                      "Raid Roster:\n" );
        bool avail = false;

        for( auto &elem : npc_list ) {
            const bool done = calendar::now( p.world() ) >= elem->companion_mission_time + 20_hours;
            avail |= done;
            if( done ) {
                entry_return += "  " + elem->get_name() + _( " [DONE]\n" );
            } else {
                entry_return += "  " + elem->get_name() + " [" + std::to_string( to_hours<int>( calendar::now(
                                    p.world() ) -
                                elem->companion_mission_time ) ) + _( " hours / 20 hours]\n" );
            }
        }
        if( avail ) {
            entry_return += _( return_ally_question_string );
        }
        mission_key.add_return( miss_id, _( "Retrieve Hospital Raid" ), entry_return, avail );
    }
}

void talk_function::commune_menial( mission_data &mission_key, npc &p )
{
    std::string entry = _( "Profit: 3 merch/hour\nDanger: None\nTime: 1 hour minimum\n\n"
                           "Assigning one of your allies to menial labor is a safe way to teach "
                           "them basic skills and build reputation with the outpost.  Don't expect "
                           "much of a reward though." );
    const mission_id miss_id = {Menial_Job, "", {}, std::nullopt};
    mission_key.add_start( miss_id, _( "Assign Ally to Menial Labor" ), entry );
    std::vector<npc_ptr> npc_list = companion_list( p, miss_id );
    if( !npc_list.empty() ) {
        std::string entry =
            _( "Profit: 3 merch/hour\nDanger: Minimal\nTime: 1 hour minimum\n\nLabor Roster:\n" );
        bool avail = false;

        for( auto &elem : npc_list ) {
            avail |= calendar::now( p.world() ) >= elem->companion_mission_time + 1_hours;
            entry += "  " + elem->get_name() + " [" + std::to_string( to_hours<int>( calendar::now(
                         p.world() ) -
                     elem->companion_mission_time ) ) + _( " hours / 1 hour]\n" );
        }
        if( avail ) {
            entry += _( return_ally_question_string );
        }
        mission_key.add_return( miss_id, _( "Recover Ally from Menial Labor" ),
                                entry, avail );
    }
}

void talk_function::commune_carpentry( mission_data &mission_key, npc &p )
{
    std::string entry = _( "Profit: 5 merch/hour\nDanger: Minimal\nTime: 1 hour minimum\n\n"
                           "Carpentry work requires more skill than menial labor while offering "
                           "modestly improved pay.  It is unlikely that your companions will face "
                           "combat, but there are hazards working on makeshift buildings." );
    const mission_id miss_id = {Carpentry_Job, "", {}, std::nullopt};
    mission_key.add_start( miss_id, _( "Assign Ally to Carpentry Work" ), entry );
    std::vector<npc_ptr>  npc_list = companion_list( p, miss_id );
    if( !npc_list.empty() ) {
        entry = _( "Profit: 5 merch/hour\nDanger: Minimal\nTime: 1 hour minimum\n\nLabor Roster:\n" );
        bool avail = false;

        for( auto &elem : npc_list ) {
            avail |= calendar::now( p.world() ) >= elem->companion_mission_time + 1_hours;
            entry += "  " + elem->get_name() + " [" + std::to_string( to_hours<int>( calendar::now(
                         p.world() ) -
                     elem->companion_mission_time ) ) + _( " hours / 1 hour]\n" );
        }
        if( avail ) {
            entry += _( return_ally_question_string );
        }
        mission_key.add_return( miss_id,
                                _( "Recover Ally from Carpentry Work" ), entry, avail );
    }
}

void talk_function::commune_forage( mission_data &mission_key, npc &p )
{
    std::string entry = _( "Profit: 4 merch/hour\nDanger: Low\nTime: 4 hour minimum\n\n"
                           "Foraging for food involves dispatching a companion to search the "
                           "surrounding wilderness for wild edibles.  Combat will be avoided, but "
                           "encounters with wild animals are to be expected.  The low pay is "
                           "supplemented with the odd item as a reward for particularly large "
                           "hauls." );
    const mission_id miss_id = {Forage_Job, "", {}, std::nullopt};
    mission_key.add_start( miss_id, _( "Assign Ally to Forage for Food" ),
                           entry );
    std::vector<npc_ptr> npc_list = companion_list( p, miss_id );
    if( !npc_list.empty() ) {
        bool avail = false;
        entry = _( "Profit: 4 merch/hour\nDanger: Low\nTime: 4 hour minimum\n\nLabor Roster:\n" );
        for( auto &elem : npc_list ) {
            avail |= calendar::now( p.world() ) >= elem->companion_mission_time + 4_hours;
            entry += "  " + elem->get_name() + " [" + std::to_string( to_hours<int>( calendar::now(
                         p.world() ) -
                     elem->companion_mission_time ) ) + _( " hours / 4 hours]\n" );
        }
        if( avail ) {
            entry += _( return_ally_question_string );
        }
        mission_key.add_return( miss_id, _( "Recover Ally from Foraging" ), entry, avail );
    }
}

void talk_function::commune_refuge_caravan( mission_data &mission_key, npc &p )
{
    std::string entry = _( "Profit: 7 merch/hour\nDanger: High\nTime: UNKNOWN\n\n"
                           "Adding companions to the caravan team increases the likelihood of "
                           "success.  By nature, caravans are extremely tempting targets for "
                           "raiders or hostile groups, so only a strong party is recommended.  The "
                           "rewards are significant for those participating, but are even more "
                           "important for the factions that profit.\n\n"
                           "The commune is sending food to the Free Merchants in the Refugee "
                           "Center as part of a tax and in exchange for skilled labor." );
    mission_id miss_id = {
        Caravan_Commune_Center_Job,
        ccb::internal::mission_split::caravan_commune_center_job_assign_parameter,
        {},
        std::nullopt
    };
    mission_key.add_start( miss_id, _( "Caravan Commune-Refugee Center" ),
                           entry );

    std::vector<npc_ptr> npc_list = companion_list( p, miss_id );
    std::string return_entry = _( "Profit: 7 merch/hour\nDanger: High\nTime: UNKNOWN\n\n"
                                  "\nRoster:\n" );
    bool display_return = false;
    bool ready_return = false;

    if( !npc_list.empty() ) {
        entry = return_entry;
        display_return = true;
        ready_return = true;

        for( auto &elem : npc_list ) {
            const std::string line = "  " + elem->get_name() + _( " [READY TO DEPART]\n" );
            entry += line;
            return_entry += line;
        }
        entry += _( "\n\n"
                    "The caravan will contain two or three additional members "
                    "from the commune, are you ready to depart?" );
        miss_id.parameters = ccb::internal::mission_split::caravan_commune_center_job_active_parameter;
        mission_key.add_start( miss_id,
                               _( "Begin Commune-Refugee Center Run" ), entry );
    }

    miss_id.parameters = ccb::internal::mission_split::caravan_commune_center_job_active_parameter;
    npc_list = companion_list( p, miss_id );

    if( !npc_list.empty() ) {
        display_return = true;

        for( auto &elem : npc_list ) {
            if( calendar::now( p.world() ) >= elem->companion_mission_time ) {
                ready_return = true;
                return_entry += "  " + elem->get_name() + _( " [COMPLETE, READY TO BE RETURNED]\n" );
            } else {
                return_entry += "  " + elem->get_name() + " [" + std::to_string( std::abs( to_hours<int>
                                ( calendar::now( p.world() ) - elem->companion_mission_time ) ) ) + _( " Hours]\n" );
            }
        }
    }

    // Legacy compatibility. Changed during 0.F.
    miss_id.parameters.clear();
    npc_list = companion_list( p, miss_id );

    if( !npc_list.empty() ) {
        display_return = true;

        for( auto &elem : npc_list ) {
            if( calendar::now( p.world() ) >= elem->companion_mission_time ) {
                ready_return = true;
                return_entry += "  " + elem->get_name() + _( " [COMPLETE, READY TO BE RETURNED]\n" );
            } else {
                return_entry += "  " + elem->get_name() + " [" + std::to_string( std::abs( to_hours<int>
                                ( calendar::now( p.world() ) - elem->companion_mission_time ) ) ) + _( " Hours]\n" );
            }
        }
    }

    if( display_return ) {
        miss_id.parameters = ccb::internal::mission_split::caravan_commune_center_job_assign_parameter;
        mission_key.add_return( miss_id, _( "Recover Commune-Refugee Center" ),
                                return_entry, ready_return );
    }
}

bool talk_function::handle_outpost_mission( const mission_entry &cur_key, npc &p )
{
    switch( cur_key.id.id.id ) {
        case Scavenging_Patrol_Job:
            if( cur_key.id.ret ) {
                scavenging_patrol_return( p );
            } else {
                individual_mission( p, _( "departs on the scavenging patrol…" ), cur_key.id.id );
            }
            break;

        case Scavenging_Raid_Job:
            if( cur_key.id.ret ) {
                scavenging_raid_return( p );
            } else {
                individual_mission( p, _( "departs on the scavenging raid…" ), cur_key.id.id );
            }
            break;

        case Hospital_Raid_Job:
            if( cur_key.id.ret ) {
                hospital_raid_return( p );
            } else {
                npc_ptr npc = individual_mission( p, _( "departs on the hospital raid…" ), cur_key.id.id );
                if( npc != nullptr ) {
                    cata_assert( p.world() != nullptr && p.world()->primary_character() != nullptr );
                    p.world()->player().set_value(
                        ccb::internal::mission_split::var_SCAVENGER_HOSPITAL_RAID_STARTED, "yes" );
                }
            }
            break;

        case Menial_Job:
            if( cur_key.id.ret ) {
                labor_return( p );
            } else {
                individual_mission( p, _( "departs to work as a laborer…" ), cur_key.id.id );
            }
            break;

        case Carpentry_Job:
            if( cur_key.id.ret ) {
                carpenter_return( p );
            } else {
                individual_mission( p, _( "departs to work as a carpenter…" ), cur_key.id.id );
            }
            break;

        case Forage_Job:
            if( cur_key.id.ret ) {
                forage_return( p );
            } else {
                individual_mission( p, _( "departs to forage for food…" ), cur_key.id.id );
            }
            break;

        case Caravan_Commune_Center_Job:
            if( cur_key.id.ret ) {
                caravan_return( p, omt_evac_center_18, cur_key.id.id );
            } else if( cur_key.id.id.parameters ==
                       ccb::internal::mission_split::caravan_commune_center_job_assign_parameter ) {
                individual_mission( p, _( "joins the caravan team…" ), cur_key.id.id, true );
            } else if( cur_key.id.id.parameters ==
                       ccb::internal::mission_split::caravan_commune_center_job_active_parameter ) {
                caravan_depart( p, omt_evac_center_18, cur_key.id.id );
            } else {
                debugmsg( "Unrecognized caravan mission id parameter encountered: '%s'", cur_key.id.id.parameters );
            }
            break;

        case No_Mission:
            return false;

        case Camp_Distribute_Food:
        case Camp_Determine_Leadership:
        case Camp_Have_Meal:
        case Camp_Hide_Mission:
        case Camp_Reveal_Mission:
        case Camp_Assign_Jobs:
        case Camp_Assign_Workers:
        case Camp_Abandon:
        case Camp_Upgrade:
        case Camp_Emergency_Recall:
        case Camp_Crafting:
        case Camp_Gather_Materials:
        case Camp_Collect_Firewood:
        case Camp_Menial:
        case Camp_Survey_Field:
        case Camp_Survey_Expansion:
        case Camp_Cut_Logs:
        case Camp_Clearcut:
        case Camp_Setup_Hide_Site:
        case Camp_Relay_Hide_Site:
        case Camp_Foraging:
        case Camp_Trapping:
        case Camp_Hunting:
        case Camp_OM_Fortifications:
        case Camp_Recruiting:
        case Camp_Scouting:
        case Camp_Combat_Patrol:
        case Camp_Plow:
        case Camp_Plant:
        case Camp_Harvest:
            debugmsg( "Non outpost mission encountered in outpost mission handling: '%s'",
                      ccb::internal::mission_split::get_miss_info()[cur_key.id.id.id].serialize_id );
            return false;

        default:
            debugmsg( "Unrecognized mission id encountered in outpost mission handling: '%d'",
                      cur_key.id.id.id );
            return false;

    }

    return true;
}
