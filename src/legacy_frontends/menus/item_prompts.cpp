#include "legacy_frontends/menus/item_prompts.h"

#include <cmath>
#include <imgui/imgui.h>
#include <string>
#include <vector>

#include "avatar.h"
#include "cata_utility.h"
#include "character.h"
#include "game_inventory.h"
#include "legacy_frontends/menus/game_inventory_ui.h"
#include "legacy_frontends/ui_prompt_hook.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/menus/input_popup.h"
#include "legacy_frontends/menus/inventory_ui.h"
#include "magic.h"
#include "legacy_frontends/menus/spellbook_callback.h"
#include "messages.h"
#include "output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/menus/popup.h"
#include "legacy_frontends/menus/string_input_popup.h"
#include "translations.h"
#include "type_id.h"
#include "legacy_frontends/menus/uilist.h"
#include "viewer.h"

namespace ccb::legacy_frontends::menus
{
namespace
{

std::vector<ccb::core::ui_prompt_option> to_hook_options(
    const std::vector<item_menu_option> &options )
{
    std::vector<ccb::core::ui_prompt_option> out;
    out.reserve( options.size() );
    for( size_t i = 0; i < options.size(); ++i ) {
        const item_menu_option &opt = options[i];
        std::string id = opt.id.empty() ? std::to_string( opt.retval ) : opt.id;
        out.push_back( { opt.retval, std::move( id ), opt.label, opt.enabled } );
    }
    return out;
}

} // namespace

bool confirm_item_yn( const char *const source, const std::string &msg )
{
    if( const std::optional<bool> ans = ccb::core::try_headless_confirm_yn( source, msg ) ) {
        return *ans;
    }
    return query_yn( "%s", msg );
}

bool confirm_actor_item_yn( const Character &actor, const char *const source,
                            const std::string &msg )
{
    return !actor.capabilities().requires_prompts || confirm_item_yn( source, msg );
}

bool confirm_actor_yn_or_decline( const Character &actor, const char *const source,
                                  const std::string &msg )
{
    return actor.capabilities().requires_prompts && confirm_item_yn( source, msg );
}

bool notify_item_popup_or_headless( const char *const source, const std::string &msg,
                                    const bool get_key )
{
    if( ccb::core::try_headless_notify_popup( source, msg ) ) {
        return true;
    }
    if( get_key ) {
        popup( msg, PF_GET_KEY );
    } else {
        popup( msg );
    }
    return false;
}

void notify_item_popup( const char *const source, const std::string &msg, const bool get_key )
{
    notify_item_popup_or_headless( source, msg, get_key );
}

int choose_item_menu( const char *const source, const std::string &title,
                      const std::vector<item_menu_option> &options,
                      const bool allow_cancel )
{
    item_menu_config cfg;
    cfg.title = title;
    cfg.allow_cancel = allow_cancel;
    return choose_item_menu( source, cfg, options );
}

int choose_item_menu( const char *const source, const item_menu_config &config,
                      const std::vector<item_menu_option> &options )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::vector<ccb::core::ui_prompt_option> hook_opts = to_hook_options( options );
        return ccb::core::try_headless_choose(
                   source, config.title, hook_opts, config.allow_cancel )
               .value_or( ITEM_PROMPT_CANCEL );
    }
    uilist menu;
    menu.title = config.title;
    menu.text = config.desc;
    menu.allow_cancel = config.allow_cancel;
    menu.desc_enabled = config.desc_enabled;
    menu.allow_disabled = config.allow_disabled;
    menu.hilight_disabled = config.hilight_disabled;
    for( const item_menu_option &opt : options ) {
        if( !opt.col2.empty() ) {
            const std::optional<input_event> k =
                opt.hotkey > 0 ? std::make_optional( input_event( opt.hotkey, input_event_t::keyboard_char ) )
                : std::nullopt;
            menu.addentry_col( opt.retval, opt.enabled, k, opt.label, opt.col2, opt.desc );
        } else if( config.desc_enabled || !opt.desc.empty() ) {
            menu.addentry_desc( opt.retval, opt.enabled, opt.hotkey, opt.label, opt.desc );
        } else {
            menu.addentry( opt.retval, opt.enabled, opt.hotkey, opt.label );
        }
        if( !opt.ctxt.empty() && !menu.entries.empty() ) {
            menu.entries.back().ctxt = opt.ctxt;
        }
    }
    if( config.initial_selected > 0 &&
        static_cast<size_t>( config.initial_selected ) < menu.entries.size() ) {
        menu.selected = config.initial_selected;
    }
    menu.query();
    return menu.ret;
}

