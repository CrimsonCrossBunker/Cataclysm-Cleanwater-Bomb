#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cstdlib>
#include <ostream>
#include <unordered_set>

#include "domains/systems/achievement.h"
#include "domains/systems/debug.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/game/init.h"
#include "domains/systems/localized_comparator.h"
#include "domains/missions/mission.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/past_achievements_info.h"
#include "domains/systems/profession.h"
#include "domains/systems/rng.h"
#include "domains/systems/scenario.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/worldgen/start_location.h"
#include "domains/systems/translations.h"

namespace
{
generic_factory<scenario> all_scenarios( "scenario" );

constexpr int default_start_of_cataclysm_hour = 0;
constexpr season_type default_start_of_cataclysm_season = SPRING;
constexpr int default_start_of_cataclysm_year = 1;
constexpr int default_start_of_game_hour = 8;
constexpr season_type default_start_of_game_season = SPRING;
constexpr int default_start_of_game_year = 1;

int default_start_of_game_day()
{
    return 1 + options_manager::get_option<int>( DynamicDataLoader::get_instance().options(),
            "SEASON_LENGTH" ) / 3 * 2;
}

int default_start_of_cataclysm_day()
{
    // The cataclysm started five days before game start.
    return default_start_of_game_day() - 5;
}

time_point scenario_start_time( const int hour, const int day, const season_type season,
                                const int year )
{
    const int season_days = std::max( options_manager::get_option<int>(
                                          DynamicDataLoader::get_instance().options(),
                                          "SEASON_LENGTH" ), 1 );
    return calendar::turn_zero + 1_hours * hour + 1_days * ( day - 1 ) +
           1_days * season_days * season +
           1_days * ( season_days * 4 ) * ( year - 1 );
}
} // namespace

generic_factory<scenario> &ccb::domains::registries::scenario_registry()
{
    return all_scenarios;
}

/** @relates string_id */
template<>
const scenario &string_id<scenario>::obj() const
{
    return all_scenarios.obj( *this );
}

/** @relates string_id */
template<>
bool string_id<scenario>::is_valid() const
{
    return all_scenarios.is_valid( *this );
}

namespace
{

struct scenario_filter_layer {
    scen_blacklist filter;
    std::string source;
    bool replace;
};

scen_blacklist sc_blacklist;
std::vector<scenario_filter_layer> scenario_filter_layers;
bool scenario_filter_finalized = false;

std::set<string_id<scenario>> scenario_filter_exclusions( const scen_blacklist &filter )
{
    std::set<string_id<scenario>> exclusions;
    for( const scenario &entry : scenario::get_all() ) {
        if( filter.scenarios.count( entry.ident() ) == 0 ) {
            exclusions.insert( entry.ident() );
        }
    }
    return exclusions;
}

void resolve_scenario_filter()
{
    const auto &loader = DynamicDataLoader::get_instance();
    std::vector<const scenario_filter_layer *> ordered;
    ordered.reserve( scenario_filter_layers.size() );
    for( const scenario_filter_layer &layer : scenario_filter_layers ) {
        ordered.push_back( &layer );
    }
    std::stable_sort( ordered.begin(), ordered.end(), [&loader]( const auto * a, const auto * b ) {
        return loader.source_load_order( a->source ) < loader.source_load_order( b->source );
    } );
    sc_blacklist = {};
    for( const scenario_filter_layer *layer : ordered ) {
        if( layer->replace ) {
            sc_blacklist = layer->filter;
        } else {
            sc_blacklist.whitelist = layer->filter.whitelist;
            sc_blacklist.scenarios.insert( layer->filter.scenarios.begin(), layer->filter.scenarios.end() );
        }
    }
    if( scenario_filter_finalized && sc_blacklist.whitelist ) {
        sc_blacklist.scenarios = scenario_filter_exclusions( sc_blacklist );
    }
}

} // namespace

scen_blacklist ccb::domains::registries::scenario_blacklist_snapshot()
{
    return sc_blacklist;
}

