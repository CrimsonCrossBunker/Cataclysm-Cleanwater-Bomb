#include "domains/missions/mission_internal.h"

#include <algorithm>
#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

#include "domains/camp/basecamp.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/coordinates.h"
#include "domains/map/map.h"
#include "domains/map/map_query_ops.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/messages.h"
#include "domains/npc/npc.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/weighted_list.h"
#include "domains/game/world_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/character/character_id.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"

static const efftype_id effect_riding( "riding" );

static const itype_id itype_FMCNote( "FMCNote" );

static const skill_id skill_dodge( "dodge" );

static const string_id<class npc_template> npc_template_bandit( "bandit" );
static const string_id<class npc_template> npc_template_commune_guard( "commune_guard" );
static const string_id<class npc_template> npc_template_thug( "thug" );

static const trait_id trait_DEBUG_HS( "DEBUG_HS" );

npc_ptr ccb::internal::mission_split::companion_choose_choice(
    ccb::sim::WorldRuntime *const world,
    const std::map<skill_id, int> &required_skills,
    const bool silent_failure,
    const std::string &choice_id,
    const std::unordered_set<int> &excluded_npc_ids )
{
    if( world == nullptr || world->primary_character() == nullptr ||
        world->overmaps() == nullptr || world->active_map_context() == nullptr ) {
        return nullptr;
    }
    const map &here = world->current_map();
    Character &player_character = world->player();
    overmapbuffer &omb = *world->overmaps();
    std::vector<npc_ptr> available;
    const std::optional<basecamp *> bcp = omb.find_camp( player_character.pos_abs_omt().xy() );

    for( const character_id &elem : ccb::domains::game::get_follower_list( *world ) ) {
        if( excluded_npc_ids.count( elem.get_value() ) > 0 ) {
            continue;
        }
        npc_ptr guy = omb.find_npc( elem );
        if( !guy || guy->is_hallucination() ) {
            continue;
        }
        if( player_character.posz() == guy->posz() && !guy->has_companion_mission() &&
            !guy->is_travelling() &&
            ( rl_dist( player_character.pos_abs(), guy->pos_abs() ) <= SEEX * 2 ) &&
            player_character.sees( here, guy->pos_bub( here ) ) ) {
            available.push_back( guy );
        } else if( bcp ) {
            basecamp *player_camp = *bcp;
            const std::vector<npc_ptr> camp_npcs = player_camp->get_npcs_assigned();
            if( std::any_of( camp_npcs.begin(), camp_npcs.end(),
            [&guy]( const npc_ptr & i ) {
            return i == guy && !guy->has_companion_mission();
            } ) ) {
                available.push_back( guy );
            }
        } else {
            const tripoint_abs_omt guy_omt_pos = guy->pos_abs_omt();
            const std::optional<basecamp *> guy_camp = omb.find_camp( guy_omt_pos.xy() );
            if( guy_camp ) {
                basecamp *temp_camp = *guy_camp;
                const std::vector<npc_ptr> assigned_npcs = temp_camp->get_npcs_assigned();
                if( std::any_of( assigned_npcs.begin(), assigned_npcs.end(),
                [&guy]( const npc_ptr & i ) {
                return i == guy && !guy->has_companion_mission();
                } ) ) {
                    available.push_back( guy );
                }
            }
        }
    }
    if( available.empty() ) {
        if( !silent_failure ) {
            ccb::sim::messages::push( world, m_info, "%s",
                                      _( "You don't have any companions to send out…" ) );
        }
        return nullptr;
    }

    available = talk_function::companion_sort( available, required_skills );
    const std::vector<comp_rank> rankings = talk_function::companion_rank( available );

    std::string menu_header = silent_failure
                              ? left_justify( _( "Do you want to send someone else?" ), 51 )
                              : left_justify( _( "Who do you want to send?" ), 51 );
    if( required_skills.empty() ) {
        menu_header += _( "[ COMBAT : SURVIVAL : INDUSTRY ]" );
    }

    std::vector<ccb::protocol::ChoiceOption> options;
    std::vector<bool> can_do_list;
    options.reserve( available.size() );
    can_do_list.reserve( available.size() );
    for( std::size_t idx = 0; idx < available.size(); ++idx ) {
        const npc_ptr &e = available[idx];
        std::string npc_desc;
        bool can_do = true;
        if( e->mission == NPC_MISSION_CAMP_RESIDENT ) {
            npc_desc = string_format( pgettext( "companion", "%1$s (Camp resident)" ), e->get_name() );
        } else if( e->mission == NPC_MISSION_GUARD_ALLY ) {
            npc_desc = string_format( pgettext( "companion", "%1$s (Guarding)" ), e->get_name() );
        } else {
            npc_desc = e->get_name();
        }
        if( required_skills.empty() ) {
            npc_desc = string_format( pgettext( "companion ranking", "%s [ %4d : %4d : %4d ]" ),
                                      left_justify( npc_desc, 51 ), rankings[idx].combat,
                                      rankings[idx].survival, rankings[idx].industry );
        } else {
            npc_desc = left_justify( npc_desc, 51 );
            bool first = true;
            for( const std::pair<const skill_id, int> &skill_tested : required_skills ) {
                if( first ) {
                    first = false;
                } else {
                    npc_desc += ", ";
                }
                const skill_id skill_tested_id = skill_tested.first;
                const int skill_level = skill_tested.second;
                if( skill_level == 0 ) {
                    npc_desc += string_format( pgettext( "companion skill", "%1$s %2$d" ),
                                               skill_tested_id.obj().name(),
                                               e->get_knowledge_level( skill_tested_id ) );
                } else {
                    npc_desc += string_format( pgettext( "companion skill", "%1$s %2$d/%3$d" ),
                                               skill_tested_id.obj().name(),
                                               e->get_knowledge_level( skill_tested_id ),
                                               skill_level );
                    can_do &= e->get_knowledge_level( skill_tested_id ) >= skill_level;
                }
            }
        }
        options.push_back( { std::to_string( e->getID().get_value() ), npc_desc, can_do } );
        can_do_list.push_back( can_do );
    }

    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                world,
                ccb::protocol::ChoiceSpec::select_one( choice_id, menu_header, std::move( options ) ) );
    if( ans == nullptr ) {
        return nullptr;
    }
    if( ans->cancelled ) {
        if( !silent_failure ) {
            ccb::sim::messages::push( world, m_info, "%s", _( "You choose to send no one…" ) );
        }
        return nullptr;
    }

    std::optional<std::size_t> picked_idx;
    if( ans->selected_index && *ans->selected_index >= 0 &&
        static_cast<std::size_t>( *ans->selected_index ) < available.size() ) {
        picked_idx = static_cast<std::size_t>( *ans->selected_index );
    } else if( !ans->selected_id.empty() ) {
        for( std::size_t idx = 0; idx < available.size(); ++idx ) {
            if( std::to_string( available[idx]->getID().get_value() ) == ans->selected_id ) {
                picked_idx = idx;
                break;
            }
        }
    }
    if( !picked_idx || !can_do_list[*picked_idx] ) {
        if( !silent_failure ) {
            ccb::sim::messages::push( world, m_info, "%s", _( "You choose to send no one…" ) );
        }
        return nullptr;
    }
    return available[*picked_idx];
}

