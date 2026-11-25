#include "construction.h"

#include <translation.h>
#include <type_id.h>
#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>
#include <memory>
#include <numeric>
#include <optional>
#include <queue>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "action.h"
#include "activity_actor_definitions.h"
#include "character_action_guard.h"
#include "avatar.h"
#include "build_reqs.h"
#include "calendar.h"
#include "cata_scope_helpers.h"
#include "cata_utility.h"
#include "character.h"
#include "color.h"
#include "construction_category.h"
#include "construction_group.h"
#include "coordinates.h"
#include "core/ui_prompt_hook.h"
#include "craft_reservation.h"
#include "crafting.h"
#include "creature.h"
#include "debug.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "finite_water.h"
#include "flag.h"
#include "flexbuffer_json.h"
#include "game.h"
#include "game_constants.h"
#include "generic_factory.h"
#include "input.h"
#include "input_context.h"
#include "input_popup.h"
#include "item.h"
#include "item_group.h"
#include "iteminfo_query.h"
#include "iuse.h"
#include "lua_platform_content.h"
#include "map.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "mapdata.h"
#include "memory_fast.h"
#include "messages.h"
#include "mp_client_conn.h"
#include "mp_inventory_activity.h"
#include "mtype.h"
#include "north_america_soil.h"
#include "npc.h"
#include "options.h"
#include "output.h"
#include "panels.h"
#include "player_activity.h"
#include "point.h"
#include "requirements.h"
#include "rng.h"
#include "skill.h"
#include "temp_crafting_inventory.h"
#include "sounds.h"
#include "string_formatter.h"
#include "translation_cache.h"
#include "translations.h"
#include "trap.h"
#include "ui_manager.h"
#include "uilist.h"
#include "uistate.h"
#include "units.h"
#include "veh_appliance.h"
#include "veh_type.h"
#include "vehicle.h"
#include "visitable.h"
#include "vpart_position.h"


#include "domains/crafting/crafting_internal.h"

static const construction_category_id construction_category_DECONSTRUCT( "DECONSTRUCT" );
static const construction_category_id construction_category_REPAIR( "REPAIR" );
static const construction_group_str_id
construction_group_deconstruct_simple_furniture( "deconstruct_simple_furniture" );
static const ter_str_id ter_t_dirt( "t_dirt" );

using ccb::internal::crafting_split::has_pre_terrain;
using ccb::internal::crafting_split::can_construct;
using ccb::internal::crafting_split::player_can_build;
using ccb::internal::crafting_split::player_can_see_to_build;

static const deferred_color color_title = def_c_light_red; //color for titles
static const deferred_color color_data = def_c_cyan; //color for data parts

static std::string furniture_qualities_string( const furn_id &fid )
{
    std::string ret = "\n";
    // Make a pseudo item instance so we can use qualities_info later
    const item pseudo( fid->crafting_pseudo_item );
    // Set up iteminfo query to show qualities
    std::vector<iteminfo_parts> quality_part = { iteminfo_parts::QUALITIES };
    const iteminfo_query quality_query( quality_part );
    // Render info into info_vec
    std::vector<iteminfo> info_vec;
    pseudo.qualities_info( info_vec, &quality_query, 1, false );
    // Get a newline-separated string of quality info, then parse and print each line
    ret += format_item_info( info_vec, {} );

    return ret;
}

bool has_pre_flags( const construction &con, furn_id const &f, ter_id const &t )
{
    return std::all_of( con.pre_flags.begin(), con.pre_flags.end(), [&f, &t]( auto const & flag ) {
        const bool use_ter = flag.second || f == furn_str_id::NULL_ID();
        return ( use_ter || f->has_flag( flag.first ) ) &&
               ( !use_ter || t->has_flag( flag.first ) );
    } );
}

