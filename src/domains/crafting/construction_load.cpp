#include "domains/crafting/construction.h"
#include "sim/session/viewport_presentation_port.h"

#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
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

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/character_action_guard.h"
#include "domains/crafting/build_reqs.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/color.h"
#include "domains/crafting/construction_category.h"
#include "domains/crafting/construction_group.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/crafting.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/map/finite_water.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/generic_factory.h"
#include "domains/items/item_group.h"
#include "domains/items/iteminfo_query.h"
#include "domains/iuse/iuse.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mtype.h"
#include "domains/worldgen/north_america_soil.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation_cache.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/veh_type.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"


#include "domains/crafting/crafting_internal.h"

static const construction_category_id construction_category_OTHER( "OTHER" );
static const skill_id skill_fabrication( "fabrication" );
static const vpart_id vpart_frame( "frame" );

namespace construct = ccb::internal::crafting_split::construct;

namespace
{
generic_factory<construction> construction_factory( "construction" );
} // namespace

generic_factory<construction> &ccb::domains::registries::construction_registry()
{
    return construction_factory;
}

template<>
const construction &string_id<construction>::obj() const
{
    return construction_factory.obj( *this );
}

template<>
int_id<construction> string_id<construction>::id() const
{
    return construction_factory.convert( *this, int_id<construction>( -1 ) );
}

template<>
bool string_id<construction>::is_valid() const
{
    return construction_factory.is_valid( *this );
}

template<>
const construction &int_id<construction>::obj() const
{
    return construction_factory.obj( *this );
}

template<>
const string_id<construction> &int_id<construction>::id() const
{
    return construction_factory.convert( *this );
}

template<>
bool int_id<construction>::is_valid() const
{
    return construction_factory.is_valid( *this );
}

template<>
int_id<construction>::int_id( const string_id<construction> &id ) : _id( id.id() ) {}

std::vector<const construction *> constructions_by_group( const construction_group_str_id &group )
{
    return constructions_by_filter(
    [&group]( construction const & it ) {
        return it.group == group;
    } );
}

std::vector<const construction *>
constructions_by_filter( std::function<bool( construction const & )> const &filter )
{
    std::vector<const construction *> result;
    for( const construction &constructions_a : get_constructions() ) {
        if( filter( constructions_a ) && !constructions_a.is_blacklisted() ) {
            result.push_back( &constructions_a );
        }
    }
    return result;
}

const std::vector<construction> &get_constructions()
{
    return construction_factory.get_all();
}

namespace
{
template <typename Fn>
struct construction_special_reader : generic_typed_reader < construction_special_reader < Fn>> {
    const std::map < std::string, Fn > &possible;
    explicit construction_special_reader( const std::map < std::string, Fn > &lookup ) : possible(
            lookup ) {}

    Fn get_next( const JsonValue &jv ) const {
        std::string fun_id = jv.get_string();
        const auto iter = possible.find( fun_id );
        if( iter != possible.end() ) {
            return iter->second;
        } else {
            const std::string list_available = enumerate_as_string( possible.begin(), possible.end(),
            []( const std::pair < std::string, Fn > &pr ) {
                return pr.first;
            } );
            jv.throw_error( string_format( "Unknown function: %s, available values are %s", fun_id.c_str(),
                                           list_available ) );
        }
    }
};
} // namespace

static const auto &construction_preconditions()
{
    static const std::map<std::string, bool ( * )( const ccb::sim::WorldRuntime *, const tripoint_bub_ms & )>
    checks = {
        { "", construct::check_nothing },
        { "check_channel", construct::check_channel },
        { "check_empty_lite", construct::check_empty_lite },
        { "check_empty", construct::check_empty },
        { "check_unblocked", construct::check_unblocked },
        { "check_support", construct::check_support },
        { "check_support_below", construct::check_support_below },
        { "check_single_support", construct::check_single_support },
        { "check_stable", construct::check_stable },
        { "check_floor_above", construct::check_floor_above },
        { "check_nofloor_above", construct::check_nofloor_above },
        { "check_deconstruct", construct::check_deconstruct },
        { "check_up_OK", construct::check_up_OK },
        { "check_down_OK", construct::check_down_OK },
        { "check_dig_pit", construct::check_dig_pit },
        { "check_no_trap", construct::check_no_trap },
        { "check_ramp_high", construct::check_ramp_high },
        { "check_no_wiring", construct::check_no_wiring },
        { "check_matching_down_above", construct::check_matching_down_above }
    };
    return checks;
}

construction::construction() :
    pre_specials{ construct::check_nothing },
    do_turn_special( construct::done_nothing ),
    post_specials{ construct::done_nothing },
    explain_failure( construct::failure_standard )
{
}

