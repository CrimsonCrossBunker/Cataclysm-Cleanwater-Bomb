#include "domains/camp/camp_internal.h"
#include "domains/missions/mission_internal.h"

#include <algorithm>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/worldgen/mapgen_functions.h"
#include "domains/systems/memory_fast.h"
#include "domains/missions/mission.h"
#include "domains/worldgen/north_america_soil.h"
#include "domains/npc/npc.h"
#include "domains/npc/npctalk.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_groups.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/missions/mission_companion.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/game/world_ops.h"
#include "domains/systems/messages.h"
#include "protocol/command.h"
#include "sim/prompts/camp_mission_prompt_port.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"

static const oter_str_id oter_field( "field" );
static const skill_id skill_combat( "combat" );
static const skill_id skill_construction( "construction" );
static const skill_id skill_recruiting( "recruiting" );
static const skill_id skill_speech( "speech" );
static const skill_id skill_survival( "survival" );
static const ter_str_id ter_t_clay( "t_clay" );
static const ter_str_id ter_t_dirt( "t_dirt" );
static const ter_str_id ter_t_dirtmound( "t_dirtmound" );
static const ter_str_id ter_t_grass( "t_grass" );
static const ter_str_id ter_t_grass_dead( "t_grass_dead" );
static const ter_str_id ter_t_grass_golf( "t_grass_golf" );
static const ter_str_id ter_t_grass_long( "t_grass_long" );
static const ter_str_id ter_t_grass_tall( "t_grass_tall" );
static const ter_str_id ter_t_moss( "t_moss" );
static const ter_str_id ter_t_sand( "t_sand" );
static const update_mapgen_id
update_mapgen_faction_expansion_salt_water_pipe_N( "faction_expansion_salt_water_pipe_N" );
static const update_mapgen_id
update_mapgen_faction_expansion_salt_water_pipe_NE( "faction_expansion_salt_water_pipe_NE" );
static const update_mapgen_id
update_mapgen_faction_expansion_salt_water_pipe_swamp_N( "faction_expansion_salt_water_pipe_swamp_N" );
static const update_mapgen_id
update_mapgen_faction_expansion_salt_water_pipe_swamp_NE( "faction_expansion_salt_water_pipe_swamp_NE" );

using namespace ccb::internal::camp_split;

namespace
{

enum class SurveyConfirmResult {
    Pending,
    Finish,
    Continue,
};

SurveyConfirmResult query_survey_finish(
    ccb::sim::WorldRuntime *const world,
    const std::string &choice_id,
    const std::string &prompt )
{
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                world, ccb::protocol::ChoiceSpec::confirm( choice_id, prompt ) );
    if( ans == nullptr ) {
        return SurveyConfirmResult::Pending;
    }
    if( !ans->cancelled && ans->confirmed ) {
        return SurveyConfirmResult::Finish;
    }
    return SurveyConfirmResult::Continue;
}

void apply_salt_water_pipe_update( ccb::sim::WorldRuntime *const wr,
                                   const expansion_salt_water_pipe_segment &segment,
                                   const mission_id &miss_id,
                                   const bool orthogonal, const bool mirror_horizontal,
                                   const bool mirror_vertical, const int rotation )
{
    const update_mapgen_id &update_id = orthogonal ?
                                      update_mapgen_faction_expansion_salt_water_pipe_N :
                                      update_mapgen_faction_expansion_salt_water_pipe_NE;
    run_mapgen_update_func( wr, update_id, segment.point, {}, nullptr, true,
                            mirror_horizontal, mirror_vertical, rotation );
    apply_construction_marker( wr, update_id, segment.point, miss_id.mapgen_args,
                               mirror_horizontal, mirror_vertical, rotation, false );
}

enum class SurveyExpansionPickResult {
    Selected,
    Unsupported,
    Pending,
};

