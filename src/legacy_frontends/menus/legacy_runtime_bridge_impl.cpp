#include "legacy_frontends/menus/legacy_prompt_ports.h"

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "bodygraph.h"
#include "character.h"
#include "debug_menu.h"
#include "domains/character/char_progression_social_ops.h"
#include "gamemode.h"
#include "generic_factory.h"
#include "lua_platform_content.h"
#include "mod_world_option.h"
#include "options.h"
#include "sim/session/legacy_runtime_bridge.h"
#include "type_id.h"
#include "uistate.h"
#include "widget.h"
#include "worldfactory.h"

#if defined(__ANDROID__)
    #include <jni.h>
    #include "android_native_ui.h"
    #include "android_ui_mode.h"
    #include "legacy_frontends/sdl/sdl_wrappers.h"
#endif

namespace ccb::legacy_frontends::menus
{
namespace
{

namespace ss = ccb::sim::session;

std::vector<mod_id> to_mod_ids( const std::vector<std::string> &mod_ids )
{
    std::vector<mod_id> out;
    out.reserve( mod_ids.size() );
    for( const std::string &id : mod_ids ) {
        out.emplace_back( id );
    }
    return out;
}

class LegacyRuntimeBridgeAdapter final : public ss::ILegacyRuntimeBridgePort
{
    public:
        void wf_init( worldfactory &wf ) override {
            wf.init();
        }
        WORLD *wf_make_new_world_prompt(
            worldfactory &wf, const bool show_prompt, const std::string &world_to_copy ) override {
            return wf.make_new_world( show_prompt, world_to_copy );
        }
        WORLD *wf_make_new_world_special( worldfactory &wf, const int special_type ) override {
            return wf.make_new_world( static_cast<special_game_type>( special_type ) );
        }
        WORLD *wf_make_new_world_named(
            worldfactory &wf, const std::string &name,
            const std::vector<std::string> &mod_ids ) override {
            return wf.make_new_world( name, to_mod_ids( mod_ids ) );
        }
        WORLD *wf_make_new_world_mods(
            worldfactory &wf, const std::vector<std::string> &mod_ids ) override {
            return wf.make_new_world( to_mod_ids( mod_ids ) );
        }
        void wf_set_active_world( worldfactory &wf, WORLD *const world ) override {
            wf.set_active_world( world );
        }
        void wf_save_last_world_info( const worldfactory &wf ) override {
            wf.save_last_world_info();
        }
        bool wf_delete_world(
            worldfactory &wf, const std::string &worldname, const bool delete_folder ) override {
            return wf.delete_world( worldname, delete_folder );
        }

        bool opt_save( const options_manager &mgr ) override {
            return mgr.save();
        }
        void opt_apply_mod_world_options(
            options_manager &mgr, const std::string_view mod,
            const void *const overrides_ptr ) override {
            if( overrides_ptr == nullptr ) {
                return;
            }
            mgr.apply_mod_world_options(
                mod, *static_cast<const mod_world_options *>( overrides_ptr ) );
        }
        void opt_restore_mod_world_options( options_manager &mgr ) override {
            mgr.restore_mod_world_options();
        }
        bool opt_copt_check_prerequisite( const void *const copt_ptr ) override {
            return copt_ptr == nullptr ||
                   static_cast<const options_manager::cOpt *>( copt_ptr )->checkPrerequisite();
        }
        std::string opt_copt_get_group_name( const void *const copt_ptr ) override {
            if( copt_ptr == nullptr ) {
                return {};
            }
            return static_cast<const options_manager::cOpt *>( copt_ptr )->getGroupName();
        }
        void opt_copt_set_prerequisites(
            void *const copt_ptr, const std::string &opt,
            const std::vector<std::string> &allowed_values ) override {
            if( copt_ptr != nullptr ) {
                static_cast<options_manager::cOpt *>( copt_ptr )->setPrerequisites(
                    opt, allowed_values );
            }
        }

        void uistate_serialize( const uistatedata &state, JsonOut &json ) override {
            state.serialize( json );
        }
        void uistate_deserialize( uistatedata &state, const JsonObject &jo ) override {
            state.deserialize( jo );
        }

