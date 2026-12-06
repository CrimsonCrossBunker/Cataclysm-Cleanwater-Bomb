#include "session/multiplayer/mp_session_hooks_impl.h"

#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "character_id.h"
#include "coordinates.h"
#include "cuboid_rectangle.h"
#include "enums.h"
#include "json.h"
#include "json_loader.h"
#include "map.h"
#include "map_simulation_regions.h"
#include "map_viewpoint.h"
#include "mp_client_conn.h"
#include "mp_equipment.h"
#include "mp_firearm.h"
#include "mp_gamestate.h"
#include "mp_inventory_activity.h"
#include "mp_log.h"
#include "mp_melee.h"
#include "mp_pickup.h"
#include "mp_player_feedback.h"
#include "mp_throw.h"
#include "mp_world_session.h"
#include "player_activity.h"
#include "player_identity.h"
#include "session/multiplayer/mp_command_bridge.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/message_sink.h"
#include "sim/world/world_runtime.h"
#include "type_id.h"
#include "vehicle_control.h"

namespace ccb::session::mp
{
namespace
{

protocol::world_coord to_wc( const tripoint_abs_ms &p ) noexcept
{
    return protocol::world_coord{ p.x(), p.y(), p.z() };
}

protocol::world_coord to_wc( const tripoint_abs_omt &p ) noexcept
{
    return protocol::world_coord{ p.x(), p.y(), p.z() };
}

tripoint_abs_ms to_abs( const protocol::world_coord &c ) noexcept
{
    return tripoint_abs_ms{ c.x, c.y, c.z };
}

tripoint_bub_ms to_bub( const protocol::world_coord &c ) noexcept
{
    return tripoint_bub_ms{ c.x, c.y, c.z };
}

class MpSessionHooksImpl final : public sim::session::IMpSessionHooks
{
    public:
        scent_map *scent_for_active_map( const sim::WorldRuntime &rt ) const override {
            if( rt.multiplayer_session() != nullptr &&
                rt.multiplayer_session()->has_regions() ) {
                return rt.multiplayer_session()->scent_for( rt.current_map() );
            }
            return nullptr;
        }

        void bind_world_session( sim::WorldRuntime &rt ) const override {
            if( rt.multiplayer_session() != nullptr ) {
                rt.multiplayer_session()->bind_world( &rt );
            }
        }

        bool is_client_mode( const sim::WorldRuntime &rt ) const override {
            return rt.multiplayer_session() != nullptr &&
                   cata_mp::is_client_mode( *rt.multiplayer_session() );
        }

        bool is_hosting( const sim::WorldRuntime &rt ) const override {
            return rt.multiplayer_session() != nullptr &&
                   cata_mp::is_hosting( *rt.multiplayer_session() );
        }

        bool client_suppress_self_gravity( const Character &who ) const override {
            return cata_mp::client_suppress_self_gravity( who );
        }

        bool client_ctrl_veh( const sim::WorldRuntime &rt ) const override {
            return rt.multiplayer_session() != nullptr &&
                   cata_mp::client_ctrl_veh( *rt.multiplayer_session() );
        }

        protocol::world_coord client_ctrl_veh_abs(
            const sim::WorldRuntime &rt ) const override {
            if( rt.multiplayer_session() == nullptr ) {
                return {};
            }
            return to_wc( cata_mp::client_ctrl_veh_abs( *rt.multiplayer_session() ) );
        }

        protocol::world_coord mp_client_spawn_omt(
            const sim::WorldRuntime &rt ) const override {
            if( rt.multiplayer_session() == nullptr ) {
                return {};
            }
            return to_wc( cata_mp::mp_client_spawn_omt( *rt.multiplayer_session() ) );
        }

        void mp_client_prepare_spawn( sim::WorldRuntime &rt ) const override {
            cata_mp::mp_client_prepare_spawn( rt );
        }

        void mp_on_world_exit( sim::WorldRuntime &rt ) const override {
            cata_mp::mp_on_world_exit( rt );
        }

