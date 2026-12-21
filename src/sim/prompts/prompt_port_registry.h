#pragma once
#ifndef CATA_SRC_SIM_PROMPTS_PROMPT_PORT_REGISTRY_H
#define CATA_SRC_SIM_PROMPTS_PROMPT_PORT_REGISTRY_H

#include <atomic>

#include "sim/prompts/camp_mission_prompt_port.h"
#include "sim/prompts/combat_prompt_port.h"
#include "sim/prompts/dialogue_prompt_port.h"
#include "sim/prompts/gameplay_bridge_port.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/prompts/iexamine_prompt_port.h"
#include "sim/prompts/inventory_prompt_port.h"
#include "sim/prompts/item_prompt_port.h"
#include "sim/prompts/movement_prompt_port.h"
#include "sim/prompts/scripting_prompt_port.h"
#include "sim/prompts/session_prompt_port.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "sim/session/sim_ui_marshal_port.h"

namespace ccb::sim::prompts
{

struct PromptPortRegistryTable {
    IScriptedPromptDriver *scripted_driver = nullptr;
    ICombatPromptPort *combat = nullptr;
    IMovementPromptPort *movement = nullptr;
    IItemPromptPort *item = nullptr;
    IIexaminePromptPort *iexamine = nullptr;
    IDialoguePromptPort *dialogue = nullptr;
    IGameplayPromptPort *gameplay = nullptr;
    IGameplayBridgePort *gameplay_bridge = nullptr;
    ICampMissionPromptPort *camp_mission = nullptr;
    IScriptingPromptPort *scripting = nullptr;
    IInventoryPromptPort *inventory = nullptr;
    IVehicleMapPromptPort *vehicle_map = nullptr;
    ISessionPromptPort *session = nullptr;
};

PromptPortRegistryTable &prompt_port_registry() noexcept;
std::atomic<void *> &save_writer_backend_slot() noexcept;
PromptPortRegistryTable current_prompt_ports() noexcept;
void register_prompt_ports( const PromptPortRegistryTable &table ) noexcept;
void reset_prompt_ports() noexcept;

class ScopedPromptPorts
{
    public:
        explicit ScopedPromptPorts( const PromptPortRegistryTable &next ) noexcept;
        ~ScopedPromptPorts() noexcept;

        ScopedPromptPorts( const ScopedPromptPorts & ) = delete;
        ScopedPromptPorts &operator=( const ScopedPromptPorts & ) = delete;

    private:
        PromptPortRegistryTable prev_;
};

void register_combat_prompt_port( ICombatPromptPort *port ) noexcept;
ICombatPromptPort *combat_prompt_port() noexcept;

void register_movement_prompt_port( IMovementPromptPort *port ) noexcept;
IMovementPromptPort *movement_prompt_port() noexcept;

void register_item_prompt_port( IItemPromptPort *port ) noexcept;
IItemPromptPort *item_prompt_port() noexcept;

void register_iexamine_prompt_port( IIexaminePromptPort *port ) noexcept;
IIexaminePromptPort *iexamine_prompt_port() noexcept;

void register_dialogue_prompt_port( IDialoguePromptPort *port ) noexcept;
IDialoguePromptPort *dialogue_prompt_port() noexcept;

void register_gameplay_prompt_port( IGameplayPromptPort *port ) noexcept;
IGameplayPromptPort *gameplay_prompt_port() noexcept;

void register_gameplay_bridge_port( IGameplayBridgePort *port ) noexcept;
IGameplayBridgePort *gameplay_bridge_port() noexcept;

void register_camp_mission_prompt_port( ICampMissionPromptPort *port ) noexcept;
ICampMissionPromptPort *camp_mission_prompt_port() noexcept;

void register_scripting_prompt_port( IScriptingPromptPort *port ) noexcept;
IScriptingPromptPort *scripting_prompt_port() noexcept;

void register_inventory_prompt_port( IInventoryPromptPort *port ) noexcept;
IInventoryPromptPort *inventory_prompt_port() noexcept;

void register_vehicle_map_prompt_port( IVehicleMapPromptPort *port ) noexcept;
IVehicleMapPromptPort *vehicle_map_prompt_port() noexcept;

void register_session_prompt_port( ISessionPromptPort *port ) noexcept;
ISessionPromptPort *session_prompt_port() noexcept;

void reset_all_prompt_ports() noexcept;
bool has_interactive_prompt_ports() noexcept;

namespace detail
{

template<typename Fn>
auto ui_call( Fn &&fn ) -> decltype( fn() )
{
    return ccb::sim::session::marshal_to_ui_if_on_sim( std::forward<Fn>( fn ) );
}

std::optional<bool> try_scripted_confirm_yn( const char *source, const std::string &msg );
std::optional<int> try_scripted_confirm_ynq( const char *source, const std::string &msg );
bool try_scripted_notify( const char *source, const std::string &msg );
std::optional<int> try_scripted_choose_menu(
    const char *source, const PromptMenuConfig &config,
    const std::vector<PromptMenuOption> &options );
std::optional<int> try_scripted_choose_labels(
    const char *source, const std::string &title,
    const std::vector<std::string> &labels,
    const std::vector<std::string> &ids, bool allow_cancel );
std::optional<std::string> try_scripted_text_input(
    const char *source, const std::string &prompt,
    const std::string &default_val, bool &handled );
std::optional<int> try_scripted_int_input(
    const char *source, const std::string &prompt,
    double default_number, bool &handled );
int non_interactive_menu_fallback(
    const PromptMenuConfig &config, const std::vector<PromptMenuOption> &options );
int non_interactive_label_fallback(
    const std::vector<std::string> &labels, bool allow_cancel );

} // namespace detail

} // namespace ccb::sim::prompts

#endif // CATA_SRC_SIM_PROMPTS_PROMPT_PORT_REGISTRY_H