void construction::set_builtin_preconditions( const std::vector<std::string> &names )
{
    const auto &checks = construction_preconditions();
    pre_specials.clear();
    for( const std::string &name : names ) {
        const auto found = checks.find( name );
        if( found == checks.end() ) {
            throw std::runtime_error( "construction '" + id.str() +
                                      "' has unknown precondition '" + name + "'" );
        }
        pre_specials.push_back( found->second );
        if( found->second == construct::check_deconstruct ) {
            explain_failure = construct::failure_deconstruct;
        }
    }
}

void load_construction( const JsonObject &jo, const std::string &src )
{
    construction_factory.load( jo, src );
}

void construction::load( const JsonObject &jo, const std::string_view )
{
    mandatory( jo, was_loaded, "group", group );
    if( jo.has_member( "required_skills" ) ) {
        mandatory( jo, was_loaded, "required_skills", required_skills, pair_reader < skill_id, int > {} );
    } else if( !was_loaded ) {
        skill_id legacy_skill;
        int legacy_diff;
        optional( jo, was_loaded, "skill", legacy_skill, skill_fabrication );
        mandatory( jo, was_loaded, "difficulty", legacy_diff );
        required_skills[ legacy_skill ] = legacy_diff;
    }

    optional( jo, was_loaded, "category", category, construction_category_OTHER );
    optional( jo, was_loaded, "time", time, time_duration_as_moves_reader{} );

    const requirement_id req_id( "inline_construction_" + id.str() );
    requirement_data::load_requirement( jo, req_id );
    requirements = req_id;

    if( jo.has_string( "using" ) ) {
        reqs_using = { { requirement_id( jo.get_string( "using" ) ), 1} };
    } else if( jo.has_array( "using" ) ) {
        for( JsonArray cur : jo.get_array( "using" ) ) {
            reqs_using.emplace_back( requirement_id( cur.get_string( 0 ) ), cur.get_int( 1 ) );
        }
    }

    optional( jo, was_loaded, "pre_note", pre_note );
    optional( jo, was_loaded, "pre_terrain", pre_terrain, auto_flags_reader < > {} );
    if( !pre_terrain.empty() ) {
        const std::string &first_pre_terrain = *pre_terrain.begin();
        if( first_pre_terrain.size() > 1
            && first_pre_terrain[0] == 'f'
            && first_pre_terrain[1] == '_' ) {
            pre_is_furniture = true;
        }
    }

    optional( jo, was_loaded, "post_terrain", post_terrain );
    if( post_terrain.size() > 1
        && post_terrain[0] == 'f'
        && post_terrain[1] == '_' ) {
        post_is_furniture = true;
    }

    optional( jo, was_loaded, "activity_level", activity_level,
              activity_level_reader{}, MODERATE_EXERCISE );

    optional( jo, was_loaded, "pre_flags", pre_flags, named_pair_reader < std::string, bool > { "flag", "force_terrain", false } );
    optional( jo, was_loaded, "post_flags", post_flags, auto_flags_reader < > {} );

    if( jo.has_member( "byproducts" ) ) {
        byproduct_item_group = item_group::load_item_group( jo.get_member( "byproducts" ),
            "collection", "byproducts of construction " + id.str() );
    }

    static const std::map < std::string, void( * )( const tripoint_bub_ms &, Character & ) >
    post_special_map = {{
            { "", construct::done_nothing },
            { "done_trunk_plank", construct::done_trunk_plank },
            { "done_grave", construct::done_grave },
            { "done_vehicle", construct::done_vehicle },
            { "done_appliance", construct::done_appliance },
            { "done_wiring", construct::done_wiring },
            { "done_deconstruct", construct::done_deconstruct },
            { "done_dig_grave", construct::done_dig_grave },
            { "done_dig_grave_nospawn", construct::done_dig_grave_nospawn },
            { "done_channel_fill", construct::done_channel_fill },
            { "done_channel_close", construct::done_channel_close },
            { "done_dig_stair", construct::done_dig_stair },
            { "done_dig_pit", construct::done_dig_pit },
            { "done_mine_downstair", construct::done_mine_downstair },
            { "done_mine_upstair", construct::done_mine_upstair },
            { "done_wood_stairs", construct::done_wood_stairs },
            { "done_window_curtains", construct::done_window_curtains },
            { "done_extract_maybe_revert_to_dirt", construct::done_extract_maybe_revert_to_dirt },
            { "done_mark_firewood", construct::done_mark_firewood },
            { "done_mark_practice_target", construct::done_mark_practice_target },
            { "done_ramp_low", construct::done_ramp_low },
            { "done_ramp_high", construct::done_ramp_high },
            { "add_matching_down_above", construct::add_matching_down_above },
            { "remove_above", construct::remove_above },
            { "add_roof", construct::add_roof }

        }
    };
    static const std::map < std::string, void( * )( const tripoint_bub_ms &, Character & ) >
    do_turn_special_map = {{
            { "", construct::done_nothing },
            { "do_turn_deconstruct", construct::do_turn_deconstruct },
            { "do_turn_shovel", construct::do_turn_shovel },
            { "do_turn_exhume", construct::do_turn_exhume },
        }
    };
    static const std::map < std::string,
           void( * )( const ccb::sim::WorldRuntime *, const tripoint_bub_ms & ) >
    explain_fail_map = {{
            { "standard", construct::failure_standard },
            { "deconstruct", construct::failure_deconstruct },
        }
    };
    optional( jo, was_loaded, "pre_special", pre_specials,
              construction_special_reader{ construction_preconditions() }, { construct::check_nothing } );
    optional( jo, was_loaded, "post_special", post_specials, construction_special_reader{ post_special_map },
    { construct::done_nothing } );
    optional( jo, was_loaded, "do_turn_special", do_turn_special, construction_special_reader{ do_turn_special_map },
              construct::done_nothing );

    const bool fallback_deconstruct = std::any_of( pre_specials.begin(),
    pre_specials.end(), []( const auto fn ) {
        return fn == construct::check_deconstruct;
    } );
    optional( jo, was_loaded, "explain_failure", explain_failure, construction_special_reader{ explain_fail_map },
              fallback_deconstruct ? construct::failure_deconstruct : construct::failure_standard );

    optional( jo, was_loaded, "vehicle_start", vehicle_start, false );
    optional( jo, was_loaded, "on_display", on_display, true );
    optional( jo, was_loaded, "dark_craftable", dark_craftable, false );
    optional( jo, was_loaded, "strict", strict, false );
}

