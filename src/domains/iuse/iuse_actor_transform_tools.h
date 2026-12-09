#pragma once
#ifndef CATA_SRC_DOMAINS_IUSE_IUSE_ACTOR_TRANSFORM_TOOLS_H
#define CATA_SRC_DOMAINS_IUSE_IUSE_ACTOR_TRANSFORM_TOOLS_H


#include <climits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/color.h"
#include "domains/map/coords_fwd.h"
#include "domains/combat/damage.h"
#include "domains/combat/explosion.h"
#include "domains/items/item_transformation.h"
#include "domains/iuse/iuse.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

class Character;
namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim
struct item_comp;
template<typename T> struct comp_selection;
class JsonObject;
class item;
class item_location;
class map;
class vpart_position;
class npc;
class npc_template;
struct furn_t;

enum class link_state : int;
enum class ot_match_type : int;
namespace sounds
{
enum class sound_t : int;
} // namespace sounds


// this might not be the ideal place for this, but for now it'll do
template<typename T>
item_location form_loc_recursive( T &loc, item &it );

/**
 * Transform an item into a specific type.
 * Optionally activate it.
 * Optionally split it in container and content (like opening a jar).
 *
 * It optionally checks for
 * 1. original item has a minimal amount of charges.
 * 2. player has a minimal amount of "fire" charges and consumes them,
 * 3. if fire is used, checks that the player is not underwater.
 */
class iuse_transform : public iuse_actor
{
    private:
        std::optional<int> use_impl( Character *, item &, map *, const tripoint_bub_ms &,
                                     const item_activation_choices * ) const;
    public:
        item_transformation transform;

        /** displayed if player sees transformation with %s replaced by item name */
        translation msg_transform;

        /** If non zero, issues the msg_transform as a sound as well*/
        int sound_volume = 0;

        /**does the item requires to be worn to be activable*/
        bool need_worn = false;

        /**does the item requires to be wielded to be activable*/
        bool need_wielding = false;

        /** does the item require being empty to be activable */
        bool need_empty = false;

        /** subtracted from @ref Creature::moves when transformation is successful */
        int moves = 0;

        /** x in 100 chance for this use action to be activated
        intended to be used with tick action specifically
        */
        int chance = 100;

        /** Asks you to set a timer for a countdown */
        bool set_timer = false;
        bool query_activation_choices( ccb::sim::WorldRuntime *world,
                                         item_activation_choices &choices ) const override;
        bool valid_activation_choices( const item_activation_choices &,
                                       const time_point &now = calendar::turn_zero ) const override;
        std::optional<int> use_with_choices( Character *, item &, map *,
                                             const tripoint_bub_ms &, const item_activation_choices & ) const override;
        bool supports_owned_activation() const override {
            return true;
        }


        /** displayed if activation fails due to damage, with %s replaced by item name */
        translation damage_failure_msg;

        /** minimum number of fire charges required (if any) for transformation */
        int need_fire = 0;

        /** displayed if item is in player possession with %s replaced by item name */
        translation need_fire_msg;

        /** minimum charges (if any) required for transformation */
        int need_charges = 0;

        /** displayed if item is in player possession with %s replaced by item name */
        translation need_charges_msg;

        /** Tool qualities needed, e.g. "fine bolt turning 1". **/
        std::map<quality_id, int> qualities_needed;

        translation menu_text;

        explicit iuse_transform( const std::string &type = "transform" ) : iuse_actor( type ) {}

        ~iuse_transform() override = default;
        void load( const JsonObject &obj, const std::string & ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *, item &, map *, const tripoint_bub_ms &pos ) const override;
        using iuse_actor::can_use;
        ret_val<void> can_use( const Character &, const item &, map *here,
                               const tripoint_bub_ms & ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
        std::string get_name() const override;
        void finalize( const itype_id &my_item_type ) override;
        void info( const item &, std::vector<iteminfo> & ) const override;
        std::optional<itype_id> transformation_target() const override {
            return transform.target;
        }
        int transformation_timer_seconds() const override;
        bool transformation_uses_ups() const override;
        bool valid_sling_transform() const override {
            return !set_timer && !transform.target.is_empty() &&
                   transform.target_group.is_empty() && transform.container.is_empty();
        }
        ret_val<void> can_use_from_sling( const Character &who, const item &round,
                                            map *here, const tripoint_bub_ms &pos ) const override;
        std::optional<int> use_from_sling( Character &who, item &round,
                                           map *here, const tripoint_bub_ms &pos ) const override;
        int transform_move_cost() const override {
            return moves;
        }
};

class message_iuse : public iuse_actor
{
    public:
        explicit message_iuse( const std::string &type = "message" ) : iuse_actor( type ) {}