std::vector<ccb::domains::registries::ScenarioSnapshotEntry>
ccb::domains::registries::scenario_registry_snapshot()
{
    std::vector<ScenarioSnapshotEntry> result;
    for( const scenario &value : all_scenarios.get_all() ) {
        ScenarioSnapshotEntry entry;
        entry.id = value.id.str();
        entry.name = value.gender_appropriate_name( true );
        entry.description = value.description( true );
        entry.start_name = value.start_name();
        entry.points = value.point_cost();
        entry.blacklist = value.blacklist;
        entry.extra_professions = value.extra_professions;
        for( const profession_id &profession : value.professions ) {
            entry.professions.emplace_back( profession.str() );
        }
        for( const trait_id &trait : value._allowed_traits ) {
            entry.allowed_traits.emplace_back( trait.str() );
        }
        for( const trait_id &trait : value._forced_traits ) {
            entry.forced_traits.emplace_back( trait.str() );
        }
        for( const trait_id &trait : value._forbidden_traits ) {
            entry.forbidden_traits.emplace_back( trait.str() );
        }
        for( const start_location_id &location : value._allowed_locs ) {
            entry.locations.emplace_back( location.str() );
        }
        entry.flags.assign( value.flags.begin(), value.flags.end() );
        entry.requirement = value._requirement.has_value() ?
                            value._requirement.value().str() : std::string();
        entry.hard_requirement = value.hard_requirement;
        entry.reveal_locale = value.reveal_locale;
        entry.distance_initial_visibility = value.distance_initial_visibility;
        result.emplace_back( std::move( entry ) );
    }
    std::sort( result.begin(), result.end(),
    []( const ScenarioSnapshotEntry & left, const ScenarioSnapshotEntry & right ) {
        return left.id < right.id;
    } );
    return result;
}

scenario::scenario()
// NOLINTNEXTLINE(cata-static-string_id-constants)
    : id( "" ), _name_male( no_translation( "null" ) ),
      _name_female( no_translation( "null" ) ),
      _description_male( no_translation( "null" ) ),
      _description_female( no_translation( "null" ) )
{
}

void scenario::initialize_default_calendar()
{
    _default_start_of_cataclysm = scenario_start_time( default_start_of_cataclysm_hour,
        default_start_of_cataclysm_day(),
        default_start_of_cataclysm_season,
        default_start_of_cataclysm_year );
    _default_start_of_game = scenario_start_time( default_start_of_game_hour,
        default_start_of_game_day(), default_start_of_game_season,
        default_start_of_game_year );
    reset_calendar();
}

void scenario::load_scenario( const JsonObject &jo, const std::string &src )
{
    all_scenarios.load( jo, src );
}

