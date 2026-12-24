#include "sim/prompts/prompt_port_registry.h"

namespace ccb::sim::prompts
{

// ---------------------------------------------------------------------------
// Item prompt port dispatchers
// ---------------------------------------------------------------------------

ScopedItemBanner::ScopedItemBanner( const std::string &initial_msg )
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IItemPromptPort *const port = item_prompt_port() ) {
            handle_ = detail::ui_call( [&]() {
                return port->make_item_banner( initial_msg );
            } );
        }
    }
}

ScopedItemBanner::~ScopedItemBanner()
{
    if( handle_ ) {
        detail::ui_call( [&]() {
            handle_.reset();
        } );
    }
}

void ScopedItemBanner::set_message( const std::string &msg )
{
    if( handle_ ) {
        detail::ui_call( [&]() {
            handle_->set_message( msg );
        } );
    }
}

bool confirm_item_yn( const char *const source, const std::string &msg )
{
    if( const std::optional<bool> ans = detail::try_scripted_confirm_yn( source, msg ) ) {
        return *ans;
    }
    if( IItemPromptPort *const port = item_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->confirm_item_yn( source, msg );
        } );
    }
    return false;
}

bool confirm_actor_item_yn( const Character &actor, const char *const source,
                            const std::string &msg )
{
    if( const std::optional<bool> ans = detail::try_scripted_confirm_yn( source, msg ) ) {
        return *ans;
    }
    if( IItemPromptPort *const port = item_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->confirm_actor_item_yn( actor, source, msg );
        } );
    }
    return true;
}

bool confirm_actor_yn_or_decline( const Character &actor, const char *const source,
                                  const std::string &msg )
{
    if( const std::optional<bool> ans = detail::try_scripted_confirm_yn( source, msg ) ) {
        return *ans;
    }
    if( IItemPromptPort *const port = item_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->confirm_actor_yn_or_decline( actor, source, msg );
        } );
    }
    return false;
}

bool notify_item_popup( const char *const source, const std::string &msg, const bool get_key )
{
    if( detail::try_scripted_notify( source, msg ) ) {
        return true;
    }
    if( IItemPromptPort *const port = item_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->notify_item_popup( source, msg, get_key );
        } );
    }
    return true;
}

int choose_item_menu( const char *const source, const std::string &title,
                      const std::vector<PromptMenuOption> &options, const bool allow_cancel )
{
    PromptMenuConfig cfg;
    cfg.title = title;
    cfg.allow_cancel = allow_cancel;
    return choose_item_menu( source, cfg, options );
}

int choose_item_menu( const char *const source, const PromptMenuConfig &config,
                      const std::vector<PromptMenuOption> &options )
{
    if( const std::optional<int> chosen =
            detail::try_scripted_choose_menu( source, config, options ) ) {
        return *chosen;
    }
    if( IItemPromptPort *const port = item_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->choose_item_menu( source, config, options );
        } );
    }
    return detail::non_interactive_menu_fallback( config, options );
}

int choose_item_label( const char *const source, const std::string &title,
                       const std::vector<std::string> &labels, const bool allow_cancel )
{
    if( const std::optional<int> chosen =
            detail::try_scripted_choose_labels( source, title, labels, {}, allow_cancel ) ) {
        return *chosen;
    }
    if( IItemPromptPort *const port = item_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->choose_item_label( source, title, labels, allow_cancel );
        } );
    }
    return detail::non_interactive_label_fallback( labels, allow_cancel );
}

int choose_item_at_points(
    const char *const source, const std::string &title,
    const std::vector<std::string> &labels,
    const std::vector<ccb::protocol::world_coord> &locations )
{
    if( const std::optional<int> chosen =
            detail::try_scripted_choose_labels( source, title, labels, {}, true ) ) {
        return *chosen;
    }
    if( IItemPromptPort *const port = item_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->choose_item_at_points( source, title, labels, locations );
        } );
    }
    return detail::non_interactive_label_fallback( labels, true );
}

