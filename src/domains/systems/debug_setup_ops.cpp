#include "debug_menu.h"

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <istream>
#include <locale>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <system_error>
#include <thread>
#include <unordered_set>
#include <utility>
#include <vector>

#include "avatar.h"
#include "coordinate_conversions.h"
#include "coordinates.h"
#include "cuboid_rectangle.h"
#include "debug.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"
#include "enums.h"
#include "filesystem.h"
#include "game.h"
#include "sim/world/world_runtime.h"
#include "item.h"
#include "map_iterator.h"
#include "messages.h"
#include "omdata.h"
#include "overmap.h"
#include "overmapbuffer.h"
#include "path_info.h"
#include "pimpl.h"
#include "point.h"
#include "proficiency.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/session/viewport_presentation_port.h"
#include "sim/world/world_runtime.h"
#include "skill.h"
#include "string_formatter.h"
#include "tgz_archiver.h"
#include "translations.h"
#include "type_id.h"
#include "worldfactory.h"
#include "zzip.h"
#include "zzip_stack.h"

namespace
{

const itype_id itype_debug_backpack( "debug_backpack" );
const trait_id trait_DEBUG_BIONICS( "DEBUG_BIONICS" );
const trait_id trait_DEBUG_CLAIRVOYANCE( "DEBUG_CLAIRVOYANCE" );
const trait_id trait_DEBUG_CLOAK( "DEBUG_CLOAK" );
const trait_id trait_DEBUG_HS( "DEBUG_HS" );
const trait_id trait_DEBUG_LIGHT( "DEBUG_LIGHT" );
const trait_id trait_DEBUG_LS( "DEBUG_LS" );
const trait_id trait_DEBUG_MANA( "DEBUG_MANA" );
const trait_id trait_DEBUG_MIND_CONTROL( "DEBUG_MIND_CONTROL" );
const trait_id trait_DEBUG_NODMG( "DEBUG_NODMG" );
const trait_id trait_DEBUG_NOTEMP( "DEBUG_NOTEMP" );
const trait_id trait_DEBUG_SPEED( "DEBUG_SPEED" );
const trait_id trait_DEBUG_STAMINA( "DEBUG_STAMINA" );

struct fake_tripoint { // NOLINT(cata-xy)
    int x = 0, y = 0, z = 0;

    static const fake_tripoint invalid;
};

struct OM_point { // NOLINT(cata-xy)
    int x = 0, y = 0;

