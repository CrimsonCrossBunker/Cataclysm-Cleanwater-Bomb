#include "domains/game/world_ops.h"

#include <array>
#include <string>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/character/player_session_state.h"
#include "domains/game/game_internal.h"
#include "domains/game/sim_world.h"
#include "domains/systems/enums.h"
#include "domains/items/item_location.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_sim_ops.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/type_id.h"

namespace ccb::domains::game
{

namespace
{

tripoint_bub_ms to_bub( const ccb::protocol::world_coord &c ) noexcept
{
    return tripoint_bub_ms{ c.x, c.y, c.z };
}

tripoint_abs_ms to_abs( const ccb::protocol::world_coord &c ) noexcept
{
    return tripoint_abs_ms{ c.x, c.y, c.z };
}

tripoint_abs_omt to_abs_omt( const ccb::protocol::world_coord &c ) noexcept
{
    return tripoint_abs_omt{ c.x, c.y, c.z };
}

class DomainWorldSimOps final : public ccb::sim::IWorldSimOps
{
    public:
        explicit DomainWorldSimOps( ccb::sim::WorldRuntime &wr ) noexcept : wr_( wr ) {}

        unsigned int seed() const override {
            return ccb::domains::game::get_seed( wr_ );
        }

        void set_seed( const unsigned int s ) override {
            ccb::domains::game::set_seed( wr_, s );
        }

        std::string dimension_prefix_str() const override {
            return ccb::domains::game::get_dimension_prefix( wr_ ).str();
        }

        void set_npcs_dirty() override {
            ccb::domains::game::set_npcs_dirty( wr_ );
        }

        void set_critter_died() override {
            ccb::domains::game::set_critter_died( wr_ );
        }

        int assign_mission_id() override {
            return ccb::domains::game::assign_mission_id( wr_ );
        }

        int assign_npc_id_raw() override {
            return ccb::domains::game::assign_npc_id( wr_ ).get_value();
        }

        void observe_npc_id_raw( const int id ) override {
            ccb::domains::game::observe_npc_id( wr_, character_id( id ) );
        }

        std::int64_t assign_item_uid() override {
            return ccb::domains::game::assign_item_uid( wr_ );
        }

        std::int64_t assign_monster_uid() override {
            return ccb::domains::game::assign_monster_uid( wr_ );
        }

        void observe_monster_uid( const std::int64_t uid ) override {
            ccb::domains::game::observe_monster_uid( wr_, uid );
        }

        std::int64_t assign_vehicle_uid() override {
            return ccb::domains::game::assign_vehicle_uid( wr_ );
        }

        void observe_vehicle_uid( const std::int64_t uid ) override {
            ccb::domains::game::observe_vehicle_uid( wr_, uid );
        }

        std::int64_t assign_construction_uid() override {
            return ccb::domains::game::assign_construction_uid( wr_ );
        }

        void observe_construction_uid( const std::int64_t uid ) override {
            ccb::domains::game::observe_construction_uid( wr_, uid );
        }

        bool is_empty_bub( const ccb::protocol::world_coord &p ) override {
            return ccb::domains::game::is_empty( wr_, to_bub( p ) );
        }

        bool is_empty_abs( map *here, const ccb::protocol::world_coord &p ) override {
            return ccb::domains::game::is_empty( wr_, here, to_abs( p ) );
        }

        bool is_sheltered_bub( const ccb::protocol::world_coord &p ) override {
            return ccb::domains::game::is_sheltered( wr_, to_bub( p ) );
        }

        bool is_sheltered_map( map *here, const ccb::protocol::world_coord &p ) override {
            return ccb::domains::game::is_sheltered( wr_, here, to_bub( p ) );
        }

        bool is_in_sunlight_bub( const ccb::protocol::world_coord &p ) override {
            return ccb::domains::game::is_in_sunlight( wr_, to_bub( p ) );
        }

        bool is_in_sunlight_map( map *here, const ccb::protocol::world_coord &p ) override {
            return ccb::domains::game::is_in_sunlight( wr_, here, to_bub( p ) );
        }

