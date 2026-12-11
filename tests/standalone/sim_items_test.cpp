#include <cassert>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "core/arch_layer.h"
#include "protocol/commands.h"
#include "protocol/handles.h"
#include "protocol/play_commands.h"
#include "protocol/ui_model.h"
#include "protocol/world_view.h"
#include "sim/control/prompt_queue.h"
#include "sim/items/item_ops.h"
#include "sim/items/item_ref.h"

namespace
{

class mock_item_world final : public ccb::sim::items::item_world_iface
{
    public:
        struct actor_entry {
            ccb::protocol::actor_handle handle;
            ccb::protocol::world_coord pos;
        };

        void add_actor( const ccb::protocol::actor_handle handle,
                        const ccb::protocol::world_coord &pos ) {
            actors_.push_back( { handle, pos } );
        }

        void set_fail_message( std::string msg ) {
            fail_message_ = std::move( msg );
            should_fail_ = true;
        }

        void clear_failure() {
            fail_message_.clear();
            should_fail_ = false;
        }

        std::optional<ccb::protocol::world_coord> actor_pos(
            const ccb::protocol::actor_handle actor ) const override {
            for( const actor_entry &entry : actors_ ) {
                if( entry.handle == actor ) {
                    return entry.pos;
                }
            }
            return std::nullopt;
        }

        bool pickup_item( const ccb::protocol::actor_handle actor,
                          const ccb::protocol::world_coord &source,
                          const std::string &item_id,
                          const int count,
                          std::string &out_error ) override {
            if( should_fail_ ) {
                out_error = fail_message_;
                return false;
            }
            last_actor = actor;
            last_source = source;
            last_item_id = item_id;
            last_count = count;
            ++pickup_calls;
            return true;
        }

        bool drop_item( const ccb::protocol::actor_handle actor,
                        const std::string &item_id,
                        const int count,
                        std::string &out_error ) override {
            if( should_fail_ ) {
                out_error = fail_message_;
                return false;
            }
            last_actor = actor;
            last_item_id = item_id;
            last_count = count;
            ++drop_calls;
            return true;
        }

        bool wear_item( const ccb::protocol::actor_handle actor,
                        const std::string &item_id,
                        const bool wear,
                        std::string &out_error ) override {
            if( should_fail_ ) {
                out_error = fail_message_;
                return false;
            }
            last_actor = actor;
            last_item_id = item_id;
            last_wear = wear;
            ++wear_calls;
            return true;
        }

        bool wield_item( const ccb::protocol::actor_handle actor,
                         const std::string &item_id,
                         std::string &out_error ) override {
            if( should_fail_ ) {
                out_error = fail_message_;
                return false;
            }
            last_actor = actor;
            last_item_id = item_id;
            ++wield_calls;
            return true;
        }

        bool use_item( const ccb::protocol::actor_handle actor,
                       const std::string &item_id,
                       const ccb::protocol::world_target &target,
                       std::string &out_error ) override {
            if( should_fail_ ) {
                out_error = fail_message_;
                return false;
            }
            last_actor = actor;
            last_item_id = item_id;
            last_target = target;
            ++use_calls;
            return true;
        }

        int total_calls() const noexcept {
            return pickup_calls + drop_calls + wear_calls + wield_calls + use_calls;
        }

        int pickup_calls = 0;
        int drop_calls = 0;
        int wear_calls = 0;
        int wield_calls = 0;
        int use_calls = 0;
        ccb::protocol::actor_handle last_actor;
        ccb::protocol::world_coord last_source;
        std::string last_item_id;
        int last_count = 0;
        bool last_wear = false;
        ccb::protocol::world_target last_target;

