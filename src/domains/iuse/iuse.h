#pragma once
#ifndef CATA_SRC_IUSE_H
#define CATA_SRC_IUSE_H

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/clone_ptr.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/items/item_location.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

class Character;
class JsonObject;
class JsonOut;
class JsonValue;
class item;
class map;
class monster;
class npc;
class firestarter_actor;
class link_up_actor;
class repair_item_actor;
class salvage_actor;
struct cable_link_selection;
struct iteminfo;
struct item_activation_choices;
template<typename T> class ret_val;

// iuse methods return the number of charges expended, which is usually "1", or no value.
// Returning 0 indicates the item has not been used up, though it may have been successfully activated.
// 0 may also mean that the consumption and time progress was handled within iuse action.
// If the item is destroyed here the return value must be 0.
// A return of std::nullopt means it was not used at all.
namespace iuse
{

// FOOD AND DRUGS (ADMINISTRATION)
std::optional<int> antibiotic( Character *, item *, const tripoint_bub_ms & );
std::optional<int> anticonvulsant( Character *, item *, const tripoint_bub_ms & );
std::optional<int> antifungal( Character *, item *, const tripoint_bub_ms & );
std::optional<int> antiparasitic( Character *, item *, const tripoint_bub_ms & );
std::optional<int> blech( Character *, item *, const tripoint_bub_ms & );
std::optional<int> blech_because_unclean( Character *, item *, const tripoint_bub_ms & );
std::optional<int> chew( Character *, item *, const tripoint_bub_ms & );
std::optional<int> coke( Character *, item *, const tripoint_bub_ms & );
std::optional<int> datura( Character *, item *, const tripoint_bub_ms & );
std::optional<int> ecig( Character *, item *, const tripoint_bub_ms & );
std::optional<int> eyedrops( Character *, item *, const tripoint_bub_ms & );
std::optional<int> flu_vaccine( Character *, item *, const tripoint_bub_ms & );
std::optional<int> flumed( Character *, item *, const tripoint_bub_ms & );
std::optional<int> flusleep( Character *, item *, const tripoint_bub_ms & );
std::optional<int> fungicide( Character *, item *, const tripoint_bub_ms & );
std::optional<int> honeycomb( Character *, item *, const tripoint_bub_ms & );
std::optional<int> inhaler( Character *p, item *it, const tripoint_bub_ms & );
std::optional<int> marloss( Character *, item *, const tripoint_bub_ms & );
std::optional<int> marloss_gel( Character *, item *, const tripoint_bub_ms & );
std::optional<int> marloss_seed( Character *, item *, const tripoint_bub_ms & );
std::optional<int> meditate( Character *, item *, const tripoint_bub_ms & );
std::optional<int> meth( Character *, item *, const tripoint_bub_ms & );
std::optional<int> mycus( Character *, item *, const tripoint_bub_ms & );
std::optional<int> petfood( Character *p, item *it, const tripoint_bub_ms & );
std::optional<int> plantblech( Character *, item *, const tripoint_bub_ms & );
std::optional<int> poison( Character *, item *, const tripoint_bub_ms & );
std::optional<int> prozac( Character *, item *, const tripoint_bub_ms & );
std::optional<int> purify_smart( Character *, item *, const tripoint_bub_ms & );
std::optional<int> sewage( Character *, item *, const tripoint_bub_ms & );
std::optional<int> smoking( Character *, item *, const tripoint_bub_ms & );
std::optional<int> thorazine( Character *, item *, const tripoint_bub_ms & );
std::optional<int> xanax( Character *, item *, const tripoint_bub_ms & );

// TOOLS
std::optional<int> acidbomb_act( Character *, item *, const tripoint_bub_ms & );
std::optional<int> adrenaline_injector( Character *, item *, const tripoint_bub_ms & );
std::optional<int> afs_translocator( Character *, item *, const tripoint_bub_ms & );
std::optional<int> bell( Character *, item *, const tripoint_bub_ms & );
std::optional<int> blood_draw( Character *, item *, const tripoint_bub_ms & );
std::optional<int> boltcutters( Character *, item *, const tripoint_bub_ms & );
std::optional<int> break_stick( Character *, item *, const tripoint_bub_ms & );
std::optional<int> call_of_tindalos( Character *, item *, const tripoint_bub_ms & );
std::optional<int> camera( Character *, item *, const tripoint_bub_ms & );
std::optional<int> can_goo( Character *, item *, const tripoint_bub_ms & );
std::optional<int> capture_monster_act( Character *, item *, const tripoint_bub_ms & );
std::optional<int> efiledevice( Character *, item *, const tripoint_bub_ms & );
std::optional<int> heat_solid_items( Character *p, item *it, const tripoint_bub_ms & );
std::optional<int> heat_liquid_items( Character *p, item *it, const tripoint_bub_ms & );
std::optional<int> heat_all_items( Character *p, item *it, const tripoint_bub_ms & );
std::optional<int> capture_monster_veh( Character *, item *, const tripoint_bub_ms & );
std::optional<int> car_key( Character *p, item *it, const tripoint_bub_ms & );
std::optional<int> change_eyes( Character *, item *, const tripoint_bub_ms & );
std::optional<int> change_skin( Character *, item *, const tripoint_bub_ms & );
std::optional<int> chop_logs( Character *, item *, const tripoint_bub_ms & );
std::optional<int> chop_tree( Character *, item *, const tripoint_bub_ms & );
std::optional<int> clear_rubble( Character *, item *, const tripoint_bub_ms & );
std::optional<int> coin_flip( Character *, item *, const tripoint_bub_ms & );
std::optional<int> contacts( Character *, item *, const tripoint_bub_ms & );
std::optional<int> crowbar( Character *, item *, const tripoint_bub_ms & );
std::optional<int> crowbar_weak( Character *, item *, const tripoint_bub_ms & );
std::optional<int> dig( Character *, item *, const tripoint_bub_ms & );
std::optional<int> dig_channel( Character *, item *, const tripoint_bub_ms & );
std::optional<int> directional_antenna( Character *, item *it, const tripoint_bub_ms & );
std::optional<int> directional_hologram( Character *, item *, const tripoint_bub_ms & );
std::optional<int> dog_whistle( Character *, item *it, const tripoint_bub_ms & );
std::optional<int> ehandcuffs( Character *, item *, const tripoint_bub_ms & );
std::optional<int> ehandcuffs_tick( Character *, item *, const tripoint_bub_ms & );
std::optional<int> emf_passive_on( Character *, item *it, const tripoint_bub_ms & );
std::optional<int> extinguisher( Character *, item *, const tripoint_bub_ms & );
std::optional<int> fill_pit( Character *, item *, const tripoint_bub_ms & );
std::optional<int> firecracker_pack_act( Character *, item *, const tripoint_bub_ms & );
std::optional<int> fish_trap( Character *, item *, const tripoint_bub_ms & );
std::optional<int> fish_trap_tick( Character *, item *, const tripoint_bub_ms & );
std::optional<int> fishing_rod( Character *, item *, const tripoint_bub_ms & );
std::optional<int> fitness_check( Character *p, item *it, const tripoint_bub_ms & );
std::optional<int> foodperson( Character *, item *, const tripoint_bub_ms & );
std::optional<int> foodperson_voice( Character *, item *, const tripoint_bub_ms & );
std::optional<int> gasmask( Character *, item *, const tripoint_bub_ms & );
std::optional<int> gasmask_activate( Character *, item *, const tripoint_bub_ms & );
std::optional<int> geiger( Character *, item *it, const tripoint_bub_ms & );
std::optional<int> geiger_active( Character *, item *it, const tripoint_bub_ms & );
std::optional<int> granade_act( Character *, item *it, const tripoint_bub_ms & );
std::optional<int> grenade_inc_act( Character *p, item *, const tripoint_bub_ms & );
std::optional<int> gun_repair( Character *, item *, const tripoint_bub_ms & );
std::optional<int> gunmod_attach( Character *, item *, const tripoint_bub_ms & );
std::optional<int> hack_device( Character *p, item *it, const tripoint_bub_ms &pos );
std::optional<int> hacksaw( Character *, item *, const tripoint_bub_ms &it_pnt );
std::optional<int> hairkit( Character *, item *, const tripoint_bub_ms & );
std::optional<int> hand_crank( Character *, item *, const tripoint_bub_ms & );
std::optional<int> heat_food( Character *, item *, const tripoint_bub_ms & );
std::optional<int> heatpack( Character *, item *, const tripoint_bub_ms & );
std::optional<int> hotplate( Character *, item *, const tripoint_bub_ms & );
std::optional<int> hotplate_atomic( Character *, item *, const tripoint_bub_ms & );
std::optional<int> jackhammer( Character *, item *, const tripoint_bub_ms & );
std::optional<int> jet_injector( Character *, item *, const tripoint_bub_ms & );
std::optional<int> lumber( Character *, item *, const tripoint_bub_ms & );
std::optional<int> ma_manual( Character *, item *, const tripoint_bub_ms & );
std::optional<int> magic_8_ball( Character *, item *, const tripoint_bub_ms & );
std::optional<int> measure_resonance( Character *, item *, const tripoint_bub_ms & );
std::optional<int> change_outfit( Character *, item *, const tripoint_bub_ms & );
std::optional<int> ebooksave( Character *, item *, const tripoint_bub_ms & );
std::optional<int> makemound( Character *, item *, const tripoint_bub_ms & );
std::optional<int> mace( Character *, item *, const tripoint_bub_ms & );
std::optional<int> manage_exosuit( Character *, item *, const tripoint_bub_ms & );
std::optional<int> mininuke( Character *, item *, const tripoint_bub_ms & );
std::optional<int> mop( Character *, item *it, const tripoint_bub_ms & );
std::optional<int> mp3( Character *, item *, const tripoint_bub_ms & );
std::optional<int> mp3_on( Character *p, item *it, const tripoint_bub_ms & );
std::optional<int> mp3_deactivate( Character *, item *, const tripoint_bub_ms & );
std::optional<int> noise_emitter_on( Character *, item *it, const tripoint_bub_ms & );
std::optional<int> oxygen_bottle( Character *, item *, const tripoint_bub_ms & );
std::optional<int> oxytorch( Character *, item *, const tripoint_bub_ms & );
std::optional<int> binder_add_recipe( Character *, item *, const tripoint_bub_ms & );
std::optional<int> binder_manage_recipe( Character *, item *, const tripoint_bub_ms & );
std::optional<int> pack_cbm( Character *p, item *it, const tripoint_bub_ms & );
std::optional<int> pack_item( Character *, item *, const tripoint_bub_ms & );
std::optional<int> papr_blower( Character *, item *, const tripoint_bub_ms & );
std::optional<int> papr_mask( Character *, item *, const tripoint_bub_ms & );
std::optional<int> papr_mask_activate( Character *, item *, const tripoint_bub_ms & );
std::optional<int> pick_lock( Character *p, item *it, const tripoint_bub_ms &pos );
std::optional<int> pickaxe( Character *, item *, const tripoint_bub_ms & );
std::optional<int> play_game( Character *, item *, const tripoint_bub_ms & );
std::optional<int> portable_game( Character *, item *, const tripoint_bub_ms & );
std::optional<int> portal( Character *, item *, const tripoint_bub_ms & );
std::optional<int> radglove( Character *, item *, const tripoint_bub_ms & );
std::optional<int> radio_mod( Character *, item *, const tripoint_bub_ms & );
std::optional<int> radio_on( Character *, item *, const tripoint_bub_ms & );
std::optional<int> radio_tick( Character *, item *, const tripoint_bub_ms & );
std::optional<int> remove_all_mods( Character *, item *, const tripoint_bub_ms & );
std::optional<int> robotcontrol( Character *, item *, const tripoint_bub_ms & );
std::optional<int> rpgdie( Character *, item *, const tripoint_bub_ms & );
std::optional<int> scba_mask( Character *, item *, const tripoint_bub_ms & );
std::optional<int> scba_mask_activate( Character *, item *, const tripoint_bub_ms & );
std::optional<int> scba_tank_activate( Character *, item *, const tripoint_bub_ms & );
std::optional<int> seed( Character *, item *, const tripoint_bub_ms & );
std::optional<int> shavekit( Character *, item *, const tripoint_bub_ms & );
std::optional<int> siphon( Character *, item *, const tripoint_bub_ms & );
std::optional<int> solarpack( Character *, item *, const tripoint_bub_ms & );
std::optional<int> solarpack_off( Character *, item *, const tripoint_bub_ms & );
std::optional<int> spray_can( Character *, item *, const tripoint_bub_ms & );
std::optional<int> stimpack( Character *, item *, const tripoint_bub_ms & );
std::optional<int> strong_antibiotic( Character *, item *, const tripoint_bub_ms & );
std::optional<int> talking_doll( Character *, item *, const tripoint_bub_ms & );
std::optional<int> tazer( Character *, item *, const tripoint_bub_ms & );
std::optional<int> teleport( Character *, item *, const tripoint_bub_ms & );
std::optional<int> toolmod_attach( Character *, item *, const tripoint_bub_ms & );
ret_val<void> can_attach_toolmod( const item_location &mod, const item *tool = nullptr );
std::optional<int> towel( Character *, item *, const tripoint_bub_ms & );
std::optional<int> unfold_generic( Character *, item *, const tripoint_bub_ms & );
std::optional<int> vibe( Character *, item *, const tripoint_bub_ms & );
std::optional<int> view_photos( Character *, item *, const tripoint_bub_ms & );
std::optional<int> view_recipes( Character *, item *, const tripoint_bub_ms & );
std::optional<int> voltmeter( Character *p, item *it, const tripoint_bub_ms & );
std::optional<int> vortex( Character *, item *, const tripoint_bub_ms & );
std::optional<int> wash_all_items( Character *, item *, const tripoint_bub_ms & );
std::optional<int> wash_hard_items( Character *, item *, const tripoint_bub_ms & );
std::optional<int> wash_items( Character *p, bool soft_items, bool hard_items );
std::optional<int> wash_soft_items( Character *, item *, const tripoint_bub_ms & );
std::optional<int> water_purifier( Character *, item *, const tripoint_bub_ms & );
std::optional<int> weak_antibiotic( Character *, item *, const tripoint_bub_ms & );
std::optional<int> weather_tool( Character *, item *, const tripoint_bub_ms & );
std::optional<int> sextant( Character *p, item *it, const tripoint_bub_ms & );
std::optional<int> lux_meter( Character *, item *, const tripoint_bub_ms & );
std::optional<int> dbg_lux_meter( Character *, item *, const tripoint_bub_ms & );
std::optional<int> calories_intake_tracker( Character *p, item *, const tripoint_bub_ms & );

// MACGUFFINS

std::optional<int> radiocar( Character *, item *, const tripoint_bub_ms & );
std::optional<int> radiocontrol( Character *, item *, const tripoint_bub_ms & );
int query_radiocontrol( const Character *who, const item &controller );
int query_radiocontrol( const item &controller ); // WAVE2-CROSS-SHARD
std::optional<int> radiocontrol_action( Character *who, item *controller, int choice );
std::optional<int> radiocontrol_tick( Character *, item *, const tripoint_bub_ms & );

std::optional<int> multicooker( Character *, item *, const tripoint_bub_ms & );
std::optional<int> multicooker_tick( Character *, item *, const tripoint_bub_ms & );

std::optional<int> remoteveh( Character *, item *, const tripoint_bub_ms & );
std::optional<int> remoteveh_tick( Character *, item *, const tripoint_bub_ms & );

std::optional<int> craft( Character *, item *, const tripoint_bub_ms & );

std::optional<int> disassemble( Character *, item *, const tripoint_bub_ms & );

std::optional<int> post_up( Character *, item *, const tripoint_bub_ms & );

// Helper functions for other iuse functions
void play_music( Character *p, const tripoint_bub_ms &source, int volume, int max_morale,
                 bool play_sounds = true );
void make_music( Character *p, const tripoint_bub_ms &source, int volume, int max_morale,
                 bool play_sounds = true );
std::optional<int> purify_water( Character *p, item *purifier, item_location &water );
int towel_common( Character *, item *, bool );

// Helper for validating a potential target of robot control
bool robotcontrol_can_target( Character &, const monster & );

// Helper for handling pesky wannabe-artists
std::optional<int> handle_ground_graffiti( Character &p, item *it, const std::string &prefix,
        map *here, const tripoint_bub_ms &where,
        const std::optional<std::string> &preselected_text = std::nullopt );

//helper for lit cigs
std::optional<std::string> can_smoke( const Character &you );
} // namespace iuse

