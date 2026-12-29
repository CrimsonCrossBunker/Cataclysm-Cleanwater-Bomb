#include "legacy_frontends/menus/uilist.h"

#include <cctype>
#include <algorithm>
#include <climits>
#include <cstdlib>
#include <iterator>
#include <memory>
#include <set>

#include "avatar.h"
#include "domains/systems/cached_options.h" // IWYU pragma: keep
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "legacy_frontends/ui_prompt_hook.h"
#include "game.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/systems/memory_fast.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/sdl/sdltiles.h"
#include "legacy_frontends/menus/input_popup.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "imgui/imgui.h"
#include "imgui/imgui_internal.h"

#if defined(__ANDROID__)
    #include "domains/systems/options.h"
    #include "legacy_frontends/menus/android_native_ui.h"
#endif

#if defined(TILES) && !defined(__ANDROID__)
    #include "legacy_frontends/sdl/sdl_wrappers.h"
#endif

uilist::size_scalar &uilist::size_scalar::operator=( auto_assign )
{
    fun = nullptr;
    return *this;
}

uilist::size_scalar &uilist::size_scalar::operator=( const int val )
{
    fun = [val]() -> int {
        return val;
    };
    return *this;
}

uilist::size_scalar &uilist::size_scalar::operator=( const std::function<int()> &fun )
{
    this->fun = fun;
    return *this;
}

uilist::pos_scalar &uilist::pos_scalar::operator=( auto_assign )
{
    fun = nullptr;
    return *this;
}

uilist::pos_scalar &uilist::pos_scalar::operator=( const int val )
{
    fun = [val]( int ) -> int {
        return val;
    };
    return *this;
}

uilist::pos_scalar &uilist::pos_scalar::operator=( const std::function<int( int )> &fun )
{
    this->fun = fun;
    return *this;
}

uilist::uilist()
{
    init();
}

uilist::uilist( const std::string &msg, const std::vector<uilist_entry> &opts )
{
    init();
    text = msg;
    entries = opts;
    query();
}

uilist::uilist( const std::string &msg, const std::vector<std::string> &opts )
{
    init();
    text = msg;
    for( const std::string &opt : opts ) {
        entries.emplace_back( opt );
    }
    query();
}

uilist::uilist( const std::string &msg, std::initializer_list<const char *const> opts )
{
    init();
    text = msg;
    for( const char *const opt : opts ) {
        entries.emplace_back( opt );
    }
    query();
}

uilist::~uilist() = default;

void uilist::color_error( const bool report )
{
    if( report ) {
        _color_error = report_color_error::yes;
    } else {
        _color_error = report_color_error::no;
    }
}

/*
 * Enables oneshot construction -> running -> exit
 */
uilist::operator int() const
{
    return ret;
}

/**
 * Sane defaults on initialization
 */
