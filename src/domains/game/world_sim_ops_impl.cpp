#include "domains/game/world_ops.h"

#include <string>
#include <vector>

#include "calendar.h"
#include "character_id.h"
#include "coordinates.h"
#include "domains/game/sim_world.h"
#include "enums.h"
#include "game.h"
#include "item_location.h"
#include "sim/world/world_sim_ops.h"
#include "type_id.h"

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
        explicit DomainWorldSimOps( ::game &gm ) noexcept : gm_( gm ) {}

        unsigned int seed() const override {
            return gm_.get_seed();
        }

        void set_seed( const unsigned int s ) override {
            gm_.set_seed( s );
        }

        std::string dimension_prefix_str() const override {
            return const_cast<::game &>( gm_ ).get_dimension_prefix().str();
        }

        void set_npcs_dirty() override {
            gm_.set_npcs_dirty();
        }

        void set_critter_died() override {
            gm_.set_critter_died();
        }

        int assign_mission_id() override {
            return gm_.assign_mission_id();
        }

        int assign_npc_id_raw() override {
            return gm_.assign_npc_id().get_value();
        }

        void observe_npc_id_raw( const int id ) override {
            gm_.observe_npc_id( character_id( id ) );
        }

        std::int64_t assign_item_uid() override {
            return gm_.assign_item_uid();
        }

        std::int64_t assign_monster_uid() override {
            return gm_.assign_monster_uid();
        }

        void observe_monster_uid( const std::int64_t uid ) override {
            gm_.observe_monster_uid( uid );
        }

        std::int64_t assign_vehicle_uid() override {
            return gm_.assign_vehicle_uid();
        }

        void observe_vehicle_uid( const std::int64_t uid ) override {
            gm_.observe_vehicle_uid( uid );
        }

        std::int64_t assign_construction_uid() override {
            return gm_.assign_construction_uid();
        }

        void observe_construction_uid( const std::int64_t uid ) override {
            gm_.observe_construction_uid( uid );
        }

        bool is_empty_bub( const ccb::protocol::world_coord &p ) override {
            return gm_.is_empty( to_bub( p ) );
        }

        bool is_empty_abs( map *here, const ccb::protocol::world_coord &p ) override {
            return gm_.is_empty( here, to_abs( p ) );
        }

        bool is_sheltered_bub( const ccb::protocol::world_coord &p ) override {
            return gm_.is_sheltered( to_bub( p ) );
        }

        bool is_sheltered_map( map *here, const ccb::protocol::world_coord &p ) override {
            return gm_.is_sheltered( here, to_bub( p ) );
        }

        bool is_in_sunlight_bub( const ccb::protocol::world_coord &p ) override {
            return gm_.is_in_sunlight( to_bub( p ) );
        }

        bool is_in_sunlight_map( map *here, const ccb::protocol::world_coord &p ) override {
            return gm_.is_in_sunlight( here, to_bub( p ) );
        }

        float natural_light_level( const int zlev ) const override {
            return gm_.natural_light_level( zlev );
        }

        unsigned char light_level( const int zlev ) const override {
            return gm_.light_level( zlev );
        }

        bool check_zone_bub( const std::string_view zone_id_str,
                             const ccb::protocol::world_coord &where ) const override {
            return gm_.check_zone( zone_type_id( std::string( zone_id_str ) ), to_bub( where ) );
        }

        bool is_dangerous_tile( const ccb::protocol::world_coord &dest ) const override {
            return gm_.is_dangerous_tile( to_bub( dest ) );
        }

        monster *place_critter_at( const std::string_view mtype_id_str,
                                   const ccb::protocol::world_coord &p ) override {
            return gm_.place_critter_at( mtype_id( std::string( mtype_id_str ) ), to_bub( p ) );
        }

        monster *place_critter_around( const std::string_view mtype_id_str,
                                       const ccb::protocol::world_coord &center,
                                       const int radius ) override {
            return gm_.place_critter_around( mtype_id( std::string( mtype_id_str ) ),
                                             to_bub( center ), radius );
        }

        bool find_nearby_spawn_point(
            const ccb::protocol::world_coord &target, const std::string_view mtype_id_str,
            const int min_radius, const int max_radius, ccb::protocol::world_coord &out_point,
            const bool outdoor_only, const bool indoor_only,
            const bool open_air_allowed ) override {
            tripoint_bub_ms pt;
            const bool found = mtype_id_str.empty()
                               ? gm_.find_nearby_spawn_point( to_bub( target ), min_radius, max_radius, pt,
                                   outdoor_only, indoor_only, open_air_allowed )
                               : gm_.find_nearby_spawn_point( to_bub( target ),
                                   mtype_id( std::string( mtype_id_str ) ), min_radius, max_radius, pt,
                                   outdoor_only, indoor_only, open_air_allowed );
            if( found ) {
                out_point = { pt.x(), pt.y(), pt.z() };
            }
            return found;
        }

        bool spawn_hallucination(
            const ccb::protocol::world_coord &p, const std::string_view mtype_id_str,
            const std::optional<std::int64_t> lifespan_turns ) override {
            if( mtype_id_str.empty() && !lifespan_turns.has_value() ) {
                return gm_.spawn_hallucination( to_bub( p ) );
            }
            std::optional<time_duration> span;
            if( lifespan_turns.has_value() ) {
                span = time_duration::from_turns( *lifespan_turns );
            }
            return gm_.spawn_hallucination( to_bub( p ), mtype_id( std::string( mtype_id_str ) ), span );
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
            return gm_.spawn_npc( to_bub( p ), string_id<npc_template>( std::string( npc_class_str ) ),
                                  unique_id, traits, span );
        }

        void remove_npc( const int char_id ) override {
            gm_.remove_npc( character_id( char_id ) );
        }

        void despawn_nonlocal_monsters() override {
            gm_.despawn_nonlocal_monsters();
        }

        std::vector<int> follower_ids() const override {
            std::vector<int> ids;
            const std::set<character_id> followers = const_cast<::game &>( gm_ ).get_follower_list();
            ids.reserve( followers.size() );
            for( const character_id &cid : followers ) {
                ids.push_back( cid.get_value() );
            }
            return ids;
        }

        void add_npc_follower( const int char_id ) override {
            gm_.add_npc_follower( character_id( char_id ) );
        }

        void remove_npc_follower( const int char_id ) override {
            gm_.remove_npc_follower( character_id( char_id ) );
        }

        std::vector<npc *> allies() override {
            return gm_.allies();
        }

        bool unique_npc_exists( const std::string_view uid ) override {
            return gm_.unique_npc_exists( std::string( uid ) );
        }

        npc *find_npc_by_unique_id( const std::string_view uid ) override {
            return gm_.find_npc_by_unique_id( std::string( uid ) );
        }

        void place_player( const ccb::protocol::world_coord &dest, const bool quick ) override {
            gm_.place_player( to_bub( dest ), quick );
        }

        void place_player_overmap( const ccb::protocol::world_coord &om_dest,
                                   const bool move_player ) override {
            gm_.place_player_overmap( to_abs_omt( om_dest ), move_player );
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
            return gm_.travel_to_dimension( dimension_id( std::string( destination ) ),
                                            npc_travellers, item_vec, bub_loc, veh );
        }

        void knockback( const ccb::protocol::world_coord &src,
                        const ccb::protocol::world_coord &dst,
                        const int force, const int stun, const int dam_mult ) override {
            gm_.knockback( to_bub( src ), to_bub( dst ), force, stun, dam_mult );
        }

        bool cancel_activity_or_ignore_query(
            const int distraction_type_val, const std::string &text ) override {
            return gm_.cancel_activity_or_ignore_query(
                       static_cast<distraction_type>( distraction_type_val ), text );
        }

        bool portal_storm_query(
            const int distraction_type_val, const std::string &text ) override {
            return gm_.portal_storm_query(
                       static_cast<distraction_type>( distraction_type_val ), text );
        }

        vehicle *remoteveh() override {
            return gm_.remoteveh();
        }

        void setremoteveh( vehicle *veh ) override {
            gm_.setremoteveh( veh );
        }

        bool step_headless_turn( const bool process_activities ) override {
            return gm_.step_headless_turn( process_activities );
        }

        int safe_mode_value() const override {
            return static_cast<int>( gm_.sim_world().safe_mode );
        }

        bool phasing_move_enchant(
            Character &who, const protocol::world_coord &dest_loc,
            const int phase_distance ) override {
            return gm_.phasing_move_enchant(
                       who, tripoint_bub_ms( dest_loc.x, dest_loc.y, dest_loc.z ),
                       phase_distance );
        }

        std::vector<lua_turn_task> *avatar_turn_tasks() override {
            return &gm_.sim_world().lua_avatar_turn_tasks;
        }

    private:
        ::game &gm_;
};

} // namespace

std::unique_ptr<ccb::sim::IWorldSimOps> create_world_sim_ops( ::game &gm )
{
    return std::make_unique<DomainWorldSimOps>( gm );
}

} // namespace ccb::domains::game