void remove_radio_mod( item &it, Character &p );
// used for unit testing iuse::gun_repair
std::optional<int> gun_repair( Character *p, item *it, item_location &loc );

// Helper for clothes washing
struct washing_requirements {
    int water;
    int cleanser;
    int time;
};
washing_requirements washing_requirements_for_volume( const units::volume & );

struct heating_requirements {
    units::volume volume;
    int ammo;
    int time;
};
struct heater {
    item_location loc;
    bool consume_flag;
    int available_heater; // NOLINT(cata-serialize)
    int heating_effect;
    tripoint_abs_ms vpt;
    bool pseudo_flag;
    itype_id fuel_type = itype_id( "battery" );
    void serialize( JsonOut &jsout ) const;
    void deserialize( const JsonValue &jsin );
};
drop_locations query_heating_targets( Character &who, const item &tool, const heater &source,
                                      bool liquid_items, bool solid_items );
heater find_heater( Character *, item *, bool force_use_it );
heater find_vehicle_heater( map &here, const tripoint_bub_ms &position, const item &tool );
heater find_vehicle_heater( const tripoint_bub_ms &position, const item &tool ); // STEP3-LEGACY-WRAPPER (LF-ONLY)
heating_requirements heating_requirements_for_weight( const units::mass &,
        const units::mass &, const units::volume & );

