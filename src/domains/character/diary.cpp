#include "domains/character/diary.h"

#include <algorithm>
#include <array>
#include <fstream>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>

#include "domains/character/bionics.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character.h"
#include "domains/systems/color.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/magic.h"
#include "domains/missions/mission.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/output_text.h"
#include "domains/systems/path_info.h"
#include "domains/character/pimpl.h"
#include "domains/character/proficiency.h"
#include "sim/world/world_runtime.h"
#include "domains/character/skill.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/player_session_state.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_mutations_ops.h"

diary_page::diary_page() = default;

std::string diary_page::entry_name( const ccb::sim::WorldRuntime *const world ) const
{
    return get_diary_time_str( world, turn, time_acc );
}

std::string diary_page_summary::entry_name( const ccb::sim::WorldRuntime *const ) const
{
    return _( "Summary" );
}

using diary_entry_opt = std::optional<std::pair<std::string, std::string>>;

std::vector<std::string> diary::get_pages_list() const
{
    std::vector<std::string> result;
    result.reserve( pages.size() );
    const ccb::sim::WorldRuntime *const wr = resolve_world();
    for( const std::unique_ptr<diary_page> &n : pages ) {
        result.push_back( n->entry_name( wr ) );
    }
    return result;
}

int diary::set_opened_page( int pagenum )
{
    if( pagenum != opened_page ) {
        change_list.clear();
        desc_map.clear();
    }
    if( pages.empty() ) {
        opened_page = - 1;
    } else if( pagenum < 0 ) {
        opened_page = pages.size() - 1;
    } else {
        opened_page = pagenum % pages.size();
    }
    return opened_page;
}

int diary::get_opened_page_num() const
{
    return opened_page;
}


diary_page *diary::get_page_ptr( int offset, bool allow_summary )
{
    const int page = offset + opened_page;
    if( !pages.empty() && page >= 0 && page < static_cast<int>( pages.size() ) ) {
        diary_page *const ptr = pages[page].get();
        if( allow_summary || !ptr->is_summary() ) {
            return ptr;
        }
    }
    return nullptr;
}

size_t diary::add_to_change_list( const std::string &entry, const std::string &desc )
{
    const size_t index = change_list.size();
    if( !desc.empty() ) {
        desc_map[index] = desc;
    }
    change_list.push_back( entry );
    return index;
}

void diary::update_change_list( const size_t index, const std::string &entry,
                                const std::string &desc )
{
    if( index >= change_list.size() ) {
        return;
    }
    if( desc.empty() ) {
        desc_map.erase( index );
    } else {
        desc_map[index] = desc;
    }
    change_list[index] = entry;
}

void diary::open_summary_page()
{
    const ccb::sim::WorldRuntime *const wr = resolve_world();
    if( wr == nullptr ) {
        return;
    }
    Character &you = wr->u();
    const time_point now = calendar::now( you.world() );
    add_to_change_list( _( "It is currently:" ) );
    add_to_change_list( get_diary_time_str( wr, now, time_acc() ) );
    add_to_change_list( "" );
    add_to_change_list( _( "You have survived:" ) );
    add_to_change_list( get_diary_time_since_str( now - calendar::start_of_cataclysm_for( wr ),
                        time_acc(), false ) );
    add_to_change_list( _( "You have been playing for:" ) );
    add_to_change_list( get_diary_time_since_str( now - calendar::start_of_game_for( wr ),
                        time_acc(), false ) );
    add_to_change_list( "" );
    const std::string season_name = calendar::name_season( season_of_year( wr, now ) );
    add_to_change_list( string_format( _( "It is currently %s." ), season_name ) );
    if( const auto remaining = time_until_season_change( wr, now ) ) {
        const int days = to_days<int>( *remaining + 1_days - 1_turns );
        add_to_change_list( string_format( n_gettext( "You estimate that %1$s will end in %2$d day.",
                                           "You estimate that %1$s will end in %2$d days.", days ), season_name, days ) );
    }
    add_to_change_list( "" );
    auto snippets = ccb::domains::character::get_snippets( you );
    if( snippets.empty() ) {
        add_to_change_list( _( "You haven't learned anything about the world." ) );
        return;
    }

    add_to_change_list( string_format( _( "Lore: %1$d entries" ), snippets.size() ) );
    for( const auto &elem : snippets ) {
        const std::optional<translation> name = SNIPPET.get_name_by_id( elem );
        const std::optional<translation> desc = SNIPPET.get_snippet_by_id( elem );
        if( name.has_value() && desc.has_value() && !name->empty() && !desc->empty() ) {
            add_to_change_list( name->translated(), desc->translated() );
        }
    }
}

