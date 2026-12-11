#include "domains/missions/mission_internal.h"

#include <list>
#include <optional>
#include <set>
#include <string>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/items/item_group.h"
#include "domains/map/map_scale_constants.h"
#include "domains/npc/npc.h"
#include "domains/npc/npctrade_utils.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/systems/messages.h"
#include "sim/world/world_runtime.h"

static const item_group_id Item_spawn_data_farming_seeds( "farming_seeds" );
static const item_group_id Item_spawn_data_forage_autumn( "forage_autumn" );
static const item_group_id Item_spawn_data_forage_spring( "forage_spring" );
static const item_group_id Item_spawn_data_forage_summer( "forage_summer" );
static const item_group_id Item_spawn_data_forage_winter( "forage_winter" );
static const item_group_id Item_spawn_data_npc_weapon_random( "npc_weapon_random" );

static const itype_id itype_FMCNote( "FMCNote" );

static const oter_str_id oter_looted_hospital( "looted_hospital" );
static const oter_str_id oter_looted_hospital_roof( "looted_hospital_roof" );
static const oter_str_id oter_looted_house( "looted_house" );
static const oter_str_id oter_looted_house_basement( "looted_house_basement" );
static const oter_str_id oter_looted_house_roof( "looted_house_roof" );
static const oter_str_id oter_open_air( "open_air" );

static const skill_id skill_dodge( "dodge" );
static const skill_id skill_fabrication( "fabrication" );
static const skill_id skill_survival( "survival" );

static const trait_id trait_NPC_MISSION_LEV_1( "NPC_MISSION_LEV_1" );

static const std::string var_DOCTOR_ANESTHETIC_SCAVENGERS_HELPED =
    "mission_tacoma_ranch_doctor_anesthetic_scavengers_helped";
static const std::string var_SCAVENGER_HOSPITAL_RAID =
    "mission_tacoma_ranch_scavenger_hospital_raid";

bool talk_function::scavenging_patrol_return( npc &p )
{
    npc_ptr comp = companion_choose_return( p, { Scavenging_Patrol_Job, "", {}, std::nullopt},
                                            calendar::now( p.world() ) - 10_hours );
    if( comp == nullptr ) {
        return false;
    }
    int experience = ccb::sim::random::range( p.world(),  5, 20 );
    if( ccb::sim::random::chance( p.world(),  4 ) ) {
        ccb::sim::messages::push( p.world(), m_info, "%s",
                                  string_format(
                                      _( "While scavenging, %s's party suddenly found itself set upon by a large mob of "
                                         "undead…" ), comp->get_name() ) );
        int skill = ccb::internal::mission_split::scavenging_combat_skill( *comp, 4, true );
        if( ccb::sim::random::chance( p.world(),  6 ) ) {
            ccb::sim::messages::push( p.world(), m_info, "%s",
                                      _( "Through quick thinking the group was able to evade combat!" ) );
        } else {
            ccb::sim::messages::push( p.world(), m_info, "%s",
                                      _( "Combat took place in close quarters, focusing on melee skills…" ) );
            int monsters = ccb::sim::random::range( p.world(),  8, 30 );
            if( skill * rng_float( p.world(),  .60, 1.4 ) > .35 * monsters * rng_float( p.world(),  .6,
                    1.4 ) ) {
                ccb::sim::messages::push( p.world(), m_info, "%s",
                                          string_format(
                                              _( "Through brute force the party smashed through the group of %d"
                                                 " undead!" ), monsters ) );
                experience += ccb::sim::random::range( p.world(),  2, 10 );
            } else {
                ccb::sim::messages::push( p.world(), m_info, "%s",
                                          _( "Unfortunately they were overpowered by the undead…  I'm sorry." ) );
                const ccb::sim::WorldRuntime *const rt = comp->world() != nullptr ? comp->world() : p.world();
                cata_assert( rt != nullptr && rt->overmaps() != nullptr );
                overmapbuffer &omb = *rt->overmaps();
                omb.remove_npc( comp->getID() );
                return false;
            }
        }
    }

    int merch_amount = ccb::sim::random::range( p.world(),  20, 75 );
    companion_skill_trainer( *comp, "combat", experience * 10_minutes, 10 );
    ccb::sim::messages::push( p.world(), m_info, "%s",
                              string_format(
                                  _( "%s returns from patrol having earned %d merch and a fair bit of experience…" ),
                                  comp->get_name(), merch_amount ) );
    if( ccb::sim::random::chance( p.world(),  10 ) ) {
        ccb::sim::messages::push( p.world(), m_info, "%s",
                                  string_format(
                                      _( "%s was impressed with %s's performance and gave you a small bonus (25 merch)" ),
                                      p.get_name(), comp->get_name() ) );
        merch_amount += 25;
    }
    if( ccb::sim::random::chance( p.world(),  10 ) && !p.has_trait( trait_NPC_MISSION_LEV_1 ) ) {
        p.set_mutation( trait_NPC_MISSION_LEV_1 );
        ccb::sim::messages::push( p.world(), m_info, "%s",
                                  string_format(
                                      _( "%s feels more confident in your abilities and is willing to let you "
                                         "participate in daring raids." ), p.get_name() ) );
    }

    item merch = item( itype_FMCNote );
    cata_assert( p.world() != nullptr && p.world()->primary_character() != nullptr );
    p.world()->player().i_add_or_drop( merch, merch_amount );

    companion_return( *comp );
    return true;
}

