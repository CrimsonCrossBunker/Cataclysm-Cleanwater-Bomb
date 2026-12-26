#include <sstream>

#include "legacy_frontends/menus/newcharacter_internal.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/systems/cata_scope_helpers.h"
#include "sim/world/world_runtime.h"

using namespace ccb::legacy_frontends::menus::newcharacter_detail;

namespace ccb::legacy_frontends::menus::newcharacter_detail
{
namespace
{
bool is_trait_locked_by_hobbies( const avatar &u, const trait_id &tid )
{
    for( const profession *hobby : u.identity().hobbies ) {
        if( hobby != nullptr && hobby->is_locked_trait( tid ) ) {
            return true;
        }
    }
    return false;
}

void apply_preview_trait( std::map<trait_id, std::string> &traits_map,
                          const trait_id &tr, const std::string_view explicit_variant )
{
    if( tr.is_null() || !tr.is_valid() ) {
        return;
    }
    std::string inherited_variant;
    for( auto it = traits_map.begin(); it != traits_map.end(); ) {
        if( it->first != tr &&
            ( are_conflicting_traits( tr, it->first ) || are_conflicting_traits( it->first, tr ) ) ) {
            if( inherited_variant.empty() && !it->second.empty() ) {
                inherited_variant = it->second;
            }
            it = traits_map.erase( it );
        } else {
            ++it;
        }
    }
    const auto existing_it = traits_map.find( tr );
    std::string chosen_variant;
    if( !explicit_variant.empty() &&
        tr->variants.find( std::string( explicit_variant ) ) != tr->variants.end() ) {
        chosen_variant = std::string( explicit_variant );
    } else if( existing_it != traits_map.end() &&
               ( existing_it->second.empty() ||
                 tr->variants.find( existing_it->second ) != tr->variants.end() ) ) {
        chosen_variant = existing_it->second;
    } else if( !inherited_variant.empty() &&
               tr->variants.find( inherited_variant ) != tr->variants.end() ) {
        chosen_variant = inherited_variant;
    } else if( !tr->variants.empty() ) {
        chosen_variant = tr->variants.begin()->first;
    }
    traits_map[tr] = std::move( chosen_variant );
}

void apply_locked_traits( std::map<trait_id, std::string> &traits_map,
                          const std::vector<trait_and_var> &locked )
{
    for( const trait_and_var &tv : locked ) {
        apply_preview_trait( traits_map, tv.trait, tv.variant );
    }
}

void erase_unlocked_prof_traits( std::map<trait_id, std::string> &traits_map,
                                 const avatar &u, const profession_id &old_prof,
                                 const scenario *locked_scen )
{
    if( old_prof.is_null() || !old_prof.is_valid() ) {
        return;
    }
    for( const trait_and_var &old : old_prof->get_locked_traits() ) {
        const bool keep_for_scen = locked_scen != nullptr && locked_scen->is_locked_trait( old.trait );
        if( !keep_for_scen && !is_trait_locked_by_hobbies( u, old.trait ) ) {
            traits_map.erase( old.trait );
        }
    }
}

void apply_hovered_tab_preview( const avatar &u, const character_creator_uistate &state,
                                character_preview_state &spec,
                                std::map<trait_id, std::string> &traits_map )
{
    switch( state.selected_tab ) {
        case CHARCREATOR_SCENARIO: {
            if( state.selected_scenario_index < 0 ||
                state.selected_scenario_index >= static_cast<int>( state.sorted_scenarios.size() ) ) {
                break;
            }
            const scenario *hovered = state.sorted_scenarios[state.selected_scenario_index];
            if( hovered == nullptr || hovered == get_scenario() ) {
                break;
            }
            for( const trait_id &tid : hovered->get_locked_traits() ) {
                apply_preview_trait( traits_map, tid, std::string_view() );
            }
            const std::vector<profession_id> permitted = hovered->permitted_professions();
            if( !permitted.empty() &&
                std::find( permitted.begin(), permitted.end(), spec.prof ) == permitted.end() ) {
                erase_unlocked_prof_traits( traits_map, u, spec.prof, hovered );
                spec.prof = permitted.front();
                apply_locked_traits( traits_map, spec.prof->get_locked_traits() );
            }
            break;
        }
        case CHARCREATOR_PROFESSION: {
            if( state.selected_profession_index < 0 ||
                state.selected_profession_index >= static_cast<int>( state.sorted_professions.size() ) ) {
                break;
            }
            const profession_id hovered = state.sorted_professions[state.selected_profession_index];
            if( hovered.is_null() || !hovered.is_valid() || hovered == spec.prof ) {
                break;
            }
            erase_unlocked_prof_traits( traits_map, u, spec.prof, get_scenario() );
            spec.prof = hovered;
            apply_locked_traits( traits_map, hovered->get_locked_traits() );
            break;
        }
        case CHARCREATOR_BACKGROUND: {
            if( state.selected_hobby_index < 0 ||
                state.selected_hobby_index >= static_cast<int>( state.sorted_hobbies.size() ) ) {
                break;
            }
            const profession_id hovered = state.sorted_hobbies[state.selected_hobby_index];
            if( !hovered.is_null() && hovered.is_valid() &&
                u.identity().hobbies.count( &hovered.obj() ) == 0 ) {
                apply_locked_traits( traits_map, hovered->get_locked_traits() );
            }
            break;
        }
        case CHARCREATOR_TRAITS: {
            if( state.selected_trait_index < 0 ||
                state.selected_trait_index >= static_cast<int>( state.sorted_traits.size() ) ) {
                break;
            }
            const trait_id hovered = state.sorted_traits[state.selected_trait_index];
            if( !hovered.is_null() && hovered.is_valid() && traits_map.count( hovered ) == 0 ) {
                apply_preview_trait( traits_map, hovered, std::string_view() );
            }
            break;
        }
        default:
            break;
    }
}
} // namespace

character_preview_state resolve_character_preview_state(
    const avatar &u, const character_creator_uistate &state, const bool outfit_gender )
{
    character_preview_state spec;
    spec.male = u.get_gender();
    spec.outfit_gender = outfit_gender;
    spec.prof = u.identity().prof ? u.identity().prof->ident() : profession_id::NULL_ID();

    std::map<trait_id, std::string> traits_map;
    for( const trait_and_var &tv : ccb::domains::character::get_mutations_variants( u ) ) {
        traits_map[tv.trait] = tv.variant;
    }

    if( state.preview_variant_override.has_value() ) {
        apply_preview_trait( traits_map, state.preview_variant_override->trait,
                             state.preview_variant_override->variant_id );
    } else {
        apply_hovered_tab_preview( u, state, spec, traits_map );
    }

    spec.mutations.reserve( traits_map.size() );
    for( const auto &entry : traits_map ) {
        spec.mutations.emplace_back( entry.first, entry.second );
    }
    std::sort( spec.mutations.begin(), spec.mutations.end(),
    []( const auto & a, const auto & b ) {
        return a.first.str() < b.first.str() ||
               ( a.first.str() == b.first.str() && a.second < b.second );
    } );
    return spec;
}

std::string character_preview_signature(
    const character_preview_state &spec, const int scale, const std::string_view tileset )
{
    std::string sig;
    sig.reserve( 96 + spec.mutations.size() * 24 );
    sig += spec.male ? "m|" : "f|";
    sig += spec.outfit_gender ? "o1|" : "o0|";
    sig += std::to_string( scale );
    sig += '|';
    sig.append( tileset );
    sig += '|';
    sig += ( !spec.prof.is_null() ? spec.prof.str() : "none" );
    sig += '|';
    for( const auto &mut : spec.mutations ) {
        sig += mut.first.str();
        sig += ':';
        sig += mut.second;
        sig += ',';
    }
    return sig;
}

// Build a throwaway avatar from a resolved preview spec and wear the profession's starting outfit.
// Callers bind dst to an isolated throwaway WorldRuntime so mutation setup, spell grants, and
// profession wielding cannot push messages, emit events, invoke Lua hooks, or mutate live world
// state. Any fallback draws from the global RNG engine are isolated by saving and restoring
// rng_get_engine(). Book identification is suppressed via add_profession_items( false ).
void populate_preview_avatar( const character_preview_state &spec, avatar &dst )
{
    std::ostringstream saved_rng;
    saved_rng << rng_get_engine();
    const std::string saved_rng_state = saved_rng.str();
    on_out_of_scope restore_rng( [saved_rng_state]() {
        std::istringstream input( saved_rng_state );
        input >> rng_get_engine();
    } );

    dst.set_gender( spec.male, false );
    dst.set_body();
    dst.identity().prof = ( !spec.prof.is_null() && spec.prof.is_valid() ) ?
                          &spec.prof.obj() : profession::generic();
    if( dst.world() != nullptr ) {
        dst.world()->transient_state().chargen_outfit_gender = spec.outfit_gender;
    }

    ccb::domains::character::clear_mutations( dst );
    for( const auto &entry : spec.mutations ) {
        if( entry.first.is_null() || !entry.first.is_valid() ) {
            continue;
        }
        const auto var_it = entry.second.empty() ?
                            entry.first->variants.end() :
                            entry.first->variants.find( entry.second );
        const mutation_variant *var = var_it != entry.first->variants.end() ?
                                      &var_it->second : nullptr;
        dst.set_mutation( entry.first, var );
    }
    ccb::domains::character::recalc_hp( dst );

    if( dst.identity().prof && !dst.identity().prof->is_hobby() ) {
        ccb::domains::character::add_profession_items( dst, false );
    }
}

void sync_outfit_from_world( const avatar &u )
{
    if( u.world() != nullptr ) {
        outfit = u.world()->transient_state().chargen_outfit_gender;
    }
}

void set_chargen_outfit_gender( avatar &u, const bool male )
{
    outfit = male;
    if( u.world() != nullptr ) {
        u.world()->transient_state().chargen_outfit_gender = male;
    }
}

#if defined(TILES)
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