template<typename Container, typename Fn>
void diary::changes( Container diary_page::* member, Fn &&get_entry,
                     // NOLINTNEXTLINE(cata-use-string_view)
                     const std::string &heading_first, const std::string &headings_first,
                     const std::string &heading, const std::string &headings,
                     diary_page *const currpage, diary_page *const prevpage )
{
    if( !currpage ) {
        return;
    }
    size_t heading_index{};
    int count = 0;
    for( const auto &elem : currpage->*member ) {
        const diary_entry_opt entry = get_entry( elem, prevpage );
        if( entry ) {
            if( count == 0 ) {
                heading_index = add_to_change_list( prevpage ? heading : heading_first );
            }
            add_to_change_list( entry->first, entry->second );
            count++;
        }
    }
    if( count > 0 ) {
        if( count > 1 ) {
            update_change_list( heading_index, prevpage ? headings : headings_first );
        }
        add_to_change_list( " " );
    }
}

template<typename Container, typename Fn>
void diary::changes( Container diary_page::* member, Fn &&get_entry,
                     // NOLINTNEXTLINE(cata-use-string_view)
                     const std::string &heading_first, const std::string &headings_first,
                     const std::string &heading, const std::string &headings )
{
    changes( member, get_entry, heading_first, headings_first, heading, headings, get_page_ptr(),
             get_page_ptr( -1, false ) );
}

template<typename Container, typename Fn>
void diary::changes( Container diary_page::* member, Fn &&get_entry,
                     // NOLINTNEXTLINE(cata-use-string_view)
                     const std::string &heading_first, const std::string &headings_first )
{
    changes( member, get_entry, heading_first, headings_first, heading_first, headings_first );
}

static diary_entry_opt spell_change( const ccb::sim::WorldRuntime &wr,
                                     const std::pair<const string_id<spell_type>, int> &elem,
                                     diary_page *const prevpage )
{
    const Character &u = wr.u();
    const bool improved = prevpage && prevpage->known_spells.count( elem.first ) > 0;
    const int prevlvl = improved ? prevpage->known_spells[ elem.first ] : -1;
    if( elem.second != prevlvl ) {
        const spell s = u.progression().magic->get_spell( elem.first );
        return { {
                improved ?
                string_format( _( "%s: %d -> %d" ), s.name(), prevlvl, elem.second ) :
                string_format( _( "%s: %d" ), s.name(), elem.second )
                , s.description()
            } };

    }
    return std::nullopt;
}

void diary::spell_changes()
{
    const ccb::sim::WorldRuntime *const wr = resolve_world();
    if( wr == nullptr ) {
        return;
    }
    changes( &diary_page::known_spells,
    [wr]( const std::pair<const string_id<spell_type>, int> &elem, diary_page * const prevpage ) {
        return spell_change( *wr, elem, prevpage );
    },
    _( "Known spell: " ), _( "Known spells: " ),
    _( "Improved/new spell: " ), _( "Improved/new spells: " )
           );
}