    static const OM_point invalid;
};

const fake_tripoint fake_tripoint::invalid{ tripoint::invalid.x, tripoint::invalid.y, tripoint::invalid.z };
const OM_point OM_point::invalid{ point::invalid.x, point::invalid.y };

std::istream &operator>>( std::istream &is, fake_tripoint &pos )
{
    char c = 0;
    static_cast<void>( is >> pos.x && is.get( c ) && c == '.' && is >> pos.y && is.get( c ) &&
                       c == '.' && is >> pos.z );
    return is;
}

std::istream &operator>>( std::istream &is, OM_point &pos )
{
    char c = 0;
    static_cast<void>( is >> pos.x && is.get( c ) && c == '.' && is >> pos.y );
    return is;
}

template<typename T>
T _from_fs_string( std::string const &s )
{
    std::istringstream is( s );
    is.imbue( std::locale::classic() );
    T result;
    is >> result;
    if( !is || !is.eof() ) {
        debugmsg( "Invalid map/OM coordinate %s", s );
        return T::invalid;
    }
    return result;
}

tripoint _from_map_string( std::string const &s )
{
    fake_tripoint const ft = _from_fs_string<fake_tripoint>( s );
    return { ft.x, ft.y, ft.z };
}

tripoint _from_OM_string( std::string const &s )
{
    OM_point const om = _from_fs_string<OM_point>( s );
    return { om.x, om.y, 0 };
}

using rdi_t = std::filesystem::recursive_directory_iterator;
using f_validate_t = std::function<bool( std::filesystem::path const &dep, rdi_t &iter )>;

bool _add_dir( tgz_archiver &tgz, std::filesystem::path const &root,
               f_validate_t const &validate = {} )
{
    std::filesystem::path const cnc = root.has_root_path() ? std::filesystem::canonical( root ) : root;
    std::filesystem::path const parent_cnc = cnc.parent_path();

    for( auto iter = rdi_t( cnc ); iter != rdi_t(); ++iter ) {
        std::filesystem::path const dep = iter->path().lexically_relative( parent_cnc );

        if( validate && !validate( dep, iter ) ) {
            continue;
        }

        if( !tgz.add_file( *iter, dep ) ) {
            ccb::sim::prompts::notify_gameplay_popup(
                "debug_menu::write_min_archive", _( "Failed to create minimized archive" ) );
            return false;
        }
    }

    return true;
}

bool _trim_mapbuffer( std::filesystem::path const &dep, rdi_t &iter,
                      tripoint_range<tripoint> const &segs,
                      tripoint_range<tripoint> const &regs )
{
    if( dep.parent_path().extension() == std::filesystem::u8path( ".mm1" ) ) {
        if( dep.has_extension() && dep.extension() == zzip_suffix ) { // NOLINT(cata-u8-path)
            return false;
        }
        if( !regs.is_point_inside( tripoint{ _from_map_string( dep.stem().string() ).xy(), 0 } ) ) {
            return false;
        }
        return true;
    }
    if( dep.parent_path().filename() == std::filesystem::u8path( "maps" ) ) {
        const std::filesystem::path map_folder = dep.filename();
        std::string map_coords;
        if( map_folder.extension().string() == zzip_suffix ) {
            map_coords = map_folder.stem().string();
        } else {
            map_coords = map_folder.filename().string();
        }
        if( !segs.is_point_inside( tripoint{ _from_map_string( map_coords ).xy(), 0 } ) ) {
            iter.disable_recursion_pending();
            return false;
        }
    }
    return true;
}

bool _trim_overmapbuffer( std::filesystem::path const &dep, tripoint_range<tripoint> const &oms )
{
    std::string const fname = dep.extension() == zzip_suffix ? // NOLINT(cata-u8-path)
                              dep.filename().replace_extension( "" ).generic_u8string() : // NOLINT(cata-u8-path)
                              dep.filename().generic_u8string();

    std::string::size_type const seenpos = fname.find( ".seen." );
    if( seenpos != std::string::npos ) {
        return oms.is_point_inside( _from_OM_string( fname.substr( seenpos + 6 ) ) );
    }

    return fname.size() < 4 || fname[0] != 'o' || fname[1] != '.' ||
           oms.is_point_inside( _from_OM_string( fname.substr( 2 ) ) );
}

bool _discard_temporary( std::filesystem::path const &dep )
{
    return !dep.has_extension() || dep.extension() != std::filesystem::u8path( ".temp" );
}

void write_min_archive( const ccb::sim::WorldRuntime *const rt )
{
    if( rt == nullptr || rt->primary_avatar() == nullptr ) {
        return;
    }
    const avatar &u = *rt->primary_avatar();
    tripoint_abs_seg const seg = project_to<coords::seg>( u.pos_abs() );
    tripoint_range<tripoint> const segs = points_in_radius( tripoint{ seg.xy().raw(), 0 }, 1 );
    point sm = project_to<coords::sm>( u.pos_abs() ).raw().xy();
    point const reg = sm_to_mmr_remain( sm.x, sm.y );
    tripoint_range<tripoint> const regs = points_in_radius( tripoint{ reg, 0 }, 1 );
    tripoint_abs_om const om = project_to<coords::om>( u.pos_abs() );
    tripoint_range<tripoint> const oms = points_in_radius( tripoint{ om.raw().xy(), 0 }, 1 );

    std::filesystem::path const save_root( PATH_INFO::world_base_save_path( rt ) );
    std::string const ofile = save_root.string() + "-trimmed.tar.gz";

    tgz_archiver tgz( ofile );

    f_validate_t const mb_validate = [&segs, &regs, &oms]( std::filesystem::path const & dep,
    rdi_t & iter ) {
        return _discard_temporary( dep ) && _trim_mapbuffer( dep, iter, segs, regs ) &&
               _trim_overmapbuffer( dep, oms );
    };

    if( !_add_dir( tgz, save_root, mb_validate ) ||
        !_add_dir( tgz, std::filesystem::path( PATH_INFO::config_dir_path() ) ) ) {
        return;
    }

    std::filesystem::path mmr_dict = ( PATH_INFO::world_base_save_path( rt ) /
                                       "mmr.dict" ).get_unrelative_path();
    if( file_exist( mmr_dict ) ) {
        for( const std::filesystem::directory_entry &entry : std::filesystem::directory_iterator(
                 PATH_INFO::world_base_save_path( rt ).get_unrelative_path() ) ) {
            const std::filesystem::path entry_filename = entry.path().filename();
            if( entry_filename.extension() == ".mm1" ) { // NOLINT(cata-u8-path)
                std::shared_ptr<zzip_stack> mmr_stack = zzip_stack::load( ( PATH_INFO::world_base_save_path(
                            rt ) /
                        entry_filename ).get_unrelative_path(), mmr_dict );
                std::vector<std::filesystem::path> trimmed_mmr_entries;
                for( const std::filesystem::path &mmr_entry : mmr_stack->get_entries() ) {
                    if( regs.is_point_inside( tripoint{ _from_map_string( mmr_entry.stem().string() ).xy(), 0 } ) ) {
                        trimmed_mmr_entries.push_back( mmr_entry );
                    }
                }
                const std::filesystem::path min_mmr_save_rel = ( std::filesystem::path{ entry_filename } / // NOLINT(cata-u8-path)
                        entry_filename ).concat( ".cold" + std::string( zzip_suffix ) ); // NOLINT(cata-u8-path)
                const std::filesystem::path min_mmr_temp_zzip_path = ( PATH_INFO::world_base_save_path( rt ) /
                        min_mmr_save_rel +
                        ".temp" ).get_unrelative_path();
                {
                    std::optional<zzip> min_mmr_temp_zzip = zzip::load( min_mmr_temp_zzip_path, mmr_dict );
                    if( !min_mmr_temp_zzip ||
                        !mmr_stack->copy_files_to( trimmed_mmr_entries, *min_mmr_temp_zzip ) ) {
                        ccb::sim::prompts::notify_gameplay_popup(
                            "debug_menu::write_min_archive", _( "Failed to create minimized archive" ) );
                        return;
                    }
                }
                if( !tgz.add_file( min_mmr_temp_zzip_path, save_root.filename() / min_mmr_save_rel ) ) {
                    ccb::sim::prompts::notify_gameplay_popup(
                        "debug_menu::write_min_archive", _( "Failed to create minimized archive" ) );
                    return;
                }
                size_t attempts = 0;
                do {
                    std::error_code ec;
                    std::filesystem::remove( min_mmr_temp_zzip_path, ec );
                    if( !ec ) {
                        break;
                    }
                    std::this_thread::sleep_for( std::chrono::milliseconds( 200 ) );
                } while( ++attempts < 3 );
            }
        }
    }
    tgz.finalize();
    ccb::sim::prompts::notify_gameplay_popup(
        "debug_menu::write_min_archive",
        string_format( _( "Minimized archive saved to %s" ), ofile ) );
}

std::string first_word( const std::string &str )
{
    const size_t space_pos = str.find( ' ' );
    if( space_pos == std::string::npos || space_pos == 0 ) {
        return str;
    }
    return str.substr( 0, space_pos );
}

} // namespace