        void prepare_for_world_load( sim::WorldRuntime &rt ) const override {
            if( rt.multiplayer_session() != nullptr ) {
                rt.multiplayer_session()->prepare_for_world_load();
            }
        }

        void refresh_resident_regions(
            sim::WorldRuntime &rt, const bool before_primary_relocation ) const override {
            cata_mp::refresh_resident_regions( rt, before_primary_relocation );
        }

        void host_broadcast_vehicle_step( sim::WorldRuntime &rt ) const override {
            cata_mp::host_broadcast_vehicle_step( rt );
        }

        void mp_log( const std::string &msg ) const override {
            cata_mp::mp_log( msg );
        }

        void mp_log_safemode_check(
            const sim::WorldRuntime &rt, const int newseen,
            const int mostseen, const int safe_mode ) const override {
            cata_mp::mp_log_safemode_check( rt, newseen, mostseen, safe_mode );
        }

        bool has_regions( const sim::WorldRuntime &rt ) const override {
            return rt.multiplayer_session() != nullptr &&
                   rt.multiplayer_session()->has_regions();
        }

        bool has_remote_players( const sim::WorldRuntime &rt ) const override {
            return rt.multiplayer_session() != nullptr &&
                   !rt.multiplayer_session()->remote_players.empty();
        }

        map *loaded_map_at_sm(
            const sim::WorldRuntime &rt, map &primary,
            const protocol::world_coord &sm_abs ) const override {
            if( rt.multiplayer_session() == nullptr ) {
                return nullptr;
            }
            return rt.multiplayer_session()->loaded_map_at(
                       primary, tripoint_abs_sm( sm_abs.x, sm_abs.y, sm_abs.z ) );
        }

        map &map_for_sm(
            const sim::WorldRuntime &rt, map &primary,
            const protocol::world_coord &sm_abs ) const override {
            if( rt.multiplayer_session() == nullptr ) {
                return primary;
            }
            return rt.multiplayer_session()->map_for(
                       primary, tripoint_abs_sm( sm_abs.x, sm_abs.y, sm_abs.z ) );
        }

        void visit_resident_maps(
            const sim::WorldRuntime &rt, map &primary,
            const std::function<void( map & )> &visitor ) const override {
            if( rt.multiplayer_session() != nullptr ) {
                rt.multiplayer_session()->visit_resident_maps( primary, visitor );
            }
        }

        void for_each_active_map(
            const sim::WorldRuntime &rt, map &primary,
            const std::function<void( map & )> &visitor ) const override {
            if( rt.multiplayer_session() == nullptr ) {
                return;
            }
            for( const auto &entry : rt.multiplayer_session()->active_maps( primary ) ) {
                visitor( entry.get() );
            }
        }

        void insert_pending_support(
            sim::WorldRuntime &rt, const protocol::world_coord &abs_ms ) const override {
            if( rt.multiplayer_session() != nullptr ) {
                rt.multiplayer_session()->pending_support.insert( to_abs( abs_ms ) );
            }
        }

        std::vector<protocol::world_coord> take_pending_support(
            sim::WorldRuntime &rt ) const override {
            std::vector<protocol::world_coord> out;
            if( rt.multiplayer_session() == nullptr ) {
                return out;
            }
            auto due = std::exchange( rt.multiplayer_session()->pending_support, {} );
            out.reserve( due.size() );
            for( const tripoint_abs_ms &p : due ) {
                out.push_back( to_wc( p ) );
            }
            return out;
        }

        void shift_map_with_regions(
            const sim::WorldRuntime &rt, map &here,
            const int dx, const int dy ) const override {
            std::optional<map_simulation_regions> regions;
            if( rt.multiplayer_session() != nullptr &&
                rt.multiplayer_session()->has_regions() && here.is_reality_bubble() ) {
                regions.emplace( rt.multiplayer_session()->simulation_regions( here ) );
            }
            const inclusive_rectangle<point_rel_sm> size_1( { -1, -1 }, { 1, 1 } );
            point_rel_sm remaining_shift( dx, dy );
            while( remaining_shift != point_rel_sm::zero ) {
                const point_rel_sm this_shift = clamp( remaining_shift, size_1 );
                here.shift( this_shift, regions ? &*regions : nullptr );
                remaining_shift -= this_shift;
            }
        }

