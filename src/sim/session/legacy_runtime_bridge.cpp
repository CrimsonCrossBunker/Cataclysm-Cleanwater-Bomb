#include "sim/session/legacy_runtime_bridge.h"

#include <utility>

namespace ccb::sim::session
{
namespace
{

ILegacyRuntimeBridgePort *g_legacy_runtime_bridge_port = nullptr;

} // namespace

void register_legacy_runtime_bridge_port( ILegacyRuntimeBridgePort *const port ) noexcept
{
    g_legacy_runtime_bridge_port = port;
}

ILegacyRuntimeBridgePort *legacy_runtime_bridge_port() noexcept
{
    return g_legacy_runtime_bridge_port;
}

void wf_init( worldfactory &wf )
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        g_legacy_runtime_bridge_port->wf_init( wf );
    }
}

WORLD *wf_make_new_world_prompt(
    worldfactory &wf, const bool show_prompt, const std::string &world_to_copy )
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        return g_legacy_runtime_bridge_port->wf_make_new_world_prompt(
                   wf, show_prompt, world_to_copy );
    }
    return nullptr;
}

WORLD *wf_make_new_world_special( worldfactory &wf, const int special_type )
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        return g_legacy_runtime_bridge_port->wf_make_new_world_special( wf, special_type );
    }
    return nullptr;
}

WORLD *wf_make_new_world_named(
    worldfactory &wf, const std::string &name, const std::vector<std::string> &mod_ids )
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        return g_legacy_runtime_bridge_port->wf_make_new_world_named( wf, name, mod_ids );
    }
    return nullptr;
}

WORLD *wf_make_new_world_mods(
    worldfactory &wf, const std::vector<std::string> &mod_ids )
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        return g_legacy_runtime_bridge_port->wf_make_new_world_mods( wf, mod_ids );
    }
    return nullptr;
}

void wf_set_active_world( worldfactory &wf, WORLD *const world )
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        g_legacy_runtime_bridge_port->wf_set_active_world( wf, world );
    }
}

void wf_save_last_world_info( const worldfactory &wf )
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        g_legacy_runtime_bridge_port->wf_save_last_world_info( wf );
    }
}

bool wf_delete_world(
    worldfactory &wf, const std::string &worldname, const bool delete_folder )
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        return g_legacy_runtime_bridge_port->wf_delete_world( wf, worldname, delete_folder );
    }
    return false;
}

bool opt_save( const options_manager &mgr )
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        return g_legacy_runtime_bridge_port->opt_save( mgr );
    }
    return false;
}

void opt_apply_mod_world_options(
    options_manager &mgr, const std::string_view mod, const void *const overrides_ptr )
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        g_legacy_runtime_bridge_port->opt_apply_mod_world_options( mgr, mod, overrides_ptr );
    }
}

void opt_restore_mod_world_options( options_manager &mgr )
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        g_legacy_runtime_bridge_port->opt_restore_mod_world_options( mgr );
    }
}

bool opt_copt_check_prerequisite( const void *const copt_ptr )
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        return g_legacy_runtime_bridge_port->opt_copt_check_prerequisite( copt_ptr );
    }
    return true;
}

std::string opt_copt_get_group_name( const void *const copt_ptr )
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        return g_legacy_runtime_bridge_port->opt_copt_get_group_name( copt_ptr );
    }
    return {};
}

void opt_copt_set_prerequisites(
    void *const copt_ptr, const std::string &opt, const std::vector<std::string> &allowed_values )
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        g_legacy_runtime_bridge_port->opt_copt_set_prerequisites( copt_ptr, opt, allowed_values );
    }
}

void uistate_serialize( const uistatedata &state, JsonOut &json )
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        g_legacy_runtime_bridge_port->uistate_serialize( state, json );
    }
}

void uistate_deserialize( uistatedata &state, const JsonObject &jo )
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        g_legacy_runtime_bridge_port->uistate_deserialize( state, jo );
    }
}