void uilist::init()
{
    cata_assert( !test_mode ||
                 ccb::core::has_active_ui_prompt_hook() ); // uilist should not be used in tests where there's no place for it
    desired_bounds = std::nullopt;
    calculated_bounds = { -1.f, -1.f, -1.f, -1.f };
    calculated_menu_size = { 0.0, 0.0 };
    calculated_hotkey_width = 0.0;
    calculated_label_width = 0.0;
    calculated_secondary_width = 0.0;
    extra_space_left = 0.0;
    extra_space_right = 0.0;
    ret = UILIST_WAIT_INPUT;
    text.clear();          // header text, after (maybe) folding, populates:
    title.clear();         // Makes use of the top border, no folding, sets min width if w_width is auto
    ret_evt = input_event(); // last input event
    keymap.clear();        // keymap[input_event] == index, for entries[index]
    selected = 0;          // current highlight, for entries[index]
    previewing = 0;           // current mouse highlight, for entries[index]
    entries.clear();       // uilist_entry(int returnval, bool enabled, int keycode, std::string text, ... TODO: submenu stuff)
    started = false;       // set to true when width and key calculations are done, and window is generated.
    desc_enabled = false;  // don't show option description by default
    footer_text.clear();   // takes precedence over per-entry descriptions.
    border_color = c_magenta; // border color
    text_color = c_light_gray;  // text color
    title_color = c_green;  // title color
    hilight_color = h_white; // highlight for up/down selection bar
    hotkey_color = c_light_green; // hotkey text to the right of menu entry's text
    disabled_color = c_dark_gray; // disabled menu entry
    allow_disabled = false;  // disallow selecting disabled options
    allow_anykey = false;    // do not return on unbound keys
    allow_cancel = true;     // allow canceling with "UILIST.QUIT" action
    allow_confirm = true;     // allow confirming with confirm action
    allow_additional = false; // do not return on unhandled additional actions
    hilight_disabled =
        false; // if false, hitting 'down' onto a disabled entry will advance downward to the first enabled entry
    vshift = 0;              // scrolling menu offset
    vmax = 0;                // max entries area rows
    callback = nullptr;         // * uilist_callback
    filter.clear();          // filter string. If "", show everything
    fentries.clear();        // fentries is the actual display after filtering, and maps displayed entry number to actual entry number
    fselected = 0;           // selected = fentries[fselected]
    filtering = true;        // enable list display filtering via '/' or '.'
    filtering_nocase = true; // ignore case when filtering
    max_entry_len = 0;
    max_column_len = 0;      // for calculating space for second column

    categories.clear();
    switch_to_category = current_category = 0;

    input_category = "UILIST";
#if defined(__ANDROID__)
    hud_scene_id.clear();
    hud_scene_title.clear();
#endif
    additional_actions.clear();
}

input_context uilist::create_main_input_context() const
{
    input_context ctxt( input_category, keyboard_mode::keycode );
#if defined(__ANDROID__)
    ctxt.set_hud_scene( hud_scene_id.empty() ? input_category : hud_scene_id,
                        hud_scene_title.empty() ?
                        ( title.empty() ? input_category : title ) : hud_scene_title );
#endif
    register_uilist_inputs( ctxt );
    return ctxt;
}