npc_ptr ccb::internal::mission_split::individual_mission( ccb::sim::WorldRuntime *const world,
        const tripoint_abs_omt &omt_pos, const std::string &role_id, const std::string &desc,
        const mission_id &miss_id, bool group, const std::vector<item *> &equipment,
        const std::map<skill_id, int> &required_skills, bool silent_failure,
        const npc_ptr &preselected_choice )
{
    cata_assert( world != nullptr && world->overmaps() != nullptr );
    npc_ptr comp = preselected_choice;
    if( !comp ) {
        comp = companion_choose_choice( world, required_skills, silent_failure );
    }
    if( comp == nullptr ) {
        return comp;
    }
    // make sure, for now, that NPCs dismount their horse before going on a mission.
    if( comp->has_effect( effect_riding ) ) {
        comp->npc_dismount();
    }

    //Ensure we have someone to give equipment to before we lose it
    for( item *i : equipment ) {
        comp->companion_mission_inv.add_item( *i );
        if( item::count_by_charges( i->typeId() ) ) {
            comp->use_charges( i->typeId(), i->charges );
        } else {
            comp->use_amount( i->typeId(), 1 );
        }
    }
    if( comp->body_state().in_vehicle ) {
        ccb::sim::WorldRuntime *const comp_rt = comp->world() != nullptr ? comp->world() : world;
        cata_assert( comp_rt != nullptr && comp_rt->active_map_context() != nullptr );
        map &comp_map = comp_rt->current_map();
        ccb::domains::maps::unboard_vehicle( comp_map, comp->pos_bub() );
    }
    ccb::sim::messages::push( world, m_info, "%s", string_format( "%s %s", comp->get_name(), desc ) );
    comp->set_companion_mission( omt_pos, role_id, miss_id );
    if( group ) {
        comp->companion_mission_time = calendar::before_time_starts;
    } else {
        comp->companion_mission_time = calendar::now( comp->world() );
    }
    ccb::domains::game::reload_npcs( *world );
    ccb::domains::game::validate_npc_followers( *world );
    cata_assert( !comp->is_active() );
    return comp;
}

