#pragma once
#ifndef CATA_SRC_MAGIC_H
#define CATA_SRC_MAGIC_H

#include <functional>
#include <map>
#include <optional>
#include <queue>
#include <set>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/character/body_part_set.h"
#include "domains/character/bodypart.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "core/world_services_fwd.h"
#include "domains/combat/damage.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/enum_bitset.h"
#include "domains/systems/event_subscriber.h"
#include "domains/systems/magic_type.h"
#include "domains/map/point.h"
#include "domains/systems/sounds.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"

class Character;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim
class Creature;
class JsonObject;
class JsonOut;
class map;
class spell;
class time_duration;
class vehicle;
struct const_dialogue;
struct dealt_projectile_attack;
struct requirement_data;

namespace spell_effect
{
struct override_parameters;
} // namespace spell_effect
template <typename E> struct enum_traits;

#include "domains/systems/magic_hdr_types.h" // IWYU pragma: export

// NOLINTNEXTLINE(clang-analyzer-optin.performance.Padding)
class spell_type
{
    public:

        spell_type() = default;

        bool was_loaded = false;

        spell_id id;
        // NOLINTNEXTLINE(cata-serialize)
        std::vector<std::pair<spell_id, mod_id>> src;
        mod_id src_mod;
        // spell name
        translation name;
        // spell description
        translation description;
        // spell message when cast
        translation message;
        // spell sound effect
        translation sound_description;
        skill_id skill;

        std::optional<magic_type_id> magic_type;

        requirement_id spell_components;

        sounds::sound_t sound_type = sounds::sound_t::LAST;
        bool sound_ambient = false;
        std::string sound_id;
        std::string sound_variant;
        // spell effect string. used to look up spell function
        std::string effect_name;
        bool teachable;
        // NOLINTNEXTLINE(cata-serialize)
        std::function<void( const spell &, Creature &, const tripoint_bub_ms & )> effect;
        std::function<std::set<tripoint_bub_ms>( const spell_effect::override_parameters &params,
                const tripoint_bub_ms &source, const tripoint_bub_ms &target )>
        spell_area_function; // NOLINT(cata-serialize)
        // the spell shape found in the json
        spell_shape spell_area = spell_shape::line;
        // extra information about spell effect. allows for combinations for effects
        std::string effect_str;
        // Modern explosion-light recipe for this spell's blast visual. Empty (the
        // default) keeps the legacy expanding-sprite animation, so existing spells
        // are unchanged. Set to an explosion_light id to render the modern light /
        // shockwave overlay for the spell's area instead.
        explosion_light_str_id explosion_light;
        // list of additional "spell effects"
        std::vector<fake_spell> additional_spells;

        int channelling_turns = 0;
        std::string channel_spell;
        std::string channel_end_spell;
        std::string channel_interrupt_spell;
        bool channel_uses_energy = true;

        // if the spell has a field name defined, this is where it is
        std::optional<field_type_id> field = std::nullopt;
        // the chance one_in( field_chance ) that the field spawns at a tripoint in the area of the spell
        dbl_or_var field_chance;
        // field intensity at spell level 0
        dbl_or_var min_field_intensity;
        // increment of field intensity per level
        dbl_or_var field_intensity_increment;
        // maximum field intensity allowed
        dbl_or_var max_field_intensity;
        // field intensity added to the map is +- ( 1 + field_intensity_variance ) * field_intensity
        dbl_or_var field_intensity_variance;

        // accuracy is a bonus against dodge, block, and spellcraft
        // which allows the target to mitigate up to 33% damage for each type of resistance
        // this could theoretically add up to 100%

        dbl_or_var min_accuracy;
        dbl_or_var accuracy_increment;
        dbl_or_var max_accuracy;