static diary_entry_opt mission_change( const ccb::sim::WorldRuntime &wr, const int &elem,
                                       diary_page *const prevpage )
{
    if( !prevpage ||
        std::find( prevpage->mission_active.begin(), prevpage->mission_active.end(),
                   elem ) != prevpage->mission_active.end() ) {
        const mission *miss = wr.missions() != nullptr ? wr.missions()->find( elem ) : nullptr;
        if( miss != nullptr ) {
            return { { miss->name(), miss->get_description() } };
        }
    }
    return std::nullopt;
}

void diary::mission_changes()
{
    const ccb::sim::WorldRuntime *const wr = resolve_world();
    if( wr == nullptr ) {
        return;
    }
    const auto by_mission = [wr]( const int &elem, diary_page * const prevpage ) {
        return mission_change( *wr, elem, prevpage );
    };
    changes( &diary_page::mission_active,
             by_mission,
             _( "Active mission: " ), _( "Active missions: " ),
             _( "New mission: " ), _( "New missions: " )
           );
    changes( &diary_page::mission_completed,
             by_mission,
             _( "Completed mission: " ), _( "Completed missions: " ),
             _( "New completed mission: " ), _( "New completed missions: " )
           );
    changes( &diary_page::mission_failed,
             by_mission,
             _( "Failed mission: " ), _( "Failed missions: " ),
             _( "New failed mission: " ), _( "New failed missions: " )
           );
}

static diary_entry_opt bionic_change( const bionic_id &elem, diary_page *const prevpage )
{
    if( !prevpage ||
        std::find( prevpage->bionics.begin(), prevpage->bionics.end(),
                   elem ) != prevpage->bionics.end() ) {
        const bionic_data &b = elem.obj();
        return { { b.name.translated(), b.description.translated() } };
    }
    return std::nullopt;
}

void diary::bionic_changes()
{
    changes( &diary_page::bionics, bionic_change, _( "New Bionic: " ), _( "New Bionics: " ) );
    changes( &diary_page::bionics,
             bionic_change,
             _( "Lost Bionic: " ), _( "Lost Bionics: " ),
             _( "Lost Bionic: " ), _( "Lost Bionics: " ),
             get_page_ptr( -1, false ), get_page_ptr()
           );
}

static diary_entry_opt mon_kill_change( const std::pair<const string_id<mtype>, int> &elem,
                                        diary_page *const prevpage )
{
    const int kills = elem.second;
    const int prevkills = prevpage ? prevpage->kills[ elem.first ] : 0;
    if( kills <= prevkills ) {
        return std::nullopt;
    }
    std::string symbol = "?";
    nc_color color = c_light_gray;
    std::string nname = elem.first.str();
    std::string desc;
    if( elem.first.is_valid() ) {
        const mtype &m = elem.first.obj();
        color = m.color;
        symbol = m.sym;
        nname = m.nname( kills );
        desc = m.get_description();
    }
    return { {
            string_format( "%4d ", kills - prevkills ) +
            colorize( symbol, color ) + " " +
            colorize( nname, c_light_gray ), desc
        } };
}

void diary::mon_kill_changes()
{
    changes( &diary_page::kills, mon_kill_change, _( "Kill: " ), _( "Kills: " ) );
}

static diary_entry_opt npc_kill_change( const std::string &npc_name, diary_page *const prevpage )
{
    if( !prevpage || ( std::find( prevpage->npc_kills.begin(), prevpage->npc_kills.end(),
                                  npc_name ) == prevpage->npc_kills.end() ) ) {
        return { { "   1 " + colorize( "@ " + npc_name, c_magenta ), "" } };
    }
    return std::nullopt;
}

void diary::npc_kill_changes()
{
    changes( &diary_page::npc_kills, npc_kill_change, _( "NPC killed: " ), _( "NPCs killed: " ) );
}

