#include "domains/systems/memorial_logger.h"

#include "domains/systems/string_formatter.h"
#include <cstddef>
#include <istream>
#include <list>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <utility>

#include "domains/systems/achievement.h"
#include "domains/character/addiction.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_variant.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/debug_menu.h"
#include "domains/character/effect.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/event.h"
#include "domains/systems/event_statistics.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/get_version.h"
#include "domains/items/inventory.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/combat/kill_tracker.h"
#include "domains/systems/magic.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monstergenerator.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/past_games_info.h"
#include "domains/character/pimpl.h"
#include "domains/systems/profession.h"
#include "domains/character/proficiency.h"
#include "sim/world/world_runtime.h"
#include "domains/character/skill.h"
#include "domains/systems/stats_tracker.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_progression_social_ops.h"

// IWYU pragma: no_forward_declare debug_menu::debug_menu_index
#include "domains/systems/memorial_logger_split_internal.h"

memorial_log_entry::memorial_log_entry( const std::string &preformatted_msg ) :
    preformatted_( preformatted_msg )
{}

memorial_log_entry::memorial_log_entry( time_point time, const oter_type_str_id &oter_id,
                                        std::string_view oter_name, std::string_view msg ) :
    time_( time ), oter_id_( oter_id ), oter_name_( oter_name ), message_( msg )
{}

std::string memorial_log_entry::to_string( const ccb::sim::WorldRuntime *const world ) const
{
    if( preformatted_ ) {
        return *preformatted_;
    } else {
        return "| " + ::to_string( world, time_ ) + " | " + oter_name_ + " | " + message_;
    }
}

void memorial_log_entry::deserialize( const JsonObject &jo )
{
    if( jo.read( "preformatted", preformatted_ ) ) {
        return;
    }
    jo.read( "time", time_, true );
    jo.read( "oter_id", oter_id_, true );
    jo.read( "oter_name", oter_name_, true );
    jo.read( "message", message_, true );
}

void memorial_log_entry::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    if( preformatted_ ) {
        jsout.member( "preformatted", preformatted_ );
    } else {
        jsout.member( "time", time_ );
        jsout.member( "oter_id", oter_id_ );
        jsout.member( "oter_name", oter_name_ );
        jsout.member( "message", message_ );
    }
    jsout.end_object();
}

void memorial_logger::clear()
{
    log.clear();
}

/**
 * Adds an event to the memorial log, to be written to the memorial file when
 * the character dies. The message should contain only the informational string,
 * as the timestamp and location will be automatically prepended.
 */
void memorial_logger::add( std::string_view male_msg,
                           std::string_view female_msg )
{
    const ccb::sim::WorldRuntime *const rt = world();
    if( rt == nullptr || rt->primary_character() == nullptr ) {
        return;
    }
    Character &player_character = rt->player();
    const std::string_view msg = player_character.identity().male ? male_msg : female_msg;

    if( msg.empty() ) {
        return;
    }

    overmapbuffer *omb = ( player_character.world() && player_character.world()->overmaps() ) ?
                         player_character.world()->overmaps() : rt->overmaps();
    const oter_id &cur_ter = ( omb == nullptr || omb->get_overmap_count() == 0 ) ?
                             oter_id() :
                             omb->ter( player_character.pos_abs_omt() );
    const oter_type_str_id cur_oter_type = cur_ter->get_type_id();
    const std::string &oter_name = cur_ter->get_name( om_vision_level::full );

    log.emplace_back( calendar::now( player_character.world() != nullptr ? player_character.world() :
                                     rt ),
                      cur_oter_type, oter_name, msg );
}

/**
 * Loads the data in a memorial file from the given ifstream.
 * In legacy format all the memorial entry lines begin with a pipe (|).
 * (This legacy format stopped being used before 0.F release.)
 * In new format the entries are stored as json.
 * @param fin The stream to read the memorial entries from.
 */