        // minimum damage this spell can cause
        dbl_or_var min_damage;
        // amount of damage increase per spell level
        dbl_or_var damage_increment;
        // maximum damage this spell can cause
        dbl_or_var max_damage;
        std::pair<int, int> damage_at_max_level()
        const; // evaluate what the damage could be at this spell's maximum level
        std::pair<float, float> calculate_damage_increment()
        const; // the variable damage_increment evaluated as a min/max

        // minimum range of a spell
        dbl_or_var min_range;
        // amount of range increase per spell level
        dbl_or_var range_increment;
        // max range this spell can achieve
        dbl_or_var max_range;

        // minimum area of effect of a spell (radius)
        // 0 means the spell only affects the target
        dbl_or_var min_aoe;
        // amount of area of effect increase per spell level (radius)
        dbl_or_var aoe_increment;
        // max area of effect of a spell (radius)
        dbl_or_var max_aoe;

        // damage over time deals damage per turn

        // minimum damage over time
        dbl_or_var min_dot;
        // increment per spell level
        dbl_or_var dot_increment;
        // max damage over time
        dbl_or_var max_dot;

        // amount of time effect lasts

        // minimum time for effect in moves
        dbl_or_var min_duration;
        // increment per spell level in moves
        // DoT is per turn, but increments can be smaller
        dbl_or_var duration_increment;
        // max time for effect in moves
        dbl_or_var max_duration;

        // amount of damage that is piercing damage
        // not added to damage stat

        // minimum pierce damage
        dbl_or_var min_pierce;
        // increment of pierce damage per spell level
        dbl_or_var pierce_increment;
        // max pierce damage
        dbl_or_var max_pierce;

        dbl_or_var min_bash_scaling;
        dbl_or_var bash_scaling_increment;
        dbl_or_var max_bash_scaling;

        // base energy cost of spell
        dbl_or_var base_energy_cost;
        // increment of energy cost per spell level
        dbl_or_var energy_increment;
        // max or min energy cost, based on sign of energy_increment
        dbl_or_var final_energy_cost;

        // spell is restricted to being cast by only this class
        // if spell_class is empty, spell is unrestricted
        trait_id spell_class;

        // the difficulty of casting a spell
        dbl_or_var difficulty;

        // if projectile should shot more than one projectile
        dbl_or_var multiple_projectiles;

        // max level this spell can achieve
        dbl_or_var max_level;

        // base amount of time to cast the spell in moves
        dbl_or_var base_casting_time;
        // increment of casting time per level
        dbl_or_var casting_time_increment;
        // max or min casting time
        dbl_or_var final_casting_time;

        // Does leveling this spell lead to learning another spell?
        std::map<std::string, int> learn_spells;

        // what energy do you use to cast this spell
        magic_energy_type get_energy_source() const;

        // what energy do you use to cast this spell
        vitamin_id vitamin_energy_source() const;

        // if vitamin is used, specifies the color of an energy
        nc_color energy_color() const;

        // energy source as a string (translated)
        std::string energy_string() const;

        damage_type_id dmg_type = damage_type_id::NULL_ID();

        // list of valid targets enum
        enum_bitset<spell_target> valid_targets;

        // checks only caster/alpha
        std::function<bool( const_dialogue const & )> caster_condition; // NOLINT(cata-serialize)
        bool has_caster_condition = false; // NOLINT(cata-serialize)

        translation caster_condition_fail_message_; // NOLINT(cata-serialize)

        // checks both caster/alpha and victim/beta
        std::function<bool( const_dialogue const & )> target_condition; // NOLINT(cata-serialize)
        bool has_target_condition = false; // NOLINT(cata-serialize)

        translation target_condition_fail_message_; // NOLINT(cata-serialize)

        std::set<mtype_id> targeted_monster_ids;

        std::set<species_id> targeted_species_ids;

        std::set<species_id> ignored_species_ids;

        // list of bodyparts this spell applies its effect to
        body_part_set affected_bps;

        std::set<std::string> flags; // string flags

        // bitfield of -certain- string flags which are heavily checked
        enum_bitset<spell_flag> spell_tags; // NOLINT(cata-serialize)

