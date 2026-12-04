#include "domains/missions/mission_internal.h"

#include <cmath>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "bodypart.h"
#include "calendar.h"
#include "cata_assert.h"
#include "coordinates.h"
#include "creature.h"
#include "creature_tracker.h"
#include "current_map.h"
#include "enums.h"
#include "faction.h"
#include "game.h"
#include "horde_entity.h"
#include "horde_map.h"
#include "item_group.h"
#include "map.h"
#include "map_iterator.h"
#include "mapdata.h"
#include "memory_fast.h"
#include "monster.h"
#include "mtype.h"
#include "npc.h"
#include "overmap.h"
#include "overmapbuffer.h"
#include "point.h"
#include "rng.h"
#include "skill.h"
#include "string_formatter.h"
#include "translations.h"
#include "type_id.h"
#include "value_ptr.h"
#include "domains/character/char_combat_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/world/world_runtime.h"

static const skill_id skill_dodge( "dodge" );
static const skill_id skill_survival( "survival" );

static const ter_str_id ter_t_curtains( "t_curtains" );
static const ter_str_id ter_t_door_b( "t_door_b" );
static const ter_str_id ter_t_door_boarded( "t_door_boarded" );
static const ter_str_id ter_t_door_boarded_damaged( "t_door_boarded_damaged" );
static const ter_str_id ter_t_door_boarded_damaged_peep( "t_door_boarded_damaged_peep" );
static const ter_str_id ter_t_door_boarded_peep( "t_door_boarded_peep" );
static const ter_str_id ter_t_door_c( "t_door_c" );
static const ter_str_id ter_t_door_c_peep( "t_door_c_peep" );
static const ter_str_id ter_t_door_glass_c( "t_door_glass_c" );
static const ter_str_id ter_t_door_glass_o( "t_door_glass_o" );
static const ter_str_id ter_t_door_locked( "t_door_locked" );
static const ter_str_id ter_t_door_locked_alarm( "t_door_locked_alarm" );
static const ter_str_id ter_t_door_locked_peep( "t_door_locked_peep" );
static const ter_str_id ter_t_door_metal_c( "t_door_metal_c" );
static const ter_str_id ter_t_door_metal_locked( "t_door_metal_locked" );
static const ter_str_id ter_t_door_metal_o( "t_door_metal_o" );
static const ter_str_id ter_t_door_metal_pickable( "t_door_metal_pickable" );
static const ter_str_id ter_t_door_o( "t_door_o" );
static const ter_str_id ter_t_rdoor_boarded( "t_rdoor_boarded" );
static const ter_str_id ter_t_rdoor_boarded_damaged( "t_rdoor_boarded_damaged" );
static const ter_str_id ter_t_wall( "t_wall" );
static const ter_str_id ter_t_wall_glass( "t_wall_glass" );
static const ter_str_id ter_t_wall_glass_alarm( "t_wall_glass_alarm" );
static const ter_str_id ter_t_window( "t_window" );
static const ter_str_id ter_t_window_alarm( "t_window_alarm" );
static const ter_str_id ter_t_window_alarm_taped( "t_window_alarm_taped" );
static const ter_str_id ter_t_window_boarded( "t_window_boarded" );
static const ter_str_id ter_t_window_boarded_noglass( "t_window_boarded_noglass" );
static const ter_str_id ter_t_window_domestic( "t_window_domestic" );
static const ter_str_id ter_t_window_domestic_taped( "t_window_domestic_taped" );
static const ter_str_id ter_t_window_no_curtains( "t_window_no_curtains" );
static const ter_str_id ter_t_window_no_curtains_taped( "t_window_no_curtains_taped" );
static const ter_str_id ter_t_window_taped( "t_window_taped" );

//A random NPC on one team attacks a random monster on the opposite
void talk_function::attack_random( const std::vector<npc_ptr> &attacker,
                                   const std::vector< monster * > &group )
{
    if( attacker.empty() || group.empty() ) {
        return;
    }
    const ccb::sim::WorldRuntime *world = !attacker.empty() &&
                                          attacker.front() ? attacker.front()->world() : nullptr;
    const auto att = random_entry( world, attacker );
    monster *def = random_entry( world, group );
    ccb::domains::character::melee_attack_abstract( *(att),  *def, false, matec_id( "" ) );
    if( def->get_hp() <= 0 ) {
        ccb::sim::prompts::notify_gameplay_popup(
            "talk_function::attack_random",
            string_format( _( "%s is wasted by %s!" ), def->type->nname(), att->get_name() ) );
    }
}

