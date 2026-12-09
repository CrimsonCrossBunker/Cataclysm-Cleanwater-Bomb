#pragma once
#ifndef CATA_SRC_VEHICLE_H
#define CATA_SRC_VEHICLE_H

#include <array>
#include <climits>
#include <cstdint>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stack>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/items/active_item_cache.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_bitset.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_id.h"
#include "domains/map/clzones.h"
#include "domains/systems/colony.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/global_vars.h"
#include "domains/items/item_group.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/npc/npc.h"
#include "domains/map/point.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/safe_reference.h"
#include "domains/dialogue/talker.h"
#include "domains/map/tileray.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_turning.h"
#include "domains/vehicles/vehicle_uid.h"
#include "domains/vehicles/vehicle_part.h"
#include "domains/vehicles/vehicle_types.h"
#include "sim/vehicles/vehicle_topology.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"

// IWYU pragma: no_forward_declare npc // behind unique_ptr
class Character;
struct firearm_sweep;
class Creature;
class JsonArray;
class JsonObject;
class JsonOut;
class effect_source;
class monster;
class veh_menu;
class vehicle;
enum class ter_furn_flag : int;
struct RGBColor;
struct RGBColorPair;
struct islot_comestible;
struct itype;
struct vehicle_part;
template <typename E> struct enum_traits;
class item_location;

class vehicle
{
        friend struct vehicle_ui;
    private:
        vehicle_uid uid_; // persistent unique identifier, survives save/load
        safe_reference_anchor anchor; // NOLINT(cata-serialize)
        vehicle &operator=( const vehicle & ) = default;

    public:
        using rackable_vehicle = ::rackable_vehicle;
        using unrackable_vehicle = ::unrackable_vehicle;
        static constexpr int max_deck_level = 10;
        class autodrive_controller;

