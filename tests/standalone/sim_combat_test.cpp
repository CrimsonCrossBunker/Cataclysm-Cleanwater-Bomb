#include <cassert>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "core/arch_layer.h"
#include "protocol/commands.h"
#include "protocol/handles.h"
#include "protocol/play_commands.h"
#include "protocol/world_view.h"
#include "sim/combat/combat_ops.h"
#include "sim/creatures/body/creature_body_port.h"

namespace
{

class mock_body_port final : public ccb::sim::body::creature_body_iface
{
    public:
        void set_parts(
            const ccb::protocol::entity_handle target,
            std::vector<ccb::sim::body::body_part_state> parts ) {
            entities_[target.id] = std::move( parts );
        }

        std::vector<ccb::sim::body::body_part_state> read_parts(
            const ccb::protocol::entity_handle target ) const override {
            const auto it = entities_.find( target.id );
            if( it == entities_.end() ) {
                return {};
            }
            return it->second;
        }

        ccb::sim::body::damage_application_result apply_damage(
            const ccb::protocol::entity_handle target,
            const std::string &preferred_part_id,
            const int raw_damage ) override {
            ++apply_damage_calls_;
            last_preferred_part_ = preferred_part_id;
            last_raw_damage_ = raw_damage;

            const auto it = entities_.find( target.id );
            if( it == entities_.end() || it->second.empty() ) {
                return {};
            }

            std::vector<ccb::sim::body::body_part_state> &parts = it->second;
            ccb::sim::body::body_part_state *chosen = nullptr;
            if( !preferred_part_id.empty() ) {
                for( ccb::sim::body::body_part_state &part : parts ) {
                    if( part.part_id == preferred_part_id && !part.broken() ) {
                        chosen = &part;
                        break;
                    }
                }
            }
            if( chosen == nullptr ) {
                for( ccb::sim::body::body_part_state &part : parts ) {
                    if( !part.broken() ) {
                        chosen = &part;
                        break;
                    }
                }
            }
            if( chosen == nullptr ) {
                chosen = &parts.front();
            }

            const int clamped_damage = raw_damage > 0 ? raw_damage : 0;
            const int before_hp = chosen->hp > 0 ? chosen->hp : 0;
            const int applied = clamped_damage < before_hp ? clamped_damage : before_hp;
            chosen->hp -= clamped_damage;

            bool any_vital_alive = false;
            for( const ccb::sim::body::body_part_state &part : parts ) {
                if( part.tag == ccb::sim::body::body_part_tag::vital && !part.broken() ) {
                    any_vital_alive = true;
                    break;
                }
            }

            return ccb::sim::body::damage_application_result{
                true,
                !any_vital_alive,
                applied,
                chosen->part_id
            };
        }

        int apply_damage_calls() const noexcept {
            return apply_damage_calls_;
        }

        const std::string &last_preferred_part() const noexcept {
            return last_preferred_part_;
        }

        int last_raw_damage() const noexcept {
            return last_raw_damage_;
        }

    private:
        std::map<std::uint64_t, std::vector<ccb::sim::body::body_part_state>> entities_;
        int apply_damage_calls_ = 0;
        std::string last_preferred_part_;
        int last_raw_damage_ = 0;
};

class mock_combat_world final : public ccb::sim::combat::combat_world_iface
{
    public:
        void set_actor_pos(
            const ccb::protocol::actor_handle actor,
            const ccb::protocol::world_coord &pos ) {
            actors_[actor.value] = pos;
        }

        void set_next_resolution( ccb::sim::combat::attack_resolution_info info ) {
            next_resolution_ = std::move( info );
        }

        std::optional<ccb::protocol::world_coord> actor_pos(
            const ccb::protocol::actor_handle actor ) const override {
            const auto it = actors_.find( actor.value );
            if( it == actors_.end() ) {
                return std::nullopt;
            }
            return it->second;
        }

        ccb::sim::combat::attack_resolution_info resolve_melee(
            const ccb::protocol::actor_handle /*actor*/,
            const ccb::protocol::world_coord & /*target*/,
            const std::string &technique_id ) override {
            last_technique_ = technique_id;
            return next_resolution_;
        }

        ccb::sim::combat::attack_resolution_info resolve_fire(
            const ccb::protocol::actor_handle /*actor*/,
            const ccb::protocol::world_coord & /*target*/,
            const int burst ) override {
            last_burst_ = burst;
            return next_resolution_;
        }

        ccb::sim::combat::attack_resolution_info resolve_throw(
            const ccb::protocol::actor_handle /*actor*/,
            const std::string &item_id,
            const ccb::protocol::world_coord & /*target*/ ) override {
            last_thrown_item_ = item_id;
            return next_resolution_;
        }