int choose_item_label( const char *const source, const std::string &title,
                       const std::vector<std::string> &labels,
                       const bool allow_cancel )
{
    std::vector<item_menu_option> options;
    options.reserve( labels.size() );
    for( size_t i = 0; i < labels.size(); ++i ) {
        options.push_back( {
            static_cast<int>( i ), std::to_string( i ), labels[i], true, MENU_AUTOASSIGN, {}, {}
        } );
    }
    return choose_item_menu( source, title, options, allow_cancel );
}

int choose_item_at_points( const char *const source, const std::string &title,
                           const std::vector<std::string> &labels,
                           const std::vector<tripoint_bub_ms> &locations )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( labels.size() );
        for( size_t i = 0; i < labels.size(); ++i ) {
            options.push_back( { static_cast<int>( i ), std::to_string( i ), labels[i], true } );
        }
        return ccb::core::try_headless_choose( source, title, options, true )
               .value_or( ITEM_PROMPT_CANCEL );
    }
    uilist menu;
    menu.text = title;
    for( size_t i = 0; i < labels.size(); ++i ) {
        menu.addentry( static_cast<int>( i ), true, MENU_AUTOASSIGN, labels[i] );
    }
    pointmenu_cb callback( locations );
    menu.callback = &callback;
    menu.query();
    return menu.ret;
}

int choose_spellbook_spell( const char *const source, const std::string &title,
                            const std::vector<std::string> &spell_ids,
                            const std::vector<item_menu_option> &options )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::vector<ccb::core::ui_prompt_option> hook_opts = to_hook_options( options );
        return ccb::core::try_headless_choose( source, title, hook_opts, true )
               .value_or( ITEM_PROMPT_CANCEL );
    }
    spellbook_callback sp_cb;
    for( const std::string &sp_id_str : spell_ids ) {
        sp_cb.add_spell( spell_id( sp_id_str ) );
    }
    std::vector<uilist_entry> entries;
    entries.reserve( options.size() );
    for( const item_menu_option &opt : options ) {
        uilist_entry entry( opt.label );
        entry.ctxt = opt.ctxt;
        entry.enabled = opt.enabled;
        entries.emplace_back( std::move( entry ) );
    }
    uilist spellbook_uilist;
    spellbook_uilist.entries = std::move( entries );
    spellbook_uilist.desired_bounds = {
        -1.0, -1.0, 80 * ImGui::CalcTextSize( "X" ).x, 24 * ImGui::GetTextLineHeightWithSpacing()
    };
    spellbook_uilist.callback = &sp_cb;
    spellbook_uilist.title = title;
    spellbook_uilist.query();
    return spellbook_uilist.ret;
}

void browse_item_descriptions( const char *const menu_source, const char *const desc_source,
                               const std::string &title,
                               const std::vector<std::string> &labels,
                               const std::vector<std::string> &descriptions )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( labels.size() );
        for( size_t i = 0; i < labels.size(); ++i ) {
            options.push_back( { static_cast<int>( i ), std::to_string( i ), labels[i], true } );
        }
        if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                menu_source, title, options, true ) ) {
            if( *chosen >= 0 && static_cast<size_t>( *chosen ) < descriptions.size() ) {
                const std::string &desc = descriptions[*chosen];
                ccb::core::try_headless_notify_popup( desc_source, desc );
                add_msg( m_info, "%s", desc );
            }
        }
        return;
    }
    uilist pmenu;
    pmenu.text = title;
    for( size_t i = 0; i < labels.size(); ++i ) {
        pmenu.addentry( static_cast<int>( i ), true, -1, labels[i].c_str() );
    }
    while( true ) {
        pmenu.query();
        const int choice = pmenu.ret;
        if( choice < 0 || static_cast<size_t>( choice ) >= descriptions.size() ) {
            break;
        }
        popup( "%s", descriptions[choice].c_str() );
    }
}