using use_function_pointer = std::optional<int> ( * )( Character *, item *,
                             const tripoint_bub_ms & );

class iuse_actor
{
    protected:
        explicit iuse_actor( const std::string &type, int cost = -1 ) : type( type ), cost( cost ) {}

    public:
        /**
         * The type of the action. It's not translated. Different iuse_actor instances may have the
         * same type, but different data.
         */
        const std::string type;

        /** Units of ammo required per invocation (or use value from base item if negative) */
        int cost;

        virtual ~iuse_actor() = default;
        virtual void load( const JsonObject &jo, const std::string &src ) = 0;
        virtual std::optional<int> use( Character *, item &, map *here, const tripoint_bub_ms & ) const = 0;
        virtual ret_val<void> can_use( const Character &, const item &, map *here,
                                       const tripoint_bub_ms & ) const;
        // This use action completes on the supplied actor without local UI or
        // replacing its activity. Unknown/scripted/targeted actions opt out.
        virtual bool is_immediate_consumption() const;
        // Executes using only the supplied actor, item and target. Methods
        // needing another player choice must supply that choice before opting in.
        virtual bool supports_owned_activation() const {
            return is_immediate_consumption();
        }

        // Selection belongs to the local player's UI; validation/execution also
        // work on server-owned characters and never prompt for missing choices.
        virtual bool query_activation_choices( ccb::sim::WorldRuntime *,
                                               item_activation_choices & ) const;
        virtual bool valid_activation_choices( const item_activation_choices &,
                                               const time_point &now = calendar::turn_zero ) const;
        virtual std::optional<int> use_with_choices( Character *, item &, map *,
                const tripoint_bub_ms &, const item_activation_choices & ) const;