        /** if specified overrides default action name */
        translation name;

        /** message if player sees activation with %s replaced by item name */
        translation message;

        ~message_iuse() override = default;
        bool supports_owned_activation() const override {
            return true;
        }
        void load( const JsonObject &obj, const std::string & ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *, item &, map *here, const tripoint_bub_ms &pos ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
        std::string get_name() const override;
};

/**
 * Paint vehicle parts a single solid color (ported from CBN's spray-can vehicle
 * painting). On use the player first picks a color, then selects a rectangular
 * area; every paintable displayed vehicle part inside it is recolored via
 * @ref vehicle_part::set_color.
 */
class paint_vehicle : public iuse_actor
{
    public:
        /** Base paint (ammo) cost per painted part. */
        float charge_cost = 1.0f;

        explicit paint_vehicle( const std::string &type = "paint_vehicle" ) : iuse_actor( type ) {}
        ~paint_vehicle() override = default;

        void load( const JsonObject &obj, const std::string & ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *, item &, map *here, const tripoint_bub_ms & ) const override;
        ret_val<void> can_use( const Character &, const item &, map *here,
                               const tripoint_bub_ms & ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
};

class mp3_iuse : public iuse_actor
{
        itype_id transform;
        translation msg;
        bool activate;
    public:
        explicit mp3_iuse( const std::string &type = "mp3" ) : iuse_actor( type ) {}

        ~mp3_iuse() override = default;
        void load( const JsonObject &jo, const std::string & ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *, item &, map *, const tripoint_bub_ms & ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
        std::string get_name() const override;
};

class sound_iuse : public iuse_actor
{
    public:
        explicit sound_iuse( const std::string &type = "sound" ) : iuse_actor( type ) {}

        /** if specified overrides default action name */
        translation name;
        /** message if player hears activation with %s replaced by item name */

        translation sound_message;

        sounds::sound_t sound_type;
        int sound_volume = 0;
        std::string sound_id;
        std::string sound_variant;

        ~sound_iuse() override = default;
        bool supports_owned_activation() const override {
            return true;
        }
        void load( const JsonObject &obj, const std::string & ) override;
        std::optional<int> use( Character *, item &, map *, const tripoint_bub_ms & ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
        std::string get_name() const override;
};

/**
 * This is a @ref iuse_actor for active items that explode when
 * their charges reaches 0.
 * It can be called each turn, it can make a sound each turn.
 */
class explosion_iuse : public iuse_actor
{
    public:
        // list of ammo effects this iuse applies
        std::set<ammo_effect_str_id> ammo_effects;

        // Structure describing the explosion + shrapnel
        // Ignored if its power field is < 0
        explosion_data explosion;

        // Those 2 values are forwarded to explosion_handler::draw_explosion,
        // Nothing is drawn if radius < 0 (explosion_handler::explosion might still draw something)
        int draw_explosion_radius = -1;
        nc_color draw_explosion_color = c_white;
        /** Call explosion_handler::flashbang? */
        bool do_flashbang = false;
        bool flashbang_player_immune = false;
        /** Create fields of this type around the center of the explosion */
        int fields_radius = -1;
        field_type_id fields_type;
        int fields_min_intensity = 1;
        int fields_max_intensity = 0;
        /** Calls explosion_handler::emp_blast if >= 0 */
        int emp_blast_radius = -1;
        /** Calls explosion_handler::scrambler_blast if >= 0 */
        int scrambler_blast_radius = -1;

        explicit explosion_iuse( const std::string &type = "explosion" ) : iuse_actor( type ) {}

        ~explosion_iuse() override = default;
        bool supports_owned_activation() const override {
            return true;
        }
        void load( const JsonObject &obj, const std::string & ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *p, item &it, map *here,
                                const tripoint_bub_ms &pos ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
        void info( const item &, std::vector<iteminfo> & ) const override;
        std::optional<int> explosion_safe_range() const override;
        std::optional<int> max_explosion_blast_radius() const override;
};

namespace iuse
{

/** Used in consume_drug_iuse for storing effect data. */
struct effect_data {
    efftype_id id;
    time_duration duration = 0_seconds;
    bodypart_id bp = bodypart_id( "bp_null" );
    int intensity;
    bool permanent = false;