        float natural_light_level( const int zlev ) const override {
            return ccb::domains::game::natural_light_level( wr_, zlev );
        }

        unsigned char light_level( const int zlev ) const override {
            return ccb::domains::game::light_level( wr_, zlev );
        }

        bool check_zone_bub( const std::string_view zone_id_str,
                             const ccb::protocol::world_coord &where ) const override {
            return ccb::domains::game::check_zone(
                       wr_, zone_type_id( std::string( zone_id_str ) ), to_bub( where ) );
        }

        bool is_dangerous_tile( const ccb::protocol::world_coord &dest ) const override {
            return ccb::domains::game::is_dangerous_tile( wr_, to_bub( dest ) );
        }

        monster *place_critter_at( const std::string_view mtype_id_str,
                                   const ccb::protocol::world_coord &p ) override {
            return ccb::domains::game::place_critter_at(
                       wr_, mtype_id( std::string( mtype_id_str ) ), to_bub( p ) );
        }

        monster *place_critter_around( const std::string_view mtype_id_str,
                                       const ccb::protocol::world_coord &center,
                                       const int radius ) override {
            return ccb::domains::game::place_critter_around(
                       wr_, mtype_id( std::string( mtype_id_str ) ), to_bub( center ), radius );
        }

        bool find_nearby_spawn_point(
            const ccb::protocol::world_coord &target, const std::string_view mtype_id_str,
            const int min_radius, const int max_radius, ccb::protocol::world_coord &out_point,
            const bool outdoor_only, const bool indoor_only,
            const bool open_air_allowed ) override {
            tripoint_bub_ms pt;
            const bool found = mtype_id_str.empty()
                               ? ccb::domains::game::find_nearby_spawn_point(
                                   wr_, to_bub( target ), min_radius, max_radius, pt,
                                   outdoor_only, indoor_only, open_air_allowed )
                               : ccb::domains::game::find_nearby_spawn_point(
                                   wr_, to_bub( target ), mtype_id( std::string( mtype_id_str ) ),
                                   min_radius, max_radius, pt, outdoor_only, indoor_only,
                                   open_air_allowed );
            if( found ) {
                out_point = { pt.x(), pt.y(), pt.z() };
            }
            return found;
        }

        bool spawn_hallucination(
            const ccb::protocol::world_coord &p, const std::string_view mtype_id_str,
            const std::optional<std::int64_t> lifespan_turns ) override {
            if( mtype_id_str.empty() && !lifespan_turns.has_value() ) {
                return ccb::domains::game::spawn_hallucination( wr_, to_bub( p ) );
            }
            std::optional<time_duration> span;
            if( lifespan_turns.has_value() ) {
                span = time_duration::from_turns( *lifespan_turns );
            }
            return ccb::domains::game::spawn_hallucination(
                       wr_, to_bub( p ), mtype_id( std::string( mtype_id_str ) ), span );
        }

        bool spawn_npc(
            const ccb::protocol::world_coord &p, const std::string_view npc_class_str,
            std::string &unique_id, const std::vector<std::string> &trait_ids,
            const std::optional<std::int64_t> lifespan_turns ) override {
            std::vector<trait_id> traits;
            traits.reserve( trait_ids.size() );
            for( const std::string &t : trait_ids ) {
                traits.emplace_back( t );
            }
            std::optional<time_duration> span;
            if( lifespan_turns.has_value() ) {
                span = time_duration::from_turns( *lifespan_turns );
            }
            return ccb::domains::game::spawn_npc(
                       wr_, to_bub( p ), string_id<npc_template>( std::string( npc_class_str ) ),
                       unique_id, traits, span );
        }

        void remove_npc( const int char_id ) override {
            ccb::domains::game::remove_npc( wr_, character_id( char_id ) );
        }

        void despawn_nonlocal_monsters() override {
            ccb::domains::game::despawn_nonlocal_monsters( wr_ );
        }