bool talk_function::scavenging_raid_return( npc &p )
{
    npc_ptr comp = companion_choose_return( p, { Scavenging_Raid_Job, "", {}, std::nullopt},
                                            calendar::now( p.world() ) - 10_hours );
    if( comp == nullptr ) {
        return false;
    }
    int experience = ccb::sim::random::range( p.world(),  10, 20 );
    if( ccb::sim::random::chance( p.world(),  2 ) ) {
        ccb::sim::messages::push( p.world(), m_info, "%s",
                                  string_format(
                                      _( "While scavenging, %s's party suddenly found itself set upon by a large mob of "
                                         "undead…" ), comp->get_name() ) );
        int skill = ccb::internal::mission_split::scavenging_combat_skill( *comp, 4, true );
        if( ccb::sim::random::chance( p.world(),  6 ) ) {
            ccb::sim::messages::push( p.world(), m_info, "%s",
                                      _( "Through quick thinking the group was able to evade combat!" ) );
        } else {
            ccb::sim::messages::push( p.world(), m_info, "%s",
                                      _( "Combat took place in close quarters, focusing on melee skills…" ) );
            int monsters = ccb::sim::random::range( p.world(),  8, 30 );
            if( skill * rng_float( p.world(),  .60, 1.4 ) > ( .35 * monsters * rng_float( p.world(),  .6,
                    1.4 ) ) ) {
                ccb::sim::messages::push( p.world(), m_info, "%s",
                                          string_format(
                                              _( "Through brute force the party smashed through the group of %d "
                                                 "undead!" ), monsters ) );
                experience += ccb::sim::random::range( p.world(),  2, 10 );
            } else {
                ccb::sim::messages::push( p.world(), m_info, "%s",
                                          _( "Unfortunately they were overpowered by the undead…  I'm sorry." ) );
                const ccb::sim::WorldRuntime *const rt = comp->world() != nullptr ? comp->world() : p.world();
                cata_assert( rt != nullptr && rt->overmaps() != nullptr );
                overmapbuffer &omb = *rt->overmaps();
                omb.remove_npc( comp->getID() );
                return false;
            }
        }
    }
    const ccb::sim::WorldRuntime *const rt = p.world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr && rt->overmaps() != nullptr );
    Character &player_character = rt->player();
    tripoint_abs_omt loot_location = player_character.pos_abs_omt();
    std::set<item> all_returned_items;
    overmapbuffer &omb = *rt->overmaps();

    for( int i = 0; i < ccb::sim::random::range( player_character.world(),  2, 3 ); i++ ) {
        tripoint_abs_omt site = omb.find_closest(
                                    loot_location, "house", 0, false, ot_match_type::prefix );
        // Search the entire height of the house, including the basement and roof
        for( int z = -1; z <= OVERMAP_HEIGHT; z++ ) {
            site.z() = z;

            const oter_id &omt_ref = omb.ter( site );
            // We're past the roof, so we can stop
            if( omt_ref == oter_open_air ) {
                break;
            }
            const std::string om_cur = omt_ref.id().c_str();

            oter_str_id looted_replacement = oter_looted_house;
            if( om_cur.find( "_roof" ) != std::string::npos ) {
                looted_replacement = oter_looted_house_roof;
            }

            if( z == -1 ) {
                if( om_cur.find( "basement" ) != std::string::npos ) {
                    looted_replacement = oter_looted_house_basement;
                } else {
                    continue;
                }
            }

            omb.reveal( site, 2 );
            std::set<item> returned_items = ccb::internal::mission_split::loot_building(
                                                p.world(), site, looted_replacement );
            all_returned_items.insert( returned_items.begin(), returned_items.end() );
        }
    }

    int merch_amount = ccb::sim::random::range( player_character.world(),  50, 100 );
    companion_skill_trainer( *comp, "combat", experience * 10_minutes, 10 );
    ccb::sim::messages::push( rt, m_info, "%s",
                              string_format(
                                  _( "%s returns from the raid having earned %d merch and a fair bit of experience…" ),
                                  comp->get_name(), merch_amount ) );
    if( ccb::sim::random::chance( player_character.world(),  20 ) ) {
        ccb::sim::messages::push( rt, m_info, "%s",
                                  string_format(
                                      _( "%s was impressed with %s's performance and gave you a small bonus (25 merch)" ),
                                      p.get_name(), comp->get_name() ) );
        merch_amount += 25;
    }
    if( ccb::sim::random::chance( player_character.world(),  2 ) ) {
        item_group_id itemlist( "npc_misc" );
        if( ccb::sim::random::chance( player_character.world(),  8 ) ) {
            itemlist = Item_spawn_data_npc_weapon_random;
        }
        item result = item_group::item_from( itemlist, player_character.world() );
        if( !result.is_null() ) {
            ccb::sim::messages::push( rt, m_info, "%s",
                                      string_format( _( "%s returned with a %s for you!" ),
                                              comp->get_name(), result.tname() ) );
            player_character.i_add_or_drop( result );
        }
    }

    std::list<item> to_distribute;
    for( item i : all_returned_items ) {
        // Scavengers get most items and put them up for sale, player gets the scraps
        if( ccb::sim::random::chance( player_character.world(),  8 ) ) {
            ccb::domains::character::i_drop_at( player_character,  i );
        } else {
            i.set_owner( p );
            to_distribute.push_back( i );
        }
    }
    distribute_items_to_npc_zones( to_distribute, p );

    item merch = item( itype_FMCNote );
    player_character.i_add_or_drop( merch, merch_amount );

    companion_return( *comp );
    return true;
}