        static void load_spell( const JsonObject &jo, const std::string &src );
        void load( const JsonObject &jo, std::string_view src );
        /**
         * All spells in the game.
         */
        static const std::vector<spell_type> &get_all();
        static void check_consistency();
        static void finalize_all();
        static void reset_all();
        bool is_valid() const;

        // these two formulas should be the inverse of eachother.  The spell xp will break if this is not the case.
        std::optional<jmath_func_id> overall_get_level_formula_id() const;
        std::optional<jmath_func_id> overall_exp_for_level_formula_id() const;

        // returns the exp required for the given level of the spell.
        int exp_for_level( int level, const ccb::sim::WorldRuntime *world ) const;
        // returns the level of this spell type if the spell has the given experience.
        int get_level( int experience, const ccb::sim::WorldRuntime *world ) const;
        // the maximum level of this spell that can be learned from a book.
        std::optional<int> get_max_book_level() const;
        // the base difficulty of the spell, unmodified by character specific spell adjustments
        int get_difficulty( const Creature &caster ) const;
        void set_platform_energy_source(
            std::optional<magic_energy_type> source,
            std::optional<vitamin_id> vitamin = std::nullopt,
            std::optional<nc_color> color = std::nullopt );
        void set_platform_progression(
            std::optional<jmath_func_id> get_level,
            std::optional<jmath_func_id> exp_for_level,
            std::optional<int> maximum_book_level );
    private:
        // default values
        static const skill_id skill_default;
        static const requirement_id spell_components_default;
        static const translation message_default;
        static const translation sound_description_default;
        static const sounds::sound_t sound_type_default;
        static const bool sound_ambient_default;
        static const std::string sound_id_default;
        static const std::string sound_variant_default;
        static const std::string effect_str_default;
        static const std::optional<field_type_id> field_default;
        static const int field_chance_default;
        static const int min_field_intensity_default;
        static const int max_field_intensity_default;
        static const float field_intensity_increment_default;
        static const float field_intensity_variance_default;
        static const int min_accuracy_default;
        static const float accuracy_increment_default;
        static const int max_accuracy_default;
        static const int min_damage_default;
        static const float damage_increment_default;
        static const int max_damage_default;
        static const int min_range_default;
        static const float range_increment_default;
        static const int max_range_default;
        static const int min_aoe_default;
        static const float aoe_increment_default;
        static const int max_aoe_default;
        static const int min_dot_default;
        static const float dot_increment_default;
        static const int max_dot_default;
        static const int min_duration_default;
        static const int duration_increment_default;
        static const int max_duration_default;
        static const int min_pierce_default;
        static const float pierce_increment_default;
        static const int max_pierce_default;
        static const float min_bash_scaling_default;
        static const float max_bash_scaling_default;
        static const float bash_scaling_increment_default;
        static const int base_energy_cost_default;
        static const float energy_increment_default;
        static const trait_id spell_class_default;
        static const magic_energy_type energy_source_default;
        static const damage_type_id dmg_type_default;
        static const int difficulty_default;
        static const int multiple_projectiles_default;
        static const int max_level_default;
        static const int base_casting_time_default;
        static const float casting_time_increment_default;

        std::optional<magic_energy_type> energy_source;
        std::optional<vitamin_id> vitamin_energy_source_; // NOLINT(cata-serialize)
        std::optional<nc_color> energy_color_; // NOLINT(cata-serialize)
        std::optional<jmath_func_id> get_level_formula_id;
        std::optional<jmath_func_id> exp_for_level_formula_id;
        std::optional<int> max_book_level;
};

class spell
{
    private:
        friend class spell_events;
        // basic spell data
        spell_id type;

        // once you accumulate enough exp you level the spell
        int experience = 0;
        // returns damage type for the spell
        const damage_type_id &dmg_type() const;

