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
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "achievement.h"
#if defined(__ANDROID__)
    #include "legacy_frontends/imgui/adaptive_character_creator.h"
    #include "adaptive_imgui_dialog.h"
    #include "android_ui_mode.h"
    #include "try_parse_integer.h"
#endif
#include "addiction.h"
#include "bionics.h"
#include "bodypart.h"
#include "calendar.h"
#include "calendar_ui.h"
#include "cata_imgui.h"
#include "cata_path.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "character.h"
#include "legacy_frontends/imgui/character_creator_ui.h"
#include "character_martial_arts.h"
#include "city.h"
#include "color.h"
#include "coordinates.h"
#include "debug.h"
#include "enum_conversions.h"
#include "enum_traits.h"
#include "enums.h"
#include "flexbuffer_json.h"
#include "game_constants.h"
#include "imgui/imgui.h"
#include "legacy_frontends/input/input_context.h"
#include "input_enums.h"
#include "legacy_frontends/menus/input_popup.h"
#include "item.h"
#include "item_factory.h"
#include "item_location.h"
#include "json.h"
#include "loading_ui.h"
#include "localized_comparator.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "mapsharing.h"
#include "martial_style_selection.h"
#include "martialarts.h"
#include "mission.h"
#include "mod_manager.h"
#include "monster.h"
#include "mutation.h"
#include "north_america.h"
#include "npc.h"
#include "options.h"
#include "output.h"
#include "legacy_frontends/output_ui.h"
#include "overmap_ui.h"
#include "path_info.h"
#include "pimpl.h"
#include "player_difficulty.h"
#include "point.h"
#include "profession.h"
#include "profession_group.h"
#include "proficiency.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "ret_val.h"
#include "rng.h"
#include "scenario.h"
#include "skill.h"
#include "start_location.h"
#include "string_formatter.h"
#include "text_snippets.h"
#include "trait_group.h"
#include "translation.h"
#include "translations.h"
#include "type_id.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "units.h"
#include "units_utility.h"
#include "veh_type.h"
#include "worldfactory.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"

#if defined(TILES)
    // For the character paper-doll preview: tilecontext / cata_tiles::render_character_preview,
    // the USE_CHARACTER_PREVIEW option, and the use_tiles cache.
    #include <sstream>

    #include "cached_options.h"
    #include "cata_scope_helpers.h"
    #include "legacy_frontends/sdl/cata_tiles.h"
    #include "legacy_frontends/sdl/sdltiles.h"
#endif

static const std::string flag_CHALLENGE( "CHALLENGE" );
static const std::string flag_CITY_START( "CITY_START" );
static const std::string flag_SECRET( "SECRET" );
static const std::string flag_SKIP_DEFAULT_BACKGROUND( "SKIP_DEFAULT_BACKGROUND" );

static const flag_id json_flag_WET( "WET" );
static const flag_id json_flag_auto_wield( "auto_wield" );
static const flag_id json_flag_no_auto_equip( "no_auto_equip" );

static const json_character_flag json_flag_BIONIC_TOGGLED( "BIONIC_TOGGLED" );

static const matype_id style_none( "style_none" );

static const profession_group_id
profession_group_adult_basic_background( "adult_basic_background" );

static const trait_group::Trait_group_tag
Trait_group_NPC_starting_traits( "NPC_starting_traits" );

static const trait_id trait_SMELLY( "SMELLY" );
static const trait_id trait_WEAKSCENT( "WEAKSCENT" );
static const trait_id trait_XS( "XS" );
static const trait_id trait_XXXL( "XXXL" );

static character_creator_uistate cc_uistate;

// Whether or not use Outfit (M) at character creation
static bool outfit = true;

static constexpr int RANDOM_START_LOC_ENTRY = INT_MIN;

// Colors used in this file: (Most else defaults to c_light_gray)
#define COL_STAT_BONUS      c_light_green // Bonus
#define COL_STAT_NEUTRAL    c_white   // Neutral Property
#define COL_STAT_PENALTY    c_light_red   // Penalty
#define COL_HEADER          c_white   // Captions, like "Profession items"
#define COL_NOTE_MINOR      c_light_gray  // Just regular note
#define COL_SELECTED        c_green  // uilist selected
#define COL_NOT_SELECTED    c_light_gray  // uilist not selected

static void draw_colored_text_wrap( const std::string &original_text, nc_color color )
{
    cataimgui::draw_colored_text( original_text, color, ImGui::GetContentRegionAvail().x );
}

static bool cities_enabled()
{
    options_manager::options_container &wopts = world_generator->active_world->WORLD_OPTIONS;
    return wopts["CITY_SIZE"].getValue() != "0";
}

static void draw_spacer()
{
    ImGui::NewLine();
}

static void set_detail_scroll()
{
    if( cc_uistate.scrolled_down ) {
        cc_uistate.scrolled_down = false;
        ImGui::SetScrollY( std::clamp( ImGui::GetScrollY() + ImGui::GetContentRegionAvail().y, 0.0f,
                                       ImGui::GetScrollMaxY() ) );
    } else if( cc_uistate.scrolled_up ) {
        cc_uistate.scrolled_up = false;
        ImGui::SetScrollY( std::clamp( ImGui::GetScrollY() - ImGui::GetContentRegionAvail().y, 0.0f,
                                       ImGui::GetScrollMaxY() ) );
    }
}

#if defined(TILES)
static SDL_Texture *character_preview_texture( const avatar &u, int &out_w, int &out_h );
static void draw_character_preview_cell( const avatar &u,
        const ImVec2 &available = ImVec2() );

// The preview occupies its own table column only when tiles + the option are on and the active
// tileset can actually produce a preview. Isometric tilesets are unsupported by
// render_character_preview (it always returns null for them), so excluding them here keeps an
// empty 1px "Preview" column from appearing on every tab. Kept as a predicate so the column count
// and the per-tab tables stay in agreement.
static bool character_preview_active()
{
    return use_tiles && get_option<bool>( "USE_CHARACTER_PREVIEW" ) && tilecontext &&
           !tilecontext->is_isometric();
}
#endif

// Number of extra table columns the character preview adds (one when active, else none). Owns the
// #if TILES guard so callers can express their column count as base + this, keeping every table in
// agreement about when the preview column exists.
static int preview_extra_columns()
{
#if defined(TILES)
    return character_preview_active() ? 1 : 0;
#else
    return 0;
#endif
}

// Column count for the per-tab list/detail tables: base of two (placeholder + detail) plus the
// preview column when it is enabled.
static int list_detail_columns()
{
    return 2 + preview_extra_columns();
}

static void setup_list_detail_ui( const std::string &header = std::string(),
                                  float uilist_width = 0.33f )
{
    ImGui::TableSetupScrollFreeze( 0, 1 ); // Make top row always visible
#if defined(TILES)
    if( character_preview_active() ) {
        // Three columns: [placeholder | detail | preview]. The placeholder column must keep its
        // absolute width (a fraction of the viewport, matching the separate left-hand list window
        // it sits under) rather than a fraction of the table -- if it stayed a stretch column, the
        // fixed preview column would shrink it below that fraction and the detail text would slide
        // left out from under the list (the earlier dropped-character bug). So the placeholder is
        // pinned to viewport width, the detail column stretches to fill what remains, and the
        // preview column is fixed to the rendered sprite's width. The preview is ordinary cell
        // content, so it scrolls with the detail column instead of floating above it.
        const ImGuiStyle &style = ImGui::GetStyle();
        const float placeholder_w = uilist_width * ImGui::GetMainViewport()->WorkSize.x;
        int pw = 0;
        int ph = 0;
        character_preview_texture( get_avatar(), pw, ph );
        const float preview_w = pw > 0 ? pw + style.CellPadding.x * 2.0f + style.ScrollbarSize
                                : 1.0f;
        ImGui::TableSetupColumn( "", ImGuiTableColumnFlags_WidthFixed, placeholder_w );
        ImGui::TableSetupColumn( header.empty() ? _( "No entries found!" ) : header.c_str(),
                                 ImGuiTableColumnFlags_WidthStretch, 1.0f );
        ImGui::TableSetupColumn( _( "Preview" ), ImGuiTableColumnFlags_WidthFixed, preview_w );
        ImGui::TableHeadersRow();
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex( 2 );
        draw_character_preview_cell( get_avatar() );
        ImGui::TableSetColumnIndex( 1 ); // leave the cursor in the detail column for the caller
        set_detail_scroll();
        return;
    }
#endif
    // reserve space for uilist
    ImGui::TableSetupColumn( "", ImGuiTableColumnFlags_WidthStretch, uilist_width );
    ImGui::TableSetupColumn( header.empty() ? _( "No entries found!" ) : header.c_str(),
                             ImGuiTableColumnFlags_WidthStretch, 1.0f - uilist_width );
    ImGui::TableHeadersRow();
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TableNextColumn();

    set_detail_scroll();
}

static std::string get_character_stat_name( int selected_stat_index )
{
    return uppercase_first_letter( _( io::enum_to_full_string(
                                          static_cast<character_stat>( selected_stat_index ) ) ) );
}

static std::string get_skill_entry_text( const skill_id selected_skill, const avatar &u )
{
    int prof_skill_level = 0;
    for( auto &prof_skill : u.identity().prof->skills() ) {
        if( prof_skill.first == selected_skill ) {
            prof_skill_level += prof_skill.second;
            break;
        }
    }
    for( const profession *hobby : u.identity().hobbies ) {
        for( auto &hobby_skill : hobby->skills() ) {
            if( hobby_skill.first == selected_skill ) {
                prof_skill_level = std::max( prof_skill_level, hobby_skill.second );
                break;
            }
        }
    }

    const int my_skill = u.get_skill_level( selected_skill );
    auto green_if_positive = [&my_skill, &prof_skill_level]( const std::string & text ) {
        if( my_skill + prof_skill_level > 0 ) {
            return colorize( text, c_green );
        }
        return text;
    };
    std::string skill_entry_text = prof_skill_level == 0 ?
                                   string_format( "%s (%d)", selected_skill->name(), my_skill ) :
                                   string_format( "%s (%d + %d)", selected_skill->name(), my_skill, prof_skill_level );

    return green_if_positive( skill_entry_text );
}

static uilist_entry get_uilist_entry( const std::string &name )
{
    const bool screen_reader_mode = get_option<bool>( "SCREEN_READER_MODE" );
    uilist_entry cc_entry( screen_reader_mode ? std::string() : name );
    cc_entry.hotkey = input_event();

    return cc_entry;
}

static void append_screen_reader_active( std::string &entry_text )
{
    if( get_option<bool>( "SCREEN_READER_MODE" ) ) {
        entry_text = entry_text.append( string_format( " - %s", _( "active" ) ) );
    }
}

static void set_stat_base( avatar &u, character_stat stat, int amt )
{
    // minimum stat specific to character creator UI
    if( amt < CHARACTER_STAT_MIN ) {
        return;
    }
    switch( stat ) {
        case character_stat::STRENGTH:
            u.set_str_base( amt );
            break;
        case character_stat::DEXTERITY:
            u.set_dex_base( amt );
            break;
        case character_stat::INTELLIGENCE:
            u.set_int_base( amt );
            break;
        case character_stat::PERCEPTION:
            u.set_per_base( amt );
            break;
        default:
            break;
    }
}

static int stat_point_pool()
{
    return 4 * 8 + get_option<int>( "INITIAL_STAT_POINTS" );
}

int character_creation_stat_cost( int stat )
{
    return stat + std::max( 0, stat - HIGH_STAT );
}

static int stat_points_used( const Character &u )
{
    int used = 0;
    for( int stat : {
             u.get_str_base(), u.get_dex_base(), u.get_int_base(), u.get_per_base()
         } ) {
        used += character_creation_stat_cost( stat );
    }
    return used;
}

static int trait_point_pool()
{
    return get_option<int>( "INITIAL_TRAIT_POINTS" );
}
static int trait_points_used( const Character &u )
{
    int used = 0;
    for( trait_id cur_trait : u.get_mutations( true ) ) {
        bool locked = get_scenario()->is_locked_trait( cur_trait )
                      || u.identity().prof->is_locked_trait( cur_trait );
        for( const profession *hobby : u.identity().hobbies ) {
            locked = locked || hobby->is_locked_trait( cur_trait );
        }
        if( locked ) {
            // The starting traits granted by scenarios, professions and hobbies cost nothing
            continue;
        }
        const mutation_branch &mdata = cur_trait.obj();
        used += mdata.points;
    }
    return used;
}

static int skill_point_pool()
{
    return get_option<int>( "INITIAL_SKILL_POINTS" );
}

int character_creation_skill_cost( int level )
{
    static constexpr std::array < int, 1 + MAX_SKILL > costs = {
        0, 1, 1, 2, 4, 6, 9, 12, 16, 20, 25
    };
    return costs.at( std::clamp( level, 0, MAX_SKILL ) );
}

static int skill_points_used( const Character &u )
{
    int scenario = get_scenario()->point_cost();
    int profession_points = u.identity().prof->point_cost();
    int hobbies = 0;
    for( const profession *hobby : u.identity().hobbies ) {
        hobbies += hobby->point_cost();
    }
    int skills = 0;
    for( const Skill &sk : Skill::skills ) {
        int skill_level = u.get_skill_level( sk.ident() );
        skills += character_creation_skill_cost( skill_level );
    }
    return scenario + profession_points + hobbies + skills;
}

point_pool_status::point_pool_status( const Character &u ):
    pure_stat_points( stat_point_pool() - stat_points_used( u ) ),
    pure_trait_points( trait_point_pool() - trait_points_used( u ) ),
    pure_skill_points( skill_point_pool() - skill_points_used( u ) ),
    stat_points_left( pure_stat_points + std::min( 0, pure_trait_points + std::min( 0,
            pure_skill_points ) ) ),
    trait_points_left( pure_stat_points + pure_trait_points + std::min( 0, pure_skill_points ) ),
    skill_points_left( pure_stat_points + pure_trait_points + pure_skill_points )
{
}

int point_pool_status::one_pool_points_left() const
{
    return pure_stat_points + pure_trait_points + pure_skill_points;
}

int point_pool_status::spendable_points( pool_type pool ) const
{
    switch( pool ) {
        case pool_type::ONE_POOL:
            return one_pool_points_left();
        case pool_type::MULTI_POOL:
            return skill_points_left;
        case pool_type::FREEFORM:
        case pool_type::TRANSFER:
            return 0;
    }
    return 0;
}

bool point_pool_status::has_unspent_points() const
{
    return one_pool_points_left() > 0;
}

point_pool_error point_pool_status::get_error( pool_type pool ) const
{
    if( pool == pool_type::ONE_POOL ) {
        return one_pool_points_left() < 0 ? point_pool_error::TOTAL : point_pool_error::NONE;
    }
    if( pool == pool_type::MULTI_POOL ) {
        if( skill_points_left < 0 ) {
            return point_pool_error::TOTAL;
        }
        if( trait_points_left < 0 ) {
            return point_pool_error::TRAIT;
        }
        if( stat_points_left < 0 ) {
            return point_pool_error::STAT;
        }
    }
    return point_pool_error::NONE;
}

bool point_pool_status::is_valid( pool_type pool ) const
{
    return get_error( pool ) == point_pool_error::NONE;
}

std::vector<pool_type> allowed_point_pools( const std::string &world_option )
{
    if( world_option == "any" ) {
        return { pool_type::FREEFORM, pool_type::MULTI_POOL, pool_type::ONE_POOL };
    }
    if( world_option == "multi_pool" ) {
        return { pool_type::MULTI_POOL };
    }
    return { pool_type::FREEFORM };
}

static std::string point_pool_name( pool_type pool )
{
    switch( pool ) {
        case pool_type::FREEFORM:
            return _( "Survivor" );
        case pool_type::ONE_POOL:
            return _( "Single pool" );
        case pool_type::MULTI_POOL:
            return _( "Multiple pools" );
        case pool_type::TRANSFER:
            return _( "Transfer" );
    }
    return _( "Unknown" );
}

static std::string point_pool_description( pool_type pool )
{
    switch( pool ) {
        case pool_type::FREEFORM:
            return _( "Create any survivor you want.  Stats, traits and skills are not limited by points." );
        case pool_type::ONE_POOL:
            return _( "Legacy single-pool creation.  Stats, traits, scenario, profession, backgrounds and skills all draw from one shared pool." );
        case pool_type::MULTI_POOL:
            return _( "Legacy multiple-pool creation.  Stat points may pay for traits or skills, and trait points may pay for skills, but points cannot be borrowed in the opposite direction." );
        case pool_type::TRANSFER:
            return _( "Transferred characters bypass character creation." );
    }
    return std::string();
}

static std::string colored_balance( int value )
{
    return colorize( std::to_string( value ), value < 0 ? c_light_red : c_light_green );
}

static std::string point_pool_status_text( const Character &u, pool_type pool )
{
    const point_pool_status status( u );
    switch( pool ) {
        case pool_type::FREEFORM:
            return _( "Point mode: Survivor (unlimited)" );
        case pool_type::ONE_POOL:
            return string_format( _( "Points remaining: %s" ),
                                  colored_balance( status.one_pool_points_left() ) );
        case pool_type::MULTI_POOL:
            return string_format(
                       _( "Spendable points (shared, not additive) — stats: %1$s, traits: %2$s, skills: %3$s" ),
                       colored_balance( status.stat_points_left ),
                       colored_balance( status.trait_points_left ),
                       colored_balance( status.skill_points_left ) );
        case pool_type::TRANSFER:
            return std::string();
    }
    return std::string();
}

static bool legacy_point_pool( pool_type pool )
{
    return pool == pool_type::ONE_POOL || pool == pool_type::MULTI_POOL;
}

int character_creation_stat_max( pool_type pool )
{
    return legacy_point_pool( pool ) ? CHARACTER_CREATOR_LEGACY_STAT_MAX : CHARACTER_STAT_MAX;
}

int character_creation_adjust_skill( pool_type pool, int level, int change )
{
    if( change == 0 ) {
        return level;
    }
    int result = level + ( change > 0 ? 1 : -1 );
    if( legacy_point_pool( pool ) ) {
        if( change > 0 && level == 0 ) {
            result = 2;
        } else if( change < 0 && level == 2 ) {
            result = 0;
        }
    }
    return std::clamp( result, MIN_SKILL, MAX_SKILL );
}

int character_creation_normalize_skill( pool_type pool, int level )
{
    const int clamped = std::clamp( level, MIN_SKILL, MAX_SKILL );
    return legacy_point_pool( pool ) && clamped == 1 ? 2 : clamped;
}

bool character_creation_trait_limit_allows( int selected_points, int added_points, int maximum )
{
    return selected_points + added_points <= maximum;
}

static std::pair<int, int> selected_trait_points( const Character &u )
{
    int positive = 0;
    int negative = 0;
    for( const trait_id &trait : u.get_mutations( true ) ) {
        bool locked = get_scenario()->is_locked_trait( trait ) || u.identity().prof->is_locked_trait( trait );
        for( const profession *hobby : u.identity().hobbies ) {
            locked = locked || hobby->is_locked_trait( trait );
        }
        if( locked ) {
            continue;
        }
        if( trait->points > 0 ) {
            positive += trait->points;
        } else {
            negative -= trait->points;
        }
    }
    return { positive, negative };
}

// Toggle this trait and all prereqs, removing upgrades on removal
void ccb::domains::character::toggle_trait_deps( Character &char_self,  const trait_id &tr, const std::string &variant )
{
    static const int depth_max = 10;
    const mutation_branch &mdata = tr.obj();
    if( mdata.category.empty() || mdata.startingtrait ) {
        char_self.toggle_trait( tr, variant );
    } else if( !char_self.has_trait( tr ) ) {
        int rc = 0;
        while( !char_self.has_trait( tr ) && rc < depth_max ) {
            const mutation_variant *chosen_var = variant.empty() ? nullptr : tr->variant( variant );
            char_self.mutate_towards( tr, chosen_var );
            rc++;
        }
    } else if( char_self.has_trait( tr ) ) {
        for( const auto &addition : ccb::domains::character::get_addition_traits( char_self,  tr ) ) {
            char_self.unset_mutation( addition );
        }
        for( const auto &lower : ccb::domains::character::get_lower_traits( char_self,  tr ) ) {
            char_self.unset_mutation( lower );
        }
        char_self.unset_mutation( tr );
    }
    ccb::domains::character::calc_mutation_levels( char_self );
}

static std::optional<std::string> query_for_template_name();
static void reset_scenario( avatar &u, const scenario *scen );

class ma_style_callback : public uilist_callback
{
    private:
        size_t offset;
        const std::vector<matype_id> &styles;

    public:
        ma_style_callback( int style_offset, const std::vector<matype_id> &selectable_styles )
            : offset( style_offset )
            , styles( selectable_styles )
        {}

        bool key( const input_context &ctxt, const input_event &event, int entnum, uilist *menu ) override;
        ~ma_style_callback() override = default;
};

void ccb::domains::character::pick_name( Character &char_self,  bool bUseDefault )
{
    if( bUseDefault && !get_option<std::string>( "DEF_CHAR_NAME" ).empty() && char_self.capabilities().requires_prompts ) {
        char_self.identity().name = get_option<std::string>( "DEF_CHAR_NAME" );
    } else {
        char_self.identity().name = SNIPPET.expand( char_self.identity().male ? "<male_full_name>" : "<female_full_name>" );
    }
}

static matype_id choose_ma_style( const character_type type, const std::vector<matype_id> &styles,
                                  const avatar &u )
{
    if( type == character_type::NOW || type == character_type::FULL_RANDOM ) {
        return random_entry( styles );
    }
    if( styles.size() == 1 ) {
        return styles.front();
    }

    input_context ctxt( "MELEE_STYLE_PICKER", keyboard_mode::keycode );
    ctxt.register_action( "SHOW_DESCRIPTION" );

    uilist menu;
    menu.allow_cancel = false;
    menu.title = _( "Select a style.\n" );
    menu.text = string_format( _( "STR: <color_white>%d</color>, DEX: <color_white>%d</color>, "
                                  "PER: <color_white>%d</color>, INT: <color_white>%d</color>\n"
                                  "Press [<color_yellow>%s</color>] for technique details and compatible weapons.\n" ),
                               u.get_str(), u.get_dex(), u.get_per(), u.get_int(),
                               ctxt.get_desc( "SHOW_DESCRIPTION" ) );
    ma_style_callback callback( 0, styles );
    menu.callback = &callback;
    menu.input_category = "MELEE_STYLE_PICKER";
    menu.additional_actions.emplace_back( "SHOW_DESCRIPTION", translation() );
    menu.desc_enabled = true;

    for( const matype_id &s : styles ) {
        const martialart &style = s.obj();
        menu.addentry_desc( style.name.translated(), wrap60( style.description.translated() ) );
    }
    while( true ) {
        menu.query( true );
        const matype_id &selected = styles[menu.ret];
        if( query_yn( string_format( _( "Use the %s style?" ), selected.obj().name ) ) ) {
            return selected;
        }
    }
}

