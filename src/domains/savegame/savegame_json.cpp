#include "domains/vehicles/radio_car_control.h"
// Associated headers here are the ones for which their only non-inline
// functions are serialization functions.  This allows IWYU to check the
// includes in such headers.

#include "sim/scripting/domain_content_registries.h"

#include "domains/systems/enums.h" // IWYU pragma: associated
#include "domains/npc/npc_favor.h" // IWYU pragma: associated

#include <algorithm>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/addiction.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_variant.h"
#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/json.h"
#include "domains/combat/kill_tracker.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/map/point.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_runtime.h"
#include "domains/character/skill.h"
#include "domains/systems/stats_tracker.h"
#include "domains/systems/type_id.h"

static const addiction_id addiction_alcohol( "alcohol" );
static const addiction_id addiction_amphetamine( "amphetamine" );
static const addiction_id addiction_caffeine( "caffeine" );
static const addiction_id addiction_cocaine( "cocaine" );
static const addiction_id addiction_crack( "crack" );
static const addiction_id addiction_diazepam( "diazepam" );
static const addiction_id addiction_marloss_b( "marloss_b" );
static const addiction_id addiction_marloss_r( "marloss_r" );
static const addiction_id addiction_marloss_y( "marloss_y" );
static const addiction_id addiction_mutagen( "mutagen" );
static const addiction_id addiction_nicotine( "nicotine" );
static const addiction_id addiction_opiate( "opiate" );
static const addiction_id addiction_sleeping_pill( "sleeping pill" );

////////////////////////////////////////////////////////////////////////////////////////////////////
///// skill.h
void SkillLevel::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "level", _level );
    json.member( "exercise", _exercise );
    json.member( "lastpracticed", _lastPracticed );
    json.member( "knowledgeLevel", _knowledgeLevel );
    json.member( "knowledgeExperience", _knowledgeExperience );
    json.member( "rustaccumulator", _rustAccumulator );
    json.end_object();
}

void SkillLevel::deserialize( const JsonObject &data )
{
    data.allow_omitted_members();
    data.read( "level", _level );
    data.read( "exercise", _exercise );
    if( _level < 0 ) {
        _level = 0;
        _exercise = 0;
    }
    if( _exercise < 0 ) {
        _exercise = 0;
    }
    data.read( "rustaccumulator", _rustAccumulator );
    if( !data.read( "lastpracticed", _lastPracticed ) ) {
        _lastPracticed = calendar::start_of_game_for( data.world() );
    }
    data.read( "knowledgeLevel", _knowledgeLevel );
    if( _knowledgeLevel < _level ) {
        _knowledgeLevel = _level;
    }
    data.read( "knowledgeExperience", _knowledgeExperience );
    if( _knowledgeLevel == _level && _knowledgeExperience < _exercise ) {
        _knowledgeExperience = _exercise;
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
///// character_id.h

void character_id::serialize( JsonOut &jsout ) const
{
    jsout.write( value );
}

void character_id::deserialize( int i )
{
    value = i;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
///// effect_source.h

void effect_source::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "character_id", this->character );
    json.member( "faction_id", this->fac );
    if( this->mfac ) {
        json.member( "mfaction_id", this->mfac->id().str() );
    }
    json.end_object();
}

void effect_source::deserialize( const JsonObject &data )
{
    data.allow_omitted_members();
    data.read( "character_id", this->character );
    data.read( "faction_id", this->fac );
    const mfaction_str_id mfac_id( data.get_string( "mfaction_id", "invalid*faction" ) );
    this->mfac = mfac_id.is_valid()
                 ? std::optional<mfaction_id>( mfac_id.id() )
                 : std::optional<mfaction_id>();
}

void npc_favor::deserialize( const JsonObject &jo )
{
    jo.allow_omitted_members();
    type = static_cast<npc_favor_type>( jo.get_int( "type" ) );
    jo.read( "value", value );
    jo.read( "itype_id", item_id );
    if( jo.has_int( "skill_id" ) ) {
        skill = Skill::from_legacy_int( jo.get_int( "skill_id" ) );
    } else if( jo.has_string( "skill_id" ) ) {
        skill = skill_id( jo.get_string( "skill_id" ) );
    } else {
        skill = skill_id::NULL_ID();
    }
}

void npc_favor::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "type", static_cast<int>( type ) );
    json.member( "value", value );
    json.member( "itype_id", static_cast<std::string>( item_id ) );
    json.member( "skill_id", skill );
    json.end_object();
}

void time_point::serialize( JsonOut &jsout ) const
{
    jsout.write( turn_ );
}

void time_point::deserialize( int turn )
{
    turn_ = turn;
}

void time_duration::serialize( JsonOut &jsout ) const
{
    jsout.write( turns_ );
}

void time_duration::deserialize( const JsonValue &jsin )
{
    if( jsin.test_string() ) {
        if( std::string const &str = jsin.get_string(); str == "infinite" ) {
            *this = time_duration::from_turns( calendar::INDEFINITELY_LONG );
        } else {
            *this = read_from_json_string<time_duration>( jsin, time_duration::units );
        }
    } else {
        turns_ = jsin.get_int();
    }
}

