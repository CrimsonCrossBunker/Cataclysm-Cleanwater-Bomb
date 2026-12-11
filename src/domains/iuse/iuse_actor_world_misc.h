#pragma once
#ifndef CATA_SRC_DOMAINS_IUSE_IUSE_ACTOR_WORLD_MISC_H
#define CATA_SRC_DOMAINS_IUSE_IUSE_ACTOR_WORLD_MISC_H

#include "domains/iuse/iuse_actor_transform_tools.h"


class heal_actor : public iuse_actor
{
    public:
        /** How much hp to restore when healing limbs? */
        float limb_power = 0.0f;
        /** How much hp to restore when healing head? */
        float head_power = 0.0f;
        /** How much hp to restore when healing torso? */
        float torso_power = 0.0f;
        /** How many intensity levels will be applied when healing limbs? */
        float bandages_power = 0.0f;
        /** Extra intensity levels gained per skill level when healing limbs. */
        float bandages_scaling = 0.0f;
        /** How many intensity levels will be applied when healing limbs? */
        float disinfectant_power = 0.0f;
        /** Extra intensity levels gained per skill level when healing limbs. */
        float disinfectant_scaling = 0.0f;
        /** How many levels of bleeding effect intensity can it remove (dressing efficiency). */
        int bleed = 0;
        /** Chance to remove bite effect. */
        float bite = 0.0f;
        /** Chance to remove infected effect. */
        float infect = 0.0f;
        /** Cost in moves to use the item. */
        int move_cost = 100;
        /** Extra hp gained per skill level when healing limbs. */
        float limb_scaling = 0.0f;
        /** Extra hp gained per skill level when healing head. */
        float head_scaling = 0.0f;
        /** Extra hp gained per skill level when healing torso. */
        float torso_scaling = 0.0f;
        /** Effects to apply to patient on finished healing. */
        std::vector<iuse::effect_data> effects;
        /**
         * Item produced on finished healing. For example, bloody rag.
         * If the used item is a tool it, it will be turned into the used up item.
         * If it is not a tool a new item with this id will be created.
         */
        itype_id used_up_item_id;
        int used_up_item_quantity = 1;
        int used_up_item_charges = 1;
        std::set<flag_id> used_up_item_flags;

        /** How much hp would `healer` heal using this actor on `healed` body part. */
        int get_heal_value( const Character &healer, bodypart_id healed ) const;
        /** How many intensity levels will be applied using this actor by `healer`. */
        int get_bandaged_level( const Character &healer ) const;
        /** How many intensity levels will be applied using this actor by `healer`. */
        int get_disinfected_level( const Character &healer ) const;
        /** How many intensity levels of bleeding will be reduced using this actor by `healer`. */
        int get_stopbleed_level( const Character &healer ) const;
        int healing_cost( const Character &healer ) const;
        bool can_treat_part( const Character &patient, const bodypart_id &part ) const;
        /** Does the actual healing. Returns charges used. */
        int finish_using( Character &healer, Character &patient, item &it, bodypart_id healed ) const;

        bodypart_id use_healing_item( Character &healer, Character &patient, item &it, bool force ) const;

        explicit heal_actor( const std::string &type = "heal" ) : iuse_actor( type ) {}

        bool is_healing_actor() const override {
            return true;
        }
        float healing_limb_power() const override {
            return limb_power;
        }
        float healing_head_power() const override {
            return head_power;
        }
        float healing_torso_power() const override {
            return torso_power;
        }
        float healing_bandages_power() const override {
            return bandages_power;
        }
        float healing_disinfectant_power() const override {
            return disinfectant_power;
        }
        int healing_bleed_level() const override {
            return bleed;
        }
        float healing_bite_chance() const override {
            return bite;
        }
        float healing_infect_chance() const override {
            return infect;
        }
        int healing_move_cost() const override {
            return move_cost;
        }
        int healing_stopbleed_level( const Character &healer ) const override {
            return get_stopbleed_level( healer );
        }
        int healing_action_cost( const Character &healer ) const override {
            return healing_cost( healer );
        }
        bool can_treat_bodypart( const Character &patient, const bodypart_id &part ) const override {
            return can_treat_part( patient, part );
        }
        int finish_healing( Character &healer, Character &patient, item &it,
                            bodypart_id healed ) const override {
            return finish_using( healer, patient, it, healed );
        }
        bodypart_id choose_healing_part( Character &healer, Character &patient,
                                         item &it, bool force ) const override {
            return use_healing_item( healer, patient, it, force );
        }

