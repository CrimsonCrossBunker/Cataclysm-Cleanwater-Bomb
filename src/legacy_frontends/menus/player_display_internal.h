#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_PLAYER_DISPLAY_INTERNAL_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_PLAYER_DISPLAY_INTERNAL_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/character/addiction.h"
#include "domains/character/bionics.h"
#include "domains/character/bodygraph.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "legacy_frontends/menus/character_ui.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "domains/character/character_modifier.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "domains/systems/debug.h"
#include "domains/systems/display.h"
#include "domains/character/effect.h"
#include "domains/systems/enum_conversions.h"
#include "domains/items/flag.h"
#include "game.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "legacy_frontends/input/input_context.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/mod_manager.h"
#include "domains/character/mutation.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "sim/world/world_runtime.h"
#include "domains/game/worldfactory.h"
#include "domains/systems/options.h"
#include "domains/character/pimpl.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "legacy_frontends/sdl/sdltiles.h"
#include "domains/character/skill.h"
#include "legacy_frontends/menus/skill_ui.h"
#include "domains/systems/string_formatter.h"
#include "legacy_frontends/menus/string_input_popup.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "legacy_frontends/legacy_world_globals.h"

#include "domains/character/character_action_guard.h"
#include "core/character_fwd.h"
#include "core/item_fwd.h"

