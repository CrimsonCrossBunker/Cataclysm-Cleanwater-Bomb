#pragma once
#ifndef CATA_SRC_DOMAINS_VEHICLES_VEHICLE_PART_H
#define CATA_SRC_DOMAINS_VEHICLES_VEHICLE_PART_H

// Extracted vehicle_part and turret_data declarations from vehicle.h.

#include <array>
#include <climits>
#include <cstdint>
#include <map>
#include <set>
#include <stack>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/systems/colony.h"
#include "domains/systems/coordinates.h"
#include "domains/vehicles/vehicle_types.h"
#include "item.h"
#include "domains/items/item_group.h"
#include "domains/items/item_location.h"
#include "domains/map/line.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

class Character;
class JsonObject;
class JsonOut;
class map;
class npc;
class vehicle;
struct firearm_sweep;
struct itype;
class vpart_info;
struct RGBColor;
struct RGBColorPair;

/**
 * Structure, describing vehicle part (i.e., wheel, seat)
 */
struct vehicle_part {
        friend vehicle;
        friend class veh_interact;
        friend class vehicle_activity_actor;
        friend class vehicle_cursor;
        friend class vehicle_stack;
        friend item_location;
        friend class turret_data;

        // DefaultConstructible, with vpart_id::NULL_ID type and default base item
        vehicle_part();
        // constructs part with \p type and std::move()-ing \p base as part's base
        vehicle_part( const vpart_id &type, item &&base );
        // constructs part with \p type and std::move()-ing \p base as part's base, installed_with as salvageable components
        vehicle_part( const vpart_id &type, item &&base, std::vector<item> &installed_with );
        vehicle_part( const vehicle_part & ) = default;
        vehicle_part( vehicle_part && ) = default;
        vehicle_part &operator=( const vehicle_part & ) = default;
        vehicle_part &operator=( vehicle_part && ) = default;
        ~vehicle_part() = default;

        // gets reference to the current base item
        const item &get_base() const;
        // Salvageable components
        std::vector<item> get_salvageable( time_point turn = calendar::turn_zero ) const;
        // set part base to \p new_base, std::move()-ing it
        void set_base( item &&new_base );

        /**
         * Vehicle part display color (tinting), ported from CBN.
         *
         * The color is stored directly in the base item's variables (as a hex
         * string), so it is persisted with saves and travels with the part when
         * it is removed and reinstalled on another vehicle. There is no separate
         * cached copy to keep in sync.
         */
        /** Painted color, or the part type's default color when unpainted (unless \p ignore_default). */
        RGBColorPair get_color( bool ignore_default = false ) const;
        /** Assign a paint color, stored on the base item. No-op for NO_PAINT parts. */
        void set_color( const RGBColor &bg, const RGBColor &fg );
        /** True if this part has an explicitly assigned (painted or spawned) color. */
        bool has_custom_color() const;

        bool has_flag( const vp_flag flag ) const noexcept {
            const uint32_t flag_as_uint32 = static_cast<uint32_t>( flag );
            return ( flags & flag_as_uint32 ) == flag_as_uint32;
        }
        void set_flag( const vp_flag flag ) noexcept {
            flags |= static_cast<uint32_t>( flag );
        }
        void remove_flag( const vp_flag flag ) noexcept {
            flags &= ~static_cast<uint32_t>( flag );
        }

        /**
         * Translated name of a part inclusive of any current status effects
         * with_prefix as true indicates the durability symbol should be prepended
         */
        std::string name( bool with_prefix = true ) const;

        struct carried_part_data {
            tripoint_rel_ms mount; // if value is tripoint_rel_ms::zero this is the pivot
            units::angle face_dir; // direction relative to the carrier vehicle
            std::string veh_name;  // carried vehicle name this part belongs to

            void deserialize( const JsonObject &data );
            void serialize( JsonOut &json ) const;
        };

        using carried_stack_t = std::stack<carried_part_data, std::vector<carried_part_data>>;
        // each time this vehicle part is racked this will push the data required to unrack to stack
        carried_stack_t carried_stack;

        /** Specific type of fuel, charges or ammunition currently contained by a part */
        itype_id ammo_current() const;

        /** Maximum amount of fuel, charges or ammunition that can be contained by a part */
        int ammo_capacity( const ammotype &ammo ) const;

        /** Maximum amount of fuel, charges or ammunition that can be contained by a part */
        int item_capacity( const itype_id &stuffing_id ) const;

        /** Amount of fuel, charges or ammunition currently contained by a part */
        int ammo_remaining() const;
        int remaining_ammo_capacity() const;