static diary_entry_opt skill_change( const std::pair<const skill_id, int> &elem,
                                     diary_page *const prevpage )
{
    const int prevlvl = prevpage ? prevpage->skillsL[ elem.first ] : 0;
    if( elem.second > prevlvl ) {
        const Skill &s = elem.first.obj();
        return { {
                prevpage ?
                string_format( _( "<color_light_blue>%s: %d -> %d</color>" ), s.name(),
                               prevpage->skillsL[ elem.first ], elem.second ) :
                string_format( "<color_light_blue>%s: %d</color>", s.name(), elem.second ),
                s.description()
            } };
    }
    return std::nullopt;
}

void diary::skill_changes()
{
    changes( &diary_page::skillsL, skill_change, _( "Skills: " ), _( "Skills: " ) );
}

static diary_entry_opt trait_change( const trait_and_var &elem, diary_page *const prevpage )
{
    if( !prevpage ||
        std::find( prevpage->traits.begin(), prevpage->traits.end(), elem ) == prevpage->traits.end() ) {
        return { { colorize( elem.name(), elem.trait->get_display_color() ), elem.desc() } };
    }
    return std::nullopt;
}

void diary::trait_changes()
{
    changes( &diary_page::traits,
             trait_change,
             _( "Mutation: " ), _( "Mutations: " ),
             _( "Gained mutation: " ), _( "Gained mutations: " )
           );
    changes( &diary_page::traits,
             trait_change,
             _( "Lost mutation: " ), _( "Lost mutation: " ),
             _( "Lost mutation: " ), _( "Lost mutations: " ),
             get_page_ptr( -1, false ), get_page_ptr()
           );
}

static const std::array<std::tuple<translation, translation, int diary_page::*>, 4> diary_stats
= { {
        { to_translation( "Strength: %d" ),     to_translation( "Strength: %d -> %d" ),     &diary_page::strength },
        { to_translation( "Dexterity: %d" ),    to_translation( "Dexterity: %d -> %d" ),    &diary_page::dexterity },
        { to_translation( "Intelligence: %d" ), to_translation( "Intelligence: %d -> %d" ), &diary_page::intelligence },
        { to_translation( "Perception: %d" ),   to_translation( "Perception: %d -> %d" ),   &diary_page::perception }
    }
};

void diary::stat_changes()
{
    const diary_page *const currpage = get_page_ptr();
    const diary_page *const prevpage = get_page_ptr( -1, false );
    if( currpage == nullptr ) {
        return;
    }
    bool flag = true;
    for( const auto &stat : diary_stats ) {
        if( flag ) {
            add_to_change_list( _( "Stats: " ) );
            flag = false;
        }
        const int prev = prevpage ? prevpage->*std::get<2>( stat ) : -1;
        const int curr = currpage->*std::get<2>( stat );
        if( !prevpage || prev == curr ) {
            add_to_change_list( string_format( std::get<0>( stat ).translated(), curr ) );
        } else {
            add_to_change_list( string_format( std::get<1>( stat ).translated(), prev, curr ) );
        }
    }
    if( !flag ) {
        add_to_change_list( " " );
    }
}

static diary_entry_opt prof_change( const proficiency_id &elem, diary_page *const prevpage )
{
    if( !prevpage ||
        std::find( prevpage->known_profs.begin(), prevpage->known_profs.end(),
                   elem ) == prevpage->known_profs.end() ) {
        const proficiency &p = elem.obj();
        return { { p.name(), p.description() } };
    }
    return std::nullopt;
}


void diary::prof_changes()
{
    changes( &diary_page::known_profs,
             prof_change,
             _( "Proficiency: " ), _( "Proficiencies: " ),
             _( "Gained proficiency: " ), _( "Gained proficiencies: " )
           );
}