// Returns a colorized list of pre_flags, red for unmatched flags, green for matched flags.
static std::string has_pre_flags_colorize( const construction &con )
{
    if( con.pre_flags.empty() ) {
        return "";
    }

    std::vector<std::string> flags_colorized;

    const map &here = get_map();

    const tripoint_bub_ms &avatar_pos = get_player_character().pos_bub();
    const auto points = get_map().points_in_radius( avatar_pos, 1 );
    // which of the surrounding points have all the necessary flags
    std::vector<bool> good_points( 9, true );
    // can't build in the player's location
    good_points[4] = false;
    for( const auto &flag : con.pre_flags ) {
        bool has_flag = false;
        size_t index = 0;
        for( const auto &p : points ) {
            if( p != avatar_pos ) {
                const furn_id &f = here.furn( p );
                const ter_id &t = here.ter( p );
                const bool use_ter = flag.second || f == furn_str_id::NULL_ID();
                has_flag = ( use_ter || f->has_flag( flag.first ) ) && ( !use_ter || t->has_flag( flag.first ) );
                if( !has_flag ) {
                    good_points[ index ] = false;
                }
            }
            index++;
        }
        const nc_color color = has_flag ? c_green : c_red;
        flags_colorized.emplace_back( colorize( flag_id( flag.first )->name(), color ) );
    }
    // It's possible that each flag is green because some adjacent location has it
    // but no single location has every flag. That is represented here by coloring
    // the commas and conjunction red.
    const bool has_good_point = std::any_of( good_points.begin(), good_points.end(), []( bool a ) {
        return a;
    } );
    const nc_color color = has_good_point ? c_green : c_red;
    return colorize( enumerate_as_string( flags_colorized ), color );
}

float construction::time_scale() const
{
    //incorporate construction time scaling
    if( get_option < int > ( "CONSTRUCTION_SCALING" ) == 0 ) {
        return calendar::season_ratio();
    } else {
        return get_option < int > ( "CONSTRUCTION_SCALING" ) / 100.0;
    }
}

int construction::adjusted_time() const
{
    return adjusted_time( get_avatar() );
}

int construction::adjusted_time( const Character &builder ) const
{
    int final_time = time;
    int assistants = 0;

    for( Character *elem : builder.get_crafting_helpers() ) {
        if( elem->meets_skill_requirements( *this ) ) {
            assistants++;
        }
    }

    if( assistants >= 2 ) {
        final_time *= 0.4f;
    } else if( assistants == 1 ) {
        final_time *= 0.75f;
    }

    final_time *= time_scale();

    return final_time;
}

std::string construction::get_time_string() const
{
    const time_duration turns = time_duration::from_moves( adjusted_time() );
    return _( "Time to complete: " ) + colorize( to_string( turns ), color_data );
}

std::vector < std::string > construction::get_folded_time_string( int width ) const
{
    std::string time_text = get_time_string();
    std::vector < std::string > folded_time = foldstring( time_text, width );
    return folded_time;
}

bool construction::is_blacklisted() const
{
    return requirements->is_blacklisted();
}

// Using BFS to find the shortest route to create target terrain from empty or base terrain,
std::vector < construction_id > find_build_sequence( const std::string &target_id,
        std::function < bool( construction const & ) > const &filter,
        std::function < bool( construction const & ) > const &can_build )
{
    // make a post_terrain->construction multimap for speedy search
    std::unordered_multimap < std::string, const construction * > construction_map;
    for( construction const &cons : get_constructions() ) {
        if( !filter( cons ) || cons.is_blacklisted() ) {
            continue;
        }
        construction_map.insert( { cons.post_terrain, &cons } );
    }

    std::queue < std::string > terrain_queue;
    std::unordered_map < std::string, std::pair < const construction *, std::string>>
    parent; // pre, cons , post
    std::unordered_set < std::string > visited;

    terrain_queue.push( target_id );
    visited.insert( target_id );
    std::string base_terrain; // Does this route require base_ter as pre_terrain or not
    bool found = false;
    while( !terrain_queue.empty() && !found ) {
        std::string cur_terrain = terrain_queue.front();
        terrain_queue.pop();

        // find all constructions whose post_terrain == cur_terrain
        const auto &range = construction_map.equal_range( cur_terrain );
        const auto &it = parent.find( cur_terrain );
        if( it != parent.end() ) {
            const auto& [cons_ptr, next_terrain] = it->second;
            if( can_build( *cons_ptr ) ) {
                base_terrain = cur_terrain;
                break;
            }
        }

        for( auto it = range.first; it != range.second; ++it ) {
            const construction *cons = it->second;
            // Does this construction require a pre_terrain or not
            std::string pre_terrain = cons->pre_terrain.empty() ? "" : *cons->pre_terrain.begin();

            // skip visited terrain
            if( visited.find( pre_terrain ) != visited.end() ) {
                continue;
            }
            // keep record that this pre_terrain turns into cur_terrain through cons
            visited.insert( pre_terrain );
            parent[pre_terrain] = std::make_pair( cons, cur_terrain );
            terrain_queue.push( pre_terrain );

            // success
            if( can_build( *cons ) ) {
                found = true;
                base_terrain = pre_terrain;
                break;
            }
        }
    }
    // reconstruct the route from base_ter or empty string
    std::string current_terrain = base_terrain;
    // count == 0 means we cannot find a valid route to construct this terrain from the ground up
    // thus skip it.
    if( !found ) {
        return {};
    }
    std::vector < construction_id > ret;
    // go through the parent chain until we find target_terrain
    while( current_terrain != target_id ) {
        auto it = parent.find( current_terrain );
        const auto& [cons_ptr, next_terrain] = it->second;
        ret.emplace_back( cons_ptr->id );
        current_terrain = next_terrain;
    }
    return ret;
}