void uilist::register_uilist_inputs( input_context &ctxt ) const
{
    ctxt.register_action( "UILIST.UP" );
    ctxt.register_action( "UILIST.DOWN" );
    ctxt.register_action( "PAGE_UP", to_translation( "Fast scroll up" ) );
    ctxt.register_action( "PAGE_DOWN", to_translation( "Fast scroll down" ) );
    ctxt.register_action( "HOME", to_translation( "Go to first entry" ) );
    ctxt.register_action( "END", to_translation( "Go to last entry" ) );
    if( allow_cancel ) {
        ctxt.register_action( "UILIST.QUIT" );
    }
    ctxt.register_action( "MOUSE_MOVE" );
    if( allow_confirm ) {
        ctxt.register_action( "CONFIRM" );
        ctxt.register_action( "SELECT" );
    }
    ctxt.register_action( "UILIST.FILTER" );
    if( !categories.empty() ) {
        ctxt.register_action( "UILIST.LEFT" );
        ctxt.register_action( "UILIST.RIGHT" );
    }
    ctxt.register_action( "ANY_INPUT" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    //TODO: redundant, remove
    for( const auto &additional_action : additional_actions ) {
        ctxt.register_action( additional_action.first, additional_action.second );
    }
}

/**
 * repopulate filtered entries list (fentries) and set fselected accordingly
 */
void uilist::filterlist()
{
    // TODO: && is_all_lc( filter )
    fentries.clear();
    fselected = -1;
    int f = 0;
    for( size_t i = 0; i < entries.size(); i++ ) {
        bool visible = true;
        if( !categories.empty() && !category_filter( entries[i], categories[current_category].first ) ) {
            continue;
        }
        if( filtering && !filter.empty() ) {
            if( filtering_nocase ) {
                // case-insensitive match
                visible = lcmatch( entries[i].txt, filter );
            } else {
                // case-sensitive match
                visible = entries[i].txt.find( filter ) != std::string::npos;
            }
        }
        if( visible ) {
            fentries.push_back( static_cast<int>( i ) );
            if( hilight_disabled || entries[i].enabled ) {
                if( static_cast<int>( i ) == selected || ( static_cast<int>( i ) > selected && fselected == -1 ) ) {
                    // Either this is selected, or we are past the previously selected entry,
                    // which has been filtered out, so choose another nearby entry instead.
                    fselected = f;
                }
            }
            f++;
        }
    }
    if( fselected == -1 ) {
        fselected = 0;
        vshift = 0;
        if( fentries.empty() ) {
            selected = -1;
        } else {
            previewing = selected = fentries [ 0 ];
        }
    } else if( fselected < static_cast<int>( fentries.size() ) ) {
        previewing = selected = fentries[fselected];
    } else {
        previewing = fselected = selected = -1;
    }
    // scroll to top of screen if all remaining entries fit the screen.
    if( static_cast<int>( fentries.size() ) <= vmax ) {
        vshift = 0;
    }
    if( callback != nullptr ) {
        callback->select( this );
    }
}

void uilist::inputfilter()
{
    filter_popup = std::make_unique<string_input_popup_imgui>( 0, filter );
    filter_popup->set_max_input_length( 256 );
    filter = filter_popup->query();
    if( filter_popup->cancelled() ) {
        filter.clear();
    }
    filterlist();
    filter_popup.reset();
}

void uilist::setup()
{
    if( !started ) {
        filterlist();
    }

    calc_data();

    started = true;
}

void uilist::reposition()
{
    setup();
}

uilist::scroll_amount uilist::scroll_amount_from_action( const std::string &action )
{
    const int scroll_rate = vmax > 20 ? 10 : 3;
    if( action == "UILIST.UP" ) {
        return uilist::scroll_amount::wrapped( -1 );
    } else if( action == "PAGE_UP" ) {
        return uilist::scroll_amount::clamped( -scroll_rate );
    } else if( action == "HOME" ) {
        return uilist::scroll_amount::abs( 0 );
    } else if( action == "END" ) {
        return uilist::scroll_amount::abs( static_cast<int>( fentries.size() - 1 ) );
    } else if( action == "UILIST.DOWN" ) {
        return uilist::scroll_amount::wrapped( 1 );
    } else if( action == "PAGE_DOWN" ) {
        return uilist::scroll_amount::clamped( scroll_rate );
    } else {
        return uilist::scroll_amount::clamped( 0 );
    }
}

/**
 * check for valid scrolling keypress and handle. return false if invalid keypress
 */
bool uilist::scrollby( const uilist::scroll_amount scrollby )
{
    bool is_relative = scrollby.type == uilist::scroll_amount::relative_wrapped ||
                       scrollby.type == uilist::scroll_amount::relative_clamped;
    if( is_relative && scrollby.qty == 0 ) {
        return false;
    }

    bool may_wrap = scrollby.type == uilist::scroll_amount::relative_wrapped;
    bool backwards = false;
    if( may_wrap ) {
        backwards = scrollby.qty < 0;
    } else {
        backwards = scrollby.qty > 0;
    }
    int recmax = static_cast<int>( fentries.size() );

    if( scrollby.type == uilist::scroll_amount::absolute ) {
        fselected = scrollby.qty;
    } else {
        fselected += scrollby.qty;
    }

    if( !may_wrap ) {
        // if wrapping is not allowed then clamp to the bounds of the list
        if( fselected < 0 ) {
            fselected = 0;
        } else if( fselected >= recmax ) {
            fselected = fentries.size() - 1;
        }
    }

    // if the current selected entry is disabled, find the next
    // enabled entry in the direction of movement
    if( backwards ) {
        if( fselected < 0 ) {
            fselected = fentries.size() - 1;
        }
        for( size_t i = 0; i < fentries.size(); ++i ) {
            if( hilight_disabled || entries[ fentries [ fselected ] ].enabled ) {
                break;
            }
            --fselected;
            if( fselected < 0 ) {
                fselected = fentries.size() - 1;
            }
        }
    } else {
        if( fselected >= recmax ) {
            fselected = 0;
        }
        for( size_t i = 0; i < fentries.size(); ++i ) {
            if( hilight_disabled || entries[ fentries [ fselected ] ].enabled ) {
                break;
            }
            ++fselected;
            if( fselected >= recmax ) {
                fselected = 0;
            }
        }
    }
    if( static_cast<size_t>( fselected ) < fentries.size() ) {
        selected = previewing = fentries [ fselected ];
        if( callback != nullptr ) {
            callback->select( this );
        }
    }

    need_to_scroll = true;
    return true;
}

shared_ptr_fast<uilist_impl> uilist::create_or_get_ui()
{
    shared_ptr_fast<uilist_impl> current_ui = ui.lock();
    if( !current_ui ) {
        if( title.empty() ) {
            ui = current_ui = make_shared_fast<uilist_impl>( *this );
        } else {
            ui = current_ui = make_shared_fast<uilist_impl>( *this, title );
        }
    }
    return current_ui;
}

shared_ptr_fast<uilist_impl> uilist::query( bool loop, int timeout, bool allow_unfiltered_hotkeys )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        ccb::core::ui_prompt_call call;
        call.kind = ccb::core::ui_prompt_kind::choose_option;
        call.source = "uilist";
        call.title = title;
        call.message = text;
        call.allow_cancel = allow_cancel;
        call.options.reserve( entries.size() );
        for( size_t i = 0; i < entries.size(); ++i ) {
            const int effective_retval = ( entries[i].enabled && entries[i].retval == -1 )
                                         ? static_cast<int>( i )
                                         : entries[i].retval;
            call.options.push_back( {
                effective_retval, entries[i].txt, entries[i].txt, entries[i].enabled
            } );
        }
        const ccb::core::ui_prompt_decision dec = ccb::core::dispatch_ui_prompt( call );
        if( dec.cancelled ) {
            ret = UILIST_CANCEL;
        } else {
            bool matched = false;
            int matched_retval = UILIST_ERROR;
            size_t matched_idx = 0;
            for( size_t i = 0; i < call.options.size(); ++i ) {
                const ccb::core::ui_prompt_option &opt = call.options[i];
                if( !opt.enabled && !allow_disabled ) {
                    continue;
                }
                const bool id_match = !dec.selected_id.empty() && opt.id == dec.selected_id;
                const bool retval_match = dec.selected_retval != -1 && opt.retval == dec.selected_retval;
                if( id_match || retval_match ) {
                    matched = true;
                    matched_retval = opt.retval;
                    matched_idx = i;
                    break;
                }
            }
            if( matched ) {
                selected = static_cast<int>( matched_idx );
                ret = matched_retval;
            } else {
                ret = allow_cancel ? UILIST_CANCEL : UILIST_ERROR;
            }
        }
        return nullptr;
    }

    input_context ctxt = create_main_input_context();