npc_ptr talk_function::individual_mission( npc &p, const std::string &desc,
        const mission_id &miss_id, bool group, const std::vector<item *> &equipment,
        const std::map<skill_id, int> &required_skills, bool silent_failure )
{
    const tripoint_abs_omt omt_pos = p.pos_abs_omt();
    return ccb::internal::mission_split::individual_mission( p.world(), omt_pos,
            p.companion_mission_role_id, desc, miss_id, group,
            equipment, required_skills, silent_failure );
}

npc_ptr talk_function::individual_mission( ccb::sim::WorldRuntime *const world,
        const tripoint_abs_omt &omt_pos,
        const std::string &role_id, const std::string &desc,
        const mission_id &miss_id, bool group, const std::vector<item *> &equipment,
        const std::map<skill_id, int> &required_skills, bool silent_failure,
        const npc_ptr &preselected_choice )
{
    return ccb::internal::mission_split::individual_mission(
               world, omt_pos, role_id, desc, miss_id, group,
               equipment, required_skills, silent_failure, preselected_choice );
}

void talk_function::caravan_depart( npc &p, const std::string &dest, const mission_id &id )
{
    mission_id miss_id = id;
    miss_id.parameters = ccb::internal::mission_split::caravan_commune_center_job_assign_parameter;
    std::vector<npc_ptr> npc_list = companion_list( p, miss_id );
    int distance = ccb::internal::mission_split::caravan_dist( p.world(), dest );
    time_duration time = 20_minutes + distance * 10_minutes;
    const int hours = to_hours<int>( time );
    ccb::sim::messages::push( p.world(), m_info, "%s",
                              string_format( n_gettext(
                                      "The caravan departs with an estimated total travel time of %d hour…",
                                      "The caravan departs with an estimated total travel time of %d hours…", hours ),
                                      hours ) );

    const double uncertainty_multiplier = rng_float( p.world(),  0.9, 1.1 );
    //  The caravan's duration has an uncertainty, but all members are part of the same caravan...

    for( auto &elem : npc_list ) {
        if( elem->companion_mission_time == calendar::before_time_starts ) {
            //Adds a 10% error in estimated travel time
            elem->set_companion_mission( p, id );
            elem->companion_mission_time = calendar::now( p.world() ) + time * uncertainty_multiplier;
        }
    }
}

//Could be expanded to actually path to the site, just returns the distance
int ccb::internal::mission_split::caravan_dist( const ccb::sim::WorldRuntime *const world,
        const std::string &dest )
{
    cata_assert( world != nullptr && world->primary_character() != nullptr && world->overmaps() != nullptr );
    const Character &player_character = world->player();
    overmapbuffer &omb = *world->overmaps();
    const tripoint_abs_omt site =
        omb.find_closest( player_character.pos_abs_omt(), dest, 0, false );
    int distance = rl_dist( player_character.pos_abs_omt(), site );
    return distance;
}