//A random monster on one side attacks a random NPC on the other
void talk_function::attack_random( const std::vector< monster * > &group,
                                   const std::vector<npc_ptr> &defender )
{
    if( defender.empty() || group.empty() ) {
        return;
    }
    const ccb::sim::WorldRuntime *world = !defender.empty() &&
                                          defender.front() ? defender.front()->world() : nullptr;
    monster *att = random_entry( world, group );
    const auto def = random_entry( world, defender );
    att->melee_attack( *def );
    //monster mon;
    if( def->get_part_hp_cur( bodypart_id( "torso" ) ) <= 0 || def->is_dead() ) {
        ccb::sim::prompts::notify_gameplay_popup(
            "talk_function::attack_random",
            string_format( _( "%s is wasted by %s!" ), def->get_name(), att->type->nname() ) );
    }
}

//A random NPC on one team attacks a random NPC on the opposite
void talk_function::attack_random( const std::vector<npc_ptr> &attacker,
                                   const std::vector<npc_ptr> &defender )
{
    if( attacker.empty() || defender.empty() ) {
        return;
    }
    const ccb::sim::WorldRuntime *world = !attacker.empty() &&
                                          attacker.front() ? attacker.front()->world() : nullptr;
    const auto att = random_entry( world, attacker );
    const auto def = random_entry( world, defender );
    const skill_id best = att->best_combat_skill( combat_skills::NO_GENERAL ).first;
    int best_score = 1;
    if( best ) {
        best_score = att->get_skill_level( best );
    }
    ///\EFFECT_DODGE_NPC increases avoidance of random attacks
    if( ccb::sim::random::range( world,  -1, best_score ) >= ccb::sim::random::range( world,  0,
            def->get_skill_level( skill_dodge ) ) ) {
        def->set_part_hp_cur( bodypart_id( "torso" ), 0 );
        ccb::sim::prompts::notify_gameplay_popup(
            "talk_function::attack_random",
            string_format( _( "%s is wasted by %s!" ), def->get_name(), att->get_name() ) );
    } else {
        ccb::sim::prompts::notify_gameplay_popup(
            "talk_function::attack_random",
            string_format( _( "%s dodges %s's attack!" ), def->get_name(), att->get_name() ) );
    }
}

//Used to determine when to retreat, might want to add in a random factor so that engagements aren't
//drawn out wars of attrition
int talk_function::combat_score( const std::vector<npc_ptr> &group )
{
    int score = 0;
    for( const auto &elem : group ) {
        if( elem->get_part_hp_cur( bodypart_id( "torso" ) ) != 0 ) {
            const skill_id best = elem->best_combat_skill( combat_skills::ALL ).first;
            if( best ) {
                score += round( elem->get_skill_level( best ) );
            } else {
                score += 1;
            }
        }
    }
    return score;
}

int talk_function::combat_score( const std::vector< monster * > &group )
{
    int score = 0;
    for( monster * const &elem : group ) {
        if( elem->get_hp() > 0 ) {
            score += elem->type->get_total_difficulty();
        }
    }
    return score;
}

npc_ptr talk_function::temp_npc( const string_id<npc_template> &type,
                                 ccb::sim::WorldRuntime *const world )
{
    npc_ptr temp = make_shared_fast<npc>();
    temp->bind_world( world );
    temp->normalize();
    temp->load_npc_template( type );
    return temp;
}