    void deserialize( const JsonObject &jo );

    effect_data() = default;
    effect_data( const efftype_id &nid, const time_duration &dur, bodypart_id nbp, bool perm ) :
        id( nid ), duration( dur ), bp( nbp ), permanent( perm ) {}
};

} // namespace iuse

/**
 * This iuse encapsulates the effects of taking a drug.
 */
class consume_drug_iuse : public iuse_actor
{
    public:
        /** Message to display when drug is consumed. **/
        translation activation_message;
        /** Fields to produce when you take the drug, mostly intended for various kinds of smoke. **/
        std::map<std::string, int> fields_produced;
        /** Tool charges needed to take the drug, e.g. fire. **/
        std::map<itype_id, int> charges_needed;
        /** Tools needed, but not consumed, e.g. "smoking apparatus". **/
        std::map<itype_id, int> tools_needed;
        /** An effect or effects (conditions) to give the player for the stated duration. **/
        std::vector<iuse::effect_data> effects;
        /** A list of stats and adjustments to them. **/
        std::map<std::string, int> stat_adjustments;

        /** Modify player vitamin_levels by random amount between min (first) and max (second) */
        std::map<vitamin_id, std::pair<int, int>> vitamins;

        /**List of damage over time applied by this drug, negative damage heals*/
        std::vector<damage_over_time_data> damage_over_time;

        /** How many move points this action takes. */
        int moves = 100;

        explicit consume_drug_iuse( const std::string &type = "consume_drug" ) : iuse_actor( type ) {}

        ~consume_drug_iuse() override = default;
        bool supports_owned_activation() const override {
            return true;
        }
        void load( const JsonObject &obj, const std::string & ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *p, item &it, map *here, const tripoint_bub_ms & ) const override;
        bool is_immediate_consumption() const override;
        std::unique_ptr<iuse_actor> clone() const override;
        void info( const item &, std::vector<iteminfo> & ) const override;
        void info_for_character( const item &, std::vector<iteminfo> &,
                                 const Character *who ) const override;
        const std::map<itype_id, int> *drug_tools_needed() const override {
            return &tools_needed;
        }

        /** Item produced after using drugs. */
        itype_id used_up_item = itype_id::NULL_ID();
};

/**
 * This is a @ref iuse_transform that uses the age of the item instead of a counter.
 * The age is calculated from the current turn and the birthday of the item.
 * The player has to activate the item manually, only when the specific
 * age has been reached, it will transform.
 */
class delayed_transform_iuse : public iuse_transform
{
    public:
        /**
         * The minimal age of the item (in turns) to allow the transformation.
         */
        int transform_age = 0;
        /**
         * Message to display when the user activates the item before the
         * age has been reached.
         */
        translation not_ready_msg;

        /** How much longer (in turns) until the transformation can be done, can be negative. */
        int time_to_do( const item &it, const time_point &now ) const;

        explicit delayed_transform_iuse( const std::string &type = "delayed_transform" ) : iuse_transform(
                type ) {}

        ~delayed_transform_iuse() override = default;
        void load( const JsonObject &obj, const std::string & ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *p, item &it, map *here,
                                const tripoint_bub_ms &pos ) const override;
        std::optional<int> use_with_choices( Character *, item &, map *,
                                             const tripoint_bub_ms &, const item_activation_choices & ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
        std::optional<int> delayed_transform_turns_remaining( const item &it,
                const time_point &now ) const override {
            return time_to_do( it, now );
        }
};

/**
 * This iuse contains the logic to transform a robot item into an actual monster on the map.
 */
class place_monster_iuse : public iuse_actor
{
    public:
        /** The monster type id of the monster to create. */
        mtype_id mtypeid;
        std::optional<mtype_id> spawned_monster_type() const override {
            return mtypeid;
        }
        /** If true, place the monster at a random square around the player,
         * otherwise allow the player to select the target square. */
        bool place_randomly = false;
        /** How many move points this action takes. */
        int moves = 100;
        /** Difficulty of programming the monster (to be friendly). */
        int difficulty = 0;
        /** Shown when programming the monster succeeded and it's friendly. Can be empty. */
        translation friendly_msg;
        /** Shown when programming the monster failed and it's hostile. Can be empty. */
        translation hostile_msg;
        /** Skills used to make the monster not hostile when activated. **/
        std::set<skill_id> skills;
        /** The monster will be spawned in as a pet. False by default. Can be empty. */
        bool is_pet = false;
        /** minimum charges (if any) required for activating monster */
        int need_charges = 0;

