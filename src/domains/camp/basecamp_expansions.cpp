#include "domains/camp/camp_internal.h"

#include <limits>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/crafting/build_reqs.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/npc/faction.h"
#include "domains/systems/game_constants.h"
#include "domains/worldgen/mapgen_functions.h"
#include "domains/npc/npc.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/recipe_groups.h"
#include "domains/crafting/requirements.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    #include "sim/scripting/domain_script_port.h"
    #include "domains/character/char_crafting_ops.h"
#endif

using namespace ccb::internal::camp_split;

void basecamp::platform_register_expansion_identity(
    const point_rel_omt &direction, const expansion_data &expansion, std::string expansion_name )
{
    for( const auto &platform_entry : platform_expansions_ ) {
        if( platform_entry.second.direction == direction ) {
            platform_retire_expansion_identity( platform_entry.first );
            break;
        }
    }
    basecamp_platform_expansion record;
    record.expansion_id = allocate_platform_expansion_id();
    record.identity_generation = 1;
    record.camp_id = platform_id_;
    record.direction = direction;
    record.position = expansion.pos;
    record.type = expansion.type;
    if( record.type.rfind( base_camps::prefix, 0 ) != 0 ) {
        const std::string encoded = base_camps::faction_encode_abs( expansion, 0 );
        if( encoded != "null" ) {
            record.type = encoded;
        }
    }
    record.name = expansion_name.empty() ? record.type : std::move( expansion_name );
    record.work_in_progress = !expansion.in_progress.empty();
    platform_expansions_.emplace( record.expansion_id, std::move( record ) );
}

void basecamp::platform_retire_expansion_identity( const std::uint64_t expansion_id )
{
    const auto found = platform_expansions_.find( expansion_id );
    if( found == platform_expansions_.end() ) {
        return;
    }
    std::uint64_t retired_generation = found->second.identity_generation;
    if( retired_generation < std::numeric_limits<std::uint64_t>::max() ) {
        ++retired_generation;
    }
    platform_retired_expansion_generations_[expansion_id] = retired_generation;
    platform_expansions_.erase( found );
}

void basecamp::platform_retire_expansion_identities()
{
    for( auto &[id, expansion] : platform_expansions_ ) {
        static_cast<void>( id );
        if( expansion.identity_generation < std::numeric_limits<std::uint64_t>::max() ) {
            ++expansion.identity_generation;
        }
    }
}

// read an expansion's terrain ID of the form faction_base_$TYPE_$CURLEVEL
// find the last underbar, strip off the prefix of faction_base_ (which is 13 chars),
// and the pull out the $TYPE and $CURLEVEL
// This is legacy support for existing camps; future camps don't use cur_level at all
expansion_data basecamp::parse_expansion( std::string_view terrain,
        const tripoint_abs_omt &new_pos )
{
    expansion_data e;
    size_t last_bar = terrain.find_last_of( '_' );
    e.type = terrain.substr( base_camps::prefix_len, last_bar - base_camps::prefix_len );
    e.cur_level = std::stoi( str_cat( "0", terrain.substr( last_bar + 1 ) ) );
    e.pos = new_pos;
    return e;
}

void basecamp::add_expansion( const std::string &terrain, const tripoint_abs_omt &new_pos )
{
    if( terrain.find( base_camps::prefix ) == std::string::npos ) {
        return;
    }

    const point_rel_omt dir = talk_function::om_simple_dir( omt_pos, new_pos );
    expansions[ dir ] = parse_expansion( terrain, new_pos );
    update_provides( terrain, expansions[ dir ] );
    platform_register_expansion_identity( dir, expansions[ dir ], terrain );
    directions.push_back( dir );
}

void basecamp::add_expansion( const std::string &bldg, const tripoint_abs_omt &new_pos,
                              const point_rel_omt &dir )
{
    expansion_data e;
    e.type = base_camps::faction_decode( bldg );
    e.cur_level = -1;
    e.pos = new_pos;
    expansions[ dir ] = e;
    directions.push_back( dir );
    update_provides( bldg, expansions[ dir ] );
    update_resources( bldg );
    platform_register_expansion_identity( dir, expansions[ dir ], bldg );
}