        void spawn_monsters_with_regions(
            const sim::WorldRuntime &rt, map &here ) const override {
            if( rt.multiplayer_session() != nullptr &&
                rt.multiplayer_session()->has_regions() ) {
                const map_simulation_regions regions =
                    rt.multiplayer_session()->simulation_regions( here );
                here.spawn_monsters( true, false, &regions );
            } else {
                here.spawn_monsters( true );
            }
        }

        void mp_relay_shout(
            sim::WorldRuntime &rt, const int volume, const bool is_order ) const override {
            if( rt.multiplayer_session() != nullptr ) {
                cata_mp::mp_relay_shout( *rt.multiplayer_session(), volume, is_order );
            }
        }

        std::optional<std::string> queue_player_feedback_msg(
            const npc &actor, const int msg_type, const std::string &text ) const override {
            const game_message_params params( static_cast<game_message_type>( msg_type ) );
            const std::optional<cata_mp::player_id> owner =
                cata_mp::queue_player_feedback( actor, params, text );
            if( owner ) {
                return owner->str();
            }
            return std::nullopt;
        }

        void broadcast_observer_message_excl(
            sim::WorldRuntime &rt, const sim::MessageSpec &spec,
            const std::string &subject_name, const std::string &target_name,
            const std::optional<std::string> &exclude_player_id ) const override {
            std::optional<cata_mp::player_id> exclude;
            if( exclude_player_id ) {
                exclude = cata_mp::player_id( *exclude_player_id );
            }
            cata_mp::broadcast_observer_message( rt, spec, subject_name, target_name, exclude );
        }

        void notify_craft_owner(
            sim::WorldRuntime &rt, const int owner_id, const std::string &message,
            const bool alarm ) const override {
            if( rt.multiplayer_session() != nullptr ) {
                cata_mp::notify_craft_owner(
                    *rt.multiplayer_session(), character_id( owner_id ), message, alarm );
            }
        }

        bool is_partner_npc( const sim::WorldRuntime &rt, const int char_id ) const override {
            return cata_mp::is_partner_npc( rt, character_id( char_id ) );
        }

        bool is_partner_helping(
            const sim::WorldRuntime &rt, const int helper_id,
            const int worker_id ) const override {
            return cata_mp::is_partner_helping(
                       rt, character_id( helper_id ), character_id( worker_id ) );
        }

        bool is_partner_in_wait_activity(
            const sim::WorldRuntime &rt, const int target_id ) const override {
            return cata_mp::is_partner_in_wait_activity( rt, character_id( target_id ) );
        }

        bool partner_activity_accepts_help(
            const sim::WorldRuntime &rt, const int target_id ) const override {
            return cata_mp::partner_activity_accepts_help( rt, character_id( target_id ) );
        }

        bool tap_waiting_partner( const Character &who, Character &target ) const override {
            return cata_mp::tap_waiting_partner( who, target );
        }

        bool start_helping_partner( sim::WorldRuntime &rt, const int target_id ) const override {
            return cata_mp::start_helping_partner( rt, character_id( target_id ) );
        }

        void mark_partner_swap_pending(
            sim::WorldRuntime &rt, const int target_id ) const override {
            cata_mp::mark_partner_swap_pending( rt, character_id( target_id ) );
        }

        void mark_partner_push_pending(
            sim::WorldRuntime &rt, const int target_id ) const override {
            cata_mp::mark_partner_push_pending( rt, character_id( target_id ) );
        }

        void client_send_partner_action(
            sim::WorldRuntime &rt, const std::string &action, const int target_id ) const override {
            if( rt.multiplayer_session() == nullptr ) {
                return;
            }
            cata_mp::client_send(
                *rt.multiplayer_session(),
                cata_mp::client_partner_action( rt, action, character_id( target_id ) ) );
            cata_mp::client_mark_action_sent( *rt.multiplayer_session() );
        }