namespace ccb::legacy_frontends::menus::player_display_detail
{

inline const bionic_id bio_cqb( "bio_cqb" );

inline const json_character_flag json_flag_GENDER_FLUIDITY( "GENDER_FLUIDITY" );
inline const json_character_flag json_flag_GENDER_INVARIANCE( "GENDER_INVARIANCE" );

inline const skill_id skill_bashing( "bashing" );
inline const skill_id skill_cutting( "cutting" );
inline const skill_id skill_dodge( "dodge" );
inline const skill_id skill_melee( "melee" );
inline const skill_id skill_stabbing( "stabbing" );
inline const skill_id skill_unarmed( "unarmed" );

inline const trait_id trait_TROGLO( "TROGLO" );
inline const trait_id trait_TROGLO2( "TROGLO2" );
inline const trait_id trait_TROGLO3( "TROGLO3" );

inline const std::string title_STATS = translate_marker( "STATS" );
inline const std::string title_ENCUMB = translate_marker( "ENCUMBRANCE AND WARMTH" );
inline const std::string title_EFFECTS = translate_marker( "EFFECTS" );
inline const std::string title_SPEED = translate_marker( "SPEED" );
inline const std::string title_MOVE_COST = translate_marker( "MOVE COST" );
inline const std::string title_SKILLS = translate_marker( "SKILLS" );
inline const std::string title_BIONICS = translate_marker( "BIONICS" );
inline const std::string title_TRAITS = translate_marker( "TRAITS" );
inline const std::string title_PROFICIENCIES = translate_marker( "PROFICIENCIES" );

inline const unsigned int grid_width = 26;

enum class player_display_tab : int {
    stats,
    encumbrance,
    speed,
    skills,
    traits,
    bionics,
    effects,
    proficiencies,
    num_tabs,
};

struct bionic_grouping {
    const translation name;
    const translation description;
    const int installed_count;
};

struct speedlist_entry {
    bool is_speed;
    std::string description;
    int val;
    bool percent;
};

bool is_cqb_skill( const skill_id &id );
std::vector<std::pair<bodypart_id, bool>> list_and_combine_bps( const Character &p,
                                       const item *selected_clothing );

void draw_x_info( const catacurses::window &w_info, const std::string &description,
                  unsigned info_line );
void draw_proficiencies_tab( ui_adaptor &ui, const catacurses::window &win,
                             unsigned line, const Character &guy,
                             player_display_tab curtab, const input_context &ctxt );
void draw_proficiencies_info( const catacurses::window &w_info, unsigned line,
                              const Character &guy, unsigned info_line );
void draw_stats_tab( ui_adaptor &ui, const catacurses::window &w_stats, const Character &you,
                     unsigned line, player_display_tab curtab, const input_context &ctxt );
void draw_stats_info( const catacurses::window &w_info, const Character &you,
                      unsigned line );
void draw_encumbrance_tab( ui_adaptor &ui, const catacurses::window &w_encumb,
                           const Character &you, unsigned line,
                           player_display_tab curtab, const input_context &ctxt );
void draw_encumbrance_info( const catacurses::window &w_info, const Character &you,
                            unsigned line, unsigned info_line );
void draw_traits_tab( ui_adaptor &ui, const catacurses::window &w_traits,
                      unsigned line, player_display_tab curtab,
                      const std::vector<trait_and_var> &traitslist, const input_context &ctxt );
void draw_traits_info( const catacurses::window &w_info, const Character &you,
                       unsigned line,
                       const std::vector<trait_and_var> &traitslist, unsigned info_line );
void draw_bionics_tab( ui_adaptor &ui, const catacurses::window &w_bionics,
                       const Character &you, unsigned line,
                       player_display_tab curtab,
                       const std::vector<bionic_grouping> &bionicslist, const input_context &ctxt );
void draw_bionics_info( const catacurses::window &w_info, unsigned line,
                        const std::vector<bionic_grouping> &bionicslist, unsigned info_line );

void draw_effects_tab( ui_adaptor &ui, const catacurses::window &w_effects,
                       unsigned line, player_display_tab curtab,
                       const std::vector<std::pair<std::string, std::string>> &effect_name_and_text,
                       const input_context &ctxt );
void draw_skills_tab( ui_adaptor &ui, const catacurses::window &w_skills,
                      Character &you, unsigned int line, player_display_tab curtab,
                      std::vector<HeaderSkill> &skillslist, const input_context &ctxt );
std::vector<speedlist_entry> get_speedlist_entries( const Character &you, int &move_cost,
        const std::map<std::string, int> &speed_effects );
void draw_speed_tab( ui_adaptor &ui, const catacurses::window &w_speed,
                     unsigned line, player_display_tab curtab,
                     const Character &you,
                     const std::vector<speedlist_entry> &speedlist, int move_cost );
void draw_info_window( const catacurses::window &w_info, const Character &you,
                       unsigned line, unsigned info_line, player_display_tab curtab,
                       const std::vector<speedlist_entry> &speedlist,
                       const std::vector<trait_and_var> &traitslist,
                       const std::vector<bionic_grouping> &bionicslist,
                       const std::vector<std::pair<std::string, std::string>> &effect_name_and_text,
                       const std::vector<HeaderSkill> &skillslist );

void draw_tip( const catacurses::window &w_tip, const Character &you,
               const std::string &race, const input_context &ctxt, bool customize_character,
               int &tip_btn_highlight );
bool handle_player_display_action( Character &you, unsigned int &line,
                                   unsigned int &info_line,
                                   player_display_tab &curtab, input_context &ctxt, const ui_adaptor &ui_tip,
                                   const ui_adaptor &ui_info, const ui_adaptor &ui_stats, const ui_adaptor &ui_encumb,
                                   const ui_adaptor &ui_speed, const ui_adaptor &ui_traits, const ui_adaptor &ui_bionics,
                                   const ui_adaptor &ui_effects, const ui_adaptor &ui_skills, const ui_adaptor &ui_proficiencies,
                                   const std::vector<speedlist_entry> &speedlist,
                                   std::vector<trait_and_var> &traitslist,
                                   const std::vector<bionic_grouping> &bionicslist,
                                   const std::vector<std::pair<std::string, std::string>> &effect_name_and_text,
                                   const std::vector<HeaderSkill> &skillslist, bool customize_character,
                                   const std::vector<catacurses::window *> &windows, const catacurses::window &w_tip,
                                   int &tip_btn_selected );
std::pair<unsigned, unsigned> calculate_shared_column_win_height(
    unsigned available_height, unsigned first_win_size_y_max, unsigned second_win_size_y_max );

struct player_display_windows {
        border_helper borders;

        catacurses::window w_tip;
        ui_adaptor ui_tip;