void memorial_logger::load( std::istream &fin )
{
    log.clear();
    if( fin.peek() == '|' ) {
        // Legacy plain text format
        while( fin.peek() == '|' ) {
            std::string entry;
            getline( fin, entry );
            // strip all \r from end of string
            while( *entry.rbegin() == '\r' ) {
                entry.pop_back();
            }
            log.emplace_back( entry );
        }
    } else {
        // Unittests do not write data to a file first.
        std::string memorial_data;
        fin.seekg( 0, std::ios_base::end );
        size_t size = fin.tellg();
        fin.seekg( 0, std::ios_base::beg );
        memorial_data.resize( size );
        fin.read( memorial_data.data(), size );
        JsonValue jsin = json_loader::from_string( memorial_data );
        if( world() != nullptr ) {
            jsin.bind_world( world() );
        }
        if( !jsin.read( log ) ) {
            debugmsg( "Error reading JSON memorial log" );
        }
    }
}

void memorial_logger::save( std::ostream &os ) const
{
    JsonOut jsout( os );
    jsout.write( log );
}

/**
 * Concatenates all of the memorial log entries, delimiting them with newlines,
 * and returns the resulting string. Used for saving and for writing out to the
 * memorial file.
 */
std::string memorial_logger::dump() const
{
    static const char *eol = cata_files::eol();
    std::string output;

    for( const memorial_log_entry &elem : log ) {
        output += elem.to_string( world() );
        output += eol;
    }

    return output;
}

