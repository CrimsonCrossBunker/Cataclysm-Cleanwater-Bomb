#pragma once
#ifndef CATA_SRC_EVENT_HDR_CLASS_H
#define CATA_SRC_EVENT_HDR_CLASS_H

#include <array>
#include <cstddef>
#include <map>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_variant.h"
#include "domains/systems/event.h"

namespace cata
{

namespace event_detail
{

template<>
struct event_spec<event_type::angers_amigara_horrors> : event_spec_empty {};

template<>
struct event_spec<event_type::avatar_enters_omt> {
    static constexpr std::array<event_field, 2> fields = {{
            { "pos", cata_variant_type::tripoint },
            { "oter_id", cata_variant_type::oter_id },
        }
    };
};

template<>
struct event_spec<event_type::avatar_moves> {
    static constexpr std::array<event_field, 5> fields = {{
            { "mount", cata_variant_type::mtype_id },
            { "terrain", cata_variant_type::ter_id },
            { "movement_mode", cata_variant_type::move_mode_id },
            { "underwater", cata_variant_type::bool_ },
            { "z", cata_variant_type::int_ },
        }
    };
};

template<>
struct event_spec<event_type::avatar_dies> : event_spec_empty {};

template<>
struct event_spec<event_type::awakes_dark_wyrms> : event_spec_empty {};

template<>
struct event_spec<event_type::camp_taken_over> {
    static constexpr std::array<event_field, 4> fields = {{
            { "old_owner", cata_variant_type::faction_id },
            { "new_owner", cata_variant_type::faction_id },
            { "camp_name", cata_variant_type::string },
            { "was_violent", cata_variant_type::bool_ },
        }
    };
};

template<>
struct event_spec<event_type::causes_resonance_cascade> : event_spec_empty {};

template<>
struct event_spec<event_type::monster_takes_damage> {
    static constexpr std::array<event_field, 2> fields = { {
            { "damage", cata_variant_type::int_ },
            { "dies", cata_variant_type::bool_ },
        }
    };
};

template<>
struct event_spec<event_type::destroys_triffid_grove> : event_spec_empty {};

template<>
struct event_spec<event_type::digs_into_lava> : event_spec_empty {};

template<>
struct event_spec<event_type::disarms_nuke> : event_spec_empty {};

template<>
struct event_spec<event_type::eats_sewage> : event_spec_empty {};

template<>
struct event_spec<event_type::fuel_tank_explodes> {
    static constexpr std::array<event_field, 1> fields = {{
            { "vehicle_name", cata_variant_type::string },
        }
    };
};

template<>
struct event_spec<event_type::game_load> {
    static constexpr std::array<event_field, 1> fields = {{
            { "cdda_version", cata_variant_type::string },
        }
    };
};

template<>
struct event_spec<event_type::game_begin> {
    static constexpr std::array<event_field, 1> fields = { {
            { "cdda_version", cata_variant_type::string },
        }
    };
};

template<>
struct event_spec<event_type::game_over> {
    static constexpr std::array<event_field, 1> fields = {{
            { "total_time_played", cata_variant_type::chrono_seconds },
        }
    };
};

template<>
struct event_spec<event_type::game_save> {
    static constexpr std::array<event_field, 2> fields = {{
            { "time_since_load", cata_variant_type::chrono_seconds },
            { "total_time_played", cata_variant_type::chrono_seconds },
        }
    };
};

template<>
struct event_spec<event_type::game_start> {
    static constexpr std::array<event_field, 1> fields = {{
            { "game_version", cata_variant_type::string },
        }
    };
};

template<>
struct event_spec<event_type::opens_portal> : event_spec_empty {};

template<>
struct event_spec<event_type::opens_temple> : event_spec_empty {};

template<>
struct event_spec<event_type::phase_move> {
    static constexpr std::array<event_field, 2> fields = {{
            { "distance_traveled", cata_variant_type::int_ },
            { "is_bionic", cata_variant_type::bool_ },
        }
    };
};

template<>
struct event_spec<event_type::releases_subspace_specimens> : event_spec_empty {};

template<>
struct event_spec<event_type::player_fails_conduct> {
    static constexpr std::array<event_field, 2> fields = {{
            { "conduct", cata_variant_type::achievement_id },
            { "achievements_enabled", cata_variant_type::bool_ },
        }
    };
};

template<>
struct event_spec<event_type::player_gets_achievement> {
    static constexpr std::array<event_field, 2> fields = {{
            { "achievement", cata_variant_type::achievement_id },
            { "achievements_enabled", cata_variant_type::bool_ },
        }
    };
};

template<>
struct event_spec<event_type::seals_hazardous_material_sarcophagus> : event_spec_empty {};

template<>
struct event_spec<event_type::terminates_subspace_specimens> : event_spec_empty {};

template<>
struct event_spec<event_type::uses_debug_menu> {
    static constexpr std::array<event_field, 1> fields = {{
            { "debug_menu_option", cata_variant_type::debug_menu_index },
        }
    };
};

template<>
struct event_spec<event_type::u_var_changed> {
    static constexpr std::array<event_field, 2> fields = { {
            { "var", cata_variant_type::string },
            { "value", cata_variant_type::string },
        }
    };
};

template<>
struct event_spec<event_type::vehicle_moves> {
    static constexpr std::array<event_field, 11> fields = {{
            { "avatar_on_board", cata_variant_type::bool_ },
            { "avatar_is_driving", cata_variant_type::bool_ }, // non-remote-control
            { "avatar_remote_control", cata_variant_type::bool_ },
            { "is_flying_aircraft", cata_variant_type::bool_ }, // actual viable aircraft
            { "is_floating_watercraft", cata_variant_type::bool_ }, // actual viable boat
            { "is_on_rails", cata_variant_type::bool_ }, // railway vehicle on rails
            { "is_falling", cata_variant_type::bool_ }, // not an aircraft, just getting air time
            { "is_sinking", cata_variant_type::bool_ }, // sinking in water
            { "is_skidding", cata_variant_type::bool_ },
            { "velocity", cata_variant_type::int_ }, // vehicle current velocity, mph * 100
            { "z", cata_variant_type::int_ },
        }
    };
};

template<event_type Type, typename IndexSequence>
struct make_event_helper;

} // namespace event_detail

class event
{
    public:
        using data_type = std::map<std::string, cata_variant>;