SurveyExpansionPickResult pick_survey_expansion_recipe(
    ccb::sim::WorldRuntime *const rt, overmapbuffer &omb, const tripoint_abs_omt &where,
    const int step, recipe_id &expansion_out )
{
    const oter_id &omt_ref = omb.ter( where );
    const std::optional<mapgen_arguments> *maybe_args = omb.mapgen_args( where );
    const auto &pos_expansions = recipe_group::get_recipes_by_id( "all_faction_base_expansions",
        omt_ref, maybe_args );
    if( pos_expansions.empty() ) {
        return SurveyExpansionPickResult::Unsupported;
    }
    std::vector<std::pair<std::string, std::string>> exp_option_pairs;
    exp_option_pairs.reserve( pos_expansions.size() );
    for( const auto &entry : pos_expansions ) {
        exp_option_pairs.emplace_back( entry.first.str(), entry.second.translated() );
    }
    bool exp_pending = false;
    const std::string chosen_exp_id = select_camp_option_choice(
        rt, exp_option_pairs, _( "Select an expansion:" ),
        "basecamp::survey_return::expansion_" + std::to_string( step ), &exp_pending );
    if( exp_pending ) {
        return SurveyExpansionPickResult::Pending;
    }
    expansion_out = chosen_exp_id.empty() ? recipe_id::NULL_ID() : recipe_id( chosen_exp_id );
    return SurveyExpansionPickResult::Selected;
}

SurveyConfirmResult run_survey_expansion_placement(
    basecamp &camp, ccb::sim::WorldRuntime *const rt, npc &comp,
    const tripoint_abs_omt &where, const point_rel_omt &dir,
    const recipe_id &expansion_type, const int step,
    bool mirror_horizontal, bool mirror_vertical, int rotation )
{
    const ret_val<void> has_vehicle_collision = run_mapgen_update_func( rt,
        update_mapgen_id( expansion_type.str() ), where, {}, nullptr, true,
        mirror_horizontal, mirror_vertical, rotation );
    if( has_vehicle_collision.success() ) {
        rt->overmaps()->ter_set( where, oter_id( expansion_type.str() ) );
        camp.add_expansion( expansion_type.str(), where, dir );
        return SurveyConfirmResult::Finish;
    }
    const std::string collision_msg = string_format(
        _( "%1$s failed to add the %2$s expansion, %3$s vehicle/appliance seems to be in the way." ),
        comp.disp_name(), expansion_type->blueprint_name(), has_vehicle_collision.str() );
    const SurveyConfirmResult res = query_survey_finish(
        rt, "basecamp::survey_return::collision_" + std::to_string( step ),
        collision_msg + "\n\n" +
        _( "Do you want to finish this mission?  If not, another tile can be checked, or you can try again after clearing away the obstacle." ) );
    if( res != SurveyConfirmResult::Pending ) {
        ccb::sim::messages::push( rt, m_info, "%s", collision_msg );
    }
    return res;
}

} // namespace