        void mp_handle_pass_item( sim::WorldRuntime &rt, const int target_id ) const override {
            cata_mp::mp_handle_pass_item( rt, character_id( target_id ) );
        }

        void mp_high_five( sim::WorldRuntime &rt, const int target_id ) const override {
            cata_mp::mp_high_five( rt, character_id( target_id ) );
        }

        std::optional<bool> client_start_dialogue(
            sim::WorldRuntime &rt, const talker &target, const bool radio_contact,
            const bool is_computer, const bool is_not_conversation,
            const std::string &remote_name ) const override {
            return cata_mp::client_start_dialogue(
                       rt, target, radio_contact, is_computer, is_not_conversation, remote_name );
        }

        bool execute_throw_cmd(
            Character &actor, map &here, const protocol::ThrowCmd &cmd,
            const cata_mp::peek_authorization *const peek ) const override {
            return cata_mp::execute_throw_intent( actor, here, from_throw_cmd( cmd ), peek );
        }

        cata_mp::firearm_outcome execute_firearm_cmd(
            Character &actor, map &here, cata_mp::firearm_state &state,
            const protocol::FirearmActionCmd &cmd ) const override {
            return cata_mp::execute_firearm_intent( actor, here, state, from_firearm_cmd( cmd ) );
        }

        cata_mp::firearm_outcome execute_firearm_cmd_stateless(
            Character &actor, map &here,
            const protocol::FirearmActionCmd &cmd ) const override {
            cata_mp::firearm_state ephemeral;
            return cata_mp::execute_firearm_intent( actor, here, ephemeral, from_firearm_cmd( cmd ) );
        }

        void finish_firearm_activity(
            Character &who, cata_mp::firearm_state &state,
            const bool canceled, const bool unload_ras ) const override {
            cata_mp::finish_firearm_activity( who, state, canceled, unload_ras );
        }

        std::string execute_pickup_request(
            Character &who, map &here, const JsonObject &request,
            cata_mp::pickup_host_state &state ) const override {
            return cata_mp::execute_pickup_request( who, here, request, state );
        }

        bool execute_equipment_intent_json(
            Character &who, map &here, const std::string &raw_intent_json,
            std::string &out_operation ) const override {
            JsonValue jv = json_loader::from_string( raw_intent_json );
            JsonObject jo = jv.get_object();
            jo.allow_omitted_members();
            cata_mp::equipment_intent intent;
            intent.deserialize( jo );
            out_operation = intent.operation;
            return cata_mp::execute_equipment_intent( who, here, intent );
        }

        std::string execute_give_request(
            Character &giver, Character *const receiver, const JsonObject &request,
            cata_mp::pickup_host_state &state, bool &out_transferred ) const override {
            const cata_mp::give_result res =
                cata_mp::execute_give_request( giver, receiver, request, state );
            out_transferred = res.transferred;
            return res.response;
        }

        std::string execute_inventory_activity_request(
            Character &who, map &here, const JsonObject &request,
            cata_mp::inventory_activity_host_state &state,
            cata_mp::pickup_host_state &inventory, const bool authorized ) const override {
            return cata_mp::execute_inventory_activity_request(
                       who, here, request, state, inventory, authorized );
        }

        void do_owned_wear_json(
            player_activity &activity, Character &who,
            std::string &selection_json ) const override {
            JsonValue jv = json_loader::from_string( selection_json );
            std::vector<cata_mp::equipment_intent> pending;
            for( const JsonValue &elem : jv.get_array() ) {
                JsonObject eo = elem.get_object();
                eo.allow_omitted_members();
                cata_mp::equipment_intent entry;
                entry.deserialize( eo );
                pending.push_back( std::move( entry ) );
            }
            cata_mp::do_owned_wear( activity, who, pending );
            std::ostringstream os;
            JsonOut jsout( os );
            jsout.start_array();
            for( const cata_mp::equipment_intent &entry : pending ) {
                entry.serialize( jsout );
            }
            jsout.end_array();
            selection_json = os.str();
        }