        virtual void info( const item &, std::vector<iteminfo> & ) const {}
        virtual void info_for_character( const item &it, std::vector<iteminfo> &dump,
                                         const Character * ) const {
            info( it, dump );
        }
        virtual const repair_item_actor *get_repair_item_actor() const { return nullptr; }
        virtual const link_up_actor *get_link_up_actor() const { return nullptr; }
        virtual const firestarter_actor *get_firestarter_actor() const { return nullptr; }
        virtual const salvage_actor *get_salvage_actor() const { return nullptr; }
        /**
         * Returns a deep copy of this object. Example implementation:
         * \code
         * class my_iuse_actor {
         *     std::unique_ptr<iuse_actor> clone() const override {
         *         return std::make_unique<my_iuse_actor>( *this );
         *     }
         * };
         * \endcode
         * The returned value should behave like the original item and must have the same type.
         */
        virtual std::unique_ptr<iuse_actor> clone() const = 0;
        /**
         * Returns whether the actor is valid (exists in the generator).
         */
        virtual bool is_valid() const;
        /**
         * Returns the translated name of the action. It is used for the item action menu.
         */
        virtual std::string get_name() const;
        /**
         * Returns the translated description of the action. It is used for the item action menu.
         */
        virtual std::string get_description() const;
        /**
         * Finalizes the actor. Must be called after all items are loaded.
         */
        virtual void finalize( const itype_id &/*my_item_type*/ ) { }