int choose_spellbook_spell(
    const char *const source, const std::string &title,
    const std::vector<std::string> &spell_ids,
    const std::vector<PromptMenuOption> &options )
{
    PromptMenuConfig cfg;
    cfg.title = title;
    cfg.allow_cancel = true;
    if( const std::optional<int> chosen =
            detail::try_scripted_choose_menu( source, cfg, options ) ) {
        return *chosen;
    }
    if( IItemPromptPort *const port = item_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->choose_spellbook_spell( source, title, spell_ids, options );
        } );
    }
    return detail::non_interactive_menu_fallback( cfg, options );
}

void browse_item_descriptions(
    const char *const menu_source, const char *const desc_source,
    const std::string &title, const std::vector<std::string> &labels,
    const std::vector<std::string> &descriptions )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        ( void )detail::try_scripted_choose_labels( menu_source, title, labels, {}, true );
        ( void )desc_source;
        return;
    }
    if( IItemPromptPort *const port = item_prompt_port() ) {
        detail::ui_call( [&]() {
            port->browse_item_descriptions( menu_source, desc_source, title, labels, descriptions );
        } );
    }
}

std::optional<int> prompt_item_int(
    const char *const source, const std::string &title, const int width,
    const int default_val, const std::string &desc )
{
    bool handled = false;
    std::optional<int> scripted = detail::try_scripted_int_input(
                                      source, title, static_cast<double>( default_val ), handled );
    if( handled ) {
        return scripted;
    }
    if( IItemPromptPort *const port = item_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->prompt_item_int( source, title, width, default_val, desc );
        } );
    }
    return std::nullopt;
}

std::optional<int> prompt_item_query_int(
    const char *const source, const std::string &title, const bool force )
{
    bool handled = false;
    std::optional<int> scripted = detail::try_scripted_int_input( source, title, 0.0, handled );
    if( handled ) {
        return scripted;
    }
    if( IItemPromptPort *const port = item_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->prompt_item_query_int( source, title, force );
        } );
    }
    return std::nullopt;
}

std::optional<std::string> prompt_item_string(
    const char *const source, const std::string &title,
    const std::string &default_val, const int max_length,
    const std::string &desc, const std::string &identifier, const bool only_digits )
{
    bool handled = false;
    std::optional<std::string> scripted =
        detail::try_scripted_text_input( source, title, default_val, handled );
    if( handled ) {
        return scripted;
    }
    if( IItemPromptPort *const port = item_prompt_port() ) {
        PromptTextInputConfig cfg;
        cfg.title = title;
        cfg.default_value = default_val;
        cfg.max_length = max_length;
        cfg.description = desc;
        cfg.identifier = identifier;
        cfg.only_digits = only_digits;
        cfg.prefer_imgui = false;
        return detail::ui_call( [&]() {
            return port->prompt_item_string( source, cfg );
        } );
    }
    return std::nullopt;
}

std::optional<std::string> prompt_item_text(
    const char *const source, const int width, const std::string &default_val,
    const std::string &label, const std::string &desc, const std::string &identifier )
{
    bool handled = false;
    const std::string &prompt = label.empty() ? desc : label;
    std::optional<std::string> scripted =
        detail::try_scripted_text_input( source, prompt, default_val, handled );
    if( handled ) {
        return scripted;
    }
    if( IItemPromptPort *const port = item_prompt_port() ) {
        PromptTextInputConfig cfg;
        cfg.width = width;
        cfg.default_value = default_val;
        cfg.label = label;
        cfg.description = desc;
        cfg.identifier = identifier;
        cfg.prefer_imgui = true;
        return detail::ui_call( [&]() {
            return port->prompt_item_text( source, cfg );
        } );
    }
    return std::nullopt;
}