#if defined(__ANDROID__)
    for( const auto &entry : entries ) {
        if( entry.enabled && entry.hotkey.has_value()
            && entry.hotkey.value() != input_event() ) {
            ctxt.register_manual_key( entry.hotkey.value().get_first_input(), entry.txt );
        }
    }
#endif
    if( !query_setup() ) {
        return nullptr;
    }
    shared_ptr_fast<uilist_impl> ui = create_or_get_ui();
    do {
        ui_manager::redraw();
        query_once( ctxt, timeout, allow_unfiltered_hotkeys );
    } while( loop && ret == UILIST_WAIT_INPUT );
    return ui;
}

/**
 * Handle input and update display
 *
 */
bool uilist::query_setup()
{
#if defined(__ANDROID__)
    const android_native_ui::native_list_eligibility native_cfg = {
        get_option<bool>( "ANDROID_NATIVE_UI" ),
        !entries.empty(),
        desired_bounds.has_value(),
        callback != nullptr,
        !additional_actions.empty(),
        allow_anykey,
        allow_additional,
        !categories.empty(),
        allow_disabled,
        allow_cancel,
        !footer_text.empty(),
    };
    if( android_native_ui::can_use_native_single_choice_list( native_cfg ) ) {
        if( !started ) {
            calc_data();
            started = true;
        }
        const std::string header = android_native_ui::format_list_header( title, text );
        std::vector<std::string> options;
        std::vector<bool> enabled;
        options.reserve( entries.size() );
        enabled.reserve( entries.size() );
        for( const uilist_entry &entry : entries ) {
            options.push_back( android_native_ui::format_list_entry(
                                   entry.txt, entry.ctxt, entry.desc, desc_enabled ) );
            enabled.push_back( entry.enabled );
        }
        const int j_ret = android_native_ui::single_choice_list( header, options, enabled );
        if( j_ret == -1 ) {
            ret = UILIST_CANCEL;
        } else if( 0 <= j_ret && j_ret < static_cast<int>( entries.size() ) ) {
            ret = entries[j_ret].retval;
        } else {
            ret = UILIST_ERROR;
        }
        return false;
    }
#endif
    ret_evt = input_event();
    if( entries.empty() ) {
        ret = UILIST_ERROR;
        return false;
    }
    ret = UILIST_WAIT_INPUT;

    return true;
}