        event( event_type type, time_point time, data_type &&data )
            : type_( type )
            , time_( time )
            , data_( std::move( data ) )
        {}
        event() : type_( event_type::num_event_types ) {}

        // Call this to construct an event in a type-safe manner.  It will
        // verify that the types you pass match the expected types for the
        // event_type you pass as a template parameter.
        template<event_type Type, typename... Args>
        static event make_at( time_point when, Args &&... args ) {
            using Spec = event_detail::event_spec<Type>;
            // Using is_empty mostly just to verify that the type is defined at
            // all, but it so happens that it ought to be empty too.
            static_assert( std::is_empty_v<Spec>,
                           "spec for this event type must be defined and empty" );
            static_assert( sizeof...( Args ) == Spec::fields.size(),
                           "wrong number of arguments for event type" );

            return event_detail::make_event_helper <
                   Type, std::make_index_sequence<sizeof...( Args )>
                   > ()( when, std::forward<Args>( args )... );
        }

        // Timestamp-less construction (turn_zero); prefer make_at with an explicit clock reading.
        template<event_type Type, typename... Args>
        static event make( Args &&... args ) {
            return make_at<Type>( calendar::turn_zero, std::forward<Args>( args )... );
        }

        // Call this to construct an event from a runtime-defined type and string arguments.
        // All arguments will be converted to the respective types with the same index in the event spec
        static event make_dyn( event_type type, std::vector<std::string> &args, time_point now );

        using fields_type = std::unordered_map<std::string, cata_variant_type>;
        static fields_type get_fields( event_type );

        event_type type() const {
            return type_;
        }
        time_point time() const {
            return time_;
        }

        cata_variant get_variant( const std::string &key ) const;
        cata_variant get_variant_or_void( const std::string &key ) const;

        template<cata_variant_type Type>
        auto get( const std::string &key ) const {
            return get_variant( key ).get<Type>();
        }

        template<typename T>
        auto get( const std::string &key ) const {
            return get_variant( key ).get<T>();
        }

        const data_type &data() const {
            return data_;
        }
    private:
        event_type type_;
        time_point time_;
        data_type data_;
};

namespace event_detail
{

template<event_type Type, size_t... I>
struct make_event_helper<Type, std::index_sequence<I...>> {
    using Spec = event_spec<Type>;

