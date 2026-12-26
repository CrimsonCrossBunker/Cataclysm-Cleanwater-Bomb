#include "domains/game/world_ops.h"
#include "sim/session/session_domain_ops.h"

#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "activities/activity_helpers.h"
#include "activities/fill_liquid_activity.h"
#include "activities/actor_defs_build_camp.h"
#include "activities/actor_defs_common.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_id.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_result_state.h"
#include "domains/crafting/crafting.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/player_session_state.h"
#include "domains/character/world_ui_session.h"
#include "domains/game/legacy_command_bridge.h"
#include "domains/game/sim_world.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/movement/movement_system.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/systems/json.h"
#include "domains/map/map_query_ops.h"
#include "domains/npc/npc.h"
#include "activities/player_activity.h"
#include "domains/systems/ret_val.h"
#include "sim/world/world_mutation_log.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/movement/walking.h"

namespace ccb::domains::game
{
namespace
{

tripoint_bub_ms to_bub( const protocol::world_coord &c ) noexcept
{
    return tripoint_bub_ms{ c.x, c.y, c.z };
}

tripoint_abs_ms to_abs( const protocol::world_coord &c ) noexcept
{
    return tripoint_abs_ms{ c.x, c.y, c.z };
}

protocol::world_coord to_wc( const tripoint_abs_ms &p ) noexcept
{
    return protocol::world_coord{ p.x(), p.y(), p.z() };
}

class SessionDomainOpsImpl final : public sim::session::ISessionDomainOps
{
    public:
        bool is_quitting( const sim::WorldRuntime &rt ) const override {
            return rt.sim_world() != nullptr && rt.sim_world()->uquit != QUIT_NO;
        }

        void set_quit_nosaved( sim::WorldRuntime &rt ) const override {
            if( rt.sim_world() != nullptr ) {
                rt.sim_world()->uquit = QUIT_NOSAVED;
            }
        }

        bool north_america_world( const sim::WorldRuntime &rt ) const override {
            return rt.sim_world() != nullptr && rt.sim_world()->north_america_world;
        }

        void set_north_america_world( sim::WorldRuntime &rt, const bool val ) const override {
            if( rt.sim_world() != nullptr ) {
                rt.sim_world()->north_america_world = val;
            }
        }

        int mostseen( const sim::WorldRuntime &rt ) const override {
            return rt.sim_world() != nullptr ? rt.sim_world()->mostseen : 0;
        }

        bool save_world( sim::WorldRuntime &rt ) const override {
            return save( rt );
        }

        void cleanup_dead( sim::WorldRuntime &rt ) const override {
            domains::game::cleanup_dead( rt );
        }

        void load_npcs( sim::WorldRuntime &rt, map *const terrain ) const override {
            if( terrain != nullptr ) {
                domains::game::load_npcs( rt, terrain );
            } else {
                domains::game::load_npcs( rt );
            }
        }

        void unload_creatures_outside_resident_maps( sim::WorldRuntime &rt ) const override {
            domains::game::unload_creatures_outside_resident_maps( rt );
        }

        bool swap_critters( sim::WorldRuntime &rt, Character &a, Character &b ) const override {
            return domains::game::swap_critters( rt, a, b );
        }

        bool check_safe_mode_allowed( sim::WorldRuntime &rt ) const override {
            return domains::game::check_safe_mode_allowed( rt );
        }

        std::string local_faction_action_warning(
            const sim::WorldRuntime &rt, Character &who ) const override {
            return domains::game::local_faction_action_warning( rt, who );
        }

        bool warn_character_maybe_anger_local_faction(
            const sim::WorldRuntime &rt, Character &who, const bool really_bad_offense,
            const bool public_goods, const std::optional<bool> consent ) const override {
            return domains::game::warn_character_maybe_anger_local_faction(
                       rt, who, really_bad_offense, public_goods, consent );
        }

        void look_from_and_apply_peek(
            sim::WorldRuntime &rt, const protocol::world_coord &viewpoint_bub,
            const bool standing, const int z_range,
            const std::function<bool()> &is_still_active,
            int &out_peek_action ) const override {
            out_peek_action = 0;
            const look_around_result result =
                look_from( rt, to_bub( viewpoint_bub ), standing, z_range );
            if( is_still_active() && result.selection ) {
                apply_view_action( rt, *result.selection );
            }
            if( is_still_active() && result.peek_action ) {
                if( *result.peek_action == PA_BLIND_THROW ) {
                    out_peek_action = 1;
                } else if( *result.peek_action == PA_BLIND_THROW_WIELDED ) {
                    out_peek_action = 2;
                }
            }
        }

        void store_player_state( const Character &who, JsonOut &out ) const override {
            character::store_player_state( who, out );
        }