void reset_constructions()
{
    construction_factory.reset();
}

void check_constructions()
{
    construction_factory.check();
}

void construction::check() const
{
    const std::string display_name = "construction " + id.str();
    for( const auto &pr : required_skills ) {
        if( !pr.first.is_valid() ) {
            debugmsg( "Unknown skill %s in %s", pr.first.c_str(), display_name );
        }
    }

    if( !requirements.is_valid() ) {
        debugmsg( "%s has missing requirement data %s",
                  display_name, requirements.c_str() );
    }

    if( !pre_terrain.empty() ) {
        for( const auto &pre_terrain : pre_terrain ) {
            if( pre_is_furniture ) {
                if( !furn_str_id( pre_terrain ).is_valid() ) {
                    debugmsg( "Unknown pre_terrain (furniture) %s in %s", pre_terrain, display_name );
                }
            } else if( !ter_str_id( pre_terrain ).is_valid() ) {
                debugmsg( "Unknown pre_terrain (terrain) %s in %s", pre_terrain, display_name );
            }
        }
    }
    if( !post_terrain.empty() ) {
        if( post_is_furniture ) {
            if( !furn_str_id( post_terrain ).is_valid() ) {
                debugmsg( "Unknown post_terrain (furniture) %s in %s", post_terrain, display_name );
            }
        } else if( !ter_str_id( post_terrain ).is_valid() ) {
            debugmsg( "Unknown post_terrain (terrain) %s in %s", post_terrain, display_name );
        }
    }
}

static std::vector < item_comp > frame_items;

void finalize_constructions()
{
    frame_items.clear();
    for( const vpart_info &vpi : vehicles::parts::get_all() ) {
        if( !vpi.has_flag( flag_INITIAL_PART.str() ) ) {
            continue;
        }
        if( vpi.id == vpart_frame ) {
            frame_items.insert( frame_items.begin(), { vpi.base_item, 1 } );
        } else {
            frame_items.emplace_back( vpi.base_item, 1 );
        }
    }

    if( frame_items.empty() ) {
        debugmsg( "No valid frames detected for vehicle construction" );
    }

    construction_factory.finalize();
}

void construction::finalize()
{
    if( !group.is_valid() ) {
        debugmsg( "Invalid construction group (%s) defined for construction (%s)",
                  group.str(), id.str() );
    }
    if( vehicle_start ) {
        const_cast < requirement_data & >( requirements.obj() ).get_components().push_back( frame_items );
    }
    bool is_valid_construction_category = false;
    for( const construction_category &cc : construction_categories::get_all() ) {
        if( category == cc.id ) {
            is_valid_construction_category = true;
            break;
        }
    }
    if( !is_valid_construction_category ) {
        debugmsg( "Invalid construction category (%s) defined for construction (%s)", category.str(),
                  id.str() );
    }
    requirement_data requirements_ = std::accumulate(
                                         reqs_using.begin(), reqs_using.end(), *requirements );

    requirement_data::save_requirement( requirements_, requirements );
    reqs_using.clear();
    ccb::sim::session::pump_input_events();
}