const std::vector<std::string> &diary::get_change_list()
{
    if( !change_list.empty() || pages.empty() ) {
        return change_list;
    }
    if( get_page_ptr()->is_summary() ) {
        open_summary_page();
    } else {
        stat_changes();
        skill_changes();
        prof_changes();
        trait_changes();
        bionic_changes();
        spell_changes();
        mission_changes();
        mon_kill_changes();
        npc_kill_changes();
    }
    while( !change_list.empty() && change_list.back() == " " ) {
        // usually one, possibly more or none, changes functions will append a trailing blank line.
        change_list.pop_back();
    }
    return change_list;
}

std::map<int, std::string> &diary::get_desc_map()
{
    if( desc_map.empty() ) {
        get_change_list();
    }
    return desc_map;
}

std::string diary::get_page_text()
{

    if( !pages.empty() ) {
        return get_page_ptr()->m_text;
    }
    return "";
}

std::string diary::get_desc_or_page_text( int desc )
{
    if( get_page_ptr()->is_summary() ) {
        return get_desc_map()[desc];
    }
    return get_page_text();
}

std::string diary::get_head_text( bool is_summary )
{

    if( !pages.empty() ) {
        const ccb::sim::WorldRuntime *const wr = resolve_world();
        const diary_page *prevpageptr = get_page_ptr( -1, false );
        const diary_page *currpageptr = get_page_ptr();
        const time_point prev_turn = ( prevpageptr != nullptr ) ? prevpageptr->turn :
                                     calendar::start_of_game_for( wr );
        const time_duration turn_diff = currpageptr->turn - prev_turn;
        std::string time_diff_text;
        if( prevpageptr ) {
            time_diff_text = get_diary_time_since_str( turn_diff, currpageptr->time_acc );
        }
        if( is_summary ) {
            //~ Head text of diary summary page
            //~ %1$d is the number of entries in total
            return string_format( _( "Summary: %1$d entries" ), pages.size() - 1 );
        } else if( time_diff_text.empty() ) {
            //~ Head text of first diary entry
            //~ %1$d is the current entry number, %2$d is the number of entries in total
            //~ %3$s is the time point when the current entry was created
            return string_format( _( "Entry: %1$d/%2$d, %3$s" ),
                                  opened_page, pages.size() - 1,
                                  get_diary_time_str( wr, currpageptr->turn, currpageptr->time_acc ) );
        } else {
            //~ Head text of second and later diary entries
            //~ %1$d is the current entry number, %2$d is the number of entries in total
            //~ %3$s is the time point when the current entry was created
            //~ %4$s is time relative to the previous entry
            return string_format( _( "Entry: %1$d/%2$d, %3$s, %4$s" ),
                                  opened_page, pages.size() - 1,
                                  get_diary_time_str( wr, currpageptr->turn, currpageptr->time_acc ),
                                  time_diff_text );
        }
    }
    return "";
}

void diary::export_death_entry( ccb::sim::WorldRuntime *const world )
{
    if( world != nullptr ) {
        bind_world( world );
    }
    export_to_txt( world, true );
}

void diary::add_summary_page()
{
    std::unique_ptr<diary_page> summary( new diary_page_summary() );
    summary->turn = calendar::start_of_cataclysm_for( resolve_world() );
    summary->time_acc = time_accuracy::FULL;
    diary::pages.push_back( std::move( summary ) );
}

diary::diary( ccb::sim::WorldRuntime *const world )
    : world_( world )
{
    if( world != nullptr ) {
        owner = world->u().identity().name;
    }
    add_summary_page();
}

void diary::bind_world( ccb::sim::WorldRuntime *const world )
{
    world_.bind( world );
    if( owner.empty() && world != nullptr ) {
        owner = world->u().identity().name;
    }
}

void diary::set_page_text( std::string text )
{
    get_page_ptr()->m_text = std::move( text );
}

time_accuracy diary::time_acc() const
{
    const ccb::sim::WorldRuntime *const wr = resolve_world();
    if( wr == nullptr ) {
        return time_accuracy::NONE;
    }
    const Character *const u = &wr->u();
    return ccb::domains::character::has_watch( *u ) ? time_accuracy::FULL : is_creature_outside(
               *u ) ? time_accuracy::PARTIAL :
           time_accuracy::NONE;
}