void basecamp::define_camp( const tripoint_abs_omt &p, std::string_view camp_type,
                            bool player_founded )
{
    if( player_founded ) {
        query_new_name( true );
    }
    if( omt_pos != tripoint_abs_omt() && omt_pos != p ) {
        if( !platform_retire_tasks_for_camp() ) {
            return;
        }
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
        ccb::sim::scripting::domain_script_port( world() ).retire_camp_handle_identity( *this );
#endif
    }
    omt_pos = p;
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->overmaps() != nullptr );
    overmapbuffer &omb = *rt->overmaps();
    const oter_id &omt_ref = omb.ter( omt_pos );
    // purging the regions guarantees all entries will start with faction_base_
    for( const std::pair<std::string, tripoint_abs_omt> &expansion :
         ccb::internal::camp_split::om_building_region( rt, omt_pos, 1, true ) ) {
        add_expansion( expansion.first, expansion.second );
    }
    const std::string om_cur = omt_ref.id().c_str();
    if( om_cur.find( base_camps::prefix ) == std::string::npos ) {
        expansion_data e;
        e.type = base_camps::faction_decode( camp_type );
        e.cur_level = -1;
        e.pos = omt_pos;
        expansions[base_camps::base_dir] = e;
        const std::string direction = oter_get_rotation_string( omt_ref );
        if( player_founded ) {
            const oter_id bcid( direction.empty() ? "faction_base_camp_0" : "faction_base_camp_new_0" +
                                direction );
            omb.ter_set( omt_pos, bcid );
        }
        update_provides( base_camps::faction_encode_abs( e, 0 ),
                         expansions[base_camps::base_dir] );
    } else {
        expansions[base_camps::base_dir] = parse_expansion( om_cur, omt_pos );
    }
    platform_register_expansion_identity( base_camps::base_dir,
                                          expansions[base_camps::base_dir],
                                          expansions[base_camps::base_dir].type );
}

/// Returns the description for the recipe of the next building @ref bldg
std::string basecamp::om_upgrade_description( const std::string &bldg, const mapgen_arguments &args,
        bool trunc ) const
{
    const recipe &making = recipe_id( bldg ).obj();

    const requirement_data *reqs;
    time_duration base_time;
    const std::map<skill_id, int> *skills;

    if( making.is_blueprint() ) {
        auto req_it = making.blueprint_build_reqs().reqs_by_parameters.find( args );
        cata_assert( req_it != making.blueprint_build_reqs().reqs_by_parameters.end() );
        const build_reqs &bld_reqs = req_it->second;
        reqs = &bld_reqs.consolidated_reqs;
        base_time = time_duration::from_moves( bld_reqs.time );
        skills = &bld_reqs.skills;
    } else {
        reqs = &making.simple_requirements();
        const ccb::sim::WorldRuntime *const rt = world();
        cata_assert( rt != nullptr && rt->primary_character() != nullptr );
        Character &who = rt->player();
        base_time = making.batch_duration( who,
                                           crafting_cost_context::for_recipe( who, making ) );
        skills = &making.required_skills;
    }

    std::vector<std::string> component_print_buffer;
    const int pane = EVEN_MINIMUM_TERM_WIDTH;
    const auto tools = reqs->get_folded_tools_list( nullptr, pane, c_white, _inv, 1 );
    const auto comps = reqs->get_folded_components_list( nullptr, pane, c_white, _inv,
                       making.get_component_filter(), 1 );
    component_print_buffer.insert( component_print_buffer.end(), tools.begin(), tools.end() );
    component_print_buffer.insert( component_print_buffer.end(), comps.begin(), comps.end() );

    std::string comp;
    for( auto &elem : component_print_buffer ) {
        str_append( comp, elem, "\n" );
    }
    comp = string_format( _( "Notes:\n%s\n\nSkills used: %s\n%s\n" ),
                          making.description, making.required_all_skills_string( *skills ),
                          comp );
    if( !trunc ) {
        comp += string_format( _( "Risk: None\nTime: %s\n" ),
                               to_string( world(), base_camps::to_workdays( base_time ) ) );
    }
    return comp;
}

