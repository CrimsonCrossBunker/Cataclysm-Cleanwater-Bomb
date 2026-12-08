#pragma once
#ifndef CATA_SRC_EVENT_H
#define CATA_SRC_EVENT_H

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

template <typename E> struct enum_traits;

// An event is something to be passed via the event_bus to subscribers
// interested in being notified about events.
//
// Each event is of a specific type, taken from the event_type enum.

enum class event_type : int {
    activates_artifact,
    activates_mininuke,
    administers_mutagen,
    angers_amigara_horrors,
    avatar_enters_omt,
    avatar_moves,
    avatar_dies,
    awakes_dark_wyrms,
    becomes_wanted,
    broken_bone,
    broken_bone_mends,
    buries_corpse,
    camp_taken_over,
    causes_resonance_cascade,
    // Eating is always consuming, but consuming also covers medication and
    // fueling bionics
    character_casts_spell,
    character_consumes_item,
    character_dies,
    character_eats_item,
    character_finished_activity,
    character_forgets_spell,
    character_gains_effect,
    character_gets_headshot,
    character_heals_damage,
    character_kills_character,
    character_kills_monster,
    character_learns_spell,
    character_loses_effect,
    character_melee_attacks_character,
    character_melee_attacks_monster,
    character_radioactively_mutates,
    character_ranged_attacks_character,
    character_ranged_attacks_monster,
    character_smashes_tile,
    character_starts_activity,
    character_takes_damage,
    monster_takes_damage,
    character_triggers_trap,
    character_attempt_to_fall_asleep,
    character_falls_asleep,
    character_wakes_up,
    character_wields_item,
    character_wears_item,
    character_takeoff_item,
    character_armor_destroyed,
    character_fertilizes_plant,
    character_harvests_plant,
    character_plants_seed,
    character_waters_plant,
    consumes_marloss_item,
    crosses_marloss_threshold,
    crosses_mutation_threshold,
    crosses_mycus_threshold,
    cuts_tree,
    dermatik_eggs_hatch,
    dermatik_eggs_injected,
    destroys_triffid_grove,
    dies_from_asthma_attack,
    dies_from_drug_overdose,
    dies_from_bleeding,
    dies_from_hypovolemia,
    dies_from_redcells_loss,
    dies_of_infection,
    dies_of_starvation,
    dies_of_thirst,
    digs_into_lava,
    dimension_travel,
    disarms_nuke,
    eats_sewage,
    evolves_mutation,
    exhumes_grave,
    fails_to_install_cbm,
    fails_to_remove_cbm,
    falls_asleep_from_exhaustion,
    fuel_tank_explodes,
    gains_addiction,
    gains_mutation,
    gains_proficiency,
    gains_skill_level,
    game_avatar_death,
    game_avatar_new,
    game_load,
    game_begin,
    game_over,
    game_save,
    game_start,
    installs_cbm,
    installs_faulty_cbm,
    learns_martial_art,
    loses_addiction,
    loses_mutation,
    npc_becomes_hostile,
    opens_portal,
    opens_spellbook,
    opens_temple,
    phase_move,
    player_fails_conduct,
    player_gets_achievement,
    player_levels_spell,
    reads_book,
    releases_subspace_specimens,
    removes_cbm,
    seals_hazardous_material_sarcophagus,
    spellcasting_finish,
    telefrags_creature,
    teleglow_teleports,
    teleports_into_wall,
    terminates_subspace_specimens,
    throws_up,
    triggers_alarm,
    uses_debug_menu,
    u_var_changed,
    vehicle_moves,
    character_butchered_corpse,
    character_effect_intensity_changed,
    num_event_types // last
};