        void store_needs_state( const Character &who, JsonOut &out ) const override {
            character::store_needs_state( who, out );
        }

        void store_practice_state(
            const Character &who, JsonOut &out, const bool include_recipes ) const override {
            character::store_practice_state( who, out, include_recipes );
        }

        void load_needs_state( Character &who, const JsonObject &obj ) const override {
            character::load_needs_state( who, obj );
        }

        void load_practice_state( Character &who, const JsonObject &obj ) const override {
            character::load_practice_state( who, obj );
        }

        kill_statistics &get_kill_statistics( Character &who ) const override {
            return character::get_kill_statistics( who );
        }

        const kill_statistics &get_kill_statistics( const Character &who ) const override {
            return character::get_kill_statistics( who );
        }

        void set_npc_id( npc &who, const int id ) const override {
            character::setID( who, character_id( id ) );
        }

        void clear_worn( Character &who ) const override {
            character::clear_worn( who );
        }

        void search_surroundings( Character &who ) const override {
            character::search_surroundings( who );
        }

        void abort_automove( Character &who ) const override {
            character::abort_automove( who );
        }

        bool cant_do_mounted( const Character &who ) const override {
            return character::cant_do_mounted( who );
        }

        bool will_eat_succeeds(
            Character &who, const item &it, const bool interactive ) const override {
            return character::will_eat( who, it, interactive ).success();
        }

        bool making_would_work(
            Character &who, const std::string_view recipe_id_str, const int batch ) const override {
            return character::making_would_work(
                       who, recipe_id( std::string( recipe_id_str ) ), batch );
        }

        float active_light( const Character &who ) const override {
            return character::active_light( who );
        }

        sim::session::SmashSummary smash_tile(
            Character &who, map &here, const protocol::world_coord &bub,
            const std::optional<bool> theft ) const override {
            tripoint_bub_ms pos = to_bub( bub );
            const auto res = character::smash( who, here, pos, theft );
            return sim::session::SmashSummary{ res.did_smash, res.can_smash, res.success };
        }

        std::vector<item_location> top_items_loc( Character &who ) const override {
            return character::top_items_loc( who );
        }

        bool activity_item_reserved_for_other(
            const item &it, const Character &who ) const override {
            return activity_helpers::activity_item_reserved_for_other( it, who );
        }

        bool ammo_sufficient( const item &it, const Character *const who ) const override {
            return items::ammo_sufficient( it, who );
        }

        const Character *get_book_reader(
            const Character &who, const item &book,
            std::vector<std::string> &reasons ) const override {
            return character::get_book_reader( who, book, reasons );
        }

        std::vector<Character *> get_crafting_helpers( const Character &who ) const override {
            return character::get_crafting_helpers( who );
        }

        bool can_helper_learn_book(
            const Character &learner, const item &book ) const override {
            return character::get_book_mastery( learner, book ) == book_mastery::LEARNING &&
                   ( character::fun_to_read( learner, book ) ||
                     character::has_morale_to_read( learner ) );
        }

        std::string gun_get_mode_id_str( const item &it ) const override {
            return items::gun_get_mode_id( it ).str();
        }

        void set_itype_variant(
            item &it, const std::string &var, const sim::WorldRuntime *const rt ) const override {
            items::set_itype_variant( it, var, rt );
        }

        std::string get_itype_variant_id( const item &it ) const override {
            return items::has_itype_variant( it ) ? items::itype_variant( it ).id : std::string();
        }

        item &legacy_front( item &it ) const override {
            return items::legacy_front( it );
        }

        const item &legacy_front( const item &it ) const override {
            return items::legacy_front( it );
        }

        int item_armor_side_int( const item &it ) const override {
            return static_cast<int>( items::get_side( it ) );
        }

        bool is_frozen_liquid( const item &it ) const override {
            return items::is_frozen_liquid( it );
        }

        int num_item_stacks( const item &it ) const override {
            return items::num_item_stacks( it );
        }

        bool has_relic_activation( const item &it ) const override {
            return items::has_relic_activation( it );
        }

        const item *get_usable_item(
            const item &it, const std::string &method ) const override {
            return items::get_usable_item( it, method );
        }

        bool has_power_for_bionic_gun(
            const Character &who, const item &gun ) const override {
            return items::get_gun_bionic_drain( gun ) <= who.get_power_level();
        }

        void setup_resumed_craft_item( item &workpiece, const int crafter_id ) const override {
            items::set_crafter_id( workpiece, character_id( crafter_id ) );
            items::get_craft_results( workpiece ).owner_selects_destination = true;
        }

        bool craft_has_remaining_attention_steps( const item &craft ) const override {
            return items::get_making( craft ).has_remaining_attention_steps(
                       items::get_current_step( craft ) );
        }