bool basecamp::salt_water_pipe_swamp_return( const mission_id &miss_id,
        const comp_list &npc_list )
{
    const point_rel_omt dir = miss_id.dir.value();  //  Will always have a value

    expansion_salt_water_pipe *pipe = nullptr;

    bool found = false;
    for( expansion_salt_water_pipe *element : salt_water_pipes ) {
        if( element->expansion == dir ) {
            pipe = element;
            found = true;
            break;
        }
    }

    if( !found ) {
        ccb::sim::messages::push(
            world(), m_info, "%s",
            _( "Error: Failed to find the pipe task that was to be constructed" ) );
        return false;
    }

    point_rel_omt connection_dir = pipe->connection_direction;
    const int segment_number = 0;

    point_rel_omt next_construction_direction;

    if( segment_number == pipe->segments.size() - 1 ) {
        next_construction_direction = { -connection_dir.x(), -connection_dir.y()};
    } else {
        next_construction_direction = { pipe->segments[segment_number + 1].point.x() - pipe->segments[segment_number].point.x(),
                                        pipe->segments[segment_number + 1].point.y() - pipe->segments[segment_number].point.y()
                                      };
    }

    bool orthogonal = true;
    bool mirror_horizontal = false;
    bool mirror_vertical = false;
    int rotation = 0;

    salt_water_pipe_orientation_adjustment( next_construction_direction, orthogonal, mirror_vertical,
                                            mirror_horizontal, rotation );

    if( orthogonal ) {
        run_mapgen_update_func( world(), update_mapgen_faction_expansion_salt_water_pipe_swamp_N,
                                pipe->segments[segment_number].point, {}, nullptr, true,
                                mirror_horizontal, mirror_vertical, rotation );
        apply_construction_marker( world(), update_mapgen_faction_expansion_salt_water_pipe_swamp_N,
                                   pipe->segments[segment_number].point,
                                   miss_id.mapgen_args, mirror_horizontal,
                                   mirror_vertical, rotation, false );
    } else {
        run_mapgen_update_func( world(), update_mapgen_faction_expansion_salt_water_pipe_swamp_NE,
                                pipe->segments[segment_number].point, {}, nullptr, true,
                                mirror_horizontal, mirror_vertical, rotation );
        apply_construction_marker(
            world(), update_mapgen_faction_expansion_salt_water_pipe_swamp_NE,
            pipe->segments[segment_number].point,
            miss_id.mapgen_args, mirror_horizontal,
            mirror_vertical, rotation, false );
    }

    pipe->segments[segment_number].finished = true;

    auto e = expansions.find( dir );
    //  Should be safe as the caller has already checked the result. Repeating rather than adding an additional parameter to the function.

    size_t finished_segments = 0;
    for( const std::vector<expansion_salt_water_pipe_segment>::iterator::value_type &element :
         pipe->segments ) {
        if( element.finished ) {
            finished_segments++;
        }
    }

    //  This is the last segment, so we can now allow the salt water pump to be constructed.
    if( finished_segments == pipe->segments.size() ) {
        const std::string token = salt_water_pipe_string_base + "0" + salt_water_pipe_string_suffix;
        if( e->second.provides.find( token ) == e->second.provides.end() ) {
            e->second.provides[token] = 0;
        }
        e->second.provides[token]++;
    }

    update_provides( miss_id.parameters, e->second );
    update_resources( miss_id.parameters );

    for( const npc_ptr &comp : npc_list ) {
        finish_return( *comp, true,
                       _( "returns from construction of the salt water pipe swamp segment…" ), "construction", 2 );
    }

    return true;
}

bool basecamp::salt_water_pipe_return( const mission_id &miss_id,
                                       const comp_list &npc_list )
{
    const recipe &making = recipe_id( miss_id.parameters ).obj();
    const point_rel_omt dir = miss_id.dir.value();  //  Will always have a value

    expansion_salt_water_pipe *pipe = nullptr;

    bool found = false;
    for( expansion_salt_water_pipe *element : salt_water_pipes ) {
        if( element->expansion == dir ) {
            pipe = element;
            found = true;
            break;
        }
    }

    if( !found ) {
        ccb::sim::messages::push(
            world(), m_info, "%s",
            _( "Error: Failed to find the pipe task that was to be constructed" ) );
        return false;
    }

    point_rel_omt connection_dir = pipe->connection_direction;
    const int segment_number = salt_water_pipe_segment_of( making );

    if( segment_number == -1 ) {
        return false;
    }

    const point_rel_omt previous_construction_direction = { pipe->segments[segment_number - 1].point.x() - pipe->segments[segment_number].point.x(),
                                                            pipe->segments[segment_number - 1].point.y() - pipe->segments[segment_number].point.y()
                                                          };

    point_rel_omt next_construction_direction;

    if( segment_number == static_cast<int>( pipe->segments.size() - 1 ) ) {
        next_construction_direction = { -connection_dir.x(), -connection_dir.y()};
    } else {
        next_construction_direction = { pipe->segments[segment_number + 1].point.x() - pipe->segments[segment_number].point.x(),
                                        pipe->segments[segment_number + 1].point.y() - pipe->segments[segment_number].point.y()
                                      };
    }

    bool orthogonal = true;
    bool mirror_horizontal = false;
    bool mirror_vertical = false;
    int rotation = 0;

    salt_water_pipe_orientation_adjustment( previous_construction_direction, orthogonal,
                                            mirror_vertical, mirror_horizontal, rotation );
    apply_salt_water_pipe_update( world(), pipe->segments[segment_number], miss_id,
                                  orthogonal, mirror_horizontal, mirror_vertical, rotation );

    salt_water_pipe_orientation_adjustment( next_construction_direction, orthogonal, mirror_vertical,
                                            mirror_horizontal, rotation );
    apply_salt_water_pipe_update( world(), pipe->segments[segment_number], miss_id,
                                  orthogonal, mirror_horizontal, mirror_vertical, rotation );

    pipe->segments[segment_number].finished = true;

    auto e = expansions.find( dir );
    //  Should be safe as the caller has already checked the result. Repeating rather than adding an additional parameter to the function.

    size_t finished_segments = 0;
    for( const std::vector<expansion_salt_water_pipe_segment>::iterator::value_type &element :
         pipe->segments ) {
        if( element.finished ) {
            finished_segments++;
        }
    }

    //  This is the last segment, so we can now allow the salt water pump to be constructed.
    if( finished_segments == pipe->segments.size() ) {
        const std::string token = salt_water_pipe_string_base + "0" + salt_water_pipe_string_suffix;
        if( e->second.provides.find( token ) == e->second.provides.end() ) {
            e->second.provides[token] = 0;
        }
        e->second.provides[token]++;
    }

    update_provides( miss_id.parameters, e->second );
    update_resources( miss_id.parameters );

    for( const npc_ptr &comp : npc_list ) {
        finish_return( *comp, true, _( "returns from construction of a salt water pipe segment…" ),
                       "construction", 2 );
    }

    return true;
}