        // Temporary adjustments caused by EoC's
        int temp_level_adjustment = 0; // NOLINT(cata-serialize)
        float temp_damage_multiplyer = 1; // NOLINT(cata-serialize)
        float temp_cast_time_multiplyer = 1; // NOLINT(cata-serialize)
        float temp_spell_cost_multiplyer = 1; // NOLINT(cata-serialize)
        float temp_aoe_multiplyer = 1; // NOLINT(cata-serialize)
        float temp_range_multiplyer = 1; // NOLINT(cata-serialize)
        float temp_duration_multiplyer = 1; // NOLINT(cata-serialize)
        int temp_difficulty_adjustment = 0; // NOLINT(cata-serialize)
        float temp_somatic_difficulty_multiplyer = 1; // NOLINT(cata-serialize)
        float temp_sound_multiplyer = 1; // NOLINT(cata-serialize)
        float temp_concentration_difficulty_multiplyer = 1; // NOLINT(cata-serialize)


        // alternative cast message
        translation alt_message;

        double min_leveled_dot( const Creature &caster ) const;
        // minimum aoe including levels
        int min_leveled_aoe( const Creature &caster ) const;
        // minimum duration including levels (moves)
        int min_leveled_duration( const Creature &caster ) const;
        int min_leveled_accuracy( const Creature &caster ) const;

    public:
        // minimum damage including levels
        int min_leveled_damage( const Creature &caster ) const;
        float get_eoc_damage_multiplier() const;

        spell() = default;
        explicit spell( spell_id sp, int xp = 0, int level_adjustment = 0 );
        // Runtime projections include temporary modifiers without firing any
        // learn/level events. Ordinary save serialization remains unchanged.
        void store_casting_state( JsonOut &out ) const;
        static spell from_casting_state( const JsonObject &data );

        // sets the message to be different than the spell_type specifies
        void set_message( const translation &msg );

        double bash_scaling( const Creature &caster ) const;

        int exp_for_level( int level, const ccb::sim::WorldRuntime *world ) const;
        // how much exp you need for the spell to gain a level
        int exp_to_next_level( const ccb::sim::WorldRuntime *world ) const;
        // progress to the next level, expressed as a percent
        std::string exp_progress( const ccb::sim::WorldRuntime *world ) const;
        // how much xp you have total
        int xp() const;
        // gain some exp
        void gain_exp( const Character &guy, int nxp );
        void set_exp( int nxp );
        // how much xp you get if you successfully cast the spell
        int casting_exp( const Character &guy ) const;
        // modifier for gaining exp
        float exp_modifier( const Character &guy ) const;
        // level up!
        void gain_level( const Character &guy );
        // gains a number of levels, or until max. 0 or less just returns early.
        void gain_levels( const Character &guy, int gains );
        void set_level( const Character &guy, int nlevel );
        // is the spell at max level?
        bool is_max_level( const Creature &caster ) const;
        // what is the max level of the spell
        int get_max_level( const Creature &caster ) const;
        int get_temp_level_adjustment() const;
        void set_temp_level_adjustment( int adjustment );
        void set_temp_adjustment( const std::string &target_property, float adjustment );
        void clear_temp_adjustments();