        ~heal_actor() override = default;
        void load( const JsonObject &obj, const std::string & ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *p, item &it, map *here,
                                const tripoint_bub_ms &pos ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
        void info( const item &, std::vector<iteminfo> & ) const override;
        void info_for_character( const item &, std::vector<iteminfo> &,
                                 const Character *who ) const override;
};

class place_trap_actor : public iuse_actor
{
    public:
        struct data {
            data();
            trap_str_id trap;
            /** The message shown when the trap has been set. */
            translation done_message;
            /** Amount of practice of the "trap" skill. */
            int practice = 0;
            /** Move points that are used when placing the trap. */
            int moves = 100;
            void load( const JsonObject &obj );
            void deserialize( const JsonObject &obj ) {
                load( obj );
            }
        };
        /** Whether one can place the trap when underwater. */
        bool allow_underwater = false;
        /** Whether one can place the trap directly under the character itself. */
        bool allow_under_player = false;
        /** Whether the trap needs solid neighbor squares (e.g. for trap wire). */
        bool needs_solid_neighbor = false;
        /**
         * Contains a terrain id of the terrain that must exist in a neighbor square to allow
         * placing this trap. If empty, it is ignored. This is for example for snare traps.
         */
        ter_str_id needs_neighbor_terrain;
        /** Data that applies to unburied traps and to traps that *can * not be buried. */
        data unburied_data;
        /**
         * Contains the question asked when the player can bury the trap. Something like "Bury the trap?"
         */
        translation bury_question;
        /** Data that applies to buried traps. */
        data buried_data;
        /**
         * The trap that makes up the outer layer of a multi-tile trap. This is not supported for buried traps!
         */
        trap_str_id outer_layer_trap;
        bool is_allowed( Character &p, const tripoint_bub_ms &pos, const std::string &name ) const;

        explicit place_trap_actor( const std::string &type = "place_trap" );
        ~place_trap_actor() override = default;
        void load( const JsonObject &obj, const std::string & ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *p, item &it, map *here, const tripoint_bub_ms & ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
};

class emit_actor : public iuse_actor
{
    public:
        std::set<emit_id> emits;
        /** If true multiplies the emits by number of charges on the item. */
        bool scale_qty = false;

        explicit emit_actor( const std::string &type = "emit_actor" ) : iuse_actor( type ) {}
        ~emit_actor() override = default;
        bool supports_owned_activation() const override {
            return true;
        }
        void load( const JsonObject &obj, const std::string & ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *, item &it, map *here,
                                const tripoint_bub_ms &pos ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
        void finalize( const itype_id &my_item_type ) override;
};

class saw_barrel_actor : public iuse_actor
{
    public:
        explicit saw_barrel_actor( const std::string &type = "saw_barrel" ) : iuse_actor( type ) {}

        void load( const JsonObject &jo, const std::string & ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *p, item &it, map *, const tripoint_bub_ms & ) const override;
        std::unique_ptr<iuse_actor> clone() const override;

        ret_val<void> can_use_on( const Character &you, const item &it, const item &target ) const;
};

class saw_stock_actor : public iuse_actor
{
    public:
        explicit saw_stock_actor( const std::string &type = "saw_stock" ) : iuse_actor( type ) {}

        void load( const JsonObject &jo, const std::string & ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *p, item &it, map *, const tripoint_bub_ms & ) const override;
        std::unique_ptr<iuse_actor> clone() const override;

        ret_val<void> can_use_on( const Character &you, const item &it, const item &target ) const;
};

// this adds a pocket to a molle item
class molle_attach_actor : public iuse_actor
{
    public:
        explicit molle_attach_actor( const std::string &type = "attach_molle" ) : iuse_actor( type ) {}
        std::optional<int> molle_pocket_capacity() const override {
            return size;
        }

        int size;
        int moves;

        void load( const JsonObject &jo, const std::string & ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *p, item &it, map *, const tripoint_bub_ms & ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
};

// this removes a pocket from a molle item
class molle_detach_actor : public iuse_actor
{
    public:
        explicit molle_detach_actor( const std::string &type = "detach_molle" ) : iuse_actor( type ) {}

