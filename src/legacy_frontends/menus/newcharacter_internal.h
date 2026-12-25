#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_NEWCHARACTER_INTERNAL_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_NEWCHARACTER_INTERNAL_H

#include "avatar.h" // IWYU pragma: associated
#include "legacy_frontends/menus/overmap_sidebar_ui.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <initializer_list>
#include <iosfwd>
#include <iterator>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/achievement.h"
#if defined(__ANDROID__)
    #include "legacy_frontends/imgui/adaptive_character_creator.h"
    #include "legacy_frontends/imgui/adaptive_imgui_dialog.h"
    #include "core/android_ui_mode.h"
    #include "domains/systems/try_parse_integer.h"
#endif
#include "domains/character/addiction.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "legacy_frontends/menus/calendar_ui.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "legacy_frontends/imgui/character_creator_ui.h"
#include "domains/character/character_martial_arts.h"
#include "domains/worldgen/city.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/enums.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "imgui/imgui.h"
#include "legacy_frontends/input/input_context.h"
#include "domains/systems/input_enums.h"
#include "legacy_frontends/menus/input_popup.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_location.h"
#include "domains/systems/json.h"
#include "domains/systems/loading_ui.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/mapsharing.h"
#include "domains/character/martial_style_selection.h"
#include "domains/character/martialarts.h"
#include "domains/missions/mission.h"
#include "domains/systems/mod_manager.h"
#include "domains/character/mutation.h"
#include "domains/worldgen/north_america.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/path_info.h"
#include "domains/character/pimpl.h"
#include "domains/character/player_difficulty.h"
#include "domains/map/point.h"
#include "domains/systems/profession.h"
#include "domains/systems/profession_group.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/scenario.h"
#include "domains/character/skill.h"
#include "domains/worldgen/start_location.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/text_snippets.h"
#include "domains/character/trait_group.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/vehicles/veh_type.h"
#include "domains/game/worldfactory.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"

#if defined(TILES)
    #include <sstream>

    #include "domains/systems/cached_options.h"
    #include "domains/systems/cata_scope_helpers.h"
    #include "legacy_frontends/sdl/cata_tiles.h"
    #include "legacy_frontends/sdl/sdltiles.h"
#endif

#define COL_STAT_BONUS      c_light_green
#define COL_STAT_NEUTRAL    c_white
#define COL_STAT_PENALTY    c_light_red
#define COL_HEADER          c_white
#define COL_NOTE_MINOR      c_light_gray
#define COL_SELECTED        c_green
#define COL_NOT_SELECTED    c_light_gray

namespace ccb::legacy_frontends::menus::newcharacter_detail
{

inline const std::string flag_CHALLENGE( "CHALLENGE" );
inline const std::string flag_CITY_START( "CITY_START" );
inline const std::string flag_SECRET( "SECRET" );
inline const std::string flag_SKIP_DEFAULT_BACKGROUND( "SKIP_DEFAULT_BACKGROUND" );

inline const flag_id json_flag_WET( "WET" );
inline const flag_id json_flag_auto_wield( "auto_wield" );
inline const flag_id json_flag_no_auto_equip( "no_auto_equip" );
inline const json_character_flag json_flag_BIONIC_TOGGLED( "BIONIC_TOGGLED" );
inline const matype_id style_none( "style_none" );
inline const trait_group::Trait_group_tag
Trait_group_NPC_starting_traits( "NPC_starting_traits" );
inline const trait_id trait_SMELLY( "SMELLY" );
inline const trait_id trait_WEAKSCENT( "WEAKSCENT" );
inline const trait_id trait_XS( "XS" );
inline const trait_id trait_XXXL( "XXXL" );

inline constexpr int RANDOM_START_LOC_ENTRY = INT_MIN;

extern character_creator_uistate cc_uistate;
extern bool outfit;

void draw_colored_text_wrap( const std::string &original_text, nc_color color );
bool cities_enabled();
void draw_spacer();
void set_detail_scroll();
struct character_preview_state {
    bool male = true;
    bool outfit_gender = true;
    profession_id prof;
    std::vector<std::pair<trait_id, std::string>> mutations;
};

character_preview_state resolve_character_preview_state(
    const avatar &u, const character_creator_uistate &state, bool outfit_gender );
std::string character_preview_signature(
    const character_preview_state &spec, int scale, std::string_view tileset );
void populate_preview_avatar( const character_preview_state &spec, avatar &dst );
void sync_outfit_from_world( const avatar &u );
void set_chargen_outfit_gender( avatar &u, bool male );

#if defined(TILES)
    SDL_Texture *character_preview_texture( const avatar &u, int &out_w, int &out_h );
    void draw_character_preview_cell( const avatar &u, const ImVec2 &available = ImVec2() );
    bool character_preview_active();
#endif
int preview_extra_columns();
int list_detail_columns();
void setup_list_detail_ui( const std::string &header = std::string(), float uilist_width = 0.33f );
std::string get_character_stat_name( int selected_stat_index );
std::string get_skill_entry_text( skill_id selected_skill, const avatar &u );
uilist_entry get_uilist_entry( const std::string &name );
void append_screen_reader_active( std::string &entry_text );
void set_stat_base( avatar &u, character_stat stat, int amt );
std::string point_pool_name( pool_type pool );
std::string point_pool_description( pool_type pool );
std::string colored_balance( int value );
std::string point_pool_status_text( const Character &u, pool_type pool );
std::pair<int, int> selected_trait_points( const Character &u );
std::optional<std::string> query_for_template_name();
void reset_scenario( avatar &u, const scenario *scen );
void show_ma_details_ui( const matype_id &style_selected );
void set_uilist_selected( std::shared_ptr<uilist> &menu, int idx );
void draw_point_change( int change );
int choose_location( const avatar &you );
bool legacy_character_is_valid( const avatar &you );
cataimgui::bounds uilist_reset_desired_bounds();

template<typename T>
inline int find_index( const std::vector<T> &vec, const T &obj )
{
    return static_cast<int>( std::distance( vec.begin(), std::find( vec.begin(), vec.end(), obj ) ) );
}

class ma_style_callback : public uilist_callback
{
        size_t offset = 0;
        std::vector<matype_id> styles;
    public:
        ma_style_callback( int style_offset, const std::vector<matype_id> &selectable_styles )
            : offset( style_offset ), styles( selectable_styles ) {}
        ~ma_style_callback() override = default;
        bool key( const input_context &ctxt, const input_event &event, int entnum, uilist *menu ) override;
};

#if defined(__ANDROID__)
void draw_adaptive_character_preview( const ImVec2 &available );
void draw_adaptive_character_creator_details( character_creator_tab tab,
        const std::function<void()> &draw_description );
adaptive_character_creator_snapshot make_adaptive_character_creator_snapshot(
    character_creator_ui &ui );
#endif

} // namespace ccb::legacy_frontends::menus::newcharacter_detail

namespace char_creation
{
bool show_starting_city();
void choose_north_american_city( avatar &you );
} // namespace char_creation

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_NEWCHARACTER_INTERNAL_H
