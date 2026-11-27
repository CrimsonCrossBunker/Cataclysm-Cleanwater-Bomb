#pragma once
#ifndef CATA_SRC_PROTOCOL_COMMAND_H
#define CATA_SRC_PROTOCOL_COMMAND_H

#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "protocol/commands.h"
#include "protocol/handles.h"

namespace ccb::protocol
{

struct ActorRef {
    entity_ref entity;
    std::uint64_t control_generation = 0;

    static constexpr ActorRef from_character( const int char_id,
            const std::uint64_t generation = 0 ) noexcept {
        return ActorRef{ entity_ref::from_character( char_id ), generation };
    }

    static constexpr ActorRef from_monster( const std::uint64_t uid,
            const std::uint64_t generation = 0 ) noexcept {
        return ActorRef{ entity_ref::from_monster( uid ), generation };
    }

    static constexpr ActorRef from_actor_handle( const actor_handle handle,
            const std::uint64_t generation = 0 ) noexcept {
        if( !handle.is_valid() || handle.value == 0 ) {
            return ActorRef{};
        }
        return ActorRef{
            entity_ref::from_raw( entity_kind::character, static_cast<std::uint64_t>( handle.value ) ),
            generation
        };
    }

    constexpr bool is_valid() const noexcept {
        return entity.is_valid();
    }

    constexpr bool operator==( const ActorRef &other ) const noexcept {
        return entity == other.entity && control_generation == other.control_generation;
    }

    constexpr bool operator!=( const ActorRef &other ) const noexcept {
        return !( *this == other );
    }
};

enum class ChoiceKind : std::uint8_t {
    confirm = 0,
    select_one,
    select_many,
    target_coord,
    integer_input,
    text_input
};

struct ChoiceOption {
    std::string id;
    std::string label;
    bool enabled = true;

    bool operator==( const ChoiceOption &other ) const noexcept;
    bool operator!=( const ChoiceOption &other ) const noexcept;
};

struct ChoiceSpec {
    std::string choice_id;
    ChoiceKind kind = ChoiceKind::confirm;
    std::string prompt_key;
    std::string prompt_fallback;
    std::vector<ChoiceOption> options;
    std::optional<world_coord> suggested_target;
    bool allow_cancel = true;

    bool operator==( const ChoiceSpec &other ) const noexcept;
    bool operator!=( const ChoiceSpec &other ) const noexcept;
};

enum class CommandStatus : std::uint8_t {
    applied = 0,
    rejected,
    need_choice
};

struct CommandResult {
    CommandStatus status = CommandStatus::applied;
    std::string reason_code;
    std::string detail;
    std::optional<ChoiceSpec> choice;
    std::int64_t moves_spent = 0;

    static CommandResult applied( std::int64_t spent = 0 );
    static CommandResult rejected( std::string code, std::string msg = {} );
    static CommandResult need_choice( ChoiceSpec spec );

    bool operator==( const CommandResult &other ) const noexcept;
    bool operator!=( const CommandResult &other ) const noexcept;
};

struct WalkMoveCmd {
    int dx = 0;
    int dy = 0;
    int dz = 0;
    bool allow_danger = false;
    bool allow_theft = false;
    bool allow_swimming = false;
    bool allow_dismount = false;
    std::optional<world_coord> destination;
    std::vector<std::int64_t> theft_vehicles;

    bool operator==( const WalkMoveCmd &other ) const noexcept;
    bool operator!=( const WalkMoveCmd &other ) const noexcept;
};

struct PickupItemEntry {
    std::int64_t item_uid = 0;
    world_coord pos;
    int quantity = 0;

    bool operator==( const PickupItemEntry &other ) const noexcept;
    bool operator!=( const PickupItemEntry &other ) const noexcept;
};

struct PickupCmd {
    std::vector<PickupItemEntry> items;
    bool autopickup = false;

    bool operator==( const PickupCmd &other ) const noexcept;
    bool operator!=( const PickupCmd &other ) const noexcept;
};

struct ItemSourceRef {
    std::string kind;
    world_coord position;
    std::vector<std::int64_t> path;
    std::int64_t vehicle = 0;
    std::int64_t cargo = 0;

    bool operator==( const ItemSourceRef &other ) const noexcept;
    bool operator!=( const ItemSourceRef &other ) const noexcept;
};

enum class ThrowMethod : std::uint8_t {
    hand = 0,
    sling
};

struct ThrowCmd {
    ThrowMethod method = ThrowMethod::hand;
    world_coord origin;
    std::optional<world_coord> target;
    std::optional<world_coord> blind_from;
    ItemSourceRef item;
    std::int64_t wielded = 0;
    std::int64_t peek_request = 0;
    bool allow_theft = false;
    std::optional<std::string> disposition_action;
    std::int64_t disposition_container = 0;
    std::int64_t disposition_pocket = 0;

    bool operator==( const ThrowCmd &other ) const noexcept;
    bool operator!=( const ThrowCmd &other ) const noexcept;
};

struct SpellComponentChoice {
    std::string type_id;
    int count = 0;
    std::string usage_from;

    bool operator==( const SpellComponentChoice &other ) const noexcept;
    bool operator!=( const SpellComponentChoice &other ) const noexcept;
};

struct CastSpellCmd {
    std::string spell_id;
    std::optional<world_coord> target;
    std::vector<SpellComponentChoice> components;
    std::vector<SpellComponentChoice> tools;

    bool operator==( const CastSpellCmd &other ) const noexcept;
    bool operator!=( const CastSpellCmd &other ) const noexcept;
};

enum class MeleeActionKind : std::uint8_t {
    strike = 0,
    reach,
    technique
};

struct MeleeAttackCmd {
    MeleeActionKind action = MeleeActionKind::strike;
    world_coord origin;
    world_coord target;
    std::string technique;
    bool allow_collateral = false;

    bool operator==( const MeleeAttackCmd &other ) const noexcept;
    bool operator!=( const MeleeAttackCmd &other ) const noexcept;
};

struct FirearmActionCmd {
    std::string action;
    std::int64_t weapon = 0;
    std::uint32_t bionic = 0;
    std::int64_t request = 0;
    std::string mode;
    int burst_rounds = 0;
    std::optional<ItemSourceRef> ammo;
    world_coord origin;
    world_coord target;

    bool operator==( const FirearmActionCmd &other ) const noexcept;
    bool operator!=( const FirearmActionCmd &other ) const noexcept;
};

using WorldCommandPayload =
    std::variant<WalkMoveCmd, PickupCmd, ThrowCmd, CastSpellCmd, MeleeAttackCmd, FirearmActionCmd>;

struct WorldCommand {
    std::uint64_t sequence = 0;
    ActorRef actor;
    command_authority authority = command_authority::player;
    WorldCommandPayload payload;

    const char *kind_name() const noexcept;
    bool operator==( const WorldCommand &other ) const noexcept;
    bool operator!=( const WorldCommand &other ) const noexcept;
};

std::string to_json( const WorldCommand &cmd );
std::optional<WorldCommand> world_command_from_json(
    const std::string &json, std::string *error = nullptr );

std::string to_json( const CommandResult &result );
std::optional<CommandResult> command_result_from_json(
    const std::string &json, std::string *error = nullptr );

} // namespace ccb::protocol

#endif // CATA_SRC_PROTOCOL_COMMAND_H