void Character::randomize( const bool random_scenario, bool play_now )
{
    const int max_trait_points = get_option<int>( "MAX_TRAIT_POINTS" );
    // Reset everything to the defaults to have a clean state.
    reset_for_chargen();

    bool gender_selection = one_in( 2 );
    identity_.male = gender_selection;
    if( one_in( 10 ) ) {
        outfit = !gender_selection;
    } else {
        outfit = gender_selection;
    }
    if( !MAP_SHARING::isSharing() ) {
        play_now ? ccb::domains::character::pick_name( *this ) : ccb::domains::character::pick_name( *this,  true );
    } else {
        identity_.name = MAP_SHARING::getUsername();
    }
    ccb::domains::character::randomize_height( *this );
    ccb::domains::character::randomize_blood( *this );
    ccb::domains::character::randomize_heartrate( *this );
    // NOTE: do not query overmap settings here: the overmap must only be
    // generated after the world seed is set (see main_menu::new_character_tab).
    // Use the same world-option check as the rest of the character UI.
    bool cities_on = cities_enabled();
    if( random_scenario ) {
        std::vector<const scenario *> scenarios;
        for( const scenario &scen : scenario::get_all() ) {
            if( !scen.has_flag( flag_CHALLENGE ) && !scen.scen_is_blacklisted() &&
                ( !scen.has_flag( flag_CITY_START ) || cities_on ) && scen.can_pick().success() ) {
                scenarios.emplace_back( &scen );
            }
        }
        const scenario *selected_scenario = random_entry( scenarios );
        if( selected_scenario ) {
            set_scenario( selected_scenario );
        } else {
            debugmsg( "Failed randomizing scenario - no entries matching requirements." );
        }
    }

    const scenario *scenario_from = capabilities().requires_prompts ? get_scenario() : scenario::generic();
    identity_.prof = scenario_from->weighted_random_profession( is_npc() );
    identity_.play_name_suffix = identity_.prof->gender_appropriate_name( identity_.male );
    ccb::domains::character::zero_all_skills( *this );

    identity_.init_age = rng( this->identity().prof->age_lower, this->identity().prof->age_upper );
    // random NPCs have a special minimum age
    if( identity_.init_age < NPC_RAND_AGE_MIN ) {
        identity_.init_age = NPC_RAND_AGE_MIN ;
    }


    identity_.start_outskirts = true;
    identity_.starting_city = std::nullopt;
    identity_.world_origin = std::nullopt;
    identity_.random_start_location = true;

    set_str_base( rng( 6, HIGH_STAT - 2 ) );
    set_dex_base( rng( 6, HIGH_STAT - 2 ) );
    set_int_base( rng( 6, HIGH_STAT - 2 ) );
    set_per_base( rng( 6, HIGH_STAT - 2 ) );

    set_body();
    ccb::domains::character::randomize_hobbies( *this );
    if( is_npc() ) {
        const trait_id background = identity_.prof->pick_background();
        if( !background.is_empty() ) {
            set_mutation( background );
        }
    }

    int num_gtraits = 0;
    int num_btraits = 0;
    int tries = 0;
    ccb::domains::character::add_traits( *this ); // adds mandatory profession/scenario traits.
    for( const trait_id &mut : get_mutations() ) {
        const mutation_branch &mut_info = mut.obj();
        if( mut_info.profession ) {
            continue;
        }
        // Scenario/profession traits do not cost any points, but they are counted toward
        // the limit (MAX_TRAIT_POINTS)
        if( mut_info.points >= 0 ) {
            num_gtraits += mut_info.points;
        } else {
            num_btraits -= mut_info.points;
        }
    }

    /* The loops variable is used to prevent the algorithm running in an infinite loop */
    for( int loops = 0; loops <= 100000; loops++ ) {
        point_pool_status p( *this );
        bool is_valid = p.stat_points_left >= 0 && p.trait_points_left >= 0 && p.skill_points_left >= 0;
        if( is_valid && rng( -3, 20 ) <= p.skill_points_left ) {
            break;
        }
        trait_id rn;
        if( num_btraits < max_trait_points && one_in( 3 ) ) {
            tries = 0;
            do {
                rn = ccb::domains::character::random_bad_trait( *this );
                tries++;
            } while( ( has_trait( rn ) || num_btraits - rn->points > max_trait_points ) &&
                     tries < 5 );

            if( tries < 5 && !ccb::domains::character::has_conflicting_trait( *this,  rn ) ) {
                ccb::domains::character::toggle_trait_deps( *this,  rn );
                num_btraits -= rn->points;
            }
        } else {
            switch( rng( 1, 4 ) ) {
                case 1:
                    if( get_str_base() > 5 ) {
                        set_str_base( get_str_base() - 1 );
                    }
                    break;
                case 2:
                    if( get_dex_base() > 5 ) {
                        set_dex_base( get_dex_base() - 1 );
                    }
                    break;
                case 3:
                    if( get_int_base() > 5 ) {
                        set_int_base( get_int_base() - 1 );
                    }
                    break;
                case 4:
                    if( get_per_base() > 5 ) {
                        set_per_base( get_per_base() - 1 );
                    }
                    break;
            }
        }
    }

    for( int loops = 0;
         point_pool_status( *this ).has_unspent_points() && loops <= 100000;
         loops++ ) {
        point_pool_status p( *this );
        const bool allow_stats = p.stat_points_left > 0;
        const bool allow_traits = p.trait_points_left > 0 && num_gtraits < max_trait_points;
        int r = rng( 1, 9 );
        trait_id rn;
        switch( r ) {
            case 1:
            case 2:
            case 3:
            case 4:
                if( allow_traits ) {
                    rn = ccb::domains::character::random_good_trait( *this );
                    const mutation_branch &mdata = rn.obj();
                    if( !has_trait( rn ) && p.trait_points_left >= mdata.points &&
                        num_gtraits + mdata.points <= max_trait_points && !ccb::domains::character::has_conflicting_trait( *this,  rn ) ) {
                        ccb::domains::character::toggle_trait_deps( *this,  rn );
                        num_gtraits += mdata.points;
                    }
                    break;
                }
                [[fallthrough]];
            case 5:
                if( allow_stats ) {
                    switch( rng( 1, 4 ) ) {
                        case 1:
                            set_str_base( get_str_base() + 1 );
                            break;
                        case 2:
                            set_dex_base( get_dex_base() + 1 );
                            break;
                        case 3:
                            set_int_base( get_int_base() + 1 );
                            break;
                        case 4:
                            set_per_base( get_per_base() + 1 );
                            break;
                    }
                    break;
                }
                [[fallthrough]];
            case 6:
            case 7:
            case 8:
            case 9:
                const skill_id aSkill = Skill::random_skill();
                const int level = get_skill_level( aSkill );

                if( level < p.skill_points_left && level < MAX_SKILL && loops > 10000 ) {
                    // For balance reasons, increasing a skill from level 0 gives you 1 extra level for free
                    set_skill_level( aSkill, ( level == 0 ? 2 : level + 1 ) );
                }
                break;
        }
    }

    ccb::domains::character::randomize_cosmetics( *this );

    // Restart cardio accumulator
    ccb::domains::character::reset_cardio_acc( *this );

    if( is_npc() ) {
        for( const trait_and_var &cur : trait_group::traits_from( Trait_group_NPC_starting_traits ) ) {
            if( !ccb::domains::character::has_conflicting_trait( *this,  cur.trait ) ) {
                set_mutation( cur.trait, cur.trait->variant( cur.variant ) );
            }
        }
        as_npc()->randomize_personality();
        as_npc()->generate_personality_traits();
        initialize();
        ccb::domains::character::add_profession_items( *this );
        as_npc()->catchup_skills();
    }
}

void ccb::domains::character::add_profession_items( Character &char_self,  bool identify_books )
{
    // Our profession should not be a hobby
    if( char_self.identity().prof->is_hobby() ) {
        return;
    }

    std::list<item> prof_items = char_self.identity().prof->items( outfit, char_self.get_mutations() );
    std::list<item> try_adding_again;

    auto attempt_add_items = [&char_self, identify_books]( std::list<item> &prof_items,
    std::list<item> &failed_to_add ) {
        for( item &it : prof_items ) {
            if( it.has_flag( json_flag_WET ) ) {
                it.active = true;
                it.item_counter = 450; // Give it some time to dry off
            }

            item_location success;
            item *wield_or_wear = nullptr;
            // TODO: debugmsg if food that isn't a seed is inedible
            if( it.has_flag( json_flag_no_auto_equip ) ) {
                it.unset_flag( json_flag_no_auto_equip );
                success = char_self.try_add( it, nullptr, nullptr, false );
            } else if( it.has_flag( json_flag_auto_wield ) ) {
                it.unset_flag( json_flag_auto_wield );
                if( !char_self.has_wield_conflicts( it ) ) {
                    char_self.wield( it );
                    wield_or_wear = &it;
                    success = item_location( char_self, wield_or_wear );
                } else {
                    success = char_self.try_add( it, nullptr, nullptr, false );
                }
            } else if( it.is_armor() ) {
                if( char_self.can_wear( it ).success() ) {
                    char_self.wear_item( it, false, false );
                    wield_or_wear = &it;
                    success = item_location( char_self, wield_or_wear );
                } else {
                    success = char_self.try_add( it, nullptr, nullptr, false );
                }
            } else {
                success = char_self.try_add( it, nullptr, nullptr, false );
            }

            if( it.is_book() && identify_books && char_self.capabilities().requires_prompts ) {
                char_self.identify( it );
            }

            if( !success ) {
                failed_to_add.emplace_back( it );
            }
        }
    };

    //storage items may not be added first, so a second attempt is needed
    attempt_add_items( prof_items, try_adding_again );
    if( !try_adding_again.empty() ) {
        prof_items.clear();
        attempt_add_items( try_adding_again, prof_items );
        //if there's one item left that still can't be added, attempt to wield it
        if( prof_items.size() == 1 ) {
            item last_item = prof_items.front();
            if( !char_self.has_wield_conflicts( last_item ) ) {
                bool success_wield = char_self.wield( last_item );
                if( success_wield ) {
                    prof_items.pop_front();
                }
            }
        }
    }

    ccb::domains::character::recalc_sight_limits( char_self );
    char_self.calc_encumbrance();
}

void ccb::domains::character::randomize_hobbies( Character &char_self )
{
    char_self.identity().hobbies.clear();
    std::vector<profession_id> choices = get_scenario()->permitted_hobbies( char_self.is_npc() );
    choices.erase( std::remove_if( choices.begin(), choices.end(),
    [&char_self]( const string_id<profession> &hobby ) {
        return !char_self.identity().prof->allows_hobby( hobby );
    } ), choices.end() );
    if( choices.empty() ) {
        debugmsg( "Why would you blacklist all hobbies?" );
        choices = profession::get_all_hobbies();
    };

    int random = rng( 0, 5 );

    if( random >= 1 ) {
        ccb::domains::character::add_random_hobby( char_self,  choices );
    }
    if( random >= 3 ) {
        ccb::domains::character::add_random_hobby( char_self,  choices );
    }
    if( random >= 5 ) {
        ccb::domains::character::add_random_hobby( char_self,  choices );
    }
}

void ccb::domains::character::add_random_hobby( Character &char_self,  std::vector<profession_id> &choices )
{
    if( choices.empty() ) {
        return;
    }

    const profession_id hobby = random_entry_removed( choices );
    char_self.identity().hobbies.insert( &*hobby );

    // Add or remove traits from hobby
    for( const trait_and_var &cur : hobby->get_locked_traits() ) {
        char_self.toggle_trait( cur.trait );
    }
}

bool avatar::create( character_type type, const std::string &tempname )
{
    loading_ui::done();
    set_wielded_item( item() );

    identity_.prof = profession::generic();
    set_scenario( scenario::generic() );

    const bool interactive = type != character_type::NOW &&
                             type != character_type::FULL_RANDOM;
    const bool skip_to_description = type == character_type::RANDOM ||
                                     type == character_type::TEMPLATE;

    const std::vector<pool_type> world_pools = allowed_point_pools(
            get_option<std::string>( "CHARACTER_POINT_POOLS" ) );
    pool_type pool = world_pools.front();

    switch( type ) {
        case character_type::CUSTOM:
            if( !get_option<std::string>( "DEF_CHAR_NAME" ).empty() ) {
                identity_.name = get_option<std::string>( "DEF_CHAR_NAME" );
            }
            ccb::domains::character::randomize_cosmetics( *this );
            break;
        case character_type::RANDOM:
            //random scenario, default name if exist
            randomize( true );
            //tabs.position.last();
            break;
        case character_type::NOW:
            //default world, fixed scenario, random name
            randomize( false, true );
            break;
        case character_type::FULL_RANDOM:
            //default world, random scenario, random name
            randomize( true, true );
            break;
        case character_type::TEMPLATE:
            if( !load_template( tempname, /*out*/ pool ) ) {
                return false;
            }

            // We want to prevent recipes known by the template from being applied to the
            // new character. The recipe list will be rebuilt when entering the game.
            // Except if it is a character transfer template
            if( pool != pool_type::TRANSFER ) {
                ccb::domains::character::forget_all_recipes( *this );
            }
            //tabs.position.last();
            break;
    }
    // Don't apply the default backgrounds on a template or scenario with SKIP_DEFAULT_BACKGROUND
    if( type != character_type::TEMPLATE &&
        !get_scenario()->has_flag( flag_SKIP_DEFAULT_BACKGROUND ) ) {
        ccb::domains::character::add_default_background( *this );
    }

    auto nameExists = [&]( const std::string & name ) {
        return world_generator->active_world->save_exists( save_t::from_save_id( name ) ) &&
               !query_yn( _( "A save with the name '%s' already exists in this world.\n"
                      "Saving will overwrite the already existing character.\n\n"
                      "Continue anyways?" ), name );
    };
    set_body();

    if( pool == pool_type::TRANSFER ) {
        return true;
    }

    if( !interactive ) {
        // no window is created because "Play now" does not require any configuration
        if( nameExists( identity_.name ) ) {
            return false;
        }
    } else {
        if( skip_to_description ) {
            cc_uistate.set_initial_tab( CHARCREATOR_SUMMARY );
        } else {
            cc_uistate.set_initial_tab( CHARCREATOR_POINTS );
        }
        character_creator_ui ccui;
        cc_uistate.generation_type = type;
        ccui.display( pool );
        if( cc_uistate.quit_to_main_menu ) {
            return false;
        }
    }
    save_template( _( "Last Character" ), pool );

    initialize( type );

    return true;
}

void ccb::domains::character::set_skills_from_hobbies( Character &char_self,  bool no_override )
{
    for( const profession *profession : char_self.identity().hobbies ) {
        for( const profession::StartingSkill &e : profession->skills() ) {
            if( no_override ) {
                continue;
            }
            if( char_self.get_skill_level( e.first ) < e.second ) {
                char_self.set_skill_level( e.first, e.second );
            }
        }
    }
}

void ccb::domains::character::set_recipes_from_hobbies( Character &char_self )
{
    for( const profession *profession : char_self.identity().hobbies ) {
        for( const recipe_id &recipeID : profession->recipes() ) {
            const recipe &r = recipe_dictionary::get_craft( recipeID->result() );
            char_self.learn_recipe( &r );
        }
    }
}

void ccb::domains::character::set_proficiencies_from_hobbies( Character &char_self )
{
    for( const profession *profession : char_self.identity().hobbies ) {
        for( const proficiency_id &proficiency : profession->proficiencies() ) {
            // Do not duplicate proficiencies
            if( !char_self.progression()._proficiencies->has_learned( proficiency ) ) {
                char_self.add_proficiency( proficiency );
            }
        }
    }
}

void ccb::domains::character::set_bionics_from_hobbies( Character &char_self )
{
    for( const profession *profession : char_self.identity().hobbies ) {
        for( const bionic_id &bio : profession->CBMs() ) {
            if( char_self.has_bionic( bio ) && !bio->dupes_allowed ) {
                return;
            } else {
                char_self.add_bionic( bio );
            }
        }
    }
}

void Character::initialize( bool learn_recipes )
{
    ccb::domains::character::recalc_hp( *this );

    if( has_trait( trait_SMELLY ) ) {
        body_state_.scent = 800;
    }
    if( has_trait( trait_WEAKSCENT ) ) {
        body_state_.scent = 300;
    }

    set_wielded_item( item() );

    // Grab skills from profession and increment level
    // We want to do this before the recipes
    for( const profession::StartingSkill &e : identity_.prof->skills() ) {
        ccb::domains::character::mod_skill_level( *this,  e.first, e.second );
    }

    ccb::domains::character::set_skills_from_hobbies( *this );

    // setup staring bank money
    identity_.cash = identity_.prof->starting_cash().value_or( rng( -200000, 200000 ) );

    ccb::domains::character::randomize_heartrate( *this );

    //set stored kcal to a normal amount for your height
    set_stored_kcal( get_healthy_kcal() );
    if( has_trait( trait_XS ) ) {
        set_stored_kcal( std::floor( get_stored_kcal() / 5 ) );
    }
    if( has_trait( trait_XXXL ) ) {
        set_stored_kcal( std::floor( get_stored_kcal() * 5 ) );
    }

    if( learn_recipes ) {
        for( const auto &e : recipe_dict ) {
            const recipe &r = e.second;
            if( !r.is_practice() && !r.has_flag( flag_SECRET ) && !knows_recipe( &r ) &&
                has_recipe_requirements( r ) ) {
                learn_recipe( &r );
            }
        }
    }

    std::vector<addiction> prof_addictions = identity_.prof->addictions();
    for( const addiction &iter : prof_addictions ) {
        metabolism_.addictions.push_back( iter );
    }

    for( const profession *profession : identity_.hobbies ) {
        std::vector<addiction> hobby_addictions = profession->addictions();
        for( const addiction &iter : hobby_addictions ) {
            metabolism_.addictions.push_back( iter );
        }
    }

    for( const bionic_id &bio : identity_.prof->CBMs() ) {
        add_bionic( bio );
    }

    ccb::domains::character::set_bionics_from_hobbies( *this );
    // Adjust current energy level to maximum
    set_power_level( get_max_power_level() );

    // Add profession proficiencies
    for( const proficiency_id &pri : identity_.prof->proficiencies() ) {
        add_proficiency( pri );
    }

    // Add profession recipes
    for( const recipe_id &id : identity_.prof->recipes() ) {
        const recipe &r = recipe_dictionary::get_craft( id->result() );
        learn_recipe( &r );
    }

    identity_.prof->learn_spells( *this );

    // Also learn spells from hobbies
    for( const profession *profession : identity_.hobbies ) {
        profession->learn_spells( *this );
    }

    // Add hobby proficiencies
    ccb::domains::character::set_proficiencies_from_hobbies( *this );

    // Add hobby recipes
    ccb::domains::character::set_recipes_from_hobbies( *this );

    // Activate some mutations right from the start.
    for( const trait_id &mut : get_mutations() ) {
        const mutation_branch &branch = mut.obj();
        if( branch.starts_active ) {
            body_state_.cached_mutations[mut].powered = true;
        }
    }
    body_state_.trait_flag_cache.clear();

    // Ensure that persistent morale effects (e.g. Optimist) are present at the start.
    ccb::domains::character::apply_persistent_morale( *this );

    // Restart cardio accumulator
    ccb::domains::character::reset_cardio_acc( *this );

    recalc_speed_bonus();
}

void avatar::initialize( character_type type )
{
    this->as_character()->initialize();

    for( const matype_id &ma : identity_.prof->ma_known() ) {
        if( !progression_.martial_arts_data->has_martialart( ma ) ) {
            progression_.martial_arts_data->add_martialart( ma );
        }
    }

    if( !identity_.prof->ma_choices().empty() ) {
        for( int i = 0; i < identity_.prof->ma_choice_amount; i++ ) {
            std::vector<matype_id> styles;
            for( const matype_id &ma : identity_.prof->ma_choices() ) {
                if( !progression_.martial_arts_data->has_martialart( ma ) ) {
                    styles.push_back( ma );
                }
            }
            if( !styles.empty() ) {
                const matype_id ma_type = choose_ma_style( type, styles, *this );
                progression_.martial_arts_data->add_martialart( ma_type );
            } else {
                break;
            }
        }
    }

    for( const trait_id &t : ccb::domains::character::get_base_traits( *this ) ) {
        std::vector<matype_id> styles;
        for( const matype_id &s : t->initial_ma_styles ) {
            if( !progression_.martial_arts_data->has_martialart( s ) ) {
                styles.push_back( s );
            }
        }
        if( !styles.empty() ) {
            const matype_id ma_type = choose_ma_style( type, styles, *this );
            progression_.martial_arts_data->add_martialart( ma_type );
        }
    }

    // Select a random known style
    std::vector<matype_id> selectable_styles = progression_.martial_arts_data->get_known_styles( false );
    if( !selectable_styles.empty() ) {
        std::vector<matype_id>::iterator it_max_priority = std::max_element( selectable_styles.begin(),
        selectable_styles.end(), []( const matype_id & a, const matype_id & b ) {
            return a->priority < b->priority;
        } );
        int max_priority = ( *it_max_priority )->priority;
        selectable_styles.erase( std::remove_if( selectable_styles.begin(),
        selectable_styles.end(), [max_priority]( const matype_id & style ) {
            return style->priority != max_priority;
        } ), selectable_styles.end() );
    }
    progression_.martial_arts_data->set_style( random_entry( selectable_styles, style_none ) );

    for( const mtype_id &elem : identity_.prof->pets() ) {
        starting_pets.push_back( elem );
    }

    const scenario *scen = get_scenario();
    if( scen->vehicle() != vproto_id::NULL_ID() ) {
        starting_vehicle = scen->vehicle();
    } else {
        starting_vehicle = identity_.prof->vehicle();
    }

    const point_rel_om &offset = scen->get_origin_offset();
    if( offset != point_rel_om::zero ) {
        identity_.world_origin = identity_.world_origin.value_or( point_abs_om() ) + offset;
    }

}

namespace char_creation
{
void draw_action_button( const std::string &button_text, const std::string &button_action )
{
    if( ImGui::Button( button_text.c_str() ) ) {
        cc_uistate.top_bar_button_action = button_action;
    }
}

// @param draw_effective_stats - if true, draws effective (current) stat; base stat is always drawn
void draw_character_stats( const Character &who, bool draw_effective_stats,
                           const std::function<void()> &draw_description )
{

    auto display_stat_value = [&draw_effective_stats]( int effective_stat, int base_stat ) {
        if( draw_effective_stats ) {
            nc_color effective_stat_color = c_white;
            if( effective_stat > base_stat ) {
                effective_stat_color = c_light_green;
            } else if( effective_stat < base_stat ) {
                effective_stat_color = c_light_red;
            }
            cataimgui::draw_colored_text( colorize( string_format( "%s (%s)",
                    effective_stat, base_stat ), effective_stat_color ), c_light_gray );
        } else {
            cataimgui::draw_colored_text( string_format( "%d", base_stat ), c_light_gray );
        }
    };

    cataimgui::draw_colored_text( _( "Stats:" ), COL_HEADER );
    if( ImGui::BeginTable( "STAT_TABLE", 2,
                           ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX ) ) {
        ImGui::TableNextColumn();
        const int stat_count = static_cast<int>( character_stat::DUMMY_STAT );
        for( int i = 0; i < stat_count; i++ ) {
            cataimgui::draw_colored_text( string_format( "%s:",
                get_character_stat_name( i ) ), c_light_gray );
        }
        ImGui::NewLine();
        ImGui::TableNextColumn();
        display_stat_value( who.get_str(), who.get_str_base() );
        display_stat_value( who.get_dex(), who.get_dex_base() );
        display_stat_value( who.get_int(), who.get_int_base() );
        display_stat_value( who.get_per(), who.get_per_base() );

        ImGui::EndTable();
    }

    if( draw_description ) {
        draw_description();
    } else {
        char_creation::draw_age( who );
        char_creation::draw_height( who );
        char_creation::draw_blood( who );
    }
}

void draw_character_skills( const Character &who )
{
    cataimgui::draw_colored_text( _( "Skills:" ), COL_HEADER );
    if( ImGui::BeginTable( "SKILL_TABLE", 2,
                           ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX ) ) {
        std::vector<const Skill *> skillslist = Skill::get_skills_sorted_by( [&]( const Skill & a,
        const Skill & b ) {
            const int level_a = who.get_skill_level_object( a.ident() ).exercised_level();
            const int level_b = who.get_skill_level_object( b.ident() ).exercised_level();
            return localized_compare( std::make_pair( -level_a, a.name() ),
                                      std::make_pair( -level_b, b.name() ) );
        } );

        for( const Skill *skill : skillslist ) {
            const skill_id checked_skill = skill->ident();
            int skill_level = who.get_skill_level( checked_skill );

            // Handle skills from professions
            //if (pool != pool_type::TRANSFER) {
            for( auto &prof_skill : who.identity().prof->skills() ) {
                if( prof_skill.first == checked_skill ) {
                    skill_level += prof_skill.second;
                    break;
                }
            }
            //}

            // Handle skills from hobbies
            for( const profession *hobby : who.identity().hobbies ) {
                for( auto &hobby_skill : hobby->skills() ) {
                    if( hobby_skill.first == checked_skill ) {
                        skill_level = std::max( skill_level, hobby_skill.second );
                        break;
                    }
                }
            }

            skill_level = std::clamp( skill_level, MIN_SKILL, MAX_SKILL );
            if( skill_level > 0 ) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                cataimgui::draw_colored_text( string_format( "%s:", skill->name() ), c_light_gray );
                ImGui::TableNextColumn();
                cataimgui::draw_colored_text( string_format( "%d", skill_level ), c_light_gray );
                //has_skills = true;
            }
        }
        ImGui::EndTable();
    }
}

void draw_starting_vehicle( const Character &who )
{
    const vproto_id scen_veh = get_scenario()->vehicle();
    const vproto_id prof_veh = who.identity().prof->vehicle();

    std::string vehicle_header = _( "Starting vehicle: " );
    std::string vehicle_details = _( "None!" );
    if( scen_veh ) {
        vehicle_header = _( "Starting vehicle (scenario):" );
        vehicle_details = scen_veh->name.translated();
    } else if( prof_veh ) {
        vehicle_header = _( "Starting vehicle (profession): " );
        vehicle_details = prof_veh->name.translated();
    }
    cataimgui::draw_colored_text( vehicle_header, COL_HEADER );
    cataimgui::draw_colored_text( vehicle_details, COL_NOTE_MINOR );
}

void draw_character_proficiencies( const Character &who )
{
    // Load in proficiencies from profession and hobbies
    std::vector<proficiency_id> prof_proficiencies = who.identity().prof->proficiencies();
    const std::vector<proficiency_id> &known_proficiencies = who.progression()._proficiencies->known_profs();
    prof_proficiencies.insert( prof_proficiencies.end(), known_proficiencies.begin(),
                               known_proficiencies.end() );
    for( const profession *profession : who.identity().hobbies ) {
        for( const proficiency_id &proficiency : profession->proficiencies() ) {
            // Do not add duplicate proficiencies
            if( std::find( prof_proficiencies.begin(), prof_proficiencies.end(),
                           proficiency ) == prof_proficiencies.end() ) {
                prof_proficiencies.push_back( proficiency );
            }
        }
    }

    cataimgui::draw_colored_text( _( "Proficiencies:" ), COL_HEADER );
    if( prof_proficiencies.empty() ) {
        cataimgui::draw_colored_text( _( "None!" ), c_light_red );
    } else {

        for( const proficiency_id &prof : prof_proficiencies ) {
            cataimgui::draw_colored_text( prof->name(), c_light_gray );
        }
    }
}

void draw_character_traits( const Character &who )
{
    cataimgui::draw_colored_text( _( "Traits:" ), COL_HEADER );
    trait_group::Trait_list traits_list = who.get_mutations_variants( false );
    std::sort( traits_list.begin(), traits_list.end(), trait_var_display_sort );
    for( const trait_and_var &character_trait : traits_list ) {
        const nc_color trait_color = character_trait.trait->get_display_color();
        cataimgui::draw_colored_text( character_trait.name(), trait_color );
    }
}