        virtual bool is_function_wrapper() const {
            return false;
        }
        virtual const std::map<itype_id, int> *drug_tools_needed() const {
            return nullptr;
        }
        virtual std::optional<int> molle_pocket_capacity() const {
            return std::nullopt;
        }
        virtual std::optional<std::string> inscription_gerund() const {
            return std::nullopt;
        }
        virtual std::optional<int> delayed_transform_turns_remaining( const item &/*it*/,
                const time_point &/*now*/ ) const {
            return std::nullopt;
        }
        virtual std::optional<mtype_id> spawned_monster_type() const {
            return std::nullopt;
        }
        virtual std::optional<int> explosion_safe_range() const {
            return std::nullopt;
        }
        virtual std::optional<int> max_explosion_blast_radius() const {
            return std::nullopt;
        }
        virtual std::optional<itype_id> transformation_target() const {
            return std::nullopt;
        }
        virtual int transformation_timer_seconds() const {
            return 0;
        }
        virtual bool transformation_uses_ups() const {
            return false;
        }
        virtual bool valid_sling_transform() const {
            return false;
        }
        virtual ret_val<void> can_use_from_sling( const Character &who, const item &round,
                map *here, const tripoint_bub_ms &pos ) const;
        virtual std::optional<int> use_from_sling( Character &who, item &round,
                map *here, const tripoint_bub_ms &pos ) const;
        virtual int transform_move_cost() const {
            return 0;
        }
        virtual bool can_holster( const item &/*holster*/, const item &/*obj*/ ) const {
            return false;
        }
        virtual bool store( Character &/*you*/, item &/*holster*/, item &/*obj*/ ) const {
            return false;
        }
        virtual bool query_salvage_choices( Character &/*who*/, const item &/*tool*/,
                                            item_activation_choices &/*choices*/ ) const {
            return false;
        }
        virtual bool valid_to_cut_up( const Character * /*p*/, const item &/*it*/ ) const {
            return false;
        }
        virtual int time_to_cut_up( const item &/*it*/ ) const {
            return 0;
        }
        virtual bool matches_deployed_floor( const furn_str_id &/*id*/ ) const {
            return false;
        }
        virtual int collapsed_tent_radius() const {
            return 1;
        }
        virtual std::optional<itype_id> tent_broken_item_type() const {
            return std::nullopt;
        }
        virtual bool check_intact( map &/*here*/, const tripoint_bub_ms &/*center*/ ) const {
            return false;
        }
        virtual bool can_extend_electrical_devices() const {
            return false;
        }
        virtual bool supports_vehicle_port_link() const {
            return false;
        }
        virtual bool query_cable_link_choices( Character &who, map &here,
                                               const item_location &cable,
                                               cable_link_selection &selection_out ) const;
        virtual bool valid_cable_link_choice( Character &who, map &here, const item &cable,
                                              const cable_link_selection &selection ) const;
        virtual bool is_firestarter() const {
            return false;
        }
        virtual int firestarter_fast_moves() const {
            return 0;
        }
        virtual float light_mod( map * /*here*/, const tripoint_bub_ms &/*pos*/ ) const {
            return 0.0f;
        }
        virtual bool query_fire_choices( Character &/*who*/, const item &/*tool*/, map &/*here*/,
                                         tripoint_bub_ms &/*position*/,
                                         item_activation_choices &/*choices*/ ) const {
            return false;
        }
        virtual bool npc_start_fire( npc &/*who*/, item &/*tool*/,
                                     const tripoint_bub_ms &/*fire_pos*/ ) const {
            return false;
        }
        virtual bool is_healing_actor() const {
            return false;
        }
        virtual float healing_limb_power() const {
            return 0.0f;
        }
        virtual float healing_head_power() const {
            return 0.0f;
        }
        virtual float healing_torso_power() const {
            return 0.0f;
        }
        virtual float healing_bandages_power() const {
            return 0.0f;
        }
        virtual float healing_disinfectant_power() const {
            return 0.0f;
        }
        virtual int healing_bleed_level() const {
            return 0;
        }
        virtual float healing_bite_chance() const {
            return 0.0f;
        }
        virtual float healing_infect_chance() const {
            return 0.0f;
        }
        virtual int healing_move_cost() const {
            return 0;
        }
        virtual int healing_stopbleed_level( const Character &/*healer*/ ) const {
            return 0;
        }
        virtual int healing_action_cost( const Character &/*healer*/ ) const {
            return 0;
        }
        virtual bool can_treat_bodypart( const Character &/*patient*/,
                                         const bodypart_id &/*part*/ ) const {
            return false;
        }
        virtual int finish_healing( Character &/*healer*/, Character &/*patient*/, item &/*it*/,
                                    bodypart_id /*healed*/ ) const {
            return 0;
        }
        virtual bodypart_id choose_healing_part( Character &healer, Character &patient,
                item &it, bool force ) const;
        virtual bool is_repair_actor() const {
            return false;
        }
        virtual const std::set<material_id> *repairable_materials() const {
            return nullptr;
        }
};

