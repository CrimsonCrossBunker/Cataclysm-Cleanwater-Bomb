#pragma once
#ifndef CATA_SRC_SLEEP_H
#define CATA_SRC_SLEEP_H

#include <string>
#include <string_view>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/map/point.h"
#include "domains/systems/translation.h"

class Character;
class JsonObject;
class JsonOut;
class item;
class map;
enum class activity_execution;
template <typename T> class ret_val;
template <typename T> struct enum_traits;

struct sleep_selection {
    tripoint_abs_ms origin;
    int alarm_hours = 0;
    bool save_before_sleep = false;
    bool allow_faction_offense = false;

    void serialize( JsonOut &out ) const;
    void deserialize( const JsonObject &data );
};

ret_val<void> can_start_sleep( Character &who, map &here );
bool sleep_uses_private_property( const Character &who, const map &here );
bool start_sleep( Character &who, map &here, const sleep_selection &choice,
                  activity_execution execution );

struct wait_selection {
    tripoint_abs_ms origin;
    std::string target;
    time_duration duration = 0_turns;
    bool alarm = false;

    void serialize( JsonOut &out ) const;
    void deserialize( const JsonObject &data );
};

bool is_wait_activity( std::string_view id );
bool is_rest_activity( std::string_view id );
bool can_wait_here( const Character &who, map &here );
time_duration wait_time_until( std::string_view target, time_point now,
                               const ccb::sim::WorldRuntime *world = nullptr );
bool start_wait( Character &who, map &here, const wait_selection &choice,
                 activity_execution execution );

/**
 * Information for evaluating the comfort of a location.
 *
 * @details
 * Some mutations allow mutants to sleep in locations that unmutated characters would find
 * uncomfortable. Comfort data provides alternative comfort values to locations that fulfill their
 * conditions, as well as specialized messages for falling asleep under those conditions.
 */
struct comfort_data {
    static const int COMFORT_IMPOSSIBLE = -999;
    static const int COMFORT_UNCOMFORTABLE = -7;
    static const int COMFORT_NEUTRAL = 0;
    static const int COMFORT_SLIGHTLY_COMFORTABLE = 3;
    static const int COMFORT_SLEEP_AID = 4;
    static const int COMFORT_COMFORTABLE = 5;
    static const int COMFORT_VERY_COMFORTABLE = 10;

    enum class category {
        terrain,
        furniture,
        trap,
        field,
        vehicle,
        character,
        trait,
        last
    };

    struct condition {
        category ccategory;
        std::string id;
        std::string flag;
        /** True if the given field's intensity is greater than or equal to this **/
        int intensity = 1;
        /** True if the given trait is actived **/
        bool active = false;
        /** If the truth value of the condition should be inverted **/
        bool invert = false;

        bool is_condition_true( const Character &guy, const tripoint_bub_ms &p ) const;
        void deserialize( const JsonObject &jo );
    };

    struct message {
        translation text;
        game_message_type type = game_message_type::m_neutral;

        void deserialize( const JsonObject &jo );
    };

    struct response {
        /** The comfort data that produced this response **/
        const comfort_data *data;
        int comfort;
        /** The name of a used sleep aid, if one exists **/
        std::string sleep_aid;
        tripoint_bub_ms last_position;
        time_point last_time;

        void add_try_msgs( const Character &guy ) const;
        void add_sleep_msgs( const Character &guy ) const;
    };

    std::vector<condition> conditions;
    /** If conditions should be ORed (true) or ANDed (false) together **/
    bool conditions_or = false;
    int base_comfort = COMFORT_NEUTRAL;
    /** If the human comfort of a location should be added to base comfort **/
    bool add_human_comfort = false;
    /** If human comfort should be used instead of base comfort when better **/
    bool use_better_comfort = false;
    /** If comfort from sleep aids should be added to base comfort **/
    bool add_sleep_aids = false;
    message msg_try;
    message msg_hint;
    message msg_sleep;

    /** The comfort data of an unmutated human **/
    static const comfort_data &human();
    /** The comfort of a location as provided by its furniture/traps/terrain **/
    static int human_comfort_at( const map &here, const tripoint_bub_ms &p,
                                 const Character *who = nullptr );
    /** If there is a sleep aid at a location. The sleep aid will be stored in `result` if it exists **/
    static bool try_get_sleep_aid_at( map &here, const tripoint_bub_ms &p, item &result,
                                      const Character *who = nullptr );
    /** Deserializes an int or string to a comfort value (int) and stores it in `member` **/
    static void deserialize_comfort( const JsonObject &jo, bool was_loaded,
                                     const std::string &name, int &member );

    bool human_or_impossible() const;
    bool are_conditions_true( const Character &guy, const tripoint_bub_ms &p ) const;
    response get_comfort_at( const Character &guy, const tripoint_bub_ms &p,
                             const time_point &now ) const;
    response get_comfort_at( map &here, const tripoint_bub_ms &p,
                             const time_point &now, const Character *who = nullptr ) const;

    void deserialize( const JsonObject &jo );
    bool was_loaded = false;
};

template<> struct enum_traits<comfort_data::category> {
    static constexpr comfort_data::category last = comfort_data::category::last;
};

#endif // CATA_SRC_SLEEP_H