        sim::session::FirearmViewPhase client_firearm_phase(
            const sim::WorldRuntime &rt ) const override {
            if( rt.multiplayer_session() == nullptr ) {
                return sim::session::FirearmViewPhase::inactive;
            }
            switch( cata_mp::client_firearm_phase( *rt.multiplayer_session() ) ) {
                case cata_mp::firearm_view_phase::inactive:
                    return sim::session::FirearmViewPhase::inactive;
                case cata_mp::firearm_view_phase::preparing:
                    return sim::session::FirearmViewPhase::preparing;
                case cata_mp::firearm_view_phase::pending:
                    return sim::session::FirearmViewPhase::pending;
                case cata_mp::firearm_view_phase::aiming:
                    return sim::session::FirearmViewPhase::aiming;
                case cata_mp::firearm_view_phase::finished:
                    return sim::session::FirearmViewPhase::finished;
                case cata_mp::firearm_view_phase::rejected:
                    return sim::session::FirearmViewPhase::rejected;
            }
            return sim::session::FirearmViewPhase::inactive;
        }

        bool client_uses_firearm_intents(
            const sim::WorldRuntime &rt, const item &weapon ) const override {
            return cata_mp::client_uses_firearm_intents( rt, weapon );
        }

        void client_start_firearm_activity(
            sim::WorldRuntime &rt, const unsigned int bionic_uid ) const override {
            cata_mp::client_start_firearm_activity( rt, bionic_uid );
        }

        void client_request_firearm(
            sim::WorldRuntime &rt, const protocol::world_coord &target_bub,
            const std::string &action ) const override {
            cata_mp::client_request_firearm( rt, to_bub( target_bub ), action );
        }

        void client_apply_firearm_preview(
            sim::WorldRuntime &rt, aim_activity_actor &aim ) const override {
            cata_mp::client_apply_firearm_preview( rt, aim );
        }

        void client_cancel_firearm_activity(
            sim::WorldRuntime &rt, const bool unload_ras ) const override {
            cata_mp::client_cancel_firearm_activity( rt, unload_ras );
        }

        void client_finish_firearm_activity( sim::WorldRuntime &rt ) const override {
            cata_mp::client_finish_firearm_activity( rt );
        }

        const item *bionic_firearm_source(
            const Character &who, const unsigned int uid ) const override {
            return cata_mp::bionic_firearm_source( who, uid );
        }

        void client_step_inventory_activity( sim::WorldRuntime &rt ) const override {
            cata_mp::client_step_inventory_activity( rt );
        }

        void client_cancel_inventory_activity( sim::WorldRuntime &rt ) const override {
            cata_mp::client_cancel_inventory_activity( rt );
        }

        void set_client_turn_activity(
            sim::WorldRuntime &rt, const std::string &activity_id_str ) const override {
            if( rt.multiplayer_session() != nullptr ) {
                cata_mp::set_client_turn_activity( *rt.multiplayer_session(), activity_id_str );
            }
        }

        void client_send_activity_start(
            sim::WorldRuntime &rt, const std::string &activity_id_str ) const override {
            if( rt.multiplayer_session() != nullptr ) {
                cata_mp::client_send_activity_start( *rt.multiplayer_session(), activity_id_str );
            }
        }

        bool client_name_monster(
            sim::WorldRuntime &rt, const monster &subject,
            const protocol::world_coord &origin_abs, const std::string &name,
            const map_viewpoint *const observation ) const override {
            std::optional<map_viewpoint> obs;
            if( observation != nullptr ) {
                obs = *observation;
            }
            return cata_mp::client_name_monster( rt, subject, to_abs( origin_abs ), name, obs );
        }