bool ccb::internal::mission_split::companion_om_combat_check(
    ccb::sim::WorldRuntime *const world, const std::vector<npc_ptr> &group,
    const tripoint_abs_omt &om_tgt, bool try_engage )
{
    cata_assert( world != nullptr && world->overmaps() != nullptr );
    overmapbuffer &omb = *world->overmaps();
    if( omb.is_safe( om_tgt ) ) {
        //Should work but is_safe is always returning true regardless of what is there.
        //return true;
    }

    tinymap target_bay( world );
    target_bay.load( om_tgt, false );
    std::vector< monster * > monsters_around;
    for( int x = 0; x < 2; x++ ) {
        for( int y = 0; y < 2; y++ ) {
            point_abs_om omp;
            tripoint_om_omt local_omt;
            std::tie( omp, local_omt ) = project_remain<coords::om>( om_tgt );
            overmap &omi = omb.get( omp );

            // TODO: Interact with dormant horde monsters as well?
            for( std::unordered_map<tripoint_abs_ms, horde_entity> *bucket :
                 omi.hordes.entity_group_at( local_omt ) ) {
                for( std::pair<const tripoint_abs_ms, horde_entity> &monster_entry : *bucket ) {
                    // TODO: figure out hwat to do if this involves lightweight horde entities?
                    if( monster_entry.second.monster_data ) {
                        monster &this_monster = *monster_entry.second.monster_data;
                        monsters_around.push_back( &this_monster );
                    }
                }
            }
        }
    }
    float avg_survival = 0.0f;
    for( const auto &guy : group ) {
        avg_survival += guy->get_skill_level( skill_survival );
    }
    avg_survival = avg_survival / group.size();

    std::vector< monster * > monsters_fighting;
    for( monster *mons : monsters_around ) {
        if( mons->get_hp() <= 0 ) {
            continue;
        }
        int d_modifier = avg_survival - mons->type->get_total_difficulty();
        int roll = ccb::sim::random::range( world, 1, 20 ) + d_modifier;
        if( roll > 10 ) {
            if( try_engage ) {
                mons->death_drops = false;
                monsters_fighting.push_back( mons );
            }
        } else {
            mons->death_drops = false;
            monsters_fighting.push_back( mons );
        }
    }

    if( !monsters_fighting.empty() ) {
        bool outcome = ccb::internal::mission_split::force_on_force(
                           world, group, "Patrol", monsters_fighting, "attacking monsters",
                           ccb::sim::random::range( world, -1, 2 ) );
        for( monster *mons : monsters_fighting ) {
            mons->death_drops = true;
        }
        return outcome;
    }
    return true;
}

bool talk_function::companion_om_combat_check( ccb::sim::WorldRuntime *const world,
        const std::vector<npc_ptr> &group,
        const tripoint_abs_omt &om_tgt, bool try_engage )
{
    ccb::sim::WorldRuntime *const effective_world =
        world != nullptr ? world :
        ( !group.empty() && group.front() != nullptr ? group.front()->world() : nullptr );
    return ccb::internal::mission_split::companion_om_combat_check(
               effective_world, group, om_tgt, try_engage );
}

// STEP3-LEGACY-WRAPPER
bool talk_function::companion_om_combat_check( const std::vector<npc_ptr> &group,
        const tripoint_abs_omt &om_tgt, bool try_engage )
{
    ccb::sim::WorldRuntime *const world = ( !group.empty() && group.front() != nullptr &&
                                            group.front()->world() != nullptr ) ?
                                          group.front()->world() : ( g != nullptr ? &g->runtime() : nullptr );
    return talk_function::companion_om_combat_check( world, group, om_tgt, try_engage );
}