bool talk_function::hospital_raid_return( npc &p )
{
    npc_ptr comp = companion_choose_return( p, { Hospital_Raid_Job, "", {}, std::nullopt},
                                            calendar::now( p.world() ) - 20_hours );
    if( comp == nullptr ) {
        return false;
    }
    int experience = ccb::sim::random::range( p.world(),  20, 40 );
    if( ccb::sim::random::chance( p.world(),  2 ) ) {
        ccb::sim::messages::push( p.world(), m_info, "%s",
                                  string_format(
                                      _( "While scavenging, %s's party suddenly found itself set upon by a large mob of "
                                         "undead…" ), comp->get_name() ) );
        int skill = ccb::internal::mission_split::scavenging_combat_skill( *comp, 4, true );
        if( ccb::sim::random::chance( p.world(),  10 ) ) {
            ccb::sim::messages::push( p.world(), m_info, "%s",
                                      _( "Through quick thinking the group was able to evade combat!" ) );
        } else {
            ccb::sim::messages::push( p.world(), m_info, "%s",
                                      _( "Combat took place in close quarters, focusing on melee skills…" ) );
            int monsters = ccb::sim::random::range( p.world(),  12, 30 );
            if( skill * rng_float( p.world(),  .60, 1.4 ) > ( .35 * monsters * rng_float( p.world(),  .6,
                    1.4 ) ) ) {
                ccb::sim::messages::push( p.world(), m_info, "%s",
                                          string_format(
                                              _( "Through brute force the party smashed through the group of %d "
                                                 "undead!" ), monsters ) );
                experience += ccb::sim::random::range( p.world(),  2, 10 );
            } else {
                ccb::sim::messages::push( p.world(), m_info, "%s",
                                          _( "Unfortunately they were overpowered by the undead…  I'm sorry." ) );
                const ccb::sim::WorldRuntime *const rt = comp->world() != nullptr ? comp->world() : p.world();
                cata_assert( rt != nullptr && rt->overmaps() != nullptr );
                overmapbuffer &omb = *rt->overmaps();
                omb.remove_npc( comp->getID() );

                // Let the player retry if everybody dies
                cata_assert( rt->primary_character() != nullptr );
                rt->player().set_value(
                    ccb::internal::mission_split::var_SCAVENGER_HOSPITAL_RAID_STARTED, "no" );
                return false;
            }
        }
    }
    const ccb::sim::WorldRuntime *const rt = p.world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr && rt->overmaps() != nullptr );
    Character &player_character = rt->player();
    tripoint_abs_omt loot_location = player_character.pos_abs_omt();
    std::set<item> all_returned_items;
    overmapbuffer &omb = *rt->overmaps();
    for( int i = 0; i < ccb::sim::random::range( player_character.world(),  2, 3 ); i++ ) {
        tripoint_abs_omt site = omb.find_closest(
                                    loot_location, "hospital", 0, false, ot_match_type::prefix );
        if( site.is_invalid() ) {
            debugmsg( "No hospitals found." );
        } else {
            // Search the entire height of the hospital, including the roof
            for( int z = 0; z <= OVERMAP_HEIGHT; z++ ) {
                site.z() = z;

                const oter_id &omt_ref = omb.ter( site );
                // We're past the roof, so we can stop
                if( omt_ref == oter_open_air ) {
                    break;
                }
                const std::string om_cur = omt_ref.id().c_str();

                oter_str_id looted_replacement = oter_looted_hospital;
                if( om_cur.find( "_roof" ) != std::string::npos ) {
                    looted_replacement = oter_looted_hospital_roof;
                }

                omb.reveal( site, 2 );
                std::set<item> returned_items = ccb::internal::mission_split::loot_building(
                                                    p.world(), site, looted_replacement );
                all_returned_items.insert( returned_items.begin(), returned_items.end() );
            }
        }
    }

    companion_skill_trainer( *comp, "combat", experience * 10_minutes, 10 );
    ccb::sim::messages::push( rt, m_info, "%s",
                              string_format( _( "%s returns from the raid having a fair bit of experience…" ),
                                      comp->get_name() ) );

    if( ccb::sim::random::chance( player_character.world(),  2 ) ) {
        item_group_id itemlist( "npc_misc" );
        if( ccb::sim::random::chance( player_character.world(),  8 ) ) {
            itemlist = Item_spawn_data_npc_weapon_random;
        }
        item result = item_group::item_from( itemlist, player_character.world() );
        if( !result.is_null() ) {
            ccb::sim::messages::push( rt, m_info, "%s",
                                      string_format( _( "%s returned with a %s for you!" ),
                                              comp->get_name(), result.tname() ) );
            player_character.i_add_or_drop( result );
        }
    }

    std::list<item> to_distribute;
    for( item i : all_returned_items ) {
        // One time mission, so the loot gets split evenly
        if( ccb::sim::random::chance( player_character.world(),  2 ) ) {
            ccb::domains::character::i_drop_at( player_character,  i );
        } else {
            i.set_owner( p );
            to_distribute.push_back( i );
        }
    }
    distribute_items_to_npc_zones( to_distribute, p );

    player_character.set_value( var_DOCTOR_ANESTHETIC_SCAVENGERS_HELPED, "yes" );
    player_character.set_value( var_SCAVENGER_HOSPITAL_RAID, "no" );

    ccb::sim::messages::push( rt, m_info, "%s",
                              string_format(
                                  _( "%s returned with some medical equipment that should help the doctor!" ),
                                  comp->get_name() ) );

    companion_return( *comp );
    return true;
}