    character_preview_cache &cache = cc_uistate.preview_cache;
    const uint64_t renderer_generation = renderer_resource_generation();
    if( cache.last_renderer_generation != renderer_generation ) {
        cache.reset();
        cache.last_renderer_generation = renderer_generation;
    }

    const character_preview_state spec = resolve_character_preview_state( u, cc_uistate, outfit );
    const std::string sig = character_preview_signature(
                                spec, preview_scale, get_option<std::string>( "TILES" ) );

    // Gate purely on the signature, NOT on cached_tex being non-null. A render that legitimately
    // produces nothing (returns null) records its signature too, so it is not retried every frame.
    if( sig != cache.last_sig ) {
        ccb::sim::WorldRuntimeServices preview_services;
        if( u.world() != nullptr ) {
            preview_services.options = u.world()->options();
        }
        ccb::sim::WorldRuntime preview_world( preview_services );
        avatar preview_av;
        preview_av.bind_world( &preview_world );
        populate_preview_avatar( spec, preview_av );
        cache.cached_tex = tilecontext->render_character_preview(
                               preview_av, preview_scale, cache.cached_w, cache.cached_h );
        cache.last_sig = sig;
    }

    out_w = cache.cached_w;
    out_h = cache.cached_h;
    return cache.cached_tex;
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