bool ccb::internal::mission_split::force_on_force( ccb::sim::WorldRuntime *const world,
        const std::vector<npc_ptr> &defender,
        const std::string &def_desc,
        const std::vector< monster * > &monsters_fighting,
        const std::string &att_desc, int advantage )
{
    std::string adv;
    if( advantage < 0 ) {
        adv = ", attacker advantage";
    } else if( advantage > 0 ) {
        adv = ", defender advantage";
    }
    const ccb::sim::WorldRuntime *const rt = world != nullptr ? world :
            ( !defender.empty() && defender.front() != nullptr ? defender.front()->world() : nullptr );
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    const Character &player_character = rt->player();
    const faction *yours = player_character.get_faction();
    //Find out why your followers don't have your faction...
    ccb::sim::prompts::notify_gameplay_popup(
        "talk_function::force_on_force",
        string_format( _( "Engagement between %d members of %s %s and %d %s%s!" ), defender.size(),
                       yours->get_name(), def_desc, monsters_fighting.size(), att_desc, adv ) );
    int defense = 0;
    int attack = 0;
    int att_init = 0;
    int def_init = 0;
    while( true ) {
        std::vector< monster * > remaining_mon;
        for( monster * const &elem : monsters_fighting ) {
            if( elem->get_hp() > 0 ) {
                remaining_mon.push_back( elem );
            }
        }
        std::vector<npc_ptr> remaining_def;
        for( const auto &elem : defender ) {
            if( !elem->is_dead() && elem->get_part_hp_cur( bodypart_id( "torso" ) ) >= 0 &&
                elem->get_part_hp_cur( bodypart_id( "head" ) ) >= 0 ) {
                remaining_def.push_back( elem );
            }
        }

        defense = talk_function::combat_score( remaining_def );
        attack = talk_function::combat_score( remaining_mon );
        if( attack > defense * 3 ) {
            talk_function::attack_random( remaining_mon, remaining_def );
            if( defense == 0 || ( remaining_def.size() == 1 && remaining_def[0]->is_dead() ) ) {
                //Here too...
                ccb::sim::prompts::notify_gameplay_popup(
                    "talk_function::force_on_force",
                    string_format( _( "%s forces are destroyed!" ), yours->get_name() ) );
            } else {
                //Again, no faction for your followers
                ccb::sim::prompts::notify_gameplay_popup(
                    "talk_function::force_on_force",
                    string_format( _( "%s forces retreat from combat!" ), yours->get_name() ) );
            }
            return false;
        } else if( attack * 3 < defense ) {
            talk_function::attack_random( remaining_def, remaining_mon );
            if( attack == 0 || ( remaining_mon.size() == 1 && remaining_mon[0]->get_hp() == 0 ) ) {
                ccb::sim::prompts::notify_gameplay_popup(
                    "talk_function::force_on_force",
                    _( "The monsters are destroyed!" ) );
            } else {
                ccb::sim::prompts::notify_gameplay_popup(
                    "talk_function::force_on_force",
                    _( "The monsters disengage!" ) );
            }
            return true;
        } else {
            def_init = ccb::sim::random::range( rt, 1, 6 ) + advantage;
            att_init = ccb::sim::random::range( rt, 1, 6 );
            if( def_init >= att_init ) {
                talk_function::attack_random( remaining_mon, remaining_def );
            }
            if( def_init <= att_init ) {
                talk_function::attack_random( remaining_def, remaining_mon );
            }
        }
    }
}

bool talk_function::force_on_force( ccb::sim::WorldRuntime *const world,
                                    const std::vector<npc_ptr> &defender,
                                    const std::string &def_desc,
                                    const std::vector< monster * > &monsters_fighting,
                                    const std::string &att_desc, int advantage )
{
    ccb::sim::WorldRuntime *const effective_world =
        world != nullptr ? world :
        ( !defender.empty() && defender.front() != nullptr ? defender.front()->world() : nullptr );
    return ccb::internal::mission_split::force_on_force(
               effective_world, defender, def_desc, monsters_fighting, att_desc, advantage );
}

// STEP3-LEGACY-WRAPPER
bool talk_function::force_on_force( const std::vector<npc_ptr> &defender,
                                    const std::string &def_desc,
                                    const std::vector< monster * > &monsters_fighting,
                                    const std::string &att_desc, int advantage )
{
    ccb::sim::WorldRuntime *const world = ( !defender.empty() && defender.front() != nullptr &&
                                            defender.front()->world() != nullptr ) ?
                                          defender.front()->world() : ( g != nullptr ? &g->runtime() : nullptr );
    return talk_function::force_on_force(
               world, defender, def_desc, monsters_fighting, att_desc, advantage );
}