bool talk_function::labor_return( npc &p )
{
    npc_ptr comp = companion_choose_return( p, { Menial_Job, "", {}, std::nullopt}, calendar::now(
            p.world() ) -
                                            1_hours );
    if( comp == nullptr ) {
        return false;
    }

    float hours = to_hours<float>( calendar::now( p.world() ) - comp->companion_mission_time );
    int merch_amount = 3 * hours;

    companion_skill_trainer( *comp, "menial", calendar::now( p.world() ) - comp->companion_mission_time,
                             1 );

    ccb::sim::messages::push( p.world(), m_info, "%s",
                              string_format(
                                  _( "%s returns from working as a laborer having earned %d merch and a bit of experience…" ),
                                  comp->get_name(), merch_amount ) );
    companion_return( *comp );
    if( hours >= 8 && ccb::sim::random::chance( p.world(),  8 ) &&
        !p.has_trait( trait_NPC_MISSION_LEV_1 ) ) {
        p.set_mutation( trait_NPC_MISSION_LEV_1 );
        ccb::sim::messages::push( p.world(), m_info, "%s",
                                  string_format(
                                      _( "%s feels more confident in your companions and is willing to let them "
                                         "participate in advanced tasks." ), p.get_name() ) );
    }

    item merch = item( itype_FMCNote );
    cata_assert( p.world() != nullptr && p.world()->primary_character() != nullptr );
    p.world()->player().i_add_or_drop( merch, merch_amount );

    return true;
}