build_reqs get_build_reqs_for_furn_ter_ids(
    const std::pair < std::map < ter_id, int>, std::map<furn_id, int >> &changed_ids )
{
    ter_id const &base_ter = ter_t_dirt.id();
    build_reqs total_reqs;

    std::map < construction_id, int > total_builds;

    // find the shortest route to create target terrain from empty or base terrain,
    // adding the constructions to the total_builds map
    const auto add_builds = [&total_builds, &base_ter]( const std::string & target_id, int count ) {

        std::vector < construction_id > construction_chain = find_build_sequence( target_id, [](
        construction const & cons ) {
            return !( cons.post_terrain.empty() || cons.pre_terrain.size() > 1 ||
                      cons.category == construction_category_REPAIR ||
                      cons.category == construction_category_DECONSTRUCT );
        }, [&base_ter]( construction const & cons ) {
            return cons.pre_terrain.empty() || *cons.pre_terrain.begin() == base_ter.id().str();
        } );

        // count == 0 means we cannot find a valid route to construct this terrain from the ground up
        // thus skip it.
        if( construction_chain.empty() ) {
            return;
        }
        for( const construction_id con_id : construction_chain ) {
            if( total_builds.find( con_id ) == total_builds.end() ) {
                total_builds[con_id] = 0;
            }
            total_builds[con_id] += count;
        }
    };

    // go through the list of terrains and add their constructions and any pre-constructions
    // to the map of total builds
    for( const auto &ter_data : changed_ids.first ) {
        add_builds( ter_data.first.id().str(), ter_data.second );
    }
    // same, but for furniture
    for( const auto &furn_data : changed_ids.second ) {
        add_builds( furn_data.first.id().str(), furn_data.second );
    }

    for( const auto &build_data : total_builds ) {
        const construction &build = build_data.first.obj();
        const int count = build_data.second;
        total_reqs.time += build.time * count;
        total_reqs.raw_reqs[build.requirements] += count;
        for( const auto &req_skill : build.required_skills ) {
            auto it = total_reqs.skills.find( req_skill.first );
            if( it == total_reqs.skills.end() || it->second < req_skill.second ) {
                total_reqs.skills[req_skill.first] = req_skill.second;
            }
        }
    }

    return total_reqs;
}