int talk_function::caravan_dist( const ccb::sim::WorldRuntime *const world,
                                 const std::string &dest )
{
    return ccb::internal::mission_split::caravan_dist( world, dest );
}

void talk_function::caravan_return( npc &p, const std::string &dest, const mission_id &id )
{
    npc_ptr comp = companion_choose_return( p, id, calendar::now( p.world() ),
                                            true );  //  ignore_parameters = true due to backwards compatibility, changed during 0.F
    if( comp == nullptr ) {
        return;
    }
    if( comp->companion_mission_time == calendar::before_time_starts ) {
        ccb::sim::messages::push( p.world(), m_info, "%s",
                                  string_format( _( "%s returns to your party." ), comp->get_name() ) );
        companion_return( *comp );
        return;
    }
    //So we have chosen to return an individual or party who went on the mission
    //Everyone who was on the mission will have the same companion_mission_time
    //and will simulate the mission and return together
    std::vector<npc_ptr> caravan_party;
    std::vector<npc_ptr> bandit_party;
    std::vector<npc_ptr> npc_list = companion_list( p, id,
        true );  //  contains = true due to backwards compatibility, changed during 0.F
    const int rand_caravan_size = ccb::sim::random::range( p.world(),  1, 3 );
    caravan_party.reserve( npc_list.size() + rand_caravan_size );
    for( int i = 0; i < rand_caravan_size; i++ ) {
        caravan_party.push_back( temp_npc( npc_template_commune_guard, p.world() ) );
    }
    for( auto &elem : npc_list ) {
        if( elem->companion_mission_time == comp->companion_mission_time ) {
            caravan_party.push_back( elem );
        }
    }

    int distance = ccb::internal::mission_split::caravan_dist( p.world(), dest );
    int time = 200 + distance * 100;
    int experience = ccb::sim::random::range( p.world(),  10, time / 300 );

    const size_t rand_bandit_size = ccb::sim::random::range( p.world(),  1, 3 );
    bandit_party.reserve( rand_bandit_size * 2 );
    for( size_t i = 0; i < rand_bandit_size * 2; i++ ) {
        bandit_party.push_back( temp_npc( npc_template_bandit, p.world() ) );
        bandit_party.push_back( temp_npc( npc_template_thug, p.world() ) );
    }

    if( ccb::sim::random::chance( p.world(),  3 ) ) {
        if( ccb::sim::random::chance( p.world(),  2 ) ) {
            ccb::sim::messages::push( p.world(), m_info, "%s",
                                      _( "A bandit party approaches the caravan in the open!" ) );
            force_on_force( caravan_party, "caravan", bandit_party, "band", 1 );
        } else if( ccb::sim::random::chance( p.world(),  3 ) ) {
            ccb::sim::messages::push( p.world(), m_info, "%s",
                                      _( "A bandit party attacks the caravan while it's camped!" ) );
            force_on_force( caravan_party, "caravan", bandit_party, "band", 2 );
        } else {
            ccb::sim::messages::push( p.world(), m_info, "%s",
                                      _( "The caravan walks into a bandit ambush!" ) );
            force_on_force( caravan_party, "caravan", bandit_party, "band", -1 );
        }
    }

    int merch_amount = 0;
    const ccb::sim::WorldRuntime *const rt = p.world();
    cata_assert( rt != nullptr && rt->overmaps() != nullptr && rt->primary_character() != nullptr );
    overmapbuffer &omb = *rt->overmaps();
    for( const auto &elem : caravan_party ) {
        //Scrub temporary party members and the dead
        if( elem->get_part_hp_cur( bodypart_id( "torso" ) ) == 0 && elem->has_companion_mission() ) {
            omb.remove_npc( elem->getID() );
            merch_amount += ( time / 600 ) * 4;
        } else if( elem->has_companion_mission() ) {
            merch_amount += ( time / 600 ) * 7;
            companion_skill_trainer( *elem, "combat", experience * 10_minutes, 10 );
            companion_return( *elem );
        }
    }

    if( merch_amount != 0 ) {
        item merch = item( itype_FMCNote );
        rt->player().i_add_or_drop( merch, merch_amount );
        ccb::sim::messages::push( rt, m_info, "%s",
                                  string_format(
                                      _( "The caravan party has returned.  Your share of the profits are %d merch!" ),
                                      merch_amount ) );
    } else {
        ccb::sim::messages::push( rt, m_info, "%s",
                                  _( "The caravan was a disaster and your companions never made it home…" ) );
    }
}