void basecamp::recruit_return( const mission_id &miss_id, int score )
{
    const std::string msg = _( "returns from searching for recruits with "
                               "a bit more experience…" );
    npc_ptr comp = mission_return( miss_id, 4_days, true, msg, skill_recruiting.str(), 2 );
    if( comp == nullptr ) {
        return;
    }

    npc_ptr recruit;
    //Success of finding an NPC to recruit, based on survival/tracking
    float skill = comp->get_skill_level( skill_survival );
    if( ccb::sim::random::range( ( comp != nullptr ? comp->world() : nullptr ),  1,
                                 20 ) + skill > 17 ) {
        recruit = make_shared_fast<npc>();
        recruit->bind_world( world() );
        recruit->normalize();
        recruit->randomize();
        ccb::sim::messages::push(
            world(), m_info, "%s",
            string_format( _( "%s encountered %s…" ), comp->get_name(), recruit->get_name() ) );
    } else {
        ccb::sim::messages::push(
            world(), m_info, "%s",
            string_format( _( "%s didn't find anyone to recruit…" ), comp->get_name() ) );
        return;
    }
    //Chance of convincing them to come back
    skill = ( 100 * comp->get_skill_level( skill_speech ) + score ) / 100;
    if( ccb::sim::random::range( ( comp != nullptr ? comp->world() : nullptr ),  1,
                                 20 ) + skill  > 19 ) {
        ccb::sim::messages::push(
            world(), m_info, "%s",
            string_format( _( "%s convinced %s to hear a recruitment offer from you…" ), comp->get_name(),
                           recruit->get_name() ) );
    } else {
        ccb::sim::messages::push(
            world(), m_info, "%s",
            string_format( _( "%s wasn't interested in anything %s had to offer…" ), recruit->get_name(),
                           comp->get_name() ) );
        return;
    }
    //Stat window
    //Stat window
    int appeal = ccb::sim::random::range( ( comp != nullptr ? comp->world() : nullptr ),  -5,
                                          3 ) + std::min( skill / 3, 3.0f );
    int food_desire = ccb::sim::random::range( ( comp != nullptr ? comp->world() : nullptr ),  0, 5 );
    if( !ccb::sim::prompts::negotiate_camp_recruit_offer( *this, *recruit, appeal, food_desire ) ) {
        return;
    }
    // Roll for recruitment
    if( ccb::sim::random::range( ( comp != nullptr ? comp->world() : nullptr ),  1,
                                 20 ) + appeal >= 10 ) {
        ccb::sim::messages::push(
            world(), m_info, "%s",
            string_format( _( "%s has been convinced to join!" ), recruit->get_name() ) );
    } else {
        ccb::sim::messages::push(
            world(), m_info, "%s",
            string_format( _( "%s wasn't interested…" ), recruit->get_name() ) );
        // nullptr;
        return;
    }
    // Time durations always subtract from camp food supply
    if( food_desire > 0 ) {
        camp_food_supply( 1_days * food_desire );
    }
    ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->primary_avatar() != nullptr && rt->overmaps() != nullptr &&
                 rt->missions() != nullptr );
    Character &player_character = rt->u();
    recruit->spawn_at_precise( player_character.pos_abs() + point( -4, -4 ) );
    overmapbuffer &omb = *rt->overmaps();
    omb.insert_npc( recruit );
    recruit->form_opinion( player_character );
    recruit->mission = NPC_MISSION_NULL;
    recruit->add_new_mission( rt->missions()->reserve_random( ORIGIN_ANY_NPC,
                              recruit->pos_abs_omt(),
                              recruit->getID() ) );
    talk_function::follow( *recruit );
    ccb::domains::game::load_npcs( *rt );
}