struct use_function {
    protected:
        cata::clone_ptr<iuse_actor> actor;

    public:
        use_function() = default;
        use_function( const std::string &type, use_function_pointer f );
        explicit use_function( std::unique_ptr<iuse_actor> f ) : actor( std::move( f ) ) {}

        // TODO: Replace map unaware overload with map aware.
        std::optional<int> call( Character *, item &, const tripoint_bub_ms & ) const;
        std::optional<int> call( Character *, item &, map *here, const tripoint_bub_ms &,
                                 const item_activation_choices *choices = nullptr ) const;
        // TODO: Replace map unaware overload with map aware.
        ret_val<void> can_call( const Character &, const item &, const tripoint_bub_ms &pos ) const;
        ret_val<void> can_call( const Character &, const item &, map *here,
                                const tripoint_bub_ms &pos ) const;

        iuse_actor *get_actor_ptr() {
            return actor.get();
        }

        const iuse_actor *get_actor_ptr() const {
            return actor.get();
        }

        explicit operator bool() const {
            return actor != nullptr;
        }

        /** @return See @ref iuse_actor::type */
        std::string get_type() const;
        /** @return See @ref iuse_actor::get_name */
        std::string get_name() const;
        /** @return See @ref iuse_actor::get_description */
        std::string get_description() const;
        /** @return Used by @ref item::info to get description of the actor */
        void dump_info( const item &, std::vector<iteminfo> &,
                        const Character *who = nullptr ) const;
};

#endif // CATA_SRC_IUSE_H