        std::vector<int> follower_ids() const override {
            std::vector<int> ids;
            const std::set<character_id> followers = ccb::domains::game::get_follower_list( wr_ );
            ids.reserve( followers.size() );
            for( const character_id &cid : followers ) {
                ids.push_back( cid.get_value() );
            }
            return ids;
        }

        void add_npc_follower( const int char_id ) override {
            ccb::domains::game::add_npc_follower( wr_, character_id( char_id ) );
        }

        void remove_npc_follower( const int char_id ) override {
            ccb::domains::game::remove_npc_follower( wr_, character_id( char_id ) );
        }

        std::vector<npc *> allies() override {
            return ccb::domains::game::allies( wr_ );
        }

        bool unique_npc_exists( const std::string_view uid ) override {
            return ccb::domains::game::unique_npc_exists( wr_, std::string( uid ) );
        }

        npc *find_npc_by_unique_id( const std::string_view uid ) override {
            return ccb::domains::game::find_npc_by_unique_id( wr_, std::string( uid ) );
        }

        void place_player( const ccb::protocol::world_coord &dest, const bool quick ) override {
            ccb::domains::game::place_player( wr_, to_bub( dest ), quick );
        }

        void place_player_overmap( const ccb::protocol::world_coord &om_dest,
                                   const bool move_player ) override {
            ccb::domains::game::place_player_overmap( wr_, to_abs_omt( om_dest ), move_player );
        }

        bool travel_to_dimension(
            const std::string_view destination, const std::vector<npc *> &npc_travellers,
            const item_location *items, const std::size_t item_count,
            const std::optional<ccb::protocol::world_coord> &item_travellers_location,
            vehicle *veh ) override {
            std::vector<item_location> item_vec;
            if( items != nullptr && item_count > 0 ) {
                item_vec.assign( items, items + item_count );
            }
            std::optional<tripoint_bub_ms> bub_loc;
            if( item_travellers_location.has_value() ) {
                bub_loc = to_bub( *item_travellers_location );
            }
            return ccb::domains::game::travel_to_dimension(
                       wr_, dimension_id( std::string( destination ) ),
                       npc_travellers, item_vec, bub_loc, veh );
        }

        void knockback( const ccb::protocol::world_coord &src,
                        const ccb::protocol::world_coord &dst,
                        const int force, const int stun, const int dam_mult ) override {
            ccb::domains::game::knockback( wr_, to_bub( src ), to_bub( dst ), force, stun, dam_mult );
        }

        bool cancel_activity_or_ignore_query(
            const int distraction_type_val, const std::string &text ) override {
            return ccb::domains::game::cancel_activity_or_ignore_query(
                       wr_, static_cast<distraction_type>( distraction_type_val ), text );
        }

        bool portal_storm_query(
            const int distraction_type_val, const std::string &text ) override {
            return ccb::domains::game::portal_storm_query(
                       wr_, static_cast<distraction_type>( distraction_type_val ), text );
        }

        vehicle *remoteveh() override {
            return ccb::domains::game::remoteveh( wr_ );
        }

        void setremoteveh( vehicle *veh ) override {
            ccb::domains::game::setremoteveh( wr_, veh );
        }

        bool step_headless_turn( const bool process_activities ) override {
            return ccb::domains::game::step_headless_turn( wr_, process_activities );
        }

        int safe_mode_value() const override {
            return static_cast<int>( ccb::internal::game_split::sim_world_ref( wr_ ).safe_mode );
        }

        bool phasing_move_enchant(
            Character &who, const protocol::world_coord &dest_loc,
            const int phase_distance ) override {
            return ccb::domains::game::phasing_move_enchant(
                       wr_, who, tripoint_bub_ms( dest_loc.x, dest_loc.y, dest_loc.z ),
                       phase_distance );
        }

        std::vector<lua_turn_task> *avatar_turn_tasks() override {
            return &ccb::internal::game_split::sim_world_ref( wr_ ).lua_avatar_turn_tasks;
        }