        const std::string &last_technique() const noexcept {
            return last_technique_;
        }

        int last_burst() const noexcept {
            return last_burst_;
        }

        const std::string &last_thrown_item() const noexcept {
            return last_thrown_item_;
        }

    private:
        std::map<std::int64_t, ccb::protocol::world_coord> actors_;
        ccb::sim::combat::attack_resolution_info next_resolution_;
        std::string last_technique_;
        int last_burst_ = 0;
        std::string last_thrown_item_;
};

bool approx_equal( const float a, const float b ) noexcept
{
    return std::fabs( a - b ) < 1e-5f;
}

void test_body_capability_factor()
{
    using namespace ccb::sim::body;

    const std::vector<body_part_state> empty_parts;
    assert( approx_equal( compute_capability_factor( empty_parts, body_part_tag::locomotion ), 1.0f ) );

    const std::vector<body_part_state> parts{
        body_part_state{ "leg_l", body_part_tag::locomotion, 50, 100, 2.0f },
        body_part_state{ "leg_r", body_part_tag::locomotion, 100, 100, 1.0f },
        body_part_state{ "arm_l", body_part_tag::manipulator, 0, 80, 1.0f },
        body_part_state{ "arm_r", body_part_tag::manipulator, -10, 80, 1.0f },
        body_part_state{ "torso", body_part_tag::vital, 120, 100, 1.0f },
        body_part_state{ "zero_max", body_part_tag::sensor, 10, 0, 1.0f }
    };

    assert( parts[2].broken() );
    assert( parts[3].broken() );
    assert( !parts[0].broken() );

    const float loco = compute_capability_factor( parts, body_part_tag::locomotion );
    assert( approx_equal( loco, 2.0f / 3.0f ) );

    const float manip = compute_capability_factor( parts, body_part_tag::manipulator );
    assert( approx_equal( manip, 0.0f ) );

    const float vital = compute_capability_factor( parts, body_part_tag::vital );
    assert( approx_equal( vital, 1.0f ) );

    const float sensor = compute_capability_factor( parts, body_part_tag::sensor );
    assert( approx_equal( sensor, 1.0f ) );

    const float organ = compute_capability_factor( parts, body_part_tag::organ );
    assert( approx_equal( organ, 1.0f ) );
}

void test_combat_validation_and_miss()
{
    using namespace ccb::protocol;
    using namespace ccb::sim::combat;

    mock_combat_world world;
    mock_body_port body_port;

    const actor_handle attacker{ 10 };
    const world_coord attacker_pos{ 2, 3, 0 };
    const world_coord target_pos{ 3, 3, 0 };
    world.set_actor_pos( attacker, attacker_pos );

    const combat_op_result unsupported_res = execute_combat_command(
            play_command_envelope{ 1, attacker, command_authority::player, move_rel_cmd{ 1, 0, 0 } },
            world,
            body_port );
    assert( !unsupported_res.status.ok() );
    assert( unsupported_res.status.code == ccb::core::status_code::unsupported );
    assert( unsupported_res.events.empty() );

    const combat_op_result invalid_actor = execute_combat_command(
            play_command_envelope{ 2, actor_handle{}, command_authority::player, melee_attack_cmd{ target_pos, "" } },
            world,
            body_port );
    assert( !invalid_actor.status.ok() );
    assert( invalid_actor.status.code == ccb::core::status_code::invalid_argument );

    const combat_op_result missing_actor = execute_combat_command(
            play_command_envelope{ 3, actor_handle{ 999 }, command_authority::player, melee_attack_cmd{ target_pos, "" } },
            world,
            body_port );
    assert( !missing_actor.status.ok() );
    assert( missing_actor.status.code == ccb::core::status_code::not_found );

    const combat_op_result bad_burst = execute_combat_command(
                                           play_command_envelope{ 4, attacker, command_authority::player, fire_weapon_cmd{ target_pos, 0 } },
                                           world,
                                           body_port );
    assert( !bad_burst.status.ok() );
    assert( bad_burst.status.code == ccb::core::status_code::invalid_argument );

    const combat_op_result bad_throw = execute_combat_command(
                                           play_command_envelope{ 5, attacker, command_authority::player, throw_item_cmd{ "", target_pos } },
                                           world,
                                           body_port );
    assert( !bad_throw.status.ok() );
    assert( bad_throw.status.code == ccb::core::status_code::invalid_argument );

    world.set_next_resolution( attack_resolution_info{
        false, 0, entity_handle{}, world_coord{}, "", "Out of ammo"
    } );
    const combat_op_result failed_precond = execute_combat_command(
            play_command_envelope{ 6, attacker, command_authority::player, fire_weapon_cmd{ target_pos, 3 } },
            world,
            body_port );
    assert( !failed_precond.status.ok() );
    assert( failed_precond.status.code == ccb::core::status_code::precondition_failed );
    assert( failed_precond.events.empty() );
    assert( world.last_burst() == 3 );

    world.set_next_resolution( attack_resolution_info{
        false, 0, entity_handle{}, world_coord{}, "", ""
    } );
    const combat_op_result miss_res = execute_combat_command(
                                          play_command_envelope{ 7, attacker, command_authority::player, melee_attack_cmd{ target_pos, "tec_sweep" } },
                                          world,
                                          body_port );
    assert( miss_res.status.ok() );
    assert( world.last_technique() == "tec_sweep" );
    assert( body_port.apply_damage_calls() == 0 );
    assert( miss_res.events.size() == 1 );
    assert( miss_res.events[0].kind == world_event_kind::melee_strike );
    assert( miss_res.events[0].tag == "tec_sweep" );
}

void test_combat_hit_and_kill_flow()
{
    using namespace ccb::protocol;
    using namespace ccb::sim::body;
    using namespace ccb::sim::combat;

    mock_combat_world world;
    mock_body_port body_port;

    const actor_handle attacker{ 1 };
    const world_coord origin{ 5, 5, 0 };
    const world_coord defender_pos{ 6, 5, 0 };
    const entity_handle defender{ entity_kind::monster, 42, 1 };

    world.set_actor_pos( attacker, origin );
    body_port.set_parts( defender, {
        body_part_state{ "head", body_part_tag::sensor, 30, 30, 1.0f },
        body_part_state{ "torso", body_part_tag::vital, 50, 50, 1.0f }
    } );

    world.set_next_resolution( attack_resolution_info{
        true, 20, defender, defender_pos, "head", ""
    } );
    const combat_op_result hit_res = execute_combat_command(
                                         play_command_envelope{ 10, attacker, command_authority::player, melee_attack_cmd{ defender_pos, "tec_bash" } },
                                         world,
                                         body_port );
    assert( hit_res.status.ok() );
    assert( body_port.apply_damage_calls() == 1 );
    assert( body_port.last_preferred_part() == "head" );
    assert( body_port.last_raw_damage() == 20 );
    assert( hit_res.events.size() == 2 );
    assert( hit_res.events[0].kind == world_event_kind::melee_strike );
    assert( hit_res.events[1].kind == world_event_kind::entity_damaged );
    assert( hit_res.events[1].magnitude == 20 );
    assert( hit_res.events[1].tag == "head" );
    assert( std::get<entity_handle>( hit_res.events[1].target ) == defender );

    world.set_next_resolution( attack_resolution_info{
        true, 60, defender, defender_pos, "torso", ""
    } );
    const combat_op_result kill_res = execute_combat_command(
                                          play_command_envelope{ 11, attacker, command_authority::player, throw_item_cmd{ "throwing_knife", defender_pos } },
                                          world,
                                          body_port );
    assert( kill_res.status.ok() );
    assert( world.last_thrown_item() == "throwing_knife" );
    assert( body_port.apply_damage_calls() == 2 );
    assert( kill_res.events.size() == 3 );
    assert( kill_res.events[0].kind == world_event_kind::projectile_fired );
    assert( kill_res.events[0].tag == "throwing_knife" );
    assert( kill_res.events[1].kind == world_event_kind::entity_damaged );
    assert( kill_res.events[1].magnitude == 50 );
    assert( kill_res.events[1].tag == "torso" );
    assert( kill_res.events[2].kind == world_event_kind::entity_died );
    assert( std::get<entity_handle>( kill_res.events[2].target ) == defender );
    assert( body_port.read_parts( defender ).size() == 2 );
    assert( body_port.read_parts( defender )[1].broken() );

    const entity_handle ghost_target{ entity_kind::monster, 999, 1 };
    world.set_next_resolution( attack_resolution_info{
        true, 15, ghost_target, defender_pos, "", ""
    } );
    const combat_op_result fire_ghost = execute_combat_command(
                                            play_command_envelope{ 12, attacker, command_authority::player, fire_weapon_cmd{ defender_pos, 2 } },
                                            world,
                                            body_port );
    assert( fire_ghost.status.ok() );
    assert( body_port.apply_damage_calls() == 3 );
    assert( fire_ghost.events.size() == 1 );
    assert( fire_ghost.events[0].kind == world_event_kind::projectile_fired );
    assert( fire_ghost.events[0].magnitude == 2 );
}

} // namespace

int main()
{
    test_body_capability_factor();
    test_combat_validation_and_miss();
    test_combat_hit_and_kill_flow();
    return 0;
}