        void client_request_melee(
            sim::WorldRuntime &rt, const protocol::world_coord &target_bub,
            const protocol::MeleeActionKind action ) const override {
            cata_mp::melee_action act = cata_mp::melee_action::strike;
            if( action == protocol::MeleeActionKind::reach ) {
                act = cata_mp::melee_action::reach;
            } else if( action == protocol::MeleeActionKind::technique ) {
                act = cata_mp::melee_action::technique;
            }
            cata_mp::client_request_melee( rt, to_bub( target_bub ), act );
        }

        bool client_auto_mine(
            sim::WorldRuntime &rt, const protocol::world_coord &target_abs ) const override {
            return cata_mp::client_auto_mine( rt, to_abs( target_abs ) );
        }

        bool client_query_ledge_move(
            sim::WorldRuntime &rt, const protocol::world_coord &ledge_abs ) const override {
            return cata_mp::client_query_ledge_move( rt, to_abs( ledge_abs ) );
        }

        bool client_query_vertical_move(
            sim::WorldRuntime &rt, const int direction,
            const std::optional<protocol::world_coord> &ledge_abs ) const override {
            std::optional<tripoint_abs_ms> ledge;
            if( ledge_abs ) {
                ledge = to_abs( *ledge_abs );
            }
            return cata_mp::client_query_vertical_move( rt, direction, ledge );
        }

        bool client_query_peek( sim::WorldRuntime &rt, const int direction ) const override {
            return cata_mp::client_query_peek( rt, direction );
        }

        bool client_peek(
            sim::WorldRuntime &rt, const protocol::world_coord &origin_abs,
            const protocol::world_coord &target_abs ) const override {
            return cata_mp::client_peek( rt, to_abs( origin_abs ), to_abs( target_abs ) );
        }

        std::optional<bool> client_activate_bionic(
            sim::WorldRuntime &rt, const bionic &bio,
            const bionic_activation_choices *const choices ) const override {
            return cata_mp::client_activate_bionic( rt, bio, choices );
        }

        std::optional<bool> client_deactivate_bionic(
            sim::WorldRuntime &rt, const bionic &bio ) const override {
            return cata_mp::client_deactivate_bionic( rt, bio );
        }

        std::optional<bool> client_cast_spell(
            sim::WorldRuntime &rt, const std::string &spell_id_str,
            const std::optional<protocol::world_coord> &target_abs ) const override {
            std::optional<tripoint_abs_ms> abs_target;
            if( target_abs ) {
                abs_target = to_abs( *target_abs );
            }
            return cata_mp::client_cast_spell( rt, spell_id( spell_id_str ), abs_target );
        }

        bool client_start_read(
            sim::WorldRuntime &rt, const item_location &book,
            const item_location &ereader, const bool continuous,
            const int learner_id ) const override {
            return cata_mp::client_start_read( rt, book, ereader, continuous, learner_id );
        }

        void client_start_reload(
            sim::WorldRuntime &rt, const item_location &selected,
            const item_location &target, const item_location &ammo,
            const int quantity, const int pocket, const bool allow_theft,
            const bool allow_hammer ) const override {
            cata_mp::client_start_reload(
                rt, selected, target, ammo, quantity, pocket, allow_theft, allow_hammer );
        }

        bool client_activate_item(
            sim::WorldRuntime &rt, const item_location &source, std::string &method,
            const std::optional<protocol::world_coord> &target_abs,
            const item_activation_choices *const choices ) const override {
            std::optional<tripoint_abs_ms> tgt;
            if( target_abs ) {
                tgt = to_abs( *target_abs );
            }
            return cata_mp::client_activate_item( rt, source, method, tgt, choices );
        }

        void client_resume_craft(
            sim::WorldRuntime &rt, const item_location &source ) const override {
            cata_mp::client_resume_craft( rt, source );
        }

        bool client_start_butchery(
            sim::WorldRuntime &rt,
            const std::vector<butchery_selection> &selected ) const override {
            return cata_mp::client_start_butchery( rt, selected );
        }

        bool client_start_disassembly(
            sim::WorldRuntime &rt,
            const std::vector<disassembly_selection> &selected,
            const bool recursive ) const override {
            return cata_mp::client_start_disassembly( rt, selected, recursive );
        }