void uilist::query_once( input_context &ctxt, int timeout,
                         bool allow_unfiltered_hotkeys )
{
    ret_act = ctxt.handle_input( timeout );
    const input_event event = ctxt.get_raw_input();
    ret_evt = event;
    const auto iter = keymap.find( ret_evt );

    scrollby( scroll_amount_from_action( ret_act ) );

    if( filtering && ret_act == "UILIST.FILTER" ) {
        inputfilter();
    } else if( !categories.empty() && ( ret_act == "UILIST.LEFT" || ret_act == "UILIST.RIGHT" ) ) {
        switch_to_category = inc_clamp_wrap( current_category, ret_act == "UILIST.RIGHT",
                                             categories.size() );
    } else if( iter != keymap.end() && allow_unfiltered_hotkeys ) {
        if( entries[iter->second].enabled || allow_disabled ) {
            ret = entries[iter->second].retval;
        }
    } else if( iter != keymap.end() ) {
        const auto it = std::find( fentries.begin(), fentries.end(), iter->second );
        if( it == fentries.end() ) {
            return;
        }
        const bool enabled = entries[*it].enabled;
        if( !enabled && !allow_disabled && !hilight_disabled ) {
            return;
        }
        // Change the selection to display correctly when this function
        // is called again.
        fselected = std::distance( fentries.begin(), it );
        selected = *it;
        if( enabled || allow_disabled ) {
            ret = entries[selected].retval;
        }
        if( callback != nullptr ) {
            callback->select( this );
        }
    } else if( allow_confirm && !fentries.empty() && ( clicked || ret_act == "CONFIRM" ) ) {
        clicked = false;
        if( entries[ selected ].enabled || allow_disabled ) {
            ret = entries[selected].retval;
            if( callback != nullptr ) {
                callback->confirm( this );
            }
        }
    } else if( allow_cancel && ret_act == "UILIST.QUIT" ) {
        ret = UILIST_CANCEL;
    } else if( ret_act == "TIMEOUT" ) {
        ret = UILIST_WAIT_INPUT;
    } else {
        // including HELP_KEYBINDINGS, in case the caller wants to refresh their contents
        bool unhandled = callback == nullptr || !callback->key( ctxt, event, selected, this );
        if( unhandled && allow_anykey ) {
            ret = UILIST_UNBOUND;
        } else if( unhandled && allow_additional ) {
            for( const auto &it : additional_actions ) {
                if( it.first == ret_act ) {
                    ret = UILIST_ADDITIONAL;
                    break;
                }
            }
        }
    }
}

///@}
#if defined(TILES)
void uilist::set_hide( bool val )
{
    create_or_get_ui()->hide_ui = val;
}

void uilist::hide_if_hidden()
{
    create_or_get_ui()->hide_if_hidden();
}
#endif
/**
 * cleanup
 */
struct pointmenu_cb::impl_t {
    const std::vector< tripoint_bub_ms > &points;
    int last; // to suppress redrawing
    tripoint_rel_ms last_view; // to reposition the view after selecting
    shared_ptr_fast<game::draw_callback_t> terrain_draw_cb;

    explicit impl_t( const std::vector<tripoint_bub_ms> &pts );
    ~impl_t();