        void character_initialize( Character &u, const bool learn_recipes ) override {
            u.initialize( learn_recipes );
        }
        void character_randomize(
            Character &u, const bool random_scenario, const bool play_now ) override {
            u.randomize( random_scenario, play_now );
        }
        void character_add_profession_items(
            Character &u, const bool identify_books ) override {
            ccb::domains::character::add_profession_items( u, identify_books );
        }
        std::string character_get_random_trait_id(
            Character &u, const std::function<bool( const mutation_branch & )> &pred ) override {
            return ccb::domains::character::get_random_trait( u, pred ).str();
        }
        void character_pick_name( Character &u, const bool use_default ) override {
            ccb::domains::character::pick_name( u, use_default );
        }

        generic_factory<widget> *widget_registry_ptr() override {
            return &cata::lua_platform::detail::widget_registry();
        }
        bool widget_id_is_valid( const std::string &id ) override {
            return widget_id( id ).is_valid();
        }
        const widget *widget_id_obj_ptr( const std::string &id ) override {
            const widget_id wid( id );
            return wid.is_valid() ? &wid.obj() : nullptr;
        }
        void widget_reset() override {
            widget::reset();
        }
        const std::vector<widget> *widget_get_all_ptr() override {
            return &widget::get_all();
        }
        std::string widget_get_id_str( const widget &w ) override {
            return w.getId().str();
        }
        std::size_t widget_stage_condition(
            std::function<bool( const const_dialogue & )> condition ) override {
            return widget_clause::stage_condition( std::move( condition ) );
        }
        void widget_make_reading_into(
            const std::string &name, const std::optional<std::string> &argument,
            std::function<double( const const_dialogue & )> &out_reading ) override {
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
            out_reading = widget::make_reading( name, argument );
#else
            ( void )name;
            ( void )argument;
            out_reading = {};
#endif
        }
        void widget_set_platform_custom_handler(
            widget &w, const std::string &owner, const std::string &handler ) override {
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
            w.set_platform_custom_handler( owner, handler );
#else
            ( void )w;
            ( void )owner;
            ( void )handler;
#endif
        }
        void widget_append_sidebar_children(
            widget &w, const std::string &source,
            const std::vector<std::string> &child_ids ) override {
            std::vector<widget_id> children;
            children.reserve( child_ids.size() );
            for( const std::string &cid : child_ids ) {
                children.emplace_back( cid );
            }
            w.append_sidebar_children( source, children );
        }

        std::vector<std::string> get_bodygraph_lines_bridged(
            const Character &u,
            const std::function<std::string( const bodygraph_part *, std::string )> &fragment_cb,
            const std::string &bg_id, const int width, const int height,
            const std::string_view label ) override {
            return ::get_bodygraph_lines(
                       u, fragment_cb, bodygraph_id( bg_id ), width, height, label );
        }

        bool is_debug_character() override {
            return debug_menu::is_debug_character();
        }
        void do_debug_quick_setup() override {
            debug_menu::do_debug_quick_setup();
        }
        void export_save_archive_and_game_report() override {
            debug_menu::export_save_archive_and_game_report();
        }

        void *android_get_jni_env() override {
#if defined(__ANDROID__)
            return GetAndroidJNIEnv();
#else
            return nullptr;
#endif
        }
        void *android_get_activity() override {
#if defined(__ANDROID__)
            return GetAndroidActivity();
#else
            return nullptr;
#endif
        }
        void android_handle_extra_buttons() override {
#if defined(__ANDROID__)
            if( android_ui_mode::is_new_ui_build() ) {
                android_native_ui::show_android_hud_manager();
                return;
            }
            JNIEnv *const env = static_cast<JNIEnv *>( GetAndroidJNIEnv() );
            jobject activity = static_cast<jobject>( GetAndroidActivity() );
            if( env == nullptr || activity == nullptr ) {
                return;
            }
            jclass clazz( env->GetObjectClass( activity ) );
            if( clazz == nullptr ) {
                env->DeleteLocalRef( activity );
                return;
            }
            jmethodID method_id = env->GetMethodID( clazz, "showButtonManage", "()V" );
            if( env->ExceptionCheck() ) {
                env->ExceptionClear();
            }
            if( method_id != nullptr ) {
                env->CallVoidMethod( activity, method_id );
            }
            env->DeleteLocalRef( activity );
            env->DeleteLocalRef( clazz );
#endif
        }
};

LegacyRuntimeBridgeAdapter legacy_runtime_bridge_adapter;

} // namespace

void register_legacy_runtime_bridge() noexcept
{
    ss::register_legacy_runtime_bridge_port( &legacy_runtime_bridge_adapter );
}

void unregister_legacy_runtime_bridge() noexcept
{
    ss::register_legacy_runtime_bridge_port( nullptr );
}

} // namespace ccb::legacy_frontends::menus
