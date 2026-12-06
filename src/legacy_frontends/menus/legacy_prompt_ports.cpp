#include "legacy_frontends/menus/legacy_prompt_ports.h"

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "avatar.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "legacy_frontends/menus/crafting_gui.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/items/item_location.h"
#include "legacy_frontends/frontend_lifecycle.h"
#include "legacy_frontends/menus/legacy_prompt_helpers.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/output.h"
#include "sim/prompts/prompt_port_registry.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/type_id.h"

namespace ccb::legacy_frontends::menus
{
namespace
{

using ccb::protocol::world_coord;
namespace sp = ccb::sim::prompts;

tripoint_bub_ms to_bub( const world_coord &wc )
{
    return tripoint_bub_ms( wc.x, wc.y, wc.z );
}

tripoint_abs_ms to_abs( const world_coord &wc )
{
    return tripoint_abs_ms( wc.x, wc.y, wc.z );
}

tripoint_abs_omt to_omt( const world_coord &wc )
{
    return tripoint_abs_omt( wc.x, wc.y, wc.z );
}

template<typename PointT>
world_coord to_wc( const PointT &pt )
{
    return world_coord{ pt.x(), pt.y(), pt.z() };
}

template<typename PointT>
std::optional<world_coord> from_opt_coord( const std::optional<PointT> &pt )
{
    if( !pt.has_value() ) {
        return std::nullopt;
    }
    return to_wc( *pt );
}

std::vector<tripoint_bub_ms> to_bub_vec( const std::vector<world_coord> &pts )
{
    std::vector<tripoint_bub_ms> out;
    out.reserve( pts.size() );
    for( const world_coord &wc : pts ) {
        out.push_back( to_bub( wc ) );
    }
    return out;
}

class LegacyCombatPromptPort final : public sp::ICombatPromptPort
{
    public:
        bool confirm_combat_yn( const char *source, const std::string &msg ) override {
            return menus::confirm_yn( source, msg );
        }
        void notify_combat_popup( const char *source, const std::string &msg ) override {
            menus::notify_popup( source, msg, 0, /*headless_add_msg=*/true );
        }
        int choose_combat_menu( const char *source, const sp::PromptMenuConfig &config,
                                const std::vector<sp::PromptMenuOption> &options ) override {
            return menus::choose_menu( source, config, options );
        }
        int choose_combat_label( const char *source, const std::string &title,
                                 const std::vector<std::string> &labels,
                                 const bool allow_cancel ) override {
            return menus::choose_label( source, title, labels, {}, allow_cancel );
        }
        std::string prompt_combat_filter_text(
            const char *source, const int width, const std::string &default_val,
            const std::string &label, const std::string &identifier ) override {
            return menus::prompt_combat_filter_imgui(
                       source, width, default_val, label, identifier );
        }
        std::string prompt_slow_weapon_warning(
            const char *source, const std::string &msg ) override {
            return menus::prompt_slow_weapon_warning( source, msg );
        }
        void open_debug_mode_menu() override {
            menus::open_debug_mode_menu();
        }
        void redraw_combat_ui() override {
            ui_manager::redraw();
        }
};

class LegacyMovementPromptPort final : public sp::IMovementPromptPort
{
    public:
        bool confirm_movement_yn( const char *source, const std::string &msg ) override {
            return menus::confirm_yn( source, msg );
        }
        bool confirm_water_affect_items( const sp::WaterAffectPromptData &data ) override {
            return menus::confirm_water_affect_items( data );
        }
        bool confirm_non_hostile_melee(
            const sp::NonHostileMeleePrompt &prompt,
            const std::function<bool()> &still_distracted ) override {
            return menus::confirm_non_hostile_melee( prompt, still_distracted );
        }
        std::optional<bool> query_reprogram_manhack_menu(
            const std::string &title, const std::string &opt_label ) override {
            return menus::query_reprogram_manhack_menu( title, opt_label );
        }
        std::optional<world_coord> select_movement_point(
            const world_coord &origin, const std::vector<world_coord> &pts,
            const bool up ) override {
            return from_opt_coord(
                       menus::select_point_menu( to_bub( origin ), to_bub_vec( pts ), up ) );
        }
        bool query_vertical_move_options(
            const std::string &title,
            const std::vector<sp::VerticalPromptOptionView> &options,
            const std::function<bool()> &unchanged,
            const std::function<bool( const std::string & )> &char_confirm,
            const std::function<bool()> &resolve_unwield,
            sp::VerticalPromptDecision &out_decision ) override {
            return menus::query_vertical_move_options(
                       title, options, unchanged, char_confirm, resolve_unwield, out_decision );
        }
        std::optional<world_coord> prompt_push_direction( const std::string &msg ) override {
            return from_opt_coord( menus::prompt_push_direction( msg ) );
        }
        bool run_autopeek_prompt( const std::function<bool()> &look_around_fn ) override {
            return menus::run_autopeek_prompt( look_around_fn );
        }
        std::optional<world_coord> choose_adjacent_point(
            const std::string &message, const bool allow_vertical ) override {
            return from_opt_coord( ::choose_adjacent( message, allow_vertical ) );
        }
};

class LegacyCraftingPromptPort final : public sp::ICraftingPromptPort
{
    public:
        bool confirm_crafting_yn( const char *source, const std::string &msg ) override {
            return menus::confirm_yn( source, msg );
        }
        void notify_crafting_popup(
            const char *source, const std::string &msg, const bool pf_none ) override {
            menus::notify_popup( source, msg, pf_none ? static_cast<int>( PF_NONE ) : 0,
                                 /*headless_add_msg=*/true );
        }
        int choose_crafting_menu(
            const char *source, const sp::PromptMenuConfig &config,
            const std::vector<sp::PromptMenuOption> &options ) override {
            return menus::choose_menu( source, config, options );
        }
        std::optional<std::string> prompt_crafting_text(
            const char *source, const sp::PromptTextInputConfig &config ) override {
            return menus::prompt_text_imgui(
                       source, config.width, config.default_value, config.label,
                       config.description, config.identifier );
        }
        const recipe *select_camp_crafting_recipe(
            int &batch_size_out, Character *crafter,
            temp_crafting_inventory *inventory_override ) override {
            return select_crafter_and_crafting_recipe(
                       batch_size_out, recipe_id(), crafter, "", true, inventory_override ).second;
        }
        std::pair<Character *, const recipe *> select_crafting_recipe_by_id(
            int &batch_size_out, const std::string &goto_recipe_id,
            Character *crafter, const std::string &filterstring ) override {
            const recipe_id target = goto_recipe_id.empty()
                                     ? recipe_id()
                                     : recipe_id( goto_recipe_id );
            return select_crafter_and_crafting_recipe(
                       batch_size_out, target, crafter, filterstring );
        }
};

class LegacyItemPromptPort final : public sp::IItemPromptPort
{
    public:
        bool confirm_item_yn( const char *source, const std::string &msg ) override {
            return menus::confirm_yn( source, msg );
        }
        bool confirm_actor_item_yn(
            const Character &actor, const char *source, const std::string &msg ) override {
            const ccb::sim::WorldRuntime *rt = actor.world() != nullptr ? actor.world() :
                                               ( g != nullptr ? &g->runtime() : nullptr );
            const bool is_local_actor = rt != nullptr && rt->primary_character() == &actor;
            return !is_local_actor || menus::confirm_yn( source, msg );
        }
        bool confirm_actor_yn_or_decline(
            const Character &actor, const char *source, const std::string &msg ) override {
            const ccb::sim::WorldRuntime *rt = actor.world() != nullptr ? actor.world() :
                                               ( g != nullptr ? &g->runtime() : nullptr );
            const bool is_local_actor = rt != nullptr && rt->primary_character() == &actor;
            return is_local_actor && menus::confirm_yn( source, msg );
        }
        bool notify_item_popup(
            const char *source, const std::string &msg, const bool get_key ) override {
            return menus::notify_popup( source, msg,
                                        get_key ? static_cast<int>( PF_GET_KEY ) : 0 );
        }
        int choose_item_menu(
            const char *source, const sp::PromptMenuConfig &config,
            const std::vector<sp::PromptMenuOption> &options ) override {
            return menus::choose_menu(
                       source, config, options, nullptr, nullptr, nullptr,
                       /*redraw_before=*/false, /*validate_headless_choice=*/false );
        }
        int choose_item_label(
            const char *source, const std::string &title,
            const std::vector<std::string> &labels, const bool allow_cancel ) override {
            std::vector<sp::PromptMenuOption> options;
            options.reserve( labels.size() );
            for( std::size_t i = 0; i < labels.size(); ++i ) {
                options.emplace_back( static_cast<int>( i ), std::to_string( i ), labels[i], true );
            }
            sp::PromptMenuConfig cfg;
            cfg.title = title;
            cfg.allow_cancel = allow_cancel;
            return menus::choose_menu(
                       source, cfg, options, nullptr, nullptr, nullptr,
                       /*redraw_before=*/false, /*validate_headless_choice=*/false );
        }
        int choose_item_at_points(
            const char *source, const std::string &title,
            const std::vector<std::string> &labels,
            const std::vector<world_coord> &locations ) override {
            return menus::choose_point_menu(
                       source, title, labels, to_bub_vec( locations ), /*set_menu_text=*/true );
        }
        int choose_spellbook_spell(
            const char *source, const std::string &title,
            const std::vector<std::string> &spell_ids,
            const std::vector<sp::PromptMenuOption> &options ) override {
            return menus::choose_spellbook_spell( source, title, spell_ids, options );
        }
        void browse_item_descriptions(
            const char *menu_source, const char *desc_source, const std::string &title,
            const std::vector<std::string> &labels,
            const std::vector<std::string> &descriptions ) override {
            menus::browse_item_descriptions(
                menu_source, desc_source, title, labels, descriptions );
        }
        std::optional<int> prompt_item_int(
            const char *source, const std::string &title, const int width,
            const int default_val, const std::string &desc ) override {
            return menus::prompt_int( source, title, default_val, width, desc,
                                      /*round_headless=*/true );
        }
        std::optional<int> prompt_item_query_int(
            const char *source, const std::string &title, const bool force ) override {
            return menus::prompt_query_int( source, title, force, 0 );
        }
        std::optional<std::string> prompt_item_string(
            const char *source, const sp::PromptTextInputConfig &config ) override {
            sp::PromptTextInputConfig cfg = config;
            cfg.prefer_imgui = false;
            return menus::prompt_text( source, cfg );
        }
        std::optional<std::string> prompt_item_text(
            const char *source, const sp::PromptTextInputConfig &config ) override {
            return menus::prompt_text_imgui(
                       source, config.width, config.default_value, config.label,
                       config.description, config.identifier );
        }
        std::string prompt_yes_no_always_never(
            const char *source, const std::string &msg,
            const bool force_capital_yn ) override {
            return menus::prompt_yes_no_always_never( source, msg, force_capital_yn );
        }
        std::string prompt_friends_me_cancel(
            const char *source, const std::string &msg ) override {
            return menus::prompt_friends_me_cancel( source, msg );
        }
        std::unique_ptr<sp::IScopedBannerHandle> make_item_banner(
            const std::string &initial_msg ) override {
            return menus::make_legacy_item_banner( initial_msg );
        }
        bool is_inventory_key_bound_for_avatar( const char ch ) override {
            return menus::is_inventory_key_bound_for_avatar( ch );
        }
        int run_exosuit_interact_ui( item *const it ) override {
            return menus::run_exosuit_interact_ui( it );
        }
        void prompt_item_pick_nearby_into(
            Character &who,
            const std::function<bool( const item_location & )> &filter,
            const std::string &title,
            const int radius,
            item_location &out_selected ) override {
            out_selected = menus::prompt_item_pick_nearby( who, filter, title, radius );
        }
        void prompt_item_multiselect_nearby_into(
            Character &who,
            const std::function<bool( const item_location & )> &filter,
            const std::function<std::vector<std::pair<std::string, std::string>>(
                const std::vector<sp::SelectedItemLocationRef> & )> &make_stats,
            const std::string &column_title,
            const std::string &title,
            const std::string &hint,
            const char *const empty_hook_source,
            const std::string &empty_msg,
            const int radius,
            const std::function<void( const item_location &, int )> &emit_selected ) override {
            std::function<std::vector<std::pair<std::string, std::string>>(
                const std::vector<std::pair<item_location, int>> & )> legacy_stats;
            if( make_stats ) {
                legacy_stats = [&make_stats](
                const std::vector<std::pair<item_location, int>> &items ) {
                    std::vector<sp::SelectedItemLocationRef> refs;
                    refs.reserve( items.size() );
                    for( const std::pair<item_location, int> &entry : items ) {
                        refs.push_back( sp::SelectedItemLocationRef{ &entry.first, entry.second } );
                    }
                    return make_stats( refs );
                };
            }
            const drop_locations chosen = menus::prompt_item_multiselect_nearby(
                                              who, filter, legacy_stats, column_title, title, hint,
                                              empty_hook_source, empty_msg, radius );
            if( emit_selected ) {
                for( const auto &entry : chosen ) {
                    emit_selected( entry.first, entry.second );
                }
            }
        }
        void prompt_haul_items_into(
            Character &who,
            const world_coord &pos,
            std::vector<item_location> &current_selection,
            const std::string &title,
            const std::string &hint,
            const std::function<void( const item_location &, int )> &emit_selected ) override {
            const drop_locations chosen = menus::prompt_haul_items(
                                              who, to_bub( pos ), current_selection, title, hint );
            if( emit_selected ) {
                for( const auto &entry : chosen ) {
                    emit_selected( entry.first, entry.second );
                }
            }
        }
};

class LegacyIexaminePromptPort final : public sp::IIexaminePromptPort
{
    public:
        bool confirm_iexamine_yn( const char *source, const std::string &msg ) override {
            return menus::confirm_yn( source, msg );
        }
        void notify_iexamine_popup(
            const char *source, const std::string &msg, const bool pf_none,
            const bool warning ) override {
            menus::notify_popup( source, msg, pf_none ? static_cast<int>( PF_NONE ) : 0,
                                 /*headless_add_msg=*/true, /*headless_warning=*/warning );
        }
        int choose_iexamine_menu(
            const char *source, const sp::PromptMenuConfig &config,
            const std::vector<sp::PromptMenuOption> &options,
            int *const out_selected ) override {
            return menus::choose_menu( source, config, options, out_selected );
        }
        int choose_iexamine_label(
            const char *source, const std::string &title,
            const std::vector<std::string> &labels,
            const std::vector<std::string> &ids ) override {
            return menus::choose_label( source, title, labels, ids, /*allow_cancel=*/true );
        }
        std::optional<int> prompt_iexamine_query_int(
            const char *source, const std::string &prompt, const int default_val,
            const bool force ) override {
            return menus::prompt_query_int( source, prompt, force, default_val,
                                            /*clamp_non_negative=*/true );
        }
        std::optional<std::string> prompt_iexamine_text(
            const char *source, const sp::PromptTextInputConfig &config ) override {
            return menus::prompt_text_imgui(
                       source, config.width, config.default_value, config.label,
                       std::string(), config.identifier );
        }
        void pick_mortar_projectile_into(
            Character &you,
            const int pickup_range,
            const std::vector<std::string> &ammo_type_ids,
            item_location &out_selected ) override {
            std::vector<ammotype> ammo_types;
            ammo_types.reserve( ammo_type_ids.size() );
            for( const std::string &id : ammo_type_ids ) {
                ammo_types.emplace_back( id );
            }
            out_selected = menus::pick_mortar_projectile( you, pickup_range, ammo_types );
        }
        void run_vending_ui( Character &you, const world_coord &examp_bub ) override {
            iexamine::vending( you, to_bub( examp_bub ) );
        }
};

class LegacyDialoguePromptPort final : public sp::IDialoguePromptPort
{
    public:
        bool confirm_dialogue_yn( const char *source, const std::string &msg ) override {
            return menus::confirm_yn( source, msg );
        }
        void notify_dialogue_popup(
            const char *source, const std::string &msg, const int flags ) override {
            menus::notify_popup( source, msg, flags );
        }
        int choose_dialogue_menu(
            const char *source, const sp::PromptMenuConfig &config,
            const std::vector<sp::PromptMenuOption> &options,
            int *const out_selected, int *const out_fselected ) override {
            return menus::choose_menu( source, config, options, out_selected, out_fselected );
        }
        std::optional<std::string> prompt_dialogue_text(
            const char *source, const sp::PromptTextInputConfig &config ) override {
            return menus::prompt_text_imgui(
                       source, config.width, config.default_value, config.label,
                       config.description, config.identifier );
        }
        void show_dialogue_static_popup(
            const std::string &message, const bool on_top ) override {
            menus::show_dialogue_static_popup( message, on_top );
        }
        std::optional<world_coord> prompt_dialogue_look_around(
            const bool center_on_player, const world_coord &center,
            const bool allow_z ) override {
            return from_opt_coord(
                       menus::prompt_dialogue_look_around(
                           center_on_player, to_bub( center ), allow_z ) );
        }
        std::optional<world_coord> prompt_dialogue_target_los(
            const world_coord &origin_abs, const int range ) override {
            return from_opt_coord(
                       menus::prompt_dialogue_target_los( to_abs( origin_abs ), range ) );
        }
        std::optional<world_coord> prompt_dialogue_omt_point(
            const std::string &message, const world_coord &target_pos,
            const int distance ) override {
            return from_opt_coord(
                       menus::prompt_dialogue_omt_point(
                           message, to_omt( target_pos ), distance ) );
        }
        void show_dialogue_npc_om_path( npc &p ) override {
            menus::show_dialogue_npc_om_path( p );
        }
        bool confirm_mp_yn( const char *source, const std::string &msg ) override {
            return menus::confirm_yn( source, msg );
        }
        void notify_mp_popup( const char *source, const std::string &msg ) override {
            menus::notify_popup( source, msg );
        }
        int choose_mp_menu(
            const char *source, const sp::PromptMenuConfig &config,
            const std::vector<sp::PromptMenuOption> &options,
            int *const out_selected ) override {
            return menus::choose_menu( source, config, options, out_selected );
        }
        std::optional<std::string> prompt_mp_text(
            const char *source, const sp::PromptTextInputConfig &config ) override {
            return menus::prompt_text( source, config );
        }
        sp::MpDialoguePromptResult prompt_mp_dialogue_choice(
            const bool is_computer,
            const bool is_not_conversation,
            const std::string &remote_name,
            const std::string &speaker_name,
            const std::vector<sp::MpDialoguePromptOption> &options,
            const std::function<bool()> &is_actor_dead,
            const std::function<bool( std::size_t )> &confirm_option_risk ) override {
            return menus::run_active_mp_dialogue_prompt_ui(
                       is_computer, is_not_conversation, remote_name, speaker_name,
                       options, is_actor_dead, confirm_option_risk );
        }
        void pick_dialogue_map_item_into(
            Character &guy,
            const std::string &title,
            const world_coord &center,
            const int min_radius,
            const int max_radius,
            const bool accessible,
            const std::function<bool( const item_location & )> &filter,
            item_location &out_selected ) override {
            out_selected = menus::pick_dialogue_map_item(
                               guy, title, to_bub( center ), min_radius, max_radius,
                               accessible, filter );
        }
        void multipick_dialogue_map_items_into(
            Character &guy,
            const std::string &title,
            const world_coord &center,
            const int min_radius,
            const int max_radius,
            const bool accessible,
            const std::function<bool( const item_location & )> &filter,
            const std::function<void( const item_location &, int )> &emit_selected ) override {
            const drop_locations chosen = menus::multipick_dialogue_map_items(
                                              guy, title, to_bub( center ), min_radius,
                                              max_radius, accessible, filter );
            if( emit_selected ) {
                for( const auto &entry : chosen ) {
                    emit_selected( entry.first, entry.second );
                }
            }
        }
};

class LegacyGameplayPromptPort final : public sp::IGameplayPromptPort
{
    public:
        bool confirm_gameplay_yn( const char *source, const std::string &msg ) override {
            return menus::confirm_yn( source, msg );
        }
        int confirm_gameplay_ynq( const char *source, const std::string &msg ) override {
            return menus::confirm_ynq( source, msg );
        }
        bool notify_gameplay_popup(
            const char *source, const std::string &msg, const int flags ) override {
            return menus::notify_popup( source, msg, flags );
        }
        bool notify_gameplay_popup_getkey(
            const char *source, const std::string &msg ) override {
            return menus::notify_popup( source, msg, static_cast<int>( PF_GET_KEY ) );
        }
        bool notify_gameplay_popup_ontop(
            const char *source, const std::string &msg ) override {
            return menus::notify_popup( source, msg, static_cast<int>( PF_ON_TOP ) );
        }
        int choose_gameplay_menu(
            const char *source, const sp::PromptMenuConfig &config,
            const std::vector<sp::PromptMenuOption> &options,
            int *const out_selected, std::string *const out_ret_act ) override {
            return menus::choose_menu( source, config, options, out_selected, nullptr,
                                       out_ret_act, /*redraw_before=*/true );
        }
        int choose_gameplay_label(
            const char *source, const std::string &title,
            const std::vector<std::string> &labels, const std::vector<std::string> &ids,
            const bool allow_cancel ) override {
            return menus::choose_label( source, title, labels, ids, allow_cancel,
                                        /*set_both_title_and_text=*/true );
        }
        int choose_gameplay_point_menu(
            const char *source, const std::string &title,
            const std::vector<std::string> &labels,
            const std::vector<world_coord> &locations ) override {
            return menus::choose_point_menu( source, title, labels, to_bub_vec( locations ) );
        }
        int choose_gameplay_point_menu(
            const char *source, const sp::PromptMenuConfig &config,
            const std::vector<sp::PromptMenuOption> &options,
            const std::vector<world_coord> &locations ) override {
            return menus::choose_point_menu( source, config, options, to_bub_vec( locations ) );
        }
        std::optional<int> prompt_gameplay_int(
            const char *source, const std::string &title, const int default_val,
            const int width, const std::string &desc ) override {
            return menus::prompt_int( source, title, default_val, width, desc );
        }
        std::optional<int> prompt_gameplay_int_labeled(
            const char *source, const int width, const int default_val,
            const std::string &label, const std::string &desc ) override {
            return menus::prompt_int_labeled( source, width, default_val, label, desc );
        }
        std::optional<int> prompt_gameplay_query_int(
            const char *source, const std::string &msg, const bool show_default,
            const int default_val ) override {
            return menus::prompt_query_int( source, msg, show_default, default_val );
        }
        std::optional<std::string> prompt_gameplay_text(
            const char *source, const sp::PromptTextInputConfig &config ) override {
            return menus::prompt_text( source, config );
        }
        int prompt_gameplay_getkey( const char *source, const std::string &msg ) override {
            return menus::prompt_getkey( source, msg );
        }
        int prompt_terminal_ynq(
            const char *source, const std::string &formatted_text,
            const std::function<void( const std::string & )> &print_prompt,
            const std::function<void()> &redraw_terminal ) override {
            return menus::prompt_terminal_ynq(
                       source, formatted_text, print_prompt, redraw_terminal );
        }
        bool wait_terminal_any_key(
            const char *source, const std::string &msg,
            const std::function<void()> &redraw_terminal ) override {
            return menus::wait_terminal_any_key( source, msg, redraw_terminal );
        }
        std::optional<world_coord> prompt_gameplay_omt_point(
            const std::string &message, const int z_level ) override {
            return from_opt_coord( menus::prompt_gameplay_omt_point( message, z_level ) );
        }
        void wait_gameplay_any_key() override {
            menus::wait_any_key();
        }
        std::string prompt_cancel_activity_or_ignore(
            const std::string &text, const std::string &stop_phrase ) override {
            return menus::prompt_cancel_activity_or_ignore( text, stop_phrase );
        }
        void prompt_portal_storm_ack( const std::string &text ) override {
            menus::prompt_portal_storm_ack( text );
        }
        void with_gameplay_static_popup(
            const std::string &msg, const std::function<void()> &fn,
            const bool on_top, const bool wait_msg ) override {
            menus::with_gameplay_static_popup( msg, fn, on_top, wait_msg );
        }
        void show_gameplay_wait_spinner( const std::string &msg ) override {
            menus::show_gameplay_wait_spinner( msg );
        }
        void show_gameplay_scrollable_text(
            const std::string &title, const std::string &text ) override {
            menus::show_gameplay_scrollable_text( title, text );
        }
        void copy_text_to_clipboard( const std::string &text ) override {
            menus::copy_text_to_clipboard( text );
        }
        void redraw_gameplay_ui() override {
            ui_manager::redraw();
        }
        void redraw_invalidated_gameplay_ui() override {
            ui_manager::redraw_invalidated();
        }
        int gameplay_ui_stack_depth() override {
            return static_cast<int>( ui_adaptor::ui_stack_size() );
        }
        void show_messages_dialog_view(
            const std::vector<sp::GameplayMessageView> &history_newest_first,
            const std::vector<std::pair<int, const char *>> &msg_types,
            const bool log_from_top ) override {
            std::vector<gameplay_message_entry> entries;
            entries.reserve( history_newest_first.size() );
            for( const sp::GameplayMessageView &src : history_newest_first ) {
                gameplay_message_entry dst;
                dst.text_with_count = src.text_with_count;
                dst.elapsed_clipped = src.elapsed_clipped;
                nc_color col = nc_color::from_color_pair_index( src.color_pair_index );
                if( src.is_bold ) {
                    col = col.bold();
                }
                if( src.is_blink ) {
                    col = col.blink();
                }
                dst.color = col;
                dst.type = src.type;
                dst.is_recent = src.is_recent;
                dst.in_cooldown = src.in_cooldown;
                entries.push_back( std::move( dst ) );
            }
            menus::show_messages_dialog_ui( entries, msg_types, log_from_top );
        }
        std::unique_ptr<sp::IScopedStatusPopupHandle> make_status_popup() override {
            return menus::make_legacy_status_popup();
        }
        std::unique_ptr<sp::IScopedUiGuardHandle> make_deathcam_popup(
            const std::string &msg ) override {
            return menus::make_legacy_deathcam_popup( msg );
        }
        std::unique_ptr<sp::IScopedUiGuardHandle> make_world_gen_wait(
            const std::string &msg ) override {
            return menus::make_legacy_world_gen_wait( msg );
        }
};

LegacyCombatPromptPort combat_port_instance;
LegacyMovementPromptPort movement_port_instance;
LegacyCraftingPromptPort crafting_port_instance;
LegacyItemPromptPort item_port_instance;
LegacyIexaminePromptPort iexamine_port_instance;
LegacyDialoguePromptPort dialogue_port_instance;
LegacyGameplayPromptPort gameplay_port_instance;

} // namespace

void register_legacy_prompt_ports() noexcept
{
    sp::register_combat_prompt_port( &combat_port_instance );
    sp::register_movement_prompt_port( &movement_port_instance );
    sp::register_crafting_prompt_port( &crafting_port_instance );
    sp::register_item_prompt_port( &item_port_instance );
    sp::register_iexamine_prompt_port( &iexamine_port_instance );
    sp::register_dialogue_prompt_port( &dialogue_port_instance );
    sp::register_gameplay_prompt_port( &gameplay_port_instance );
    register_legacy_prompt_ports_ext();
    register_legacy_prompt_ports_inv_veh();
    register_legacy_prompt_ports_session();
    register_legacy_viewport_presentation();
}

void unregister_legacy_prompt_ports() noexcept
{
    unregister_legacy_viewport_presentation();
    sp::reset_all_prompt_ports();
}

} // namespace ccb::legacy_frontends::menus
