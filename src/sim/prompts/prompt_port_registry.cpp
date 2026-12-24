#include "sim/prompts/prompt_port_registry.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <utility>

namespace ccb::sim::prompts
{
namespace
{

ScriptedPromptDecision build_cancel_decision()
{
    ScriptedPromptDecision dec;
    dec.handled = true;
    dec.cancelled = true;
    dec.accepted = false;
    dec.selected_retval = PROMPT_CANCEL;
    return dec;
}

ScriptedPromptDecision build_fallback_decision(
    const ScriptedPromptCall &call, const ScriptedFallbackPolicy policy )
{
    if( call.kind == ScriptedPromptKind::popup_info ) {
        ScriptedPromptDecision dec;
        dec.handled = true;
        dec.cancelled = false;
        dec.accepted = true;
        return dec;
    }

    if( policy == ScriptedFallbackPolicy::cancel ) {
        return build_cancel_decision();
    }

    ScriptedPromptDecision dec;
    dec.handled = true;
    switch( call.kind ) {
        case ScriptedPromptKind::confirm_yn:
        case ScriptedPromptKind::confirm_ynq:
            dec.cancelled = false;
            dec.accepted = true;
            dec.selected_id = "YES";
            dec.selected_retval = 0;
            for( const ScriptedPromptOption &opt : call.options ) {
                if( opt.enabled && opt.id == "YES" ) {
                    dec.selected_retval = opt.retval;
                    break;
                }
            }
            return dec;
        case ScriptedPromptKind::choose_option:
            for( const ScriptedPromptOption &opt : call.options ) {
                if( opt.enabled ) {
                    dec.cancelled = false;
                    dec.accepted = true;
                    dec.selected_retval = opt.retval;
                    dec.selected_id = opt.id;
                    return dec;
                }
            }
            return build_cancel_decision();
        case ScriptedPromptKind::text_input:
            dec.cancelled = false;
            dec.accepted = true;
            dec.text_value = call.default_text;
            return dec;
        case ScriptedPromptKind::number_input:
            dec.cancelled = false;
            dec.accepted = true;
            dec.number_value = call.default_number;
            return dec;
        case ScriptedPromptKind::popup_info:
            dec.cancelled = false;
            dec.accepted = true;
            return dec;
    }

    return build_cancel_decision();
}

std::vector<ScriptedPromptOption> to_scripted_options(
    const std::vector<PromptMenuOption> &options )
{
    std::vector<ScriptedPromptOption> out;
    out.reserve( options.size() );
    for( const PromptMenuOption &opt : options ) {
        if( opt.is_header ) {
            continue;
        }
        std::string id = opt.id.empty() ? std::to_string( opt.retval ) : opt.id;
        std::string label = !opt.label.empty() ? opt.label : opt.desc;
        out.push_back( { opt.retval, std::move( id ), std::move( label ), opt.enabled } );
    }
    return out;
}

int validate_scripted_choice(
    const ScriptedPromptDecision &dec, const std::vector<ScriptedPromptOption> &options )
{
    if( !dec.handled || dec.cancelled ) {
        return PROMPT_CANCEL;
    }
    if( dec.selected_retval < 0 && !dec.selected_id.empty() ) {
        for( const ScriptedPromptOption &opt : options ) {
            if( opt.id == dec.selected_id ) {
                return opt.enabled ? opt.retval : PROMPT_CANCEL;
            }
        }
        return PROMPT_CANCEL;
    }
    const bool valid = std::any_of( options.begin(), options.end(),
    [&dec]( const ScriptedPromptOption & opt ) {
        return opt.enabled && opt.retval == dec.selected_retval;
    } );
    return valid ? dec.selected_retval : PROMPT_CANCEL;
}

} // namespace

ScriptedPromptQueueDriver::ScriptedPromptQueueDriver( const ScriptedFallbackPolicy fallback )
    : fallback_( fallback )
{
}

void ScriptedPromptQueueDriver::enqueue_decision( ScriptedPromptDecision decision )
{
    queue_.push_back( std::move( decision ) );
}

void ScriptedPromptQueueDriver::clear_queue()
{
    queue_.clear();
}

ScriptedPromptDecision ScriptedPromptQueueDriver::handle_prompt( const ScriptedPromptCall &call )
{
    ScriptedPromptDecision dec;
    if( !queue_.empty() ) {
        dec = std::move( queue_.front() );
        queue_.pop_front();
        dec.handled = true;
    } else {
        dec = build_fallback_decision( call, fallback_ );
    }

    ScriptedPromptAuditEntry entry;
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

namespace
{

struct L1ProcessPorts {
    PromptPortRegistryTable prompts;
    std::atomic<void *> save_writer_backend{ nullptr };
};

L1ProcessPorts &l1_process_ports() noexcept
{
    static L1ProcessPorts ports;
    return ports;
}

} // namespace

PromptPortRegistryTable &prompt_port_registry() noexcept
{
    return l1_process_ports().prompts;
}

std::atomic<void *> &save_writer_backend_slot() noexcept
{
    return l1_process_ports().save_writer_backend;
}

PromptPortRegistryTable current_prompt_ports() noexcept
{
    return prompt_port_registry();
}

void register_prompt_ports( const PromptPortRegistryTable &table ) noexcept
{
    prompt_port_registry() = table;
}

void reset_prompt_ports() noexcept
{
    prompt_port_registry() = PromptPortRegistryTable{};
}

ScopedPromptPorts::ScopedPromptPorts( const PromptPortRegistryTable &next ) noexcept
    : prev_( prompt_port_registry() )
{
    prompt_port_registry() = next;
}

ScopedPromptPorts::~ScopedPromptPorts() noexcept
{
    prompt_port_registry() = prev_;
}

ScopedScriptedPromptDriver::ScopedScriptedPromptDriver( IScriptedPromptDriver *driver ) noexcept
    : prev_( prompt_port_registry().scripted_driver )
{
    prompt_port_registry().scripted_driver = driver;
}

ScopedScriptedPromptDriver::~ScopedScriptedPromptDriver() noexcept
{
    prompt_port_registry().scripted_driver = prev_;
}

IScriptedPromptDriver *active_scripted_prompt_driver() noexcept
{
    return prompt_port_registry().scripted_driver;
}

void register_combat_prompt_port( ICombatPromptPort *port ) noexcept
{
    prompt_port_registry().combat = port;
}

ICombatPromptPort *combat_prompt_port() noexcept
{
    return prompt_port_registry().combat;
}

void register_movement_prompt_port( IMovementPromptPort *port ) noexcept
{
    prompt_port_registry().movement = port;
}

IMovementPromptPort *movement_prompt_port() noexcept
{
    return prompt_port_registry().movement;
}

void register_item_prompt_port( IItemPromptPort *port ) noexcept
{
    prompt_port_registry().item = port;
}

IItemPromptPort *item_prompt_port() noexcept
{
    return prompt_port_registry().item;
}

void register_iexamine_prompt_port( IIexaminePromptPort *port ) noexcept
{
    prompt_port_registry().iexamine = port;
}

IIexaminePromptPort *iexamine_prompt_port() noexcept
{
    return prompt_port_registry().iexamine;
}

void register_dialogue_prompt_port( IDialoguePromptPort *port ) noexcept
{
    prompt_port_registry().dialogue = port;
}

IDialoguePromptPort *dialogue_prompt_port() noexcept
{
    return prompt_port_registry().dialogue;
}

void register_gameplay_prompt_port( IGameplayPromptPort *port ) noexcept
{
    prompt_port_registry().gameplay = port;
}

IGameplayPromptPort *gameplay_prompt_port() noexcept
{
    return prompt_port_registry().gameplay;
}

void register_gameplay_bridge_port( IGameplayBridgePort *port ) noexcept
{
    prompt_port_registry().gameplay_bridge = port;
}

IGameplayBridgePort *gameplay_bridge_port() noexcept
{
    return prompt_port_registry().gameplay_bridge;
}

void register_camp_mission_prompt_port( ICampMissionPromptPort *port ) noexcept
{
    prompt_port_registry().camp_mission = port;
}

ICampMissionPromptPort *camp_mission_prompt_port() noexcept
{
    return prompt_port_registry().camp_mission;
}

void register_scripting_prompt_port( IScriptingPromptPort *port ) noexcept
{
    prompt_port_registry().scripting = port;
}

IScriptingPromptPort *scripting_prompt_port() noexcept
{
    return prompt_port_registry().scripting;
}

void register_inventory_prompt_port( IInventoryPromptPort *port ) noexcept
{
    prompt_port_registry().inventory = port;
}

IInventoryPromptPort *inventory_prompt_port() noexcept
{
    return prompt_port_registry().inventory;
}

void register_vehicle_map_prompt_port( IVehicleMapPromptPort *port ) noexcept
{
    prompt_port_registry().vehicle_map = port;
}

IVehicleMapPromptPort *vehicle_map_prompt_port() noexcept
{
    return prompt_port_registry().vehicle_map;
}

void register_session_prompt_port( ISessionPromptPort *port ) noexcept
{
    prompt_port_registry().session = port;
}

ISessionPromptPort *session_prompt_port() noexcept
{
    return prompt_port_registry().session;
}

void reset_all_prompt_ports() noexcept
{
    PromptPortRegistryTable &reg = prompt_port_registry();
    reg.combat = nullptr;
    reg.movement = nullptr;
    reg.item = nullptr;
    reg.iexamine = nullptr;
    reg.dialogue = nullptr;
    reg.gameplay = nullptr;
    reg.gameplay_bridge = nullptr;
    reg.camp_mission = nullptr;
    reg.scripting = nullptr;
    reg.inventory = nullptr;
    reg.vehicle_map = nullptr;
    reg.session = nullptr;
}

bool has_interactive_prompt_ports() noexcept
{
    const PromptPortRegistryTable &reg = prompt_port_registry();
    return reg.combat != nullptr ||
           reg.movement != nullptr ||
           reg.item != nullptr ||
           reg.iexamine != nullptr ||
           reg.dialogue != nullptr ||
           reg.gameplay != nullptr ||
           reg.gameplay_bridge != nullptr ||
           reg.camp_mission != nullptr ||
           reg.scripting != nullptr ||
           reg.inventory != nullptr ||
           reg.vehicle_map != nullptr ||
           reg.session != nullptr;
}

namespace detail
{

std::optional<bool> try_scripted_confirm_yn( const char *source, const std::string &msg )
{
    IScriptedPromptDriver *driver = active_scripted_prompt_driver();
    if( driver == nullptr ) {
        return std::nullopt;
    }
    ScriptedPromptCall call;
    call.kind = ScriptedPromptKind::confirm_yn;
    call.source = source != nullptr ? source : "";
    call.message = msg;
    call.allow_cancel = true;
    const ScriptedPromptDecision dec = driver->handle_prompt( call );
    if( !dec.handled ) {
        return std::nullopt;
    }
    return dec.accepted && !dec.cancelled;
}

std::optional<int> try_scripted_confirm_ynq( const char *source, const std::string &msg )
{
    IScriptedPromptDriver *driver = active_scripted_prompt_driver();
    if( driver == nullptr ) {
        return std::nullopt;
    }
    ScriptedPromptCall call;
    call.kind = ScriptedPromptKind::confirm_ynq;
    call.source = source != nullptr ? source : "";
    call.message = msg;
    call.allow_cancel = true;
    call.options = {
        { 0, "YES", "Yes", true },
        { 1, "NO", "No", true },
        { 2, "QUIT", "Quit", true }
    };
    const ScriptedPromptDecision dec = driver->handle_prompt( call );
    if( !dec.handled ) {
        return std::nullopt;
    }
    if( dec.cancelled || dec.selected_id == "QUIT" || dec.selected_retval == 2 ) {
        return 2;
    }
    if( dec.selected_id == "NO" || dec.selected_retval == 1 ) {
        return 1;
    }
    if( dec.accepted || dec.selected_id == "YES" || dec.selected_retval == 0 ) {
        return 0;
    }
    return 2;
}

bool try_scripted_notify( const char *source, const std::string &msg )
{
    IScriptedPromptDriver *driver = active_scripted_prompt_driver();
    if( driver == nullptr ) {
        return false;
    }
    ScriptedPromptCall call;
    call.kind = ScriptedPromptKind::popup_info;
    call.source = source != nullptr ? source : "";
    call.message = msg;
    call.allow_cancel = true;
    return driver->handle_prompt( call ).handled;
}

std::optional<int> try_scripted_choose_menu(
    const char *source, const PromptMenuConfig &config,
    const std::vector<PromptMenuOption> &options )
{
    IScriptedPromptDriver *driver = active_scripted_prompt_driver();
    if( driver == nullptr ) {
        return std::nullopt;
    }
    ScriptedPromptCall call;
    call.kind = ScriptedPromptKind::choose_option;
    call.source = source != nullptr ? source : "";
    if( !config.title.empty() && !config.text.empty() ) {
        call.title = config.title + "\n" + config.text;
    } else {
        call.title = config.title.empty() ? config.text : config.title;
    }
    call.message = config.text;
    call.allow_cancel = config.allow_cancel;
    call.options = to_scripted_options( options );
    const ScriptedPromptDecision dec = driver->handle_prompt( call );
    if( !dec.handled ) {
        return std::nullopt;
    }
    return validate_scripted_choice( dec, call.options );
}

std::optional<int> try_scripted_choose_labels(
    const char *source, const std::string &title,
    const std::vector<std::string> &labels,
    const std::vector<std::string> &ids, const bool allow_cancel )
{
    IScriptedPromptDriver *driver = active_scripted_prompt_driver();
    if( driver == nullptr ) {
        return std::nullopt;
    }
    ScriptedPromptCall call;
    call.kind = ScriptedPromptKind::choose_option;
    call.source = source != nullptr ? source : "";
    call.title = title;
    call.allow_cancel = allow_cancel;
    call.options.reserve( labels.size() );
    for( std::size_t idx = 0; idx < labels.size(); ++idx ) {
        std::string id = ( idx < ids.size() && !ids[idx].empty() )
                         ? ids[idx]
                         : std::to_string( idx );
        call.options.push_back( { static_cast<int>( idx ), std::move( id ), labels[idx], true } );
    }
    const ScriptedPromptDecision dec = driver->handle_prompt( call );
    if( !dec.handled ) {
        return std::nullopt;
    }
    return validate_scripted_choice( dec, call.options );
}

std::optional<std::string> try_scripted_text_input(
    const char *source, const std::string &prompt,
    const std::string &default_val, bool &handled )
{
    IScriptedPromptDriver *driver = active_scripted_prompt_driver();
    if( driver == nullptr ) {
        handled = false;
        return std::nullopt;
    }
    handled = true;
    ScriptedPromptCall call;
    call.kind = ScriptedPromptKind::text_input;
    call.source = source != nullptr ? source : "";
    call.title = prompt;
    call.allow_cancel = true;
    call.default_text = default_val;
    const ScriptedPromptDecision dec = driver->handle_prompt( call );
    if( !dec.handled || dec.cancelled || !dec.accepted ) {
        return std::nullopt;
    }
    return dec.text_value;
}

std::optional<int> try_scripted_int_input(
    const char *source, const std::string &prompt,
    const double default_number, bool &handled )
{
    IScriptedPromptDriver *driver = active_scripted_prompt_driver();
    if( driver == nullptr ) {
        handled = false;
        return std::nullopt;
    }
    handled = true;
    ScriptedPromptCall call;
    call.kind = ScriptedPromptKind::number_input;
    call.source = source != nullptr ? source : "";
    call.title = prompt;
    call.allow_cancel = true;
    call.default_number = default_number;
    const ScriptedPromptDecision dec = driver->handle_prompt( call );
    if( !dec.handled || dec.cancelled || !dec.accepted ) {
        return std::nullopt;
    }
    if( !std::isfinite( dec.number_value ) ||
        dec.number_value < static_cast<double>( INT_MIN ) ||
        dec.number_value > static_cast<double>( INT_MAX ) ) {
        return std::nullopt;
    }
    return static_cast<int>( std::llround( dec.number_value ) );
}

int non_interactive_menu_fallback(
    const PromptMenuConfig &config, const std::vector<PromptMenuOption> &options )
{
    if( config.fallback_retval.has_value() ) {
        return *config.fallback_retval;
    }
    if( config.allow_cancel ) {
        return PROMPT_CANCEL;
    }
    for( const PromptMenuOption &opt : options ) {
        if( !opt.is_header && opt.enabled ) {
            return opt.retval;
        }
    }
    return PROMPT_CANCEL;
}

int non_interactive_label_fallback(
    const std::vector<std::string> &labels, const bool allow_cancel )
{
    if( allow_cancel || labels.empty() ) {
        return PROMPT_CANCEL;
    }
    return 0;
}

} // namespace detail

} // namespace ccb::sim::prompts
