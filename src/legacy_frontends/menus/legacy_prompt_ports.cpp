#include "legacy_frontends/menus/legacy_prompt_ports.h"

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "action.h"
#include "color.h"
#include "coordinates.h"
#include "item_location.h"
#include "legacy_frontends/menus/combat_prompts.h"
#include "legacy_frontends/menus/crafting_prompts.h"
#include "legacy_frontends/menus/dialogue_prompts.h"
#include "legacy_frontends/menus/gameplay_prompts.h"
#include "legacy_frontends/menus/iexamine_prompts.h"
#include "legacy_frontends/menus/item_prompts.h"
#include "legacy_frontends/menus/movement_prompts.h"
#include "legacy_frontends/menus/mp_prompts.h"
#include "sim/prompts/prompt_port_registry.h"
#include "type_id.h"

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

template<typename TargetOpt, typename Fn>
std::vector<TargetOpt> map_options(
    const std::vector<sp::PromptMenuOption> &src, Fn &&convert )
{
    std::vector<TargetOpt> out;
    out.reserve( src.size() );
    for( const sp::PromptMenuOption &opt : src ) {
        out.push_back( convert( opt ) );
    }
    return out;
}

class LegacyCombatPromptPort final : public sp::ICombatPromptPort
{
    public:
        bool confirm_combat_yn( const char *source, const std::string &msg ) override {
            return menus::confirm_combat_yn( source, msg );
        }
        void notify_combat_popup( const char *source, const std::string &msg ) override {
            menus::notify_combat_popup( source, msg );
        }
        int choose_combat_menu( const char *source, const sp::PromptMenuConfig &config,
                                const std::vector<sp::PromptMenuOption> &options ) override {
            combat_menu_config cfg;
            cfg.title = config.title;
            cfg.text = config.text;
            cfg.allow_cancel = config.allow_cancel;
            cfg.initial_selected = config.initial_selected;
            const std::vector<combat_menu_option> legacy_opts =
            map_options<combat_menu_option>( options, []( const sp::PromptMenuOption & opt ) {
                combat_menu_option dst;
                dst.retval = opt.retval;
                dst.id = opt.id;
                dst.label = opt.label;
                dst.enabled = opt.enabled;
                dst.hotkey = opt.hotkey;
                dst.is_header = opt.is_header;
                dst.highlight_green = opt.highlight_green;
                dst.action_hotkey = opt.action_hotkey;
                return dst;
            } );
            return menus::choose_combat_menu( source, cfg, legacy_opts );
        }
        int choose_combat_label( const char *source, const std::string &title,
                                 const std::vector<std::string> &labels,
                                 const bool allow_cancel ) override {
            return menus::choose_combat_label( source, title, labels, allow_cancel );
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
            menus::redraw_combat_ui();
        }
};