    void select( uilist *menu );
};

pointmenu_cb::impl_t::impl_t( const std::vector<tripoint_bub_ms> &pts ) : points( pts )
{
    last = INT_MIN;
    avatar &player_character = get_avatar();
    last_view = player_character.mind().view_offset;
    terrain_draw_cb = make_shared_fast<game::draw_callback_t>( [this, &player_character]() {
        if( last >= 0 && static_cast<size_t>( last ) < points.size() ) {
            g->draw_trail_to_square( player_character.mind().view_offset, true );
        }
    } );
    g->add_draw_callback( terrain_draw_cb );
}

pointmenu_cb::impl_t::~impl_t()
{
    get_avatar().mind().view_offset = last_view;
}

void pointmenu_cb::impl_t::select( uilist *const menu )
{
    if( last == menu->selected ) {
        return;
    }
    last = menu->selected;
    avatar &player_character = get_avatar();
    if( menu->selected < 0 || menu->selected >= static_cast<int>( points.size() ) ) {
        player_character.mind().view_offset = tripoint_rel_ms::zero;
    } else {
        const tripoint_bub_ms &center = points[menu->selected];
        player_character.mind().view_offset = center - player_character.pos_bub();
        // TODO: Remove this line when it's safe
        player_character.mind().view_offset.z() = 0;
    }
    g->invalidate_main_ui_adaptor();
}


pointmenu_cb::pointmenu_cb( const std::vector<tripoint_bub_ms> &pts ) : impl( pts )
{
}

pointmenu_cb::~pointmenu_cb() = default;

void pointmenu_cb::select( uilist *const menu )
{
    impl->select( menu );
}

template bool navigate_ui_list<int, int>( const std::string &action, int &val, int page_delta,
        int size, bool wrap );
template bool navigate_ui_list<int, size_t>( const std::string &action, int &val, int page_delta,
        size_t size, bool wrap );
template bool navigate_ui_list<size_t, size_t>( const std::string &action, size_t &val,
        int page_delta, size_t size, bool wrap );
template bool navigate_ui_list<unsigned int, unsigned int>( const std::string &action,
        unsigned int &val,
        int page_delta, unsigned int size, bool wrap );

// Templating of existing `unsigned int` triggers linter rules against `unsigned long`
// NOLINTs below are to address
template<typename V, typename S>
bool navigate_ui_list( const std::string &action, V &val, int page_delta, S size, bool wrap )
{
    if( action == "UP" || action == "SCROLL_UP" || action == "DOWN" || action == "SCROLL_DOWN" ) {
        if( wrap ) {
            // NOLINTNEXTLINE(cata-no-long)
            val = inc_clamp_wrap( val, action == "DOWN" || action == "SCROLL_DOWN", static_cast<V>( size ) );
        } else {
            val = inc_clamp( val, action == "DOWN" || action == "SCROLL_DOWN",
                             // NOLINTNEXTLINE(cata-no-long)
                             static_cast<V>( size ? size - 1 : 0 ) );
        }
    } else if( ( action == "PAGE_UP" || action == "PAGE_DOWN" ) && page_delta ) {
        // page navigation never wraps
        val = inc_clamp( val, action == "PAGE_UP" ? -page_delta : page_delta,
                         // NOLINTNEXTLINE(cata-no-long)
                         static_cast<V>( size ? size - 1 : 0 ) );
    } else if( action == "HOME" ) {
        // NOLINTNEXTLINE(cata-no-long)
        val = static_cast<V>( 0 );
    } else if( action == "END" ) {
        // NOLINTNEXTLINE(cata-no-long)
        val = static_cast<V>( size ? size - 1 : 0 );
    } else {
        return false;
    }
    return true;
}

std::pair<int, int> subindex_around_cursor( int num_entries, int available_space, int cursor_pos,
        bool focused )
{
    if( !focused || num_entries <= available_space ) {
        return { 0, std::min( available_space, num_entries ) };
    }
    int slice_start = std::min( std::max( 0, cursor_pos - available_space / 2 ),
                                num_entries - available_space );
    return {slice_start, slice_start + available_space };
}