bool talk_function::carpenter_return( npc &p )
{
    npc_ptr comp = companion_choose_return( p, { Carpentry_Job, "", {}, std::nullopt},
                                            calendar::now( p.world() ) - 1_hours );
    if( comp == nullptr ) {
        return false;
    }

    if( ccb::sim::random::chance( p.world(),  20 ) ) {
        // the following doxygen aliases do not yet exist. this is marked for future reference

        ///\EFFECT_FABRICATION_NPC affects carpenter mission results

        ///\EFFECT_DODGE_NPC affects carpenter mission results

        ///\EFFECT_SURVIVAL_NPC affects carpenter mission results
        int skill_1 = ccb::domains::character::get_greater_skill_or_knowledge_level( *(comp),  skill_fabrication );
        int skill_2 = comp->get_skill_level( skill_dodge );
        int skill_3 = comp->get_skill_level( skill_survival );
        ccb::sim::messages::push( p.world(), m_info, "%s",
                                  string_format(
                                      _( "While %s was framing a building, one of the walls began to collapse…" ),
                                      comp->get_name() ) );
        if( skill_1 > ccb::sim::random::range( p.world(),  1, 8 ) ) {
            ccb::sim::messages::push( p.world(), m_info, "%s",
                                      string_format(
                                          _( "In the blink of an eye, %s threw a brace up and averted a disaster." ),
                                          comp->get_name() ) );
        } else if( skill_2 > ccb::sim::random::range( p.world(),  1, 8 ) ) {
            ccb::sim::messages::push( p.world(), m_info, "%s",
                                      string_format( _( "Darting out a window, %s escaped the collapse." ),
                                              comp->get_name() ) );
        } else if( skill_3 > ccb::sim::random::range( p.world(),  1, 8 ) ) {
            ccb::sim::messages::push( p.world(), m_info, "%s",
                                      string_format( _( "%s didn't make it out in time…" ),
                                              comp->get_name() ) );
            ccb::sim::messages::push( p.world(), m_info, "%s",
                                      string_format(
                                          _( "but %s was rescued from the debris with only minor injuries!" ),
                                          comp->get_name() ) );
        } else {
            ccb::sim::messages::push( p.world(), m_info, "%s",
                                      string_format( _( "%s didn't make it out in time…" ),
                                              comp->get_name() ) );
            ccb::sim::messages::push( p.world(), m_info, "%s",
                                      _( "Everyone who was trapped under the collapsing roof died…" ) );
            ccb::sim::messages::push( p.world(), m_info, "%s",
                                      _( "I'm sorry, there is nothing we could do." ) );
            const ccb::sim::WorldRuntime *const rt = comp->world() != nullptr ? comp->world() : p.world();
            cata_assert( rt != nullptr && rt->overmaps() != nullptr );
            overmapbuffer &omb = *rt->overmaps();
            omb.remove_npc( comp->getID() );
            return false;
        }
    }

    float hours = to_hours<float>( calendar::now( p.world() ) - comp->companion_mission_time );
    int merch_amount = 5 * hours;

    companion_skill_trainer( *comp, "construction", calendar::now( p.world() ) -
                             comp->companion_mission_time, 2 );

    ccb::sim::messages::push( p.world(), m_info, "%s",
                              string_format(
                                  _( "%s returns from working as a carpenter having earned %d merch and a bit of "
                                     "experience…" ), comp->get_name(), merch_amount ) );

    item merch = item( itype_FMCNote );
    cata_assert( p.world() != nullptr && p.world()->primary_character() != nullptr );
    p.world()->player().i_add_or_drop( merch, merch_amount );

    companion_return( *comp );
    return true;
}