        global_variables::impl_t values;
        std::vector<std::string> chat_topics; // What it has to say.
        enchant_cache enchantment_cache; //NOLINT(cata-serialize)
        std::map<efftype_id, effect> effects;
        std::set<point_abs_ms> collision_check_points; // NOLINT(cata-serialize)
        units::power linked_item_epower_this_turn; // NOLINT(cata-serialize)
        units::power recharge_epower_this_turn; // NOLINT(cata-serialize)
        faction_id owner = faction_id::NULL_ID();
        faction_id old_owner = faction_id::NULL_ID();
        mutable double coefficient_air_resistance = 1; // NOLINT(cata-serialize)
        mutable double coefficient_rolling_resistance = 1; // NOLINT(cata-serialize)
        mutable double coefficient_water_resistance = 1; // NOLINT(cata-serialize)
        mutable double draft_m = 1; // NOLINT(cata-serialize)
        mutable double hull_height = 0.3; // NOLINT(cata-serialize)
        mutable tripoint_abs_ms occupied_cache_pos = tripoint_abs_ms::invalid; // NOLINT(cata-serialize)
        mutable units::angle occupied_cache_direction = 0_degrees; // NOLINT(cata-serialize)
        mutable bool occupied_cache_no_fake = false; // NOLINT(cata-serialize)
        mutable std::set < tripoint_abs_ms > occupied_points; // NOLINT(cata-serialize)
        std::vector < vehicle_part > parts; // NOLINT(cata-serialize)
        std::map<tripoint_rel_ms, vpart_edge_info> edges; // NOLINT(cata-serialize)
        std::vector < int > alternators; // NOLINT(cata-serialize)
        std::vector < int > engines; // NOLINT(cata-serialize)
        std::vector < int > reactors; // NOLINT(cata-serialize)
        std::vector < int > solar_panels; // NOLINT(cata-serialize)
        std::vector < int > wind_turbines; // NOLINT(cata-serialize)
        std::vector < int > water_wheels; // NOLINT(cata-serialize)
        std::vector < int > sails; // NOLINT(cata-serialize)
        std::vector < int > funnels; // NOLINT(cata-serialize)
        std::vector < int > emitters; // NOLINT(cata-serialize)
        std::vector < int > loose_parts; // NOLINT(cata-serialize)
        std::vector < int > wheelcache; // NOLINT(cata-serialize)
        std::vector < int > rotors; // NOLINT(cata-serialize)
        std::vector < int > balloons; // NOLINT(cata-serialize)
        std::vector < int > propellers; // NOLINT(cata-serialize)
        std::vector < int > rail_wheelcache; // NOLINT(cata-serialize)
        std::vector < int > steering; // NOLINT(cata-serialize)
        std::vector < int > speciality; // NOLINT(cata-serialize)
        std::vector < int > floating; // NOLINT(cata-serialize)
        std::vector < int > batteries; // NOLINT(cata-serialize)
        std::vector < int > fuel_containers; // NOLINT(cata-serialize)
        std::vector < int > turret_locations; // NOLINT(cata-serialize)
        std::vector < int > mufflers; // NOLINT(cata-serialize)
        std::vector < int > planters; // NOLINT(cata-serialize)
        std::vector < int > accessories; // NOLINT(cata-serialize)
        std::vector < int > cable_ports; // NOLINT(cata-serialize)
        std::vector < int > fake_parts; // NOLINT(cata-serialize)
        std::vector < int > control_req_parts; // NOLINT(cata-serialize)
        std::string name;   // vehicle name
        vproto_id type;
        std::map < point_rel_ms, std::vector < int>> relative_parts; // NOLINT(cata-serialize)
        std::set < label > labels;         // stores labels
        std::set < std::string > tags;     // Properties of the vehicle
        std::map < itype_id, units::energy > fuel_remainder;
        std::map < itype_id, units::energy > fuel_used_last_turn;
        std::unordered_multimap < tripoint_rel_ms, zone_data > loot_zones;
        active_item_cache active_items; // NOLINT(cata-serialize)
        bool magic = false;
        std::optional < time_duration > summon_time_limit = std::nullopt;
        std::optional < smart_controller_cache > smart_controller_state = std::nullopt;
        std::optional < smart_controller_config > smart_controller_cfg = std::nullopt;
        bool has_enabled_smart_controller = false; // NOLINT(cata-serialize)
        mutable units::mass mass_cache; // NOLINT(cata-serialize)
        mutable point_rel_ms pivot_cache; // NOLINT(cata-serialize)
        mutable point_rel_ms mount_max; // NOLINT(cata-serialize)
        mutable point_rel_ms mount_min; // NOLINT(cata-serialize)
        mutable point_rel_ms mass_center_precalc; // NOLINT(cata-serialize)
        mutable point_rel_ms mass_center_no_precalc; // NOLINT(cata-serialize)
        tripoint_abs_ms autodrive_local_target =
            tripoint_abs_ms::zero; // current node the autopilot is aiming for
        std::shared_ptr < autodrive_controller > active_autodrive_controller; // NOLINT(cata-serialize)
        tripoint_abs_sm sm_pos = tripoint_abs_sm::zero; // NOLINT(cata-serialize)
        int alternator_load = 0; // NOLINT(cata-serialize)
        time_point last_update = calendar::before_time_starts;
        point_sm_ms pos = point_sm_ms::zero;
        int velocity = 0;
        int avg_velocity = 0;
        int cruise_velocity = 0;
        int vertical_velocity = 0;
        int om_id = 0;
        units::angle turn_dir = 0_degrees;
        std::optional<vehicle_turning_arc> turning_arc; // NOLINT(cata-serialize)
        units::angle last_turn = 0_degrees;
        float of_turn = 0.0f; // NOLINT(cata-serialize)
        float of_turn_carry = 0.0f;
        units::power extra_drag = 0_W; // NOLINT(cata-serialize)
        std::optional < time_point > theft_time;
        std::array < units::angle, 2 > pivot_rotation = { { 0_degrees, 0_degrees } };
        bounding_box rail_wheel_bounding_box; // NOLINT(cata-serialize)
        point_rel_ms front_left; // NOLINT(cata-serialize)
        point_rel_ms front_right; // NOLINT(cata-serialize)
        towing_data tow_data;
        std::array < point_rel_ms, 2 > pivot_anchor;
        tileray face;
        tileray move;
        bool no_refresh = false; // NOLINT(cata-serialize)
        bool farming_in_progress = false; // NOLINT(cata-serialize)
        bool on_move_in_progress = false; // NOLINT(cata-serialize)
        mutable bool pivot_dirty = true; // NOLINT(cata-serialize)
        mutable bool mass_dirty = true; // NOLINT(cata-serialize)
        mutable bool mass_center_precalc_dirty = true; // NOLINT(cata-serialize)
        mutable bool mass_center_no_precalc_dirty = true; // NOLINT(cata-serialize)
        mutable bool coeff_rolling_dirty = true; // NOLINT(cata-serialize)
        mutable bool coeff_air_dirty = true; // NOLINT(cata-serialize)
        mutable bool coeff_water_dirty = true; // NOLINT(cata-serialize)
        mutable bool coeff_air_changed = true; // NOLINT(cata-serialize)
        mutable bool in_deep_water = false;
        mutable bool in_water = false;
        mutable bool is_flying = false;
        bool flyable = true;
        int requested_z_change = 0;
        bool is_on_ramp = false;
        bool is_autodriving = false;
        bool is_following = false;
        bool is_patrolling = false;
        std::optional < character_id > following_character;
        faction_id patrol_faction = your_fac;
        bool all_wheels_on_one_axis = false; // NOLINT(cata-serialize)
        bool engine_on = false;
        bool tracking_on = false;
        bool is_locked = false;
        bool is_alarm_on = false;
        bool camera_on = false;
        bool autopilot_on = false;
        bool precollision_on = true;
        bool skidding = false;
        bool check_environmental_effects = false; // NOLINT(cata-serialize)
        bool insides_dirty = true; // NOLINT(cata-serialize)
        bool is_falling = false;
        bool zones_dirty = true; // NOLINT(cata-serialize)
        std::uint64_t map_cache_revision = 0; // NOLINT(cata-serialize)
        unsigned char vehicle_noise = 0;