        place_monster_iuse() : iuse_actor( "place_monster" ) { }
        ~place_monster_iuse() override = default;
        void load( const JsonObject &obj, const std::string & ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *p, item &, map *here, const tripoint_bub_ms & ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
};

/**
 * This iuse contains the logic to change one's scent.
 */
class change_scent_iuse : public iuse_actor
{
    public:
        /** The scent type id of the new scent. */
        scenttype_id scenttypeid;
        /** How many move points this action takes. */
        int moves = 100;
        /**How many charge are consumed on use*/
        int charges_to_use = 1;
        /**Scent value modifier*/
        int scent_mod = 0;
        /**How long does the scent stays*/
        time_duration duration;
        /**Is the scent mask waterproof*/
        bool waterproof = false;
        /**Side effect of using the item*/
        std::vector<iuse::effect_data> effects;

        change_scent_iuse() : iuse_actor( "change_scent" ) { }
        ~change_scent_iuse() override = default;
        bool supports_owned_activation() const override {
            return true;
        }
        void load( const JsonObject &obj, const std::string & ) override;
        void finalize( const itype_id &my_item_type ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *p, item &it, map *, const tripoint_bub_ms & ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
};

/**
 * This iuse contains the logic to summon an npc on the map.
 */
class place_npc_iuse : public iuse_actor
{
    public:
        string_id<npc_template> npc_class_id;
        bool place_randomly = false;
        int radius = 1;
        int moves = 100;
        translation summon_msg;

        place_npc_iuse() : iuse_actor( "place_npc" ) { }
        ~place_npc_iuse() override = default;
        void load( const JsonObject &obj, const std::string & ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *p, item &, map *here, const tripoint_bub_ms & ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
};

/**
 * Implements deployable furniture from items
 */
class deploy_furn_actor : public iuse_actor
{
    public:
        /**
         * furniture type id the item should create
         */
        string_id<furn_t> furn_type;

        deploy_furn_actor() : iuse_actor( "deploy_furn" ) {}

        ~deploy_furn_actor() override = default;
        void load( const JsonObject &obj, const std::string & ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *p, item &it, map *here,
                                const tripoint_bub_ms &pos ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
        void info( const item &, std::vector<iteminfo> & ) const override;
};

/**
 * Deployable appliances from items
 */
class deploy_appliance_actor : public iuse_actor
{
    public:
        itype_id appliance_base;

        deploy_appliance_actor() : iuse_actor( "deploy_appliance" ) {}
        ~deploy_appliance_actor() override = default;

        void load( const JsonObject &obj, const std::string & ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *p, item &it, map *here,
                                const tripoint_bub_ms &pos ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
        void info( const item &, std::vector<iteminfo> & ) const override;
};

/**
 * Reveals specific things on the overmap.
 */
class reveal_map_actor : public iuse_actor
{
    public:
        /**
         * The radius of the overmap area that gets revealed.
         * This is in overmap terrain coordinates.
         * A radius of 1 means all terrains directly around center are revealed.
         * The center is location of nearest city defined in `spawn_location` variable of
         * activated item. Skip if location is missing.
         */
        int radius = 0;
        std::string atlas_jurisdiction;
        /**
         * Overmap terrain types that get revealed.
         */
        std::vector<std::pair<std::string, ot_match_type>> omt_types;
        /**
         * The message displayed after revealing.
         */
        translation message;

        void reveal_targets(
            Character &you, const tripoint_abs_omt &center,
            const std::pair<std::string, ot_match_type> &target, int reveal_distance ) const;

        explicit reveal_map_actor( const std::string &type = "reveal_map" ) : iuse_actor( type ) {}

        ~reveal_map_actor() override = default;
        void load( const JsonObject &obj, const std::string & ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *p, item &it, map *, const tripoint_bub_ms & ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
};

#endif // CATA_SRC_DOMAINS_IUSE_IUSE_ACTOR_TRANSFORM_TOOLS_H