void draw_stat_details( avatar &u )
{
    std::string description_str;
    character_stat selected_stat = static_cast<character_stat>( cc_uistate.selected_stat_index );
    switch( selected_stat ) {
        case character_stat::STRENGTH: {
            ccb::domains::character::recalc_hp( u );
            u.set_stored_kcal( u.get_healthy_kcal() );
            description_str =
                string_format( _( "Base HP: %d" ), u.get_part_hp_max( bodypart_id( "head" ) ) )
                + string_format( _( "\nCarry weight: %.1f %s" ), convert_weight( u.weight_capacity() ),
                                 weight_units() )
                + string_format( _( "\nResistance to knock down effect when hit: %.1f" ), u.stability_roll() )
                + string_format( _( "\nIntimidation skill: %i" ), u.intimidation() )
                + string_format( _( "\nMaximum oxygen: %i" ), u.get_oxygen_max() )
                + string_format( _( "\nShout volume: %i" ), ccb::domains::character::get_shout_volume( u ) )
                + string_format( _( "\nLifting strength: %i" ), ccb::domains::character::get_lift_str( u ) )
                + string_format( _( "\nMove cost while swimming: %i" ), ccb::domains::character::swim_speed( u ) )
                + colorize(
                    string_format( _( "\nBash damage bonus: %.1f" ), ccb::domains::character::bonus_damage( u,  false ) ),
                    COL_STAT_BONUS )
                + _( "\n\nAffects:" )
                + colorize(
                    _( "\n- Throwing range, accuracy, and damage"
                       "\n- Reload speed for weapons using muscle power to reload"
                       "\n- Pull strength of some mutations"
                       "\n- Resistance for being pulled or grabbed by some monsters"
                       "\n- Speed of corpses pulping"
                       "\n- Speed and effectiveness of prying things open, chopping wood, and mining"
                       "\n- Chance of escaping grabs and traps"
                       "\n- Power produced by muscle-powered vehicles"
                       "\n- Most aspects of melee combat"
                       "\n- Effectiveness of smashing furniture or terrain"
                       "\n- Resistance to many diseases and poisons"
                       "\n- Ability to drag heavy objects and grants bonus to speed when dragging them"
                       "\n- Ability to wield heavy weapons with one hand"
                       "\n- Ability to manage gun recoil"
                       "\n- Duration of action of various drugs and alcohol" ),
                    c_green );
        }
        break;

        case character_stat::DEXTERITY: {
            description_str =
                colorize(
                    string_format( _( "Melee to-hit bonus: %+.2f" ), ccb::domains::character::get_melee_hit_base( u ) ),
                    ccb::domains::character::get_melee_hit_base( u ) >= 0 ? COL_STAT_BONUS : COL_STAT_PENALTY );
            description_str += colorize(
                                   string_format( _( "\nThrowing penalty per target's dodge: +%d" ),
                                                  ccb::domains::character::throw_dispersion_per_dodge( u,  false ) ), COL_STAT_PENALTY );
            if( ccb::domains::character::ranged_dex_mod( u ) != 0 ) {
                description_str += colorize( string_format( _( "\nRanged penalty: -%d" ),
                    std::abs( ccb::domains::character::ranged_dex_mod( u ) ) ), COL_STAT_PENALTY );
            } else {
                description_str += "\n";
            }
            description_str +=
                string_format( _( "\nDodge skill: %.f" ), u.get_dodge() )
                + string_format( _( "\nMove cost while swimming: %i" ), ccb::domains::character::swim_speed( u ) )
                + _( "\n\nAffects:" )
                + colorize(
                    _( "\n- Effectiveness of lockpicking"
                       "\n- Resistance for being grabbed by some monsters"
                       "\n- Chance of escaping grabs and traps"
                       "\n- Effectiveness of disarming traps"
                       "\n- Chance of success when manipulating with gun modifications"
                       "\n- Effectiveness of repairing and modifying clothes and armor"
                       "\n- Attack speed and chance of critical hits in melee combat"
                       "\n- Effectiveness of stealing"
                       "\n- Throwing speed"
                       "\n- Aiming speed"
                       "\n- Speed and effectiveness of chopping wood with powered tools"
                       "\n- Chance to avoid traps"
                       "\n- Chance to get better results when butchering corpses or cutting items"
                       "\n- Chance of avoiding cuts on sharp terrain"
                       "\n- Chance of losing control of vehicle when driving"
                       "\n- Chance of damaging melee weapon on attack"
                       "\n- Damage from falling" ),
                    c_green );
        }
        break;

        case character_stat::INTELLIGENCE: {
            const int read_spd = ccb::domains::character::read_speed( u );
            description_str =
                colorize( string_format( _( "Read times: %d%%" ), read_spd ),
                          ( read_spd == 100 ? COL_STAT_NEUTRAL :
                            ( read_spd < 100 ? COL_STAT_BONUS : COL_STAT_PENALTY ) ) )
                + string_format( _( "\nPersuade/lie skill: %i" ), ccb::domains::character::persuade_skill( u ) )
                + colorize( string_format( _( "\nCrafting bonus: %2d%%" ), u.get_int() ),
                            COL_STAT_BONUS )
                + _( "\n\nAffects:" )
                + colorize(
                    _( "\n- Speed of 'catching up' practical experience to theoretical knowledge"
                       "\n- Detection and disarming traps"
                       "\n- Chance of success when installing bionics"
                       "\n- Chance of success when manipulating with gun modifications"
                       "\n- Chance to learn a recipe when crafting from a book"
                       "\n- Chance to learn martial arts techniques when using CQB bionic"
                       "\n- Chance of hacking computers and card readers"
                       "\n- Chance of successful robot reprogramming"
                       "\n- Chance of successful decrypting memory cards"
                       "\n- Chance of bypassing vehicle security system"
                       "\n- Chance to get better results when disassembling items"
                       "\n- Chance of being paralyzed by fear attack" ),
                    c_green );
        }
        break;

        case character_stat::PERCEPTION: {
            if( ccb::domains::character::ranged_per_mod( u ) > 0 ) {
                description_str =
                    colorize( string_format( _( "Aiming penalty: -%d" ), ccb::domains::character::ranged_per_mod( u ) ),
                              COL_STAT_PENALTY );
            }
            description_str +=
                string_format( _( "\nPersuade/lie skill: %i" ), ccb::domains::character::persuade_skill( u ) )
                + _( "\n\nAffects:" )
                + colorize(
                    _( "\n- Speed of 'catching up' practical experience to theoretical knowledge"
                       "\n- Time needed for safe cracking"
                       "\n- Sight distance on game map and overmap"
                       "\n- Effectiveness of stealing"
                       "\n- Throwing accuracy"
                       "\n- Chance of losing control of vehicle when driving"
                       "\n- Chance of spotting camouflaged creatures"
                       "\n- Effectiveness of lockpicking"
                       "\n- Effectiveness of foraging"
                       "\n- Precision when examining wounds and using first aid skill"
                       "\n- Detection and disarming traps"
                       "\n- Morale bonus when playing a musical instrument"
                       "\n- Effectiveness of repairing and modifying clothes and armor"
                       "\n- Chance of critical hits in melee combat" ),
                    c_green );
        }
        break;
        default:
            break;
    }
    cataimgui::draw_colored_text( description_str, ImGui::GetContentRegionAvail().x );
}

std::string stat_level_description( int stat_value )
{
    // Breakpoint values are largely borrowed from GAME_BALANCE.md.
    std::string description;
    if( stat_value >= 20 ) {
        //~Description of a character's main stats. Should not exceed 18 characters of width.
        description = _( "inhuman" );
    } else if( stat_value > 14 ) {
        //~Description of a character's main stats. Should not exceed 18 characters of width.
        description = _( "extraordinary" );
    } else if( stat_value > 12 ) {
        //~Description of a character's main stats. Should not exceed 18 characters of width.
        description = _( "top 1%" );
    } else if( stat_value > 10 ) {
        //~Description of a character's main stats. Should not exceed 18 characters of width.
        description = _( "top 10%" );
    } else if( stat_value > 8 ) {
        //~Description of a character's main stats. Should not exceed 18 characters of width.
        description = _( "above average" );
    } else if( stat_value == 8 ) { // special handling
        //~Description of a character's main stats. Should not exceed 18 characters of width.
        description = _( "average human" );
    } else if( stat_value > 6 ) {
        //~Description of a character's main stats. Should not exceed 18 characters of width.
        description = _( "below average" );
    } else if( stat_value > 4 ) {
        //~Description of a character's main stats. Should not exceed 18 characters of width.
        description = _( "impaired" );
    } else if( stat_value >= 0 ) {
        //~Description of a character's main stats. Should not exceed 18 characters of width.
        description = _( "incapacitated" );
    }

    return description;
}


std::string get_character_stat_header( int selected_stat_index )
{
    const int stat_value = cc_uistate.stats[selected_stat_index];
    return string_format( _( "%s: %d (%s)" ), get_character_stat_name( selected_stat_index ),
                          stat_value,
                          stat_level_description( stat_value ) );
}

const mutation_variant *variant_trait_selection_menu( const trait_id &cur_trait )
{
    // Because the keys will change on each loop if I clear the entries, and
    // if I don't clear the entries, the menu bugs out
    static std::array<int, 60> keys = { '0', '1', '2', '3', '4', '5', '6', '7', '8', '9',
                                        'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm',
                                        'n', 'o', 'p',/*q */'r', 's', 't',/*u */'v', 'w', 'x', 'y', 'z',
                                        'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M',
                                        'N', 'O', 'P', 'Q', 'R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y', 'Z'
                                      };
    uilist menu;
    const mutation_variant *ret = nullptr;
    avatar &pc = get_avatar();
    std::vector<const mutation_variant *> variants;
    variants.reserve( cur_trait->variants.size() );
    for( const std::pair<const std::string, mutation_variant> &pr : cur_trait->variants ) {
        if( ccb::domains::character::has_trait_variant( pc,  { cur_trait, pr.first } ) ) {
            ret = &pr.second;
        }
        variants.emplace_back( &pr.second );
    }

#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        std::vector<adaptive_imgui_dialog::entry> entries;
        entries.reserve( variants.size() + 1 );
        entries.push_back( { ret != nullptr ? _( "Unselect" ) : _( "Unselected" ),
                             _( "Remove this trait." ), true, false } );
        int initial_selection = 0;
        for( size_t index = 0; index < variants.size(); ++index ) {
            const mutation_variant *variant = variants[index];
            entries.push_back( { variant->alt_name.translated(),
                                 variant->alt_description.translated(), true, false } );
            if( ret == variant ) {
                initial_selection = static_cast<int>( index ) + 1;
            }
        }
        const std::optional<int> selected = adaptive_imgui_dialog::select(
                                                _( "Which trait?" ), entries, cur_trait->name(),
                                                initial_selection );
        if( !selected ) {
            return ret;
        }
        return *selected == 0 ? nullptr : variants[*selected - 1];
    }
#endif

    menu.title = _( "Which trait?" );
    menu.desc_enabled = true;
    menu.allow_cancel = false;
    int idx;
    do {
        menu.entries.clear();
        idx = 0;
        menu.addentry_desc( idx, true, 'u', ret != nullptr ? _( "Unselect" ) :
                            colorize( _( "Unselected" ), c_white ),
                            _( "Remove this trait." ) );
        ++idx;
        for( const mutation_variant *var : variants ) {
            std::string name = var->alt_name.translated();
            menu.addentry_desc( idx, true, keys[( idx - 1 ) % keys.size()],
                                ( ret && ret == var ) ? colorize( name, c_white ) : name,
                                var->alt_description.translated() );
            ++idx;
        }
        menu.addentry_desc( idx, true, 'q', _( "Done" ), _( "Exit menu." ) );
        menu.query();
        if( menu.ret == 0 ) {
            ret = nullptr;
        } else if( menu.ret < idx ) {
            ret = variants[menu.ret - 1];
        }
    } while( menu.ret != idx );
    return ret;
}

void draw_profession_header( const avatar &u )
{
    const std::vector<profession_id> &sorted_profs = cc_uistate.sorted_professions;
    const int selected_profession_index = cc_uistate.selected_profession_index;
    const profession &selected_profession = sorted_profs[selected_profession_index].obj();

    if( get_option<bool>( "SHOW_OVERMAP_MOD_SOURCE" ) ) {
        draw_colored_text_wrap( get_origin( selected_profession.src ), COL_NOTE_MINOR );
        draw_spacer();
    }
    draw_colored_text_wrap( _( "Profession story:" ), COL_HEADER );
    if( !selected_profession.can_pick().success() ) {
        draw_colored_text_wrap( selected_profession.can_pick().str(), c_red );
    }
    draw_colored_text_wrap( selected_profession.description( u.identity().male ), COL_NOTE_MINOR );
}

void draw_header( bool &drawn_anything, const std::string &title )
{
    if( !drawn_anything ) {
        drawn_anything = true;
    } else {
        draw_spacer();
    }
    draw_colored_text_wrap( title, COL_HEADER );
}

void draw_profession_addictions( bool &drawn_anything, const std::string &header,
                                 const profession &selected_profession )
{
    const auto prof_addictions = selected_profession.addictions();
    if( !prof_addictions.empty() ) {
        draw_header( drawn_anything, header );
        for( const addiction &a : prof_addictions ) {
            const char *format = pgettext( "set_profession_addictions", "%1$s (%2$d)" );
            draw_colored_text_wrap( string_format( format, a.type->get_name().translated(), a.intensity ),
                                    COL_NOTE_MINOR );
        }
    }
}

void draw_profession_traits( bool &drawn_anything, const std::string &header,
                             const profession &selected_profession )
{
    const std::vector<trait_and_var> &prof_traits = selected_profession.get_locked_traits();
    if( !prof_traits.empty() ) {
        draw_header( drawn_anything, header );
        for( const trait_and_var &t : prof_traits ) {
            draw_colored_text_wrap( t.name(), COL_NOTE_MINOR );
        }
    }
}

void draw_profession_proficiencies( bool &drawn_anything, const std::string &header,
                                    const profession &selected_profession )
{
    std::vector<proficiency_id> prof_proficiencies = selected_profession.proficiencies();
    if( !prof_proficiencies.empty() ) {
        draw_header( drawn_anything, header );
        for( const proficiency_id &prof : prof_proficiencies ) {
            draw_colored_text_wrap( prof->name(), COL_NOTE_MINOR );
        }
    }
}

void draw_profession_bionics( bool &drawn_anything, const std::string &header,
                              const profession &selected_profession )
{
    // active bionics shown first
    auto prof_CBMs = selected_profession.CBMs();
    if( !prof_CBMs.empty() ) {
        draw_header( drawn_anything, header );

        std::sort( std::begin( prof_CBMs ), std::end( prof_CBMs ), []( const bionic_id & a,
        const bionic_id & b ) {
            return a->activated && !b->activated;
        } );

        for( const auto &b : prof_CBMs ) {
            const bionic_data &cbm = b.obj();
            std::string format = "%s";
            if( cbm.activated && cbm.has_flag( json_flag_BIONIC_TOGGLED ) ) {
                format = _( "%s (toggled)" );
            } else if( cbm.activated ) {
                format = _( "%s (activated)" );
            }
            draw_colored_text_wrap( string_format( format, cbm.name.translated() ), COL_NOTE_MINOR );
        }
    }
}

void draw_profession_spells( bool &drawn_anything, const std::string &header,
                             const profession &selected_profession )
{
    if( !selected_profession.spells().empty() ) {
        draw_header( drawn_anything, header );
        for( const std::pair<const spell_id, int> &spell_pair : selected_profession.spells() ) {
            draw_colored_text_wrap( string_format( _( "%s level %d" ), spell_pair.first->name,
                                                   spell_pair.second ), COL_NOTE_MINOR );
        }
    }
}

void draw_profession_missions( bool &drawn_anything, const std::string &header,
                               const profession &selected_profession )
{
    if( !selected_profession.missions().empty() ) {
        draw_header( drawn_anything, header );
        for( mission_type_id mission_id : selected_profession.missions() ) {
            draw_colored_text_wrap( mission_type::get( mission_id )->tname(), COL_NOTE_MINOR );
        }
    }
}

void draw_profession_details()
{
    const std::vector<profession_id> &sorted_profs = cc_uistate.sorted_professions;
    const int selected_profession_index = cc_uistate.selected_profession_index;
    const profession &selected_profession = sorted_profs[selected_profession_index].obj();

    bool drawn_anything = false;

    if( !selected_profession.get_requirements().empty() ) {
        draw_header( drawn_anything, _( "Profession requirements:" ) );
        ret_val<void> can_pick_prof = selected_profession.can_pick();
        if( can_pick_prof.success() ) {
            std::vector<std::string> req_names;
            for( const achievement_id &req : selected_profession.get_requirements() ) {
                req_names.emplace_back( req->name().translated() );
            }
            draw_colored_text_wrap( string_format( n_gettext( _( "Completed \"%s\"\n" ), _( "Completed: %s\n" ),
                    req_names.size() ), enumerate_as_string( req_names ) ),
                                    COL_NOTE_MINOR );
        } else { // fail, can't pick so display ret_val's reason
            draw_colored_text_wrap( can_pick_prof.str(), c_red );
        }
    }

    draw_profession_addictions( drawn_anything, _( "Profession addictions:" ), selected_profession );
    draw_profession_traits( drawn_anything, _( "Profession traits:" ), selected_profession );

    // Profession martial art styles
    const auto prof_ma_known = selected_profession.ma_known();
    const auto prof_ma_choices = selected_profession.ma_choices();
    int ma_amount = selected_profession.ma_choice_amount;

    if( !prof_ma_known.empty() || !prof_ma_choices.empty() ) {
        draw_header( drawn_anything, _( "Profession martial arts:" ) );
        if( !prof_ma_known.empty() ) {
            draw_colored_text_wrap( _( "Known:" ), c_cyan );
            for( const matype_id &ma : prof_ma_known ) {
                const martialart &style = ma.obj();
                draw_colored_text_wrap( style.name.translated(), c_cyan );
            }
        }
        if( !prof_ma_known.empty() && !prof_ma_choices.empty() ) {
            ImGui::NewLine();
        }
        if( !prof_ma_choices.empty() ) {
            draw_colored_text_wrap( string_format( _( "Choose %d:" ), ma_amount ), c_cyan );
            for( const matype_id &ma : prof_ma_choices ) {
                const martialart &style = ma.obj();
                draw_colored_text_wrap( style.name.translated(), c_cyan );
            }
        }
    }

    // Profession skills
    const profession::StartingSkillList prof_skills = selected_profession.skills();
    if( !prof_skills.empty() ) {
        draw_header( drawn_anything, _( "Profession skills:" ) );
        for( const auto &sl : prof_skills ) {
            const char *format = pgettext( "set_profession_skill", "%1$s (%2$d)" );
            draw_colored_text_wrap( string_format( format, sl.first.obj().name(),
                                                   sl.second ), COL_NOTE_MINOR );
        }
    }

    draw_profession_bionics( drawn_anything, _( "Profession bionics:" ), selected_profession );
    draw_profession_proficiencies( drawn_anything, _( "Profession proficiencies:" ),
                                   selected_profession );

    std::vector<recipe_id> prof_recipe = selected_profession.recipes();
    if( !prof_recipe.empty() ) {
        draw_header( drawn_anything, _( "Profession recipes:" ) );
        for( const recipe_id &recipe : prof_recipe ) {
            draw_colored_text_wrap( recipe->result_name(), COL_NOTE_MINOR );
        }
    }

    if( !selected_profession.pets().empty() ) {
        draw_header( drawn_anything, _( "Profession pets:" ) );
        for( const mtype_id &elem : selected_profession.pets() ) {
            monster mon( elem ); // why not get name from mtype?
            draw_colored_text_wrap( mon.get_name(), COL_NOTE_MINOR );
        }
    }

    if( selected_profession.vehicle() ) {
        draw_header( drawn_anything, _( "Profession vehicle:" ) );
        vproto_id veh_id = selected_profession.vehicle();
        draw_colored_text_wrap( veh_id->name.translated(), COL_NOTE_MINOR );
    }

    draw_profession_spells( drawn_anything, _( "Profession spells:" ), selected_profession );
    draw_profession_missions( drawn_anything, _( "Profession missions:" ), selected_profession );

    std::optional<int> cash = selected_profession.starting_cash();
    if( cash.has_value() ) {
        draw_header( drawn_anything, _( "Profession money:" ) );
        draw_colored_text_wrap( format_money( cash.value() ), COL_NOTE_MINOR );
    }
}

void draw_profession_inventory_items( const std::string &category,
                                      const std::vector<std::string> &item_names )
{
    draw_colored_text_wrap( category, c_cyan );

    if( item_names.empty() ) {
        draw_colored_text_wrap( _( "None" ), COL_NOTE_MINOR );
    } else {
        for( const std::string &item_name : item_names ) {
            draw_colored_text_wrap( item_name, COL_NOTE_MINOR );
        }
    }
}

void draw_profession_inventory( const avatar &u )
{
    const std::vector<profession_id> &sorted_profs = cc_uistate.sorted_professions;
    const int selected_profession_index = cc_uistate.selected_profession_index;
    const profession &selected_profession = sorted_profs[selected_profession_index].obj();

    if( cc_uistate.cached_profession_inventory.empty() ) {
        cc_uistate.cached_profession_inventory = selected_profession.items( outfit, u.get_mutations() );
    }
    const std::list<item> &prof_items = cc_uistate.cached_profession_inventory;

    draw_colored_text_wrap( _( "Profession items:" ), COL_HEADER );
    if( prof_items.empty() ) {
        ImGui::NewLine();
        draw_colored_text_wrap( pgettext( "set_profession_item", "None" ), COL_NOTE_MINOR );
    } else {
        // TODO: If the item group is randomized *at all*, these will be different each time
        // and it won't match what you actually start with
        // TODO: Put like items together like the inventory does, so we don't have to scroll
        // through a list of a dozen forks.
        std::vector<std::string> assembled_wielded;
        std::vector<std::string> assembled_worn;
        std::vector<std::string> assembled_inventory;
        for( const item &it : prof_items ) {
            if( it.has_flag( json_flag_no_auto_equip ) ) { // NOLINT(bugprone-branch-clone)
                assembled_inventory.emplace_back( it.display_name() );
            } else if( it.has_flag( json_flag_auto_wield ) ) {
                assembled_wielded.emplace_back( it.display_name() );
            } else if( it.is_armor() ) {
                assembled_worn.emplace_back( it.display_name() );
            } else {
                assembled_inventory.emplace_back( it.display_name() );
            }
        }

        draw_profession_inventory_items( _( "Wielded:" ), assembled_wielded );
        draw_profession_inventory_items( _( "Worn:" ), assembled_worn );
        draw_profession_inventory_items( _( "Inventory:" ), assembled_inventory );
    }
}

void draw_hobby_header( const avatar &u )
{
    const profession &selected_hobby = *cc_uistate.get_selected_hobby();
    draw_colored_text_wrap( _( "Background story:" ), COL_HEADER );
    draw_colored_text_wrap( selected_hobby.description( u.identity().male ), COL_NOTE_MINOR );
}

void draw_hobby_details()
{
    const profession &selected_hobby = *cc_uistate.get_selected_hobby();
    bool drawn_anything = false;

    draw_profession_addictions( drawn_anything, _( "Background addictions:" ), selected_hobby );
    draw_profession_traits( drawn_anything, _( "Background traits:" ), selected_hobby );

    // Background skills
    const profession::StartingSkillList prof_skills = selected_hobby.skills();
    if( !prof_skills.empty() ) {
        draw_header( drawn_anything, _( "Background skill experience:" ) );
        for( const auto &sl : prof_skills ) {
            const Skill &skill = sl.first.obj();
            const int level = sl.second;
            if( level < 1 ) {
                debugmsg( "Unexpected skill level for %s: %d", skill.ident().str(), level );
                continue;
            }
            std::string skill_degree;
            if( level == 1 ) {
                skill_degree = pgettext( "set_profession_skill", "beginner" );
            } else if( level == 2 ) {
                skill_degree = pgettext( "set_profession_skill", "intermediate" );
            } else if( level == 3 ) {
                skill_degree = pgettext( "set_profession_skill", "competent" );
            } else {
                skill_degree = pgettext( "set_profession_skill", "advanced" );
            }
            draw_colored_text_wrap( string_format( "%s (%s)", skill.name(),
                                                   skill_degree ), COL_NOTE_MINOR );
        }
    }

    draw_profession_proficiencies( drawn_anything, _( "Background proficiencies:" ), selected_hobby );
    draw_profession_bionics( drawn_anything, _( "Background bionics:" ), selected_hobby );
    draw_profession_spells( drawn_anything, _( "Background spells:" ), selected_hobby );
    draw_profession_missions( drawn_anything, _( "Background missions:" ), selected_hobby );
}

void draw_hobby_selected( const avatar &u )
{
    cataimgui::draw_colored_text( _( "Backgrounds Selected:" ), COL_HEADER );
    for( const profession *hobby : u.identity().hobbies ) {
        cataimgui::draw_colored_text( hobby->gender_appropriate_name( u.identity().male ), COL_NOTE_MINOR );
    }
}

void draw_skill_details( const avatar &u,
                         const std::map<skill_id, int> &prof_skills, skill_id currentSkill )
{
    draw_colored_text_wrap( _( "Your skill level grants access to the following recipes:" ), c_white );
    draw_spacer();

    std::string assembled;
    // We want recipes from profession skills displayed, but
    // without boosting the skills. Copy the skills, and boost the copy
    SkillLevelMap with_prof_skills = ccb::domains::character::get_all_skills( u );
    for( const auto &sk : prof_skills ) {
        with_prof_skills.mod_skill_level( sk.first, sk.second );
    }

    //TODO: this recipe list is not easily navigable, put it in a searchable list
    std::map<std::string, std::vector<std::pair<std::string, int> > > recipes;
    for( const auto &e : recipe_dict ) {
        const recipe &r = e.second;
        if( r.is_practice() || r.has_flag( "SECRET" ) ) {
            continue;
        }
        //Find out if the current skill and its level is in the requirement list
        auto req_skill = r.required_skills.find( currentSkill );
        int skill = req_skill != r.required_skills.end() ? req_skill->second : 0;
        bool would_autolearn_recipe =
            recipe_dict.all_autolearn().count( &r ) &&
            with_prof_skills.meets_skill_requirements( r.autolearn_requirements );

        if( !would_autolearn_recipe && !r.never_learn &&
            ( r.skill_used == currentSkill || skill > 0 ) &&
            with_prof_skills.has_recipe_requirements( r ) ) {

            recipes[r.skill_used->name()].emplace_back( r.result_name( /*decorated=*/true ),
                    ( skill > 0 ) ? skill : r.difficulty );
        }
        // TODO: Find out why kevlar gambeson hood disppears when going from tailoring 7->8
    }

    for( auto &elem : recipes ) {
        std::sort( elem.second.begin(), elem.second.end(),
                   []( const std::pair<std::string, int> &lhs,
        const std::pair<std::string, int> &rhs ) {
            return localized_compare( std::make_pair( lhs.second, lhs.first ),
                                      std::make_pair( rhs.second, rhs.first ) );
        } );

        const std::string rec_temp = enumerate_as_string( elem.second.begin(), elem.second.end(),
        []( const std::pair<std::string, int> &rec ) {
            return string_format( "%s (%d)", rec.first, rec.second );
        } );

        if( elem.first == currentSkill->name() ) {
            draw_colored_text_wrap( rec_temp, c_brown );
        } else {
            draw_colored_text_wrap( string_format( "[%s] %s", elem.first, rec_temp ), c_brown );
        }
    }
    if( recipes.empty() ) {
        draw_colored_text_wrap( _( "None!" ), c_light_red );
    }
}