std::string prompt_yes_no_always_never(
    const char *const source, const std::string &msg, const bool force_capital_yn )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        PromptMenuConfig cfg;
        cfg.title = msg;
        cfg.allow_cancel = false;
        const std::vector<PromptMenuOption> opts = {
            { 0, "YES", "Yes" },
            { 1, "NO", "No" },
            { 2, "ALWAYS", "Always" },
            { 3, "NEVER", "Never" }
        };
        const int chosen =
            detail::try_scripted_choose_menu( source, cfg, opts ).value_or( 1 );
        if( chosen == 0 ) {
            return "YES";
        }
        if( chosen == 2 ) {
            return "ALWAYS";
        }
        if( chosen == 3 ) {
            return "NEVER";
        }
        return "NO";
    }
    if( IItemPromptPort *const port = item_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->prompt_yes_no_always_never( source, msg, force_capital_yn );
        } );
    }
    return "NO";
}

std::string prompt_friends_me_cancel( const char *const source, const std::string &msg )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        PromptMenuConfig cfg;
        cfg.title = msg;
        cfg.allow_cancel = true;
        const std::vector<PromptMenuOption> opts = {
            { 0, "FRIENDS", "Friends" },
            { 1, "ME", "Me" },
            { 2, "CANCEL", "Cancel" }
        };
        const int chosen =
            detail::try_scripted_choose_menu( source, cfg, opts ).value_or( 2 );
        if( chosen == 0 ) {
            return "FRIENDS";
        }
        if( chosen == 1 ) {
            return "ME";
        }
        return "CANCEL";
    }
    if( IItemPromptPort *const port = item_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->prompt_friends_me_cancel( source, msg );
        } );
    }
    return "CANCEL";
}

bool is_inventory_key_bound_for_avatar( const char ch )
{
    if( IItemPromptPort *const port = item_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->is_inventory_key_bound_for_avatar( ch );
        } );
    }
    return false;
}

int run_exosuit_interact_ui( item *const it )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return 0;
    }
    if( IItemPromptPort *const port = item_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->run_exosuit_interact_ui( it );
        } );
    }
    return 0;
}

void prompt_item_pick_nearby_into(
    Character &who,
    const std::function<bool( const item_location & )> &filter,
    const std::string &title,
    const int radius,
    item_location &out_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IItemPromptPort *const port = item_prompt_port() ) {
        detail::ui_call( [&]() {
            port->prompt_item_pick_nearby_into( who, filter, title, radius, out_selected );
        } );
    }
}

void prompt_item_multiselect_nearby_into(
    Character &who,
    const std::function<bool( const item_location & )> &filter,
    const std::function<std::vector<std::pair<std::string, std::string>>(
        const std::vector<SelectedItemLocationRef> & )> &make_stats,
    const std::string &column_title,
    const std::string &title,
    const std::string &hint,
    const char *const empty_hook_source,
    const std::string &empty_msg,
    const int radius,
    const std::function<void( const item_location &, int )> &emit_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IItemPromptPort *const port = item_prompt_port() ) {
        detail::ui_call( [&]() {
            port->prompt_item_multiselect_nearby_into(
                who, filter, make_stats, column_title, title, hint,
                empty_hook_source, empty_msg, radius, emit_selected );
        } );
    }
}

void prompt_haul_items_into(
    Character &who,
    const ccb::protocol::world_coord &pos,
    std::vector<item_location> &current_selection,
    const std::string &title,
    const std::string &hint,
    const std::function<void( const item_location &, int )> &emit_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IItemPromptPort *const port = item_prompt_port() ) {
        detail::ui_call( [&]() {
            port->prompt_haul_items_into(
                who, pos, current_selection, title, hint, emit_selected );
        } );
    }
}

// ---------------------------------------------------------------------------
// Iexamine prompt port dispatchers
// ---------------------------------------------------------------------------