void scenario::load( const JsonObject &jo, std::string_view )
{
    // TODO: pretty much the same as in profession::load, but different contexts for pgettext.
    // TODO: maybe combine somehow?
    if( !was_loaded || jo.has_string( "name" ) ) {
        // These may differ depending on the language settings!
        const std::string name = jo.get_string( "name" );
        _name_female = to_translation( "scenario_female", name );
        _name_male = to_translation( "scenario_male", name );
    }

    if( !was_loaded || jo.has_string( "description" ) ) {
        // These also may differ depending on the language settings!
        std::string desc;
        mandatory( jo, false, "description", desc, text_style_check_reader() );
        _description_male = to_translation( "scen_desc_male", desc );
        _description_female = to_translation( "scen_desc_female", desc );
    }

    if( !was_loaded || jo.has_string( "start_name" ) ) {
        // Specifying translation context here and above to avoid adding unnecessary json code for every scenario
        // NOLINTNEXTLINE(cata-json-translation-input)
        _start_name = to_translation( "start_name", jo.get_string( "start_name" ) );
    }

    mandatory( jo, was_loaded, "points", _point_cost );

    optional( jo, was_loaded, "blacklist_professions", blacklist );
    optional( jo, was_loaded, "add_professions", extra_professions );
    optional( jo, was_loaded, "professions", professions, string_id_reader<::profession> {} );

    optional( jo, was_loaded, "hobbies", hobby_exclusion );
    optional( jo, was_loaded, "whitelist_hobbies", hobbies_whitelist, true );

    optional( jo, was_loaded, "traits", _allowed_traits, string_id_reader<::mutation_branch> {} );
    optional( jo, was_loaded, "forced_traits", _forced_traits, string_id_reader<::mutation_branch> {} );
    optional( jo, was_loaded, "forbidden_traits", _forbidden_traits,
              string_id_reader<::mutation_branch> {} );
    optional( jo, was_loaded, "allowed_locs", _allowed_locs, string_id_reader<::start_location> {} );
    if( _allowed_locs.empty() ) {
        jo.throw_error( "at least one starting location (member \"allowed_locs\") must be defined" );
    }
    optional( jo, was_loaded, "flags", flags, auto_flags_reader<> {} );
    optional( jo, was_loaded, "map_extra", _map_extra, map_extra_id::NULL_ID() );
    optional( jo, was_loaded, "missions", _missions, string_id_reader<::mission_type> {} );

    optional( jo, was_loaded, "requirement", _requirement );
    optional( jo, was_loaded, "hard_requirement", hard_requirement, false );

    if( hard_requirement && !_requirement ) {
        jo.throw_error_at( "hard_requirement",
                           "Cannot have hard requirement when object has no requirements" );
    }

    optional( jo, was_loaded, "reveal_locale", reveal_locale, true );
    optional( jo, was_loaded, "distance_initial_visibility", distance_initial_visibility, 15 );

    optional( jo, was_loaded, "eoc", _eoc, auto_flags_reader<effect_on_condition_id> {} );

    optional( jo, was_loaded, "origin_offset", origin_offset, point_rel_om::zero );

    if( !was_loaded ) {

        int _start_of_cataclysm_hour = default_start_of_cataclysm_hour;
        int _start_of_cataclysm_day = default_start_of_cataclysm_day();
        season_type _start_of_cataclysm_season = default_start_of_cataclysm_season;
        int _start_of_cataclysm_year = default_start_of_cataclysm_year;
        if( jo.has_member( "start_of_cataclysm" ) ) {
            JsonObject jocid = jo.get_member( "start_of_cataclysm" );
            optional( jocid, was_loaded, "hour", _start_of_cataclysm_hour );
            optional( jocid, was_loaded, "day", _start_of_cataclysm_day );
            optional( jocid, was_loaded, "season", _start_of_cataclysm_season );
            optional( jocid, was_loaded, "year", _start_of_cataclysm_year );
        }
        _default_start_of_cataclysm = scenario_start_time( _start_of_cataclysm_hour,
            _start_of_cataclysm_day, _start_of_cataclysm_season,
            _start_of_cataclysm_year );

        int _start_of_game_hour = default_start_of_game_hour;
        int _start_of_game_day = default_start_of_game_day();
        season_type _start_of_game_season = default_start_of_game_season;
        int _start_of_game_year = default_start_of_game_year;
        if( jo.has_member( "start_of_game" ) ) {
            JsonObject jocid = jo.get_member( "start_of_game" );
            optional( jocid, was_loaded, "hour", _start_of_game_hour );
            optional( jocid, was_loaded, "day", _start_of_game_day );
            optional( jocid, was_loaded, "season", _start_of_game_season );
            optional( jocid, was_loaded, "year", _start_of_game_year );
        }
        _default_start_of_game = scenario_start_time( _start_of_game_hour, _start_of_game_day,
            _start_of_game_season, _start_of_game_year );

        reset_calendar();
    }

    if( jo.has_string( "vehicle" ) ) {
        _starting_vehicle = vproto_id( jo.get_string( "vehicle" ) );
    }

    for( JsonArray ja : jo.get_array( "surround_groups" ) ) {
        _surround_groups.emplace_back( mongroup_id( ja.get_string( 0 ) ),
                                       static_cast<float>( ja.get_float( 1 ) ) );
    }
}

const scenario *scenario::generic()
{
    const string_id<scenario> generic_scenario_id(
        options_manager::get_option<std::string>( DynamicDataLoader::get_instance().options(),
                "GENERIC_SCENARIO_ID" ) );

    std::vector<const scenario *> all;
    for( const scenario &scen : scenario::get_all() ) {
        if( scen.scen_is_blacklisted() ) {
            continue;
        }
        all.push_back( &scen );
    }
    if( find_if( all.begin(), all.end(), [&generic_scenario_id]( const scenario * s ) {
    return s->ident() == generic_scenario_id;
    } ) != all.end() ) {
        // if the default scenario exists return it
        return &generic_scenario_id.obj();
    }

    // if generic doesn't exist just return to the first scenario
    return *all.begin();

}