    template<typename... Args>
    event operator()( time_point time, Args &&... args ) {
        return event(
                   Type,
                   time,
        std::map<std::string, cata_variant> { {
                Spec::fields[I].first,
                cata_variant::make<Spec::fields[I].second>( args )
            } ...
        } );
    }
};

template<>
struct event_spec<event_type::evolves_mutation> {
    static constexpr std::array<event_field, 3> fields = {{
            { "character", cata_variant_type::character_id },
            { "from_trait", cata_variant_type::trait_id },
            { "to_trait", cata_variant_type::trait_id },
        }
    };
};
template<> struct event_spec<event_type::exhumes_grave> : event_spec_character {};
template<>
struct event_spec<event_type::fails_to_install_cbm> {
    static constexpr std::array<event_field, 2> fields = {{
            { "character", cata_variant_type::character_id },
            { "bionic", cata_variant_type::bionic_id },
        }
    };
};
template<>
struct event_spec<event_type::fails_to_remove_cbm> {
    static constexpr std::array<event_field, 2> fields = {{
            { "character", cata_variant_type::character_id },
            { "bionic", cata_variant_type::bionic_id },
        }
    };
};
template<> struct event_spec<event_type::falls_asleep_from_exhaustion> : event_spec_character {};
template<>
struct event_spec<event_type::gains_addiction> {
    static constexpr std::array<event_field, 2> fields = {{
            { "character", cata_variant_type::character_id },
            { "add_type", cata_variant_type::addiction_id },
        }
    };
};
template<>
struct event_spec<event_type::gains_mutation> {
    static constexpr std::array<event_field, 2> fields = {{
            { "character", cata_variant_type::character_id },
            { "trait", cata_variant_type::trait_id },
        }
    };
};
template<>
struct event_spec<event_type::gains_proficiency> {
    static constexpr std::array<event_field, 2> fields = {{
            { "character", cata_variant_type::character_id },
            { "proficiency", cata_variant_type::proficiency_id },
        }
    };
};
template<>
struct event_spec<event_type::gains_skill_level> {
    static constexpr std::array<event_field, 3> fields = {{
            { "character", cata_variant_type::character_id },
            { "skill", cata_variant_type::skill_id },
            { "new_level", cata_variant_type::int_ },
        }
    };
};
template<>
struct event_spec<event_type::game_avatar_death> {
    static constexpr std::array<event_field, 4> fields = {{
            { "avatar_id", cata_variant_type::character_id },
            { "avatar_name", cata_variant_type::string },
            { "is_suicide", cata_variant_type::bool_ },
            { "last_words", cata_variant_type::string },
        }
    };
};
template<>
struct event_spec<event_type::game_avatar_new> {
    static constexpr std::array<event_field, 5> fields = {{
            { "is_new_game", cata_variant_type::bool_ },
            { "is_debug", cata_variant_type::bool_ },
            { "avatar_id", cata_variant_type::character_id },
            { "avatar_name", cata_variant_type::string },
            { "avatar_custom_profession", cata_variant_type::string },
        }
    };
};
template<>
struct event_spec<event_type::installs_cbm> {
    static constexpr std::array<event_field, 2> fields = {{
            { "character", cata_variant_type::character_id },
            { "bionic", cata_variant_type::bionic_id },
        }
    };
};
template<>
struct event_spec<event_type::installs_faulty_cbm> {
    static constexpr std::array<event_field, 2> fields = {{
            { "character", cata_variant_type::character_id },
            { "bionic", cata_variant_type::bionic_id },
        }
    };
};
template<>
struct event_spec<event_type::learns_martial_art> {
    static constexpr std::array<event_field, 2> fields = {{
            { "character", cata_variant_type::character_id },
            { "martial_art", cata_variant_type::matype_id },
        }
    };
};
template<>
struct event_spec<event_type::loses_addiction> {
    static constexpr std::array<event_field, 2> fields = {{
            { "character", cata_variant_type::character_id },
            { "add_type", cata_variant_type::addiction_id },
        }
    };
};
template<>
struct event_spec<event_type::loses_mutation> {
    static constexpr std::array<event_field, 2> fields = { {
            { "character", cata_variant_type::character_id },
            { "trait", cata_variant_type::trait_id },
        }
    };
};
template<>
struct event_spec<event_type::npc_becomes_hostile> {
    static constexpr std::array<event_field, 2> fields = {{
            { "npc", cata_variant_type::character_id },
            { "npc_name", cata_variant_type::string },
        }
    };
};
template<> struct event_spec<event_type::opens_spellbook> : event_spec_character {};
template<>
struct event_spec<event_type::player_levels_spell> {
    static constexpr std::array<event_field, 4> fields = {{
            { "character", cata_variant_type::character_id },
            { "spell", cata_variant_type::spell_id },
            { "new_level", cata_variant_type::int_ },
            { "school", cata_variant_type::trait_id },
        }
    };
};
template<> struct event_spec<event_type::reads_book> : event_spec_character_item {};
template<>
struct event_spec<event_type::removes_cbm> {
    static constexpr std::array<event_field, 2> fields = {{
            { "character", cata_variant_type::character_id },
            { "bionic", cata_variant_type::bionic_id },
        }
    };
};
template<>
struct event_spec<event_type::spellcasting_finish> {
    static constexpr std::array<event_field, 8> fields = { {
            { "character", cata_variant_type::character_id },
            { "success", cata_variant_type::bool_ },
            { "spell", cata_variant_type::spell_id },
            { "school", cata_variant_type::trait_id },
            { "difficulty", cata_variant_type::int_},
            { "cost", cata_variant_type::int_},
            { "cast_time", cata_variant_type::int_},
            { "damage", cata_variant_type::int_}
        }
    };
};
template<>
struct event_spec<event_type::telefrags_creature> {
    static constexpr std::array<event_field, 2> fields = {{
            { "character", cata_variant_type::character_id },
            { "victim_name", cata_variant_type::string },
        }
    };
};
template<> struct event_spec<event_type::teleglow_teleports> : event_spec_character {};
template<>
struct event_spec<event_type::teleports_into_wall> {
    static constexpr std::array<event_field, 2> fields = {{
            { "character", cata_variant_type::character_id },
            { "obstacle_name", cata_variant_type::string },
        }
    };
};
template<> struct event_spec<event_type::throws_up> : event_spec_character {};
template<> struct event_spec<event_type::triggers_alarm> : event_spec_character {};

} // namespace event_detail

} // namespace cata

#endif // CATA_SRC_EVENT_HDR_CLASS_H