    private:
        std::vector<actor_entry> actors_;
        bool should_fail_ = false;
        std::string fail_message_;
};

void test_validation_and_unsupported()
{
    mock_item_world world;
    const ccb::protocol::actor_handle avatar{ 11 };
    const ccb::protocol::actor_handle missing{ 99 };
    const ccb::protocol::world_coord origin{ 4, 5, 0 };
    world.add_actor( avatar, origin );
    ccb::sim::prompt_queue prompts;

    const auto unsupported_res = ccb::sim::items::execute_item_command( {
        1,
        avatar,
        ccb::protocol::command_authority::player,
        ccb::protocol::move_rel_cmd{ 1, 0, 0 }
    }, world, prompts );
    assert( !unsupported_res.status.ok() );
    assert( unsupported_res.status.code == ccb::core::status_code::unsupported );
    assert( unsupported_res.prompt_id == 0 );
    assert( world.total_calls() == 0 );
    assert( prompts.empty() );

    const auto invalid_actor_res = ccb::sim::items::execute_item_command( {
        2,
        ccb::protocol::actor_handle{},
        ccb::protocol::command_authority::player,
        ccb::protocol::wield_item_cmd{ "crowbar" }
    }, world, prompts );
    assert( !invalid_actor_res.status.ok() );
    assert( invalid_actor_res.status.code == ccb::core::status_code::invalid_argument );

    const auto empty_pickup = ccb::sim::items::execute_item_command( {
        3,
        avatar,
        ccb::protocol::command_authority::player,
        ccb::protocol::pickup_items_cmd{ origin, "", 1 }
    }, world, prompts );
    assert( empty_pickup.status.code == ccb::core::status_code::invalid_argument );

    const auto bad_count_pickup = ccb::sim::items::execute_item_command( {
        4,
        avatar,
        ccb::protocol::command_authority::player,
        ccb::protocol::pickup_items_cmd{ origin, "rock", 0 }
    }, world, prompts );
    assert( bad_count_pickup.status.code == ccb::core::status_code::invalid_argument );

    const auto bad_count_drop = ccb::sim::items::execute_item_command( {
        5,
        avatar,
        ccb::protocol::command_authority::player,
        ccb::protocol::drop_item_cmd{ "rock", -2 }
    }, world, prompts );
    assert( bad_count_drop.status.code == ccb::core::status_code::invalid_argument );

    const auto empty_wear = ccb::sim::items::execute_item_command( {
        6,
        avatar,
        ccb::protocol::command_authority::player,
        ccb::protocol::wear_item_cmd{ "", true }
    }, world, prompts );
    assert( empty_wear.status.code == ccb::core::status_code::invalid_argument );

    const auto empty_wield = ccb::sim::items::execute_item_command( {
        7,
        avatar,
        ccb::protocol::command_authority::player,
        ccb::protocol::wield_item_cmd{ "" }
    }, world, prompts );
    assert( empty_wield.status.code == ccb::core::status_code::invalid_argument );

    const auto empty_use = ccb::sim::items::execute_item_command( {
        8,
        avatar,
        ccb::protocol::command_authority::player,
        ccb::protocol::use_item_cmd{ "", std::monostate{} }
    }, world, prompts );
    assert( empty_use.status.code == ccb::core::status_code::invalid_argument );

    const auto missing_actor_res = ccb::sim::items::execute_item_command( {
        9,
        missing,
        ccb::protocol::command_authority::player,
        ccb::protocol::wield_item_cmd{ "crowbar" }
    }, world, prompts );
    assert( missing_actor_res.status.code == ccb::core::status_code::not_found );
    assert( world.total_calls() == 0 );
    assert( prompts.empty() );
}

void test_successful_item_commands_and_failures()
{
    mock_item_world world;
    const ccb::protocol::actor_handle avatar{ 22 };
    const ccb::protocol::world_coord origin{ 10, 12, 0 };
    const ccb::protocol::world_coord pile{ 11, 12, 0 };
    world.add_actor( avatar, origin );
    ccb::sim::prompt_queue prompts;

    const auto pickup_res = ccb::sim::items::execute_item_command( {
        10,
        avatar,
        ccb::protocol::command_authority::player,
        ccb::protocol::pickup_items_cmd{ pile, "clean_water", 3 }
    }, world, prompts );
    assert( pickup_res.status.ok() );
    assert( pickup_res.prompt_id == 0 );
    assert( world.pickup_calls == 1 );
    assert( world.last_actor == avatar );
    assert( world.last_source == pile );
    assert( world.last_item_id == "clean_water" );
    assert( world.last_count == 3 );
    assert( pickup_res.events.size() == 1 );
    assert( pickup_res.events[0].kind == ccb::protocol::world_event_kind::tile_changed );
    assert( pickup_res.events[0].to_pos == pile );

    const auto drop_res = ccb::sim::items::execute_item_command( {
        11,
        avatar,
        ccb::protocol::command_authority::player,
        ccb::protocol::drop_item_cmd{ "scrap", 2 }
    }, world, prompts );
    assert( drop_res.status.ok() );
    assert( world.drop_calls == 1 );
    assert( world.last_item_id == "scrap" );
    assert( world.last_count == 2 );
    assert( drop_res.events.size() == 1 );
    assert( drop_res.events[0].kind == ccb::protocol::world_event_kind::tile_changed );

    const auto wear_res = ccb::sim::items::execute_item_command( {
        12,
        avatar,
        ccb::protocol::command_authority::player,
        ccb::protocol::wear_item_cmd{ "backpack", true }
    }, world, prompts );
    assert( wear_res.status.ok() );
    assert( world.wear_calls == 1 );
    assert( world.last_item_id == "backpack" );
    assert( world.last_wear );

    const auto wield_res = ccb::sim::items::execute_item_command( {
        13,
        avatar,
        ccb::protocol::command_authority::player,
        ccb::protocol::wield_item_cmd{ "crowbar" }
    }, world, prompts );
    assert( wield_res.status.ok() );
    assert( world.wield_calls == 1 );
    assert( world.last_item_id == "crowbar" );

    const auto use_res = ccb::sim::items::execute_item_command( {
        14,
        avatar,
        ccb::protocol::command_authority::player,
        ccb::protocol::use_item_cmd{ "bandage", ccb::protocol::world_target{ avatar } }
    }, world, prompts );
    assert( use_res.status.ok() );
    assert( world.use_calls == 1 );
    assert( world.last_item_id == "bandage" );
    assert( std::holds_alternative<ccb::protocol::actor_handle>( world.last_target ) );
    assert( std::get<ccb::protocol::actor_handle>( world.last_target ) == avatar );
    assert( prompts.empty() );

    world.set_fail_message( "Inventory is full" );
    const auto failed_pickup = ccb::sim::items::execute_item_command( {
        15,
        avatar,
        ccb::protocol::command_authority::player,
        ccb::protocol::pickup_items_cmd{ pile, "anvil", 1 }
    }, world, prompts );
    assert( !failed_pickup.status.ok() );
    assert( failed_pickup.status.code == ccb::core::status_code::precondition_failed );
    assert( failed_pickup.status.message == "Inventory is full" );
    assert( failed_pickup.prompt_id == 0 );
    assert( failed_pickup.events.empty() );
}

void test_ambiguous_queries_enqueue_non_blocking_prompt()
{
    mock_item_world world;
    const ccb::protocol::actor_handle avatar{ 33 };
    const ccb::protocol::world_coord origin{ 1, 2, 0 };
    const ccb::protocol::world_coord pile{ 2, 2, 0 };
    world.add_actor( avatar, origin );
    ccb::sim::prompt_queue prompts;

    const auto q_res = ccb::sim::items::execute_item_command( {
        20,
        avatar,
        ccb::protocol::command_authority::player,
        ccb::protocol::pickup_items_cmd{ pile, "?", 1 }
    }, world, prompts );
    assert( q_res.status.ok() );
    assert( q_res.prompt_id == 1 );
    assert( world.total_calls() == 0 );
    assert( prompts.size() == 1 );
    assert( prompts.pending()[0].prompt_id == 1 );
    assert( prompts.pending()[0].kind == ccb::protocol::prompt_kind::choose_option );
    assert( q_res.events.size() == 1 );
    assert( q_res.events[0].seq == 20 );
    assert( q_res.events[0].kind == ccb::protocol::world_event_kind::prompt_opened );
    assert( std::get<ccb::protocol::actor_handle>( q_res.events[0].actor ) == avatar );
    assert( q_res.events[0].from_pos == origin );

    const auto resolve_q = prompts.resolve( {
        q_res.prompt_id, true, "crowbar", "", 0, {}
    } );
    assert( resolve_q.ok() );
    assert( prompts.empty() );

    const auto amb_bare = ccb::sim::items::execute_item_command( {
        21,
        avatar,
        ccb::protocol::command_authority::player,
        ccb::protocol::drop_item_cmd{ "ambiguous:", 1 }
    }, world, prompts );
    assert( amb_bare.status.ok() );
    assert( amb_bare.prompt_id == 2 );
    assert( world.total_calls() == 0 );
    assert( prompts.size() == 1 );
    assert( prompts.pending()[0].kind == ccb::protocol::prompt_kind::choose_option );
    assert( amb_bare.events.size() == 1 );
    assert( amb_bare.events[0].kind == ccb::protocol::world_event_kind::prompt_opened );

    const auto amb_list = ccb::sim::items::execute_item_command( {
        22,
        avatar,
        ccb::protocol::command_authority::player,
        ccb::protocol::use_item_cmd{ "ambiguous:knife, shiv", std::monostate{} }
    }, world, prompts );
    assert( amb_list.status.ok() );
    assert( amb_list.prompt_id == 3 );
    assert( world.total_calls() == 0 );
    assert( prompts.size() == 2 );
    assert( prompts.pending()[1].kind == ccb::protocol::prompt_kind::choose_option );
    assert( prompts.pending()[1].options.size() == 2 );
    assert( prompts.pending()[1].options[0].id == "knife" );
    assert( prompts.pending()[1].options[1].id == "shiv" );
    assert( amb_list.events.size() == 1 );
    assert( amb_list.events[0].kind == ccb::protocol::world_event_kind::prompt_opened );

    const auto resolve_amb = prompts.resolve( {
        amb_list.prompt_id, true, "shiv", "", 0, {}
    } );
    assert( resolve_amb.ok() );
}

void test_item_ref_ownership_and_equality()
{
    using ccb::sim::items::CharacterOwner;
    using ccb::sim::items::ContainerOwner;
    using ccb::sim::items::ItemOwnerKind;
    using ccb::sim::items::ItemRef;
    using ccb::sim::items::MapOwner;
    using ccb::sim::items::VehicleOwner;

    const ItemRef empty_ref;
    assert( empty_ref.kind() == ItemOwnerKind::invalid );
    assert( !empty_ref.has_uid() );
    assert( !empty_ref.is_valid() );

    const ItemRef char_ref = ItemRef::on_character( 42, 1001 );
    assert( char_ref.kind() == ItemOwnerKind::character );
    assert( char_ref.has_uid() );
    assert( char_ref.is_valid() );
    assert( std::get<CharacterOwner>( char_ref.owner ).character_id == 42 );
    assert( char_ref == ItemRef::on_character( 42, 1001 ) );
    assert( char_ref != ItemRef::on_character( 42, 1002 ) );
    assert( char_ref != ItemRef::on_character( 43, 1001 ) );

    const ItemRef char_zero_uid = ItemRef::on_character( 42, 0 );
    assert( char_zero_uid.kind() == ItemOwnerKind::character );
    assert( !char_zero_uid.has_uid() );
    assert( !char_zero_uid.is_valid() );

    const ItemRef map_ref = ItemRef::on_map( { 12, -5, 1 }, 2002 );
    assert( map_ref.kind() == ItemOwnerKind::map );
    assert( map_ref.has_uid() );
    assert( map_ref.is_valid() );
    assert( std::get<MapOwner>( map_ref.owner ).abs_pos == ( ccb::protocol::world_coord{ 12, -5, 1 } ) );
    assert( map_ref != char_ref );

    const ItemRef veh_cargo = ItemRef::on_vehicle( 500, 501, 3, 3003, false );
    assert( veh_cargo.kind() == ItemOwnerKind::vehicle );
    assert( veh_cargo.has_uid() );
    assert( veh_cargo.is_valid() );
    assert( std::get<VehicleOwner>( veh_cargo.owner ).vehicle_uid == 500 );
    assert( std::get<VehicleOwner>( veh_cargo.owner ).part_uid == 501 );
    assert( std::get<VehicleOwner>( veh_cargo.owner ).part_index == 3 );
    assert( !std::get<VehicleOwner>( veh_cargo.owner ).is_base_item );

    const ItemRef veh_base = ItemRef::on_vehicle( 500, 501, 3, 0, true );
    assert( veh_base.kind() == ItemOwnerKind::vehicle );
    assert( !veh_base.has_uid() );
    assert( veh_base.is_valid() );
    assert( veh_base != veh_cargo );

    const ItemRef cont_ref = ItemRef::in_container( 9001, 9002 );
    assert( cont_ref.kind() == ItemOwnerKind::container );
    assert( cont_ref.has_uid() );
    assert( cont_ref.is_valid() );
    assert( std::get<ContainerOwner>( cont_ref.owner ).parent_item_uid == 9001 );
    assert( cont_ref != map_ref );
}

} // namespace

int main()
{
    test_validation_and_unsupported();
    test_successful_item_commands_and_failures();
    test_ambiguous_queries_enqueue_non_blocking_prompt();
    test_item_ref_ownership_and_equality();
    return 0;
}