        void set_value( const std::string &key, diag_value value );
        template <typename... Args>
        void set_value( const std::string &key, Args... args ) {
            set_value( key, diag_value{ std::forward<Args>( args )... } );
        }
        void remove_value( const std::string &key );
        diag_value const &get_value( const std::string &key ) const;
        diag_value const *maybe_get_value( const std::string &key ) const;
        void clear_values();
        void add_chat_topic( const std::string &topic );
        int get_passenger_count( bool hostile ) const;
        void recalculate_enchantment_cache();
        void process_effects();
        void remove_effect( const efftype_id &eff_id );
        bool has_effect( const efftype_id &eff_id ) const;
        std::vector<std::reference_wrapper<const effect>> get_effects() const;
        void add_effect( const effect_source &source, const efftype_id &eff_id, const time_duration &dur,
                         bool permanent = false, int intensity = 0 );
        bool has_visible_effect();
        static vehicle *find_vehicle( const map &here, const tripoint_abs_ms &where );
        static vehicle *find_vehicle_by_uid( map &here, int64_t uid );
        static vehicle *find_vehicle_using_parts( const map &here,  const tripoint_abs_ms &where );
        explicit vehicle( const vproto_id &proto_id,
                          const ccb::sim::WorldRuntime *world = nullptr );
        vehicle( const vehicle & ) = delete;
        ~vehicle();
        vehicle &operator=( vehicle && ) = default;
        const vehicle_uid &uid() const {
            return uid_;
        }
        void ensure_uid();
        void apply_color_palette( const vehicle_prototype &proto );
        void suspend_refresh();
        void enable_refresh();
        void refresh( bool remove_fakes = true );
        void refresh_active_item_cache();
        safe_reference<vehicle> get_safe_reference();
        void set_hp( vehicle_part &pt, int qty, bool keep_degradation, int new_degradation = -1 );
        bool mod_hp( vehicle_part &pt, int qty );
        bool player_in_control( const map &here, const Character &p ) const;
        bool player_is_driving_this_veh( map *here ) const;
        bool remote_controlled( const Character &p ) const;
        void init_state( map &placed_on, int init_veh_fuel, veh_spawn_status init_veh_status,
                         bool force_status = false );
        void serialize( JsonOut &json ) const;
        void deserialize( const JsonObject &data );
        void deserialize_parts( const JsonArray &data );
        bool is_towing() const;
        bool has_tow_attached() const;
        bool is_towed() const;
        bool is_appliance() const;
        bool is_owned_by( const Character &c, bool available_to_take = false ) const;
        bool is_old_owner( const Character &c, bool available_to_take = false ) const;
        std::string get_owner_name() const;
        void set_old_owner( const faction_id &temp_owner ) {
            theft_time = calendar::now( world() );
            old_owner = temp_owner;
        }
        void remove_old_owner() {
            theft_time = std::nullopt;
            old_owner = faction_id::NULL_ID();
        }
        void set_owner( const faction_id &new_owner ) {
            owner = new_owner;
        }
        void set_owner( const Character &c );
        faction_id get_owner() const {
            return owner;
        }
        faction_id get_old_owner() const {
            return old_owner;
        }
        bool has_owner() const {
            return !owner.is_null();
        }
        bool has_old_owner() const {
            return !old_owner.is_null();
        }
        bool handle_potential_theft( Character const &you, bool check_only = false, bool prompt = true );
        bool start_engine( map &here, vehicle_part &vp );
        bool start_engine( map &here, vehicle_part &vp, Character &driver );
        void stop_engines( map &here );
        void rename( const std::string &new_name );
        bool is_powergrid() const;
        item_location part_base( int p );
        vehicle_part_range get_all_parts() const;
        vehicle_part_with_fakes_range get_all_parts_with_fakes( bool with_inactive = false ) const;
        vehicle_part_with_feature_range < std::string > get_avail_parts( std::string feature ) const;
        vehicle_part_with_feature_range < vpart_bitflags > get_avail_parts( vpart_bitflags f ) const;
        vehicle_part_with_feature_range < std::string > get_parts_including_carried(
            std::string feature ) const;
        vehicle_part_with_feature_range < vpart_bitflags > get_parts_including_carried(
            vpart_bitflags f ) const;
        vehicle_part_with_feature_range < std::string > get_any_parts( std::string feature ) const;
        vehicle_part_with_feature_range < vpart_bitflags > get_any_parts( vpart_bitflags f ) const;
        vehicle_part_with_feature_range < std::string > get_enabled_parts( std::string feature ) const;
        vehicle_part_with_feature_range < vpart_bitflags > get_enabled_parts( vpart_bitflags f ) const;
        std::vector<int> parts_at_relative( const point_rel_ms &dp, bool use_cache,
                                            bool include_fake = false ) const;
        std::vector<int> parts_at_relative( const tripoint_rel_ms &dp, bool use_cache,
                                            bool include_fake = false ) const;
        int part_with_feature( const point_rel_ms &pt, const std::string &f, bool unbroken,
                               bool include_fake = false ) const;
        int part_with_feature( const tripoint_rel_ms &pt, const std::string &f, bool unbroken,
                               bool include_fake = false ) const;
        int part_with_feature( const point_rel_ms &pt, vpart_bitflags f, bool unbroken,
                               bool include_fake = false ) const;
        int part_with_feature( const tripoint_rel_ms &pt, vpart_bitflags f, bool unbroken,
                               bool include_fake = false ) const;
        int part_with_feature( int p, vpart_bitflags f, bool unbroken, bool include_fake = false ) const;
        int avail_part_with_feature( const point_rel_ms &pt, const std::string &f ) const;
        int avail_part_with_feature( const tripoint_rel_ms &pt, const std::string &f ) const;
        int avail_part_with_feature( int p, vpart_bitflags f ) const;
        int avail_linkable_part( const point_rel_ms &pt, bool to_ports ) const;
        int avail_linkable_part( const tripoint_rel_ms &pt, bool to_ports ) const;
        bool has_part( const std::string &flag, bool enabled = false ) const;
        bool has_part( map *here, const tripoint_bub_ms &pos, const std::string &flag,
                       bool enabled = false ) const;
        bool has_part( const tripoint_abs_ms &pos, const std::string &flag, bool enabled = false ) const;
        tiny_bitset has_parts( const std::vector < std::string > &flags, bool enabled = false ) const;
        std::vector < vehicle_part * > get_parts_at( map *here, const tripoint_bub_ms &pos,
                const std::string &flag,
                part_status_flag condition );
        std::vector < vehicle_part * > get_parts_at( const tripoint_abs_ms &pos,
                const std::string &flag,
                part_status_flag condition );
        bool can_enable( map &here, const vehicle_part &pt, bool alert = false ) const;
        std::vector < int > all_parts_at_location( const vpart_location_id &location ) const;
        int part_at( const point_rel_ms &dp ) const;
        int part_displayed_at( const point_rel_ms &dp, bool include_fake = false,
                               bool below_roof = true, bool roof = true ) const;
        int part_displayed_at( const tripoint_rel_ms &dp, bool include_fake = false,
                               bool below_roof = true, bool roof = true ) const;
        int roof_at_part( int p ) const;
        int index_of_part( const vehicle_part *part, bool include_removed = false ) const;
        std::vector < int > boarded_parts() const;
        std::vector < rider_data > get_riders() const;
        bool is_passenger( Character &c ) const;
        Character *get_passenger( int you ) const;
        bool has_driver( map &here ) const;
        Character *get_driver( map &here ) const;
        monster *get_monster( const map &here, int p ) const;
        bool enclosed_at( map *here, const tripoint_bub_ms
                          &pos ); // not const because it calls refresh_insides;
        bool enclosed_at( const tripoint_abs_ms &pos ); // not const because it calls refresh_insides;
        tripoint_abs_ms pos_abs() const;
        tripoint_abs_omt pos_abs_omt() const;
        tripoint_bub_ms pos_bub( const map &here ) const;
        tripoint_bub_ms bub_part_pos( const map &here, int index ) const;
        tripoint_bub_ms bub_part_pos( const map &here, const vehicle_part &pt ) const;
        tripoint_abs_ms abs_part_pos( int index ) const;
        tripoint_abs_ms abs_part_pos( const vehicle_part &pt ) const;
        std::map < itype_id, int > fuels_left( ) const;
        int64_t fuel_left( map &here, const itype_id &ftype,
                           const std::function < bool( const vehicle_part & ) > &filter = return_true < const vehicle_part
                               & > )
        const;
        int fuel_capacity( map &here, const itype_id &ftype ) const;
        std::map < itype_id, units::power > fuel_usage() const;
        units::power net_battery_charge_rate( map &here, bool include_reactors ) const;
        std::pair < int, int > connected_battery_power_level( const map &here ) const;
        bool is_battery_available( map &here ) const;
        units::mass total_mass( map &here ) const;
        units::mass unloaded_mass() const;
        int acceleration( map &here, bool fueled = true, int at_vel_in_vmi = -1 ) const;
        bool is_moving() const;
        bool can_use_rails( map &here ) const;
        int max_velocity( map &here, bool fueled = true ) const;
        int max_reverse_velocity( map &here, bool fueled = true ) const;
        int safe_velocity( map &here, bool fueled = true ) const;
        bool can_float( map &here ) const;
        bool is_in_water( bool deep_water = false ) const;
        bool is_watercraft() const;
        double lift_thrust_of_rotorcraft( map &here, bool fuelled, bool safe = false ) const;
        double total_balloon_lift() const;
        bool has_sufficient_rotorlift( map &here ) const;
        bool has_sufficient_balloonlift( map &here ) const;
        bool is_flying_in_air() const;
        bool is_rotorcraft( map &here ) const;
        bool is_airship( map &here ) const;
        bool is_flyable() const;
        float forward_velocity() const;
        veh_collision part_collision( map &here, int part, const tripoint_abs_ms &p,
                                      bool just_detect, bool bash_floor );
        static double hit_probability( const item &it, const vehicle_part *vp_wheel );
        static bool use_vehicle_tool( vehicle &veh, map *here, const tripoint_bub_ms &vp_pos,
                                      const itype_id &tool_type,
                                      bool no_invoke = false );
        static std::map < std::string, multimag_pocket_state > prepare_multimag_pockets(
            vehicle &veh, map &here, item &tool, const gun_mode_id &mode,
            const itype_id &preferred_primary = itype_id::NULL_ID() );
        static std::map < std::string, multimag_pocket_state > prepare_multimag_pockets(
            vehicle &veh, map &here, item &tool );
        static void drain_back_multimag( vehicle &veh, map &here, const item &tool,
                                         const std::map < std::string, multimag_pocket_state > &bindings );
        void make_active( item_location &loc );
        std::optional < vehicle_stack::iterator > add_item( map &here, vehicle_part &vp, const item &itm );
        int add_charges( map &here, vehicle_part &vp, const item &itm );
        void restore_cargo( map &here, vehicle_part &part, std::vector<item> contents );
        bool remove_item( vehicle_part &vp, item *it );
        vehicle_stack::iterator remove_item( vehicle_part &vp, const vehicle_stack::const_iterator &it );
        vehicle_stack get_items( const vehicle_part &vp ) const;
        vehicle_stack get_items( vehicle_part &vp );
        std::vector < item > &get_tools( vehicle_part &vp );
        const std::vector < item > &get_tools( const vehicle_part &vp ) const;
        void place_spawn_items( map &here );
        void place_zones( map &pmap ) const;
        bool decrement_summon_timer( map &here );
        void stop( map &here );
        void refresh_insides();
        void unboard_all( map &here ) const;
        bool assign_seat( vehicle_part &pt, const npc &who );
        const std::set < tripoint_abs_ms > &get_points( bool force_refresh = false,
                bool no_fake = false ) const;
        std::list < item > use_charges( map &here, const vpart_position &vp, const itype_id &type,
                                        int &quantity,
                                        const std::function < bool( const item & ) > &filter, bool in_tools = false );
        void toggle_tracking();
        bool start_engine( map &here, vehicle_part &vp, bool turn_on );
        void set_submap_moved( map *here, const tripoint_bub_sm &p );
        std::string disp_name() const;
        bool refresh_zones();
        std::vector < std::reference_wrapper < const vehicle_part>> real_parts() const;
        int part_count() const;
        int part_count_real() const;
        int part_count_real_cached() const;
        vehicle_part &part( int part_num );
        const vehicle_part &part( int part_num ) const;
        int get_non_fake_part( int part_num ) const;
        void add_tag( const std::string &tag );
        bool has_tag( const std::string &tag ) const;
        static bool is_auto_cookable( const item &it );
        static void finish_auto_cooked_item( item &it, const islot_comestible &comest,
                                             const time_point &now );
        static bool advance_auto_cooker_item_once( item &it, int energy_per_turn_kj,
                const time_point &now );
        void bind_world( ccb::sim::WorldRuntime *w ) noexcept;
        ccb::sim::WorldRuntime *world() const noexcept {
            return world_.get();
        }
    private:
        ccb::sim::WorldBinding world_; // NOLINT(cata-serialize)
};

#include "domains/vehicles/vehicle_remove_part_handler.h"

#endif // CATA_SRC_VEHICLE_H