        /** Type of fuel used by an engine */
        itype_id fuel_current() const;
        /** Set an engine to use a different type of fuel */
        bool fuel_set( const itype_id &fuel );
        /**
         * Set fuel, charges or ammunition for this part removing any existing ammo
         * @param ammo specific type of ammo (must be compatible with vehicle part)
         * @param qty maximum ammo (capped by part capacity) or negative to fill to capacity
         * @return amount of ammo actually set or negative on failure
         */
        int ammo_set( const itype_id &ammo, int qty = -1, time_point turn = calendar::turn_zero );

        /** Remove all fuel, charges or ammunition (if any) from this part */
        void ammo_unset();

        /**
         * Consume fuel, charges or ammunition (if available)
         * @param qty maximum amount of ammo that should be consumed
         * @param pos current reality bubble location of part from which ammo is being consumed
         * @return amount consumed which will be between 0 and specified qty
         */
        int ammo_consume( int qty, map *here, const tripoint_bub_ms &pos );

        /**
         * Consume fuel by energy content.
         * @param ftype Type of fuel to consume
         * @param wanted_energy Energy to consume
         * @return Energy actually consumed
         */
        units::energy consume_energy( const itype_id &ftype, units::energy wanted_energy );

        /* @return true if part in current state be reloaded optionally with specific itype_id */
        bool can_reload( const item &obj = item() ) const;

        // No need to serialize this, it can simply be reinitialized after starting a new game.
        turret_cpu cpu; //NOLINT(cata-serialize)
        /**
         * If this part is capable of wholly containing something, process the
         * items in there.
         * @param pos Position of this part for item::process
         * @param e_heater Engine has a heater and is on
         */
        void process_contents( map &here, const tripoint_bub_ms &pos, bool e_heater );

        /**
         *  Try adding @param liquid to tank optionally limited by @param qty
         *  @return whether any of the liquid was consumed (which may be less than qty)
         */
        bool fill_with( item &liquid, int qty = INT_MAX );

        /** Current faults affecting this part (if any) */
        const std::set<fault_id> &faults() const;

        /** Does this vehicle part have a fault with this flag */
        bool has_fault_flag( const std::string &searched_flag ) const;

        bool has_fault( const fault_id &fault ) const;

        /** Faults which could potentially occur with this part (if any) */
        std::set<fault_id> faults_potential() const;

        /** Try to set fault returning false if specified fault cannot occur with this item */
        bool fault_set( const fault_id &f );

        void load_furniture( map &here, const tripoint_bub_ms &from );
        void unload_furniture( map &here, const tripoint_bub_ms &to );

        /**
         *  Get NPC currently assigned to this part (seat, turret etc)?
         *  @note checks crew member is alive and currently allied to the player
         *  @return nullptr if no valid crew member is currently assigned
         */
        npc *crew( const ccb::sim::WorldRuntime *world ) const;

        /** Set crew member for this part (seat, turret etc) who must be a player ally)
         *  @return true if part can have crew members and passed npc was suitable
         */
        bool set_crew( const npc &who );

        /** Remove any currently assigned crew member for this part */
        void unset_crew();

        /** Reset the target for this part. */
        void reset_target( const tripoint_abs_ms &pos );

        /**
         * @name Part capabilities
         *
         * A part can provide zero or more capabilities. Some capabilities are mutually
         * exclusive, for example a part cannot be both a fuel tank and battery
         */
        /*@{*/

        /** Can this part provide power or propulsion? */
        bool is_engine() const;

        /** Is this any type of vehicle light? */
        bool is_light() const;

        /** Can this part store fuel of any type
         * @skip_broke exclude broken parts
         */
        bool is_fuel_store( bool skip_broke = true ) const;

        /** Can this part contain liquid fuels? */
        bool is_tank() const;

        /** Does this part currently contain some liquid? */
        bool contains_liquid() const;

        /** Can this part store electrical charge? */
        bool is_battery() const;

        /** Is this part a reactor? */
        bool is_reactor() const;

        /** is this part currently unable to retain to fluid/charge?
         *  this doesn't take into account whether or not the part has any contents
         *  remaining to leak
         */
        bool is_leaking() const;

        /** Can this part function as a turret? */
        bool is_turret() const;

        /** Can a player or NPC use this part as a seat? */
        bool is_seat() const;

        bool is_wheel() const;

        /* if this is a carried part, what is the name of the carried vehicle */
        std::string carried_name() const;
        /*@}*/

    public:
        /** mount point: x is on the forward/backward axis, y is on the left/right axis */
        point_rel_ms mount;