bool talk_function::forage_return( npc &p )
{
    npc_ptr comp = companion_choose_return( p, { Forage_Job, "", {}, std::nullopt}, calendar::now(
            p.world() ) -
                                            4_hours );
    if( comp == nullptr ) {
        return false;
    }

    if( ccb::sim::random::chance( p.world(),  10 ) ) {
        ccb::sim::messages::push( p.world(), m_info, "%s",
                                  string_format( _( "While foraging, a beast began to stalk %s…" ),
                                          comp->get_name() ) );
        // the following doxygen aliases do not yet exist. this is marked for future reference

        ///\EFFECT_SURVIVAL_NPC affects forage mission results

        ///\EFFECT_DODGE_NPC affects forage mission results
        int skill_1 = comp->get_skill_level( skill_survival );
        int skill_2 = comp->get_skill_level( skill_dodge );
        if( skill_1 > ccb::sim::random::range( p.world(),  -2, 8 ) ) {
            ccb::sim::messages::push( p.world(), m_info, "%s",
                                      string_format(
                                          _( "Alerted by a rustle, %s fled to the safety of the outpost!" ),
                                          comp->get_name() ) );
        } else if( skill_2 > ccb::sim::random::range( p.world(),  -2, 8 ) ) {
            ccb::sim::messages::push( p.world(), m_info, "%s",
                                      string_format(
                                          _( "As soon as the cougar sprang, %s darted to the safety of the outpost!" ),
                                          comp->get_name() ) );
        } else {
            ccb::sim::messages::push( p.world(), m_info, "%s",
                                      string_format(
                                          _( "%s was caught unaware and was forced to fight the creature at close "
                                             "range!" ), comp->get_name() ) );
            int skill = ccb::internal::mission_split::scavenging_combat_skill( *comp, 0, false );
            int monsters = ccb::sim::random::range( p.world(),  0, 10 );
            if( skill * rng_float( p.world(),  .80, 1.2 ) > monsters * rng_float( p.world(),  .8, 1.2 ) ) {
                if( ccb::sim::random::chance( p.world(),  2 ) ) {
                    ccb::sim::messages::push( p.world(), m_info, "%s",
                                              string_format(
                                                  _( "%s was able to scare off the bear after delivering a nasty "
                                                     "blow!" ), comp->get_name() ) );
                } else {
                    ccb::sim::messages::push( p.world(), m_info, "%s",
                                              string_format(
                                                  _( "%s beat the cougar into a bloody pulp!" ),
                                                  comp->get_name() ) );
                }
            } else {
                if( ccb::sim::random::chance( p.world(),  2 ) ) {
                    ccb::sim::messages::push( p.world(), m_info, "%s",
                                              string_format(
                                                  _( "%s was able to hold off the first wolf, but the others that were "
                                                     "skulking in the tree line caught up…" ), comp->get_name() ) );
                    ccb::sim::messages::push( p.world(), m_info, "%s",
                                              _( "I'm sorry, there wasn't anything we could do…" ) );
                } else {
                    ccb::sim::messages::push( p.world(), m_info, "%s",
                                              string_format(
                                                  _( "We… we don't know what exactly happened, but we found %s's gear "
                                                     "ripped and bloody…" ), comp->get_name() ) );
                    ccb::sim::messages::push( p.world(), m_info, "%s",
                                              _( "I fear your companion won't be returning." ) );
                }
                const ccb::sim::WorldRuntime *const rt = comp->world() != nullptr ? comp->world() : p.world();
                cata_assert( rt != nullptr && rt->overmaps() != nullptr );
                overmapbuffer &omb = *rt->overmaps();
                omb.remove_npc( comp->getID() );
                return false;
            }
        }
    }

    cata_assert( p.world() != nullptr && p.world()->primary_character() != nullptr );
    Character &player_character = p.world()->player();
    float hours = to_hours<float>( calendar::now( p.world() ) - comp->companion_mission_time );
    int merch_amount = 4 * hours;

    companion_skill_trainer( *comp, "gathering", calendar::now( p.world() ) -
                             comp->companion_mission_time, 2 );

    ccb::sim::messages::push( p.world(), m_info, "%s",
                              string_format(
                                  _( "%s returns from working as a forager having earned %d merch and a bit of "
                                     "experience…" ), comp->get_name(), merch_amount ) );

    item merch = item( itype_FMCNote );
    player_character.i_add_or_drop( merch, merch_amount );
    // the following doxygen aliases do not yet exist. this is marked for future reference

    ///\EFFECT_SURVIVAL_NPC affects forage mission results
    float skill = comp->get_skill_level( skill_survival );
    if( skill > rng_float( player_character.world(),  -.5, 8 ) ) {
        item_group_id itemlist = Item_spawn_data_farming_seeds;
        if( ccb::sim::random::chance( player_character.world(),  2 ) ) {
            switch( season_of_year( p.world(), calendar::now( p.world() ) ) ) {
                case SPRING:
                    itemlist = Item_spawn_data_forage_spring;
                    break;
                case SUMMER:
                    itemlist = Item_spawn_data_forage_summer;
                    break;
                case AUTUMN:
                    itemlist = Item_spawn_data_forage_autumn;
                    break;
                case WINTER:
                    itemlist = Item_spawn_data_forage_winter;
                    break;
                default:
                    debugmsg( "Invalid season" );
            }
        }
        item result = item_group::item_from( itemlist, player_character.world() );
        if( !result.is_null() ) {
            ccb::sim::messages::push( p.world(), m_info, "%s",
                                      string_format( _( "%s returned with a %s for you!" ),
                                              comp->get_name(), result.tname() ) );
            player_character.i_add_or_drop( result );
        }
        if( ccb::sim::random::chance( player_character.world(),  6 ) &&
            !p.has_trait( trait_NPC_MISSION_LEV_1 ) ) {
            p.set_mutation( trait_NPC_MISSION_LEV_1 );
            ccb::sim::messages::push( p.world(), m_info, "%s",
                                      string_format(
                                          _( "%s feels more confident in your companions and is willing to let them "
                                             "participate in advanced tasks." ), p.get_name() ) );
        }
    }
    companion_return( *comp );
    return true;
}