void talk_function::force_on_force( const std::vector<npc_ptr> &defender,
                                    const std::string &def_desc,
                                    const std::vector<npc_ptr> &attacker,
                                    const std::string &att_desc, int advantage )
{
    std::string adv;
    if( advantage < 0 ) {
        adv = ", attacker advantage";
    } else if( advantage > 0 ) {
        adv = ", defender advantage";
    }
    ccb::sim::prompts::notify_gameplay_popup(
        "talk_function::force_on_force",
        string_format( _( "Engagement between %d members of %s %s and %d members of %s %s%s!" ),
                       defender.size(), defender[0]->get_faction()->get_name(), def_desc, attacker.size(),
                       attacker[0]->get_faction()->get_name(), att_desc, adv ) );
    const ccb::sim::WorldRuntime *world = !defender.empty() &&
                                          defender.front() ? defender.front()->world() :
                                          ( !attacker.empty() && attacker.front() ? attacker.front()->world() : nullptr );
    int defense = 0;
    int attack = 0;
    int att_init = 0;
    int def_init = 0;
    while( true ) {
        std::vector<npc_ptr> remaining_att;
        for( const auto &elem : attacker ) {
            if( elem->get_part_hp_cur( bodypart_id( "torso" ) ) != 0 ) {
                remaining_att.push_back( elem );
            }
        }
        std::vector<npc_ptr> remaining_def;
        for( const auto &elem : defender ) {
            if( elem->get_part_hp_cur( bodypart_id( "torso" ) ) != 0 ) {
                remaining_def.push_back( elem );
            }
        }

        defense = combat_score( remaining_def );
        attack = combat_score( remaining_att );
        if( attack > defense * 3 ) {
            attack_random( remaining_att, remaining_def );
            if( defense == 0 || ( remaining_def.size() == 1 &&
                                  remaining_def[0]->get_part_hp_cur( bodypart_id( "torso" ) ) == 0 ) ) {
                ccb::sim::prompts::notify_gameplay_popup(
                    "talk_function::force_on_force",
                    string_format( _( "%s forces are destroyed!" ), defender[0]->get_faction()->get_name() ) );
            } else {
                ccb::sim::prompts::notify_gameplay_popup(
                    "talk_function::force_on_force",
                    string_format( _( "%s forces retreat from combat!" ), defender[0]->get_faction()->get_name() ) );
            }
            return;
        } else if( attack * 3 < defense ) {
            attack_random( remaining_def, remaining_att );
            if( attack == 0 || ( remaining_att.size() == 1 &&
                                 remaining_att[0]->get_part_hp_cur( bodypart_id( "torso" ) ) == 0 ) ) {
                ccb::sim::prompts::notify_gameplay_popup(
                    "talk_function::force_on_force",
                    string_format( _( "%s forces are destroyed!" ), attacker[0]->get_faction()->get_name() ) );
            } else {
                ccb::sim::prompts::notify_gameplay_popup(
                    "talk_function::force_on_force",
                    string_format( _( "%s forces retreat from combat!" ), attacker[0]->get_faction()->get_name() ) );
            }
            return;
        } else {
            def_init = ccb::sim::random::range( world,  1, 6 ) + advantage;
            att_init = ccb::sim::random::range( world,  1, 6 );
            if( def_init >= att_init ) {
                attack_random( remaining_att, remaining_def );
            }
            if( def_init <= att_init ) {
                attack_random( remaining_def, remaining_att );
            }
        }
    }
}