        bool prompt_and_serialize_craft_plans(
            Character &who, const item &craft, JsonOut &out ) const override {
            std::optional<std::vector<attention_plan>> plans = items::get_step_plans( craft );
            if( items::get_making( craft ).has_remaining_attention_steps(
                    items::get_current_step( craft ) ) ) {
                plans = show_craft_planning_modal(
                            items::get_making( craft ), who,
                            items::get_making_batch_size( craft ),
                            items::get_current_step( craft ),
                            items::get_step_plans( craft ), &craft );
                if( !plans ) {
                    return false;
                }
            }
            if( plans ) {
                out.member( "plans" );
                write_craft_plans( out, *plans );
            }
            return true;
        }

        const std::vector<item> &craft_pending_results( const item &craft ) const override {
            return items::get_craft_results( craft ).pending;
        }

        void map_vertical_shift( map &m, const int newz ) const override {
            maps::vertical_shift( m, newz );
        }

        void board_vehicle(
            map &m, const protocol::world_coord &bub, Character *const driver ) const override {
            maps::board_vehicle( m, to_bub( bub ), driver );
        }

        void unboard_vehicle( map &m, const protocol::world_coord &bub ) const override {
            maps::unboard_vehicle( m, to_bub( bub ) );
        }

        void unboard_vehicle_seat(
            map &m, const vpart_reference &seat, Character *const passenger ) const override {
            maps::unboard_vehicle( m, seat, passenger );
        }

        bool map_has_floor_or_water(
            const map &m, const protocol::world_coord &bub ) const override {
            return maps::has_floor_or_water( const_cast<map &>( m ), to_bub( bub ) );
        }

        std::string map_graffiti_at(
            const map &m, const protocol::world_coord &bub ) const override {
            const tripoint_bub_ms p = to_bub( bub );
            return maps::has_graffiti_at( m, p ) ? maps::graffiti_at( m, p ) : std::string();
        }

        bool has_partial_con( const map &m, const protocol::world_coord &bub ) const override {
            return maps::partial_con_at( const_cast<map &>( m ), to_bub( bub ) ) != nullptr;
        }

        std::string partial_con_sig(
            const map &m, const protocol::world_coord &bub ) const override {
            const partial_con *pc =
                maps::partial_con_at( const_cast<map &>( m ), to_bub( bub ) );
            if( pc == nullptr ) {
                return std::string();
            }
            return pc->id.obj().id.str() + ':' + std::to_string( pc->uid ) + ':' +
                   std::to_string( pc->counter ) + ':' +
                   std::to_string( pc->components.size() );
        }

        std::string partial_con_json(
            const map &m, const protocol::world_coord &bub ) const override {
            const partial_con *pc =
                maps::partial_con_at( const_cast<map &>( m ), to_bub( bub ) );
            if( pc == nullptr ) {
                return "{}";
            }
            std::string comp_json = "[";
            bool first = true;
            for( const item &it : pc->components ) {
                if( !first ) {
                    comp_json += ',';
                }
                first = false;
                comp_json += serialize( it );
            }
            comp_json += ']';
            return R"({"con":")" + pc->id.obj().id.str() + R"(","counter":)" +
                   std::to_string( pc->counter ) + ",\"uid\":" +
                   std::to_string( pc->uid ) + ",\"components\":" + comp_json + '}';
        }

        void apply_partial_con_sync(
            map &m, const protocol::world_coord &bub,
            const std::string &con_id, const std::int64_t uid, const int counter,
            std::vector<item> &&components ) const override {
            const construction_str_id con_sid( con_id );
            if( !con_sid.is_valid() ) {
                return;
            }
            const tripoint_bub_ms p = to_bub( bub );
            if( partial_con *existing = maps::partial_con_at( m, p ) ) {
                if( existing->uid == uid && existing->id == con_sid.id() ) {
                    existing->counter = counter;
                    return;
                }
                maps::partial_con_remove( m, p );
            }
            partial_con pc;
            pc.id = con_sid.id();
            pc.uid = uid;
            pc.counter = counter;
            pc.components.assign( std::make_move_iterator( components.begin() ),
                                  std::make_move_iterator( components.end() ) );
            maps::partial_con_set( m, p, pc );
        }

        void remove_partial_con( map &m, const protocol::world_coord &bub ) const override {
            const tripoint_bub_ms p = to_bub( bub );
            if( maps::partial_con_at( m, p ) != nullptr ) {
                maps::partial_con_remove( m, p );
            }
        }