class LegacyMovementPromptPort final : public sp::IMovementPromptPort
{
    public:
        bool confirm_movement_yn( const char *source, const std::string &msg ) override {
            return menus::confirm_movement_yn( source, msg );
        }
        bool confirm_water_affect_items( const sp::WaterAffectPromptData &data ) override {
            water_affect_prompt_data legacy_data;
            legacy_data.dissolved = data.dissolved;
            legacy_data.destroyed = data.destroyed;
            legacy_data.wet = data.wet;
            return menus::confirm_water_affect_items( legacy_data );
        }
        bool confirm_non_hostile_melee(
            const sp::NonHostileMeleePrompt &prompt,
            const std::function<bool()> &still_distracted ) override {
            non_hostile_melee_prompt legacy_prompt;
            legacy_prompt.critter_name = prompt.critter_name;
            return menus::confirm_non_hostile_melee( legacy_prompt, still_distracted );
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
            std::vector<vertical_prompt_option_view> legacy_opts;
            legacy_opts.reserve( options.size() );
            for( const sp::VerticalPromptOptionView &opt : options ) {
                vertical_prompt_option_view dst;
                dst.label = opt.label;
                dst.confirmation = opt.confirmation;
                dst.enabled = opt.enabled;
                dst.one_way = opt.one_way;
                dst.unwield = opt.unwield;
                dst.blocker = opt.blocker;
                dst.danger = opt.danger;
                dst.detach_vine = opt.detach_vine;
                dst.drag = opt.drag;
                legacy_opts.push_back( std::move( dst ) );
            }
            vertical_prompt_decision legacy_decision;
            if( !menus::query_vertical_move_options(
                    title, legacy_opts, unchanged, char_confirm, resolve_unwield,
                    legacy_decision ) ) {
                return false;
            }
            out_decision.selected_index = legacy_decision.selected_index;
            out_decision.allow_one_way = legacy_decision.allow_one_way;
            out_decision.allow_blocker = legacy_decision.allow_blocker;
            out_decision.allow_danger = legacy_decision.allow_danger;
            out_decision.detach_vine = legacy_decision.detach_vine;
            out_decision.drag_direction = from_opt_coord( legacy_decision.drag_direction );
            return true;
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
            return menus::confirm_crafting_yn( source, msg );
        }
        void notify_crafting_popup(
            const char *source, const std::string &msg, const bool pf_none ) override {
            menus::notify_crafting_popup( source, msg, pf_none );
        }
        int choose_crafting_menu(
            const char *source, const sp::PromptMenuConfig &config,
            const std::vector<sp::PromptMenuOption> &options ) override {
            crafting_menu_config cfg;
            cfg.title = config.title;
            cfg.text = config.text;
            cfg.allow_cancel = config.allow_cancel;
            cfg.desc_enabled = config.desc_enabled;
            cfg.initial_selected = config.initial_selected;
            const std::vector<crafting_menu_option> legacy_opts =
            map_options<crafting_menu_option>( options, []( const sp::PromptMenuOption & opt ) {
                crafting_menu_option dst;
                dst.retval = opt.retval;
                dst.id = opt.id;
                dst.label = opt.label;
                dst.enabled = opt.enabled;
                dst.hotkey = opt.hotkey;
                dst.desc = opt.desc;
                dst.col2 = opt.col2;
                dst.color = opt.accent == sp::EntryAccentColor::magenta
                            ? crafting_entry_color::magenta
                            : crafting_entry_color::none;
                dst.action_hotkey = opt.action_hotkey;
                dst.use_empty_input_event = opt.use_empty_input_event;
                return dst;
            } );
            return menus::choose_crafting_menu( source, cfg, legacy_opts );
        }
        std::optional<std::string> prompt_crafting_text(
            const char *source, const sp::PromptTextInputConfig &config ) override {
            return menus::prompt_crafting_text_imgui(
                       source, config.width, config.default_value, config.label,
                       config.description, config.identifier );
        }
        const recipe *select_camp_crafting_recipe(
            int &batch_size_out, Character *crafter,
            temp_crafting_inventory *inventory_override ) override {
            return menus::select_camp_crafting_recipe(
                       batch_size_out, crafter, inventory_override );
        }
        std::pair<Character *, const recipe *> select_crafting_recipe_by_id(
            int &batch_size_out, const std::string &goto_recipe_id,
            Character *crafter, const std::string &filterstring ) override {
            const recipe_id target = goto_recipe_id.empty()
                                     ? recipe_id()
                                     : recipe_id( goto_recipe_id );
            return menus::select_crafting_recipe(
                       batch_size_out, target, crafter, filterstring );
        }
};

class LegacyItemBannerHandle final : public sp::IScopedBannerHandle
{
    public:
        explicit LegacyItemBannerHandle( const std::string &initial_msg ) :
            banner_( initial_msg ) {}

        void set_message( const std::string &msg ) override {
            banner_.set_message( msg );
        }

    private:
        scoped_item_banner banner_;
};

