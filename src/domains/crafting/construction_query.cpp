#include "domains/crafting/construction.h"

#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cstddef>
#include <optional>
#include <queue>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/character_action_guard.h"
#include "domains/crafting/build_reqs.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/crafting.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/systems/event_bus.h"
#include "domains/map/finite_water.h"
#include "domains/items/flag.h"
#include "domains/systems/generic_factory.h"
#include "domains/items/item_group.h"
#include "domains/items/iteminfo_query.h"
#include "domains/iuse/iuse.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "activities/player_activity.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"
#include "domains/character/skill.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/veh_type.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"


#include "domains/crafting/crafting_internal.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/character/character.h"
#include "domains/map/map.h"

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

static std::string furniture_qualities_string( const furn_id &fid,
        const ccb::sim::WorldRuntime *world )
{
    std::string ret = "\n";
    // Make a pseudo item instance so we can use qualities_info later
    const item pseudo( fid->crafting_pseudo_item );
    // Set up iteminfo query to show qualities
    std::vector<iteminfo_parts> quality_part = { iteminfo_parts::QUALITIES };
    const iteminfo_query quality_query( quality_part );
    // Render info into info_vec
    std::vector<iteminfo> info_vec;
    ccb::domains::items::qualities_info( pseudo, info_vec, &quality_query, 1, false, world );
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
static std::string has_pre_flags_colorize( const map &here, const Character &player_character,
        const construction &con )
{
    if( con.pre_flags.empty() ) {
        return "";
    }

    std::vector<std::string> flags_colorized;

    const tripoint_bub_ms &avatar_pos = player_character.pos_bub();
    const auto points = here.points_in_radius( avatar_pos, 1 );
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

float construction::time_scale( const ccb::sim::WorldRuntime *const world ) const
{
    //incorporate construction time scaling
    if( options_manager::get_option<int>( ( world != nullptr ? world->options() : nullptr ),
                                          "CONSTRUCTION_SCALING" ) == 0 ) {
        return calendar::season_ratio( world );
    } else {
        return options_manager::get_option<int>( ( world != nullptr ? world->options() : nullptr ),
                "CONSTRUCTION_SCALING" ) / 100.0;
    }
}

int construction::adjusted_time( const Character &builder ) const
{
    int final_time = time;
    int assistants = 0;

    for( Character *elem : ccb::domains::character::get_crafting_helpers( builder ) ) {
        if( elem->meets_skill_requirements( *this ) ) {
            assistants++;
        }
    }

    if( assistants >= 2 ) {
        final_time *= 0.4f;
    } else if( assistants == 1 ) {
        final_time *= 0.75f;
    }

    final_time *= time_scale( builder.world() );

    return final_time;
}

std::string construction::get_time_string( const Character &builder ) const
{
    const time_duration turns = time_duration::from_moves( adjusted_time( builder ) );
    return _( "Time to complete: " ) + colorize( to_string( builder.world(), turns ), color_data );
}

std::vector < std::string > construction::get_folded_time_string( int width,
        const Character &builder ) const
{
    std::string time_text = get_time_string( builder );
    std::vector < std::string > folded_time = foldstring( time_text, width );
    return folded_time;
}

bool construction::is_blacklisted() const
{
    return requirements->is_blacklisted();
}

namespace
{

std::vector<construction_id> find_build_sequence_from_map(
    const std::string &target_id,
    const std::unordered_multimap<std::string, const construction *> &construction_map,
    const std::function<bool( construction const & )> &can_build )
{
    std::queue<std::string> terrain_queue;
    std::unordered_map<std::string, std::pair<const construction *, std::string>>
            parent; // pre, cons , post
    std::unordered_set<std::string> visited;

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

        for( auto map_it = range.first; map_it != range.second; ++map_it ) {
            const construction *cons = map_it->second;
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
    std::vector<construction_id> ret;
    // go through the parent chain until we find target_terrain
    while( current_terrain != target_id ) {
        auto it = parent.find( current_terrain );
        const auto& [cons_ptr, next_terrain] = it->second;
        ret.emplace_back( cons_ptr->id );
        current_terrain = next_terrain;
    }
    return ret;
}

} // namespace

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

    return find_build_sequence_from_map( target_id, construction_map, can_build );
}

build_reqs get_build_reqs_for_furn_ter_ids(
    const std::pair < std::map < ter_id, int>, std::map<furn_id, int >> &changed_ids,
    build_reqs_lookup_cache *const cache )
{
    ter_id const &base_ter = ter_t_dirt.id();
    build_reqs total_reqs;

    std::map < construction_id, int > total_builds;
    build_reqs_lookup_cache local_cache;
    build_reqs_lookup_cache &active_cache = cache != nullptr ? *cache : local_cache;
    if( !active_cache.initialized ) {
        for( construction const &cons : get_constructions() ) {
            if( cons.post_terrain.empty() || cons.pre_terrain.size() > 1 ||
                cons.category == construction_category_REPAIR ||
                cons.category == construction_category_DECONSTRUCT ||
                cons.is_blacklisted() ) {
                continue;
            }
            active_cache.construction_map.insert( { cons.post_terrain, &cons } );
        }
        active_cache.initialized = true;
    }

    const auto can_build = [&base_ter]( construction const & cons ) {
        return cons.pre_terrain.empty() || *cons.pre_terrain.begin() == base_ter.id().str();
    };

    // find the shortest route to create target terrain from empty or base terrain,
    // adding the constructions to the total_builds map
    const auto add_builds = [&total_builds, &active_cache, &can_build](
    const std::string & target_id, const int count ) {
        auto seq_it = active_cache.sequence_cache.find( target_id );
        if( seq_it == active_cache.sequence_cache.end() ) {
            seq_it = active_cache.sequence_cache.emplace(
                         target_id,
                         find_build_sequence_from_map(
                             target_id, active_cache.construction_map, can_build ) ).first;
        }
        const std::vector<construction_id> &construction_chain = seq_it->second;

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

namespace
{

std::vector<std::string> format_construction_stage_buffer(
    const construction &current_con, const int stage_counter, const bool multi_stage,
    Character &player_character, const temp_crafting_inventory &total_inv,
    const int available_window_width, const nc_color &color_stage )
{
    std::vector<std::string> current_buffer;
    const auto add_folded = [&]( const std::vector<std::string> &folded ) {
        current_buffer.insert( current_buffer.end(), folded.begin(), folded.end() );
    };
    const auto add_line = [&]( const std::string & line ) {
        add_folded( foldstring( line, available_window_width ) );
    };

    if( !current_con.post_terrain.empty() ) {
        if( multi_stage ) {
            const std::string result_string = current_con.post_is_furniture
                                              ? furn_str_id( current_con.post_terrain ).obj().name()
                                              : ter_str_id( current_con.post_terrain ).obj().name();
            add_line( string_format( _( "Stage/Variant #%d: " ), stage_counter ) +
                      colorize( result_string, color_title ) );
        }
        std::string current_line = _( "Result: " );
        if( current_con.post_is_furniture ) {
            current_line += colorize( furn_str_id( current_con.post_terrain ).obj().description, color_data );
            furn_id fid( current_con.post_terrain );
            if( !fid->crafting_pseudo_item.is_empty() ) {
                current_line += furniture_qualities_string( fid, player_character.world() );
            }
        } else {
            current_line += colorize( ter_str_id( current_con.post_terrain ).obj().description, color_data );
        }
        add_line( current_line );
    }

    if( current_con.required_skills.empty() ) {
        add_line( _( "N/A" ) );
    } else {
        std::string current_line = _( "Required skills: " ) + enumerate_as_string(
                                       current_con.required_skills.begin(), current_con.required_skills.end(),
        [&player_character]( const std::pair<skill_id, int> &skill ) {
            const int s_lvl = player_character.get_skill_level( skill.first );
            const nc_color col = s_lvl < skill.second ? c_red
                                 : s_lvl < skill.second * 1.25 ? c_light_blue : c_green;
            return colorize( string_format( "%s (%d)", skill.first.obj().name(), skill.second ), col );
        }, enumeration_conjunction::none );
        add_line( current_line );
    }

    if( !current_con.pre_terrain.empty() ) {
        std::vector<std::string> require_names( current_con.pre_terrain.size() );
        if( current_con.pre_is_furniture ) {
            std::transform( current_con.pre_terrain.cbegin(), current_con.pre_terrain.cend(),
            require_names.begin(), []( const std::string & pre_terrain ) {
                return furn_str_id( pre_terrain )->name();
            } );
        } else {
            std::transform( current_con.pre_terrain.cbegin(), current_con.pre_terrain.cend(),
            require_names.begin(), []( const std::string & pre_terrain ) {
                return ter_str_id( pre_terrain )->name();
            } );
        }
        const nc_color pre_color = ( player_character.world() != nullptr &&
                                     player_character.world()->active_map_context() &&
                                     has_pre_terrain( player_character.world()->current_map(),
                                             player_character, current_con ) )
                                   ? c_green : c_red;
        add_line( _( "Requires: " ) + colorize( enumerate_as_string( require_names,
                                                enumeration_conjunction::or_ ), pre_color ) );
    }
    if( !current_con.pre_flags.empty() && player_character.world() != nullptr &&
        player_character.world()->active_map_context() ) {
        add_line( string_format( _( "Required conditions: %s" ),
                                 has_pre_flags_colorize( player_character.world()->current_map(),
                                         player_character, current_con ) ) );
    }
    if( !current_con.pre_note.empty() ) {
        add_line( _( "Annotation: " ) + colorize( current_con.pre_note, color_data ) );
    }

    add_folded( current_con.get_folded_time_string( available_window_width, player_character ) );
    add_folded( current_con.requirements->get_folded_tools_list(
                    &player_character, available_window_width, color_stage, total_inv ) );
    add_folded( current_con.requirements->get_folded_components_list(
                    &player_character, available_window_width, color_stage, total_inv, is_crafting_component ) );
    return current_buffer;
}

} // namespace

void build_construction_info_buffer(
    const int w_height, const std::vector<std::string> &notes,
    const std::vector<construction_group_str_id> &constructs,
    int &select, const int filter_mode, Character &player_character,
    const temp_crafting_inventory &total_inv, const int available_window_width,
    const nc_color &color_stage, int &available_buffer_height,
    int &current_construct_breakpoint, std::vector<int> &construct_buffer_breakpoints,
    std::vector<std::string> &full_construct_buffer, int &total_project_breakpoints )
{
    available_buffer_height = w_height - 3 - 3 - static_cast<int>( notes.size() );
    if( constructs.empty() ) {
        return;
    }
    if( select >= static_cast<int>( constructs.size() ) ) {
        select = 0;
    }
    const std::vector<const construction *> options = constructions_by_group( constructs[select] );
    std::vector<std::vector<std::string>> construct_buffers;
    current_construct_breakpoint = 0;
    construct_buffer_breakpoints.clear();
    full_construct_buffer.clear();

    const map *const here = ( player_character.world() != nullptr &&
                              player_character.world()->active_map_context() )
                            ? &player_character.world()->current_map() : nullptr;
    int stage_counter = 0;
    for( const construction *current_con : options ) {
        stage_counter++;
        if( filter_mode == 1 ) {
            if( !( ::player_can_build( player_character, total_inv, *current_con, true ) &&
                   ( here == nullptr || !can_construct( *here, player_character, *current_con ) ) ) ) {
                continue;
            }
        } else if( filter_mode == 2 ) {
            if( !( ::player_can_build( player_character, total_inv, *current_con, true ) &&
                   here != nullptr && can_construct( *here, player_character, *current_con ) ) ) {
                continue;
            }
        }
        current_con->requirements->can_make_with_inventory(
            &player_character, total_inv, is_crafting_component, 1, craft_flags::none, false );
        construct_buffers.push_back( format_construction_stage_buffer(
                                         *current_con, stage_counter, options.size() > 1,
                                         player_character, total_inv, available_window_width, color_stage ) );
    }

    size_t current_buffer_location = 0;
    for( size_t i = 0; i < construct_buffers.size(); i++ ) {
        construct_buffer_breakpoints.push_back( static_cast<int>( current_buffer_location ) );
        full_construct_buffer.insert( full_construct_buffer.end(), construct_buffers[i].begin(),
                                      construct_buffers[i].end() );
        if( construct_buffers[i].size() > static_cast<size_t>( available_buffer_height ) ) {
            construct_buffer_breakpoints.push_back( static_cast<int>( current_buffer_location +
                                                    static_cast<size_t>( available_buffer_height ) ) );
        }
        current_buffer_location += construct_buffers[i].size();
        if( i < construct_buffers.size() - 1 ) {
            full_construct_buffer.emplace_back();
            current_buffer_location++;
        }
    }
    total_project_breakpoints = static_cast<int>( construct_buffer_breakpoints.size() );
}

void finish_place_construction(
    Character &player_character,
    const tripoint_bub_ms &pnt,
    const std::map<tripoint_bub_ms, const construction *> &valid,
    const std::vector<const construction *> &cons )
{
    if( player_character.world() == nullptr || !player_character.world()->active_map_context() ) {
        return;
    }
    map &here = player_character.world()->current_map();
    if( valid.find( pnt ) == valid.end() ) {
        cons.front()->explain_failure( here.world(), pnt );
        return;
    }
    // Maybe there is already a partial_con on an existing trap, that isn't caught by the usual trap-checking.
    // because the pre-requisite construction is already a trap anyway.
    // This shouldn't normally happen, unless it's a spike pit being built on a pit for example.
    partial_con *pre_c = ccb::domains::maps::partial_con_at( here,  pnt );
    if( pre_c ) {
        prompt_partial_construction( player_character, pnt );
        return;
    }
    const construction &con = *valid.find( pnt )->second;
    const auto selected = [&]() {
        const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( player_character.world() ) );
        return construction_selection::prepare( player_character, con, here.get_abs( pnt ) );
    }
    ();
    if( selected ) {
        if( player_character.world() != nullptr &&
            player_character.world()->mp_hooks() != nullptr &&
            player_character.world()->mp_hooks()->is_client_mode( *player_character.world() ) ) {
            player_character.world()->mp_hooks()->client_start_construction(
                *player_character.world(), *selected );
        } else {
            selected->start( player_character );
        }
    }
}

} // namespace ccb::internal::crafting_split