        spell_shape shape() const;
        // what is the intensity of the field the spell generates ( 0 if no field )
        int field_intensity( const Creature &caster ) const;
        // how much damage does the spell do
        int damage( const Creature &caster ) const;
        int accuracy( Creature &caster ) const;
        double damage_dot( const Creature &caster ) const;
        damage_over_time_data damage_over_time( const std::vector<bodypart_id> &bps,
                                                const Creature &caster ) const;
        dealt_damage_instance get_dealt_damage_instance( Creature &caster ) const;
        dealt_projectile_attack get_projectile_attack( const tripoint_bub_ms &target,
                Creature &hit_critter, Creature &caster ) const;
        damage_instance get_damage_instance( Creature &caster ) const;
        // calculate damage per second against a target
        float dps( const Character &caster, const Creature &target ) const;
        // select a target for the spell
        std::optional<tripoint_bub_ms> select_target( Creature *source );
        // how big is the spell's radius
        int aoe( const Creature &caster ) const;
        std::set<tripoint_bub_ms> effect_area( const map *here,
                                               const spell_effect::override_parameters &params,
                                               const tripoint_bub_ms &source, const tripoint_bub_ms &target ) const;
        std::set<tripoint_bub_ms> effect_area( const tripoint_bub_ms &source, const tripoint_bub_ms &target,
                                               const Creature &caster ) const;
        // distance spell can be cast
        int range( const Creature &caster ) const;
        /**
         *  all of the tripoints the spell can be cast at.
         *  if the spell can't be cast through walls, does not return anything behind walls
         *  if the spell can't target the ground, can't target unseen locations, etc.
         */
        std::vector<tripoint_bub_ms> targetable_locations( const Character &source ) const;
        // how much energy does the spell cost
        int energy_cost( const Character &guy ) const;
        // how long does this spell's effect last
        int duration( const Creature &caster ) const;
        time_duration duration_turns( const Creature &caster ) const;
        // how often does the spell fail
        // based on difficulty, level of spell, spellcraft skill, intelligence
        float spell_fail( const Character &guy ) const;
        std::string colorized_fail_percent( const Character &guy ) const;
        // how long does it take to cast the spell
        int casting_time( const Character &guy, bool ignore_encumb = false ) const;
        // the requirement data for spell components. includes tools, items, and qualities.
        const requirement_data &components() const;
        bool has_components() const;
        bool has_required_components( const Character &guy ) const;
        // can the Character cast this spell?
        bool can_cast( const Character &guy ) const;
        bool can_cast( const Character &guy, std::map<magic_type_id, bool> &success_tracker );
        // can the Character learn this spell?
        bool can_learn( const Character &guy ) const;
        // if spell shoots more than one projectile
        int get_amount_of_projectiles( const Creature &guy ) const;
        // is this spell valid
        bool is_valid() const;
        int bps_affected() const;
        // is the bodypart affected by the effect
        bool bp_is_affected( const bodypart_id &bp ) const;
        // check if the spell has a particular flag
        bool has_flag( const spell_flag &flag ) const;
        bool has_flag( const std::string &flag ) const;
        bool no_hands() const;
        bool is_channeling_spell() const;
        // check if the spell's class is the same as input
        bool is_spell_class( const trait_id &mid ) const;

        bool in_aoe( const tripoint_bub_ms &source, const tripoint_bub_ms &target,
                     const Creature &caster ) const;

        bool casting_time_encumbered( const Character &guy ) const;
        bool energy_cost_encumbered( const Character &guy ) const;
        std::string enumerate_spell_data( const Character &guy ) const;

        // get spell id (from type)
        spell_id id() const;
        // get spell class (from type)
        trait_id spell_class() const;
        // get skill id
        skill_id skill() const;
        // get spell effect string (from type)
        std::string effect() const;
        // get spell effect_str data
        std::string effect_data() const;
        // modern explosion-light recipe for this spell's blast visual (empty -> legacy sprite)
        explosion_light_str_id explosion_light_id() const;
        // get spell summon vehicle id
        vproto_id summon_vehicle_id() const;
        // name of spell (translated)
        std::string name() const;
        // description of spell (translated)
        std::string description() const;
        // spell message when cast (translated)
        std::string message() const;
        // energy source as a string (translated)
        std::string energy_string() const;
        // energy cost returned as a string
        std::string energy_cost_string( const Character &guy ) const;
        // current energy the Character has available as a string
        std::string energy_cur_string( const Character &guy ) const;
        // prints out a list of valid targets separated by commas
        std::string enumerate_targets() const;
        // returns the name string of all list of all targeted monster id
        //if targeted_monster_ids is empty, it returns an empty string
        std::string list_targeted_monster_names() const;
        //if targeted_species_ids is empty, it returns an empty string
        std::string list_targeted_species_names() const;
        //if ignored_species_ids is empty, it returns an empty string
        std::string list_ignored_species_names() const;

