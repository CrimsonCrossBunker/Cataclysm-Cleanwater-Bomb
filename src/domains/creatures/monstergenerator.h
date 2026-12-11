#pragma once
#ifndef CATA_SRC_MONSTERGENERATOR_H
#define CATA_SRC_MONSTERGENERATOR_H

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "sim/scripting/domain_content_registries.h" // IWYU pragma: keep
#include "domains/systems/enum_bitset.h"
#include "domains/creatures/mattack_common.h"
#include "domains/creatures/mtype.h"
#include "domains/character/pimpl.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"

class Creature;
class JsonObject;
class monster;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim
enum class phase_id : int;
struct dealt_projectile_attack;
template <typename T> class generic_factory;

using mon_action_death  = void ( * )( monster & );
using mon_action_attack = bool ( * )( monster * );
using mon_action_defend = void ( * )( monster &, Creature *, dealt_projectile_attack const * );

struct species_type {
    species_id id;
    std::vector<std::pair<species_id, mod_id>> src;
    bool was_loaded = false;
    translation description;
    translation footsteps;
    std::set<mon_flag_str_id> flags;
    enum_bitset<mon_trigger> anger;
    enum_bitset<mon_trigger> fear;
    enum_bitset<mon_trigger> placate;
    field_type_str_id bleeds;
    std::string get_footsteps() const {
        return footsteps.translated();
    }

    species_type(): id( species_id::NULL_ID() ) {

    }

    void load( const JsonObject &jo, std::string_view src );
    static void finalize_all();
};

class MonsterGenerator
{
    public:
        static MonsterGenerator &generator() {
            static MonsterGenerator generator;

            return generator;
        }
        ~MonsterGenerator();

        // clear monster & species definitions
        void reset();

        // JSON loading functions
        void load_monster( const JsonObject &jo, const std::string &src );
        void load_species( const JsonObject &jo, const std::string &src );
        void load_monster_attack( const JsonObject &jo, const std::string &src );

        // combines mtype and species information, sets bitflags
        void finalize_mtypes();

        /**
         * Finalize one freshly constructed Lua-first mtype when the global
         * data set was already finalized.  During initial data loading the
         * normal global monster finalizer owns this work instead.
         */
        void finalize_lua_first_mtype_if_ready( mtype &mon, bool data_is_finalized );

        /** Rebuild the derived hallucination candidate list after a transaction. */
        void refresh_hallucination_monsters();

        /** Re-resolve behavior ids after the behavior factory changes storage. */
        void refresh_behavior_goals();

        mtype generate_fake_pseudo_dormant_monster( const mtype &mon );

        void check_monster_definitions() const;

        std::optional<mon_action_death> get_death_function( const std::string &f ) const;
        std::optional<mon_action_defend> find_defense( const std::string &id ) const;
        const std::vector<mtype> &get_all_mtypes() const;
        mtype_id get_valid_hallucination( const ccb::sim::WorldRuntime *world = nullptr ) const;
        friend struct mtype;
        friend struct special_attacks_reader;
        friend struct species_type;
        friend class mattack_actor;

    private:
        MonsterGenerator();

        // Init functions
        void init_phases();
        void init_attack();
        void init_defense();

        void add_hardcoded_attack( const std::string &type, mon_action_attack f );
        void add_attack( std::unique_ptr<mattack_actor> );
        void add_attack( const mtype_special_attack &wrapper );

        /** Gets an actor object without saving it anywhere */
        mtype_special_attack create_actor( const JsonObject &obj, const std::string &src ) const;

        // finalization
        void apply_species_attributes( mtype &mon );
        void validate_species_ids( mtype &mon );
        void finalize_pathfinding_settings( mtype &mon );

        friend class int_id<mtype>;
        friend class string_id<mtype>;
        friend class string_id<species_type>;
        friend class string_id<mattack_actor>;
        friend generic_factory<species_type> &
        ccb::domains::registries::species_registry();
        friend generic_factory<mtype> &
        ccb::domains::registries::monster_type_registry();
        friend const mtype_special_attack *
        ccb::domains::registries::monster_attack_registry_find( const std::string &id );
        friend void ccb::domains::registries::monster_attack_registry_set(
            const mtype_special_attack &value );
        friend void ccb::domains::registries::monster_attack_registry_erase(
            const std::string &id );

        pimpl<generic_factory<mtype>> mon_templates;
        pimpl<generic_factory<species_type>> mon_species;
        std::vector<mtype_id> hallucination_monsters;

        std::unordered_map<std::string, phase_id> phase_map;
        std::map<std::string, mon_action_death> death_map;
        std::map<std::string, mon_action_defend> defense_map;
        std::map<std::string, mtype_special_attack> attack_map;
};

void load_monster_adjustment( const JsonObject &jsobj );
void reset_monster_adjustment();

#endif // CATA_SRC_MONSTERGENERATOR_H