void diary::new_page()
{
    const ccb::sim::WorldRuntime *const wr = resolve_world();
    if( wr == nullptr ) {
        return;
    }
    std::unique_ptr<diary_page> page = std::make_unique<diary_page>();
    page -> m_text = std::string();
    Character *u = &wr->u();
    page -> turn = calendar::now( u->world() );
    page -> kills = ccb::domains::character::get_kill_statistics( *u ).monster_kills();
    page -> npc_kills = ccb::domains::character::get_kill_statistics( *u ).character_kills();
    page -> time_acc = time_acc();
    page -> mission_completed = mission::to_uid_vector( wr,
                                ccb::domains::character::get_completed_missions( *u ) );
    page -> mission_active = mission::to_uid_vector( wr, u->get_active_missions() );
    page -> mission_failed = mission::to_uid_vector( wr,
                             ccb::domains::character::get_failed_missions( *u ) );
    page -> male = u->get_gender();
    page->strength = u->get_str_base();
    page->dexterity = u->get_dex_base();
    page->intelligence = u->get_int_base();
    page->perception = u->get_per_base();
    page->traits = ccb::domains::character::get_mutations_variants( *u,  false );
    std::sort( page->traits.begin(), page->traits.end(), trait_var_display_sort );
    const auto spells = u->progression().magic->get_spells();
    for( const spell *spell : spells ) {
        const spell_id &id = spell->id();
        const int lvl = spell->get_level( u->world() );
        page-> known_spells[id] = lvl;
    }
    page-> bionics = ccb::domains::character::get_bionics( *( u ) );
    for( Skill &elem : Skill::skills ) {
        int level = u->get_skill_level_object( elem.ident() ).level();
        page->skillsL.insert( { elem.ident(), level } );
    }
    page -> known_profs = u->progression()._proficiencies->known_profs();
    std::sort( page->known_profs.begin(), page->known_profs.end() );
    page -> learning_profs = u->progression()._proficiencies->learning_profs();
    std::sort( page->learning_profs.begin(), page->learning_profs.end() );
    page->max_power_level = u->get_max_power_level();
    diary::pages.push_back( std::move( page ) );
}

void diary::delete_page()
{
    if( opened_page > 0 && opened_page < static_cast<int>( pages.size() ) ) {
        pages.erase( pages.begin() + opened_page );
        set_opened_page( opened_page - 1 );
    }
}

void diary::export_to_txt( const ccb::sim::WorldRuntime *const world, const bool lastexport )
{
    const ccb::sim::WorldRuntime *const wr = resolve_world( world );
    if( !lastexport && wr == nullptr ) {
        return;
    }
    std::ofstream myfile;
    cata_path path = lastexport ? PATH_INFO::memorialdir_path() :
                     PATH_INFO::world_base_save_path( wr );
    path = path / ( owner + "s_diary.txt" );
    myfile.open( path.get_unrelative_path() );

    for( int i = 0; i < static_cast<int>( pages.size() ); i++ ) {
        set_opened_page( i );
        const diary_page page = *get_page_ptr();
        myfile << get_head_text( page.is_summary() ) + "\n\n";
        for( const std::string &str : this->get_change_list() ) {
            myfile << remove_color_tags( str ) + "\n";
        }
        std::vector<std::string> folded_text = foldstring( page.m_text, 50 );
        for( const std::string &line : folded_text ) {
            myfile << line + "\n";
        }
        myfile <<  "\n\n\n";
    }
    myfile.close();
}