        /** Fixed deck, independent of temporary ramp displacement. */
        int mount_level = 0;
        tripoint_rel_ms mount_pos3() const {
            return tripoint_rel_ms( mount, mount_level );
        }

        /** mount translated to face.dir [0] and turn_dir [1] */
        std::array<tripoint_rel_ms, 2> precalc = { { tripoint_rel_ms( -1, -1, 0 ), tripoint_rel_ms( -1, -1, 0 ) } };

        /** Exact continuous rotated offset in world tiles (meters) from vehicle origin for face [0] and turn_dir [1] */
        std::array<rl_vec2d, 2> world_offset = { { rl_vec2d( 0.0, 0.0 ), rl_vec2d( 0.0, 0.0 ) } }; // NOLINT(cata-serialize)

        /** temporarily held projected position */
        tripoint_abs_ms next_pos = tripoint_abs_ms( -1, -1, 0 ); // NOLINT(cata-serialize)

        /** current part health with range [0,durability] */
        int hp() const;

        /** Current part damage in same units as item::damage. */
        int damage() const;
        /** Current part degradation of part base */
        int degradation() const;
        /** max damage of part base */
        int max_damage() const;
        /** damage level of part base */
        int damage_level() const;
        // @returns true if part can be repaired, accounting for part degradation
        bool is_repairable() const;

        /** Current part damage as a percentage of maximum, with 0.0 being perfect condition */
        double damage_percent() const;
        /** Current part health as a percentage of maximum, with 1.0 being perfect condition */
        double health_percent() const;

        /** The leaking thresold for the boat hull */
        double floating_leak_threshold() const;

        /** parts are considered broken at zero health */
        bool is_broken() const;

        /** Is this an enabled autoclave, dishwasher, or washing machine? */
        bool is_cleaner_on() const;

        /** parts are unavailable if broken or if carried is true, if they have the CARRIED flag */
        bool is_unavailable( bool carried = true ) const;
        /** parts are available if they aren't unavailable */
        bool is_available( bool carried = true ) const;

        /*
         * @param veh the vehicle containing this part.
         * @return npc object with suitable attributes for targeting a vehicle turret.
        */
        npc &get_targeting_npc( vehicle &veh );
        /*@}*/

        // in cm^2
        int contact_area() const;

        // Part's base rolling resistance, plus any modifiers from faults etc
        float rolling_resistance() const;

        // Part's base move penalty, plus any modifiers from faults etc
        int move_penalty() const;

        /** how much blood covers part (in turns). */
        int blood = 0;

        /**
         * if tile provides cover.
         * WARNING: do not read it directly, use vpart_position::is_inside() instead
         */
        bool inside = false; // NOLINT(cata-serialize)

        /**
         * true if this part is removed. The part won't disappear until the end of the turn
         * so our indices can remain consistent.
         */
        bool removed = false; // NOLINT(cata-serialize)
        bool enabled = true;
        // set by power_parts() on deficit, cleared by grid resolution on recovery
        bool power_disabled = false;

        /** ID of player passenger */
        character_id passenger_id;

        /** door is open */
        bool open = false;

        /** door is locked */
        bool locked = false;

        // If the part's sprite/symbol shouldn't be shown
        bool hidden = false;

        /** direction the part is facing */
        units::angle direction = 0_degrees;

        /**
         * Coordinates for some kind of target; jumper cables and turrets use this
         * Two coordinate pairs are stored: actual target point, and target vehicle center.
         */
        std::pair<tripoint_abs_ms, tripoint_abs_ms> target = { tripoint_abs_ms::invalid, tripoint_abs_ms::invalid };

        /** If it's a part with variants, which variant it is */
        std::string variant;

        time_point last_disconnected = calendar::before_time_starts;

        // Runtime-only tracking of turns already powered live on-map since vehicle::last_update
        // so off-map thermal appliance catch-up does not double-bill active parts.
        time_point last_live_power_turn = calendar::before_time_starts; // NOLINT(cata-serialize)
        int live_power_turns_since_update = 0; // NOLINT(cata-serialize)

        time_point last_charged = calendar::turn_zero;

        // Widened from private for stateless vehicle solvers in WP4.5.
        // part type definition
        // note: this could be a const& but doing so would require hassle with implementing
        // operator= and deserializing the part, this must be always a valid pointer
        const vpart_info *info_; // NOLINT(cata-serialize)
        // flags storage, see vp_flag
        uint32_t flags = 0;
        // part base item, e.g. the container of a TANK, gun of the turret, etc...
        item base;
        // tools attached to VEH_TOOLS parts
        std::vector<item> tools;
        // items of CARGO parts
        cata::colony<item> items;
        // Salvageable components
        std::vector<item> salvageable;