        int moves;

        void load( const JsonObject &jo, const std::string & ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *p, item &it, map *, const tripoint_bub_ms & ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
};

class install_bionic_actor : public iuse_actor
{
    public:
        explicit install_bionic_actor( const std::string &type = "install_bionic" ) : iuse_actor( type ) {}

        void load( const JsonObject &, const std::string & ) override {}
        using iuse_actor::use;
        std::optional<int> use( Character *p, item &it, map *, const tripoint_bub_ms & ) const override;
        using iuse_actor::can_use;
        ret_val<void> can_use( const Character &, const item &it, map *,
                               const tripoint_bub_ms & ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
        void finalize( const itype_id &my_item_type ) override;
};

class detach_gunmods_actor : public iuse_actor
{
    public:
        explicit detach_gunmods_actor( const std::string &type = "detach_gunmods" ) : iuse_actor( type ) {}

        void load( const JsonObject &, const std::string & ) override {}
        using iuse_actor::use;
        std::optional<int> use( Character *p, item &it, map *, const tripoint_bub_ms & ) const override;
        using iuse_actor::can_use;
        ret_val<void> can_use( const Character &, const item &it, map *,
                               const tripoint_bub_ms & ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
        void finalize( const itype_id &my_item_type ) override;
};

class modify_gunmods_actor : public iuse_actor
{
    public:
        explicit modify_gunmods_actor( const std::string &type = "modify_gunmods" ) : iuse_actor( type ) {}

        void load( const JsonObject &, const std::string & ) override {}
        using iuse_actor::use;
        std::optional<int> use( Character *p, item &it, map */*here*/,
                                const tripoint_bub_ms &pos ) const override;
        using iuse_actor::can_use;
        ret_val<void> can_use( const Character &, const item &it, map *,
                               const tripoint_bub_ms & ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
        void finalize( const itype_id &my_item_type ) override;
};

class link_up_actor : public iuse_actor
{
    public:
        /** Maximum length of the cable. At -1, will use the item type's max_charges. */
        int cable_length = -1;
        /** Charge rate in watts */
        units::power charge_rate = 0_W;
        /** (this) out of 1.0 chance to successfully add 1 charge every charge interval */
        float efficiency = 0.85f;
        /** (Optional) The move cost to attach the cable. */
        int move_cost = 5;
        /** (Optional) Text displayed in the activation screen, defaults to "Plug in / Manage cables". */
        translation menu_text;

        std::set<link_state> targets;
        std::set<std::string> can_extend;

        int query_link_action( Character &who, const item &it ) const;
        item_location query_supply_device( Character &who, link_state supply ) const;
        bool can_attach_supply( Character &who, const item &cable, link_state supply,
                                const item_location &device ) const;
        std::optional<int> attach_supply( Character &who, item &cable, map &here,
                                          link_state supply, item_location device ) const;
        void detach_link( Character &who, item_location cable, bool owned ) const;
        bool valid_activation_choices( const item_activation_choices &choices,
                                       const time_point &now = calendar::turn_zero ) const override;
        bool supports_owned_activation() const override {
            return true;
        }
        const link_up_actor *get_link_up_actor() const override { return this; }
        std::optional<int> use_with_choices( Character *who, item &it, map *here,
                                             const tripoint_bub_ms &pos,
                                             const item_activation_choices &choices ) const override;
        std::optional<int> link_to_veh_app( Character *p, item &it, bool to_ports ) const;
        // Native link transaction after the caller has selected and validated the endpoint.
        std::optional<int> attach_to_vehicle( Character &who, item &it, map &here,
                                              const vpart_position &endpoint, bool to_ports ) const;
        std::optional<int> link_tow_cable( Character *p, item &it, bool to_towing ) const;
        std::optional<int> attach_tow_cable( Character &who, item &it, map &here,
                                             const vpart_position &endpoint, bool to_towing ) const;
        bool compatible_extension( const item &cable, const item &selected ) const;
        item_location query_cable_extension( Character &who, const item_location &cable ) const;
        bool confirm_cable_extension( Character &who, item_location cable, item_location selected,
                                      bool &allow_spill ) const;
        std::optional<int> extend_cable( Character &who, map &here, item_location cable,
                                         item_location selected, bool allow_spill ) const;
        std::optional<int> link_extend_cable( Character *p, item &it, map *here,
                                              const tripoint_bub_ms &pnt ) const;
        std::optional<int> remove_extensions( Character *p, item &it ) const;