bool confirm_iexamine_yn( const char *const source, const std::string &msg )
{
    if( const std::optional<bool> ans = detail::try_scripted_confirm_yn( source, msg ) ) {
        return *ans;
    }
    if( IIexaminePromptPort *const port = iexamine_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->confirm_iexamine_yn( source, msg );
        } );
    }
    return false;
}

void notify_iexamine_popup( const char *const source, const std::string &msg,
                            const bool pf_none, const bool warning )
{
    if( detail::try_scripted_notify( source, msg ) ) {
        return;
    }
    if( IIexaminePromptPort *const port = iexamine_prompt_port() ) {
        detail::ui_call( [&]() {
            port->notify_iexamine_popup( source, msg, pf_none, warning );
        } );
    }
}

int choose_iexamine_menu( const char *const source, const PromptMenuConfig &config,
                          const std::vector<PromptMenuOption> &options,
                          int *const out_selected )
{
    if( const std::optional<int> chosen =
            detail::try_scripted_choose_menu( source, config, options ) ) {
        if( out_selected != nullptr && *chosen != PROMPT_CANCEL ) {
            *out_selected = *chosen;
        }
        return *chosen;
    }
    if( IIexaminePromptPort *const port = iexamine_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->choose_iexamine_menu( source, config, options, out_selected );
        } );
    }
    return detail::non_interactive_menu_fallback( config, options );
}

int choose_iexamine_label( const char *const source, const std::string &title,
                           const std::vector<std::string> &labels,
                           const std::vector<std::string> &ids )
{
    if( const std::optional<int> chosen =
            detail::try_scripted_choose_labels( source, title, labels, ids, true ) ) {
        return *chosen;
    }
    if( IIexaminePromptPort *const port = iexamine_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->choose_iexamine_label( source, title, labels, ids );
        } );
    }
    return detail::non_interactive_label_fallback( labels, true );
}

std::optional<int> prompt_iexamine_query_int(
    const char *const source, const std::string &prompt,
    const int default_val, const bool force )
{
    bool handled = false;
    std::optional<int> scripted = detail::try_scripted_int_input(
                                      source, prompt, static_cast<double>( default_val ), handled );
    if( handled ) {
        return scripted;
    }
    if( IIexaminePromptPort *const port = iexamine_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->prompt_iexamine_query_int( source, prompt, default_val, force );
        } );
    }
    return std::nullopt;
}

std::optional<std::string> prompt_iexamine_text(
    const char *const source, const PromptTextInputConfig &config )
{
    bool handled = false;
    const std::string &prompt = config.label.empty() ? config.title : config.label;
    std::optional<std::string> scripted =
        detail::try_scripted_text_input( source, prompt, config.default_value, handled );
    if( handled ) {
        return scripted;
    }
    if( IIexaminePromptPort *const port = iexamine_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->prompt_iexamine_text( source, config );
        } );
    }
    return std::nullopt;
}

std::optional<std::string> prompt_iexamine_text(
    const char *const source, const int width, const std::string &default_val,
    const std::string &label, const std::string &identifier )
{
    PromptTextInputConfig cfg;
    cfg.width = width;
    cfg.default_value = default_val;
    cfg.label = label;
    cfg.identifier = identifier;
    cfg.prefer_imgui = true;
    return prompt_iexamine_text( source, cfg );
}

void pick_mortar_projectile_into(
    Character &you,
    const int pickup_range,
    const std::vector<std::string> &ammo_type_ids,
    item_location &out_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IIexaminePromptPort *const port = iexamine_prompt_port() ) {
        detail::ui_call( [&]() {
            port->pick_mortar_projectile_into( you, pickup_range, ammo_type_ids, out_selected );
        } );
    }
}

void run_vending_ui( Character &you, const ccb::protocol::world_coord &examp_bub )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IIexaminePromptPort *const port = iexamine_prompt_port() ) {
        detail::ui_call( [&]() {
            port->run_vending_ui( you, examp_bub );
        } );
    }
}

// ---------------------------------------------------------------------------

} // namespace ccb::sim::prompts