        catacurses::window w_stats;
        catacurses::window w_stats_border;
        border_helper::border_info &border_stats;
        ui_adaptor ui_stats;

        unsigned trait_win_size_y = 0;
        unsigned bionics_win_size_y = 0;
        catacurses::window w_traits;
        catacurses::window w_traits_border;
        border_helper::border_info &border_traits;
        ui_adaptor ui_traits;

        catacurses::window w_bionics;
        catacurses::window w_bionics_border;
        border_helper::border_info &border_bionics;
        ui_adaptor ui_bionics;

        catacurses::window w_encumb;
        catacurses::window w_encumb_border;
        border_helper::border_info &border_encumb;
        ui_adaptor ui_encumb;

        unsigned effect_win_size_y = 0;
        unsigned proficiency_win_size_y = 0;
        catacurses::window w_effects;
        catacurses::window w_effects_border;
        border_helper::border_info &border_effects;
        ui_adaptor ui_effects;

        catacurses::window w_proficiencies;
        catacurses::window w_proficiencies_border;
        border_helper::border_info &border_proficiencies;
        ui_adaptor ui_proficiencies;

        unsigned int skill_win_size_y = 0;
        catacurses::window w_skills;
        catacurses::window w_skills_border;
        border_helper::border_info &border_skills;
        ui_adaptor ui_skills;

        catacurses::window w_info;
        catacurses::window w_info_border;
        border_helper::border_info &border_info;
        ui_adaptor ui_info;

        catacurses::window w_speed;
        catacurses::window w_speed_border;
        border_helper::border_info &border_speed;
        ui_adaptor ui_speed;
        ui_adaptor::screen_resize_callback_t speed_resize_cb;
        ui_adaptor::redraw_callback_t speed_redraw_cb;

        player_display_windows();

        void init_top_windows( Character &you, const std::string &race, const input_context &ctxt,
                               bool customize_character, int &tip_btn_highlight, unsigned int &line,
                               player_display_tab &curtab,
                               const std::vector<speedlist_entry> &speedlist, const int &move_cost );

        void init_shared_columns( Character &you, const input_context &ctxt,
                                  unsigned int &line, unsigned int &info_line,
                                  player_display_tab &curtab,
                                  const std::vector<trait_and_var> &traitslist,
                                  const std::vector<bionic_grouping> &bionicslist,
                                  const std::vector<std::pair<std::string, std::string>> &effect_name_and_text,
                                  std::vector<HeaderSkill> &skillslist,
                                  const std::vector<speedlist_entry> &speedlist,
                                  unsigned int trait_win_size_y_max, unsigned int bionics_win_size_y_max,
                                  unsigned int effect_win_size_y_max, unsigned int proficiency_win_size_y_max,
                                  unsigned int skill_win_size_y_max );

    private:
        void init_trait_bionic_columns( Character &you, const input_context &ctxt,
                                        unsigned int &line, player_display_tab &curtab,
                                        const std::vector<trait_and_var> &traitslist,
                                        const std::vector<bionic_grouping> &bionicslist,
                                        unsigned int trait_win_size_y_max,
                                        unsigned int bionics_win_size_y_max );

        void init_effect_prof_columns( Character &you, const input_context &ctxt,
                                       unsigned int &line, player_display_tab &curtab,
                                       const std::vector<std::pair<std::string, std::string>> &effect_name_and_text,
                                       unsigned int effect_win_size_y_max,
                                       unsigned int proficiency_win_size_y_max );

        void init_skill_and_info_windows( Character &you, const input_context &ctxt,
                                          unsigned int &line, unsigned int &info_line,
                                          player_display_tab &curtab,
                                          const std::vector<trait_and_var> &traitslist,
                                          const std::vector<bionic_grouping> &bionicslist,
                                          const std::vector<std::pair<std::string, std::string>> &effect_name_and_text,
                                          std::vector<HeaderSkill> &skillslist,
                                          const std::vector<speedlist_entry> &speedlist,
                                          unsigned int skill_win_size_y_max );
};

} // namespace ccb::legacy_frontends::menus::player_display_detail

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_PLAYER_DISPLAY_INTERNAL_H