void basecamp::combat_mission_return( const mission_id &miss_id )
{
    npc_ptr comp = companion_choose_return( miss_id, 3_hours );
    if( comp != nullptr ) {
        bool patrolling = miss_id.id == Camp_Combat_Patrol;
        comp_list patrol;
        ccb::sim::WorldRuntime *const rt = world();
        cata_assert( rt != nullptr && rt->overmaps() != nullptr );
        overmapbuffer &omb = *rt->overmaps();
        npc_ptr guy = omb.find_npc( comp->getID() );
        if( guy ) {
            patrol.push_back( guy );
        }
        for( tripoint_abs_omt &pt : comp->companion_mission_points ) {
            // // Crossing water is at least temporarily avoided due to the introduction of
            // // pathfinding to the mission system.
            // const oter_id &omt_ref = overmap_buffer.ter( pt );
            // int swim = comp->get_skill_level( skill_swimming );
            // if( is_river( omt_ref ) && swim < 2 ) {
            //     if( swim == 0 ) {
            //         notify( _( "Your companion hit a river and didn't know how to swim…" ) );
            //     } else {
            //         notify( _( "Your companion hit a river and didn't know how to swim well "
            //                    "enough to cross…" ) );
            //     }
            //     break;
            // }
            comp->identity().death_drops = false;
            bool outcome = ccb::internal::mission_split::companion_om_combat_check(
                               world(), patrol, pt, patrolling );
            comp->identity().death_drops = true;
            if( outcome ) {
                omb.reveal( pt, 2 );
            } else if( comp->is_dead() ) {
                ccb::sim::messages::push(
                    rt, m_info, "%s",
                    string_format( _( "%s didn't return from patrol…" ), comp->get_name() ) );
                ccb::domains::character::place_corpse( *(comp),  pt );
                omb.add_note( pt, "DEAD NPC" );
                omb.remove_npc( comp->getID() );
                return;
            }
        }
        const std::string msg = _( "returns from patrol…" );
        finish_return( *comp, true, msg, skill_combat.str(), 4 );
    }
}