        link_up_actor() : iuse_actor( "link_up" ) {}

        bool can_extend_electrical_devices() const override {
            return can_extend.count( "ELECTRICAL_DEVICES" ) > 0;
        }
        bool supports_vehicle_port_link() const override;
        bool query_cable_link_choices( Character &who, map &here,
                                       const item_location &cable,
                                       cable_link_selection &selection_out ) const override;
        bool valid_cable_link_choice( Character &who, map &here, const item &cable,
                                      const cable_link_selection &selection ) const override;

        ~link_up_actor() override = default;
        void load( const JsonObject &jo, const std::string & ) override;
        std::unique_ptr<iuse_actor> clone() const override;
        std::string get_name() const override;
        void info( const item &, std::vector<iteminfo> & ) const override;
        using iuse_actor::use;
        std::optional<int> use( Character *p, item &it, map *here,
                                const tripoint_bub_ms &pos ) const override;
};

class deploy_tent_actor : public iuse_actor
{
    public:
        string_id<furn_t> wall;
        string_id<furn_t> floor;
        std::optional<string_id<furn_t>> floor_center;
        string_id<furn_t> door_opened;
        string_id<furn_t> door_closed;
        int radius = 1;
        std::optional<itype_id> broken_type;

        deploy_tent_actor() : iuse_actor( "deploy_tent" ) {}

        ~deploy_tent_actor() override = default;
        void load( const JsonObject &obj, const std::string & ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *, item &, map *here, const tripoint_bub_ms & ) const override;
        std::unique_ptr<iuse_actor> clone() const override;

        bool check_intact( map &here, const tripoint_bub_ms &center ) const override;
        bool matches_deployed_floor( const furn_str_id &id ) const override {
            return ( floor_center && *floor_center == id ) ||
                   ( !floor_center && floor == id );
        }
        int collapsed_tent_radius() const override {
            return radius;
        }
        std::optional<itype_id> tent_broken_item_type() const override {
            return broken_type;
        }
};

/**
* Weigh yourself on a bathroom scale. or something.
*/
class weigh_self_actor : public iuse_actor
{
    public:
        // max weight this device can handle before showing "error"
        units::mass max_weight;

        explicit weigh_self_actor( const std::string &type = "weigh_self" ) : iuse_actor( type ) {}

        ~weigh_self_actor() override = default;
        void load( const JsonObject &jo, const std::string & ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *p, item &, map *, const tripoint_bub_ms & ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
        void info( const item &, std::vector<iteminfo> & ) const override;
};

/**
 * Modify clothing
 */
class sew_advanced_actor : public iuse_actor
{
    public:
        /** Materials */
        std::set<material_id> materials;
        /** Clothing mods */
        std::vector<clothing_mod_id> clothing_mods;
        /** Skill used */
        skill_id used_skill;

        explicit sew_advanced_actor( const std::string &type = "sew_advanced" ) : iuse_actor( type ) {}

        ~sew_advanced_actor() override = default;
        void load( const JsonObject &obj, const std::string & ) override;
        void finalize( const itype_id &my_item_type ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *p, item &it, map *here, const tripoint_bub_ms & ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
};

/**
 * Activate an array of effect_on_conditions
 */
class effect_on_conditions_actor : public iuse_actor
{
    public:
        std::vector<effect_on_condition_id> eocs;
        translation description;
        translation menu_text;
        /**does the item requires to be worn to be activable*/
        bool need_worn = false;
        /**does the item requires to be wielded to be activable*/
        bool need_wielding = false;
        explicit effect_on_conditions_actor( const std::string &type = "effect_on_conditions" ) :
            iuse_actor(
                type ) {}
        bool consume;

        ~effect_on_conditions_actor() override = default;
        void load( const JsonObject &obj, const std::string &src ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *p, item &it, map *here,
                                const tripoint_bub_ms &pos ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
        std::string get_name() const override;
        void info( const item &, std::vector<iteminfo> & ) const override;
};

#endif // CATA_SRC_DOMAINS_IUSE_IUSE_ACTOR_WORLD_MISC_H
