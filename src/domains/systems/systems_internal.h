#pragma once
#ifndef CATA_SRC_DOMAINS_SYSTEMS_SYSTEMS_INTERNAL_H
#define CATA_SRC_DOMAINS_SYSTEMS_SYSTEMS_INTERNAL_H

#include <set> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/character/bionics.h" // IWYU pragma: export
#include "domains/character/character.h" // IWYU pragma: export
#include "domains/systems/color.h" // IWYU pragma: export
#include "domains/dialogue/dialogue_helpers.h" // IWYU pragma: export
#include "domains/systems/magic.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::internal::bionics_split
{
struct bionic_fuels {
    std::vector<vehicle *> connected_vehicles;
    std::vector<item *> connected_solar;
    std::vector<item *> connected_fuel;
    bool can_be_on = true;
};

bionic_fuels bionic_fuel_check( Character &char_self, bionic &bio, bool start );
void burn_fuel( Character &char_self, bionic &bio );
int prompt_bio_remote_choice( ccb::sim::WorldRuntime *world );
const std::vector<bionic_id> &faulty_bionics_list();
int bionic_manip_cos( const Character &char_self, float adjusted_skill, int bionic_difficulty );
} // namespace ccb::internal::bionics_split

namespace ccb::internal::magic_split
{
void blood_magic( Character *you, int cost );
std::string moves_to_string( int moves );
std::string target_to_string( spell_target data );

struct spell_display_summary {
    std::string aoe_line;
    std::string effect_prefix;
    std::string effect_text;
    nc_color effect_color = c_white;
};
spell_display_summary build_spell_display_summary( const spell &sp, const Character &pc );

struct spellbook_effect_labels {
    std::string damage_string;
    std::string aoe_string;
    bool has_damage_type = false;
};
spellbook_effect_labels build_spellbook_effect_labels( const spell_type &sp,
        const spell &fake_sp, const dialogue &d );

enum class minmax_row_type {
    DURATION,
    ENERGY,
    DEFAULT
};

struct minmax_row_strings {
    bool skip = false;
    bool draw_inc = false;
    std::string min_str;
    std::string inc_str;
    std::string max_str;
};

minmax_row_strings build_minmax_row_strings( const dialogue &d, const dbl_or_var &min_d,
        const dbl_or_var &inc_d, const dbl_or_var &max_d, minmax_row_type type,
        bool check_minmax, bool absolute, const spell_type *sp );
const std::set<int> &reserved_spell_invlets();
} // namespace ccb::internal::magic_split

#endif // CATA_SRC_DOMAINS_SYSTEMS_SYSTEMS_INTERNAL_H