        void client_start_construction(
            sim::WorldRuntime &rt, const construction_selection &selected ) const override {
            cata_mp::client_start_construction( rt, selected );
        }

        bool client_start_blueprint_construction(
            sim::WorldRuntime &rt, const std::string &construction_id_str,
            const protocol::world_coord &position_abs ) const override {
            return cata_mp::client_start_blueprint_construction(
                       rt, construction_str_id( construction_id_str ), to_abs( position_abs ) );
        }

        bool client_change_construction(
            sim::WorldRuntime &rt, const protocol::world_coord &position_abs,
            const std::int64_t uid, const bool remove ) const override {
            return cata_mp::client_change_construction(
                       rt, to_abs( position_abs ), uid, remove );
        }

        bool client_examine_pry(
            sim::WorldRuntime &rt, const item_location &tool,
            const protocol::world_coord &target_abs ) const override {
            return cata_mp::client_examine_pry( rt, tool, to_abs( target_abs ) );
        }

        bool client_take_down_furniture(
            sim::WorldRuntime &rt,
            const deployed_furniture_selection &choice ) const override {
            return cata_mp::client_take_down_furniture( rt, choice );
        }

        bool client_terrain_examine(
            sim::WorldRuntime &rt, const terrain_examine_selection &choice ) const override {
            return cata_mp::client_terrain_examine( rt, choice );
        }

        bool client_safe_interaction(
            sim::WorldRuntime &rt, const safe_interaction &choice ) const override {
            return cata_mp::client_safe_interaction( rt, choice );
        }

        bool client_fireplace_selection(
            sim::WorldRuntime &rt, const fireplace_selection &choice ) const override {
            return cata_mp::client_fireplace_selection( rt, choice );
        }

        bool client_finish_arc_furnace(
            sim::WorldRuntime &rt, const arc_furnace::completion &choice ) const override {
            return cata_mp::client_finish_arc_furnace( rt, choice );
        }

        bool client_stook_command(
            sim::WorldRuntime &rt, const stook::command &choice ) const override {
            return cata_mp::client_stook_command( rt, choice );
        }

        bool client_autoclave_command(
            sim::WorldRuntime &rt, const autoclave::command &choice ) const override {
            return cata_mp::client_autoclave_command( rt, choice );
        }

        bool client_mill_command(
            sim::WorldRuntime &rt, const mill::command &choice ) const override {
            return cata_mp::client_mill_command( rt, choice );
        }

        bool client_farming_command(
            sim::WorldRuntime &rt, const farming_command &command ) const override {
            return cata_mp::client_farming_command( rt, command );
        }

        bool client_kiln_command(
            sim::WorldRuntime &rt, const charcoal_kiln::command &command ) const override {
            return cata_mp::client_kiln_command( rt, command );
        }

        bool client_smoking_rack_command(
            sim::WorldRuntime &rt, const smoking_rack::command &command ) const override {
            return cata_mp::client_smoking_rack_command( rt, command );
        }

        bool client_fermentation_command(
            sim::WorldRuntime &rt,
            const fermentation_vessel::command &command ) const override {
            return cata_mp::client_fermentation_command( rt, command );
        }

        bool client_keg_command(
            sim::WorldRuntime &rt, const keg::command &command ) const override {
            return cata_mp::client_keg_command( rt, command );
        }

        bool client_furniture_reload(
            sim::WorldRuntime &rt, const furniture_reload::command &command ) const override {
            return cata_mp::client_furniture_reload( rt, command );
        }

        bool client_siphon_vehicle(
            Character &who, map &here, vehicle &target,
            const vehicle_part &part ) const override {
            return cata_mp::client_siphon_vehicle( who, here, target, part );
        }
};

} // namespace

std::unique_ptr<sim::session::IMpSessionHooks> create_mp_session_hooks()
{
    return std::make_unique<MpSessionHooksImpl>();
}

} // namespace ccb::session::mp