// Strategy: a third of the time, return the generic scenario.  Otherwise, return a scenario,
// weighting 0 cost scenario more likely--the weight of a scenario with cost n is 2/(|n|+2),
// e.g., cost 1 is 2/3rds as likely, cost -2 is 1/2 as likely.
const scenario *scenario::weighted_random( const ccb::sim::WorldRuntime *world )
{
    if( ccb::sim::random::chance( world,  3 ) ) {
        return generic();
    }

    const auto &list = all_scenarios.get_all();
    while( true ) {
        const scenario &scen = random_entry_ref( world,  list );

        if( ccb::sim::random::ratio( world,  2, std::abs( scen.point_cost() ) + 2 ) ) {
            return &scen;
        }
        // else reroll in the while loop.
    }
}

const std::vector<scenario> &scenario::get_all()
{
    return all_scenarios.get_all();
}

void scenario::reset()
{
    all_scenarios.reset();
}

void scenario::check_all()
{
    all_scenarios.check();
}

void scenario::finalize_all()
{
    all_scenarios.finalize();
    scenario_filter_finalized = false;
    resolve_scenario_filter();
    sc_blacklist.finalize();
}

const string_id<scenario> &scenario::ident() const
{
    return id;
}

std::string scenario::gender_appropriate_name( bool male ) const
{
    if( male ) {
        return _name_male.translated();
    } else {
        return _name_female.translated();
    }
}

std::string scenario::description( bool male ) const
{
    if( male ) {
        return _description_male.translated();
    } else {
        return _description_female.translated();
    }
}

signed int scenario::point_cost() const
{
    return _point_cost;
}

start_location_id scenario::start_location() const
{
    return _allowed_locs.front();
}
start_location_id scenario::random_start_location(
    const ccb::sim::WorldRuntime *world ) const
{
    return random_entry( world,  _allowed_locs );
}

bool scenario::scen_is_blacklisted() const
{
    return sc_blacklist.scenarios.count( id ) != 0;
}

void scen_blacklist::load_scen_blacklist( const JsonObject &jo, const std::string_view src )
{
    scen_blacklist filter;
    filter.load( jo, src );
    scenario_filter_layers.push_back( { std::move( filter ), std::string( src ), true } );
    resolve_scenario_filter();
}

void scen_blacklist::load( const JsonObject &jo, std::string_view )
{
    const std::string subtype = jo.get_string( "subtype" );
    if( subtype == "whitelist" ) {
        whitelist = true;
    } else if( subtype == "blacklist" ) {
        whitelist = false;
    } else {
        jo.throw_error( "Blacklist subtype is not a valid subtype." );
    }

    scenarios.clear();
    for( const std::string line : jo.get_array( "scenarios" ) ) {
        scenarios.emplace( line );
    }
}

void ccb::domains::registries::insert_platform_scenario_blacklist(
    const PlatformBlacklistData &value, const std::string &source, bool replace )
{
    scen_blacklist filter;
    filter.whitelist = value.whitelist;
    for( const std::string &id : value.entries ) {
        filter.scenarios.emplace( id );
    }
    scenario_filter_layers.push_back( { std::move( filter ), source, replace } );
    resolve_scenario_filter();
}

std::size_t ccb::domains::registries::platform_scenario_blacklist_count()
{
    return scenario_filter_layers.size();
}

void ccb::domains::registries::truncate_platform_scenario_blacklist( std::size_t count )
{
    if( count >= scenario_filter_layers.size() ) {
        return;
    }
    scenario_filter_layers.resize( count );
    resolve_scenario_filter();
}

void scen_blacklist::finalize()
{
    for( const string_id<scenario> &id : scenarios ) {
        if( !id.is_valid() ) {
            debugmsg( "Scenario blacklist contains invalid scenario" );
        }
    }
    if( whitelist ) {
        scenarios = scenario_filter_exclusions( *this );
    }
    scenario_filter_finalized = true;
}

void reset_scenarios_blacklist()
{
    sc_blacklist = {};
    scenario_filter_layers.clear();
    scenario_filter_finalized = false;
}