bool basecamp::survey_field_return( const mission_id &miss_id )
{
    const std::string abort_msg = _( "stops looking for terrain to turn into fields…" );
    npc_ptr comp = companion_choose_return( miss_id, 0_hours );
    if( comp == nullptr ) {
        return false;
    }

    ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr && rt->overmaps() != nullptr );
    tripoint_abs_omt where( rt->player().pos_abs_omt() );

    for( int step = 0; ; ++step ) {
        const std::optional<ccb::protocol::world_coord> where_wc =
            ccb::sim::prompts::omap_choose_point(
                string_format( _( "Select a tile up to %d tiles away." ), 1 ), false, INT_MAX );
        if( !where_wc ) {
            return false;
        }
        where = tripoint_abs_omt( where_wc->x, where_wc->y, where_wc->z );

        int dist = rl_dist( where.xy(), omt_pos.xy() );
        if( dist != 1 ) {
            ccb::sim::messages::push(
                rt, m_info, "%s",
                string_format( _( "You must select a tile within %d range of the camp" ), 1 ) );
            continue;
        }
        if( omt_pos.z() != where.z() ) {
            ccb::sim::messages::push(
                rt, m_info, "%s",
                _( "Expansions must be on the same level as the camp" ) );
            continue;
        }
        const point_rel_omt dir = talk_function::om_simple_dir( omt_pos, where );
        if( expansions.find( dir ) != expansions.end() ) {
            const SurveyConfirmResult res = query_survey_finish(
                rt, "basecamp::survey_field_return::existing_" + std::to_string( step ),
                _( "You already have an expansion at that location.  Do you want to finish this mission?  If not, another tile can be checked." ) );
            if( res == SurveyConfirmResult::Pending ) {
                return false;
            }
            if( res == SurveyConfirmResult::Finish ) {
                finish_return( *comp, true, abort_msg, skill_construction.str(), 0 );
                return true;
            }
            continue;
        }

        overmapbuffer &omb = *rt->overmaps();
        if( omb.ter_existing( where ) == oter_field ) {
            const SurveyConfirmResult res = query_survey_finish(
                rt, "basecamp::survey_field_return::already_field_" + std::to_string( step ),
                _( "This location is already a field.  Do you want to finish this mission?  If not, another tile can be checked." ) );
            if( res == SurveyConfirmResult::Pending ) {
                return false;
            }
            if( res == SurveyConfirmResult::Finish ) {
                finish_return( *comp, true, abort_msg, skill_construction.str(), 0 );
                return true;
            }
            continue;
        }

        tinymap target( world() );
        target.load( where, false );
        int mismatch_tiles = 0;
        const tripoint_omt_ms mapmin{ 0, 0, where.z() };
        const tripoint_omt_ms mapmax = { 2 * SEEX - 1, 2 * SEEY - 1, where.z() };
        const std::unordered_set<ter_str_id> match_terrains = { ter_t_clay, ter_t_dirt, ter_t_dirtmound, ter_t_grass, ter_t_grass_dead, ter_t_grass_golf, ter_t_grass_long, ter_t_grass_tall, ter_t_moss, ter_t_sand };
        for( const tripoint_omt_ms &p : target.points_in_rectangle( mapmin, mapmax ) ) {
            if( match_terrains.count( north_america::canonical_soil( target.ter( p ) ).id() ) == 0 ) {
                mismatch_tiles++;
            }
        }

        if( mismatch_tiles > 0 ) {
            const SurveyConfirmResult res = query_survey_finish(
                rt, "basecamp::survey_field_return::blocked_" + std::to_string( step ),
                string_format(
                    _( "This location has %d tiles blocking it from being converted.  Do you want to finish this mission?  If not, another tile can be checked." ),
                    mismatch_tiles ) );
            if( res == SurveyConfirmResult::Pending ) {
                return false;
            }
            if( res == SurveyConfirmResult::Finish ) {
                finish_return( *comp, true, abort_msg, skill_construction.str(), 0 );
                return true;
            }
            continue;
        }

        const SurveyConfirmResult res = query_survey_finish(
            rt, "basecamp::survey_field_return::converted_" + std::to_string( step ),
            _( "This location has now been converted into a field!  Do you want to finish the mission?  If not, another tile can be checked." ) );
        if( res == SurveyConfirmResult::Pending ) {
            return false;
        }
        omb.ter_set( where, oter_field );
        if( res == SurveyConfirmResult::Finish ) {
            finish_return( *comp, true, abort_msg, skill_construction.str(), 0 );
            return true;
        }
        continue;
    }
}