// skill training support functions
void talk_function::companion_skill_trainer( npc &comp, const std::string &skill_tested,
        time_duration time_worked, int difficulty )
{
    difficulty = std::max( 1, difficulty );
    int checks = 1 + to_minutes<int>( time_worked ) / 10;

    weighted_int_list<skill_id> skill_practice;
    if( skill_tested == "combat" ) {
        const skill_id best_skill = comp.best_combat_skill( combat_skills::ALL ).first;
        if( best_skill ) {
            skill_practice.add( best_skill, 30 );
        }
    }
    for( Skill &sk : Skill::skills ) {
        skill_practice.add( sk.ident(), sk.get_companion_skill_practice( skill_tested ) );
    }
    if( skill_practice.empty() ) {
        comp.practice( skill_id( skill_tested ), difficulty * to_minutes<int>( time_worked ) / 10 );
    } else {
        for( int i = 0; i < checks; i++ ) {
            skill_id *ident = skill_practice.pick( ccb::sim::random::bits( comp.world() ) );
            if( ident ) {
                comp.practice( *ident, difficulty );
            }
        }
    }
}

void talk_function::companion_skill_trainer( npc &comp, const skill_id &skill_tested,
        time_duration time_worked, int difficulty )
{
    difficulty = std::max( 1, difficulty );
    comp.practice( skill_tested, difficulty * to_minutes<int>( time_worked ) / 10 );
}

void talk_function::companion_return( npc &comp )
{
    cata_assert( !comp.is_active() );
    comp.reset_companion_mission();
    comp.companion_mission_time = calendar::before_time_starts;
    comp.companion_mission_time_ret = calendar::before_time_starts;
    ccb::sim::WorldRuntime *const rt = comp.world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr && rt->active_map_context() != nullptr );
    Character &player_character = rt->player();
    map &here = rt->current_map();
    for( size_t i = 0; i < comp.companion_mission_inv.size(); i++ ) {
        for( const item &it : comp.companion_mission_inv.const_stack( i ) ) {
            if( !it.count_by_charges() || it.charges > 0 ) {
                ccb::domains::maps::add_item_or_charges( here, player_character.pos_bub(), it );
            }
        }
    }
    comp.companion_mission_inv.clear();
    comp.companion_mission_points.clear();
    // npc *may* be active, or not if outside the reality bubble
    ccb::domains::game::reload_npcs( *rt );
}

std::vector<npc_ptr> talk_function::companion_list( const npc &p, const mission_id &miss_id,
        bool contains )
{
    std::vector<npc_ptr> available;
    const tripoint_abs_omt omt_pos = p.pos_abs_omt();
    const ccb::sim::WorldRuntime *const rt = p.world();
    cata_assert( rt != nullptr && rt->overmaps() != nullptr );
    overmapbuffer &omb = *rt->overmaps();
    for( const auto &elem : omb.get_companion_mission_npcs() ) {
        npc_companion_mission c_mission = elem->get_companion_mission();
        if( c_mission.position == omt_pos && is_equal( c_mission.miss_id, miss_id ) &&
            c_mission.role_id == p.companion_mission_role_id ) { // NOLINT(bugprone-branch-clone)
            available.push_back( elem );
        } else if( contains && c_mission.miss_id.id == miss_id.id ) {
            available.push_back( elem );
        }
    }
    return available;
}