namespace debug_menu
{

const std::vector<trait_id> &get_setup_traits()
{
    static const std::vector<trait_id> setup_traits{
        trait_DEBUG_BIONICS, trait_DEBUG_CLAIRVOYANCE, trait_DEBUG_CLOAK,
        trait_DEBUG_HS, trait_DEBUG_LIGHT, trait_DEBUG_LS, trait_DEBUG_MANA,
        trait_DEBUG_MIND_CONTROL, trait_DEBUG_NODMG, trait_DEBUG_NOTEMP,
        trait_DEBUG_STAMINA, trait_DEBUG_SPEED
    };
    return setup_traits;
}

namespace
{
namespace ops
{

bool is_debug_character( const ccb::sim::WorldRuntime *const rt )
{
    static const std::unordered_set<std::string> debug_names = {
        "Debug", "Test", "Sandbox", "Staging", "QA", "UAT"
    };
    WORLD *cur = rt != nullptr ? rt->current_world() : nullptr;
    const Character *const u = rt != nullptr ? rt->primary_avatar() : nullptr;
    return ( u != nullptr && debug_names.count( first_word( u->identity().name ) ) ) ||
           ( cur != nullptr && debug_names.count( first_word( cur->world_name ) ) );
}

void map_reveal( ccb::sim::WorldRuntime *const rt, int reveal_level_int,
                 const std::optional<tripoint_abs_omt> &p = std::nullopt )
{
    if( rt == nullptr ) {
        return;
    }
    if( p && rt->overmaps() == nullptr ) {
        return;
    }
    const om_vision_level reveal_level = static_cast<om_vision_level>( reveal_level_int );
    overmap &om = !p ? ccb::domains::game::get_cur_om( *rt ) :
                  rt->overmaps()->get( project_to<coords::om>( *p ).xy() );
    for( int i = 0; i < OMAPX; i++ ) {
        for( int j = 0; j < OMAPY; j++ ) {
            for( int k = -OVERMAP_DEPTH; k <= OVERMAP_HEIGHT; k++ ) {
                om.set_seen( { i, j, k }, reveal_level, true );
            }
        }
    }
    ccb::sim::messages::push( om.world(),  m_good,
                              !p ? _( "Current overmap revealed." ) : _( "Overmap revealed." ) );
}

} // namespace ops
} // namespace

bool is_debug_character( const ccb::sim::WorldRuntime *const rt )
{
    return ops::is_debug_character( rt );
}

bool is_debug_character()
{
    // WAVE2-CROSS-SHARD: game_world_gen.cpp:442 + legacy_frontends/debug_menu.cpp
    return is_debug_character( g != nullptr ? &g->runtime() : nullptr );
}

void map_reveal( ccb::sim::WorldRuntime *const rt, int reveal_level_int,
                 const std::optional<tripoint_abs_omt> &p )
{
    ops::map_reveal( rt, reveal_level_int, p );
}

void map_reveal( int reveal_level_int, const std::optional<tripoint_abs_omt> &p )
{
    // STEP3-LEGACY-WRAPPER (LF-ONLY): legacy_frontends/debug_menu.cpp map_reveal lacks WorldRuntime*
    map_reveal( g != nullptr ? &g->runtime() : nullptr, reveal_level_int, p );
}

void normalize_body( Character &u )
{
    for( const std::pair<const skill_id, SkillLevel> &pair : ccb::domains::character::get_all_skills( u ) ) {
        u.set_knowledge_level( pair.first, 0 );
        u.set_skill_level( pair.first, 0 );
    }
    ccb::domains::character::forget_all_recipes( u );
    u.progression()._proficiencies->clear();
    u.initialize( true );
    u.clear_effects();
    u.clear_morale();
    ccb::domains::character::clear_vitamins( u );
    u.set_all_parts_hp_to_max();
    u.set_sleepiness( 0 );
    ccb::domains::character::set_focus( u, 100 );
    u.set_hunger( 0 );
    u.set_pain( 0 );
    u.set_rad( 0 );
    u.set_sleep_deprivation( 0 );
    u.set_stamina( u.get_stamina_max() );
    u.set_stored_kcal( u.get_healthy_kcal() );
    u.set_thirst( 0 );
}

void show_game_report( const ccb::sim::WorldRuntime *const rt )
{
    const std::string report = game_info::game_report( rt );
    DebugLog( DL_ALL, DC_ALL ) << " GAME REPORT:\n" << report;
    std::string popup_msg = _( "Report written to debug.log" );
    if( ccb::sim::session::is_tileset_build_enabled() ) {
        if( ccb::sim::prompts::confirm_gameplay_yn(
                "debug_menu::game_report",
                _( "Copy game report to clipboard?" ) +
                std::string( "\n\n" ) +
                _( "If not copied to clipboard it will be displayed on screen as a message.  You will have to copy it down or record it manually." ) ) ) {
            ccb::sim::prompts::copy_text_to_clipboard( report );
            popup_msg += _( " and to the clipboard." );
        } else {
            popup_msg = report;
        }
    }
    ccb::sim::prompts::notify_gameplay_popup( "debug_menu::game_report", popup_msg );
}

void show_game_report()
{
    // STEP3-LEGACY-WRAPPER (LF-ONLY): legacy_frontends/debug_menu.cpp show_game_report lacks WorldRuntime*
    show_game_report( g != nullptr ? &g->runtime() : nullptr );
}

namespace
{
namespace ops
{

void export_save_archive_and_game_report( ccb::sim::WorldRuntime *const rt )
{
    if( rt != nullptr ) {
        ccb::domains::game::quicksave( *rt );
    }

    ccb::sim::prompts::ScopedGameplayStatusPopup status_popup;
    status_popup.update( _( "Writing archive, this may take a while." ) );
    ccb::sim::prompts::redraw_gameplay_ui();
    ccb::sim::session::refresh_display();

    write_min_archive( rt );
    show_game_report( rt );
}

void do_debug_quick_setup( ccb::sim::WorldRuntime *const rt )
{
    debug_mode = true;

    if( rt == nullptr || rt->primary_avatar() == nullptr ) {
        return;
    }
    Character &u = *rt->primary_avatar();
    normalize_body( u );
    ccb::domains::character::set_mutations( u, get_setup_traits() );
    u.remove_weapon();
    ccb::domains::character::clear_worn( u );
    item backpack( itype_debug_backpack );
    u.wear_item( backpack );
    for( const std::pair<const skill_id, SkillLevel> &pair : ccb::domains::character::get_all_skills( u ) ) {
        u.set_skill_level( pair.first, 10 );
    }
    ops::map_reveal( rt, static_cast<int>( om_vision_level::full ) );
}

} // namespace ops
} // namespace

void export_save_archive_and_game_report( ccb::sim::WorldRuntime *const rt )
{
    ops::export_save_archive_and_game_report( rt );
}

void export_save_archive_and_game_report()
{
    // STEP3-LEGACY-WRAPPER (LF-ONLY): legacy_frontends/debug_menu.cpp + action_toggles.cpp
    export_save_archive_and_game_report( g != nullptr ? &g->runtime() : nullptr );
}

void do_debug_quick_setup( ccb::sim::WorldRuntime *const rt )
{
    ops::do_debug_quick_setup( rt );
}

void do_debug_quick_setup()
{
    // WAVE2-CROSS-SHARD: game_world_gen.cpp:443 + legacy_frontends/debug_menu.cpp
    do_debug_quick_setup( g != nullptr ? &g->runtime() : nullptr );
}

} // namespace debug_menu