bool basecamp::survey_return( const mission_id &miss_id )
{
    const std::string abort_msg = _( "gives up trying to create an expansion…" );
    npc_ptr comp = companion_choose_return( miss_id, 3_hours );
    if( comp == nullptr ) {
        return false;
    }

    ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr && rt->overmaps() != nullptr );
    tripoint_abs_omt where( rt->player().pos_abs_omt() );

    for( int step = 0; ; ++step ) {
        const std::optional<ccb::protocol::world_coord> where_wc =
            ccb::sim::prompts::omap_choose_point(
                string_format( _( "Select a tile up to %d tiles away." ), 1 ), false, INT_MAX );
        if( !where_wc ) {
            return false;
        }
        where = tripoint_abs_omt( where_wc->x, where_wc->y, where_wc->z );

        int dist = rl_dist( where.xy(), omt_pos.xy() );
        if( dist != 1 ) {
            ccb::sim::messages::push(
                rt, m_info, "%s",
                string_format( _( "You must select a tile within %d range of the camp" ), 1 ) );
            continue;
        }
        if( omt_pos.z() != where.z() ) {
            ccb::sim::messages::push(
                rt, m_info, "%s",
                _( "Expansions must be on the same level as the camp" ) );
            continue;
        }
        const point_rel_omt dir = talk_function::om_simple_dir( omt_pos, where );
        if( expansions.find( dir ) != expansions.end() ) {
            const SurveyConfirmResult res = query_survey_finish(
                rt, "basecamp::survey_return::existing_" + std::to_string( step ),
                _( "You already have an expansion at that location.  Do you want to finish this mission?  If not, another tile can be checked." ) );
            if( res == SurveyConfirmResult::Pending ) {
                return false;
            }
            if( res == SurveyConfirmResult::Finish ) {
                finish_return( *comp, true, abort_msg, skill_construction.str(), 0 );
                return true;
            }
            continue;
        }

        overmapbuffer &omb = *rt->overmaps();
        recipe_id expansion_type = recipe_id::NULL_ID();
        const SurveyExpansionPickResult pick = pick_survey_expansion_recipe(
            rt, omb, where, step, expansion_type );
        if( pick == SurveyExpansionPickResult::Pending ) {
            return false;
        }
        if( pick == SurveyExpansionPickResult::Unsupported ) {
            const SurveyConfirmResult res = query_survey_finish(
                rt, "basecamp::survey_return::unsupported_" + std::to_string( step ),
                string_format(
                    _( "You can't build any expansion in a %s.  Do you want to finish this mission?  If not, another tile can be checked." ),
                    omb.ter( where ).id().c_str() ) );
            if( res == SurveyConfirmResult::Pending ) {
                return false;
            }
            if( res == SurveyConfirmResult::Finish ) {
                finish_return( *comp, true, abort_msg, skill_construction.str(), 0 );
                return true;
            }
            continue;
        }

        std::string placement_error;
        const bool placement_is_valid =
            expansion_type != recipe_id::NULL_ID() &&
            platform_validate_expansion_placement( expansion_type.str(), where, placement_error );

        bool mirror_horizontal;
        bool mirror_vertical;
        int rotation;

        if( !placement_is_valid ||
            !extract_and_check_orientation_flags( expansion_type,
                    dir,
                    mirror_horizontal,
                    mirror_vertical,
                    rotation,
                    "%s failed to build the %s expansion",
                    comp->disp_name() ) ) {
            const SurveyConfirmResult res = query_survey_finish(
                rt, "basecamp::survey_return::invalid_" + std::to_string( step ),
                _( "Do you want to finish this mission?  If not, another tile can be checked." ) );
            if( res == SurveyConfirmResult::Pending ) {
                return false;
            }
            if( res == SurveyConfirmResult::Finish ) {
                finish_return( *comp, true, abort_msg, skill_construction.str(), 0 );
                return true;
            }
            continue;
        }

        const SurveyConfirmResult placed = run_survey_expansion_placement(
            *this, rt, *comp, where, dir, expansion_type, step,
            mirror_horizontal, mirror_vertical, rotation );
        if( placed == SurveyConfirmResult::Pending ) {
            return false;
        }
        if( placed == SurveyConfirmResult::Finish ) {
            const bool did_expand = omb.ter( where ) == oter_id( expansion_type.str() );
            const std::string msg = did_expand ?
                                    _( "returns from surveying for the expansion." ) : abort_msg;
            finish_return( *comp, true, msg, skill_construction.str(), did_expand ? 2 : 0 );
            return true;
        }
        continue;
    }
}