// upgrade levels
// legacy next upgrade
std::string basecamp::next_upgrade( const point_rel_omt &dir, const int offset ) const
{
    const auto &e = expansions.find( dir );
    if( e == expansions.end() ) {
        return "null";
    }
    const expansion_data &e_data = e->second;

    int cur_level = -1;
    for( int i = 0; i < base_camps::max_upgrade_by_type( e_data.type ); i++ ) {
        const std::string candidate = base_camps::faction_encode_abs( e_data, i );
        if( e_data.provides.find( candidate ) == e_data.provides.end() ) {
            break;
        } else {
            cur_level = i;
        }
    }
    if( cur_level >= 0 ) {
        return base_camps::faction_encode_abs( e_data, cur_level + offset );
    }
    return "null";
}

bool basecamp::has_provides( const std::string &req, const expansion_data &e_data, int level ) const
{
    for( const auto &provide : e_data.provides ) {
        if( provide.first == req && provide.second > level ) {
            return true;
        }
    }
    return false;
}

bool basecamp::has_provides( const std::string &req, const std::optional<point_rel_omt> &dir,
                             int level ) const
{
    if( !dir ) {
        for( const auto &e : expansions ) {
            if( has_provides( req, e.second, level ) ) {
                return true;
            }
        }
    } else {
        const auto &e = expansions.find( *dir );
        if( e != expansions.end() ) {
            return has_provides( req, e->second, level );
        }
    }
    return false;
}

bool basecamp::has_water() const
{
    // special case required for fbmh_well_north constructed between b9162 (Jun 16, 2019) and b9644 (Sep 20, 2019)
    return has_provides( "water_well" ) || has_provides( "fbmh_well_north" );
}

bool basecamp::allowed_access_by( Character &guy, bool water_request ) const
{
    // The owner can always access their own camp.
    if( fac() == guy.get_faction() ) {
        return true;
    }
    // Sharing stuff also means sharing access.
    if( fac()->has_relationship( guy.get_faction()->id, npc_factions::relationship::share_my_stuff ) ) {
        return true;
    }
    // Some factions will share access to infinite water sources, but not food
    if( water_request &&
        fac()->has_relationship( guy.get_faction()->id, npc_factions::relationship::share_public_goods ) ) {
        return true;
    }
    return false;
}

std::vector<basecamp_upgrade> basecamp::available_upgrades( const point_rel_omt &dir )
{
    std::vector<basecamp_upgrade> ret_data;
    auto e = expansions.find( dir );
    if( e != expansions.end() ) {
        expansion_data &e_data = e->second;
        for( const recipe *recp_p : recipe_dict.all_blueprints() ) {
            const recipe &recp = *recp_p;
            const std::string &bldg = recp.result().str();
            // skip buildings that are completed
            if( e_data.provides.find( bldg ) != e_data.provides.end() ) {
                continue;
            }
            // skip building that have unmet requirements
            size_t needed_requires = recp.blueprint_requires().size();
            size_t met_requires = 0;
            for( const auto &bp_require : recp.blueprint_requires() ) {
                if( e_data.provides.find( bp_require.first ) == e_data.provides.end() ) {
                    break;
                }
                if( e_data.provides[bp_require.first] < bp_require.second ) {
                    break;
                }
                met_requires += 1;
            }
            if( met_requires < needed_requires ) {
                continue;
            }
            bool should_display = true;
            bool in_progress = false;
            for( const auto &bp_exclude : recp.blueprint_excludes() ) {
                // skip buildings that are excluded by previous builds
                if( e_data.provides.find( bp_exclude.first ) != e_data.provides.end() ) {
                    if( e_data.provides[bp_exclude.first] >= bp_exclude.second ) {
                        should_display = false;
                        break;
                    }
                }
                // track buildings that are currently being built
                if( e_data.in_progress.find( bp_exclude.first ) != e_data.in_progress.end() ) {
                    if( e_data.in_progress[bp_exclude.first] >= bp_exclude.second ) {
                        in_progress = true;
                        break;
                    }
                }
            }
            if( !should_display ) {
                continue;
            }
            if( recp.blueprint_build_reqs().reqs_by_parameters.empty() ) {
                debugmsg( "blueprint recipe %s lacked any blueprint_build_reqs", recp.result().str() );
            }
            for( const std::pair<const mapgen_arguments, build_reqs> &args_and_reqs :
                 recp.blueprint_build_reqs().reqs_by_parameters ) {
                const mapgen_arguments &args = args_and_reqs.first;
                const requirement_data &reqs = args_and_reqs.second.consolidated_reqs;
                bool can_make =
                    reqs.can_make_with_inventory( nullptr, _inv, recp.get_component_filter(), 1, craft_flags::none,
                                                  false );
                ret_data.push_back( { bldg, args, recp.blueprint_name(), can_make, in_progress } );
            }
        }
    }
    return ret_data;
}