class LegacyItemPromptPort final : public sp::IItemPromptPort
{
    public:
        bool confirm_item_yn( const char *source, const std::string &msg ) override {
            return menus::confirm_item_yn( source, msg );
        }
        bool confirm_actor_item_yn(
            const Character &actor, const char *source, const std::string &msg ) override {
            return menus::confirm_actor_item_yn( actor, source, msg );
        }
        bool confirm_actor_yn_or_decline(
            const Character &actor, const char *source, const std::string &msg ) override {
            return menus::confirm_actor_yn_or_decline( actor, source, msg );
        }
        bool notify_item_popup(
            const char *source, const std::string &msg, const bool get_key ) override {
            return menus::notify_item_popup_or_headless( source, msg, get_key );
        }
        int choose_item_menu(
            const char *source, const sp::PromptMenuConfig &config,
            const std::vector<sp::PromptMenuOption> &options ) override {
            item_menu_config cfg;
            cfg.title = config.title;
            cfg.desc = config.text;
            cfg.allow_cancel = config.allow_cancel;
            cfg.desc_enabled = config.desc_enabled;
            cfg.allow_disabled = config.allow_disabled;
            cfg.hilight_disabled = config.hilight_disabled;
            cfg.initial_selected = config.initial_selected;
            const std::vector<item_menu_option> legacy_opts =
            map_options<item_menu_option>( options, []( const sp::PromptMenuOption & opt ) {
                item_menu_option dst;
                dst.retval = opt.retval;
                dst.id = opt.id;
                dst.label = opt.label;
                dst.enabled = opt.enabled;
                dst.hotkey = opt.hotkey;
                dst.desc = opt.desc;
                dst.ctxt = opt.ctxt;
                dst.col2 = opt.col2;
                return dst;
            } );
            return menus::choose_item_menu( source, cfg, legacy_opts );
        }
        int choose_item_label(
            const char *source, const std::string &title,
            const std::vector<std::string> &labels, const bool allow_cancel ) override {
            return menus::choose_item_label( source, title, labels, allow_cancel );
        }
        int choose_item_at_points(
            const char *source, const std::string &title,
            const std::vector<std::string> &labels,
            const std::vector<world_coord> &locations ) override {
            return menus::choose_item_at_points(
                       source, title, labels, to_bub_vec( locations ) );
        }
        int choose_spellbook_spell(
            const char *source, const std::string &title,
            const std::vector<std::string> &spell_ids,
            const std::vector<sp::PromptMenuOption> &options ) override {
            const std::vector<item_menu_option> legacy_opts =
            map_options<item_menu_option>( options, []( const sp::PromptMenuOption & opt ) {
                item_menu_option dst;
                dst.retval = opt.retval;
                dst.id = opt.id;
                dst.label = opt.label;
                dst.enabled = opt.enabled;
                dst.hotkey = opt.hotkey;
                dst.desc = opt.desc;
                dst.ctxt = opt.ctxt;
                dst.col2 = opt.col2;
                return dst;
            } );
            return menus::choose_spellbook_spell( source, title, spell_ids, legacy_opts );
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
            return menus::prompt_item_int( source, title, width, default_val, desc );
        }
        std::optional<int> prompt_item_query_int(
            const char *source, const std::string &title, const bool force ) override {
            return menus::prompt_item_query_int( source, title, force );
        }
        std::optional<std::string> prompt_item_string(
            const char *source, const sp::PromptTextInputConfig &config ) override {
            return menus::prompt_item_string(
                       source, config.title, config.default_value, config.max_length,
                       config.description, config.identifier, config.only_digits );
        }
        std::optional<std::string> prompt_item_text(
            const char *source, const sp::PromptTextInputConfig &config ) override {
            return menus::prompt_item_text_imgui(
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
            return std::make_unique<LegacyItemBannerHandle>( initial_msg );
        }
        std::string format_item_stat_ratio(
            const int cur_value, const int max_value,
            const std::function<std::string( int )> &disp_func ) override {
            return menus::format_item_stat_ratio( cur_value, max_value, disp_func );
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
            return menus::confirm_iexamine_yn( source, msg );
        }
        void notify_iexamine_popup(
            const char *source, const std::string &msg, const bool pf_none,
            const bool warning ) override {
            menus::notify_iexamine_popup( source, msg, pf_none, warning );
        }
        int choose_iexamine_menu(
            const char *source, const sp::PromptMenuConfig &config,
            const std::vector<sp::PromptMenuOption> &options,
            int *const out_selected ) override {
            iexamine_menu_config cfg;
            cfg.title = config.title;
            cfg.text = config.text;
            cfg.allow_cancel = config.allow_cancel;
            cfg.desc_enabled = config.desc_enabled;
            cfg.initial_selected = config.initial_selected;
            cfg.points = to_bub_vec( config.points );
            const std::vector<iexamine_menu_option> legacy_opts =
            map_options<iexamine_menu_option>( options, []( const sp::PromptMenuOption & opt ) {
                iexamine_menu_option dst;
                dst.retval = opt.retval;
                dst.id = opt.id;
                dst.label = opt.label;
                dst.enabled = opt.enabled;
                dst.hotkey = opt.hotkey;
                dst.desc = opt.desc;
                dst.col2 = opt.col2;
                dst.use_empty_input_event = opt.use_empty_input_event;
                return dst;
            } );
            return menus::choose_iexamine_menu( source, cfg, legacy_opts, out_selected );
        }
        int choose_iexamine_label(
            const char *source, const std::string &title,
            const std::vector<std::string> &labels,
            const std::vector<std::string> &ids ) override {
            return menus::choose_iexamine_label( source, title, labels, ids );
        }
        std::optional<int> prompt_iexamine_query_int(
            const char *source, const std::string &prompt, const int default_val,
            const bool force ) override {
            return menus::prompt_iexamine_query_int( source, prompt, default_val, force );
        }
        std::optional<std::string> prompt_iexamine_text(
            const char *source, const sp::PromptTextInputConfig &config ) override {
            return menus::prompt_iexamine_text_imgui(
                       source, config.width, config.default_value, config.label,
                       config.identifier );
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
};

class LegacyDialoguePromptPort final : public sp::IDialoguePromptPort
{
    public:
        bool confirm_dialogue_yn( const char *source, const std::string &msg ) override {
            return menus::confirm_dialogue_yn( source, msg );
        }
        void notify_dialogue_popup(
            const char *source, const std::string &msg, const int flags ) override {
            menus::notify_dialogue_popup( source, msg, flags );
        }
        int choose_dialogue_menu(
            const char *source, const sp::PromptMenuConfig &config,
            const std::vector<sp::PromptMenuOption> &options,
            int *const out_selected, int *const out_fselected ) override {
            dialogue_menu_config cfg;
            cfg.title = config.title;
            cfg.text = config.text;
            cfg.footer_text = config.footer_text;
            cfg.allow_cancel = config.allow_cancel;
            cfg.allow_anykey = config.allow_anykey;
            cfg.desc_enabled = config.desc_enabled;
            cfg.hilight_disabled = config.hilight_disabled;
            cfg.initial_selected = config.initial_selected;
            cfg.points = to_bub_vec( config.points );
            const std::vector<dialogue_menu_option> legacy_opts =
            map_options<dialogue_menu_option>( options, []( const sp::PromptMenuOption & opt ) {
                dialogue_menu_option dst;
                dst.retval = opt.retval;
                dst.id = opt.id;
                dst.label = opt.label;
                dst.enabled = opt.enabled;
                dst.hotkey = opt.hotkey;
                dst.desc = opt.desc;
                dst.col2 = opt.col2;
                return dst;
            } );
            return menus::choose_dialogue_menu(
                       source, cfg, legacy_opts, out_selected, out_fselected );
        }
        std::optional<std::string> prompt_dialogue_text(
            const char *source, const sp::PromptTextInputConfig &config ) override {
            return menus::prompt_dialogue_text_imgui(
                       source, config.width, config.default_value, config.label,
                       config.description, config.identifier, config.draw_border );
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
            return menus::confirm_mp_yn( source, msg );
        }
        void notify_mp_popup( const char *source, const std::string &msg ) override {
            menus::notify_mp_popup( source, msg );
        }
        int choose_mp_menu(
            const char *source, const sp::PromptMenuConfig &config,
            const std::vector<sp::PromptMenuOption> &options,
            int *const out_selected ) override {
            mp_menu_config cfg;
            cfg.title = config.title;
            cfg.text = config.text;
            cfg.allow_cancel = config.allow_cancel;
            cfg.desc_enabled = config.desc_enabled;
            cfg.initial_selected = config.initial_selected;
            const std::vector<mp_menu_option> legacy_opts =
            map_options<mp_menu_option>( options, []( const sp::PromptMenuOption & opt ) {
                mp_menu_option dst;
                dst.retval = opt.retval;
                dst.id = opt.id;
                dst.label = opt.label;
                dst.enabled = opt.enabled;
                dst.hotkey = opt.hotkey;
                dst.desc = opt.desc;
                return dst;
            } );
            return menus::choose_mp_menu( source, cfg, legacy_opts, out_selected );
        }
        std::optional<std::string> prompt_mp_text(
            const char *source, const sp::PromptTextInputConfig &config ) override {
            if( config.prefer_imgui ) {
                return menus::prompt_mp_text_imgui(
                           source, config.width, config.title,
                           config.default_value, config.description );
            }
            mp_text_input_config cfg;
            cfg.title = config.title;
            cfg.description = config.description;
            cfg.text = config.default_value;
            cfg.width = config.width;
            cfg.max_length = config.max_length;
            cfg.only_digits = config.only_digits;
            return menus::prompt_mp_text( source, cfg );
        }
        sp::MpDialoguePromptResult run_mp_dialogue_prompt_ui(
            const sp::DialogueSessionId session_id, const std::string &speaker_name,
            const std::vector<sp::MpDialoguePromptOption> &options,
            const std::function<bool()> &is_actor_dead,
            const std::function<bool( std::size_t )> &confirm_option_risk ) override {
            const std::shared_ptr<dialogue_window> &d_win =
                lookup_legacy_dialogue_window( session_id );
            if( !d_win ) {
                sp::MpDialoguePromptResult cancelled;
                cancelled.cancelled = true;
                return cancelled;
            }
            std::vector<mp_dialogue_prompt_option> legacy_opts;
            legacy_opts.reserve( options.size() );
            for( const sp::MpDialoguePromptOption &opt : options ) {
                mp_dialogue_prompt_option dst;
                dst.text = opt.text;
                dst.color = opt.color;
                dst.selectable = opt.selectable;
                dst.quit_candidate = opt.quit_candidate;
                legacy_opts.push_back( std::move( dst ) );
            }
            const mp_dialogue_prompt_result res = menus::run_mp_dialogue_prompt_ui(
                    *d_win, speaker_name, legacy_opts, is_actor_dead, confirm_option_risk );
            sp::MpDialoguePromptResult out;
            out.cancelled = res.cancelled;
            out.selected_index = res.selected_index;
            out.special_action = res.special_action;
            return out;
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

class LegacyStatusPopupHandle final : public sp::IScopedStatusPopupHandle
{
    public:
        void update( const std::string &msg, const bool pump_events ) override {
            popup_.update( msg, pump_events );
        }

    private:
        scoped_gameplay_status_popup popup_;
};

template<typename GuardT>
class LegacyUiGuardHandle final : public sp::IScopedUiGuardHandle
{
    public:
        explicit LegacyUiGuardHandle( const std::string &msg ) :
            guard_( msg ) {}

    private:
        GuardT guard_;
};

gameplay_menu_config to_gameplay_config( const sp::PromptMenuConfig &config )
{
    gameplay_menu_config cfg;
    cfg.title = config.title;
    cfg.text = config.text;
    cfg.input_category = config.input_category;
    cfg.allow_cancel = config.allow_cancel;
    cfg.allow_anykey = config.allow_anykey;
    cfg.desc_enabled = config.desc_enabled;
    cfg.hilight_disabled = config.hilight_disabled;
    cfg.initial_selected = config.initial_selected;
    return cfg;
}

std::vector<gameplay_menu_option> to_gameplay_options(
    const std::vector<sp::PromptMenuOption> &options )
{
    return map_options<gameplay_menu_option>( options, []( const sp::PromptMenuOption & opt ) {
        gameplay_menu_option dst;
        dst.retval = opt.retval;
        dst.id = opt.id;
        dst.label = opt.label;
        dst.enabled = opt.enabled;
        dst.hotkey = opt.hotkey;
        dst.desc = opt.desc;
        dst.col2 = opt.col2;
        dst.use_empty_input_event = opt.use_empty_input_event;
        dst.header_yellow = opt.header_yellow;
        dst.binding = opt.binding;
        return dst;
    } );
}

class LegacyGameplayPromptPort final : public sp::IGameplayPromptPort
{
    public:
        bool confirm_gameplay_yn( const char *source, const std::string &msg ) override {
            return menus::confirm_gameplay_yn( source, msg );
        }
        int confirm_gameplay_ynq( const char *source, const std::string &msg ) override {
            return menus::confirm_gameplay_ynq( source, msg );
        }
        bool notify_gameplay_popup(
            const char *source, const std::string &msg, const int flags ) override {
            return menus::notify_gameplay_popup( source, msg, flags );
        }
        bool notify_gameplay_popup_getkey(
            const char *source, const std::string &msg ) override {
            return menus::notify_gameplay_popup_getkey( source, msg );
        }
        bool notify_gameplay_popup_ontop(
            const char *source, const std::string &msg ) override {
            return menus::notify_gameplay_popup_ontop( source, msg );
        }
        int choose_gameplay_menu(
            const char *source, const sp::PromptMenuConfig &config,
            const std::vector<sp::PromptMenuOption> &options,
            int *const out_selected, std::string *const out_ret_act ) override {
            return menus::choose_gameplay_menu(
                       source, to_gameplay_config( config ), to_gameplay_options( options ),
                       out_selected, out_ret_act );
        }
        int choose_gameplay_label(
            const char *source, const std::string &title,
            const std::vector<std::string> &labels, const std::vector<std::string> &ids,
            const bool allow_cancel ) override {
            return menus::choose_gameplay_label( source, title, labels, ids, allow_cancel );
        }
        int choose_gameplay_point_menu(
            const char *source, const std::string &title,
            const std::vector<std::string> &labels,
            const std::vector<world_coord> &locations ) override {
            return menus::choose_gameplay_point_menu(
                       source, title, labels, to_bub_vec( locations ) );
        }
        int choose_gameplay_point_menu(
            const char *source, const sp::PromptMenuConfig &config,
            const std::vector<sp::PromptMenuOption> &options,
            const std::vector<world_coord> &locations ) override {
            return menus::choose_gameplay_point_menu(
                       source, to_gameplay_config( config ), to_gameplay_options( options ),
                       to_bub_vec( locations ) );
        }
        std::optional<int> prompt_gameplay_int(
            const char *source, const std::string &title, const int default_val,
            const int width, const std::string &desc ) override {
            return menus::prompt_gameplay_int( source, title, default_val, width, desc );
        }
        std::optional<int> prompt_gameplay_int_labeled(
            const char *source, const int width, const int default_val,
            const std::string &label, const std::string &desc ) override {
            return menus::prompt_gameplay_int_labeled(
                       source, width, default_val, label, desc );
        }
        std::optional<int> prompt_gameplay_query_int(
            const char *source, const std::string &msg, const bool show_default,
            const int default_val ) override {
            return menus::prompt_gameplay_query_int(
                       source, msg, show_default, default_val );
        }
        std::optional<std::string> prompt_gameplay_text(
            const char *source, const sp::PromptTextInputConfig &config ) override {
            if( config.prefer_imgui ) {
                return menus::prompt_gameplay_text_imgui(
                           source, config.width, config.default_value, config.label,
                           config.description, config.identifier, config.max_length,
                           config.only_digits, config.desc_monofont );
            }
            return menus::prompt_gameplay_text(
                       source, config.title, config.default_value, config.width,
                       config.description, config.max_length, config.only_digits );
        }
        int prompt_gameplay_getkey( const char *source, const std::string &msg ) override {
            return menus::prompt_gameplay_getkey( source, msg );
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
            menus::wait_gameplay_any_key();
        }
        bool navigate_gameplay_list(
            const std::string &action, int &val, const int page_delta, const int size,
            const bool wrap ) override {
            return menus::navigate_gameplay_list( action, val, page_delta, size, wrap );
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
            menus::redraw_gameplay_ui();
        }
        void redraw_invalidated_gameplay_ui() override {
            menus::redraw_invalidated_gameplay_ui();
        }
        int gameplay_ui_stack_depth() override {
            return menus::gameplay_ui_stack_depth();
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
            return std::make_unique<LegacyStatusPopupHandle>();
        }
        std::unique_ptr<sp::IScopedUiGuardHandle> make_deathcam_popup(
            const std::string &msg ) override {
            return std::make_unique<LegacyUiGuardHandle<scoped_gameplay_deathcam_popup>>( msg );
        }
        std::unique_ptr<sp::IScopedUiGuardHandle> make_world_gen_wait(
            const std::string &msg ) override {
            return std::make_unique<LegacyUiGuardHandle<scoped_gameplay_world_gen_wait>>( msg );
        }
};

LegacyCombatPromptPort combat_port_instance;
LegacyMovementPromptPort movement_port_instance;
LegacyCraftingPromptPort crafting_port_instance;
LegacyItemPromptPort item_port_instance;
LegacyIexaminePromptPort iexamine_port_instance;
LegacyDialoguePromptPort dialogue_port_instance;
LegacyGameplayPromptPort gameplay_port_instance;

std::uint64_t next_dialogue_session_id = 1;
std::unordered_map<std::uint64_t, std::shared_ptr<dialogue_window>> dialogue_window_sessions;

} // namespace

std::uint64_t register_legacy_dialogue_window( std::shared_ptr<dialogue_window> win )
{
    if( !win ) {
        return 0;
    }
    const std::uint64_t id = next_dialogue_session_id++;
    dialogue_window_sessions.emplace( id, std::move( win ) );
    return id;
}

std::shared_ptr<dialogue_window> &lookup_legacy_dialogue_window( const std::uint64_t session_id )
{
    static std::shared_ptr<dialogue_window> empty_win;
    auto it = dialogue_window_sessions.find( session_id );
    if( it == dialogue_window_sessions.end() ) {
        empty_win.reset();
        return empty_win;
    }
    return it->second;
}

void release_legacy_dialogue_window( const std::uint64_t session_id )
{
    dialogue_window_sessions.erase( session_id );
}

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