static int companion_combat_rank( const npc &p )
{
    int combat = 2 * p.get_dex() + 3 * p.get_str() + 2 * p.get_per() + p.get_int();
    for( const Skill &sk : Skill::skills ) {
        combat += p.get_skill_level( sk.ident() ) * sk.companion_combat_rank_factor();
    }
    return combat * std::min( p.get_dex(), 32 ) * std::min( p.get_str(), 32 ) / 64;
}

static int companion_survival_rank( const npc &p )
{
    float survival = 2 * p.get_dex() + p.get_str() + 2 * p.get_per() + 1.5 * p.get_int();
    for( const Skill &sk : Skill::skills ) {
        survival += p.get_skill_level( sk.ident() ) * sk.companion_survival_rank_factor();
    }
    return survival * std::min( p.get_dex(), 32 ) * std::min( p.get_per(), 32 ) / 64;
}

static int companion_industry_rank( const npc &p )
{
    int industry = p.get_dex() + p.get_str() + p.get_per() + 3 * p.get_int();
    for( const Skill &sk : Skill::skills ) {
        industry += p.get_skill_level( sk.ident() ) * sk.companion_industry_rank_factor();
    }
    return industry * std::min( p.get_int(), 32 ) / 8;
}

static bool companion_sort_compare( const npc_ptr &first, const npc_ptr &second )
{
    return companion_combat_rank( *first ) > companion_combat_rank( *second );
}

comp_list talk_function::companion_sort( comp_list available,
        const std::map<skill_id, int> &required_skills )
{
    if( required_skills.empty() ) {
        std::sort( available.begin(), available.end(), companion_sort_compare );
        return available;
    }
    skill_id hardest_skill;
    int hardest_diff = -1;
    for( const std::pair<const skill_id, int> &req_skill : required_skills ) {
        if( req_skill.second > hardest_diff ) {
            hardest_diff = req_skill.second;
            hardest_skill = req_skill.first;
        }
    }

    struct companion_sort_skill {
        explicit companion_sort_skill( const skill_id  &skill_tested ) {
            req_skill = skill_tested;
        }

        bool operator()( const npc_ptr &first, const npc_ptr &second ) const {
            return static_cast<int>( first->get_skill_level( req_skill ) ) > static_cast<int>
                   ( second->get_skill_level( req_skill ) );
        }

        skill_id req_skill;
    };
    std::sort( available.begin(), available.end(), companion_sort_skill( hardest_skill ) );

    return available;
}

std::vector<comp_rank> talk_function::companion_rank( const std::vector<npc_ptr> &available,
        bool adj )
{
    std::vector<comp_rank> raw;
    int max_combat = 0;
    int max_survival = 0;
    int max_industry = 0;
    for( const auto &e : available ) {
        comp_rank r;
        r.combat = companion_combat_rank( *e );
        r.survival = companion_survival_rank( *e );
        r.industry = companion_industry_rank( *e );
        raw.push_back( r );
        if( r.combat > max_combat ) {
            max_combat = r.combat;
        }
        if( r.survival > max_survival ) {
            max_survival = r.survival;
        }
        if( r.industry > max_industry ) {
            max_industry = r.industry;
        }
    }

    if( !adj ) {
        return raw;
    }

    std::vector<comp_rank> adjusted;
    for( const comp_rank &entry : raw ) {
        comp_rank r;
        r.combat = max_combat ? 100 * entry.combat / max_combat : 0;
        r.survival = max_survival ? 100 * entry.survival / max_survival : 0;
        r.industry = max_industry ? 100 * entry.industry / max_industry : 0;
        adjusted.push_back( r );
    }
    return adjusted;
}