void draw_scenario_details( const avatar &u )
{
    const scenario *current_scenario = cc_uistate.get_selected_scenario();
    if( current_scenario == nullptr ) {
        return;
    }
    std::string assembled;

    if( get_option<bool>( "SHOW_OVERMAP_MOD_SOURCE" ) ) {
        draw_colored_text_wrap( get_origin( current_scenario->src ), COL_NOTE_MINOR );
        draw_spacer();
    }

    char_creation::draw_time_cataclysm_start();
    char_creation::draw_time_game_start();
    draw_spacer();

    draw_colored_text_wrap( _( "Scenario Story:" ), COL_HEADER );
    draw_colored_text_wrap( current_scenario->description( u.identity().male ), COL_NOTE_MINOR );
    draw_spacer();
    const std::optional<achievement_id> scenRequirement = current_scenario->get_requirement();

    if( scenRequirement.has_value() ||
        ( current_scenario->has_flag( "CITY_START" ) && !cities_enabled() ) ) {
        draw_colored_text_wrap( _( "Scenario Requirements:" ), COL_HEADER );
        if( current_scenario->has_flag( "CITY_START" ) && !cities_enabled() ) {
            draw_colored_text_wrap(
                _( "This scenario is not available in this world due to city size settings." ), c_red );
            draw_spacer();
        }
        if( scenRequirement.has_value() ) {
            ret_val<void> can_pick_scenario = current_scenario->can_pick();
            if( can_pick_scenario.success() ) {
                draw_colored_text_wrap(
                    string_format( _( "Completed \"%s\"" ), scenRequirement.value()->name() ), c_green );
            } else { // fail, can't pick so display ret_val's reason
                draw_colored_text_wrap( can_pick_scenario.str(), c_red );
            }
            draw_spacer();
        }
    }

    draw_colored_text_wrap( _( "Scenario Professions:" ), COL_HEADER );
    draw_colored_text_wrap( string_format( _( "%s, default: " ), current_scenario->prof_count_str() ),
                            COL_NOTE_MINOR );

    profession_sorter psorter;
    const auto permitted = current_scenario->permitted_professions();
    const auto default_prof = *std::min_element( permitted.begin(), permitted.end(), psorter );

    draw_colored_text_wrap( default_prof->gender_appropriate_name( u.identity().male ), COL_NOTE_MINOR );

    draw_spacer();
    draw_colored_text_wrap( _( "Scenario Location:" ), COL_HEADER );
    draw_colored_text_wrap( string_format( _( "%s (%d locations, %d variants)" ),
                                           current_scenario->start_name(),
                                           current_scenario->start_location_count(),
                                           current_scenario->start_location_targets_count() ), COL_NOTE_MINOR );
    draw_spacer();

    if( current_scenario->vehicle() ) {
        draw_colored_text_wrap( _( "Scenario Vehicle:" ), COL_HEADER );
        draw_colored_text_wrap( current_scenario->vehicle()->name.translated(), COL_NOTE_MINOR );
        draw_spacer();
    }

    if( !current_scenario->missions().empty() ) {
        draw_colored_text_wrap( _( "Scenario missions:" ), COL_HEADER );
        for( mission_type_id mission_id : current_scenario->missions() ) {
            draw_colored_text_wrap( mission_type::get( mission_id )->tname(), COL_NOTE_MINOR );
        }
        draw_spacer();
    }

    //TODO: Move this to JSON?
    const std::vector<std::pair<std::string, std::string>> flag_descriptions = {
        { "FIRE_START", translate_marker( "Fire nearby" ) },
        { "SUR_START", translate_marker( "Zombies nearby" ) },
        { "HELI_CRASH", translate_marker( "Various limb wounds" ) },
        { "LONE_START", translate_marker( "No starting NPC" ) },
        { "BORDERED", translate_marker( "Starting location is bordered by an immense wall" ) },
    };

    bool flag_header_added = false;
    for( const std::pair<std::string, std::string> &flag_pair : flag_descriptions ) {
        if( current_scenario->has_flag( std::get<0>( flag_pair ) ) ) {
            if( !flag_header_added ) {
                draw_colored_text_wrap( _( "Scenario Flags:" ), COL_HEADER );
                flag_header_added = true;
            }
            draw_colored_text_wrap( _( std::get<1>( flag_pair ) ), COL_NOTE_MINOR );
        }
    }
}

namespace
{
enum description_selector {
    NAME,
    GENDER,
    OUTFIT,
    HEIGHT,
    AGE,
    BLOOD,
    LOCATION
};
} // namespace

void draw_name( const avatar &you, bool no_name_entered )
{
    std::string displayed_player_name;
    const nc_color special_case_color = c_light_gray;

    if( no_name_entered ) {
        displayed_player_name = colorize( _( "--- NO NAME ENTERED ---" ), special_case_color );
    } else if( you.identity().name.empty() ) {
        displayed_player_name = colorize( _( "--- RANDOM NAME ---" ), special_case_color );
    } else {
        displayed_player_name = you.identity().name;
    }
    draw_action_button( _( "Name:" ), "CHANGE_NAME" );
    ImGui::SameLine();
    cataimgui::draw_colored_text( displayed_player_name, c_white );
}

std::string get_gender_string( bool male )
{
    return male ? colorize( _( "Male" ), c_light_cyan ) : colorize( _( "Female" ), c_pink );
}

void draw_gender( const avatar &you )
{
    draw_action_button( _( "Gender:" ), "CHANGE_GENDER" );
    ImGui::SameLine();
    cataimgui::draw_colored_text( get_gender_string( you.identity().male ), c_white );
}

void draw_outfit()
{
    draw_action_button( _( "Outfit:" ), "CHANGE_OUTFIT" );
    ImGui::SameLine();
    cataimgui::draw_colored_text( get_gender_string( outfit ), c_white );
}

void draw_height( const Character &you )
{
    draw_action_button( _( "Height:" ), "CHANGE_HEIGHT" );
    ImGui::SameLine();
    cataimgui::draw_colored_text( ccb::domains::character::height_string( you ), c_light_gray );
}

void draw_age( const Character &you )
{
    draw_action_button( _( "Age:" ), "CHANGE_AGE" );
    ImGui::SameLine();
    cataimgui::draw_colored_text( ccb::domains::character::age_string( you,  get_scenario()->start_of_game() ), c_light_gray );
}

void draw_blood( const Character &you )
{
    draw_action_button( _( "Blood type:" ), "CHANGE_BLOOD_TYPE" );
    ImGui::SameLine();
    cataimgui::draw_colored_text( io::enum_to_string( you.body_state().my_blood_type ) +
                                  ( you.body_state().blood_rh_factor ? "+" : "-" ), c_light_gray );
}

void draw_scenario_profession( const avatar &you )
{
    draw_colored_text_wrap( string_format( _( "Scenario: %s  Profession: %s" ),
                                           colorize( get_scenario()->gender_appropriate_name( you.identity().male ), c_light_gray ),
                                           colorize( you.identity().prof->gender_appropriate_name( you.identity().male ), c_light_gray ) ), c_white );
}

void draw_time_cataclysm_start()
{
    draw_action_button( _( "Start of cataclysm:" ), "CHANGE_START_OF_CATACLYSM" );
    ImGui::SameLine();
    cataimgui::draw_colored_text( to_string( get_scenario()->start_of_cataclysm(), true ),
                                  c_light_gray );
}

void draw_time_game_start()
{
    draw_action_button( _( "Start of game:" ), "CHANGE_START_OF_GAME" );
    ImGui::SameLine();
    cataimgui::draw_colored_text( to_string( get_scenario()->start_of_game(), true ), c_light_gray );
}

static void draw_location( avatar &you )
{
    std::string random_start_location_text = string_format( n_gettext(
            "<color_red>* Random location *</color> (<color_white>%d</color> variant)",
            "<color_red>* Random location *</color> (<color_white>%d</color> variants)",
            get_scenario()->start_location_targets_count() ), get_scenario()->start_location_targets_count() );

    if( get_scenario()->start_location_targets_count() == 1 ) {
        random_start_location_text = get_scenario()->start_location().obj().name();
    }

    char_creation::draw_action_button( _( "Starting location:" ), "CHOOSE_LOCATION" );
    ImGui::SameLine();
    ImGui::Checkbox( _( "Start on the far outskirts" ), &you.identity().start_outskirts );

    if( you.identity().random_start_location ) {
        cataimgui::draw_colored_text( random_start_location_text, c_red );
    } else {
        // ::find will return empty location if id was not found. Debug msg will be printed too.
        cataimgui::draw_colored_text( string_format( n_gettext( "%s (%d variant)", "%s (%d variants)",
                you.identity().start_location.obj().targets_count() ),
                you.identity().start_location.obj().name(), you.identity().start_location.obj().targets_count() ),
                                      you.identity().random_start_location ? c_red : c_white );
    }
}

static bool show_starting_city()
{
    return get_option<bool>( "SELECT_STARTING_CITY" ) || north_america::offer_starting_city();
}

static void choose_north_american_city( avatar &you )
{
    const auto &places = north_america::cities();
    std::vector<std::pair<std::string, std::string>> regions;
    for( const north_america::place &place : places ) {
        const std::pair<std::string, std::string> region( place.country, place.region );
        if( regions.empty() || regions.back() != region ) {
            regions.push_back( region );
        }
    }

    uilist region_menu;
    region_menu.title = _( "Starting state, province, or territory" );
    region_menu.filtering = true;
    region_menu.addentry( 0, true, 'd', _( "Default (near Boston, Massachusetts)" ) );
    for( size_t i = 0; i < regions.size(); ++i ) {
        region_menu.addentry( i + 1, true, MENU_AUTOASSIGN,
                              string_format( "%s — %s", regions[i].first, regions[i].second ) );
    }
    region_menu.query();
    if( region_menu.ret < 0 ) {
        return;
    }
    if( region_menu.ret == 0 ) {
        you.identity().starting_city.reset();
        you.identity().world_origin.reset();
        return;
    }

    const auto &[country, region] = regions[region_menu.ret - 1];
    uilist city_menu;
    city_menu.title = string_format( _( "Starting city near %s" ), region );
    city_menu.filtering = true;
    for( size_t i = 0; i < places.size(); ++i ) {
        const north_america::place &place = places[i];
        if( place.country == country && place.region == region ) {
            city_menu.addentry( i, true, MENU_AUTOASSIGN, place.name );
        }
    }
    city_menu.query();
    if( city_menu.ret >= 0 ) {
        const north_america::place &place = places[city_menu.ret];
        city selected( place.name );
        std::tie( selected.pos_om, selected.pos ) = project_remain<coords::om>( place.position );
        selected.population = place.population;
        you.identity().world_origin = selected.pos_om;
        you.identity().starting_city = std::move( selected );
    }
}

void draw_starting_city( const avatar &you )
{
    char_creation::draw_action_button( _( "Starting city:" ), "CHOOSE_CITY" );
    if( you.identity().starting_city.has_value() ) {
        cataimgui::draw_colored_text( you.identity().starting_city->name, c_white );
    } else if( north_america::offer_starting_city() ) {
        cataimgui::draw_colored_text( _( "Near Boston, Massachusetts" ), c_white );
    } else {
        cataimgui::draw_colored_text( _( "Random" ), c_light_gray );
    }
}

} // namespace char_creation

std::vector<trait_id> ccb::domains::character::get_base_traits( const Character &char_self )
{
    return std::vector<trait_id>( char_self.body_state().my_traits.begin(), char_self.body_state().my_traits.end() );
}

std::vector<trait_id> Character::get_mutations( bool include_hidden,
        bool ignore_enchantments, const std::function<bool( const mutation_branch & )> &filter ) const
{
    std::vector<trait_id> result;
    result.reserve( body_state_.my_mutations.size() + body_state_.old_mutation_cache->get_mutations().size() );
    for( const std::pair<const trait_id, trait_data> &t : body_state_.my_mutations ) {
        const mutation_branch &mut = t.first.obj();
        if( include_hidden || mut.player_display ) {
            if( filter == nullptr || filter( mut ) ) {
                result.push_back( t.first );
            }
        }
    }
    if( !ignore_enchantments ) {
        for( const trait_id &ench_trait : body_state_.old_mutation_cache->get_mutations() ) {
            if( include_hidden || ench_trait->player_display ) {
                bool found = false;
                for( const trait_id &exist : result ) {
                    if( exist == ench_trait ) {
                        found = true;
                        break;
                    }
                }
                if( !found ) {
                    if( filter == nullptr || filter( ench_trait.obj() ) ) {
                        result.push_back( ench_trait );
                    }
                }
            }
        }
    }
    return result;
}

std::vector<trait_id> ccb::domains::character::get_functioning_mutations( const Character &char_self,  bool include_hidden,
        bool ignore_enchantments, const std::function<bool( const mutation_branch & )> &filter )
{
    std::vector<trait_id> result;
    const auto &test = ignore_enchantments ? char_self.body_state().my_mutations : char_self.body_state().cached_mutations;
    result.reserve( test.size() );
    for( const std::pair<const trait_id, Character::trait_data> &t : test ) {
        if( t.second.corrupted == 0 ) {
            const mutation_branch &mut = t.first.obj();
            if( include_hidden || mut.player_display ) {
                if( filter == nullptr || filter( mut ) ) {
                    result.push_back( t.first );
                }
            }
        }
    }
    return result;
}

std::vector<trait_and_var> Character::get_mutations_variants( bool include_hidden,
        bool ignore_enchantments ) const
{
    std::vector<trait_and_var> result;
    const auto &test = ignore_enchantments ? body_state_.my_mutations : body_state_.cached_mutations;
    result.reserve( test.size() );
    for( const std::pair<const trait_id, trait_data> &t : test ) {
        if( t.second.corrupted == 0 ) {
            if( include_hidden || t.first.obj().player_display ) {
                const std::string &variant = t.second.variant != nullptr ? t.second.variant->id : "";
                result.emplace_back( t.first, variant );
            }
        }
    }
    return result;
}

void ccb::domains::character::clear_mutations( Character &char_self )
{
    while( !char_self.body_state().my_traits.empty() ) {
        char_self.body_state().my_traits.erase( *char_self.body_state().my_traits.begin() );
    }
    while( !char_self.body_state().my_mutations.empty() ) {
        char_self.body_state().my_mutations.erase( char_self.body_state().my_mutations.begin() );
    }
    while( !char_self.body_state().my_mutations_dirty.empty() ) {
        char_self.body_state().my_mutations_dirty.erase( char_self.body_state().my_mutations_dirty.begin() );
    }
    while( !char_self.body_state().cached_mutations.empty() ) {
        const trait_id trait = char_self.body_state().cached_mutations.begin()->first;
        char_self.body_state().cached_mutations.erase( char_self.body_state().cached_mutations.begin() );
        ccb::domains::character::mutation_loss_effect( char_self,  trait );
    }
    char_self.body_state().old_mutation_cache->clear();
    ccb::domains::character::recalc_sight_limits( char_self );
    char_self.calc_encumbrance();
}

void ccb::domains::character::empty_skills( Character &char_self )
{
    for( auto &sk : *char_self.progression()._skills ) {
        sk.second = SkillLevel();
    }
}

void ccb::domains::character::add_traits( Character &char_self )
{
    {
        for( const trait_and_var &tr : char_self.identity().prof->get_locked_traits() ) {
            if( !char_self.has_trait( tr.trait ) ) {
                ccb::domains::character::toggle_trait_deps( char_self,  tr.trait );
            }
        }
        for( const trait_id &tr : get_scenario()->get_locked_traits() ) {
            if( !char_self.has_trait( tr ) ) {
                ccb::domains::character::toggle_trait_deps( char_self,  tr );
            }
        }
    }
}

trait_id ccb::domains::character::random_good_trait( Character &char_self )
{
    return ccb::domains::character::get_random_trait( char_self,  [&char_self]( const mutation_branch & mb ) {
        return mb.points > 0 && ( mb.chargen_allow_npc || char_self.capabilities().requires_prompts );
    } );
}

trait_id ccb::domains::character::random_bad_trait( Character &char_self )
{
    return ccb::domains::character::get_random_trait( char_self,  [&char_self]( const mutation_branch & mb ) {
        return mb.points < 0 &&
               ( ( !char_self.capabilities().requires_prompts && mb.chargen_allow_npc ) ||
                 ( char_self.capabilities().requires_prompts && mb.random_start_allowed ) );
    } );
}

trait_id ccb::domains::character::get_random_trait( Character & /*char_self*/, const std::function<bool( const mutation_branch & )> &func )
{
    std::vector<trait_id> vTraits;

    for( const mutation_branch &traits_iter : mutation_branch::get_all() ) {
        if( func( traits_iter ) && get_scenario()->traitquery( traits_iter.id ) ) {
            vTraits.push_back( traits_iter.id );
        }
    }

    return random_entry( vTraits );
}

void ccb::domains::character::randomize_cosmetic_trait( Character &char_self,  const std::string &mutation_type )
{
    trait_id trait = ccb::domains::character::get_random_trait( char_self,  [mutation_type]( const mutation_branch & mb ) {
        return mb.points == 0 && mb.types.count( mutation_type );
    } );

    if( !ccb::domains::character::has_conflicting_trait( char_self,  trait ) ) {
        char_self.toggle_trait( trait );
    }
}

std::optional<std::string> query_for_template_name()
{
    static const std::set<int> fname_char_blacklist = {
#if defined(_WIN32)
        '\"', '*', '/', ':', '<', '>', '?', '\\', '|',
        '\x01', '\x02', '\x03', '\x04', '\x05', '\x06', '\x07',         '\x09',
        '\x0B', '\x0C',         '\x0E', '\x0F', '\x10', '\x11', '\x12',
        '\x13', '\x14',         '\x16', '\x17', '\x18', '\x19', '\x1A',
        '\x1C', '\x1D', '\x1E', '\x1F'
#else
        '/'
#endif
    };
    std::string title = _( "Name of template:" );
    std::string desc = _( "Keep in mind you may not use special characters like / in filenames" );

    string_input_popup_imgui spop( FULL_SCREEN_WIDTH - utf8_width( title ) - 8 );
    spop.set_label( title );
    spop.set_description( desc );
    for( int character : fname_char_blacklist ) {
        spop.add_callback( callback_input( character ), []() {
            return true;
        } );
    }

    std::string ret = spop.query();
    if( spop.cancelled() ) {
        return std::nullopt;
    } else {
        return ret;
    }
}

void avatar::character_to_template( const std::string &name )
{
    save_template( name, pool_type::TRANSFER );
}

void ccb::domains::character::add_default_background( Character &char_self )
{
    for( const profession_group &prof_grp : profession_group::get_all() ) {
        if( prof_grp.get_id() == profession_group_adult_basic_background ) {
            for( const profession_id &hobb : prof_grp.get_professions() ) {
                char_self.identity().hobbies.insert( &hobb.obj() );
            }
        }
    }
}

void avatar::save_template( const std::string &name, pool_type pool )
{
    write_to_file( PATH_INFO::templatedir() + name + ".template", [&]( std::ostream & fout ) {
        JsonOut jsout( fout, true );

        jsout.start_array();

        jsout.start_object();
        jsout.member( "limit", pool );
        jsout.member( "random_start_location", identity_.random_start_location );
        jsout.member( "start_outskirts", identity_.start_outskirts );
        if( !identity_.random_start_location ) {
            jsout.member( "start_location", identity_.start_location );
        }
        jsout.member( "outfit_gender", outfit );
        jsout.end_object();

        serialize( jsout );

        jsout.end_array();
    }, _( "player template" ) );
}

bool avatar::load_template( const std::string &template_name, pool_type &pool )
{
    return read_from_file_json( PATH_INFO::templatedir_path() / ( template_name + ".template" ), [&](
    const JsonValue & jv ) {
        identity_.start_outskirts = true;
        // Legacy templates are an object. Current templates are an array of 0, 1, or 2 objects.
        JsonObject legacy_template;
        if( jv.test_array() ) {
            // not a legacy template
            JsonArray template_array = jv;
            if( template_array.empty() ) {
                return;
            }

            JsonObject jobj = template_array.get_object( 0 );

            jobj.get_int( "stat_points", 0 );
            jobj.get_int( "trait_points", 0 );
            jobj.get_int( "skill_points", 0 );

            pool = static_cast<pool_type>( jobj.get_int( "limit" ) );

            identity_.random_start_location = jobj.get_bool( "random_start_location", true );
            identity_.start_outskirts = jobj.get_bool( "start_outskirts", true );
            const std::string jobj_start_location = jobj.get_string( "start_location", "" );

            outfit = jobj.get_bool( "outfit_gender", true );

            // get_scenario()->allowed_start( loc.ident() ) is checked once scenario loads in avatar::load()
            for( const class start_location &loc : start_locations::get_all() ) {
                if( loc.id.str() == jobj_start_location ) {
                    identity_.random_start_location = false;
                    this->identity().start_location = loc.id;
                    break;
                }
            }

            if( template_array.size() == 1 ) {
                return;
            }
            legacy_template = template_array.get_object( 1 );
        }

        deserialize( legacy_template );

        // If stored_calories the template is under a million (kcals < 1000), assume it predates the
        // kilocalorie-to-literal-calorie conversion and is off by a factor of 1000.
        if( get_stored_kcal() < 1000 ) {
            set_stored_kcal( 1000 * get_stored_kcal() );
        }

        if( MAP_SHARING::isSharing() ) {
            // just to make sure we have the right name
            identity_.name = MAP_SHARING::getUsername();
        }
    } );
}

void reset_scenario( avatar &u, const scenario *scen )
{
    profession_sorter psorter;
    const auto permitted = scen->permitted_professions();
    const auto default_prof = *std::min_element( permitted.begin(), permitted.end(), psorter );

    u.identity().random_start_location = true;
    u.set_str_base( 8 );
    u.set_dex_base( 8 );
    u.set_int_base( 8 );
    u.set_per_base( 8 );
    set_scenario( scen );
    u.identity().prof = &default_prof.obj();

    u.identity().hobbies.clear();
    if( !scen->has_flag( flag_SKIP_DEFAULT_BACKGROUND ) ) {
        ccb::domains::character::add_default_background( u );
    };
    ccb::domains::character::clear_mutations( u );
    ccb::domains::character::recalc_hp( u );
    ccb::domains::character::empty_skills( u );
    ccb::domains::character::add_traits( u );
}

character_creator_ui_impl::character_creator_ui_impl( character_creator_ui *parent ) :
    cataimgui::window( "CHARACTER_CREATOR",
                       ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                       ImGuiWindowFlags_NoNav )
{
    ui_parent = parent;
}

character_creator_ui::character_creator_ui()
{
    cc_callback = character_creator_callback( this );
}

std::shared_ptr<uilist> character_creator_ui::get_current_tab_uilist()
{
    return cc_uilist[static_cast<int>( cc_uistate.selected_tab )];
}

std::shared_ptr<uilist> character_creator_ui::get_tab_uilist( character_creator_tab tab )
{
    return cc_uilist[static_cast<int>( tab )];
}

void character_creator_ui::set_current_tab_uilist( const std::shared_ptr<uilist> &new_uilist )
{
    cc_uilist[static_cast<int>( cc_uistate.selected_tab )] = new_uilist;
}

input_context &character_creator_ui::get_current_tab_input()
{
    return cc_inputs[static_cast<int>( cc_uistate.selected_tab )];
}

void character_creator_ui::set_current_tab_input( const input_context &new_input )
{
    cc_inputs[static_cast<int>( cc_uistate.selected_tab )] = new_input;
}

void character_creator_ui::upon_switching_tab()
{
    setup_avatar();
    update_uilist_entries();
}

void character_creator_ui::setup_input_context( input_context &cc_ictxt, bool quick_value_change )
{
    const bool allow_reroll = cc_uistate.generation_type == character_type::RANDOM;

    cc_ictxt.register_action( "NEXT_TAB" );
    cc_ictxt.register_action( "PREV_TAB" );
    cc_ictxt.register_action( "QUIT" );
    cc_ictxt.register_action( "HELP_KEYBINDINGS" );

    cc_ictxt.register_action( "SAVE_TEMPLATE" );
    cc_ictxt.register_action( "RANDOMIZE_CHAR_NAME" );
    cc_ictxt.register_action( "RANDOMIZE_CHAR_DESCRIPTION" );
    if( !MAP_SHARING::isSharing() && allow_reroll ) {
        cc_ictxt.register_action( "REROLL_CHARACTER" );
        cc_ictxt.register_action( "REROLL_CHARACTER_WITH_SCENARIO" );
    }
    cc_ictxt.register_action( "CHANGE_GENDER" );
    cc_ictxt.register_action( "CHANGE_OUTFIT" );
    cc_ictxt.register_action( "CHANGE_NAME" );
    cc_ictxt.register_action( "CHANGE_AGE" );
    cc_ictxt.register_action( "CHANGE_HEIGHT" );
    cc_ictxt.register_action( "CHANGE_BLOOD_TYPE" );
    cc_ictxt.register_action( "CHANGE_START_OF_CATACLYSM" );
    cc_ictxt.register_action( "CHANGE_START_OF_GAME" );
    cc_ictxt.register_action( "RESET_CALENDAR" );
    cc_ictxt.register_action( "SCROLL_INFOBOX_UP" );
    cc_ictxt.register_action( "SCROLL_INFOBOX_DOWN" );
    cc_ictxt.register_action( "TOGGLE_TOP_BAR" );
    if( char_creation::show_starting_city() ) {
        cc_ictxt.register_action( "CHOOSE_CITY" );
    }
    cc_ictxt.register_action( "CHOOSE_LOCATION" );
    if( quick_value_change ) {
        cc_ictxt.register_action( "INCREASE_VALUE" );
        cc_ictxt.register_action( "DECREASE_VALUE" );
    }
}