        bool handle_host_partial_con_action(
            Character &who, map &here, const protocol::world_coord &pos_abs,
            const std::int64_t expected_site_uid, const bool cancel ) const override {
            const tripoint_abs_ms abs_pos = to_abs( pos_abs );
            const tripoint_bub_ms at = ccb::domains::maps::get_bub( here, abs_pos );
            partial_con *site = maps::partial_con_at( here, at );
            if( site == nullptr || site->uid <= 0 || site->uid != expected_site_uid ||
                !construction_accessible( who, site->id.obj(), abs_pos ) ) {
                return false;
            }
            if( cancel ) {
                for( const item &component : site->components ) {
                    ccb::domains::maps::add_item_or_charges( here, who.pos_bub(), component );
                }
                maps::partial_con_remove( here, at );
            } else {
                who.assign_activity( build_construction_activity_actor( abs_pos, &who ) );
            }
            return true;
        }

        void add_item_unprocessed(
            map &m, const protocol::world_coord &bub,
            item &&it, const bool retain_liquid ) const override {
            maps::add_item_unprocessed( m, to_bub( bub ), std::move( it ), retain_liquid );
        }

        void clear_vehicle_point_from_cache(
            map &m, vehicle *const veh, const protocol::world_coord &bub ) const override {
            maps::clear_vehicle_point_from_cache( m, veh, to_bub( bub ) );
        }

        void add_vehicle_to_cache( map &m, vehicle *const veh ) const override {
            maps::add_vehicle_to_cache( m, veh );
        }

        void displace_vehicle(
            map &m, vehicle &veh, const protocol::world_coord &dp ) const override {
            maps::displace_vehicle( m, veh, tripoint_rel_ms{ dp.x, dp.y, dp.z } );
        }

        void precalc_mounts(
            vehicle &veh, const int idx, const int angle_deg,
            map *const pivot_from_map ) const override {
            const point_rel_ms pivot =
                pivot_from_map != nullptr
                ? vehicles::kinematics::pivot_point( veh, *pivot_from_map )
                : veh.pivot_anchor[0];
            vehicles::topology::precalc_mounts(
                veh, idx, units::from_degrees( angle_deg ), pivot );
        }

        void invalidate_vehicle_mass( vehicle &veh ) const override {
            vehicles::kinematics::invalidate_mass( veh );
        }

        vehicle *restore_vehicle_snapshot(
            map &m, std::unique_ptr<vehicle> replica,
            const protocol::world_coord &new_abs, vehicle *const previous ) const override {
            return maps::restore_vehicle_snapshot(
                       m, std::move( replica ), to_abs( new_abs ), previous );
        }

        protocol::world_coord mount_to_abs(
            const vehicle &veh, const protocol::world_coord &mount ) const override {
            return to_wc( vehicles::topology::mount_to_tripoint_abs(
                              veh, point_rel_ms{ mount.x, mount.y } ) );
        }

        player_activity make_fill_liquid_activity() const override {
            return player_activity( fill_liquid_activity_actor() );
        }

        bool execute_walk_move_action(
            sim::WorldRuntime &, Character &who, map &here,
            const walk_move_choices &choices, const int dx, const int dy, const int dz,
            sim::WorldMutationLog *const out_log ) const override {
            const protocol::WalkMoveCmd cmd = to_walk_move_cmd( choices, dx, dy, dz );
            protocol::WorldCommand world_cmd;
            world_cmd.actor = protocol::ActorRef::from_character( who.getID().get_value() );
            world_cmd.authority = protocol::command_authority::player;
            world_cmd.payload = cmd;
            const protocol::CommandResult res =
                movement::default_movement_system().execute( world_cmd, who, here, out_log );
            return res.status == protocol::CommandStatus::applied;
        }

        std::string get_player_id_str( const Character &who ) const override {
            return ccb::domains::character::get_player_id( who ).str();
        }

        bool &dialogue_by_radio( Character &who ) const override {
            return ccb::domains::character::dialogue_by_radio( who );
        }

        std::string &dialogue_remote_name( Character &who ) const override {
            return ccb::domains::character::dialogue_remote_name( who );
        }

        void use_guest_map_memory(
            Character &who, const cata_path &directory ) const override {
            ccb::domains::character::use_guest_map_memory( who, directory );
        }

        bool has_guest_map_memory( const Character &who ) const override {
            return ccb::domains::character::has_guest_map_memory( who );
        }

        bool save_map_memory( Character &who ) const override {
            return ccb::domains::character::save_map_memory( who );
        }

        void use_local_map_memory( Character &who ) const override {
            ccb::domains::character::use_local_map_memory( who );
        }

        void request_client_consume_menu_reprompt( const sim::WorldRuntime &rt ) const override {
            auto &ui = ccb::domains::character::world_ui_session( rt );
            ui.consume_selected_items.clear();
            ui.reopen_consume_menu = true;
        }
};

} // namespace

std::unique_ptr<sim::session::ISessionDomainOps> create_session_domain_ops()
{
    return std::make_unique<SessionDomainOpsImpl>();
}

} // namespace ccb::domains::game