void point::deserialize( const JsonArray &jsin )
{
    x = jsin.get_int( 0 );
    y = jsin.get_int( 1 );
    if( jsin.size() > 2 ) {
        jsin.throw_error( "Too many values for tripoint" );
    }
}

void point::serialize( JsonOut &jsout ) const
{
    jsout.start_array();
    jsout.write( x );
    jsout.write( y );
    jsout.end_array();
}

void tripoint::deserialize( const JsonArray &jsin )
{
    x = jsin.get_int( 0 );
    y = jsin.get_int( 1 );
    z = jsin.get_int( 2 );
    if( jsin.size() > 3 ) {
        jsin.throw_error( "Too many values for tripoint" );
    }
}

void tripoint::serialize( JsonOut &jsout ) const
{
    jsout.start_array();
    jsout.write( x );
    jsout.write( y );
    jsout.write( z );
    jsout.end_array();
}

void addiction::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "type", type );
    json.member( "intensity", intensity );
    json.member( "sated", sated );
    json.end_object();
}

void addiction::deserialize( const JsonObject &jo )
{
    jo.allow_omitted_members();
    // legacy
    if( jo.has_int( "type_enum" ) ) {
        enum class add_type_legacy : int {
            NONE,
            CAFFEINE,
            ALCOHOL,
            SLEEP,
            PKILLER,
            SPEED,
            CIG,
            COKE,
            CRACK,
            MUTAGEN,
            DIAZEPAM,
            MARLOSS_R,
            MARLOSS_B,
            MARLOSS_Y,
            NUM_ADD_TYPES
        };
        switch( static_cast<add_type_legacy>( jo.get_int( "type_enum" ) ) ) {
            case add_type_legacy::CAFFEINE:
                type = addiction_caffeine;
                break;
            case add_type_legacy::ALCOHOL:
                type = addiction_alcohol;
                break;
            case add_type_legacy::SLEEP:
                type = addiction_sleeping_pill;
                break;
            case add_type_legacy::PKILLER:
                type = addiction_opiate;
                break;
            case add_type_legacy::SPEED:
                type = addiction_amphetamine;
                break;
            case add_type_legacy::CIG:
                type = addiction_nicotine;
                break;
            case add_type_legacy::COKE:
                type = addiction_cocaine;
                break;
            case add_type_legacy::CRACK:
                type = addiction_crack;
                break;
            case add_type_legacy::MUTAGEN:
                type = addiction_mutagen;
                break;
            case add_type_legacy::DIAZEPAM:
                type = addiction_diazepam;
                break;
            case add_type_legacy::MARLOSS_R:
                type = addiction_marloss_r;
                break;
            case add_type_legacy::MARLOSS_B:
                type = addiction_marloss_b;
                break;
            case add_type_legacy::MARLOSS_Y:
                type = addiction_marloss_y;
                break;
            case add_type_legacy::NONE:
            case add_type_legacy::NUM_ADD_TYPES:
            default:
                type = addiction_id::NULL_ID();
                break;
        }
    } else {
        jo.read( "type", type );
    }
    intensity = jo.get_int( "intensity" );
    jo.read( "sated", sated );
}

void serialize( const recipe_subset &value, JsonOut &jsout )
{
    // The subset is ordered by recipe address, which varies across processes.
    // Stabilize only the save representation; preserve runtime iteration order.
    std::vector<recipe_id> ids;
    ids.reserve( value.size() );
    for( const recipe * const &entry : value ) {
        ids.push_back( entry->ident() );
    }
    std::sort( ids.begin(), ids.end(), lexicographic<recipe>() );
    jsout.write( ids );
}

void deserialize( recipe_subset &value, const JsonArray &ja )
{
    value.clear();
    for( std::string && recipe_id_string : ja ) {
        recipe_id rid( std::move( recipe_id_string ) );
        if( !rid.is_valid() && rid != recipe_id::NULL_ID() ) {
            DebugLog( DebugLevel::D_WARNING, DebugClass::D_MAIN )
                    << "recipe_subset deserialized invalid recipe_id '" << rid.str() << "'";
            rid = recipe_id::NULL_ID();
        }
        value.include( &rid.obj() );
    }
}

void kill_statistics::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "kills" );
    jsout.start_object();
    for( const auto &elem : kills ) {
        jsout.member( elem.first.str(), elem.second );
    }
    jsout.end_object();

    jsout.member( "npc_kills" );
    jsout.start_array();
    for( const auto &elem : npc_kills ) {
        jsout.write( elem );
    }
    jsout.end_array();
    jsout.end_object();
}

void kill_statistics::deserialize( const JsonObject &data )
{
    data.allow_omitted_members();
    std::map<mtype_id, int> restored_monsters;
    std::vector<std::string> restored_characters;
    for( const JsonMember member : data.get_object( "kills" ) ) {
        const int count = member.get_int();
        if( count < 0 ) {
            data.throw_error_at( "kills", "Kill counts must be nonnegative" );
        }
        restored_monsters[mtype_id( member.name() )] = count;
    }
    for( const std::string name : data.get_array( "npc_kills" ) ) {
        restored_characters.push_back( name );
    }
    reset( restored_monsters, restored_characters );
}