std::unordered_set<recipe_id> basecamp::recipe_deck_all() const
{
    std::unordered_set<recipe_id> known_recipes;
    for( const npc_ptr &guy : assigned_npcs ) {
        if( guy.get() ) {
            for( const recipe *rec : ccb::domains::character::get_learned_recipes( *guy ) ) {
                known_recipes.insert( rec->ident() );
            }
        }
    }

    for( const auto &exp_data_pair : expansions ) {
        for( const auto &provides : exp_data_pair.second.provides ) {
            const auto &test_s = recipe_group::get_recipes_by_id( provides.first );
            for( const std::pair<const recipe_id, translation> &rec_list : test_s ) {
                known_recipes.insert( rec_list.first );
            }
        }
    }

    return known_recipes;
}

// recipes and craft support functions
std::map<recipe_id, translation> basecamp::recipe_deck( const point_rel_omt &dir ) const
{
    std::map<recipe_id, translation> recipes;

    const auto &e = expansions.find( dir );
    if( e == expansions.end() ) {
        return recipes;
    }
    for( const auto &provides : e->second.provides ) {
        const auto &test_s = recipe_group::get_recipes_by_id( provides.first );
        recipes.insert( test_s.cbegin(), test_s.cend() );
    }
    return recipes;
}

std::map<recipe_id, translation> basecamp::recipe_deck( const std::string &bldg ) const
{
    return recipe_group::get_recipes_by_bldg( bldg );
}

void basecamp::add_resource( const itype_id &camp_resource )
{
    basecamp_resource bcp_r;
    bcp_r.fake_id = camp_resource;
    item camp_item( bcp_r.fake_id, calendar::turn_zero );
    bcp_r.ammo_id = camp_item.ammo_default();
    resources.emplace_back( bcp_r );
    fuel_types.insert( bcp_r.ammo_id );
}

void basecamp::update_resources( const std::string &bldg )
{
    if( !recipe_id( bldg ).is_valid() ) {
        return;
    }

    const recipe &making = recipe_id( bldg ).obj();
    for( const itype_id &bp_resource : making.blueprint_resources() ) {
        add_resource( bp_resource );
    }
}

void basecamp::update_provides( const std::string &bldg, expansion_data &e_data )
{
    if( !recipe_id( bldg ).is_valid() ) {
        debugmsg( "Invalid basecamp recipe %s", bldg );
        return;
    }

    const recipe &making = recipe_id( bldg ).obj();
    for( const auto &bp_provides : making.blueprint_provides() ) {
        if( e_data.provides.find( bp_provides.first ) == e_data.provides.end() ) {
            e_data.provides[bp_provides.first] = 0;
        }
        e_data.provides[bp_provides.first] += bp_provides.second;
    }
}

void basecamp::update_in_progress( const std::string &bldg, const point_rel_omt &dir )
{
    if( !recipe_id( bldg ).is_valid() ) {
        return;
    }
    auto e = expansions.find( dir );
    if( e == expansions.end() ) {
        return;
    }
    expansion_data &e_data = e->second;

    const recipe &making = recipe_id( bldg ).obj();
    for( const auto &bp_provides : making.blueprint_provides() ) {
        if( e_data.in_progress.find( bp_provides.first ) == e_data.in_progress.end() ) {
            e_data.in_progress[bp_provides.first] = 0;
        }
        e_data.in_progress[bp_provides.first] += bp_provides.second;
    }
}

void basecamp::reset_camp_resources( map &here )
{
    reset_camp_workers();
    for( auto &e : expansions ) {
        expansion_data &e_data = e.second;
        for( int level = 0; level <= e_data.cur_level; level++ ) {
            const std::string &bldg = base_camps::faction_encode_abs( e_data, level );
            if( bldg == "null" ) {
                break;
            }
            update_provides( bldg, e_data );
        }
        for( const auto &bp_provides : e_data.provides ) {
            update_resources( bp_provides.first );
        }
        for( itype_id &it : e.second.available_pseudo_items ) {
            add_resource( it );
        }
    }
    form_crafting_inventory( here );
}