namespace
{

void write_memorial_header_and_stats( std::ostream &file, const Character &u,
                                      const std::string &epitaph, const std::string &indent,
                                      const char *eol )
{
    const std::string pronoun = u.identity().male ? _( "He" ) : _( "She" );

    //Avoid saying "a male unemployed" or similar
    std::string profession_name;
    if( u.identity().prof == profession::generic() ) {
        if( u.identity().male ) {
            profession_name = _( "an unemployed male" );
        } else {
            profession_name = _( "an unemployed female" );
        }
    } else {
        profession_name = string_format( _( "a %s" ),
                                         u.identity().prof->gender_appropriate_name( u.identity().male ) );
    }

    const ccb::sim::WorldRuntime *const wr = u.world();
    cata_assert( wr != nullptr && wr->overmaps() != nullptr );
    overmapbuffer &omb = *wr->overmaps();
    const std::string locdesc =
        omb.get_description_at( u.pos_abs_sm() );
    //~ First parameter is a pronoun ("He"/"She"), second parameter is a description
    //~ that designates the location relative to its surroundings.
    const std::string kill_place = string_format( _( "%1$s was killed in a %2$s." ),
                                   pronoun, locdesc );

    //Header
    file << string_format( _( "Cataclysm: Cleanwater Bomb version %s memorial file" ),
                           getVersionString() ) << eol;
    file << eol;
    file << string_format( _( "In memory of: %s" ), u.get_name() ) << eol;
    if( !epitaph.empty() ) {  //Don't record empty epitaphs
        //~ The "%s" will be replaced by an epitaph as displayed in the memorial files. Replace the quotation marks as appropriate for your language.
        file << string_format( pgettext( "epitaph", "\"%s\"" ), epitaph ) << eol << eol;
    }
    //~ First parameter: Pronoun, second parameter: a profession name (with article)
    file << string_format( _( "%1$s was %2$s when the apocalypse began." ),
                           pronoun, profession_name ) << eol;
    file << string_format( _( "%1$s died on %2$s." ), pronoun,
                           to_string( wr, calendar::now( wr ) ) ) << eol;
    file << kill_place << eol;
    file << eol;

    //Misc
    file << string_format( _( "Cash on hand: %s" ), format_money( u.identity().cash ) ) << eol;
    file << eol;

    //HP
    const auto limb_hp =
    [&file, &indent, &u, eol]( std::string_view desc, const bodypart_id & bp ) {
        file << indent <<
             string_format( desc, u.get_part_hp_cur( bp ), u.get_part_hp_max( bp ) ) << eol;
    };

    file << _( "Final HP:" ) << eol;
    limb_hp( _( " Head: %d/%d" ), bodypart_id( "head" ) );
    limb_hp( _( "Torso: %d/%d" ), bodypart_id( "torso" ) );
    limb_hp( _( "L Arm: %d/%d" ), bodypart_id( "arm_l" ) );
    limb_hp( _( "R Arm: %d/%d" ), bodypart_id( "arm_r" ) );
    limb_hp( _( "L Leg: %d/%d" ), bodypart_id( "leg_l" ) );
    limb_hp( _( "R Leg: %d/%d" ), bodypart_id( "leg_r" ) );
    file << eol;

    //Stats
    file << _( "Final Stats:" ) << eol;
    file << indent << string_format( _( "Str %d" ), u.get_str() )
         << indent << string_format( _( "Dex %d" ), u.get_dex() )
         << indent << string_format( _( "Int %d" ), u.get_int() )
         << indent << string_format( _( "Per %d" ), u.get_per() ) << eol;
    file << _( "Base Stats:" ) << eol;
    file << indent << string_format( _( "Str %d" ), u.get_str_base() )
         << indent << string_format( _( "Dex %d" ), u.get_dex_base() )
         << indent << string_format( _( "Int %d" ), u.get_int_base() )
         << indent << string_format( _( "Per %d" ), u.get_per_base() ) << eol;
    file << eol;
}

void write_memorial_messages_and_kills( const ccb::sim::WorldRuntime *const world,
                                        std::ostream &file, const std::string &indent,
                                        const char *eol )
{
    //Last 20 messages
    file << _( "Final Messages:" ) << eol;
    std::vector<std::pair<std::string, std::string> > recent_messages =
        ccb::sim::messages::recent( world, 20 );
    for( const std::pair<std::string, std::string> &recent_message : recent_messages ) {
        file << indent << recent_message.first << " " << recent_message.second;
        file << eol;
    }
    file << eol;

    //Kill list
    file << _( "Kills:" ) << eol;

    int total_kills = 0;

    std::map<std::tuple<std::string, std::string>, int> kill_counts;

    // map <name, sym> to kill count
    if( world != nullptr && world->primary_character() != nullptr ) {
        const kill_statistics &kills = ccb::domains::character::get_kill_statistics( world->player() );
        for( const mtype &type : MonsterGenerator::generator().get_all_mtypes() ) {
            int this_count = kills.kill_count( type.id );
            if( this_count > 0 ) {
                kill_counts[std::make_tuple( type.nname(), type.sym )] += this_count;
                total_kills += this_count;
            }
        }
    }

    for( const std::pair<const std::tuple<std::string, std::string>, int> &entry : kill_counts ) {
        file << "  " << std::get<1>( entry.first ) << " - "
             << string_format( "%4d", entry.second ) << " "
             << std::get<0>( entry.first ) << eol;
    }

    if( total_kills == 0 ) {
        file << indent << _( "No monsters were killed." ) << eol;
    } else {
        file << string_format( _( "Total kills: %d" ), total_kills ) << eol;
    }
    file << eol;
}

void write_memorial_character_details( std::ostream &file, Character &u, const std::string &indent,
                                       const char *eol )
{
    //Skills
    file << _( "Skills:" ) << eol;
    for( const std::pair<const skill_id, SkillLevel> &pair : ccb::domains::character::get_all_skills( u ) ) {
        const SkillLevel &lobj = pair.second;
        //~ 1. skill name, 2. skill level, 3. exercise percentage to next level
        file << indent << string_format( _( "%s: %d (%d %%)" ), pair.first->name(), lobj.level(),
                                         lobj.exercise() ) << eol;
    }
    file << eol;

    //Traits
    file << _( "Traits:" ) << eol;
    for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( u ) ) {
        file << indent << u.mutation_name( mut ) << eol;
    }
    if( ccb::domains::character::get_functioning_mutations( u ).empty() ) {
        file << indent << _( "(None)" ) << eol;
    }
    file << eol;

    //Effects (illnesses)
    file << _( "Ongoing Effects:" ) << eol;
    bool had_effect = false;
    if( u.get_perceived_pain() > 0 ) {
        had_effect = true;
        file << indent << _( "Pain" ) << " (" << u.get_perceived_pain() << ")";
    }
    if( !had_effect ) {
        file << indent << _( "(None)" ) << eol;
    }
    file << eol;