std::optional<int> prompt_item_int( const char *const source, const std::string &title,
                                    const int width, const int default_val,
                                    const std::string &desc )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::optional<double> choice = ccb::core::try_headless_number_input(
                source, title, static_cast<double>( default_val ) );
        if( !choice ) {
            return std::nullopt;
        }
        return static_cast<int>( std::llround( *choice ) );
    }
    number_input_popup<int> popup_box( width, default_val, title );
    if( !desc.empty() ) {
        popup_box.set_description( desc );
    }
    const int val = popup_box.query();
    if( popup_box.cancelled() ) {
        return std::nullopt;
    }
    return val;
}

std::optional<int> prompt_item_query_int( const char *const source, const std::string &title,
        const bool force )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::optional<double> choice = ccb::core::try_headless_number_input(
                source, title, 0.0 );
        if( !choice ) {
            return std::nullopt;
        }
        return static_cast<int>( *choice );
    }
    int result = 0;
    if( !query_int( result, force, "%s", title ) ) {
        return std::nullopt;
    }
    return result;
}

std::optional<std::string> prompt_item_string( const char *const source, const std::string &title,
        const std::string &default_val, const int max_length,
        const std::string &desc, const std::string &identifier,
        const bool only_digits )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        return ccb::core::try_headless_text_input( source, title, default_val );
    }
    string_input_popup popup_box;
    popup_box.title( title ).text( default_val );
    if( max_length > 0 ) {
        popup_box.max_length( max_length );
    }
    if( !desc.empty() ) {
        popup_box.description( desc );
    }
    if( !identifier.empty() ) {
        popup_box.identifier( identifier );
    }
    if( only_digits ) {
        popup_box.only_digits( true );
    }
    const std::string result = popup_box.query_string();
    if( popup_box.canceled() ) {
        return std::nullopt;
    }
    return result;
}

std::optional<std::string> prompt_item_text_imgui( const char *const source, const int width,
        const std::string &default_val, const std::string &label,
        const std::string &desc, const std::string &identifier )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        return ccb::core::try_headless_text_input(
                   source, label.empty() ? desc : label, default_val );
    }
    string_input_popup_imgui popup_box( width, default_val );
    if( !label.empty() ) {
        popup_box.set_label( label );
    }
    if( !desc.empty() ) {
        popup_box.set_description( desc );
    }
    if( !identifier.empty() ) {
        popup_box.set_identifier( identifier );
    }
    const std::string result = popup_box.query();
    if( popup_box.cancelled() ) {
        return std::nullopt;
    }
    return result;
}

std::string prompt_yes_no_always_never( const char *const source, const std::string &msg,
                                        const bool force_capital_yn )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::vector<ccb::core::ui_prompt_option> options = {
            { 0, "YES", _( "Yes" ), true },
            { 1, "NO", _( "No" ), true },
            { 2, "ALWAYS", _( "Always" ), true },
            { 3, "NEVER", _( "Never" ), true }
        };
        const std::optional<int> chosen = ccb::core::try_headless_choose(
                                              source, msg, options, false );
        if( !chosen.has_value() || *chosen < 0 || *chosen == 1 ) {
            return "NO";
        }
        if( *chosen == 0 ) {
            return "YES";
        }
        if( *chosen == 2 ) {
            return "ALWAYS";
        }
        if( *chosen == 3 ) {
            return "NEVER";
        }
        return "NO";
    }
    const auto &allow_key = force_capital_yn ?
                            input_context::disallow_lower_case_or_non_modified_letters
                            : input_context::allow_all_keys;
    return query_popup()
           .preferred_keyboard_mode( keyboard_mode::keycode )
           .allow_cancel( false )
           .context( "YES_NO_ALWAYS_NEVER" )
           .message( "%s", force_capital_yn && !is_keycode_mode_supported()
                     ? msg + _( "  (Case sensitive)" )
                     : msg )
           .option( "YES", allow_key )
           .option( "NO", allow_key )
           .option( "ALWAYS", allow_key )
           .option( "NEVER", allow_key )
           .cursor( 1 )
           .query()
           .action;
}