template<>
struct enum_traits<event_type> {
    static constexpr event_type last = event_type::num_event_types;
};
namespace io
{
template<>
std::string enum_to_string<event_type>( event_type data );
} // namespace io
namespace std
{
template<>
struct hash<event_type> {
    size_t operator()( const event_type v ) const noexcept {
        return static_cast<size_t>( v );
    }
};
} // namespace std
namespace cata
{
namespace event_detail
{
// An event has various data stored in a map keyed by strings.  The specific
// keys and corresponding data types are specified in a specialization of
// event_spec.
using event_field = std::pair<const char *, cata_variant_type>;
template<event_type Type>
struct event_spec;
struct event_spec_empty {
    static constexpr std::array<event_field, 0> fields = {};
};
struct event_spec_character {
    static constexpr std::array<event_field, 1> fields = {{
            { "character", cata_variant_type::character_id },
        }
    };
};
struct event_spec_character_item {
    static constexpr std::array<event_field, 2> fields = {{
            { "character", cata_variant_type::character_id },
            { "itype", cata_variant_type::itype_id },
        }
    };
};
// NOTE: Events are saved to the character file for later memorializing them. It's currently unsafe to ever remove any of these.
// Removal will cause any save file with one of the saved events to be unable to load.
// FIXME.
static_assert( static_cast<int>( event_type::num_event_types ) == 114,
               "This static_assert is to remind you to add a specialization for your new "
               "event_type below" );
template<>
struct event_spec<event_type::activates_artifact> {
    static constexpr std::array<event_field, 2> fields = {{
            { "character", cata_variant_type::character_id },
            { "item_name", cata_variant_type::string },
        }
    };
};
template<> struct event_spec<event_type::activates_mininuke> : event_spec_character {};
template<>
struct event_spec<event_type::administers_mutagen> {
    static constexpr std::array<event_field, 2> fields = {{
            { "character", cata_variant_type::character_id },
            { "technique", cata_variant_type::mutagen_technique },
        }
    };
};
template<> struct event_spec<event_type::becomes_wanted> : event_spec_character {};
template<>
struct event_spec<event_type::broken_bone> {
    static constexpr std::array<event_field, 2> fields = {{
            { "character", cata_variant_type::character_id },
            { "part", cata_variant_type::body_part },
        }
    };
};
template<>
struct event_spec<event_type::broken_bone_mends> {
    static constexpr std::array<event_field, 2> fields = {{
            { "character", cata_variant_type::character_id },
            { "part", cata_variant_type::body_part },
        }
    };
};
template<>
struct event_spec<event_type::buries_corpse> {
    static constexpr std::array<event_field, 3> fields = {{
            { "character", cata_variant_type::character_id },
            { "corpse_type", cata_variant_type::mtype_id },
            { "corpse_name", cata_variant_type::string },
        }
    };
};
template<> struct event_spec<event_type::character_consumes_item> : event_spec_character_item {};
template<> struct event_spec<event_type::character_eats_item> : event_spec_character_item {};
template<>
struct event_spec<event_type::character_casts_spell> {
    static constexpr std::array<event_field, 7> fields = { {
            { "character", cata_variant_type::character_id },
            { "spell", cata_variant_type::spell_id },
            { "school", cata_variant_type::trait_id },
            { "difficulty", cata_variant_type::int_},
            { "cost", cata_variant_type::int_},
            { "cast_time", cata_variant_type::int_},
            { "damage", cata_variant_type::int_}
        }
    };
};
template<> struct event_spec<event_type::character_dies> : event_spec_character {};
template<>
struct event_spec<event_type::character_finished_activity> {
    static constexpr std::array<event_field, 3> fields = { {
            { "character", cata_variant_type::character_id },
            { "activity", cata_variant_type::activity_id },
            { "canceled", cata_variant_type::bool_ }
        }
    };
};
template<>
struct event_spec<event_type::character_forgets_spell> {
    static constexpr std::array<event_field, 2> fields = { {
            { "character", cata_variant_type::character_id },
            { "spell", cata_variant_type::spell_id }
        }
    };
};
template<>
struct event_spec<event_type::character_gains_effect> {
    static constexpr std::array<event_field, 4> fields = {{
            { "character", cata_variant_type::character_id },
            { "bodypart", cata_variant_type::body_part},
            { "effect", cata_variant_type::efftype_id },
            { "intensity", cata_variant_type::int_ }
        }
    };
};
template<>
struct event_spec<event_type::character_effect_intensity_changed> {
    static constexpr std::array<event_field, 4> fields = {{
            { "character", cata_variant_type::character_id },
            { "bodypart", cata_variant_type::body_part },
            { "effect", cata_variant_type::efftype_id },
            { "intensity", cata_variant_type::int_ }
        }
    };
};
template<> struct event_spec<event_type::character_gets_headshot> : event_spec_character {};
template<>
struct event_spec<event_type::character_heals_damage> {
    static constexpr std::array<event_field, 2> fields = {{
            { "character", cata_variant_type::character_id },
            { "damage", cata_variant_type::int_ },
        }
    };
};
template<>
struct event_spec<event_type::character_kills_monster> {
    static constexpr std::array<event_field, 3> fields = {{
            { "killer", cata_variant_type::character_id },
            { "victim_type", cata_variant_type::mtype_id },
            { "exp", cata_variant_type::int_},
        }
    };
};
template<>
struct event_spec<event_type::character_kills_character> {
    static constexpr std::array<event_field, 4> fields = {{
            { "killer", cata_variant_type::character_id },
            { "victim", cata_variant_type::character_id },
            { "victim_name", cata_variant_type::string },
            { "victim_class", cata_variant_type::string },
        }
    };
};
template<>
struct event_spec<event_type::character_learns_spell> {
    static constexpr std::array<event_field, 2> fields = { {
            { "character", cata_variant_type::character_id },
            { "spell", cata_variant_type::spell_id }
        }
    };
};
template<>
struct event_spec<event_type::character_loses_effect> {
    static constexpr std::array<event_field, 3> fields = {{
            { "character", cata_variant_type::character_id },
            { "bodypart", cata_variant_type::body_part},
            { "effect", cata_variant_type::efftype_id },
        }
    };
};
template<>
struct event_spec<event_type::character_melee_attacks_character> {
    static constexpr std::array<event_field, 5> fields = {{
            { "attacker", cata_variant_type::character_id },
            { "weapon", cata_variant_type::itype_id },
            { "hits", cata_variant_type::bool_ },
            { "victim", cata_variant_type::character_id },
            { "victim_name", cata_variant_type::string },
        }
    };
};
template<>
struct event_spec<event_type::character_melee_attacks_monster> {
    static constexpr std::array<event_field, 4> fields = {{
            { "attacker", cata_variant_type::character_id },
            { "weapon", cata_variant_type::itype_id },
            { "hits", cata_variant_type::bool_ },
            { "victim_type", cata_variant_type::mtype_id },
        }
    };
};
template<> struct event_spec<event_type::character_radioactively_mutates> : event_spec_character {};
template<>
struct event_spec<event_type::character_ranged_attacks_character> {
    static constexpr std::array<event_field, 6> fields = {{
            { "attacker", cata_variant_type::character_id },
            { "weapon", cata_variant_type::itype_id },
            { "ammo", cata_variant_type::itype_id },
            { "is_throw", cata_variant_type::bool_ },
            { "victim", cata_variant_type::character_id },
            { "victim_name", cata_variant_type::string },
        }
    };
};
template<>
struct event_spec<event_type::character_ranged_attacks_monster> {
    static constexpr std::array<event_field, 5> fields = {{
            { "attacker", cata_variant_type::character_id },
            { "weapon", cata_variant_type::itype_id },
            { "ammo", cata_variant_type::itype_id },
            { "is_throw", cata_variant_type::bool_ },
            { "victim_type", cata_variant_type::mtype_id },
        }
    };
};
template<>
struct event_spec<event_type::character_smashes_tile> {
    static constexpr std::array<event_field, 3> fields = {{
            { "character", cata_variant_type::character_id },
            { "terrain", cata_variant_type::ter_str_id },
            { "furniture", cata_variant_type::furn_str_id },
        }
    };
};
template<>
struct event_spec<event_type::character_starts_activity> {
    static constexpr std::array<event_field, 3> fields = { {
            { "character", cata_variant_type::character_id },
            { "activity", cata_variant_type::activity_id },
            { "resume", cata_variant_type::bool_ }
        }
    };
};
template<>
struct event_spec<event_type::character_takes_damage> {
    static constexpr std::array<event_field, 4> fields = {{
            { "character", cata_variant_type::character_id },
            { "damage", cata_variant_type::int_ },
            { "bodypart", cata_variant_type::body_part },
            { "pain", cata_variant_type::int_ }
        }
    };
};
template<>
struct event_spec<event_type::character_triggers_trap> {
    static constexpr std::array<event_field, 2> fields = {{
            { "character", cata_variant_type::character_id },
            { "trap", cata_variant_type::trap_str_id },
        }
    };
};
template<> struct event_spec<event_type::character_wakes_up> : event_spec_character {};
template<>
struct event_spec<event_type::character_falls_asleep> {
    static constexpr std::array<event_field, 2> fields = {{
            { "character", cata_variant_type::character_id },
            { "duration", cata_variant_type::int_ },
        }
    };
};
template<> struct event_spec<event_type::character_attempt_to_fall_asleep> : event_spec_character {};
template<>
struct event_spec<event_type::character_butchered_corpse> {
    static constexpr std::array<event_field, 3> fields = { {
            { "character", cata_variant_type::character_id },
            { "monster_id", cata_variant_type::mtype_id },
            { "butcher_type", cata_variant_type::string },
        }
    };
};
template<> struct event_spec<event_type::character_wears_item> : event_spec_character_item {};
template<> struct event_spec<event_type::character_takeoff_item> : event_spec_character_item {};
template<> struct event_spec<event_type::character_armor_destroyed> : event_spec_character_item {};
template<>
struct event_spec<event_type::character_fertilizes_plant> {
    static constexpr std::array<event_field, 6> fields = { {
            { "character", cata_variant_type::character_id },
            { "pos", cata_variant_type::tripoint },
            { "seed_id", cata_variant_type::itype_id },
            { "furniture_id", cata_variant_type::furn_str_id },
            { "fertilizer_id", cata_variant_type::itype_id },
            { "reduction_turns", cata_variant_type::int_ },
        }
    };
};
template<>
struct event_spec<event_type::character_harvests_plant> {
    static constexpr std::array<event_field, 6> fields = { {
            { "character", cata_variant_type::character_id },
            { "pos", cata_variant_type::tripoint },
            { "seed_id", cata_variant_type::itype_id },
            { "furniture_id", cata_variant_type::furn_str_id },
            { "plant_count", cata_variant_type::int_ },
            { "seed_count", cata_variant_type::int_ },
        }
    };
};
template<>
struct event_spec<event_type::character_plants_seed> {
    static constexpr std::array<event_field, 4> fields = { {
            { "character", cata_variant_type::character_id },
            { "pos", cata_variant_type::tripoint },
            { "seed_id", cata_variant_type::itype_id },
            { "furniture_id", cata_variant_type::furn_str_id },
        }
    };
};
template<>
struct event_spec<event_type::character_waters_plant> {
    static constexpr std::array<event_field, 5> fields = { {
            { "character", cata_variant_type::character_id },
            { "pos", cata_variant_type::tripoint },
            { "seed_id", cata_variant_type::itype_id },
            { "furniture_id", cata_variant_type::furn_str_id },
            { "water_added", cata_variant_type::int_ },
        }
    };
};
template<> struct event_spec<event_type::character_wields_item> : event_spec_character_item {};
template<> struct event_spec<event_type::consumes_marloss_item> : event_spec_character_item {};
template<> struct event_spec<event_type::crosses_marloss_threshold> : event_spec_character {};
template<>
struct event_spec<event_type::crosses_mutation_threshold> {
    static constexpr std::array<event_field, 2> fields = {{
            { "character", cata_variant_type::character_id },
            { "category", cata_variant_type::mutation_category_id },
        }
    };
};
template<> struct event_spec<event_type::crosses_mycus_threshold> : event_spec_character {};
template<> struct event_spec<event_type::cuts_tree> : event_spec_character {};
template<> struct event_spec<event_type::dermatik_eggs_hatch> : event_spec_character {};
template<> struct event_spec<event_type::dermatik_eggs_injected> : event_spec_character {};
template<> struct event_spec<event_type::dies_from_asthma_attack> : event_spec_character {};
template<>
struct event_spec<event_type::dies_from_drug_overdose> {
    static constexpr std::array<event_field, 2> fields = {{
            { "character", cata_variant_type::character_id },
            { "effect", cata_variant_type::efftype_id },
        }
    };
};
template<> struct event_spec<event_type::dies_from_bleeding> : event_spec_character {};
template<> struct event_spec<event_type::dies_from_hypovolemia> : event_spec_character {};
template<> struct event_spec<event_type::dies_from_redcells_loss> : event_spec_character {};
template<> struct event_spec<event_type::dies_of_infection> : event_spec_character {};
template<> struct event_spec<event_type::dies_of_starvation> : event_spec_character {};
template<> struct event_spec<event_type::dies_of_thirst> : event_spec_character {};
template<>
struct event_spec<event_type::dimension_travel> {
    static constexpr std::array<event_field, 3> fields = {{
            { "character", cata_variant_type::character_id },
            { "from_dimension", cata_variant_type::dimension_id },
            { "to_dimension", cata_variant_type::dimension_id },
        }
    };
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

#include "domains/systems/event_hdr_class.h" // IWYU pragma: export

#endif // CATA_SRC_EVENT_H