    //Bionics
    file << _( "Bionics:" ) << eol;
    for( const bionic_id &bionic : ccb::domains::character::get_bionics( u ) ) {
        file << indent << bionic->name << eol;
    }
    if( ccb::domains::character::get_bionics( u ).empty() ) {
        file << indent << _( "No bionics were installed." ) << eol;
    }
    file << string_format(
             _( "Bionic Power: <color_light_blue>%d</color>/<color_light_blue>%d</color>" ),
             units::to_kilojoule( u.get_power_level() ), units::to_kilojoule( u.get_max_power_level() ) ) << eol;
    file << eol;

    //Equipment
    const item &weapon = u.get_wielded_item() ? *u.get_wielded_item() : null_item_reference();
    file << _( "Weapon:" ) << eol;
    file << indent << weapon.invlet << " - " << weapon.tname( 1, false ) << eol;
    file << eol;

    file << _( "Equipment:" ) << eol;
    u.inventory_state().worn.write_text_memorial( file, indent, eol );
    file << eol;

    //Inventory
    file << _( "Inventory:" ) << eol;
    u.inventory_state().inv->restack( u );
    invslice slice = u.inventory_state().inv->slice();
    for( const std::list<item> *elem : slice ) {
        const item &next_item = elem->front();
        file << indent << next_item.invlet << " - " <<
             next_item.tname( static_cast<unsigned>( elem->size() ), false );
        if( elem->size() > 1 ) {
            file << " [" << elem->size() << "]";
        }
        if( next_item.charges > 0 ) {
            file << " (" << next_item.charges << ")";
        }
        file << eol;
    }
    file << eol;
}

} // namespace

void memorial_logger::write_text_memorial( std::ostream &file,
        const std::string &epitaph ) const
{
    const ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->primary_avatar() != nullptr );
    Character &u = wr->u();
    static const char *eol = cata_files::eol();

    //Size of indents in the memorial file
    const std::string indent = "  ";

    write_memorial_header_and_stats( file, u, epitaph, indent, eol );
    write_memorial_messages_and_kills( wr, file, indent, eol );
    write_memorial_character_details( file, u, indent, eol );

    //Lifetime stats
    file << _( "Lifetime Stats and Scores" ) << eol;

    if( wr->stats() != nullptr ) {
        for( const score *scr : wr->stats()->valid_scores() ) {
            file << indent << scr->description( *wr->stats() ) << eol;
        }
    }
    file << eol;

    //History
    file << _( "Game History" ) << eol;
    file << dump();
}

void memorial_logger::write_json_memorial( std::ostream &memorial_file ) const
{
    const ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->achievements() != nullptr && wr->stats() != nullptr );
    JsonOut jsout( memorial_file, true, 2 );
    jsout.start_object();
    jsout.member( "memorial_version", 1 );
    jsout.member( "log", log );
    jsout.member( "achievements", *wr->achievements() );
    jsout.member( "stats", *wr->stats() );

    std::map<string_id<score>, cata_variant> scores;
    for( const score *scr : wr->stats()->valid_scores() ) {
        scores.emplace( scr->id, scr->value( *wr->stats() ) );
    }
    jsout.member( "scores", scores );

    jsout.end_object();

    // Having written a new memorial file, we need to ensure that
    // past_games_info now takes that into account
    clear_past_games();
}

void memorial_logger::notify( const cata::event &e )
{
    const ccb::sim::WorldRuntime *const wr = world();
    if( wr == nullptr || wr->primary_character() == nullptr ) {
        return;
    }
    Character &player_character = wr->player();
    character_id avatar_id = player_character.getID();
    std::string &avatar_name = player_character.identity().name;
    if( ccb::internal::memorial_logger_split::dispatch_health_and_combat_event(
            *this, e, player_character, avatar_id ) ||
        ccb::internal::memorial_logger_split::dispatch_world_and_meta_event(
            *this, e, avatar_id, avatar_name ) ) {
        return;
    }
    if( e.type() == event_type::num_event_types ) {
        debugmsg( "Invalid event type" );
    }
}