std::string prompt_friends_me_cancel( const char *const source, const std::string &msg )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::vector<ccb::core::ui_prompt_option> options = {
            { 0, "FRIENDS", _( "Friends" ), true },
            { 1, "ME", _( "Me" ), true },
            { 2, "CANCEL", _( "Cancel" ), true },
        };
        const int chosen = ccb::core::try_headless_choose( source, msg, options, true ).value_or( 2 );
        if( chosen == 0 ) {
            return "FRIENDS";
        }
        if( chosen == 1 ) {
            return "ME";
        }
        return "CANCEL";
    }
    return query_popup()
           .context( "FRIENDS_ME_CANCEL" )
           .message( "%s", msg )
           .option( "FRIENDS" )
           .option( "ME" )
           .option( "CANCEL" )
           .query()
           .action;
}

struct scoped_item_banner::impl {
    std::optional<static_popup> popup_box;
};

scoped_item_banner::scoped_item_banner( const std::string &initial_msg ) :
    pimpl_( std::make_unique<impl>() )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        add_msg( m_info, "%s", initial_msg );
    } else {
        pimpl_->popup_box.emplace();
        pimpl_->popup_box->on_top( true );
        pimpl_->popup_box->message( "%s", initial_msg );
    }
}

scoped_item_banner::~scoped_item_banner() = default;

void scoped_item_banner::set_message( const std::string &msg )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        add_msg( m_info, "%s", msg );
    } else if( pimpl_ && pimpl_->popup_box ) {
        pimpl_->popup_box->message( "%s", msg );
    }
}

item_location prompt_item_pick_nearby(
    Character &who,
    const std::function<bool( const item_location & )> &filter,
    const std::string &title,
    const int radius )
{
    const inventory_filter_preset preset( filter );
    inventory_pick_selector selector( who, preset );
    selector.add_nearby_items( radius );
    selector.add_character_items( who );
    selector.set_title( title );
    return selector.empty() ? item_location() : selector.execute();
}

drop_locations prompt_item_multiselect_nearby(
    Character &who,
    const std::function<bool( const item_location & )> &filter,
    const std::function<std::vector<std::pair<std::string, std::string>>(
        const std::vector<std::pair<item_location, int>> & )> &make_stats,
    const std::string &column_title,
    const std::string &title,
    const std::string &hint,
    const char *const empty_hook_source,
    const std::string &empty_msg,
    const int radius )
{
    const inventory_filter_preset preset( filter );
    auto wrapped_stats = [&make_stats]( const std::vector<std::pair<item_location, int>> &locs ) {
        const std::vector<std::pair<std::string, std::string>> rows = make_stats( locs );
        inventory_selector::stats formatted{};
        for( size_t i = 0; i < rows.size() && i < formatted.size(); ++i ) {
            formatted[i] = { rows[i].first, rows[i].second };
        }
        return inventory_selector::convert_stats_to_header_stats( formatted );
    };
    inventory_multiselector inv_s( who, preset, column_title, wrapped_stats,
                                   /*allow_select_contained=*/true );
    inv_s.add_character_items( who );
    inv_s.add_nearby_items( radius );
    inv_s.set_title( title );
    inv_s.set_hint( hint );
    if( inv_s.empty() ) {
        if( notify_item_popup_or_headless( empty_hook_source, empty_msg, true ) ) {
            who.add_msg_if_player( m_info, empty_msg );
        }
        return {};
    }
    return inv_s.execute();
}

std::string format_item_stat_ratio( const int cur_value, const int max_value,
                                    const std::function<std::string( int )> &disp_func )
{
    return string_join( display_stat( "", cur_value, max_value, disp_func ), "" );
}

drop_locations prompt_haul_items(
    Character &who,
    const tripoint_bub_ms &pos,
    std::vector<item_location> &current_selection,
    const std::string &title,
    const std::string &hint )
{
    inventory_haul_selector selector( who );
    selector.add_map_items( pos );
    selector.apply_selection( current_selection );
    selector.set_title( title );
    selector.set_hint( hint );
    return selector.execute( true );
}

bool is_inventory_key_bound_for_avatar( const char ch )
{
    return inventory_selector( get_avatar() ).action_bound_to_key( ch ) != "ERROR";
}

} // namespace ccb::legacy_frontends::menus
