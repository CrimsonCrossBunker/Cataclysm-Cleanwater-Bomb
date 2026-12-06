#include <calendar.h>
#include <coordinates.h>
#include <ret_val.h>
#include <translation.h>
#include <type_id.h>
#include <algorithm>
#include <cstdlib>
#include <ostream>
#include <unordered_set>

#include "achievement.h"
#include "debug.h"
#include "flexbuffer_json.h"
#include "generic_factory.h"
#include "init.h"
#include "localized_comparator.h"
#include "lua_platform_content.h"
#include "mission.h"
#include "mutation.h"
#include "options.h"
#include "past_achievements_info.h"
#include "profession.h"
#include "rng.h"
#include "scenario.h"
#include "start_location.h"
#include "translations.h"
static const achievement_id achievement_achievement_arcade_mode( "achievement_arcade_mode" );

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

generic_factory<scenario> &cata::lua_platform::detail::scenario_registry()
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

scen_blacklist cata::lua_platform::detail::scenario_blacklist_snapshot()
{
    return sc_blacklist;
}

std::vector<cata::lua_platform::detail::scenario_snapshot_entry>
cata::lua_platform::detail::scenario_registry_snapshot()
{
    std::vector<scenario_snapshot_entry> result;
    for( const scenario &value : all_scenarios.get_all() ) {
        scenario_snapshot_entry entry;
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
    []( const scenario_snapshot_entry & left, const scenario_snapshot_entry & right ) {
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

static void check_traits( const std::set<trait_id> &traits, const string_id<scenario> &ident )
{
    for( const auto &t : traits ) {
        if( !t.is_valid() ) {
            debugmsg( "trait %s for scenario %s does not exist", t.c_str(), ident.c_str() );
        }
    }
}

void scenario::check() const
{
    for( const auto &p : professions ) {
        if( !p.is_valid() ) {
            debugmsg( "profession %s for scenario %s does not exist", p.c_str(), id.c_str() );
        }
    }

    for( const string_id<profession> &hobby : hobby_exclusion ) {
        if( !hobby.is_valid() ) {
            debugmsg( "hobby %s for scenario %s does not exist", hobby.str(), id.str() );
        } else if( !hobby->is_hobby() ) {
            debugmsg( "hobby %s for scenario %s is a profession", hobby.str(), id.str() );
        }
    }

    std::unordered_set<string_id<profession>> professions_set;
    for( const auto &p : professions ) {
        if( professions_set.count( p ) == 1 ) {
            debugmsg( "Duplicate profession %s in scenario %s.", p.c_str(), this->id.c_str() );
        } else {
            professions_set.insert( p );
        }
    }

    for( const start_location_id &l : _allowed_locs ) {
        if( !l.is_valid() ) {
            debugmsg( "starting location %s for scenario %s does not exist", l.c_str(), id.c_str() );
        }
    }

    if( blacklist ) {
        if( professions.empty() ) {
            debugmsg( "Scenario %s: Use an empty whitelist to whitelist everything.", id.c_str() );
        } else {
            permitted_professions(); // Debug msg if every profession is blacklisted
        }
    }

    check_traits( _allowed_traits, id );
    check_traits( _forced_traits, id );
    check_traits( _forbidden_traits, id );

    if( !_map_extra.is_valid() )  {
        debugmsg( "there is no map extra with id %s", _map_extra.str() );
    }

    for( const auto &e : eoc() ) {
        debugmsg( "effect on condition %s for scenario %s is retired", e.c_str(), id.c_str() );
    }

    for( const auto &m : _missions ) {
        if( !m.is_valid() ) {
            debugmsg( "starting mission %s for scenario %s does not exist", m.c_str(), id.c_str() );
        }

        if( std::find( m->origins.begin(), m->origins.end(), ORIGIN_GAME_START ) == m->origins.end() ) {
            debugmsg( "starting mission %s for scenario %s must include an origin of ORIGIN_GAME_START",
                      m.c_str(), id.c_str() );
        }
    }

    if( _starting_vehicle && !_starting_vehicle.is_valid() ) {
        debugmsg( "vehicle prototype %s for profession %s does not exist", _starting_vehicle.c_str(),
                  id.c_str() );
    }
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

void cata::lua_platform::detail::insert_platform_scenario_blacklist(
    const platform_blacklist_data &value, const std::string &source, bool replace )
{
    scen_blacklist filter;
    filter.whitelist = value.whitelist;
    for( const std::string &id : value.entries ) {
        filter.scenarios.emplace( id );
    }
    scenario_filter_layers.push_back( { std::move( filter ), source, replace } );
    resolve_scenario_filter();
}

std::size_t cata::lua_platform::detail::platform_scenario_blacklist_count()
{
    return scenario_filter_layers.size();
}

void cata::lua_platform::detail::truncate_platform_scenario_blacklist( std::size_t count )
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

std::vector<string_id<profession>> scenario::permitted_professions( bool is_npc ) const
{
    if( !cached_permitted_professions.empty() ) {
        return cached_permitted_professions;
    }

    const std::vector<profession> &all = profession::get_all();
    std::vector<string_id<profession>> &res = cached_permitted_professions;
    for( const profession &p : all ) {
        if( p.is_hobby() || p.is_blacklisted() || ( is_npc && !p.chargen_allow_npc() ) ) {
            continue;
        }
        const bool present = std::find( professions.begin(), professions.end(),
                                        p.ident() ) != professions.end();

        bool conflicting_traits = scenario_traits_conflict_with_profession_traits( p );

        if( blacklist || professions.empty() ) {
            if( !present && !p.has_flag( "SCEN_ONLY" ) && !conflicting_traits ) {
                res.push_back( p.ident() );
            }
        } else if( present ) {
            if( !conflicting_traits ) {
                res.push_back( p.ident() );
            } else {
                debugmsg( "Scenario %s and profession %s have conflicting trait requirements",
                          id.c_str(), p.ident().c_str() );
            }
        } else if( extra_professions ) {
            if( !p.has_flag( "SCEN_ONLY" ) && !conflicting_traits ) {
                res.push_back( p.ident() );
            }
        }
    }

    if( res.empty() ) {
        debugmsg( "Why would you blacklist every profession?" );
        res.push_back( profession::generic()->ident() );
    }
    return res;
}

std::vector<string_id<profession>> scenario::permitted_hobbies( bool is_npc ) const
{
    if( !cached_permitted_hobbies.empty() ) {
        return cached_permitted_hobbies;
    }

    std::vector<string_id<profession>> all = profession::get_all_hobbies();
    std::vector<string_id<profession>> &res = cached_permitted_hobbies;
    for( const string_id<profession> &hobby : all ) {
        if( hobby->is_blacklisted() ) {
            continue;
        }
        if( scenario_traits_conflict_with_profession_traits( *hobby ) ) {
            continue;
        }
        if( !hobbies_whitelist && hobby_exclusion.count( hobby ) != 0 ) {
            continue;
        }
        if( hobbies_whitelist && !hobby_exclusion.empty() && hobby_exclusion.count( hobby ) == 0 ) {
            continue;
        }
        if( is_npc && !hobby->chargen_allow_npc() ) {
            continue;
        }

        res.push_back( hobby );
    }

    if( res.empty() ) {
        debugmsg( "Why would you blacklist every hobby?" );
        res.insert( res.end(), all.begin(), all.end() );
    }

    return res;
}

bool scenario::scenario_traits_conflict_with_profession_traits( const profession &p ) const
{
    for( const auto &pt : p.get_forbidden_traits() ) {
        if( is_locked_trait( pt ) ) {
            return true;
        }
    }

    for( trait_and_var &pt : p.get_locked_traits() ) {
        if( is_forbidden_trait( pt.trait ) ) {
            return true;
        }
    }

    //  check if:
    //  locked traits for scenario prevent taking locked traits for professions
    //  locked traits for professions prevent taking locked traits for scenario
    for( const trait_id &st : get_locked_traits() ) {
        for( trait_and_var &pt : p.get_locked_traits() ) {
            if( are_conflicting_traits( st, pt.trait ) || are_conflicting_traits( pt.trait, st ) ) {
                return true;
            }
        }
    }
    return false;
}

bool scenario::has_hard_requirement() const
{
    return hard_requirement;
}

const profession *scenario::weighted_random_profession( bool is_npc,
        const ccb::sim::WorldRuntime *world ) const
{
    // Strategy: 1/3 of the time, return the generic profession (if it's permitted).
    // Otherwise, the weight of each permitted profession is 2 / ( |point cost| + 2 )
    const auto choices = permitted_professions( is_npc );
    if( ccb::sim::random::chance( world,  3 ) && choices.front() == profession::generic()->ident() ) {
        return profession::generic();
    }

    while( true ) {
        const string_id<profession> &candidate = random_entry_ref( world,  choices );
        if( candidate->can_pick().success() &&
            ccb::sim::random::ratio( world,  2, 2 + std::abs( candidate->point_cost() ) ) ) {
            return &candidate.obj();
        }
    }
    return profession::generic(); // Suppress warnings
}

std::string scenario::prof_count_str() const
{
    if( professions.empty() ) {
        return _( "All" );
    }
    return blacklist ? _( "Almost all" ) : _( "Limited" );
}

std::string scenario::start_name() const
{
    return _start_name.translated();
}

int scenario::start_location_count() const
{
    return _allowed_locs.size();
}

int scenario::start_location_targets_count() const
{
    int cnt = 0;
    for( const auto &sloc : _allowed_locs ) {
        cnt += sloc.obj().targets_count();
    }
    return cnt;
}

std::optional<achievement_id> scenario::get_requirement() const
{
    return _requirement;
}

bool scenario::get_reveal_locale() const
{
    return reveal_locale;
}

bool scenario::get_distance_initial_visibility() const
{
    return distance_initial_visibility;
}

void scenario::normalize_calendar() const
{
    scenario *hack = const_cast<scenario *>( this );
    // We don't currently allow to start game before cataclysm
    if( hack->_default_start_of_game < hack->_default_start_of_cataclysm ) {
        hack->_default_start_of_game = hack->_default_start_of_cataclysm;
    }
    if( hack->_start_of_game < hack->_start_of_cataclysm ) {
        hack->_start_of_game = hack->_start_of_cataclysm;
    }
}

void scenario::reset_calendar() const
{
    scenario *hack = const_cast<scenario *>( this );
    hack->_start_of_cataclysm = _default_start_of_cataclysm;
    hack->_start_of_game = _default_start_of_game;
    hack->normalize_calendar();
}

void scenario::change_start_of_cataclysm( const time_point &t ) const
{
    scenario *hack = const_cast<scenario *>( this );
    hack->_start_of_cataclysm = t;
    hack->normalize_calendar();
}

void scenario::change_start_of_game( const time_point &t ) const
{
    scenario *hack = const_cast<scenario *>( this );
    hack->_start_of_game = t;
    hack->normalize_calendar();
}

time_point scenario::start_of_cataclysm() const
{
    return _start_of_cataclysm;
}

time_point scenario::start_of_game() const
{
    return _start_of_game;
}

vproto_id scenario::vehicle() const
{
    return _starting_vehicle;
}

bool scenario::traitquery( const trait_id &trait ) const
{
    return _allowed_traits.count( trait ) != 0 || is_locked_trait( trait ) ||
           ( !is_forbidden_trait( trait ) && trait->startingtrait );
}

std::set<trait_id> scenario::get_locked_traits() const
{
    return _forced_traits;
}

bool scenario::is_locked_trait( const trait_id &trait ) const
{
    return _forced_traits.count( trait ) != 0;
}

bool scenario::is_forbidden_trait( const trait_id &trait ) const
{
    return _forbidden_traits.count( trait ) != 0;
}

bool scenario::has_flag( const std::string &flag ) const
{
    return flags.count( flag ) != 0;
}

bool scenario::allowed_start( const start_location_id &loc ) const
{
    const auto &vec = _allowed_locs;
    return std::find( vec.begin(), vec.end(), loc ) != vec.end();
}

ret_val<void> scenario::can_afford( const scenario &current_scenario, const int points ) const
{
    if( point_cost() - current_scenario.point_cost() <= points ) {
        return ret_val<void>::make_success();

    }

    return ret_val<void>::make_failure( _( "You don't have enough points" ) );
}

ret_val<void> scenario::can_pick() const
{
    const bool meta_progression = options_manager::get_option<bool>(
                                      DynamicDataLoader::get_instance().options(), "META_PROGRESS" );
    // if meta progression is disabled then skip this
    if( get_past_achievements().is_completed( achievement_achievement_arcade_mode ) ||
        ( !meta_progression && !has_hard_requirement() ) ) {
        return ret_val<void>::make_success();
    }

    if( _requirement ) {
        const bool has_req = get_past_achievements().is_completed(
                                 _requirement.value()->id );
        std::string fail_msg = _( "You must complete the achievement \"%s\" to unlock this scenario." );
        if( !meta_progression ) {
            fail_msg += _( "\nThis scenario can only be unlocked through achievements." );
        }
        if( !has_req ) {
            return ret_val<void>::make_failure(
                       fail_msg,
                       _requirement.value()->name() );
        }
    }

    return ret_val<void>::make_success();
}

bool scenario_sorter::operator()( const scenario *a, const scenario *b ) const
{
    if( cities_enabled ) {
        // The generic ("Unemployed") profession should be listed first.
        const scenario *gen = scenario::generic();
        if( b == gen ) {
            return false;
        } else if( a == gen ) {
            return true;
        }
    }

    if( !a->can_pick().success() && b->can_pick().success() ) {
        return false;
    }

    if( a->can_pick().success() && !b->can_pick().success() ) {
        return true;
    }

    if( !cities_enabled && a->has_flag( "CITY_START" ) != b->has_flag( "CITY_START" ) ) {
        return a->has_flag( "CITY_START" ) < b->has_flag( "CITY_START" );
    } else if( sort_by_points ) {
        return a->point_cost() < b->point_cost();
    } else {
        return localized_compare( a->gender_appropriate_name( male ),
                                  b->gender_appropriate_name( male ) );
    }
}

bool scenario::has_map_extra() const
{
    return !_map_extra.is_null();
}
const map_extra_id &scenario::get_map_extra() const
{
    return _map_extra;
}
const point_rel_om &scenario::get_origin_offset() const
{
    return origin_offset;
}
const std::vector<mission_type_id> &scenario::missions() const
{
    return _missions;
}
const std::vector<effect_on_condition_id> &scenario::eoc() const
{
    return _eoc;
}

bool scenario::has_platform_start_handler() const noexcept
{
    return !lua_platform_mod.empty() && !lua_platform_start_handler.empty();
}

const std::string &scenario::platform_start_mod() const noexcept
{
    return lua_platform_mod;
}

const std::string &scenario::platform_start_handler() const noexcept
{
    return lua_platform_start_handler;
}
const std::vector<std::pair<mongroup_id, float>> &scenario::surround_groups() const
{
    return _surround_groups;
}
// vim:ts=4:sw=4:et:tw=0:fdm=marker:
