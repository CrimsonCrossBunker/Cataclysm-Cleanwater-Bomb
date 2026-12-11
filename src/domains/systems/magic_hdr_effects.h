#pragma once
#ifndef CATA_SRC_MAGIC_HDR_EFFECTS_H
#define CATA_SRC_MAGIC_HDR_EFFECTS_H

#include <functional>
#include <map>
#include <optional>
#include <queue>
#include <set>
#include <string>
#include <unordered_set>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/systems/magic.h"
#include "domains/systems/type_id.h"

class Character;
class Creature;
class JsonObject;
class JsonOut;
class map;
class spell;
class spell_type;
class time_duration;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

class known_magic
{
    private:
        // list of spells known
        std::map<spell_id, spell> spellbook;
        // Map of spell_id to invlets.
        std::map<spell_id, int> spells_to_invlets;
        // Map of invlets to spell_id. Created from spells_to_invlets on load.
        std::map<int, spell_id> invlets_to_spells; // NOLINT(cata-serialize)
        // list of favorite spells
        std::unordered_set<spell_id> favorites;
        // the base mana a Character would start with
        int mana_base = 0; // NOLINT(cata-serialize)
        // current mana
        int mana = 0;

    public:
        // ignores all distractions when casting a spell when true
        bool casting_ignore = false; // NOLINT(cata-serialize)

        known_magic();

        void learn_spell( const std::string &sp, Character &guy, bool force = false );
        void learn_spell( const spell_id &sp, Character &guy, bool force = false );
        void learn_spell( const spell_type *sp, Character &guy, bool force = false );
        void forget_spell( const std::string &sp,
                           const ccb::sim::WorldRuntime *world = nullptr );
        void forget_spell( const spell_id &sp,
                           const ccb::sim::WorldRuntime *world = nullptr );
        void set_spell_level( const spell_id &, int, const Character * );
        void set_spell_exp( const spell_id &, int, const Character * );
        // time for the Character to memorize the spell
        time_duration time_to_learn_spell( const Character &guy, const spell_id &sp ) const;
        time_duration time_to_learn_spell( const Character &guy, const std::string &str ) const;
        bool can_learn_spell( const Character &guy, const spell_id &sp, bool improved_spell = false ) const;
        bool knows_spell( const std::string &sp ) const;
        bool knows_spell( const spell_id &sp ) const;
        // does the Character know a spell?
        bool knows_spell() const;
        void store_casting_state( JsonOut &out ) const;
        void load_casting_state( const JsonObject &data );
        // spells known by Character
        std::vector<spell_id> spells() const;
        // whether any known spell can currently be cast
        bool can_cast_any_spell( const Character &guy,
                                 std::map<magic_type_id, bool> &success_tracker );
        // gets the spell associated with the spell_id to be edited
        spell &get_spell( const spell_id &sp );
        // opens up a ui that the Character can choose a spell from
        // returns the selected spell
        spell &select_spell( Character &guy );
        // get all known spells
        std::vector<spell *> get_spells();
        // Last spell casted
        spell_id last_spell = spell_id::NULL_ID(); // NOLINT(cata-serialize)
        // directly get the character known spells
        std::map<spell_id, spell> &get_spellbook() {
            return spellbook;
        }
        // how much mana is available to use to cast spells
        int available_mana() const;
        // max mana available
        int max_mana( const Character &guy ) const;
        void mod_mana( const Character &guy, int add_mana );
        void set_mana( int new_mana );
        void update_mana( const Character &guy, float turns );
        // does the Character have enough energy to cast this spell?
        // not specific to mana
        bool has_enough_energy( const Character &guy, const spell &sp ) const;
        // Clears old data written by EoC triggered by the events player_opens_spellbook or npc_opens_spellbook
        void clear_opens_spellbook_data();
        // uses data received from EoC
        void evaluate_opens_spellbook_data( const Character &caster );
        void channel_magic( Character &guy );
        void break_channeling( Character &guy );

        void on_mutation_gain( const trait_id &mid, Character &guy );
        void on_mutation_loss( const trait_id &mid, Character &guy );

        // data written by EoC
        double caster_level_adjustment; // NOLINT(cata-serialize)
        std::map<spell_id, double> caster_level_adjustment_by_spell; // NOLINT(cata-serialize)
        std::map<trait_id, double> caster_level_adjustment_by_school; // NOLINT(cata-serialize)

        void serialize( JsonOut &json ) const;
        void deserialize( const JsonObject &data );

        // gets invlet if assigned, or assigns first available letter if not.
        // Returns 0 if no letters available.
        int get_invlet( const spell_id &sp );
        // returns false if invlet is already used
        bool set_invlet( const spell_id &sp, int invlet );
        // swaps hotkeys of new_sp and spell currently using invlet.
        void swap_invlet( const spell_id &new_sp, int invlet );
        void rem_invlet( const spell_id &sp );

        void toggle_favorite( const spell_id &sp );
        bool is_favorite( const spell_id &sp );

        void migrate_spells();
    private:
        // gets length of longest spell name
        int get_spellname_max_width();
        // builds invlets_to_spells after loading a save.
        void build_invlets_to_spells();
};

namespace spell_effect
{
// a struct available for override parameters.
// is a separate struct for later extensibility
// used for spell shapes to be lighter weight than passing the whole spell
// and allows for overrides for these values
struct override_parameters {
    int aoe_radius;
    int range;
    bool ignore_walls;

    explicit override_parameters( const spell &sp, const Creature &caster ) {
        aoe_radius = sp.aoe( caster );
        range = sp.range( caster );
        ignore_walls = sp.has_flag( spell_flag::IGNORE_WALLS );
    }
};

void short_range_teleport( const spell &sp, Creature &caster, const tripoint_bub_ms &target );
void pain_split( const spell &, Creature &, const tripoint_bub_ms & );
void attack( const spell &sp, Creature &caster, const tripoint_bub_ms &epicenter );
void targeted_polymorph( const spell &sp, Creature &caster, const tripoint_bub_ms &target );

void area_pull( const spell &sp, Creature &caster, const tripoint_bub_ms &center );
void area_push( const spell &sp, Creature &caster, const tripoint_bub_ms &center );
void directed_push( const spell &sp, Creature &caster, const tripoint_bub_ms &target );

std::set<tripoint_bub_ms> spell_effect_blast( const map &here, const override_parameters &params,
        const tripoint_bub_ms &, const tripoint_bub_ms &target );
std::set<tripoint_bub_ms> spell_effect_blast( const map *here, const override_parameters &params,
        const tripoint_bub_ms &source, const tripoint_bub_ms &target );
std::set<tripoint_bub_ms> spell_effect_cone( const map *here, const override_parameters &params,
        const tripoint_bub_ms &source, const tripoint_bub_ms &target );
std::set<tripoint_bub_ms> spell_effect_line( const map *here, const override_parameters &params,
        const tripoint_bub_ms &source, const tripoint_bub_ms &target );
// STEP3-LEGACY-WRAPPER (LF-ONLY): legacy_frontends/menus/ranged_target_ui.cpp
std::set<tripoint_bub_ms> spell_effect_blast( const override_parameters &params,
        const tripoint_bub_ms &, const tripoint_bub_ms &target );
std::set<tripoint_bub_ms> spell_effect_cone( const override_parameters &params,
        const tripoint_bub_ms &source, const tripoint_bub_ms &target );
std::set<tripoint_bub_ms> spell_effect_line( const override_parameters &params,
        const tripoint_bub_ms &source, const tripoint_bub_ms &target );

void spawn_ethereal_item( const spell &sp, Creature &, const tripoint_bub_ms & );
void recover_energy( const spell &sp, Creature &, const tripoint_bub_ms &target );
void spawn_summoned_monster( const spell &sp, Creature &caster, const tripoint_bub_ms &target );
void spawn_summoned_vehicle( const spell &sp, Creature &caster, const tripoint_bub_ms &target );
void recharge_vehicle( const spell &sp, Creature &caster, const tripoint_bub_ms &target );
void fertilize_plant( const spell &sp, Creature &caster, const tripoint_bub_ms &target );
void translocate( const spell &sp, Creature &caster, const tripoint_bub_ms &target );
// adds a timed event to the caster only
void timed_event( const spell &sp, Creature &caster, const tripoint_bub_ms & );
void transform_blast( const spell &sp, Creature &caster, const tripoint_bub_ms &target );
void noise( const spell &sp, Creature &, const tripoint_bub_ms &target );
void vomit( const spell &sp, Creature &caster, const tripoint_bub_ms &target );
// intended to be a spell version of Character::longpull
void pull_to_caster( const spell &sp, Creature &caster, const tripoint_bub_ms &target );
void explosion( const spell &sp, Creature &caster, const tripoint_bub_ms &target );
void flashbang( const spell &sp, Creature &caster, const tripoint_bub_ms &target );
void mod_moves( const spell &sp, Creature &caster, const tripoint_bub_ms &target );
void map( const spell &sp, Creature &caster, const tripoint_bub_ms & );
void morale( const spell &sp, Creature &caster, const tripoint_bub_ms &target );
void charm_monster( const spell &sp, Creature &caster, const tripoint_bub_ms &target );
void mutate( const spell &sp, Creature &caster, const tripoint_bub_ms &target );
void bash( const spell &sp, Creature &caster, const tripoint_bub_ms &target );
void dash( const spell &sp, Creature &caster, const tripoint_bub_ms &target );
void banishment( const spell &sp, Creature &caster, const tripoint_bub_ms &target );
// revives a monster into some kind of zombie if the monster has the revives flag
void revive( const spell &sp, Creature &caster, const tripoint_bub_ms &target );
// revives a dormant monster if it has the revives and the dormant flag
void revive_dormant( const spell &sp, Creature &caster, const tripoint_bub_ms &target );
void add_trap( const spell &sp, Creature &caster, const tripoint_bub_ms &target );
void upgrade( const spell &sp, Creature &caster, const tripoint_bub_ms &target );
// causes guilt to the target as if it killed the caster
void guilt( const spell &sp, Creature &caster, const tripoint_bub_ms &target );
void remove_effect( const spell &sp, Creature &caster, const tripoint_bub_ms &target );
void emit( const spell &sp, Creature &caster, const tripoint_bub_ms &target );
void fungalize( const spell &sp, Creature &caster, const tripoint_bub_ms &target );
void remove_field( const spell &sp, Creature &caster, const tripoint_bub_ms &center );
void effect_on_condition( const spell &sp, Creature &caster, const tripoint_bub_ms &target );
void pickup( const spell &sp, Creature &caster, const tripoint_bub_ms &target );
void none( const spell &sp, Creature &, const tripoint_bub_ms &target );
void slime_split_on_death( const spell &sp, Creature &, const tripoint_bub_ms &target );

inline const std::map<spell_shape, std::function<std::set<tripoint_bub_ms>
( const override_parameters &, const tripoint_bub_ms &, const tripoint_bub_ms & ) >> shape_map = {
    {
        spell_shape::blast, []( const override_parameters & params, const tripoint_bub_ms & source,
                                const tripoint_bub_ms & target )
        {
            return spell_effect_blast( nullptr, params, source, target );
        }
    },
    {
        spell_shape::line, []( const override_parameters & params, const tripoint_bub_ms & source,
                               const tripoint_bub_ms & target )
        {
            return spell_effect_line( nullptr, params, source, target );
        }
    },
    {
        spell_shape::cone, []( const override_parameters & params, const tripoint_bub_ms & source,
                               const tripoint_bub_ms & target )
        {
            return spell_effect_cone( nullptr, params, source, target );
        }
    }
};

inline const
std::map<std::string, std::function<void( const spell &, Creature &, const tripoint_bub_ms & )>>
effect_map{
    { "pain_split", spell_effect::pain_split },
    { "attack", spell_effect::attack },
    { "add_trap", spell_effect::add_trap},
    { "targeted_polymorph", spell_effect::targeted_polymorph },
    { "short_range_teleport", spell_effect::short_range_teleport },
    { "spawn_item", spell_effect::spawn_ethereal_item },
    { "recover_energy", spell_effect::recover_energy },
    { "summon", spell_effect::spawn_summoned_monster },
    { "summon_vehicle", spell_effect::spawn_summoned_vehicle },
    { "recharge_vehicle", spell_effect::recharge_vehicle },
    { "fertilize_plant", spell_effect::fertilize_plant },
    { "translocate", spell_effect::translocate },
    { "area_pull", spell_effect::area_pull },
    { "area_push", spell_effect::area_push },
    { "directed_push", spell_effect::directed_push },
    { "timed_event", spell_effect::timed_event },
    { "ter_transform", spell_effect::transform_blast },
    { "noise", spell_effect::noise },
    { "vomit", spell_effect::vomit },
    { "pull_target", spell_effect::pull_to_caster },
    { "explosion", spell_effect::explosion },
    { "flashbang", spell_effect::flashbang },
    { "mod_moves", spell_effect::mod_moves },
    { "map", spell_effect::map },
    { "morale", spell_effect::morale },
    { "charm_monster", spell_effect::charm_monster },
    { "mutate", spell_effect::mutate },
    { "bash", spell_effect::bash },
    { "dash", spell_effect::dash },
    { "banishment", spell_effect::banishment },
    { "revive", spell_effect::revive },
    { "revive_dormant", spell_effect::revive_dormant },
    { "upgrade", spell_effect::upgrade },
    { "guilt", spell_effect::guilt },
    { "remove_effect", spell_effect::remove_effect },
    { "emit", spell_effect::emit },
    { "fungalize", spell_effect::fungalize },
    { "remove_field", spell_effect::remove_field },
    { "effect_on_condition", spell_effect::effect_on_condition },
    { "pickup", spell_effect::pickup },
    { "slime_split", spell_effect::slime_split_on_death },
    { "none", spell_effect::none }
};
} // namespace spell_effect