//Smash stuff, steal valuables, and change map marker
std::set<item> ccb::internal::mission_split::loot_building( ccb::sim::WorldRuntime *const world,
        const tripoint_abs_omt &site,
        const oter_str_id &looted_replacement )
{
    cata_assert( world != nullptr && world->creatures() != nullptr && world->overmaps() != nullptr );
    tinymap bay( world );
    bay.load( site, false );
    // Redundant as long as map operations aren't using get_map() in a transitive call chain. Added for future proofing.
    swap_map swap( *bay.cast_to_map() );
    creature_tracker &creatures = *world->creatures();
    std::set<item> return_items;
    for( const tripoint_omt_ms &p : bay.points_on_zlevel() ) {
        const ter_id &t = bay.ter( p );
        //Open all the doors, doesn't need to be exhaustive
        const std::unordered_set<ter_str_id> openable_doors = {ter_t_door_c, ter_t_door_c_peep, ter_t_door_b, ter_t_door_boarded, ter_t_door_boarded_damaged, ter_t_rdoor_boarded, ter_t_rdoor_boarded_damaged, ter_t_door_boarded_peep, ter_t_door_boarded_damaged_peep };
        if( openable_doors.find( t.id() ) != openable_doors.end() ) {
            bay.ter_set( p, ter_t_door_o );
        } else if( t == ter_t_door_locked || t == ter_t_door_locked_peep || t == ter_t_door_locked_alarm ) {
            const std::optional<map_ter_bash_info> &bash = bay.ter( p ).obj().bash;
            if( bash ) {
                bay.ter_set( p, bash->ter_set );
            }
            // Bash doors twice
            const std::optional <map_ter_bash_info> &bash_again = bay.ter( p ).obj().bash;
            if( bash_again ) {
                bay.ter_set( p, bash_again->ter_set );
                bay.spawn_items( p, item_group::items_from( bash->drop_group, calendar::now( bay.world() ) ) );
                bay.spawn_items( p, item_group::items_from( bash_again->drop_group,
                                 calendar::now( bay.world() ) ) );
            }
        } else if( t == ter_t_door_metal_c || t == ter_t_door_metal_locked ||
                   t == ter_t_door_metal_pickable ) {
            bay.ter_set( p, ter_t_door_metal_o );
        } else if( t == ter_t_door_glass_c ) {
            bay.ter_set( p, ter_t_door_glass_o );
        } else if( t == ter_t_wall && ccb::sim::random::chance( creatures.world(),  25 ) ) {
            const std::optional<map_ter_bash_info> &bash = bay.ter( p ).obj().bash;
            if( bash ) {
                bay.ter_set( p, bash->ter_set );
                bay.spawn_items( p, item_group::items_from( bash->drop_group, calendar::now( bay.world() ) ) );
                bay.collapse_at( p, false );
            }
        }
        //Smash easily breakable stuff
        else if( const std::unordered_set<ter_str_id> weak_window_ters = {ter_t_window, ter_t_window_taped, ter_t_window_domestic, ter_t_window_boarded_noglass, ter_t_window_domestic_taped, ter_t_window_alarm_taped, ter_t_window_boarded, ter_t_curtains, ter_t_window_alarm, ter_t_window_no_curtains, ter_t_window_no_curtains_taped };
                 weak_window_ters.find( t.id() ) != weak_window_ters.end() &&
                 ccb::sim::random::chance( creatures.world(),  4 ) ) {
            const std::optional<map_ter_bash_info> &bash = bay.ter( p ).obj().bash;
            if( bash ) {
                bay.ter_set( p, bash->ter_set );
                bay.spawn_items( p, item_group::items_from( bash->drop_group, calendar::now( bay.world() ) ) );
            }
        } else if( ( t == ter_t_wall_glass || t == ter_t_wall_glass_alarm ) &&
                   ccb::sim::random::chance( creatures.world(),  3 ) ) {
            const std::optional<map_ter_bash_info> &bash = bay.ter( p ).obj().bash;
            if( bash ) {
                bay.ter_set( p, bash->ter_set );
                bay.spawn_items( p, item_group::items_from( bash->drop_group, calendar::now( bay.world() ) ) );
            }
        } else if( bay.has_furn( p ) && bay.furn( p ).obj().bash &&
                   ccb::sim::random::chance( creatures.world(),  10 ) ) {
            const std::optional<map_furn_bash_info> &bash = bay.furn( p ).obj().bash;
            if( bash ) {
                bay.furn_set( p, bash->furn_set );
                bay.delete_signage( p );
                bay.spawn_items( p, item_group::items_from( bash->drop_group, calendar::now( bay.world() ) ) );
            }
        }
        //Kill zombies!  Only works against pre-spawned enemies at the moment...
        Creature *critter = creatures.creature_at( rebase_bub( p ) );
        if( critter != nullptr ) {
            critter->die( bay.cast_to_map(), nullptr );
        }
        //Hoover up tasty items!
        map_stack items = bay.i_at( p );
        for( map_stack::iterator it = items.begin(); it != items.end(); ) {
            if( !it->made_of( phase_id::LIQUID ) &&
                ( ( ( it->is_food() || ccb::domains::items::is_food_container( *( it ) ) ) &&
                    !ccb::sim::random::chance( creatures.world(),  8 ) ) ||
                  ( ccb::domains::items::price( *( it ),  true ) > 1000 &&
                    !ccb::sim::random::chance( creatures.world(),  4 ) ) ||
                  ccb::sim::random::chance( creatures.world(),  5 ) ) ) {
                return_items.insert( *it );
                it = items.erase( it );
            } else {
                ++it;
            }
        }
    }
    bay.save();
    overmapbuffer &omb = *world->overmaps();
    omb.ter_set( site, looted_replacement );

    return return_items;
}

std::set<item> talk_function::loot_building( ccb::sim::WorldRuntime *const world,
        const tripoint_abs_omt &site,
        const oter_str_id &looted_replacement )
{
    return ccb::internal::mission_split::loot_building(
               world, site, looted_replacement );
}

// STEP3-LEGACY-WRAPPER
std::set<item> talk_function::loot_building( const tripoint_abs_omt &site,
        const oter_str_id &looted_replacement )
{
    return talk_function::loot_building(
               g != nullptr ? &g->runtime() : nullptr, site, looted_replacement );
}