        ccb::sim::MonsterVisibleSummary monster_visible_summary() const override {
            const monster_visible_info &visible =
                ccb::domains::character::get_mon_visible( wr_.u() );
            ccb::sim::MonsterVisibleSummary summary;
            for( std::size_t idx = 0; idx < summary.directions.size(); ++idx ) {
                auto &dir = summary.directions[idx];
                dir.monster_groups = visible.unique_mons[idx].size();
                std::int64_t monster_count = 0;
                for( const auto &entry : visible.unique_mons[idx] ) {
                    monster_count += entry.second;
                }
                dir.monsters = monster_count;
                dir.npcs = visible.unique_types[idx].size();
                dir.dangerous = idx < visible.dangerous.size() ? visible.dangerous[idx] : false;
            }
            summary.dangerous_in_proximity = visible.has_dangerous_creature_in_proximity;
            summary.newly_seen = visible.new_seen_mon.size();
            return summary;
        }

        bool monster_visible_dangerous( const int dir ) const override {
            const monster_visible_info &visible =
                ccb::domains::character::get_mon_visible( wr_.u() );
            return dir >= 0 && static_cast<std::size_t>( dir ) < visible.dangerous.size() &&
                   visible.dangerous[static_cast<std::size_t>( dir )];
        }

        bool has_seen_snippet( const std::string_view id ) const override {
            return ccb::domains::character::has_seen_snippet(
                       wr_.u(), snippet_id( std::string( id ) ) );
        }

        void add_snippet( const std::string_view id ) override {
            ccb::domains::character::add_snippet(
                wr_.u(), snippet_id( std::string( id ) ) );
        }

        std::vector<std::string> known_snippets() const override {
            const std::set<snippet_id> &known =
                ccb::domains::character::get_snippets( wr_.u() );
            std::vector<std::string> out;
            out.reserve( known.size() );
            for( const snippet_id &id : known ) {
                out.push_back( id.str() );
            }
            return out;
        }

        int talk_to_npc( Character &who, npc &target, const std::string &topic ) override {
            static_assert( static_cast<int>( avatar_talk_to_result::not_started ) == 0 &&
                           static_cast<int>( avatar_talk_to_result::rejected ) == 1 &&
                           static_cast<int>( avatar_talk_to_result::completed ) == 2 );
            return static_cast<int>( ccb::domains::character::talk_to(
                                         who, talker::create( &target ), false, false, false,
                                         topic, std::string(), false ) );
        }

        void talk_to_topics(
            Character &who, const std::vector<std::string> &topics ) override {
            ccb::domains::character::talk_to(
                who, talker::create( topics ), false, false, true );
        }

        void control_npc_menu( Character &who ) override {
            ccb::domains::character::control_npc_menu( who );
        }

        void control_npc( Character &who, npc &target ) override {
            ccb::domains::character::control_npc( who, target );
        }

        void insert_follower_id( Character &owner, const int follower_id ) override {
            ccb::domains::character::follower_ids( owner ).insert( character_id( follower_id ) );
        }

        void erase_follower_id( Character &owner, const int follower_id ) override {
            ccb::domains::character::follower_ids( owner ).erase( character_id( follower_id ) );
        }

        bool has_player_session( const Character &who ) const override {
            return ccb::domains::character::has_player_session( who );
        }

        void copy_translocator( const protocol::world_coord &src,
                                const protocol::world_coord &dst ) override {
            ccb::domains::character::translocators( wr_.u() ).copy_translocator(
                to_abs_omt( src ), to_abs_omt( dst ) );
        }

        void ensure_dimension_rollback_snapshot() override {
            ccb::domains::game::ensure_dimension_rollback_snapshot( wr_ );
        }

    private:
        ccb::sim::WorldRuntime &wr_;
};

} // namespace

std::unique_ptr<ccb::sim::IWorldSimOps> create_world_sim_ops( ccb::sim::WorldRuntime &wr )
{
    return std::make_unique<DomainWorldSimOps>( wr );
}

} // namespace ccb::domains::game
