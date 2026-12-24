#include "legacy_frontends/menus/newcharacter_internal.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "sim/world/world_runtime.h"

using namespace ccb::legacy_frontends::menus::newcharacter_detail;

namespace ccb::legacy_frontends::menus::newcharacter_detail
{
#if defined(TILES)
// Build a throwaway avatar that mirrors the live character's appearance (gender, body,
// mutations with their variants) and additionally wears the profession's starting outfit, so
// the preview shows the clothed result. The live creation avatar does not actually wear the
// profession gear (it is only listed as a preview inventory), so the clothing overlays have to
// come from a temporary that does. avatar is non-copyable, hence the field-by-field mirror.
//
// This must be side-effect-free with respect to the rest of the game: it is a preview, not a
// commitment. Callers bind dst to an isolated throwaway WorldRuntime (with null events, stats,
// memorial, and script port) so mutation setup, spell grants, and profession wielding cannot push
// messages, emit events, invoke Lua hooks, or mutate live world state. Any fallback draws from the
// global RNG engine are also isolated by saving and restoring rng_get_engine(). Book identification
// is suppressed via add_profession_items( false ).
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

    dst.set_gender( src.get_gender(), false );
    dst.set_body();
    dst.identity().prof = src.identity().prof;

    // Mirror the visible mutations (with variants) so trait-driven overlays match the live one.
    ccb::domains::character::clear_mutations( dst );
    for( const trait_and_var &tv : ccb::domains::character::get_mutations_variants( src ) ) {
        dst.set_mutation( tv.trait, tv.trait->variant( tv.variant ) );
    }
    ccb::domains::character::recalc_hp( dst );

    // Wear/wield the profession's starting items onto the temporary so its worn/wielded
    // overlays populate. Hobbies carry no starting outfit, so this is a no-op for them.
    // identify_books=false avoids unnecessary book-identification work on the throwaway preview.
    if( dst.identity().prof && !dst.identity().prof->is_hobby() ) {
        ccb::domains::character::add_profession_items( dst, false );
    }

}

// Produce the character paper-doll preview texture (base sprite plus mutation/worn/wielded
// overlays) via cata_tiles::render_character_preview -- the same overlay path the map uses --
// into an offscreen texture. Re-rendering is gated on a cheap appearance signature so the
// continuously-redrawing creator does not rebuild the texture every frame. Returns the cached
// texture and writes its pixel size to out_w/out_h, or nullptr (size 0) when the preview is
// disabled or nothing could be rendered.
SDL_Texture *character_preview_texture( const avatar &u, int &out_w, int &out_h )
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

    std::string sig = std::string( u.get_gender() ? "m|" : "f|" ) + ( outfit ? "o1|" : "o0|" ) +
                      std::to_string( preview_scale ) + "|" +
                      ( u.identity().prof ? u.identity().prof->ident().str() : "none" ) + "|";
    for( const std::pair<std::string, std::string> &ov : ccb::domains::character::get_overlay_ids(
             u ) ) {
        sig += ov.first;
        sig += ',';
    }

    // Gate purely on the signature, NOT on cached_tex being non-null. A render that legitimately
    // produces nothing (returns null) records its signature too, so it is not retried every frame
    // -- otherwise build_preview_avatar (RNG snapshot, mutation rebuild, item equip) would run on
    // every redraw for any character whose sprite fails to render.
    if( sig != last_sig ) {
        // Render a temporary clothed copy inside an isolated throwaway WorldRuntime rather than
        // binding u.world(), so preview mutations, spell grants, and profession wielding never
        // leak messages, events, Lua hooks, or RNG draws into the live world.
        ccb::sim::WorldRuntimeServices preview_services;
        if( u.world() != nullptr ) {
            preview_services.options = u.world()->options();
        }
        ccb::sim::WorldRuntime preview_world( preview_services );
        preview_world.transient_state().chargen_outfit_gender = outfit;
        avatar preview_av;
        preview_av.bind_world( &preview_world );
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
void draw_character_preview_cell( const avatar &u, const ImVec2 &available )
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
} // namespace ccb::legacy_frontends::menus::newcharacter_detail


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
namespace ccb::legacy_frontends::menus::newcharacter_detail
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
                std::copy( you.identity().prof->skills().begin(), you.identity().prof->skills().end(),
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
    result.name = you.identity().name;
    result.gender = remove_color_tags( char_creation::get_gender_string( you.get_gender() ) );
    result.age = ccb::domains::character::base_age( you );
    result.height = ccb::domains::character::base_height( you );
    result.blood = io::enum_to_string( you.body_state().my_blood_type ) +
                   ( you.body_state().blood_rh_factor ? "+" : "-" );
    result.start_outskirts = you.identity().start_outskirts;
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
                             cc_uistate.get_selected_profession() == you.identity().prof->ident();
                    break;
                case CHARCREATOR_BACKGROUND:
                    active = index < cc_uistate.sorted_hobbies.size() &&
                             you.identity().hobbies.count( &*cc_uistate.sorted_hobbies[index] ) != 0;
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

} // namespace ccb::legacy_frontends::menus::newcharacter_detail
#endif // __ANDROID__