        std::string damage_string( const Character &caster ) const;
        std::string aoe_string( const Creature &caster ) const;
        std::string duration_string( const Creature &caster ) const;

        // magic energy source enum
        magic_energy_type energy_source() const;
        std::optional<vitamin_id> vitamin_energy_source() const;
        nc_color energy_color() const;
        // the color that's representative of the damage type
        nc_color damage_type_color() const;
        std::string damage_type_string() const;
        // your level in this spell
        int get_level( const ccb::sim::WorldRuntime *world ) const;
        // your level in this spell adjusted by context
        int get_effective_level( const ccb::sim::WorldRuntime *world ) const;
        // difficulty of the level
        int get_difficulty( const Creature &caster ) const;
        mod_id get_src() const;

        std::optional<int> max_book_level() const;
        double get_failure_cost_percent( Creature &caster ) const;
        double get_failure_exp_percent( Creature &caster ) const;
        void consume_spell_cost( Character &caster, bool cast_success = true ) const;
        std::vector<effect_on_condition_id> get_failure_eoc_ids() const;
        void invoke_magic_type_failure( Character &caster ) const;

        // tries to create a field at the location specified
        void create_field( const tripoint_bub_ms &at, Creature &caster ) const;

        int sound_volume( const Creature &caster ) const;
        // makes a spell sound at the location
        void make_sound( const tripoint_bub_ms &target, Creature &caster ) const;
        void make_sound( const ccb::sim::WorldRuntime *world, const tripoint_bub_ms &target,
                         int loudness ) const;
        // heals the critter at the location, returns amount healed (Character heals each body part)
        int heal( const tripoint_bub_ms &target, Creature &caster ) const;

        // casts the spell effect from an item.  less functionality compared to creature casting.
        void cast_spell_effect( ccb::sim::WorldRuntime *world, const tripoint_bub_ms &target ) const;
        // casts the spell effect. returns true if successful
        void cast_spell_effect( Creature &source, const tripoint_bub_ms &target ) const;
        // goes through the spell effect and all of its internal spells
        void cast_all_effects( ccb::sim::WorldRuntime *world, const tripoint_bub_ms &target ) const;
        // goes through the spell effect and all of its internal spells
        void cast_all_effects( Creature &source, const tripoint_bub_ms &target ) const;
        // goes through the spell effect and all of its internal spells
        void cast_extra_spell_effects( ccb::sim::WorldRuntime *world,
                                       const tripoint_bub_ms &target ) const;
        // goes through the spell effect and all of its internal spells
        void cast_extra_spell_effects( Creature &source, const tripoint_bub_ms &target ) const;
        // uses up the components in @guy's inventory
        void use_components( Character &guy ) const;
        // checks if the spell's component is in the @guy's hand
        bool check_if_component_in_hand( Character &guy ) const;
        // checks if a target point is in spell range
        bool is_target_in_range( const Creature &caster, const tripoint_bub_ms &p ) const;

        // is the target valid for this spell?
        bool is_valid_target( const Creature &caster, const tripoint_bub_ms &p ) const;
        bool is_valid_target( spell_target t ) const;
        bool valid_caster_condition( const Creature &caster ) const;
        bool valid_target_condition( const Creature &caster, const Creature &target ) const;
        bool valid_target_condition( const Creature &caster, const vehicle &veh ) const;


        std::string failed_caster_condition_message() const;
        std::string failed_target_condition_message() const;

        // picks a random valid tripoint from @area
        std::optional<tripoint_bub_ms> random_valid_target( const Creature &caster,
                const tripoint_bub_ms &caster_pos ) const;
};

#include "domains/systems/magic_hdr_effects.h" // IWYU pragma: export

#endif // CATA_SRC_MAGIC_H