void cata_variant::serialize( JsonOut &jsout ) const
{
    jsout.start_array();
    jsout.write_as_string( type_ );
    jsout.write( value_ );
    jsout.end_array();
}

void cata_variant::deserialize( const JsonValue &jsin )
{
    if( jsin.test_int() ) {
        *this = cata_variant::make<cata_variant_type::int_>( jsin.get_int() );
    } else if( jsin.test_bool() ) {
        *this = cata_variant::make<cata_variant_type::bool_>( jsin.get_bool() );
    } else {
        JsonArray ja = jsin.get_array();
        // FIXME: add_type migration - remove after 0.G
        if( ja.get_string( 0 ) == "add_type" ) {
            type_ = cata_variant_type::addiction_id;
            value_ = add_type_legacy_conv( ja.get_string( 1 ) );
        } else if( !( ja.read_next( type_ ) && ja.read_next( value_ ) ) ) {
            ja.throw_error( "Failed to read cata_variant" );
        }
        if( ja.size() > 2 ) {
            ja.throw_error( "Too many values for cata_variant" );
        }
    }
}

void event_multiset::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    std::vector<summaries_type::value_type> copy( summaries_.begin(), summaries_.end() );
    jsout.member( "event_counts", copy );
    jsout.end_object();
}

void event_multiset::deserialize( const JsonObject &jo )
{
    jo.allow_omitted_members();
    JsonArray events = jo.get_array( "event_counts" );
    if( !events.empty() && events.get_array( 0 ).has_int( 1 ) ) {
        // TEMPORARY until 0.F
        // Read legacy format with just ints
        std::vector<std::pair<cata::event::data_type, int>> copy;
        jo.read( "event_counts", copy );
        summaries_.clear();
        for( const std::pair<cata::event::data_type, int> &p : copy ) {
            const time_point game_start = calendar::start_of_game_for( jo.world() );
            event_summary summary{ p.second, game_start, game_start };
            summaries_.emplace( p.first, summary );
        }
    } else {
        // Read actual summaries
        std::vector<std::pair<cata::event::data_type, event_summary>> copy;
        jo.read( "event_counts", copy );
        summaries_ = { copy.begin(), copy.end() };
    }
}

void stats_tracker::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "data", data );
    jsout.member( "initial_scores", initial_scores );
    jsout.end_object();
}

void stats_tracker::deserialize( const JsonObject &jo )
{
    if( world() != nullptr ) {
        jo.bind_world( world() );
    }
    restored_avatar_events.clear();
    jo.allow_omitted_members();
    jo.read( "data", data );
    for( std::pair<const event_type, event_multiset> &d : data ) {
        d.second.set_type( d.first );
    }
    jo.read( "initial_scores", initial_scores );

    // TODO: remove after 0.H
    // migration for saves made before addition of event_type::game_avatar_new
    event_multiset gan_evts = get_events( event_type::game_avatar_new );
    ccb::sim::WorldRuntime *const wr = world() != nullptr ? world() : jo.world();
    if( !gan_evts.count() && wr != nullptr && wr->primary_avatar() != nullptr ) {
        const auto send_restored_event = [this, wr]( const cata::event & event ) {
            if( wr->events() != nullptr ) {
                wr->events()->send( event );
            }
            restored_avatar_events.push_back( event );
        };
        event_multiset gs_evts = get_events( event_type::game_start );
        Character &u = wr->u();
        // check if character ID set, if loadsave, the ID will not be -1
        // if it's an old save without event_type::game_avatar_new, the event need to be done
        // this function is invoked when load memorial, on this situation start a new game, below shouldn't be invoked.
        if( u.getID() != character_id( -1 ) ) {
            if( gs_evts.count() ) {
                auto gs_evt = gs_evts.first().value();
                cata::event::data_type gs_data = gs_evt.first;

                // retroactively insert starting avatar
                cata::event::data_type gan_data( gs_data );
                gan_data["is_new_game"] = cata_variant::make<cata_variant_type::bool_>( true );
                gan_data["is_debug"] = cata_variant::make<cata_variant_type::bool_>( false );
                gan_data.erase( "game_version" );
                send_restored_event( cata::event( event_type::game_avatar_new,
                                                  calendar::start_of_game_for( wr ),
                                                  std::move( gan_data ) ) );

                // retroactively insert current avatar, if different from starting avatar
                // we don't know when they took over, so just use current time point
                if( u.getID() != gs_data["avatar_id"].get<cata_variant_type::character_id>() ) {
                    send_restored_event( cata::event::make<event_type::game_avatar_new>( false, false,
                                         u.getID(), u.identity().name, u.identity().custom_profession ) );
                }
            } else {
                // last ditch effort for really old saves that don't even have event_type::game_start
                // treat current avatar as the starting avatar; abuse is_new_game=false to flag such cases
                send_restored_event( cata::event::make_at<event_type::game_avatar_new>(
                                         calendar::start_of_game_for( wr ),
                                         false, false, u.getID(), u.identity().name, u.identity().custom_profession ) );
            }
        }
    }
}
