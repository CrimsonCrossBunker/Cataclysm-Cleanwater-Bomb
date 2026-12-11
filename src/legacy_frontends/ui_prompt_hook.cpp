#include "legacy_frontends/ui_prompt_hook.h"

#include <utility>

#include "sim/prompts/prompt_port_registry.h"

namespace ccb::core
{

namespace
{

thread_local ui_prompt_handler_iface *active_handler = nullptr;

ccb::sim::prompts::ScriptedPromptKind to_sim_prompt_kind( const ui_prompt_kind kind ) noexcept
{
    switch( kind ) {
        case ui_prompt_kind::confirm_yn:
            return ccb::sim::prompts::ScriptedPromptKind::confirm_yn;
        case ui_prompt_kind::confirm_ynq:
            return ccb::sim::prompts::ScriptedPromptKind::confirm_ynq;
        case ui_prompt_kind::choose_option:
            return ccb::sim::prompts::ScriptedPromptKind::choose_option;
        case ui_prompt_kind::popup_info:
            return ccb::sim::prompts::ScriptedPromptKind::popup_info;
        case ui_prompt_kind::text_input:
            return ccb::sim::prompts::ScriptedPromptKind::text_input;
        case ui_prompt_kind::number_input:
            return ccb::sim::prompts::ScriptedPromptKind::number_input;
    }
    return ccb::sim::prompts::ScriptedPromptKind::confirm_yn;
}

ui_prompt_decision build_cancel_decision()
{
    ui_prompt_decision dec;
    dec.handled = true;
    dec.cancelled = true;
    dec.accepted = false;
    dec.selected_retval = -1;
    return dec;
}

ui_prompt_decision build_fallback_decision(
    const ui_prompt_call &call, const ui_prompt_fallback_policy policy )
{
    ui_prompt_decision dec;
    dec.handled = true;

    if( call.kind == ui_prompt_kind::popup_info ) {
        dec.cancelled = false;
        dec.accepted = true;
        return dec;
    }

    if( policy == ui_prompt_fallback_policy::cancel ) {
        return build_cancel_decision();
    }

    switch( call.kind ) {
        case ui_prompt_kind::confirm_yn:
        case ui_prompt_kind::confirm_ynq:
            dec.cancelled = false;
            dec.accepted = true;
            dec.selected_id = "YES";
            for( const ui_prompt_option &opt : call.options ) {
                if( opt.enabled && opt.id == "YES" ) {
                    dec.selected_retval = opt.retval;
                    break;
                }
            }
            return dec;
        case ui_prompt_kind::choose_option:
            for( const ui_prompt_option &opt : call.options ) {
                if( opt.enabled ) {
                    dec.cancelled = false;
                    dec.accepted = true;
                    dec.selected_retval = opt.retval;
                    dec.selected_id = opt.id;
                    return dec;
                }
            }
            return build_cancel_decision();
        case ui_prompt_kind::text_input:
            dec.cancelled = false;
            dec.accepted = true;
            dec.text_value = call.default_text;
            return dec;
        case ui_prompt_kind::number_input:
            dec.cancelled = false;
            dec.accepted = true;
            dec.number_value = call.default_number;
            return dec;
        case ui_prompt_kind::popup_info:
            dec.cancelled = false;
            dec.accepted = true;
            return dec;
    }

    return build_cancel_decision();
}

} // namespace

scripted_ui_prompt_handler::scripted_ui_prompt_handler(
    const ui_prompt_fallback_policy fallback )
    : fallback_( fallback )
{
}

void scripted_ui_prompt_handler::enqueue_decision( ui_prompt_decision decision )
{
    queue_.push_back( std::move( decision ) );
}

void scripted_ui_prompt_handler::clear_queue()
{
    queue_.clear();
}

ui_prompt_decision scripted_ui_prompt_handler::handle_prompt( const ui_prompt_call &call )
{
    ui_prompt_decision dec;
    if( !queue_.empty() ) {
        dec = std::move( queue_.front() );
        queue_.pop_front();
        dec.handled = true;
    } else {
        dec = build_fallback_decision( call, fallback_ );
    }

    ui_prompt_audit_entry entry;
    entry.seq = next_seq_++;
    entry.kind = call.kind;
    entry.source = call.source;
    entry.title = call.title;
    entry.message = call.message;
    entry.option_count = call.options.size();
    entry.cancelled = dec.cancelled;
    entry.accepted = dec.accepted;
    entry.selected_retval = dec.selected_retval;
    entry.selected_id = dec.selected_id;
    audit_.push_back( std::move( entry ) );

    return dec;
}

scoped_ui_prompt_hook::scoped_ui_prompt_hook( ui_prompt_handler_iface *handler ) noexcept
    : prev_( active_handler )
{
    active_handler = handler;
}

scoped_ui_prompt_hook::~scoped_ui_prompt_hook() noexcept
{
    active_handler = prev_;
}

bool has_active_ui_prompt_hook() noexcept
{
    return active_handler != nullptr ||
           ccb::sim::prompts::active_scripted_prompt_driver() != nullptr;
}

ui_prompt_decision dispatch_ui_prompt( const ui_prompt_call &call )
{
    if( active_handler != nullptr ) {
        return active_handler->handle_prompt( call );
    }
    ccb::sim::prompts::IScriptedPromptDriver *const sim_driver =
        ccb::sim::prompts::active_scripted_prompt_driver();
    if( sim_driver == nullptr ) {
        return ui_prompt_decision{};
    }
    ccb::sim::prompts::ScriptedPromptCall sim_call;
    sim_call.kind = to_sim_prompt_kind( call.kind );
    sim_call.source = call.source;
    sim_call.title = call.title;
    sim_call.message = call.message;
    sim_call.allow_cancel = call.allow_cancel;
    sim_call.default_text = call.default_text;
    sim_call.default_number = call.default_number;
    sim_call.options.reserve( call.options.size() );
    for( const ui_prompt_option &opt : call.options ) {
        sim_call.options.push_back( ccb::sim::prompts::ScriptedPromptOption{
            opt.retval, opt.id, opt.label, opt.enabled
        } );
    }
    const ccb::sim::prompts::ScriptedPromptDecision sim_dec =
        sim_driver->handle_prompt( sim_call );
    ui_prompt_decision dec;
    dec.handled = sim_dec.handled;
    dec.cancelled = sim_dec.cancelled;
    dec.accepted = sim_dec.accepted;
    dec.selected_retval = sim_dec.cancelled ? -1 : sim_dec.selected_retval;
    dec.selected_id = sim_dec.selected_id;
    dec.text_value = sim_dec.text_value;
    dec.number_value = sim_dec.number_value;
    return dec;
}

std::optional<bool> try_headless_confirm_yn( const std::string &source,
        const std::string &message )
{
    if( !has_active_ui_prompt_hook() ) {
        return std::nullopt;
    }
    ui_prompt_call call;
    call.kind = ui_prompt_kind::confirm_yn;
    call.source = source;
    call.message = message;
    call.allow_cancel = true;
    const ui_prompt_decision dec = dispatch_ui_prompt( call );
    if( !dec.handled ) {
        return std::nullopt;
    }
    return dec.accepted && !dec.cancelled;
}

std::optional<int> try_headless_choose( const std::string &source,
                                        const std::string &title,
                                        const std::vector<ui_prompt_option> &options,
                                        const bool allow_cancel )
{
    if( !has_active_ui_prompt_hook() ) {
        return std::nullopt;
    }
    ui_prompt_call call;
    call.kind = ui_prompt_kind::choose_option;
    call.source = source;
    call.title = title;
    call.options = options;
    call.allow_cancel = allow_cancel;
    const ui_prompt_decision dec = dispatch_ui_prompt( call );
    if( !dec.handled ) {
        return std::nullopt;
    }
    if( dec.cancelled ) {
        return -1;
    }
    if( dec.selected_retval < 0 && !dec.selected_id.empty() ) {
        for( const ui_prompt_option &opt : options ) {
            if( opt.id == dec.selected_id ) {
                return opt.retval;
            }
        }
    }
    return dec.selected_retval;
}

bool try_headless_notify_popup( const std::string &source, const std::string &message )
{
    if( !has_active_ui_prompt_hook() ) {
        return false;
    }
    ui_prompt_call call;
    call.kind = ui_prompt_kind::popup_info;
    call.source = source;
    call.message = message;
    call.allow_cancel = true;
    const ui_prompt_decision dec = dispatch_ui_prompt( call );
    return dec.handled;
}

std::optional<std::string> try_headless_text_input( const std::string &source,
        const std::string &title,
        const std::string &default_text )
{
    if( !has_active_ui_prompt_hook() ) {
        return std::nullopt;
    }
    ui_prompt_call call;
    call.kind = ui_prompt_kind::text_input;
    call.source = source;
    call.title = title;
    call.allow_cancel = true;
    call.default_text = default_text;
    const ui_prompt_decision dec = dispatch_ui_prompt( call );
    if( !dec.handled || dec.cancelled ) {
        return std::nullopt;
    }
    return dec.text_value;
}

std::optional<double> try_headless_number_input( const std::string &source,
        const std::string &title,
        const double default_number )
{
    if( !has_active_ui_prompt_hook() ) {
        return std::nullopt;
    }
    ui_prompt_call call;
    call.kind = ui_prompt_kind::number_input;
    call.source = source;
    call.title = title;
    call.allow_cancel = true;
    call.default_number = default_number;
    const ui_prompt_decision dec = dispatch_ui_prompt( call );
    if( !dec.handled || dec.cancelled ) {
        return std::nullopt;
    }
    return dec.number_value;
}

} // namespace ccb::core