// Utility structure to run area queries over weight map. It uses shortest-path-expanding-tree,
// similar to the ones used in pathfinding. Some spell effects, like area_pull use the final
// tree to determine where to move affected objects.
struct area_expander {
    // A single node for a tree.
    struct node {
        // Expanded position
        tripoint_bub_ms position;
        // Previous position
        tripoint_bub_ms from;
        // Accumulated cost.
        float cost = 0.0f;
    };

    int max_range = -1;
    int max_expand = -1;

    // The area we have visited already.
    std::vector<node> area;

    // Maps coordinate to expanded node.
    std::map<tripoint_bub_ms, int> area_search;

    struct area_node_comparator {
        explicit area_node_comparator( std::vector<area_expander::node> &area ) : area( area ) {
        }

        bool operator()( int a, int b ) const {
            return area[a].cost < area[b].cost;
        }

        std::vector<area_expander::node> &area;
    };

    std::priority_queue<int, std::vector<int>, area_node_comparator> frontier;

    area_expander();
    // Check whether we have already visited this node.
    int contains( const tripoint_bub_ms &pt ) const;

    // Adds node to a search tree. Returns true if new node is allocated.
    bool enqueue( const tripoint_bub_ms &from, const tripoint_bub_ms &to, float cost );

    // Sort nodes by its cost.
    void sort_ascending();

    void sort_descending();
};

class spell_migration
{
    public:
        spell_id id_old;
        std::optional<spell_id> id_new;

        static void load( const JsonObject &jo );

        static void reset();

        static void check();

        static const spell_migration *find_migration( const spell_id &original );
};

#endif // CATA_SRC_MAGIC_HDR_EFFECTS_H
