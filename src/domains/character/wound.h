#pragma once
#ifndef CATA_SRC_WOUND_H
#define CATA_SRC_WOUND_H

#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "domains/systems/value_ptr.h"

class JsonObject;
class JsonOut;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace cata::lua_platform
{
class content_transaction;
class creatures_content_transaction;
} // namespace cata::lua_platform

enum class bp_type;

struct wound_progress {
    wound_type_id id;
    int chance;

    void deserialize( const JsonObject &jo );
};

struct wound_limb_score {
    limb_score_id score;
    float value;

    void deserialize( const JsonObject &jo );
};

class wound_type
{
    public:
        bool was_loaded = false;
        wound_type_id id;

        static void load_wounds( const JsonObject &jo, const std::string &src );
        void load( const JsonObject &jo, const std::string_view &src );
        static void reset();
        static void check_consistency();
        void check() const;
        void deserialize( const JsonObject &jo );
        static void finalize_all();
        void finalize();
        static const std::vector<wound_type> &get_all();

        bool allowed_on_bodypart( bodypart_str_id bp_id ) const;
        std::string get_name() const;
        std::string get_description() const;
        int evaluate_pain( const ccb::sim::WorldRuntime *world = nullptr ) const;
        time_duration evaluate_healing_time( const ccb::sim::WorldRuntime *world = nullptr ) const;
        int get_limit() const;

        std::vector<wound_limb_score> get_limb_scores() const;

        // what damage types can apply this wound
        std::vector<damage_type_id> damage_types;
        // how much damage an attack should deal to apply this wound, lower and upper bound
        std::pair<int, int> damage_required;
        // general weight of this wound comparing to another wounds, smaller = lesser chance to got one
        int weight;

        // this wound can or cannot be applied to this bodyparts
        json_character_flag whitelist_bp_with_flag;
        json_character_flag blacklist_bp_with_flag;

        std::vector<bp_type> whitelist_body_part_types;
        std::vector<bp_type> blacklist_body_part_types;

        std::set<wound_fix_id> fixes;

        // list of wounds this wound can lead to
        std::vector<wound_progress> wound_progression;
    private:
        friend class cata::lua_platform::content_transaction;
        friend class cata::lua_platform::creatures_content_transaction;

        translation name_;
        translation description_;

        // how many of this specific wound character can receive
        // 0 means any amount
        unsigned int limit = 0;

        std::vector<wound_limb_score> limb_scores;

        // if applied, how long it may take for it to heal
        std::pair<time_duration, time_duration> healing_time_;
        // if applied, how much pain it might provide to you
        std::pair<int, int> pain_;
};

class wound
{
    public:
        wound() = default;
        explicit wound( wound_type_id wd,
                        const ccb::sim::WorldRuntime *world = nullptr );

        wound_type_id type;

        void serialize( JsonOut &jsout ) const;
        void deserialize( const JsonObject &jsin );
        // returns the wound healing progress divided by healing time, clamped to [0, 1]
        float healing_percentage() const;
        // return how much pain this specific wound gives you, reduced depending on how long the wound presented.
        int get_pain() const;
        // exposes the unadjusted pain assigned when the wound was created
        int get_base_pain() const;
        // exposes healing_time
        time_duration get_healing_time() const;
        // exposes the accumulated healing progress
        time_duration get_healing_progress() const;
        // update the wound healing progress, if it's healed, return true
        bool update_wound( time_duration time_passed );

        wound &operator+=( const wound &wd ) {
            healing_time += wd.get_healing_time();
            pain += wd.get_pain();
            // reset healing progress? maybe not necessary?
            healing_progress = 0_seconds;

            return *this;
        }

        bool operator==( const wound &wd ) {
            return type == wd.type && healing_progress == wd.healing_progress ;
        }

        // Identifies the instance created by the actor's latest recorded hit, even after healing.
        bool is_reversible_contact() const {
            return reversible_contact;
        }
        void set_reversible_contact( bool value ) {
            reversible_contact = value;
        }

    private:
        friend class Character;
        bool reversible_contact = false;

        // how long it takes for this wound to heal. Can be adjusted by wound fix.
        time_duration healing_time;
        // how much time passed since this wound was applied
        time_duration healing_progress;
        // how much pain this specific wound provide.
        int pain;
};

struct wound_proficiency {
    proficiency_id prof;
    float time_save = 1.f;
    bool is_mandatory = false;

    void deserialize( const JsonObject &jo );
};

class wound_fix
{
    public:
        wound_fix_id id;
        translation name;
        translation description;
        translation success_msg; // message to print on applying successfully
        time_duration time = 0_seconds;
        // amount of hp that will be added to limb once the wound is fixes. Mainly for bionic
        int mod_hp = 0;
        std::map<skill_id, int> skills; // map of skill_id to required level
        // this profs make stuff faster, TODO safer?, and may be mandatory to perform the treatment
        std::vector<wound_proficiency> proficiencies;
        std::set<wound_type_id> wounds_removed; // which wounds are removed on applying
        std::set<wound_type_id> wounds_added; // which wounds are added on applying

        const requirement_data &get_requirements() const;

        bool was_loaded = false; // used by generic_factory
        static void load_wound_fixes( const JsonObject &jo, const std::string &src );


        std::string get_name() const;
        std::string get_description() const;

        void finalize();
        void load( const JsonObject &jo, const std::string_view & );
        void check() const;
        static void reset();
        static void finalize_all();
        static void check_consistency();
    private:

        friend class wound;
        friend class cata::lua_platform::content_transaction;
        friend class cata::lua_platform::creatures_content_transaction;
        std::vector<std::pair<requirement_id, int>> requirement_refs;
        cata::value_ptr<requirement_data> requirements = cata::make_value<requirement_data>();
};

#endif // CATA_SRC_WOUND_H