static cataimgui::bounds uilist_reset_desired_bounds()
{
    return { 0, -1.0f, 0.33f * ImGui::GetMainViewport()->WorkSize.x, -1.0f };
}

void character_creator_ui::setup_new_uilist()
{
    std::shared_ptr<uilist> new_uilist = get_current_tab_uilist();

    if( !new_uilist ) {
        const avatar &u = get_avatar();

        input_context new_uilist_input;
        setup_input_context( new_uilist_input,
                             cc_uistate.selected_tab == CHARCREATOR_STATS || cc_uistate.selected_tab == CHARCREATOR_SKILLS );

        if( cc_uistate.selected_tab != CHARCREATOR_SUMMARY ) {
            set_current_tab_uilist( std::make_shared<uilist>() );
            new_uilist = get_current_tab_uilist();
            new_uilist->allow_additional = true;
            new_uilist->allow_cancel = false;
            new_uilist->desc_enabled = true;
            new_uilist->allow_disabled = true;
            new_uilist->hilight_disabled = true;
            new_uilist->size_to_all_categories = true;
            new_uilist->callback = &cc_callback;
            //snap to left edge of screen, position and height updated later
            new_uilist->desired_bounds = uilist_reset_desired_bounds();
            new_uilist->force_desired_bounds = true;
        }

        switch( cc_uistate.selected_tab ) {
            case CHARCREATOR_POINTS:
            case CHARCREATOR_STATS: {
                new_uilist->filtering = false;
                break;
            }
            case CHARCREATOR_TRAITS: {
                cc_uistate.recalc_trait_list( u );
                std::vector<trait_id> &sorted_traits = cc_uistate.sorted_traits;
                new_uilist->set_category_filter( [&]( const uilist_entry & entry,
                const std::string & key )->bool {
                    const trait_id entry_trait = sorted_traits[entry.retval];
                    if( entry_trait.is_valid() )
                    {
                        if( key == CHARACTER_CREATOR_UILIST_ALL.translated() ) {
                            return true;
                        }
                        if( key == CHARACTER_CREATOR_TRAITS_POSITIVE.translated() && entry_trait->points > 0 ) {
                            return true;
                        }
                        if( key == CHARACTER_CREATOR_TRAITS_NEGATIVE.translated() && entry_trait->points < 0 ) {
                            return true;
                        }
                        if( key == CHARACTER_CREATOR_TRAITS_NEUTRAL.translated() && entry_trait->points == 0 &&
                            !entry_trait->vanity ) {
                            return true;
                        }
                        if( key == CHARACTER_CREATOR_TRAITS_COSMETIC.translated() && entry_trait->vanity ) {
                            return true;
                        }
                    }
                    return false;
                } );

                new_uilist->add_category( CHARACTER_CREATOR_UILIST_ALL.translated(),
                                          CHARACTER_CREATOR_UILIST_ALL.translated() );
                new_uilist->add_category( CHARACTER_CREATOR_TRAITS_POSITIVE.translated(),
                                          CHARACTER_CREATOR_TRAITS_POSITIVE.translated() );
                new_uilist->add_category( CHARACTER_CREATOR_TRAITS_NEGATIVE.translated(),
                                          CHARACTER_CREATOR_TRAITS_NEGATIVE.translated() );
                new_uilist->add_category( CHARACTER_CREATOR_TRAITS_NEUTRAL.translated(),
                                          CHARACTER_CREATOR_TRAITS_NEUTRAL.translated() );
                new_uilist->add_category( CHARACTER_CREATOR_TRAITS_COSMETIC.translated(),
                                          CHARACTER_CREATOR_TRAITS_COSMETIC.translated() );
                break;
            }
            case CHARCREATOR_SKILLS: {

                new_uilist->add_category( CHARACTER_CREATOR_UILIST_ALL.translated(),
                                          CHARACTER_CREATOR_UILIST_ALL.translated() );
                for( const SkillDisplayType &skill_category : SkillDisplayType::skillTypes ) {
                    const std::string category_key = skill_category.display_string();
                    const std::string first_word = string_split( category_key, ' ' ).front();
                    new_uilist->add_category( category_key, to_upper_case( first_word ) );
                }

                cc_uistate.recalc_skill_list();

                new_uilist->set_category_filter( [&]( const uilist_entry & entry,
                const std::string & key )->bool {
                    if( key == CHARACTER_CREATOR_UILIST_ALL.translated() )
                    {
                        return true;
                    }
                    const Skill *entry_skill = cc_uistate.sorted_skills[entry.retval];
                    if( entry_skill )
                    {
                        return key == entry_skill->display_category()->display_string();
                    }
                    return false;
                } );
                break;
            }
            default:
                // do nothing; doesn't use a uilist
                break;
        }
        //add inputs from uilist to input_context
        if( new_uilist ) {
            new_uilist->register_uilist_inputs( new_uilist_input );
            new_uilist->setup();
        }
        set_current_tab_input( new_uilist_input );
    }
}

static void set_uilist_selected( std::shared_ptr<uilist> &menu, int idx )
{
    if( !menu->entries.empty() ) {
        menu->set_selected( idx );
        menu->scrollby( uilist::scroll_amount::abs( idx ) );
    }
}

void character_creator_ui::update_uilist_entries()
{
    std::shared_ptr<uilist> menu = get_current_tab_uilist();
    const avatar &u = get_avatar();

    if( menu ) {
        menu->entries.clear();
    }

    switch( cc_uistate.selected_tab ) {
        case CHARCREATOR_POINTS: {
            for( pool_type pool : cc_uistate.sorted_pools ) {
                uilist_entry entry = get_uilist_entry( point_pool_name( pool ) );
                entry.text_color = pool == cc_uistate.pool ? COL_SELECTED : COL_NOT_SELECTED;
                menu->addentry( entry );
            }
            set_uilist_selected( menu, cc_uistate.selected_pool_index );
            break;
        }
        case CHARCREATOR_SCENARIO: {
            cc_uistate.recalc_scenario_list( u );

            for( const scenario *scen : cc_uistate.sorted_scenarios ) {
                uilist_entry entry = get_uilist_entry( scen->gender_appropriate_name( u.identity().male ) );
                entry.text_color = scen == cc_uistate.get_selected_scenario() ? COL_SELECTED : COL_NOT_SELECTED;
                entry.enabled = scen->can_pick().success();
                menu->addentry( entry );
            }
            set_uilist_selected( menu, cc_uistate.selected_scenario_index );
            break;
        }
        case CHARCREATOR_PROFESSION: {
            cc_uistate.recalc_profession_list( u );

            for( const profession_id prof_id : cc_uistate.sorted_professions ) {
                uilist_entry entry = get_uilist_entry( prof_id->gender_appropriate_name( u.identity().male ) );
                entry.text_color = prof_id == cc_uistate.get_selected_profession() ? COL_SELECTED :
                                   COL_NOT_SELECTED;
                entry.enabled = prof_id->can_pick().success();
                menu->addentry( entry );
            }
            set_uilist_selected( menu, cc_uistate.selected_profession_index );
            break;
        }
        case CHARCREATOR_BACKGROUND: {
            cc_uistate.recalc_hobby_list( u );

            for( const profession_id prof_id : cc_uistate.sorted_hobbies ) {
                uilist_entry entry = get_uilist_entry( prof_id->gender_appropriate_name( u.identity().male ) );
                entry.text_color = u.identity().hobbies.count( &*prof_id ) ? COL_SELECTED : COL_NOT_SELECTED;
                menu->addentry( entry );
            }
            break;
        }
        case CHARCREATOR_STATS: {
            cc_uistate.stats[static_cast<int>( character_stat::STRENGTH )] = u.get_str_base();
            cc_uistate.stats[static_cast<int>( character_stat::PERCEPTION )] = u.get_per_base();
            cc_uistate.stats[static_cast<int>( character_stat::INTELLIGENCE )] = u.get_int_base();
            cc_uistate.stats[static_cast<int>( character_stat::DEXTERITY )] = u.get_dex_base();

            const int stat_count = static_cast<int>( character_stat::DUMMY_STAT );
            for( int i = 0; i < stat_count; i++ ) {
                uilist_entry entry = get_uilist_entry( char_creation::get_character_stat_header( i ) );
                menu->addentry( get_uilist_entry( char_creation::get_character_stat_header( i ) ) );
            }
            break;
        }
        case CHARCREATOR_TRAITS: {
            cc_uistate.recalc_trait_list( u );
            const int trait_count = cc_uistate.sorted_traits.size();
            for( int i = 0; i < trait_count; i++ ) {
                trait_id current_trait = cc_uistate.sorted_traits[i];
                uilist_entry trait_entry = get_uilist_entry( current_trait->name() );
                trait_entry.retval = i;
                trait_entry.text_color = u.has_trait( current_trait ) ? COL_SELECTED : COL_NOT_SELECTED;
                trait_entry.enabled = !( ccb::domains::character::has_conflicting_trait( u,  current_trait ) ||
                                         get_scenario()->is_forbidden_trait( current_trait ) ||
                                         u.identity().prof->is_forbidden_trait( current_trait ) );
                menu->addentry( trait_entry );
            }
            break;
        }
        case CHARCREATOR_SKILLS: {
            cc_uistate.recalc_skill_list();
            const int skill_count = cc_uistate.sorted_skills.size();
            for( int i = 0; i < skill_count; i++ ) {
                uilist_entry skill_entry = get_uilist_entry( get_skill_entry_text(
                        cc_uistate.sorted_skills[i]->ident(), u ) );
                skill_entry.retval = i;
                menu->addentry( skill_entry );
            }
            break;
        }
        default:
            break;
    }
    if( menu ) {
        menu->desired_bounds = uilist_reset_desired_bounds();
        menu->filterlist();
        menu->setup();
    }
}

void character_creator_ui::setup_avatar()
{
    avatar &u = get_avatar();

    switch( cc_uistate.selected_tab ) {
        case CHARCREATOR_STATS:
            u.reset();
            u.reset_stats();
            u.recalc_speed_bonus();
            u.set_stored_kcal( u.get_healthy_kcal() );
            // Removes pollution of stats by modifications appearing inside reset_stats().
            // Is reset_stats() even necessary in this context?
            u.reset_bonuses();
            break;
        default:
            break;
    }
}

void character_creator_ui::update_uilist_position( ImVec2 new_position )
{
    std::shared_ptr<uilist> current_uilist = get_current_tab_uilist();
    current_uilist->desired_bounds = uilist_reset_desired_bounds();
    current_uilist->desired_bounds->y = new_position.y;
    current_uilist->desired_bounds->h = ImGui::GetContentRegionAvail().y;
    current_uilist->reposition();
    if( cc_uilist_current ) {
        cc_uilist_current->mark_resized();
    }
}