void character_initialize( Character &u, const bool learn_recipes )
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        g_legacy_runtime_bridge_port->character_initialize( u, learn_recipes );
    }
}

void character_randomize(
    Character &u, const bool random_scenario, const bool play_now )
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        g_legacy_runtime_bridge_port->character_randomize( u, random_scenario, play_now );
    }
}

void character_add_profession_items( Character &u, const bool identify_books )
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        g_legacy_runtime_bridge_port->character_add_profession_items( u, identify_books );
    }
}

std::string character_get_random_trait_id(
    Character &u, const std::function<bool( const mutation_branch & )> &pred )
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        return g_legacy_runtime_bridge_port->character_get_random_trait_id( u, pred );
    }
    return {};
}

void character_pick_name( Character &u, const bool use_default )
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        g_legacy_runtime_bridge_port->character_pick_name( u, use_default );
    }
}

generic_factory<widget> *widget_registry_ptr()
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        return g_legacy_runtime_bridge_port->widget_registry_ptr();
    }
    return nullptr;
}

bool widget_id_is_valid( const std::string &id )
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        return g_legacy_runtime_bridge_port->widget_id_is_valid( id );
    }
    return false;
}

const widget *widget_id_obj_ptr( const std::string &id )
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        return g_legacy_runtime_bridge_port->widget_id_obj_ptr( id );
    }
    return nullptr;
}

void widget_reset()
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        g_legacy_runtime_bridge_port->widget_reset();
    }
}

const std::vector<widget> *widget_get_all_ptr()
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        return g_legacy_runtime_bridge_port->widget_get_all_ptr();
    }
    return nullptr;
}

std::string widget_get_id_str( const widget &w )
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        return g_legacy_runtime_bridge_port->widget_get_id_str( w );
    }
    return {};
}

std::size_t widget_stage_condition( std::function<bool( const const_dialogue & )> condition )
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        return g_legacy_runtime_bridge_port->widget_stage_condition( std::move( condition ) );
    }
    return 0;
}

void widget_make_reading_into(
    const std::string &name, const std::optional<std::string> &argument,
    std::function<double( const const_dialogue & )> &out_reading )
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        g_legacy_runtime_bridge_port->widget_make_reading_into( name, argument, out_reading );
    } else {
        out_reading = {};
    }
}

void widget_set_platform_custom_handler(
    widget &w, const std::string &owner, const std::string &handler )
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        g_legacy_runtime_bridge_port->widget_set_platform_custom_handler( w, owner, handler );
    }
}

void widget_append_sidebar_children(
    widget &w, const std::string &source, const std::vector<std::string> &child_ids )
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        g_legacy_runtime_bridge_port->widget_append_sidebar_children( w, source, child_ids );
    }
}

std::vector<std::string> get_bodygraph_lines_bridged(
    const Character &u,
    const std::function<std::string( const bodygraph_part *, std::string )> &fragment_cb,
    const std::string &bg_id, const int width, const int height, const std::string_view label )
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        return g_legacy_runtime_bridge_port->get_bodygraph_lines_bridged(
                   u, fragment_cb, bg_id, width, height, label );
    }
    return {};
}

bool is_debug_character()
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        return g_legacy_runtime_bridge_port->is_debug_character();
    }
    return false;
}

void do_debug_quick_setup()
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        g_legacy_runtime_bridge_port->do_debug_quick_setup();
    }
}

void export_save_archive_and_game_report()
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        g_legacy_runtime_bridge_port->export_save_archive_and_game_report();
    }
}

void *android_get_jni_env()
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        return g_legacy_runtime_bridge_port->android_get_jni_env();
    }
    return nullptr;
}

void *android_get_activity()
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        return g_legacy_runtime_bridge_port->android_get_activity();
    }
    return nullptr;
}

void android_handle_extra_buttons()
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        g_legacy_runtime_bridge_port->android_handle_extra_buttons();
    }
}

} // namespace ccb::sim::session