bool diary::store( const ccb::sim::WorldRuntime *const world ) const
{
    const ccb::sim::WorldRuntime *const wr = resolve_world( world );
    if( wr == nullptr ) {
        return false;
    }
    std::string name = base64_encode( ccb::domains::character::get_save_id( wr->u() ) + "_diary" );
    cata_path path = PATH_INFO::world_base_save_path( wr ) / ( name + ".json" );
    const bool iswriten = write_to_file( path, [&]( std::ostream & fout ) {
        serialize( fout );
    }, _( "diary data" ) );
    return iswriten;
}

void diary::serialize( std::ostream &fout ) const
{
    JsonOut jsout( fout, true );
    jsout.start_object();
    serialize( jsout );
    jsout.end_object();
}

void diary::serialize( JsonOut &jsout ) const
{
    jsout.member( "owner", owner );
    jsout.member( "pages" );
    jsout.start_array();
    for( const std::unique_ptr<diary_page> &n : pages ) {
        if( n->is_summary() ) {
            continue;
        }
        jsout.start_object();
        jsout.member( "text", n->m_text );
        jsout.member( "turn", n->turn );
        jsout.member( "time_accuracy", n->time_acc );
        jsout.member( "completed", n->mission_completed );
        jsout.member( "active", n->mission_active );
        // TODO: migrate "faild" to "failed"?
        jsout.member( "faild", n->mission_failed );
        jsout.member( "kills", n->kills );
        jsout.member( "npc_kills", n->npc_kills );
        jsout.member( "male", n->male );
        jsout.member( "str", n->strength );
        jsout.member( "dex", n->dexterity );
        jsout.member( "int", n->intelligence );
        jsout.member( "per", n->perception );
        jsout.member( "traits", n->traits );
        jsout.member( "bionics", n->bionics );
        jsout.member( "spells", n->known_spells );
        jsout.member( "skillsL", n->skillsL );
        jsout.member( "known_profs", n->known_profs );
        jsout.member( "learning_profs", n->learning_profs );
        jsout.member( "max_power_level", n->max_power_level );
        jsout.end_object();
    }
    jsout.end_array();
}

void diary::load( ccb::sim::WorldRuntime *const world )
{
    if( world != nullptr ) {
        bind_world( world );
    }
    const ccb::sim::WorldRuntime *const wr = resolve_world( world );
    if( wr == nullptr ) {
        return;
    }
    std::string name = base64_encode( ccb::domains::character::get_save_id( wr->u() ) + "_diary" );
    cata_path path = PATH_INFO::world_base_save_path( wr ) / ( name + ".json" );
    if( file_exist( path ) ) {
        read_from_file_json( path, [&]( const JsonValue & jv ) {
            deserialize( jv );
        } );
    }
}

void diary::deserialize( const JsonValue &jsin )
{
    try {
        JsonObject data = jsin.get_object();

        data.read( "owner", owner );
        pages.clear();
        add_summary_page();
        for( JsonObject elem : data.get_array( "pages" ) ) {
            std::unique_ptr<diary_page> page = std::make_unique<diary_page>();
            page->m_text = elem.get_string( "text" );
            elem.read( "turn", page->turn );
            elem.read( "time_accuracy", page->time_acc );
            elem.read( "active", page->mission_active );
            elem.read( "completed", page->mission_completed );
            // TODO: migrate "faild" to "failed"?
            elem.read( "faild", page->mission_failed );
            elem.read( "kills", page->kills );
            elem.read( "npc_kills", page->npc_kills );
            elem.read( "male", page->male );
            elem.read( "str", page->strength );
            elem.read( "dex", page->dexterity );
            elem.read( "int", page->intelligence );
            elem.read( "per", page->perception );
            elem.read( "traits", page->traits );
            elem.read( "bionics", page->bionics );
            elem.read( "spells", page->known_spells );
            elem.read( "skillsL", page->skillsL );
            elem.read( "known_profs", page->known_profs );
            elem.read( "learning_profs", page->learning_profs );
            elem.read( "max_power_level", page->max_power_level );
            diary::pages.push_back( std::move( page ) );
        }
    } catch( const JsonError &e ) {

    }
}