namespace ccb::internal::crafting_split
{

void build_construction_info_buffer(
    const int w_height, const std::vector<std::string> &notes,
    const std::vector<construction_group_str_id> &constructs,
    int &select, const int filter_mode, avatar &player_character,
    const temp_crafting_inventory &total_inv, const int available_window_width,
    const nc_color &color_stage, int &available_buffer_height,
    int &current_construct_breakpoint, std::vector<int> &construct_buffer_breakpoints,
    std::vector<std::string> &full_construct_buffer, int &total_project_breakpoints )
{
    std::vector<std::vector<std::string>> construct_buffers;
    //leave room for top and bottom UI text
    available_buffer_height = w_height - 3 - 3 - static_cast<int>( notes.size() );

    if( !constructs.empty() ) {
        if( select >= static_cast<int>( constructs.size() ) ) {
            select = 0;
        }
        const construction_group_str_id &current_group = constructs[select];

        //construct the project list buffer

        // Print stages and their requirement.
        std::vector<const construction *> options = constructions_by_group( current_group );

        construct_buffers.clear();
        current_construct_breakpoint = 0;
        construct_buffer_breakpoints.clear();
        full_construct_buffer.clear();
        int stage_counter = 0;
        for( std::vector<const construction *>::iterator it = options.begin();
             it != options.end(); ++it ) {
            stage_counter++;
            const construction *current_con = *it;
            if( filter_mode == 1 ) {
                // show stages where skills & materials are satisfied but location is not
                if( !( ::player_can_build( player_character, total_inv, *current_con, true ) &&
                       !can_construct( *current_con ) ) ) {
                    continue;
                }
            } else if( filter_mode == 2 ) {
                // show stages that are buildable here (skills & materials + location)
                if( !( ::player_can_build( player_character, total_inv, *current_con, true ) &&
                       can_construct( *current_con ) ) ) {
                    continue;
                }
            }
            // Update the cached availability of components and tools in the requirement object
            current_con->requirements->can_make_with_inventory( &get_player_character(), total_inv,
                    is_crafting_component, 1, craft_flags::none, false );

            std::vector<std::string> current_buffer;

            const auto add_folded = [&]( const std::vector<std::string> &folded ) {
                current_buffer.insert( current_buffer.end(), folded.begin(), folded.end() );
            };
            const auto add_line = [&]( const std::string & line ) {
                add_folded( foldstring( line, available_window_width ) );
            };

            // display final product name only if more than one step.
            // Assume single stage constructions should be clear
            // in their title what their result is.
            if( !current_con->post_terrain.empty() && options.size() > 1 ) {
                //also print out stage number when multiple stages are available
                std::string current_line = string_format( _( "Stage/Variant #%d: " ), stage_counter );

                // print name of the result of each stage
                std::string result_string;
                if( current_con->post_is_furniture ) {
                    result_string = furn_str_id( current_con->post_terrain ).obj().name();
                } else {
                    result_string = ter_str_id( current_con->post_terrain ).obj().name();
                }
                current_line += colorize( result_string, color_title );
                add_line( current_line );

                // display description of the result for multi-stages
                current_line = _( "Result: " );
                if( current_con->post_is_furniture ) {
                    current_line += colorize(
                                        furn_str_id( current_con->post_terrain ).obj().description,
                                        color_data
                                    );
                    furn_id fid( current_con->post_terrain );
                    if( !fid->crafting_pseudo_item.is_empty() ) {
                        current_line += furniture_qualities_string( fid );
                    }
                } else {
                    current_line += colorize(
                                        ter_str_id( current_con->post_terrain ).obj().description,
                                        color_data
                                    );
                }
                add_line( current_line );

                // display description of the result for single stages
            } else if( !current_con->post_terrain.empty() ) {
                std::string current_line = _( "Result: " );
                if( current_con->post_is_furniture ) {
                    current_line += colorize(
                                        furn_str_id( current_con->post_terrain ).obj().description,
                                        color_data
                                    );
                    furn_id fid( current_con->post_terrain );
                    if( !fid->crafting_pseudo_item.is_empty() ) {
                        current_line += furniture_qualities_string( fid );
                    }
                } else {
                    current_line += colorize(
                                        ter_str_id( current_con->post_terrain ).obj().description,
                                        color_data
                                    );
                }
                add_line( current_line );
            }

            // display required skill and difficulty
            if( current_con->required_skills.empty() ) {
                add_line( _( "N/A" ) );
            } else {
                std::string current_line = _( "Required skills: " ) + enumerate_as_string(
                                               current_con->required_skills.begin(), current_con->required_skills.end(),
                [&player_character]( const std::pair<skill_id, int> &skill ) {
                    nc_color col;
                    int s_lvl = player_character.get_skill_level( skill.first );
                    if( s_lvl < skill.second ) {
                        col = c_red;
                    } else if( s_lvl < skill.second * 1.25 ) {
                        col = c_light_blue;
                    } else {
                        col = c_green;
                    }

                    return colorize( string_format( "%s (%d)", skill.first.obj().name(), skill.second ), col );
                }, enumeration_conjunction::none );
                add_line( current_line );
            }

            // TODO: Textify pre_flags to provide a bit more information.
            // Example: First step of dig pit could say something about
            // requiring diggable ground.
            if( !current_con->pre_terrain.empty() ) {
                // C++20 will allow this to be generated on demand with a std::ranges::views::transform
                std::vector<std::string> require_names( current_con->pre_terrain.size() );
                if( current_con->pre_is_furniture ) {
                    std::transform( current_con->pre_terrain.cbegin(), current_con->pre_terrain.cend(),
                    require_names.begin(), []( std::string pre_terrain ) {
                        return furn_str_id( pre_terrain )->name();
                    } );
                } else {
                    std::transform( current_con->pre_terrain.cbegin(), current_con->pre_terrain.cend(),
                    require_names.begin(), []( std::string pre_terrain ) {
                        return ter_str_id( pre_terrain )->name();
                    } );
                }
                //TODO: per-requirement colorizing like has_pre_flags_colorize
                nc_color pre_color = has_pre_terrain( *current_con ) ? c_green : c_red;
                add_line( _( "Requires: " ) + colorize( enumerate_as_string( require_names,
                        enumeration_conjunction::or_ ), pre_color ) );
            }
            if( !current_con->pre_flags.empty() ) {
                add_line( string_format( _( "Required conditions: %s" ), has_pre_flags_colorize( *current_con ) ) );
            }
            if( !current_con->pre_note.empty() ) {
                add_line( _( "Annotation: " ) + colorize( current_con->pre_note, color_data ) );
            }
            // get pre-folded versions of the rest of the construction project to be displayed later

            // get time needed
            add_folded( current_con->get_folded_time_string( available_window_width ) );

            add_folded( current_con->requirements->get_folded_tools_list( &player_character,
                    available_window_width, color_stage, total_inv ) );

            add_folded( current_con->requirements->get_folded_components_list( &player_character,
                    available_window_width, color_stage, total_inv, is_crafting_component ) );

            construct_buffers.push_back( current_buffer );
        }

        //determine where the printing starts for each project, so it can be scrolled to those points
        size_t current_buffer_location = 0;
        for( size_t i = 0; i < construct_buffers.size(); i++ ) {
            construct_buffer_breakpoints.push_back( static_cast<int>( current_buffer_location ) );
            full_construct_buffer.insert( full_construct_buffer.end(), construct_buffers[i].begin(),
                                          construct_buffers[i].end() );

            //handle text too large for one screen
            if( construct_buffers[i].size() > static_cast<size_t>( available_buffer_height ) ) {
                construct_buffer_breakpoints.push_back( static_cast<int>( current_buffer_location +
                        static_cast<size_t>( available_buffer_height ) ) );
            }
            current_buffer_location += construct_buffers[i].size();
            if( i < construct_buffers.size() - 1 ) {
                full_construct_buffer.emplace_back( );
                current_buffer_location++;
            }
        }
        total_project_breakpoints = static_cast<int>( construct_buffer_breakpoints.size() );
    }
}

std::optional<construction_id> construction_menu_headless_choose(
    const std::vector<construction_group_str_id> &available, const bool blueprint )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        avatar &player_character = get_avatar();
        const temp_crafting_inventory &total_inv = player_character.crafting_inventory();
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( available.size() );
        for( size_t i = 0; i < available.size(); ++i ) {
            const bool enabled = blueprint || player_can_build( player_character, total_inv, available[i] );
            options.push_back( {
                static_cast<int>( i ),
                available[i].str(),
                available[i]->name(),
                enabled
            } );
        }
        const std::optional<int> chosen = ccb::core::try_headless_choose(
                                              "construction::menu",
                                              blueprint ? _( "Choose blueprint" ) : _( "Construct" ),
                                              options,
                                              true );
        if( !chosen.has_value() || *chosen < 0 ||
            static_cast<size_t>( *chosen ) >= available.size() ||
            !options[static_cast<size_t>( *chosen )].enabled ) {
            return construction_id( -1 );
        }
        const construction_group_str_id &selected_group = available[static_cast<size_t>( *chosen )];
        if( blueprint ) {
            const std::vector<construction> &list_constructions = get_constructions();
            for( int i = 0; i < static_cast<int>( list_constructions.size() ); ++i ) {
                if( selected_group == list_constructions[i].group ) {
                    return construction_id( i );
                }
            }
            return construction_id( -1 );
        }
        if( selected_group != construction_group_deconstruct_simple_furniture &&
            !player_can_see_to_build( player_character, selected_group ) ) {
            add_msg( m_info, _( "It is too dark to construct right now." ) );
            return construction_id( -1 );
        }
        if( g->warn_player_maybe_anger_local_faction( true ) ) {
            place_construction( { selected_group } );
            uistate.last_construction = selected_group;
        }
        return construction_id( -1 );
    }
    return std::nullopt;
}

void finish_place_construction(
    const tripoint_bub_ms &pnt,
    const std::map<tripoint_bub_ms, const construction *> &valid,
    const std::vector<const construction *> &cons )
{
    map &here = get_map();
    avatar &player_character = get_avatar();
    if( valid.find( pnt ) == valid.end() ) {
        cons.front()->explain_failure( pnt );
        return;
    }
    // Maybe there is already a partial_con on an existing trap, that isn't caught by the usual trap-checking.
    // because the pre-requisite construction is already a trap anyway.
    // This shouldn't normally happen, unless it's a spike pit being built on a pit for example.
    partial_con *pre_c = here.partial_con_at( pnt );
    if( pre_c ) {
        prompt_partial_construction( player_character, pnt );
        return;
    }
    const construction &con = *valid.find( pnt )->second;
    const auto selected = [&]() {
        const restore_on_out_of_scope restore_rng( rng_get_engine() );
        return construction_selection::prepare( player_character, con, here.get_abs( pnt ) );
    }
    ();
    if( selected ) {
        if( cata_mp::is_client_mode() ) {
            cata_mp::client_start_construction( *selected );
        } else {
            selected->start( player_character );
        }
    }
}

} // namespace ccb::internal::crafting_split