npc_ptr ccb::internal::mission_split::companion_choose_return(
    const ccb::sim::WorldRuntime *const world,
    const tripoint_abs_omt &omt_pos,
    const std::string &role_id,
    const mission_id &miss_id,
    const time_point &deadline,
    const bool by_mission,
    const bool ignore_parameters )
{
    std::vector<npc_ptr> available;
    cata_assert( world != nullptr && world->primary_character() != nullptr && world->overmaps() != nullptr );
    const Character &player_character = world->player();
    overmapbuffer &omb = *world->overmaps();
    for( npc_ptr &guy : omb.get_companion_mission_npcs() ) {
        npc_companion_mission c_mission = guy->get_companion_mission();
        if( c_mission.position != omt_pos ||
            c_mission.role_id != role_id ) {
            continue;
        }

        if( by_mission ) {
            if( c_mission.miss_id.id != miss_id.id || c_mission.miss_id.dir != miss_id.dir ) {
                continue;
            }
            if( !ignore_parameters && c_mission.miss_id.parameters != miss_id.parameters ) {
                continue;
            }
        }

        if( player_character.has_trait( trait_DEBUG_HS ) ||
            guy->companion_mission_time <= deadline ||
            ( deadline == calendar::before_time_starts &&
              guy->companion_mission_time_ret <= calendar::now( guy->world() ) ) ) {
            available.push_back( guy );
        }
    }

    return companion_choose_return_from_list( world, available );
}

npc_ptr talk_function::companion_choose_return( const npc &p, const mission_id &miss_id,
        const time_point &deadline, const bool ignore_parameters )
{
    const tripoint_abs_omt omt_pos = p.pos_abs_omt();
    const std::string &role_id = p.companion_mission_role_id;
    return ccb::internal::mission_split::companion_choose_return(
               p.world(), omt_pos, role_id, miss_id, deadline, true, ignore_parameters );
}

npc_ptr talk_function::companion_choose_return( const ccb::sim::WorldRuntime *const world,
        const tripoint_abs_omt &omt_pos,
        const std::string &role_id,
        const mission_id &miss_id,
        const time_point &deadline,
        const bool by_mission,
        const bool ignore_parameters )
{
    return ccb::internal::mission_split::companion_choose_return(
               world, omt_pos, role_id, miss_id, deadline,
               by_mission, ignore_parameters );
}

npc_ptr ccb::internal::mission_split::companion_choose_return_from_list(
    const ccb::sim::WorldRuntime *const world, comp_list &npc_list )
{
    const ccb::sim::WorldRuntime *const effective_world =
        world != nullptr ? world : ( !npc_list.empty() && npc_list.front() != nullptr ?
                                     npc_list.front()->world() : nullptr );
    if( npc_list.empty() ) {
        ccb::sim::messages::push( effective_world, m_info, "%s",
                                  _( "You don't have any companions ready to return…" ) );
        return nullptr;
    }

    if( npc_list.size() == 1 ) {
        return npc_list[0];
    }

    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( npc_list.size() );
    for( const npc_ptr &elem : npc_list ) {
        options.push_back( {
            std::to_string( elem->getID().get_value() ), elem->get_name(), true
        } );
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                const_cast<ccb::sim::WorldRuntime *>( effective_world ),
                ccb::protocol::ChoiceSpec::select_one(
                    "talk_function::companion_choose_return",
                    _( "Who should return?" ), std::move( options ) ) );
    if( ans == nullptr ) {
        return nullptr;
    }
    if( !ans->cancelled ) {
        if( ans->selected_index && *ans->selected_index >= 0 &&
            static_cast<std::size_t>( *ans->selected_index ) < npc_list.size() ) {
            return npc_list[static_cast<std::size_t>( *ans->selected_index )];
        }
        if( !ans->selected_id.empty() ) {
            for( const npc_ptr &elem : npc_list ) {
                if( std::to_string( elem->getID().get_value() ) == ans->selected_id ) {
                    return elem;
                }
            }
        }
    }
    ccb::sim::messages::push( effective_world, m_info, "%s",
                              _( "No one returns to your party…" ) );
    return nullptr;
}

npc_ptr talk_function::companion_choose_return( comp_list &npc_list )
{
    return ccb::internal::mission_split::companion_choose_return_from_list( nullptr, npc_list );
}