        /** Preferred ammo type when multiple are available */
        itype_id ammo_pref = itype_id::NULL_ID();

        /**
         *  What NPC (if any) is assigned to this part (seat, turret etc)?
         *  @see vehicle_part::crew() accessor which excludes dead and non-allied NPC's
         */
        character_id crew_id;

        /** Get part definition common to all parts of this type */
        const vpart_info &info() const;

        void serialize( JsonOut &json ) const;
        void deserialize( const JsonObject &data );
        /**
         * Returns an ItemList of the pieces that should arise from breaking
         * this part.
         */
        item_group::ItemList pieces_for_broken_part( const time_point &now ) const;

        /* probably should be private, but I'm too lazy to write setters and getters */
        bool is_fake = false; // NOLINT(cata-serialize)
        bool is_active_fake = false; // NOLINT(cata-serialize)
        int fake_part_to = -1; // NOLINT(cata-serialize)
        int fake_protrusion_on = -1; // NOLINT(cata-serialize)
        bool has_fake = false; // NOLINT(cata-serialize)
        int fake_part_at = -1; // NOLINT(cata-serialize)

        bool is_real_or_active_fake() const {
            return !is_fake || is_active_fake;
        }
};

class turret_data
{
        friend vehicle;

    public:
        turret_data() = default;
        turret_data( vehicle *veh, vehicle_part *part )
            : veh( veh ), part( part ) {}
        turret_data( const turret_data & ) = delete;
        turret_data &operator=( const turret_data & ) = delete;
        turret_data( turret_data && ) = default;
        turret_data &operator=( turret_data && ) = default;

        /** Is this a valid instance? */
        explicit operator bool() const {
            return veh && part;
        }

        std::string name() const;

        /** Get base item location */
        item_location base();
        item_location base() const;

        /** @returns true if turret is using vehicle tanks or batteries */
        bool uses_vehicle_tanks_or_batteries() const;

        /** Quantity of ammunition available for use */
        int ammo_remaining() const;

        /** Maximum quantity of ammunition turret can itself contain */
        int ammo_capacity( const ammotype &ammo ) const;

        /** Specific ammo data or returns nullptr if no ammo available */
        const itype *ammo_data() const;

        /** Specific ammo type or returns "null" if no ammo available */
        itype_id ammo_current() const;

        /** What ammo is available for this turret (may be multiple if uses tanks) */
        std::set<itype_id> ammo_options() const;

        /** Attempts selecting ammo type and returns true if selection was valid */
        bool ammo_select( const itype_id &ammo );

        /** Effects inclusive of any from ammo loaded from tanks */
        std::set<ammo_effect_str_id> ammo_effects() const;

        /** Maximum range considering current ammo (if any) */
        int range() const;

        /**
         * Check if target is in range of this turret (considers current ammo)
         * Assumes this turret's status is 'ready'
         */
        bool in_range( const tripoint_abs_ms &target ) const;

        /**
         * Prepare the turret for firing, called by firing function.
         * This sets up vehicle tanks, recoil adjustments, vehicle rooftop status,
         * and performs any other actions that must be done before firing a turret.
         * @param p the player that is firing the gun, subject to recoil adjustment.
         */
        void prepare_fire( Character &you, int sweep_rounds = 0 );

        /**
         * Reset state after firing a prepared turret, called by the firing function.
         * @param p the player that just fired (or attempted to fire) the turret.
         * @param shots the number of shots fired by the most recent call to turret::fire.
         */
        void post_fire( map *here, Character &you, int shots );

        /**
         * Fire the turret's gun at a given target.
         * @param p the player firing the turret, passed to pre_fire and post_fire calls.
         * @param target coordinates that will be fired on.
         * @return the number of shots actually fired (may be zero).
         */
        int fire( Character &c, map *here, const tripoint_bub_ms &target,
                  const firearm_sweep *sweep = nullptr, bool automatic = false );

        bool can_reload() const;
        bool can_unload() const;

        std::vector<multimag_display_pocket> multimag_display_state() const;

        enum class status : int {
            invalid,
            no_ammo,
            no_power,
            ready
        };

        status query() const;

    private:
        double cached_recoil = 0;
        // Vehicle source bindings populated by prepare_fire for multimag
        // turrets and consumed by post_fire to bill the same store. Lifetime
        // is one fire() call; not serialized.
        std::map<std::string, multimag_pocket_state> mm_bindings_;

    protected:
        vehicle *veh = nullptr;
        vehicle_part *part = nullptr;
};

#endif // CATA_SRC_DOMAINS_VEHICLES_VEHICLE_PART_H
