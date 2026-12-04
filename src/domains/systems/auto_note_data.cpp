#include "auto_note.h"

#include <iosfwd>
#include <optional>
#include <string>
#include <utility>

#include "cata_utility.h"
#include "filesystem.h"
#include "flexbuffer_json.h"
#include "generic_factory.h"
#include "json.h"
#include "map_extras.h"
#include "path_info.h"
#include "translations.h"
#include "worldfactory.h"

namespace auto_notes
{
cata_path auto_note_settings::build_save_path( const ccb::sim::WorldRuntime *const world ) const
{
    return ( world != nullptr ? PATH_INFO::player_base_save_path( world ) :
             PATH_INFO::player_base_save_path() ) + ".ano.json";
}

cata_path auto_note_settings::build_save_path() const
{
    return build_save_path( nullptr );
}

void auto_note_settings::clear()
{
    character_autoNoteEnabled.clear();
    discovered.clear();
}

bool auto_note_settings::save( bool bCharacter, const ccb::sim::WorldRuntime *const world )
{
    const cata_path base = bCharacter ? ( world != nullptr ? PATH_INFO::player_base_save_path( world ) :
                                          PATH_INFO::player_base_save_path() ) : cata_path{};
    if( bCharacter && ( !file_exist( base + ".sav" ) &&
                        !file_exist( base + ".sav" + zzip_suffix ) ) ) {
        return true;
    }
    cata_path sGlobalFile = PATH_INFO::autonote();
    return write_to_file( bCharacter ? build_save_path( world ) : sGlobalFile, [ &,
    bCharacter]( std::ostream & fstr ) {
        JsonOut jout{ fstr, true };

        jout.start_object();

        if( bCharacter ) {
            jout.member( "enabled" );

            jout.start_array();
            for( const map_extra_id &entry : character_autoNoteEnabled ) {
                jout.write( entry.str() );
            }
            jout.end_array();

            jout.member( "discovered" );

            jout.start_array();
            for( const map_extra_id &entry : discovered ) {
                jout.write( entry.str() );
            }
            jout.end_array();

        } else {
            jout.member( "disabled" );

            jout.start_array();
            for( const map_extra_id &entry : global_autoNoteDisabled ) {
                jout.write( entry.str() );
            }
            jout.end_array();
        }

        if( !( bCharacter ? character_custom_symbols : global_custom_symbols ).empty() ) {
            jout.member( "custom_symbols" );
            jout.start_array();
            for( const std::pair<const map_extra_id &, const auto_notes::custom_symbol &> symbol_entry :
                 bCharacter ? character_custom_symbols : global_custom_symbols ) {
                jout.start_object();

                jout.member( "map_extra" );
                jout.write( symbol_entry.first.str() );

                jout.member( "symbol" );
                jout.write( symbol_entry.second.get_symbol_string() );

                jout.member( "color" );
                jout.write( symbol_entry.second.get_color_string() );

                jout.end_object();
            }
            jout.end_array();
        }

        jout.end_object();

    }, _( "auto notes configuration" ) );
}

bool auto_note_settings::save( bool bCharacter )
{
    return save( bCharacter, nullptr );
}

void auto_note_settings::load( bool bCharacter, const ccb::sim::WorldRuntime *const world )
{
    clear();

    const auto parseJson = [ &, bCharacter ]( const JsonValue & jv ) {
        JsonObject jo = jv;

        for( JsonMember member : jo ) {
            const std::string name = member.name();

            if( name == "enabled" ) {
                JsonArray enabled_notes = member;
                for( std::string entry : enabled_notes ) {
                    character_autoNoteEnabled.insert( map_extra_id{ entry } );
                }
            } else if( name == "disabled" ) {
                JsonArray disabled_notes = member;
                for( std::string entry : disabled_notes ) {
                    global_autoNoteDisabled.insert( map_extra_id{ entry } );
                }
            } else if( name == "discovered" ) {
                JsonArray discovered_array = member;
                for( std::string entry : discovered_array ) {
                    discovered.insert( map_extra_id {std::move( entry )} );
                }
            } else if( name == "custom_symbols" ) {
                JsonArray symbols_json = member;
                for( JsonObject joSymbols : symbols_json ) {
                    const std::string entry = joSymbols.get_string( "map_extra" );
                    const std::string custom_symbol_str = joSymbols.get_string( "symbol" );
                    const std::string custom_color = joSymbols.get_string( "color" );
                    custom_symbol sym;
                    sym.set_symbol( custom_symbol_str );
                    sym.set_color( custom_color );
                    ( bCharacter ? character_custom_symbols : global_custom_symbols ).insert( std::make_pair(
                                map_extra_id {entry}, sym ) );
                }
            }
        }
    };

    if( bCharacter ) {
        if( !read_from_file_optional_json( build_save_path( world ), parseJson ) ) {
            default_initialize();
            save( true, world );
        }
    } else {
        cata_path sGlobalFile = PATH_INFO::autonote();
        read_from_file_optional_json( sGlobalFile, parseJson );
    }
}

void auto_note_settings::load( bool bCharacter )
{
    load( bCharacter, nullptr );
}

void auto_note_settings::default_initialize()
{
    clear();
    load( false );

    for( const map_extra &extra : MapExtras::mapExtraFactory().get_all() ) {
        if( has_auto_note_enabled( extra.id, false ) && extra.visibility != map_extra_visibility::none ) {
            character_autoNoteEnabled.insert( extra.id );
        }
    }
    character_custom_symbols = global_custom_symbols;
}

void auto_note_settings::set_discovered( const map_extra_id &mapExtId )
{
    discovered.insert( mapExtId );
}

bool auto_note_settings::was_discovered( const map_extra_id &mapExtId ) const
{
    return discovered.count( mapExtId ) != 0;
}

bool auto_note_settings::has_auto_note_enabled( const map_extra_id &mapExtId,
        bool bCharacter ) const
{
    if( bCharacter ) {
        return character_autoNoteEnabled.count( mapExtId ) != 0;
    } else {
        return global_autoNoteDisabled.count( mapExtId ) == 0;
    }
}

void auto_note_settings::set_auto_note_status( const map_extra_id &mapExtId,
        const bool enabled, bool bCharacter )
{
    if( enabled && bCharacter ) {
        character_autoNoteEnabled.insert( mapExtId );
    } else if( enabled && !bCharacter ) {
        global_autoNoteDisabled.erase( mapExtId );
    } else if( has_auto_note_enabled( mapExtId, bCharacter ) ) {
        if( bCharacter ) {
            character_autoNoteEnabled.erase( mapExtId );
        } else {
            global_autoNoteDisabled.insert( mapExtId );
        }
    }
}

std::optional<custom_symbol> auto_note_settings::get_custom_symbol(
    const map_extra_id &mapExtId ) const
{
    auto entry = character_custom_symbols.find( mapExtId );
    return entry == character_custom_symbols.end() ? std::nullopt
           : std::optional<custom_symbol>( entry->second );
}

void auto_note_settings::set_custom_symbol( const map_extra_id &mapExtId,
        const custom_symbol &symbol, bool bCharacter )
{
    ( bCharacter ? character_custom_symbols : global_custom_symbols ).emplace( mapExtId, symbol );
}

void auto_note_settings::clear_all_custom_symbols( bool bCharacter )
{
    ( bCharacter ? character_custom_symbols : global_custom_symbols ).clear();
}
} // namespace auto_notes

auto_notes::auto_note_settings &get_auto_notes_settings()
{
    static auto_notes::auto_note_settings staticSettings;
    return staticSettings;
}