void character_creator_ui_impl::draw_controls()
{
    avatar &pc = get_avatar();

    const character_creator_tab switched_tab = cc_uistate.switched_tab;
    std::array<ImGuiTabItemFlags, CHARACTER_CREATOR_TAB_COUNT> tab_selected;
    tab_selected.fill( ImGuiTabItemFlags_None );

    // handle tab switch keyboard input
    if( switched_tab != character_creator_tab_LAST ) {
        tab_selected[static_cast<int>( switched_tab )] = ImGuiTabItemFlags_SetSelected;
        cc_uistate.selected_tab = switched_tab;
        cc_uistate.switched_tab = character_creator_tab_LAST;
    }

    auto check_new_tab = [this]( character_creator_tab new_tab ) {
        if( new_tab != cc_uistate.previous_tab ) {
            cc_uistate.selected_tab = new_tab;
            ui_parent->upon_switching_tab();
        }
        std::shared_ptr<uilist> current_uilist = ui_parent->get_current_tab_uilist();
        if( current_uilist ) {
            const ImVec2 cursor_pos = ImGui::GetCursorScreenPos();
            if( current_uilist->desired_bounds->y != cursor_pos.y ||
                current_uilist->desired_bounds->w != uilist_reset_desired_bounds().w ) {
                ui_parent->update_uilist_position( cursor_pos );
            }
        }
    };

    draw_colored_text_wrap( point_pool_status_text( pc, cc_uistate.pool ), c_white );
    ImGui::Separator();

    bool &top_bar_is_open = cc_uistate.top_bar_is_open;
    ImGui::SetNextItemOpen( top_bar_is_open );
    if( ( top_bar_is_open = ImGui::CollapsingHeader( string_format(
            _( "General Info (Click or %s to %s)" ),
            ui_parent->get_current_tab_input().get_desc( "TOGGLE_TOP_BAR" ),
            top_bar_is_open ? _( "collapse" ) : _( "open" ) ).c_str() ) ) ) {
        draw_top_bar( pc );
    }

    if( ImGui::BeginTabBar( "CHARACTER_CREATOR_TABS" ) ) {
        if( ImGui::BeginTabItem( _( "POINTS" ), nullptr,
                                 tab_selected[static_cast<int>( CHARCREATOR_POINTS )] ) ) {
            check_new_tab( CHARCREATOR_POINTS );
            draw_points();
            ImGui::EndTabItem();
        }
        if( ImGui::BeginTabItem( _( "SCENARIO" ), nullptr,
                                 tab_selected[static_cast<int>( CHARCREATOR_SCENARIO )] ) ) {
            check_new_tab( CHARCREATOR_SCENARIO );
            draw_scenarios();
            ImGui::EndTabItem();
        }
        if( ImGui::BeginTabItem( _( "PROFESSION" ), nullptr,
                                 tab_selected[static_cast<int>( CHARCREATOR_PROFESSION )] ) ) {
            check_new_tab( CHARCREATOR_PROFESSION );
            draw_professions();
            ImGui::EndTabItem();
        }
        if( ImGui::BeginTabItem( _( "BACKGROUND" ), nullptr,
                                 tab_selected[static_cast<int>( CHARCREATOR_BACKGROUND )] ) ) {
            check_new_tab( CHARCREATOR_BACKGROUND );
            draw_backgrounds();
            ImGui::EndTabItem();
        }
        if( ImGui::BeginTabItem( _( "STATS" ), nullptr,
                                 tab_selected[static_cast<int>( CHARCREATOR_STATS )] ) ) {
            check_new_tab( CHARCREATOR_STATS );
            draw_stats();
            ImGui::EndTabItem();
        }
        if( ImGui::BeginTabItem( _( "TRAITS" ), nullptr,
                                 tab_selected[static_cast<int>( CHARCREATOR_TRAITS )] ) ) {
            check_new_tab( CHARCREATOR_TRAITS );
            draw_traits();
            ImGui::EndTabItem();
        }
        if( ImGui::BeginTabItem( _( "SKILLS" ), nullptr,
                                 tab_selected[static_cast<int>( CHARCREATOR_SKILLS )] ) ) {
            check_new_tab( CHARCREATOR_SKILLS );
            draw_skills();
            ImGui::EndTabItem();
        }
        if( ImGui::BeginTabItem( _( "SUMMARY" ), nullptr,
                                 tab_selected[static_cast<int>( CHARCREATOR_SUMMARY )] ) ) {
            check_new_tab( CHARCREATOR_SUMMARY );
            draw_summary();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    cc_uistate.previous_tab = cc_uistate.selected_tab;
}

#if defined(TILES)
// Build a throwaway avatar that mirrors the live character's appearance (gender, body,
// mutations with their variants) and additionally wears the profession's starting outfit, so
// the preview shows the clothed result. The live creation avatar does not actually wear the
// profession gear (it is only listed as a preview inventory), so the clothing overlays have to
// come from a temporary that does. avatar is non-copyable, hence the field-by-field mirror.
//
// This must be side-effect-free with respect to the rest of the game: it is a preview, not a
// commitment. The profession item path (prof->items() and trait enchantment activation) draws
// from the global RNG, which would otherwise shift the random stream the real creation/worldgen
// uses, making the result depend on how many times the user previewed. So the whole build runs
// inside a save/restore of the global RNG engine. Book identification (which writes to the
// message log) is suppressed via add_profession_items( false ).
static void build_preview_avatar( const avatar &src, avatar &dst )
{
    // Snapshot the global RNG engine and restore it afterwards so previewing consumes no RNG.
    std::ostringstream saved_rng;
    saved_rng << rng_get_engine();
    const std::string saved_rng_state = saved_rng.str();
    on_out_of_scope restore_rng( [saved_rng_state]() {
        std::istringstream input( saved_rng_state );
        input >> rng_get_engine();
    } );

    dst.identity().male = src.identity().male;
    dst.set_body();
    dst.identity().prof = src.identity().prof;

    // Mirror the visible mutations (with variants) so trait-driven overlays match the live one.
    ccb::domains::character::clear_mutations( dst );
    for( const trait_and_var &tv : src.get_mutations_variants() ) {
        dst.set_mutation( tv.trait, tv.trait->variant( tv.variant ) );
    }
    ccb::domains::character::recalc_hp( dst );

    // Wear/wield the profession's starting items onto the temporary so its worn/wielded
    // overlays populate. Hobbies carry no starting outfit, so this is a no-op for them.
    // identify_books=false keeps the throwaway from spamming the global message log.
    if( dst.identity().prof && !dst.identity().prof->is_hobby() ) {
        ccb::domains::character::add_profession_items( dst,  false );
    }

}

// Produce the character paper-doll preview texture (base sprite plus mutation/worn/wielded
// overlays) via cata_tiles::render_character_preview -- the same overlay path the map uses --
// into an offscreen texture. Re-rendering is gated on a cheap appearance signature so the
// continuously-redrawing creator does not rebuild the texture every frame. Returns the cached
// texture and writes its pixel size to out_w/out_h, or nullptr (size 0) when the preview is
// disabled or nothing could be rendered.
static SDL_Texture *character_preview_texture( const avatar &u, int &out_w, int &out_h )
{
    out_w = 0;
    out_h = 0;
    if( !use_tiles || !get_option<bool>( "USE_CHARACTER_PREVIEW" ) || !tilecontext ) {
        return nullptr;
    }

    // Scale the preview to the screen resolution, like CBN does, so it stays a sensible size on
    // both small and 4K displays. 6x native (scale 96) at 1080p, scaled by viewport height and
    // clamped/rounded to a multiple of 16 (set_draw_scale's granularity).
    const float viewport_h = ImGui::GetMainViewport()->Size.y;
    int preview_scale = static_cast<int>( std::lround( 96.0f * viewport_h / 1080.0f / 16.0f ) ) * 16;
    preview_scale = std::clamp( preview_scale, 48, 160 );

    // Appearance signature: gender, profession, mutations, and the scale (so a resolution change
    // re-renders). When unchanged the cached texture from the previous render is reused as-is.
    // last_sig starts empty, which no real signature ever equals (they always begin "m|"/"f|"),
    // so the first call always renders.
    static std::string last_sig;
    static SDL_Texture *cached_tex = nullptr;
    static int cached_w = 0;
    static int cached_h = 0;
    static uint64_t last_renderer_generation = 0;
    const uint64_t renderer_generation = renderer_resource_generation();
    if( last_renderer_generation != renderer_generation ) {
        last_sig.clear();
        cached_tex = nullptr;
        cached_w = 0;
        cached_h = 0;
    }

    // This function is called more than once per frame (to size the preview column, then to draw
    // it) and the creator redraws continuously. Building the signature string -- an allocation plus
    // a loop over every overlay id -- on each of those calls is pure waste when nothing changed. So
    // short-circuit when the same avatar is queried again within the same ImGui frame: the scale
    // and signature cannot have changed since the previous call this frame, so reuse the result.
    static int last_frame = -1;
    static const avatar *last_u = nullptr;
    static int last_scale = 0;
    const int frame = ImGui::GetFrameCount();
    if( frame == last_frame && last_u == &u && last_scale == preview_scale &&
        last_renderer_generation == renderer_generation ) {
        out_w = cached_w;
        out_h = cached_h;
        return cached_tex;
    }
    last_frame = frame;
    last_u = &u;
    last_scale = preview_scale;
    last_renderer_generation = renderer_generation;

    std::string sig = std::string( u.identity().male ? "m|" : "f|" ) + ( outfit ? "o1|" : "o0|" ) +
                      std::to_string( preview_scale ) + "|" +
                      ( u.identity().prof ? u.identity().prof->ident().str() : "none" ) + "|";
    for( const std::pair<std::string, std::string> &ov : u.get_overlay_ids() ) {
        sig += ov.first;
        sig += ',';
    }

    // Gate purely on the signature, NOT on cached_tex being non-null. A render that legitimately
    // produces nothing (returns null) records its signature too, so it is not retried every frame
    // -- otherwise build_preview_avatar (RNG snapshot, mutation rebuild, item equip) would run on
    // every redraw for any character whose sprite fails to render.
    if( sig != last_sig ) {
        // Render a temporary clothed copy rather than the live avatar (which is not wearing the
        // profession outfit during creation). Rebuilt only when the signature changes, so the
        // per-change avatar construction does not run every frame.
        avatar preview_av;
        build_preview_avatar( u, preview_av );
        cached_tex = tilecontext->render_character_preview( preview_av, preview_scale, cached_w,
            cached_h );
        last_sig = sig;
    }

    out_w = cached_w;
    out_h = cached_h;
    return cached_tex;
}

// Draw the preview sprite into the current table cell (the list/detail tables' third column,
// whose column header already reads "Preview"). Unlike the earlier foreground-draw approach this
// is ordinary cell content, so it participates in layout and scrolls with the detail column
// instead of floating above everything.
static void draw_character_preview_cell( const avatar &u, const ImVec2 &available )
{
    int tex_w = 0;
    int tex_h = 0;
    SDL_Texture *tex = character_preview_texture( u, tex_w, tex_h );
    if( !tex || tex_w <= 0 || tex_h <= 0 ) {
        return;
    }
    ImVec2 draw_size( static_cast<float>( tex_w ), static_cast<float>( tex_h ) );
    if( available.x > 0.0F && available.y > 0.0F ) {
        const float scale = std::min( { 1.0F, available.x / draw_size.x,
                                        available.y / draw_size.y } );
        draw_size.x *= scale;
        draw_size.y *= scale;
        const ImVec2 cursor = ImGui::GetCursorPos();
        ImGui::SetCursorPos( ImVec2( cursor.x + std::max( 0.0F, ( available.x - draw_size.x ) * 0.5F ),
                                     cursor.y + std::max( 0.0F, ( available.y - draw_size.y ) * 0.5F ) ) );
    }
    ImGui::Image( reinterpret_cast<ImTextureID>( tex ), draw_size );
}
#endif // TILES

void character_creator_ui_impl::draw_top_bar( const avatar &u ) const
{
    auto draw_separator = []() {
        ImGui::SameLine();
        draw_colored_text_wrap( " | ", c_white );
        ImGui::SameLine();
    };

    if( ImGui::BeginTable( "TOPBAR", 2, ImGuiTableFlags_BordersInnerV ) ) {
        ImGui::TableSetupColumn( "", ImGuiTableColumnFlags_WidthFixed );
        ImGui::TableSetupColumn( "", ImGuiTableColumnFlags_WidthStretch );

        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex( 0 );
        const avatar &you = get_avatar();
        char_creation::draw_name( you, cc_uistate.no_name_entered );

        ImGui::TableSetColumnIndex( 1 );
        char_creation::draw_scenario_profession( you );

        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex( 0 );
        char_creation::draw_gender( you );
        draw_separator();
        char_creation::draw_outfit();

        ImGui::TableSetColumnIndex( 1 );
        cataimgui::draw_colored_text( _( "Randomize:" ), c_white );
        ImGui::SameLine();
        char_creation::draw_action_button( _( "Name" ), "RANDOMIZE_CHAR_NAME" );
        ImGui::SameLine();
        char_creation::draw_action_button( _( "Description" ), "RANDOMIZE_CHAR_DESCRIPTION" );
        if( cc_uistate.generation_type == character_type::RANDOM ) {
            ImGui::SameLine();
            char_creation::draw_action_button( _( "All" ), "REROLL_CHARACTER" );
            ImGui::SameLine();
            char_creation::draw_action_button( _( "Keep Scenario" ), "REROLL_CHARACTER_WITH_SCENARIO" );
        }
        ImGui::EndTable();
    }

    if( cc_uistate.recalc_rating ) {
        cc_uistate.recalc_rating = false;
        cc_uistate.rating_string = player_difficulty::getInstance().difficulty_to_string( u );
    }
    draw_colored_text_wrap( cc_uistate.rating_string, c_white );

    char_creation::draw_action_button( _( "Save Template" ), "SAVE_TEMPLATE" );
    ImGui::SameLine();
    char_creation::draw_action_button( _( "Reset Calendar" ), "RESET_CALENDAR" );
    ImGui::SameLine();
    cataimgui::draw_colored_text( string_format(
                                      _( "Press <color_light_green>%s</color> to view and alter keybindings." ),
                                      ui_parent->get_current_tab_input().get_desc( "HELP_KEYBINDINGS" ) ) );
}

#if defined(__ANDROID__)
namespace
{

void draw_adaptive_character_preview( const ImVec2 &available )
{
#if defined(TILES)
    draw_character_preview_cell( get_avatar(), available );
#else
    static_cast<void>( available );
#endif
}

void draw_adaptive_character_creator_details( const character_creator_tab tab,
        const std::function<void()> &draw_description )
{
    avatar &you = get_avatar();
    switch( tab ) {
        case CHARCREATOR_POINTS: {
            const pool_type selected_pool = cc_uistate.get_selected_pool();
            draw_colored_text_wrap( point_pool_name( selected_pool ), c_white );
            draw_spacer();
            draw_colored_text_wrap( point_pool_description( selected_pool ), c_white );
            draw_spacer();
            draw_colored_text_wrap( point_pool_status_text( you, cc_uistate.pool ), c_white );
            if( cc_uistate.compatibility_pool &&
                selected_pool == *cc_uistate.compatibility_pool &&
                std::find( cc_uistate.allowed_pools.begin(), cc_uistate.allowed_pools.end(),
                           selected_pool ) == cc_uistate.allowed_pools.end() ) {
                draw_spacer();
                draw_colored_text_wrap(
                    _( "This mode was restored from the template but is not normally offered by this world.  If you switch away, only the world's allowed modes will remain available." ),
                    c_yellow );
            }
            break;
        }
        case CHARCREATOR_SCENARIO:
            char_creation::draw_scenario_details( you );
            break;
        case CHARCREATOR_PROFESSION:
            char_creation::draw_profession_header( you );
            draw_spacer();
            char_creation::draw_profession_details();
            draw_spacer();
            char_creation::draw_profession_inventory( you );
            break;
        case CHARCREATOR_BACKGROUND:
            char_creation::draw_hobby_header( you );
            draw_spacer();
            char_creation::draw_hobby_details();
            draw_spacer();
            char_creation::draw_hobby_selected( you );
            break;
        case CHARCREATOR_STATS:
            char_creation::draw_stat_details( you );
            break;
        case CHARCREATOR_TRAITS: {
            const trait_id selected_trait = cc_uistate.get_selected_trait();
            if( !selected_trait.is_null() ) {
                draw_colored_text_wrap( selected_trait->desc(), c_white );
            }
            break;
        }
        case CHARCREATOR_SKILLS: {
            const skill_id selected_skill = cc_uistate.get_selected_skill();
            if( !selected_skill.is_null() ) {
                draw_colored_text_wrap( selected_skill->description(), c_white );
                draw_spacer();
                std::map<skill_id, int> profession_skills;
                std::copy( you.prof->skills().begin(), you.prof->skills().end(),
                           std::inserter( profession_skills, profession_skills.begin() ) );
                char_creation::draw_skill_details( you, profession_skills, selected_skill );
            }
            break;
        }
        case CHARCREATOR_SUMMARY: {
            const Character &who = get_player_character();
            if( ImGui::BeginTable( "##adaptive_character_summary_columns", 3,
                                   ImGuiTableFlags_BordersInnerV |
                                   ImGuiTableFlags_SizingStretchProp ) ) {
                ImGui::TableSetupColumn( _( "Character" ), ImGuiTableColumnFlags_WidthStretch, 0.31F );
                ImGui::TableSetupColumn( _( "Abilities" ), ImGuiTableColumnFlags_WidthStretch, 0.35F );
                ImGui::TableSetupColumn( _( "Start" ), ImGuiTableColumnFlags_WidthStretch, 0.34F );
                ImGui::TableHeadersRow();
                ImGui::TableNextColumn();
                char_creation::draw_character_stats( who, false, draw_description );
                draw_spacer();
                char_creation::draw_character_skills( who );
                ImGui::TableNextColumn();
                char_creation::draw_character_traits( who );
                draw_spacer();
                char_creation::draw_character_proficiencies( who );
                draw_spacer();
                char_creation::draw_hobby_selected( you );
                ImGui::TableNextColumn();
                char_creation::draw_location( you );
                draw_spacer();
                if( char_creation::show_starting_city() ) {
                    char_creation::draw_starting_city( you );
                    draw_spacer();
                }
                char_creation::draw_starting_vehicle( who );
                ImGui::EndTable();
            }
            break;
        }
        default:
            break;
    }
}

adaptive_character_creator_snapshot make_adaptive_character_creator_snapshot(
    character_creator_ui &ui )
{
    adaptive_character_creator_snapshot result;
    result.tab = cc_uistate.selected_tab;
    const avatar &you = get_avatar();
    result.name = you.name;
    result.gender = remove_color_tags( char_creation::get_gender_string( you.male ) );
    result.age = you.base_age();
    result.height = you.base_height();
    result.blood = io::enum_to_string( you.my_blood_type ) + ( you.blood_rh_factor ? "+" : "-" );
#if defined(TILES)
    result.preview_available = character_preview_active();
#endif

    const std::shared_ptr<uilist> menu = ui.get_current_tab_uilist();
    if( menu ) {
        result.rows.reserve( menu->entries.size() );
        for( size_t index = 0; index < menu->entries.size(); ++index ) {
            const uilist_entry &entry = menu->entries[index];
            bool active = false;
            switch( result.tab ) {
                case CHARCREATOR_POINTS:
                    active = index < cc_uistate.sorted_pools.size() &&
                             cc_uistate.sorted_pools[index] == cc_uistate.pool;
                    break;
                case CHARCREATOR_SCENARIO:
                    active = static_cast<int>( index ) == cc_uistate.selected_scenario_index &&
                             cc_uistate.get_selected_scenario() == get_scenario();
                    break;
                case CHARCREATOR_PROFESSION:
                    active = static_cast<int>( index ) == cc_uistate.selected_profession_index &&
                             cc_uistate.get_selected_profession() == you.prof->ident();
                    break;
                case CHARCREATOR_BACKGROUND:
                    active = index < cc_uistate.sorted_hobbies.size() &&
                             you.hobbies.count( &*cc_uistate.sorted_hobbies[index] ) != 0;
                    break;
                case CHARCREATOR_TRAITS:
                    active = index < cc_uistate.sorted_traits.size() &&
                             you.has_trait( cc_uistate.sorted_traits[index] );
                    break;
                case CHARCREATOR_SKILLS:
                    active = index < cc_uistate.sorted_skills.size() &&
                             you.get_skill_level( cc_uistate.sorted_skills[index]->ident() ) > 0;
                    break;
                default:
                    break;
            }
            result.rows.push_back( { static_cast<int>( index ), remove_color_tags( entry.txt ),
                                     entry.enabled, static_cast<int>( index ) == menu->selected, active } );
        }
    }
    result.ready = true;
    return result;
}

} // namespace
#endif // __ANDROID__

bool character_creator_ui::display( pool_type &pool )
{
    cc_uistate.reset();
    cc_uistate.pool = pool;
    cc_uistate.allowed_pools = allowed_point_pools(
                                   get_option<std::string>( "CHARACTER_POINT_POOLS" ) );
    cc_uistate.sorted_pools = cc_uistate.allowed_pools;
    cc_uistate.compatibility_pool.reset();
    if( std::find( cc_uistate.sorted_pools.begin(), cc_uistate.sorted_pools.end(), pool ) ==
        cc_uistate.sorted_pools.end() ) {
        cc_uistate.sorted_pools.insert( cc_uistate.sorted_pools.begin(), pool );
        cc_uistate.compatibility_pool = pool;
    }
    cc_uistate.selected_pool_index = std::distance( cc_uistate.sorted_pools.begin(),
        std::find( cc_uistate.sorted_pools.begin(), cc_uistate.sorted_pools.end(), pool ) );

    std::unique_ptr<character_creator_ui_impl> standard_ccui;
#if defined(__ANDROID__)
    std::unique_ptr<adaptive_character_creator_ui> adaptive_ccui;
    if( !android_ui_mode::is_new_ui_build() ) {
        standard_ccui = std::make_unique<character_creator_ui_impl>( this );
    }
#else
    standard_ccui = std::make_unique<character_creator_ui_impl>( this );
#endif

    // setup all uilists/inputs
    character_creator_tab preserve_first_tab = cc_uistate.selected_tab;
    cc_uistate.selected_tab = CHARCREATOR_POINTS;
    for( int i = 0; i < CHARACTER_CREATOR_TAB_COUNT; i++ ) {
        setup_new_uilist();
        ++cc_uistate.selected_tab;
    }
    cc_uistate.selected_tab = preserve_first_tab;

    // load scenarios so that the past_games_info::ensure_loaded
    // redraw isn't called during uilist setup
    cc_uistate.recalc_scenario_list( get_avatar() );

    // set first tab
    upon_switching_tab();

#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        // Register the adaptive Tiles window only after character data is initialized. Scenario sorting
        // can load historical achievements and trigger a nested redraw; registering before that point
        // would expose partially built selection vectors to the view.
        adaptive_ccui = std::make_unique<adaptive_character_creator_ui>(
                            draw_adaptive_character_creator_details, draw_adaptive_character_preview );
    }
#endif

    ui_manager::invalidate_all_ui_adaptors();
    cc_uistate.quit_to_main_menu = false;
    cc_uistate.finished_character_creator = false;

    while( !cc_uistate.finished_character_creator ) {

        input_context &current_tab_input = get_current_tab_input();
        input_context::scoped_activation active_tab_context( current_tab_input );

#if defined(__ANDROID__)
        if( adaptive_ccui ) {
            adaptive_ccui->set_snapshot( make_adaptive_character_creator_snapshot( *this ) );
        }
#endif
        ui_manager::redraw();
#if defined(__ANDROID__)
        if( adaptive_ccui ) {
            while( const std::optional<adaptive_character_creator_action> mobile_action =
                       adaptive_ccui->take_action() ) {
                // Model actions may synchronously open another UI or load persistent data.  Publish a
                // busy snapshot first so a nested redraw never observes a half-applied character state.
                adaptive_ccui->show_loading();
                if( mobile_action->type == adaptive_character_creator_action_type::select_tab ) {
                    cc_uistate.selected_tab = static_cast<character_creator_tab>( mobile_action->index );
                    cc_uistate.switched_tab = cc_uistate.selected_tab;
                    upon_switching_tab();
                } else if( mobile_action->type == adaptive_character_creator_action_type::command ) {
                    handle_action( mobile_action->command );
                } else if( mobile_action->type == adaptive_character_creator_action_type::set_name ) {
                    get_avatar().name = utf8_truncate( mobile_action->value, NAME_CHARACTER_LIMIT );
                } else if( mobile_action->type == adaptive_character_creator_action_type::set_age ) {
                    const ret_val<int> age = try_parse_integer<int>( mobile_action->value, true );
                    if( age.success() ) {
                        get_avatar().set_base_age( clamp( age.value(), CHARACTER_AGE_MIN,
                                                          CHARACTER_AGE_MAX ) );
                    }
                } else if( mobile_action->type == adaptive_character_creator_action_type::set_height ) {
                    const ret_val<int> height = try_parse_integer<int>( mobile_action->value, true );
                    if( height.success() ) {
                        get_avatar().set_base_height( clamp( height.value(), Character::min_height(),
                                                             Character::max_height() ) );
                    }
                } else if( mobile_action->type ==
                           adaptive_character_creator_action_type::save_template ) {
                    if( !mobile_action->value.empty() &&
                        mobile_action->value.find( '/' ) == std::string::npos ) {
                        get_avatar().save_template( mobile_action->value, cc_uistate.pool );
                    }
                } else {
                    std::shared_ptr<uilist> menu = get_current_tab_uilist();
                    if( menu && mobile_action->index >= 0 &&
                        mobile_action->index < static_cast<int>( menu->entries.size() ) ) {
                        menu->selected = mobile_action->index;
                        cc_callback.select( menu.get() );
                        if( mobile_action->type ==
                            adaptive_character_creator_action_type::activate_row ) {
                            menu->ret = mobile_action->index;
                            cc_callback.confirm( menu.get() );
                        }
                    }
                }
            }
            const std::string input_action = current_tab_input.handle_input( 33 );
            if( !input_action.empty() && input_action != "TIMEOUT" && input_action != "MOUSE_MOVE" ) {
                adaptive_ccui->show_loading();
                handle_action( input_action );
            }
        } else
#endif
        {
            std::shared_ptr<uilist> current_tab_uilist = get_current_tab_uilist();
            if( current_tab_uilist ) {
                cc_uilist_current = current_tab_uilist->create_or_get_ui();
                if( current_tab_uilist->query_setup() ) {
                    current_tab_uilist->query_once( current_tab_input, 33 );
                }
            } else {
                cc_uilist_current.reset();
                handle_action( current_tab_input.handle_input( 33 ) );
            }
        }
        if( !cc_uistate.top_bar_button_action.empty() ) {
#if defined(__ANDROID__)
            if( adaptive_ccui ) {
                adaptive_ccui->show_loading();
            }
#endif
            handle_action( cc_uistate.top_bar_button_action );
            cc_uistate.top_bar_button_action.clear();
        }
        if( cc_uistate.quit_to_main_menu ) {
            return false;
        }
    }
    pool = cc_uistate.pool;
    return true;
}

void character_creator_ui_impl::draw_points() const
{
    if( ImGui::BeginTable( "POINTS_MAIN", list_detail_columns(), CHARACTER_CREATOR_TABLE_FLAGS ) ) {
        const pool_type selected_pool = cc_uistate.get_selected_pool();
        std::string pool_name = point_pool_name( selected_pool );
        if( selected_pool == cc_uistate.pool ) {
            append_screen_reader_active( pool_name );
        }
        setup_list_detail_ui( string_format( _( "Point mode: %s" ), pool_name ) );
        draw_spacer();
        draw_colored_text_wrap( point_pool_description( selected_pool ), c_white );
        if( cc_uistate.compatibility_pool && selected_pool == *cc_uistate.compatibility_pool &&
            std::find( cc_uistate.allowed_pools.begin(), cc_uistate.allowed_pools.end(),
                       selected_pool ) == cc_uistate.allowed_pools.end() ) {
            draw_spacer();
            draw_colored_text_wrap(
                _( "This mode was restored from the template but is not normally offered by this world.  If you switch away, only the world's allowed modes will remain available." ),
                c_yellow );
        }
        ImGui::EndTable();
    }
}

static void draw_point_change( int change )
{
    if( !legacy_point_pool( cc_uistate.pool ) ) {
        return;
    }
    const point_pool_status status( get_avatar() );
    const bool affordable = change <= 0 || change <= status.spendable_points( cc_uistate.pool );
    const nc_color color = affordable ? c_light_green : c_light_red;
    if( change > 0 ) {
        draw_colored_text_wrap( string_format( _( "Net cost: %d point(s)" ), change ), color );
    } else if( change < 0 ) {
        draw_colored_text_wrap( string_format( _( "Net refund: %d point(s)" ), -change ), color );
    } else {
        draw_colored_text_wrap( _( "Net cost: 0 points" ), color );
    }
    draw_spacer();
}

void character_creator_ui_impl::draw_scenarios() const
{
    const avatar &u = get_avatar();
    cc_uistate.recalc_scenario_list( u );
    const scenario *current_scenario = cc_uistate.get_selected_scenario();

    if( ImGui::BeginTable( "SCENARIO_MAIN", list_detail_columns(), CHARACTER_CREATOR_TABLE_FLAGS ) ) {
        if( current_scenario ) {
            std::string scenario_name = current_scenario->gender_appropriate_name( !u.identity().male );
            if( current_scenario == get_scenario() ) {
                append_screen_reader_active( scenario_name );
            }
            setup_list_detail_ui( string_format( _( "Scenario: %s" ), scenario_name ) );
            draw_point_change( current_scenario->point_cost() - get_scenario()->point_cost() );
            char_creation::draw_scenario_details( u );
        } else {
            setup_list_detail_ui();
        }
        ImGui::EndTable();
    }
}

void character_creator_ui_impl::draw_professions() const
{
    const avatar &u = get_avatar();
    cc_uistate.recalc_profession_list( u );

    if( ImGui::BeginTable( "PROFESSION_MAIN", list_detail_columns(), CHARACTER_CREATOR_TABLE_FLAGS ) ) {
        const profession_id &selected_profession = cc_uistate.get_selected_profession();

        if( !selected_profession.is_null() ) {
            std::string profession_name = selected_profession->gender_appropriate_name( u.identity().male );
            if( u.identity().prof->ident() == selected_profession ) {
                append_screen_reader_active( profession_name );
            }
            setup_list_detail_ui( string_format( _( "Profession: %s" ), profession_name ) );
            draw_point_change( selected_profession->point_cost() - u.identity().prof->point_cost() );
            char_creation::draw_profession_header( u );
            draw_spacer();
            if( ImGui::BeginTable( "PROFESSION_COLUMNS", 2 ) ) {
                ImGui::TableNextColumn();
                char_creation::draw_profession_inventory( u );
                ImGui::NewLine();
                ImGui::TableNextColumn();
                char_creation::draw_profession_details();
                ImGui::EndTable();
            }
        } else {
            setup_list_detail_ui();
        }
        ImGui::EndTable();
    }
}

void character_creator_ui_impl::draw_backgrounds()
{
    const avatar &u = get_avatar();
    cc_uistate.recalc_hobby_list( u );
    cc_uistate.recalc_hobbies_taken_list( u );

    if( ImGui::BeginTable( "BACKGROUNDS_MAIN", list_detail_columns(),
                           CHARACTER_CREATOR_TABLE_FLAGS ) ) {

        const profession_id selected_hobby = cc_uistate.get_selected_hobby();
        if( !selected_hobby.is_null() ) {
            std::string hobby_name = selected_hobby->gender_appropriate_name( u.identity().male );
            if( u.identity().hobbies.count( &*selected_hobby ) ) {
                append_screen_reader_active( hobby_name );
            }
            setup_list_detail_ui( string_format( _( "Background: %s" ), hobby_name ) );
            ImGui::NewLine();
            draw_point_change( u.identity().hobbies.count( &*selected_hobby ) ? -selected_hobby->point_cost() :
                               selected_hobby->point_cost() );
            char_creation::draw_hobby_header( u );
            draw_spacer();
            if( ImGui::BeginTable( "BACKGROUNDS_COLUMNS", 2, ImGuiTableFlags_BordersInnerV,
                                   ImVec2( 0.0F, ImGui::GetContentRegionAvail().y ) ) ) {
                ImGui::TableNextColumn();
                char_creation::draw_hobby_details();
                ImGui::NewLine();
                ImGui::TableNextColumn();
                char_creation::draw_hobby_selected( u );
                ImGui::EndTable();
            }
        } else {
            setup_list_detail_ui();
        }
        ImGui::EndTable();
    }
}

void character_creator_ui_impl::draw_stats()
{
    if( ImGui::BeginTable( "STATS_MAIN", list_detail_columns(), CHARACTER_CREATOR_TABLE_FLAGS ) ) {
        setup_list_detail_ui( char_creation::get_character_stat_header( cc_uistate.selected_stat_index ) );
        ImGui::NewLine();
        char_creation::draw_stat_details( get_avatar() );
        ImGui::EndTable();
    }
}

void character_creator_ui_impl::draw_traits()
{
    const avatar &u = get_avatar();
    cc_uistate.recalc_trait_list( u );
    const trait_id selected_trait = cc_uistate.get_selected_trait();
    if( ImGui::BeginTable( "TRAITS_MAIN", list_detail_columns(), CHARACTER_CREATOR_TABLE_FLAGS ) ) {
        if( !selected_trait.is_null() ) {
            std::string trait_name = selected_trait->name();
            if( u.has_trait( selected_trait ) ) {
                append_screen_reader_active( trait_name );
            }
            setup_list_detail_ui( trait_name );
            draw_spacer();
            draw_colored_text_wrap( selected_trait->desc(), c_white );
        } else {
            setup_list_detail_ui();
        }
        ImGui::EndTable();
    }
}

void character_creator_ui_impl::draw_skills()
{
    cc_uistate.recalc_skill_list();
    if( ImGui::BeginTable( "SKILLS_MAIN", list_detail_columns(), CHARACTER_CREATOR_TABLE_FLAGS ) ) {
        const skill_id selected_skill = cc_uistate.get_selected_skill();
        if( !selected_skill.is_null() ) {
            const avatar &u = get_avatar();
            setup_list_detail_ui( remove_color_tags( get_skill_entry_text( selected_skill, u ) ) );
            draw_spacer();
            if( legacy_point_pool( cc_uistate.pool ) ) {
                const int current_level = u.get_skill_level( selected_skill );
                const int next_level = character_creation_adjust_skill( cc_uistate.pool, current_level, 1 );
                const int next_cost = character_creation_skill_cost( next_level ) -
                                      character_creation_skill_cost( current_level );
                const point_pool_status status( u );
                const nc_color cost_color = next_cost <= status.spendable_points( cc_uistate.pool ) ?
                                            c_light_green : c_light_red;
                draw_colored_text_wrap( string_format( _( "Next upgrade cost: %d point(s)" ), next_cost ),
                                        cost_color );
                draw_spacer();
            }
            draw_colored_text_wrap( selected_skill->description(), c_white );
            draw_spacer();

            std::map<skill_id, int> prof_skills;
            const profession::StartingSkillList &pskills = u.identity().prof->skills();
            std::copy( pskills.begin(), pskills.end(),
                       std::inserter( prof_skills, prof_skills.begin() ) );

            char_creation::draw_skill_details( u, prof_skills, selected_skill );
        } else {
            setup_list_detail_ui();
        }
        ImGui::EndTable();
    }
}

void character_creator_ui_impl::draw_summary()
{
    avatar &u = get_avatar();
    const Character &who = get_player_character();
    ImGui::PushStyleVar( ImGuiStyleVar_CellPadding, { 20.0f, 0.0f } );
    // One extra content-sized column holds the character preview when it is enabled, matching the
    // other tabs. This table sizes columns to their content (SizingFixedFit), so the preview simply
    // occupies its own right-hand column without disturbing the existing three.
    const int summary_cols = 3 + preview_extra_columns();
    if( ImGui::BeginTable( "DESCRIPTION_MAIN", summary_cols, CHARACTER_CREATOR_TABLE_FLAGS |
                           ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX | ImGuiTableFlags_BordersInnerV ) ) {
        ImGui::TableNextColumn();

        char_creation::draw_character_stats( who, false );
        draw_spacer();
        char_creation::draw_character_skills( who );

        ImGui::NewLine();
        ImGui::TableNextColumn();
        char_creation::draw_character_traits( who );
        draw_spacer();
        char_creation::draw_character_proficiencies( who );
        draw_spacer();
        char_creation::draw_hobby_selected( u );

        ImGui::NewLine();
        ImGui::TableNextColumn();
        char_creation::draw_location( u );
        draw_spacer();
        if( char_creation::show_starting_city() ) {
            char_creation::draw_starting_city( u );
            draw_spacer();
        }
        char_creation::draw_starting_vehicle( who );
        draw_spacer();
        bool dummy = true;
        char_creation::draw_profession_bionics( dummy, _( "Bionics" ), *who.identity().prof );

        set_detail_scroll();

#if defined(TILES)
        if( character_preview_active() ) {
            ImGui::TableNextColumn();
            draw_character_preview_cell( u );
        }
#endif

        ImGui::EndTable();
    }
    ImGui::PopStyleVar();
}

cataimgui::bounds character_creator_ui_impl::get_bounds()
{
    const ImVec2 viewport = ImGui::GetMainViewport()->WorkSize;
    return { 0, 0, viewport.x, viewport.y };
}

template<typename T>
static int find_index( const std::vector<T> &vec, const T &obj )
{
    int ret = 0;
    ret = std::distance( vec.begin(), std::find( vec.begin(), vec.end(), obj ) );
    return ret;
}

void character_creator_uistate::recalc_scenario_list( const avatar &u )
{
    if( recalc_scenarios ) {
        std::vector<const scenario *> new_scenarios;
        for( const scenario &scen : scenario::get_all() ) {
            if( scen.scen_is_blacklisted() ) {
                continue;
            }
            new_scenarios.push_back( &scen );
        }
        scenario_sorter scen_sorter{ true, u.identity().male, cities_enabled() };
        std::stable_sort( new_scenarios.begin(), new_scenarios.end(), scen_sorter );
        sorted_scenarios = new_scenarios;
        selected_scenario_index = find_index( sorted_scenarios, get_scenario() );
        recalc_scenarios = false;
    }
}

void character_creator_uistate::recalc_profession_list( const avatar &u )
{
    if( recalc_professions ) {
        std::vector<profession_id> new_profs = get_scenario()->permitted_professions();
        profession_sorter prof_sorter { true, u.identity().male };
        std::stable_sort( new_profs.begin(), new_profs.end(), prof_sorter );
        sorted_professions = new_profs;
        selected_profession_index = find_index( sorted_professions, u.identity().prof->ident() );
        recalc_professions = false;
    }
}

void character_creator_uistate::recalc_hobby_list( const avatar &u )
{
    if( recalc_hobbies ) {
        std::vector<profession_id> new_hobbies = get_scenario()->permitted_hobbies();
        new_hobbies.erase( std::remove_if( new_hobbies.begin(), new_hobbies.end(),
        [&u]( const string_id<profession> &hobby ) {
            return !u.identity().prof->allows_hobby( hobby );
        } ), new_hobbies.end() );
        if( new_hobbies.empty() ) {
            debugmsg( "Why would you blacklist all hobbies?" );
            new_hobbies = profession::get_all_hobbies();
        }
        profession_sorter prof_sorter { true, u.identity().male };
        std::stable_sort( new_hobbies.begin(), new_hobbies.end(), prof_sorter );
        sorted_hobbies = new_hobbies;
        selected_hobby_index = 0;
        recalc_hobbies = false;
    }
}

void character_creator_uistate::recalc_hobbies_taken_list( const avatar &u )
{
    if( recalc_hobbies_taken ) {
        sorted_hobbies_taken.clear();
        for( const profession_id prof : sorted_hobbies ) {
            sorted_hobbies_taken.emplace_back( u.identity().hobbies.count( &*prof ) == 0 );
        }
        recalc_hobbies_taken = false;
    }
}

bool character_creator_uistate::hobby_conflict_check( const avatar &u )
{
    // Do not allow selection of hobby if there's a trait conflict
    const profession_id &selected_hobby = get_selected_hobby();
    bool conflict_found = false;
    bool conflict_reason_found = false;
    for( const trait_and_var &new_trait : selected_hobby->get_locked_traits() ) {
        if( ccb::domains::character::has_conflicting_trait( u,  new_trait.trait ) ) {
            conflict_found = true;
            for( const trait_and_var &suspect : u.identity().prof->get_locked_traits() ) {
                if( are_conflicting_traits( new_trait.trait, suspect.trait ) ) {
                    conflict_reason_found = true;
                    popup( _( "The trait [%1$s] conflicts with profession [%2$s]'s trait [%3$s]." ), new_trait.name(),
                           u.identity().prof->gender_appropriate_name( u.identity().male ), suspect.name() );
                }
            }
            for( const profession *hobby : u.identity().hobbies ) {
                for( const trait_and_var &suspect : hobby->get_locked_traits() ) {
                    if( are_conflicting_traits( new_trait.trait, suspect.trait ) ) {
                        conflict_reason_found = true;
                        popup( _( "The trait [%1$s] conflicts with background [%2$s]'s trait [%3$s]." ), new_trait.name(),
                               hobby->gender_appropriate_name( u.identity().male ), suspect.name() );
                    }
                }
            }
        }
    }
    if( conflict_found ) {
        if( !conflict_reason_found ) {
            popup( _( "A conflicting trait is preventing you from taking %s" ),
                   selected_hobby->gender_appropriate_name( u.identity().male ) );
        }
        return false;
    }
    return true;
}

void character_creator_uistate::recalc_trait_list( const avatar &u )
{
    if( recalc_traits ) {
        sorted_traits.clear();
        for( const mutation_branch &traits_iter : mutation_branch::get_all() ) {
            // Don't list blacklisted traits
            if( mutation_branch::trait_is_blacklisted( traits_iter.id ) ) {
                continue;
            }

            // Always show profession locked traits, regardless of if they are forbidden
            const std::vector<trait_and_var> proftraits = u.identity().prof->get_locked_traits();
            auto pred = [&traits_iter]( const trait_and_var & query ) {
                return query.trait == traits_iter.id;
            };
            const bool is_proftrait = std::find_if( proftraits.begin(), proftraits.end(),
                                                    pred ) != proftraits.end();

            bool is_hobby_locked_trait = false;
            for( const profession *hobby : u.identity().hobbies ) {
                is_hobby_locked_trait = is_hobby_locked_trait || hobby->is_locked_trait( traits_iter.id );
            }

            // We show all starting traits, even if we can't pick them, to keep the interface consistent.
            if( traits_iter.startingtrait || get_scenario()->traitquery( traits_iter.id ) || is_proftrait ||
                is_hobby_locked_trait ) {
                sorted_traits.emplace_back( traits_iter.id );
            }
        }
        std::sort( sorted_traits.begin(), sorted_traits.end(), trait_display_nocolor_sort );
        selected_trait_index = 0;
        recalc_traits = false;
    }
}

void character_creator_uistate::recalc_skill_list()
{
    if( recalc_skills ) {
        sorted_skills = Skill::get_skills_sorted_by(
        []( const Skill & a, const Skill & b ) {
            if( a.display_category() == b.display_category() ) {
                return localized_compare( a.name(), b.name() );
            } else {
                return a.display_category() < b.display_category();
            }
        } );
        recalc_skills = false;
    }
}

void character_creator_uistate::set_initial_tab( character_creator_tab first_tab )
{
    selected_tab = switched_tab = previous_tab = first_tab;
}

const scenario *character_creator_uistate::get_selected_scenario()
{
    if( selected_scenario_index < 0 ||
        selected_scenario_index >= static_cast<int>( sorted_scenarios.size() ) ) {
        return nullptr;
    }
    return sorted_scenarios[selected_scenario_index];
}

profession_id character_creator_uistate::get_selected_profession()
{
    if( selected_profession_index < 0 ||
        selected_profession_index >= static_cast<int>( sorted_professions.size() ) ) {
        return profession_id::NULL_ID();
    }
    return sorted_professions[selected_profession_index];
}

pool_type character_creator_uistate::get_selected_pool() const
{
    if( selected_pool_index < 0 || selected_pool_index >= static_cast<int>( sorted_pools.size() ) ) {
        return pool;
    }
    return sorted_pools[selected_pool_index];
}

profession_id character_creator_uistate::get_selected_hobby()
{
    if( selected_hobby_index < 0 ||
        selected_hobby_index >= static_cast<int>( sorted_hobbies.size() ) ) {
        return profession_id::NULL_ID();
    }
    return sorted_hobbies[selected_hobby_index];
}

trait_id character_creator_uistate::get_selected_trait()
{
    if( selected_trait_index < 0 ||
        selected_trait_index >= static_cast<int>( sorted_traits.size() ) ) {
        return trait_id::NULL_ID();
    }
    return sorted_traits[selected_trait_index];
}

skill_id character_creator_uistate::get_selected_skill()
{
    if( selected_skill_index < 0 ||
        selected_skill_index >= static_cast<int>( sorted_skills.size() ) ) {
        return skill_id::NULL_ID();
    }
    return sorted_skills[selected_skill_index]->ident();
}

void character_creator_uistate::reset()
{
    sorted_scenarios.clear();
    sorted_professions.clear();
    cached_profession_inventory.clear();
    sorted_hobbies.clear();
    sorted_traits.clear();
    sorted_skills.clear();
    sorted_hobbies_taken.clear();

    rating_string.clear();
    top_bar_button_action.clear();

    stats = { 8, 8, 8, 8 };

    selected_profession_index = 0;
    selected_scenario_index = 0;
    selected_hobby_index = 0;
    selected_stat_index = 0;
    selected_trait_index = 0;
    selected_skill_index = 0;

    recalc_rating = true;
    recalc_scenarios = true;
    recalc_professions = true;
    recalc_hobbies = true;
    recalc_hobbies_taken = true;
    recalc_traits = true;
    recalc_skills = true;

    no_name_entered = false;
    scrolled_up = false;
    scrolled_down = false;
    quit_to_main_menu = false;
    finished_character_creator = false;
}

static int choose_location( const avatar &you )
{
    uilist select_location;
    select_location.text = _( "Select a starting location." );
    int offset = 1;
    const std::string random_start_location_text = string_format( n_gettext(
            "<color_red>* Random location *</color> (<color_white>%d</color> variant)",
            "<color_red>* Random location *</color> (<color_white>%d</color> variants)",
            get_scenario()->start_location_targets_count() ), get_scenario()->start_location_targets_count() );
    uilist_entry entry_random_start_location( RANDOM_START_LOC_ENTRY, true, -1,
            random_start_location_text );
    select_location.entries.emplace_back( entry_random_start_location );

    for( const start_location &loc : start_locations::get_all() ) {
        if( get_scenario()->allowed_start( loc.id ) ) {
            std::string loc_name = loc.name();
            if( loc.targets_count() > 1 ) {
                loc_name = string_format( n_gettext( "%s (<color_white>%d</color> variant)",
                                                     "%s (<color_white>%d</color> variants)", loc.targets_count() ),
                                          loc_name, loc.targets_count() );
            }

            uilist_entry entry( loc.id.id().to_i(), true, -1, loc_name );

            select_location.entries.emplace_back( entry );

            if( !you.identity().random_start_location && loc.id.id() == you.identity().start_location.id() ) {
                select_location.selected = offset;
            }
            offset++;
        }
    }
    if( you.identity().random_start_location ) {
        select_location.selected = 0;
    }
    select_location.setup();
    select_location.query();
    return select_location.ret;
}

static bool legacy_character_is_valid( const avatar &you )
{
    if( !legacy_point_pool( cc_uistate.pool ) ) {
        return true;
    }

    if( you.get_str_base() > CHARACTER_CREATOR_LEGACY_STAT_MAX ||
        you.get_dex_base() > CHARACTER_CREATOR_LEGACY_STAT_MAX ||
        you.get_int_base() > CHARACTER_CREATOR_LEGACY_STAT_MAX ||
        you.get_per_base() > CHARACTER_CREATOR_LEGACY_STAT_MAX ) {
        popup( _( "Legacy point modes limit base stats to %d.  Lower the over-limit stats and try again." ),
               CHARACTER_CREATOR_LEGACY_STAT_MAX );
        return false;
    }

    const int max_trait_points = get_option<int>( "MAX_TRAIT_POINTS" );
    const std::pair<int, int> traits = selected_trait_points( you );
    if( traits.first > max_trait_points ) {
        popup( _( "You may only take %d points of positive traits in a legacy point mode." ),
               max_trait_points );
        return false;
    }
    if( traits.second > max_trait_points ) {
        popup( _( "You may only take %d points of negative traits in a legacy point mode." ),
               max_trait_points );
        return false;
    }

    const point_pool_status status( you );
    switch( status.get_error( cc_uistate.pool ) ) {
        case point_pool_error::TOTAL:
            popup( _( "Too many points allocated, change some features and try again." ) );
            return false;
        case point_pool_error::TRAIT:
            popup( _( "Too many trait points allocated, change some traits or lower some stats and try again." ) );
            return false;
        case point_pool_error::STAT:
            popup( _( "Too many stat points allocated, lower some stats and try again." ) );
            return false;
        case point_pool_error::NONE:
            break;
    }

    return !status.has_unspent_points() ||
           query_yn( _( "Remaining points will be discarded, are you sure you want to proceed?" ) );
}

bool character_creator_callback::key( const input_context &ctxt, const input_event &event,
                                      int, uilist * )
{
    const std::string &action = ctxt.input_to_action( event );
    if( !ui_parent->handle_action( action ) ) {
        return false;
    }
    return true;
}

bool character_creator_ui::handle_action( const std::string &action )
{
    avatar &you = get_avatar();

    const auto confirm_character_action = []( const std::string_view title,
    const std::string & message, const std::string & confirm_label, const bool danger ) {
#if defined(__ANDROID__)
        if( android_ui_mode::is_new_ui_build() ) {
            return adaptive_imgui_dialog::confirm( std::string( title ), message, confirm_label,
                                                   _( "Cancel" ), danger );
        }
#endif
        ( void )title;
        ( void )confirm_label;
        ( void )danger;
        return query_yn( message );
    };

    auto mod_stat_base = [&you]( int mod_value ) {
        character_stat selected_stat = static_cast<character_stat>( cc_uistate.selected_stat_index );
        const int maximum = character_creation_stat_max( cc_uistate.pool );
        cc_uistate.stats[cc_uistate.selected_stat_index] = std::clamp(
                cc_uistate.stats[cc_uistate.selected_stat_index] + mod_value,
                CHARACTER_STAT_MIN, maximum );
        set_stat_base( you, selected_stat, cc_uistate.stats[cc_uistate.selected_stat_index] );
    };
    auto mod_skill = [&you]( int mod_value ) {
        const skill_id selected_skill = cc_uistate.get_selected_skill();
        const int current_level = you.get_skill_level( selected_skill );
        if( ( current_level == MIN_SKILL && mod_value < 0 ) ||
            ( current_level == MAX_SKILL && mod_value > 0 ) ) {
            return;
        }
        const int new_level = character_creation_adjust_skill( cc_uistate.pool, current_level,
            mod_value );
        you.set_skill_level( selected_skill, new_level );
        you.set_knowledge_level( selected_skill, new_level );
    };

    if( action == "QUIT" && confirm_character_action( _( "Create Character" ),
            _( "Return to main menu?" ), _( "Return" ), true ) ) {
        cc_uistate.quit_to_main_menu = true;
    } else if( action == "PREV_TAB" ) {
        if( cc_uistate.selected_tab == CHARCREATOR_POINTS ) {
            if( confirm_character_action( _( "Create Character" ), _( "Return to main menu?" ),
                                          _( "Return" ), true ) ) {
                cc_uistate.quit_to_main_menu = true;
            }
        } else {
            --cc_uistate.selected_tab;
            cc_uistate.switched_tab = cc_uistate.selected_tab;
            upon_switching_tab();
        }
    } else if( action == "NEXT_TAB" ) {
        if( cc_uistate.selected_tab == CHARCREATOR_SUMMARY ) {
            if( !legacy_character_is_valid( you ) ) {
                return true;
            }
            std::string query = _( "Are you finished creating your character?" );
            const std::map<rating_category, OP_level> ratings =
                player_difficulty::getInstance().get_ratings();
            for( const auto &rating : ratings ) {
                query += "\n";
                //~ A character creation rating, for example "Defense: overpowered".
                query += string_format( _( "%1$s: %2$s" ),
                                        io::enum_to_string( rating.first ),
                                        player_difficulty::format_text_for( rating.second ) );
            }
            if( you.identity().name.empty() ) {
                query += "\n\n" + std::string( _( "Your name will be randomly generated." ) );
            }
            if( confirm_character_action( _( "Finish Character" ), query,
                                          _( "Finish" ), false ) ) {
                if( you.identity().name.empty() ) {
                    ccb::domains::character::pick_name( you );
                }
                cc_uistate.finished_character_creator = true;
            }
        } else {
            ++cc_uistate.selected_tab;
            cc_uistate.switched_tab = cc_uistate.selected_tab;
            upon_switching_tab();
        }
    } else if( action == "SCROLL_INFOBOX_UP" ) {
        cc_uistate.scrolled_up = true;
    } else if( action == "SCROLL_INFOBOX_DOWN" ) {
        cc_uistate.scrolled_down = true;
    } else if( action == "TOGGLE_TOP_BAR" ) {
        cc_uistate.top_bar_is_open = !cc_uistate.top_bar_is_open;
    } else if( action == "SAVE_TEMPLATE" ) {
        if( const auto name = query_for_template_name() ) {
            you.save_template( *name, cc_uistate.pool );
        }
    } else if( action == "RANDOMIZE_CHAR_NAME" ) {
        // Don't allow random names when sharing maps.
        // We don't need to check at the top as you won't be able to edit the name
        if( !MAP_SHARING::isSharing() ) {
            ccb::domains::character::pick_name( you );
        }
    } else if( action == "RANDOMIZE_CHAR_DESCRIPTION" ) {
        bool gender_selection = one_in( 2 );
        you.identity().male = gender_selection;
        if( one_in( 10 ) ) {
            outfit = !gender_selection;
        } else {
            outfit = gender_selection;
        }
        if( !MAP_SHARING::isSharing() ) {
            ccb::domains::character::pick_name( you );
        }
        ccb::domains::character::set_base_age( you,  rng( CHARACTER_AGE_MIN, CHARACTER_AGE_MAX ) );
        ccb::domains::character::randomize_height( you );
        ccb::domains::character::randomize_blood( you );
        ccb::domains::character::randomize_heartrate( you );
    } else if( action == "REROLL_CHARACTER" ) {
        cc_uistate.reset();
        you.randomize( true );
        update_uilist_entries();
    } else if( action == "REROLL_CHARACTER_WITH_SCENARIO" ) {
        cc_uistate.reset();
        you.randomize( false );
        update_uilist_entries();
    } else if( action == "CHANGE_GENDER" ) {
        you.identity().male = !you.identity().male;
    } else if( action == "CHANGE_OUTFIT" ) {
        outfit = !outfit;
    } else if( action == "CHANGE_START_OF_CATACLYSM" ) {
        const scenario *scen = get_scenario();
        scen->change_start_of_cataclysm( calendar_ui::select_time_point( scen->start_of_cataclysm(),
                _( "Select cataclysm start date" ), calendar_ui::granularity::hour, true ) );
    } else if( action == "CHANGE_START_OF_GAME" ) {
        const scenario *scen = get_scenario();
        scen->change_start_of_game( calendar_ui::select_time_point( scen->start_of_game(),
                _( "Select game start date" ), calendar_ui::granularity::hour, true ) );
    } else if( action == "RESET_CALENDAR" ) {
        get_scenario()->reset_calendar();
    } else if( action == "CHOOSE_CITY" && north_america::offer_starting_city() ) {
        char_creation::choose_north_american_city( you );
    } else if( action == "CHOOSE_CITY" && !city::get_all().empty() ) {
        std::vector<city> cities( city::get_all() );
        const auto cities_cmp_population = []( const city & a, const city & b ) {
            return std::tie( a.population, a.name ) > std::tie( b.population, b.name );
        };
        std::sort( cities.begin(), cities.end(), cities_cmp_population );
#if defined(__ANDROID__)
        if( android_ui_mode::is_new_ui_build() ) {
            std::vector<adaptive_imgui_dialog::entry> city_entries;
            city_entries.reserve( cities.size() + 1 );
            city_entries.push_back( { _( "Random" ), _( "Let the game choose a starting city." ),
                                      true, false } );
            int initial_selection = 0;
            for( size_t index = 0; index < cities.size(); ++index ) {
                const city &candidate = cities[index];
                city_entries.push_back( { candidate.name,
                                          string_format( _( "Population: %d" ),
                                                  candidate.population ),
                                          true, false } );
                if( you.starting_city && you.starting_city->name == candidate.name &&
                    you.starting_city->pos_om == candidate.pos_om ) {
                    initial_selection = static_cast<int>( index ) + 1;
                }
            }
            const std::optional<int> selected = adaptive_imgui_dialog::select(
                                                    _( "Starting City" ), city_entries,
                                                    std::string(), initial_selection );
            if( selected && *selected == 0 ) {
                you.starting_city.reset();
                you.world_origin.reset();
            } else if( selected ) {
                const city &chosen = cities[*selected - 1];
                you.starting_city = chosen;
                you.world_origin = chosen.pos_om;
            }
        } else
#endif
        {
            uilist cities_menu;
            ui::omap::setup_cities_menu( cities_menu, cities );
            std::optional<city> c = ui::omap::select_city( cities_menu, cities, false );
            if( c.has_value() ) {
                you.identity().starting_city = c;
                you.identity().world_origin = c->pos_om;
            }
        }
    } else if( action == "CHOOSE_LOCATION" ) {
        int selected_location_index = -1;
#if defined(__ANDROID__)
        if( android_ui_mode::is_new_ui_build() ) {
            std::vector<adaptive_imgui_dialog::entry> location_entries;
            std::vector<int> location_ids;
            location_entries.push_back( { _( "Random location" ),
                                          string_format( n_gettext( "%d variant", "%d variants",
                                                  get_scenario()->start_location_targets_count() ),
                                                  get_scenario()->start_location_targets_count() ),
                                          true, false } );
            location_ids.push_back( RANDOM_START_LOC_ENTRY );
            int initial_selection = 0;
            for( const start_location &loc : start_locations::get_all() ) {
                if( !get_scenario()->allowed_start( loc.id ) ) {
                    continue;
                }
                location_entries.push_back( { loc.name(),
                                              string_format( n_gettext( "%d variant", "%d variants",
                                                      loc.targets_count() ), loc.targets_count() ),
                                              true, false } );
                location_ids.push_back( loc.id.id().to_i() );
                if( !you.random_start_location && loc.id == you.start_location ) {
                    initial_selection = static_cast<int>( location_ids.size() ) - 1;
                }
            }
            const std::optional<int> location_choice = adaptive_imgui_dialog::select(
                    _( "Starting Location" ), location_entries, std::string(), initial_selection );
            selected_location_index = location_choice ? location_ids[*location_choice] : -1;
        } else
#endif
        {
            selected_location_index = choose_location( you );
        }
        if( selected_location_index == RANDOM_START_LOC_ENTRY ) {
            you.identity().random_start_location = true;
        } else if( selected_location_index >= 0 ) {
            for( const start_location &loc : start_locations::get_all() ) {
                if( loc.id.id().to_i() == selected_location_index ) {
                    you.identity().random_start_location = false;
                    you.identity().start_location = loc.id;
                    break;
                }
            }
        }
    } else if( action == "CHANGE_NAME" ) {
        string_input_popup_imgui popup( 60, you.identity().name );
        popup.set_description( _( "Enter name.  Cancel to delete all." ) );
        popup.set_max_input_length( NAME_CHARACTER_LIMIT );
        you.identity().name = popup.query();
    } else if( action == "CHANGE_AGE" ) {
        const int age_current = you.base_age();
        number_input_popup<int> age_query( 0, age_current,
                                           string_format( _( "Enter age in years.  Minimum %d, maximum %d" ),
                                                   CHARACTER_AGE_MIN, CHARACTER_AGE_MAX ) );
        int age_result = age_query.query();
        if( age_result != age_current ) {
            ccb::domains::character::set_base_age( you,  clamp( age_result, CHARACTER_AGE_MIN, CHARACTER_AGE_MAX ) );
        }
    } else if( action == "CHANGE_HEIGHT" ) {

        const int height_current = you.base_height();
        const int min_allowed_height = Character::min_height();
        const int max_allowed_height = Character::max_height();

        number_input_popup<int> height_query( 0, height_current,
                                              string_format( _( "Enter height in centimeters.  Minimum %d, maximum %d" ),
                                                      min_allowed_height, max_allowed_height ) );
        int height_result = height_query.query();
        if( height_result != height_current ) {
            you.set_base_height( clamp( height_result, min_allowed_height, max_allowed_height ) );
        }
    } else if( action == "CHANGE_BLOOD_TYPE" ) {
        if( !you.body_state().blood_rh_factor ) {
            you.body_state().blood_rh_factor = true;
        } else {
            if( static_cast<blood_type>( static_cast<int>( you.body_state().my_blood_type ) + 1 ) <
                blood_type::blood_acid ) {
                you.body_state().my_blood_type = static_cast<blood_type>( static_cast<int>( you.body_state().my_blood_type ) + 1 );
                you.body_state().blood_rh_factor = false;
            } else {
                you.body_state().my_blood_type = static_cast<blood_type>( 0 );
                you.body_state().blood_rh_factor = false;
            }
        }
    } else if( action == "INCREASE_VALUE" ) {
        if( cc_uistate.selected_tab == CHARCREATOR_SKILLS ) {
            mod_skill( 1 );
        } else if( cc_uistate.selected_tab == CHARCREATOR_STATS ) {
            mod_stat_base( 1 );
        }
        update_uilist_entries();
    } else if( action == "DECREASE_VALUE" ) {
        if( cc_uistate.selected_tab == CHARCREATOR_SKILLS ) {
            mod_skill( -1 );
        } else if( cc_uistate.selected_tab == CHARCREATOR_STATS ) {
            mod_stat_base( -1 );
        }
        update_uilist_entries();
    } else {
        return false;
    }
    cc_uistate.recalc_rating = true;
    cc_uistate.cached_profession_inventory.clear();
    return true;
}

void character_creator_callback::confirm( uilist *menu )
{
    avatar &u = get_avatar();
    int uilist_returned = menu->ret;

    if( menu->ret == -1 ) {
        uilist_returned = menu->selected;
        if( uilist_returned == -1 ) {
            return;
        }
    }

    switch( cc_uistate.selected_tab ) {
        case CHARCREATOR_POINTS: {
            cc_uistate.selected_pool_index = uilist_returned;
            const pool_type selected_pool = cc_uistate.get_selected_pool();
            cc_uistate.pool = selected_pool;
            if( cc_uistate.compatibility_pool && selected_pool != *cc_uistate.compatibility_pool ) {
                cc_uistate.compatibility_pool.reset();
                cc_uistate.sorted_pools = cc_uistate.allowed_pools;
                cc_uistate.selected_pool_index = std::distance(
                                                     cc_uistate.sorted_pools.begin(),
                                                     std::find( cc_uistate.sorted_pools.begin(), cc_uistate.sorted_pools.end(),
                                                         selected_pool ) );
            }
            break;
        }
        case CHARCREATOR_SCENARIO: {
            cc_uistate.selected_scenario_index = uilist_returned;

            const scenario *selected_scenario = cc_uistate.get_selected_scenario();
            ret_val<void> can_pick = selected_scenario->can_pick();

            scenario_sorter sorter{ true, u.identity().male, cities_enabled() };

            if( !can_pick.success() ) {
                popup( can_pick.str() );
                return;
            }

            if( selected_scenario->has_flag( "CITY_START" ) && !sorter.cities_enabled ) {
                return;
            }
            reset_scenario( u, selected_scenario );

            cc_uistate.recalc_professions = true;
            cc_uistate.recalc_hobbies = true;
            cc_uistate.recalc_traits = true;
            break;
        }
        case CHARCREATOR_PROFESSION: {
            cc_uistate.selected_profession_index = uilist_returned;

            const profession_id selected_profession = cc_uistate.get_selected_profession();
            ret_val<void> can_pick = cc_uistate.get_selected_profession()->can_pick();

            if( !can_pick.success() ) {
                popup( can_pick.str() );
                return;
            }

            // Remove traits from the previous profession
            for( const trait_and_var &old : u.identity().prof->get_locked_traits() ) {
                ccb::domains::character::toggle_trait_deps( u,  old.trait );
            }

            u.identity().prof = &*selected_profession;

            // Remove pre-selected traits that conflict
            // with the new profession's traits
            for( const trait_and_var &new_trait : selected_profession->get_locked_traits() ) {
                if( ccb::domains::character::has_conflicting_trait( u,  new_trait.trait ) ) {
                    for( const trait_id &suspect_trait : u.get_mutations() ) {
                        if( are_conflicting_traits( new_trait.trait, suspect_trait ) ) {
                            popup( _( "Your trait %1$s has been removed since it conflicts with the %2$s's %3$s trait." ),
                                   u.mutation_name( suspect_trait ), u.identity().prof->gender_appropriate_name( u.identity().male ), new_trait.name() );
                            ccb::domains::character::toggle_trait_deps( u,  suspect_trait );
                        }
                    }
                }
            }
            // Add traits for the new profession (and perhaps scenario, if, for example,
            // both the scenario and old profession require the same trait)
            ccb::domains::character::add_traits( u );

            cc_uistate.recalc_hobbies = true;
            cc_uistate.recalc_traits = true;
            cc_uistate.cached_profession_inventory.clear();
            break;
        }
        case CHARCREATOR_BACKGROUND: {
            select( menu );
            if( !cc_uistate.hobby_conflict_check( u ) ) {
                return;
            }

            const profession *selected_hobby = &*cc_uistate.get_selected_hobby();
            // Toggle hobby
            bool enabling = false;
            if( u.identity().hobbies.count( selected_hobby ) == 0 ) {
                // Add hobby, and decrement point cost
                u.identity().hobbies.insert( selected_hobby );
                enabling = true;
            } else {
                // Remove hobby and refund point cost
                u.identity().hobbies.erase( selected_hobby );
            }

            // Add or remove traits from hobby
            for( const trait_and_var &cur : selected_hobby->get_locked_traits() ) {
                const trait_id &trait = cur.trait;
                if( enabling ) {
                    if( !u.has_trait( trait ) ) {
                        ccb::domains::character::toggle_trait_deps( u,  trait );
                    }
                    continue;
                }
                int from_other_hobbies = u.identity().prof->is_locked_trait( trait ) ? 1 : 0;
                for( const profession *hby : u.identity().hobbies ) {
                    if( hby->ident() != selected_hobby->ident() && hby->is_locked_trait( trait ) ) {
                        from_other_hobbies++;
                    }
                }
                if( from_other_hobbies > 0 ) {
                    continue;
                }
                ccb::domains::character::toggle_trait_deps( u,  trait );
            }

            cc_uistate.recalc_traits = true;
            cc_uistate.recalc_hobbies_taken = true;
            cc_uistate.recalc_hobbies_taken_list( u );
            break;
        }
        case CHARCREATOR_STATS: {
            select( menu );
            const int selected_stat_index = cc_uistate.selected_stat_index;

            character_stat selected_stat = static_cast<character_stat>( selected_stat_index );
            const int stat_queried = cc_uistate.stats[selected_stat_index];
            const int maximum = character_creation_stat_max( cc_uistate.pool );
            number_input_popup<int> stat_query( 0, stat_queried,
                                                string_format( _( "Set new %s (between %d and %d):" ),
                                                        _( io::enum_to_full_string( selected_stat ) ),
                                                        CHARACTER_STAT_MIN, maximum ) );
            int stat_queried_result = stat_query.query();
            const int stat_result_clamped = std::clamp( stat_queried_result, CHARACTER_STAT_MIN,
                maximum );
            if( stat_result_clamped != stat_queried ) {
                set_stat_base( u, selected_stat, stat_result_clamped );
                cc_uistate.stats[selected_stat_index] = stat_result_clamped;
            }

            break;
        }
        case CHARCREATOR_TRAITS: {
            select( menu );
            int inc_type = 0;
            const trait_id cur_trait = cc_uistate.get_selected_trait();
            std::string variant;

            // Look through the profession bionics, and see if any of them conflict with this trait
            std::vector<bionic_id> cbms_blocking_trait = bionics_cancelling_trait( u.identity().prof->CBMs(), cur_trait );
            const std::unordered_set<trait_id> conflicting_traits = ccb::domains::character::get_conflicting_traits( u,  cur_trait );

            if( u.has_trait( cur_trait ) ) {
                if( !cur_trait->variants.empty() ) {
                    const mutation_variant *rval = char_creation::variant_trait_selection_menu( cur_trait );
                    if( rval == nullptr ) {
                        inc_type = -1;
                    } else {
                        u.set_mut_variant( cur_trait, rval );
                    }
                } else {
                    inc_type = -1;

                    if( get_scenario()->is_locked_trait( cur_trait ) ) {
                        inc_type = 0;
                        popup( _( "Your scenario of %s prevents you from removing this trait." ),
                               get_scenario()->gender_appropriate_name( u.identity().male ) );
                    } else if( u.identity().prof->is_locked_trait( cur_trait ) ) {
                        inc_type = 0;
                        popup( _( "Your profession of %s prevents you from removing this trait." ),
                               u.identity().prof->gender_appropriate_name( u.identity().male ) );
                    }
                    for( const profession *hobbies : u.identity().hobbies ) {
                        if( hobbies->is_locked_trait( cur_trait ) ) {
                            inc_type = 0;
                            popup( _( "Your background of %s prevents you from removing this trait." ),
                                   hobbies->gender_appropriate_name( u.identity().male ) );
                        }
                    }
                }
            } else if( !conflicting_traits.empty() ) {
                std::vector<std::string> conflict_names;
                conflict_names.reserve( conflicting_traits.size() );
                for( const trait_id &trait : conflicting_traits ) {
                    conflict_names.emplace_back( u.mutation_name( trait ) );
                }
                popup( _( "You already picked some conflicting traits: %s." ),
                       enumerate_as_string( conflict_names ) );
            } else if( get_scenario()->is_forbidden_trait( cur_trait ) ) {
                popup( _( "The scenario you picked prevents you from taking this trait!" ) );
            } else if( u.identity().prof->is_forbidden_trait( cur_trait ) ) {
                popup( _( "Your profession of %s prevents you from taking this trait." ),
                       u.identity().prof->gender_appropriate_name( u.identity().male ) );
            } else if( !cbms_blocking_trait.empty() ) {
                // Grab a list of the names of the bionics that block this trait
                // So that the player know what is preventing them from taking it
                std::vector<std::string> conflict_names;
                conflict_names.reserve( cbms_blocking_trait.size() );
                for( const bionic_id &conflict : cbms_blocking_trait ) {
                    conflict_names.emplace_back( conflict->name.translated() );
                }
                popup( _( "The following bionics prevent you from taking this trait: %s." ),
                       enumerate_as_string( conflict_names ) );
            } else {
                if( !cur_trait->variants.empty() ) {
                    const mutation_variant *rval = char_creation::variant_trait_selection_menu( cur_trait );
                    if( rval != nullptr ) {
                        inc_type = 1;
                        variant = rval->id;
                    } else {
                        inc_type = 0;
                    }
                } else {
                    inc_type = 1;
                }
            }

            //inc_type is either -1 or 1, so we can just multiply by it to invert
            if( inc_type != 0 ) {
                if( inc_type > 0 && legacy_point_pool( cc_uistate.pool ) ) {
                    const int max_trait_points = get_option<int>( "MAX_TRAIT_POINTS" );
                    const std::pair<int, int> current_points = selected_trait_points( u );
                    if( cur_trait->points > 0 && !character_creation_trait_limit_allows(
                            current_points.first, cur_trait->points, max_trait_points ) ) {
                        popup( _( "You may only take %d points of positive traits in a legacy point mode." ),
                               max_trait_points );
                        break;
                    }
                    if( cur_trait->points < 0 && !character_creation_trait_limit_allows(
                            current_points.second, -cur_trait->points, max_trait_points ) ) {
                        popup( _( "You may only take %d points of negative traits in a legacy point mode." ),
                               max_trait_points );
                        break;
                    }
                }
                ccb::domains::character::toggle_trait_deps( u,  cur_trait, variant );
            }
            break;
        }
        case CHARCREATOR_SKILLS: {
            select( menu );
            const skill_id skill_queried = cc_uistate.get_selected_skill();
            int previous_skill_level = u.get_skill_level( skill_queried );
            number_input_popup<int> skill_query( 0, previous_skill_level,
                                                 string_format( "Set new %s skill level (between %d and %d):",
                                                         skill_queried->name(), MIN_SKILL, MAX_SKILL ) );
            int skill_queried_result = skill_query.query();
            if( skill_queried_result != previous_skill_level ) {
                const int skill_result_clamped = character_creation_normalize_skill(
                                                     cc_uistate.pool, skill_queried_result );
                u.set_skill_level( skill_queried, skill_result_clamped );
                u.set_knowledge_level( skill_queried, skill_result_clamped );
            }
            break;
        }
        default:
            break;
    }
    cc_uistate.recalc_rating = true;
    ui_parent->update_uilist_entries();
}

void character_creator_callback::select( uilist *menu )
{
    int menu_selected = menu->selected;
    switch( cc_uistate.selected_tab ) {
        case CHARCREATOR_POINTS:
            cc_uistate.selected_pool_index = menu_selected;
            break;
        case CHARCREATOR_SCENARIO:
            cc_uistate.selected_scenario_index = menu_selected;
            break;
        case CHARCREATOR_PROFESSION:
            cc_uistate.selected_profession_index = menu_selected;
            cc_uistate.cached_profession_inventory.clear();
            break;
        case CHARCREATOR_BACKGROUND:
            cc_uistate.selected_hobby_index = menu_selected;
            break;
        case CHARCREATOR_STATS:
            cc_uistate.selected_stat_index = menu_selected;
            break;
        case CHARCREATOR_TRAITS: {
            cc_uistate.selected_trait_index = menu_selected < 0 ? 0 : menu_selected;
            break;
        }
        case CHARCREATOR_SKILLS: {
            cc_uistate.selected_skill_index = menu_selected;
            break;
        }
        default:
            break;
    }
}

void character_creator_callback::refresh( uilist *menu )
{
    menu->footer_text = !menu->filter.empty() ? string_format( "Filter: %s",
        menu->filter ) : std::string();
}

namespace
{
const bionic_id ma_bio_armor_arms( "bio_armor_arms" );
const bionic_id ma_bio_armor_legs( "bio_armor_legs" );
const bionic_id ma_bio_cqb( "bio_cqb" );
const skill_id ma_skill_unarmed( "unarmed" );
const weapon_category_id ma_weapon_category_OTHER_INVALID_WEAP_CAT( "OTHER_INVALID_WEAP_CAT" );

std::string ma_required_skill_as_string( const skill_id &skill, const int required_skill,
        const int player_skill )
{
    std::string difficulty_tag;
    if( required_skill <= player_skill ) {
        difficulty_tag = "good";
    } else {
        difficulty_tag = "bad";
    }
    return string_format( "<info>%s</info> <%s>(%d/%d)</%s>", skill->name(), difficulty_tag,
                          player_skill, required_skill, difficulty_tag );
}

class ma_details_ui
{
        friend class ma_details_ui_impl;
    public:
        void draw_ma_details_ui( const matype_id &style_selected );
};

class ma_details_ui_impl : public cataimgui::window
{
    public:
        std::string last_action;
        explicit ma_details_ui_impl( const matype_id &style_selected ) : cataimgui::window(
                string_format( _( "Martial art style details - %s" ),
                               style_selected.obj().name.translated().c_str() ),
                ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoNav ) {
            ma_style = style_selected;
        };
        void init_data();

    private:
        void draw_ma_details_text();

        size_t window_width = ImGui::GetMainViewport()->Size.x * 8 / 9;
        size_t window_height = ImGui::GetMainViewport()->Size.y * 8 / 9;

        bool general_info_group_collapsed = false;
        bool buffs_group_collapsed = false;
        bool techniques_group_collapsed = false;
        bool weapons_group_collapsed = false;

        matype_id ma_style;
        std::vector<std::string> general_info_text;
        std::map<std::string, std::vector<std::string>> buffs_text;
        std::map<std::string, std::vector<std::string>> techniques_text;
        std::map<std::string, std::string> weapons_text;
        int buffs_total = 0;
        int weapons_total = 0;

        cataimgui::scroll s = cataimgui::scroll::none;

    protected:
        void draw_controls() override;
};

void ma_details_ui::draw_ma_details_ui( const matype_id &style_selected )
{
    input_context ctxt( "MA_DETAILS_UI" );
    ma_details_ui_impl p_impl( style_selected );

    p_impl.init_data();

    ctxt.register_navigate_ui_list();
    ctxt.register_leftright();
    ctxt.register_action( "TOGGLE_GENERAL_INFO_GROUP" );
    ctxt.register_action( "TOGGLE_BUFFS_GROUP" );
    ctxt.register_action( "TOGGLE_TECHNIQUES_GROUP" );
    ctxt.register_action( "TOGGLE_WEAPONS_GROUP" );
    ctxt.register_action( "SELECT" );
    ctxt.register_action( "MOUSE_MOVE" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    ctxt.register_action( "QUIT" );
    ctxt.set_timeout( 10 );

    while( true ) {
        ui_manager::redraw_invalidated();

        p_impl.last_action = ctxt.handle_input();

        if( p_impl.last_action == "QUIT" || !p_impl.get_is_open() ) {
            break;
        }
    }
}

void ma_details_ui_impl::init_data()
{
    general_info_text.clear();
    buffs_text.clear();
    techniques_text.clear();
    weapons_text.clear();

    buffs_total = 0;
    weapons_total = 0;

    if( !ma_style.str().empty() ) {
        const martialart &ma = ma_style.obj();

        if( ma.force_unarmed ) {
            general_info_text.emplace_back(
                _( "This style <bold>forces you to use unarmed strikes</bold>, even if wielding a weapon." ) );
        } else if( ma.allow_all_weapons ) {
            general_info_text.emplace_back( _( "This style can be used with <bold>all</bold> weapons." ) );
        } else if( ma.strictly_melee ) {
            general_info_text.emplace_back( _( "This is an <bold>armed</bold> combat style." ) );
        }

        if( ma.arm_block_with_bio_armor_arms || ma.arm_block != 99 ||
            ma.leg_block_with_bio_armor_legs || ma.leg_block != 99 ||
            ma.nonstandard_block != 99 ) {
            Character &u = get_player_character();
            int unarmed_skill = u.get_skill_level( ma_skill_unarmed );
            if( ccb::domains::character::has_active_bionic( u,  ma_bio_cqb ) ) {
                unarmed_skill = BIO_CQB_LEVEL;
            }
            if( ma.arm_block_with_bio_armor_arms ) {
                general_info_text.emplace_back(
                    _( "You can <info>arm block</info> by installing the <info>Arms Alloy Plating CBM</info>" ) );
            } else if( ma.arm_block != 99 ) {
                general_info_text.emplace_back( string_format(
                                                    _( "You can <info>arm block</info> at %s" ),
                                                    ma_required_skill_as_string( ma_skill_unarmed, ma.arm_block, unarmed_skill ) ) );
            }

            if( ma.leg_block_with_bio_armor_legs ) {
                general_info_text.emplace_back(
                    _( "You can <info>leg block</info> by installing the <info>Legs Alloy Plating CBM</info>" ) );
            } else if( ma.leg_block != 99 ) {
                general_info_text.emplace_back( string_format(
                                                    _( "You can <info>leg block</info> at %s" ),
                                                    ma_required_skill_as_string( ma_skill_unarmed, ma.leg_block, unarmed_skill ) ) );
                if( ma.nonstandard_block != 99 ) {
                    general_info_text.emplace_back( string_format(
                                                        _( "You can <info>block with mutated limbs</info> at %s" ),
                                                        ma_required_skill_as_string( ma_skill_unarmed, ma.nonstandard_block, unarmed_skill ) ) );
                }
            }
        }
        for( std::string &entry : general_info_text ) {
            entry = replace_colors( entry );
        }

        auto buff_desc = [&]( const std::string & title, const std::vector<mabuff_id> &buffs,
        bool passive = false ) {
            if( !buffs.empty() ) {
                for( const auto &buff : buffs ) {
                    buffs_total++;
                    std::vector<std::string> buff_lines =
                        string_split( replace_colors( buff->get_description( passive ) ), '\n' );
                    buffs_text[title].insert( buffs_text[title].end(), buff_lines.begin(), buff_lines.end() );
                }
            }
        };

        buff_desc( _( "Passive buffs" ), ma.static_buffs, true );
        buff_desc( _( "Move buffs" ), ma.onmove_buffs );
        buff_desc( _( "Pause buffs" ), ma.onpause_buffs );
        buff_desc( _( "Hit buffs" ), ma.onhit_buffs );
        buff_desc( _( "Miss buffs" ), ma.onmiss_buffs );
        buff_desc( _( "Attack buffs" ), ma.onattack_buffs );
        buff_desc( _( "Crit buffs" ), ma.oncrit_buffs );
        buff_desc( _( "Kill buffs" ), ma.onkill_buffs );
        buff_desc( _( "Dodge buffs" ), ma.ondodge_buffs );
        buff_desc( _( "Block buffs" ), ma.onblock_buffs );
        buff_desc( _( "Get hit buffs" ), ma.ongethit_buffs );

        for( const auto &tech : ma.techniques ) {
            std::vector<std::string> tehcnique_lines =
                string_split( replace_colors( tech.obj().get_description() ), '\n' );
            techniques_text[tech.obj().name.translated() ] = tehcnique_lines;
        }

        std::vector<itype_id> valid_ma_weapons;
        std::copy( ma.weapons.begin(), ma.weapons.end(), std::back_inserter( valid_ma_weapons ) );
        for( const itype *itp : item_controller->all() ) {
            const itype_id &weap_id = itp->get_id();
            if( ma.has_weapon( weap_id ) ) {
                valid_ma_weapons.emplace_back( weap_id );
            }
        }

        if( !valid_ma_weapons.empty() ) {
            Character &player = get_player_character();
            std::map<weapon_category_id, std::vector<std::string>> weaps_by_cat;
            std::sort( valid_ma_weapons.begin(), valid_ma_weapons.end(),
            []( const itype_id & w1, const itype_id & w2 ) {
                return localized_compare( item::nname( w1 ), item::nname( w2 ) );
            } );
            for( const itype_id &w : valid_ma_weapons ) {
                bool carrying = player.has_item_with( [&w]( const item & it ) {
                    return it.typeId() == w;
                } );
                std::string wname = player.get_wielded_item() && player.get_wielded_item()->typeId() == w ?
                                    colorize( item::nname( w ) + _( " (wielded)" ), c_light_cyan ) :
                                    carrying ? colorize( item::nname( w ), c_yellow ) : item::nname( w );
                bool cat_found = false;
                for( const weapon_category_id &w_cat : w->weapon_category ) {
                    if( ma.weapon_category.empty() || ma.weapon_category.count( w_cat ) > 0 ) {
                        weaps_by_cat[w_cat].push_back( wname );
                        cat_found = true;
                    }
                }
                if( !cat_found ) {
                    weaps_by_cat[ma_weapon_category_OTHER_INVALID_WEAP_CAT].push_back( wname );
                }
                weapons_total++;
            }

            bool has_other_cat = false;
            for( auto &weaps : weaps_by_cat ) {
                if( weaps.first == ma_weapon_category_OTHER_INVALID_WEAP_CAT ) {
                    has_other_cat = true;
                    continue;
                }
                weaps.second.erase( std::unique( weaps.second.begin(), weaps.second.end() ), weaps.second.end() );
                std::string w_cat;
                if( weaps.first.is_valid() ) {
                    w_cat = weaps.first->name().translated();
                } else {
                    w_cat = weaps.first.str() + " - MISSING JSON DEFINITION";
                }

                weapons_text.emplace( w_cat, enumerate_as_string( weaps.second ) );
            }
            if( has_other_cat ) {
                std::vector<std::string> &weaps = weaps_by_cat[ma_weapon_category_OTHER_INVALID_WEAP_CAT];
                weaps.erase( std::unique( weaps.begin(), weaps.end() ), weaps.end() );
                weapons_text.emplace( _( "OTHER" ), enumerate_as_string( weaps ) );
            }
        }
    }
}

void ma_details_ui_impl::draw_ma_details_text()
{
    if( !general_info_text.empty() &&
        ImGui::CollapsingHeader( _( "General info" ),
                                 general_info_group_collapsed ? ImGuiTreeNodeFlags_None : ImGuiTreeNodeFlags_DefaultOpen ) ) {
        for( const auto &entry : general_info_text ) {
            cataimgui::TextColoredParagraph( c_light_gray, entry );
            ImGui::NewLine();
        }
    }

    if( !buffs_text.empty() &&
        ImGui::CollapsingHeader( string_format( _( "Buffs (%d in %d categories)" ),
                buffs_total, buffs_text.size() ).c_str(),
                                 buffs_group_collapsed ? ImGuiTreeNodeFlags_None : ImGuiTreeNodeFlags_DefaultOpen ) ) {
        for( const auto &entry : buffs_text ) {
            cataimgui::TextColoredParagraph( c_header, entry.first );
            ImGui::NewLine();
            for( const auto &buff_line : entry.second ) {
                cataimgui::TextColoredParagraph( c_light_gray, buff_line );
                ImGui::NewLine();
            }
            ImGui::Separator();
        }
    }

    if( !techniques_text.empty() &&
        ImGui::CollapsingHeader( string_format( _( "Techniques (%d)" ), techniques_text.size() ).c_str(),
                                 techniques_group_collapsed ? ImGuiTreeNodeFlags_None : ImGuiTreeNodeFlags_DefaultOpen ) ) {
        for( const auto &entry : techniques_text ) {
            cataimgui::TextColoredParagraph( c_header, _( "Technique: " ) );
            ImGui::SameLine();
            cataimgui::TextColoredParagraph( c_bold, entry.first );
            ImGui::NewLine();
            for( const auto &technique_line : entry.second ) {
                cataimgui::TextColoredParagraph( c_light_gray, technique_line );
                ImGui::NewLine();
            }
            ImGui::Separator();
        }
    }

    if( !weapons_text.empty() &&
        ImGui::CollapsingHeader( string_format( _( "Weapons (%d in %d categories)" ),
                weapons_total, weapons_text.size() ).c_str(),
                                 weapons_group_collapsed ? ImGuiTreeNodeFlags_None : ImGuiTreeNodeFlags_DefaultOpen ) ) {
        for( const auto &entry : weapons_text ) {
            cataimgui::TextColoredParagraph( c_header, entry.first );
            ImGui::NewLine();
            cataimgui::TextColoredParagraph( c_white, entry.second );
            ImGui::NewLine();
            ImGui::Separator();
        }
    }

    cataimgui::set_scroll( s );
}

void ma_details_ui_impl::draw_controls()
{
    ImGui::SetWindowSize( ImVec2( window_width, window_height ), ImGuiCond_Once );

    if( last_action == "QUIT" ) {
        return;
    } else if( last_action == "TOGGLE_GENERAL_INFO_GROUP" ) {
        general_info_group_collapsed = !general_info_group_collapsed;
    } else if( last_action == "TOGGLE_BUFFS_GROUP" ) {
        buffs_group_collapsed = !buffs_group_collapsed;
    } else if( last_action == "TOGGLE_TECHNIQUES_GROUP" ) {
        techniques_group_collapsed = !techniques_group_collapsed;
    } else if( last_action == "TOGGLE_WEAPONS_GROUP" ) {
        weapons_group_collapsed = !weapons_group_collapsed;
    } else if( last_action == "UP" ) {
        s = cataimgui::scroll::line_up;
    } else if( last_action == "DOWN" ) {
        s = cataimgui::scroll::line_down;
    } else if( last_action == "LEFT" ) {
        ImGui::SetScrollX( ImGui::GetScrollX() - ImGui::CalcTextSize( "x" ).x );
    } else if( last_action == "RIGHT" ) {
        ImGui::SetScrollX( ImGui::GetScrollX() + ImGui::CalcTextSize( "x" ).x );
    } else if( last_action == "PAGE_UP" ) {
        s = cataimgui::scroll::page_up;
    } else if( last_action == "PAGE_DOWN" ) {
        s = cataimgui::scroll::page_down;
    } else if( last_action == "HOME" ) {
        s = cataimgui::scroll::begin;
    } else if( last_action == "END" ) {
        s = cataimgui::scroll::end;
    }

    draw_ma_details_text();
}

void show_ma_details_ui( const matype_id &style_selected )
{
    ma_details_ui new_instance;
    new_instance.draw_ma_details_ui( style_selected );
}
} // namespace

bool ma_style_callback::key( const input_context &ctxt, const input_event &event, int entnum,
                             uilist * )
{
    const std::string &action = ctxt.input_to_action( event );
    if( entnum < static_cast<int>( offset ) || action != "SHOW_DESCRIPTION" )  {
        return false;
    }

    matype_id style_selected;
    const size_t index = entnum;
    if( index >= offset && index - offset < styles.size() ) {
        style_selected = styles[index - offset];
    }

    show_ma_details_ui( style_selected );

    return true;
}

std::optional<martial_style_choice> query_martial_style_choice( const Character &you,
        std::optional<unsigned int> activating_bionic )
{
    enum style_selection {
        KEEP_HANDS_FREE = 0,
        AUTO_STYLE,
        STYLE_OFFSET
    };
    const auto &arts = *you.progression().martial_arts_data;
    auto selectable_styles = available_martial_styles( you, activating_bionic );

    input_context ctxt( "MELEE_STYLE_PICKER", keyboard_mode::keycode );
    ctxt.register_action( "SHOW_DESCRIPTION" );

    uilist kmenu;
    kmenu.title = _( "Select a style.\n" );
    kmenu.text = string_format( _( "STR: <color_white>%d</color>, DEX: <color_white>%d</color>, "
                                   "PER: <color_white>%d</color>, INT: <color_white>%d</color>\n"
                                   "Press [<color_yellow>%s</color>] for technique details and compatible weapons.\n" ),
                                you.get_str(), you.get_dex(), you.get_per(), you.get_int(),
                                ctxt.get_desc( "SHOW_DESCRIPTION" ) );
    ma_style_callback callback( static_cast<size_t>( STYLE_OFFSET ), selectable_styles );
    kmenu.callback = &callback;
    kmenu.input_category = "MELEE_STYLE_PICKER";
    kmenu.additional_actions.emplace_back( "SHOW_DESCRIPTION", translation() );
    kmenu.desc_enabled = true;
    kmenu.addentry_desc( KEEP_HANDS_FREE, true, 'h',
                         arts.keep_hands_free ? _( "Keep hands free (on)" ) : _( "Keep hands free (off)" ),
                         wrap60( _( "When this is enabled, player won't wield things unless explicitly told to." ) ) );

    kmenu.addentry_desc( AUTO_STYLE, true, 'a',
                         arts.auto_style ? _( "Switch style with weapon (on)" ) :
                         _( "Switch style with weapon (off)" ),
                         wrap60( _( "Automatically select a learned style for your weapon.  While enabled, selecting a style remembers it as the preference for this weapon type (or for empty hands)." ) ) );

    kmenu.selected = STYLE_OFFSET;

    if( selectable_styles.size() > 1 ) {
        std::sort( selectable_styles.begin() + 1, selectable_styles.end(),
        []( const matype_id & a, const matype_id & b ) {
            return localized_compare( a->name.translated(), b->name.translated() );
        } );
    }

    for( size_t i = 0; i < selectable_styles.size(); i++ ) {
        const martialart &style = selectable_styles[i].obj();
        const bool selected = selectable_styles[i] == arts.selected_style();
        std::string entry_text = style.name.translated();
        if( selected ) {
            kmenu.selected = i + STYLE_OFFSET;
            entry_text = colorize( entry_text, c_pink );
        }
        kmenu.addentry_desc( i + STYLE_OFFSET, true, -1, entry_text,
                             wrap60( style.description.translated() ) );
    }

    kmenu.query();
    int selection = kmenu.ret;

    if( selection >= STYLE_OFFSET &&
        static_cast<size_t>( selection - STYLE_OFFSET ) < selectable_styles.size() ) {
        return martial_style_choice{ martial_style_action::select, selectable_styles[selection - STYLE_OFFSET] };
    }
    if( selection == AUTO_STYLE ) {
        return martial_style_choice{ martial_style_action::toggle_auto, matype_id() };
    }
    if( selection == KEEP_HANDS_FREE ) {
        return martial_style_choice{ martial_style_action::toggle_hands_free, matype_id() };
    }
    return std::nullopt;
}
