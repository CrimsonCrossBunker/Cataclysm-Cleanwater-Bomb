#pragma once
#ifndef CATA_SRC_SIM_SESSION_LEGACY_RUNTIME_BRIDGE_H
#define CATA_SRC_SIM_SESSION_LEGACY_RUNTIME_BRIDGE_H

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

class Character;
class JsonObject;
class JsonOut;
class options_manager;
class uistatedata;
class widget;
class worldfactory;
struct WORLD;
struct bodygraph_part;
struct const_dialogue;
struct mutation_branch;
template<typename T> class generic_factory;

namespace ccb::sim::session
{

/**
 * Pure-L1 non-blocking bridge for non-UI legacy state, config, worldfactory,
 * widget registry, character initialization, and platform services still residing
 * in src/legacy_frontends/. Unconditionally registered on full engine and test
 * binaries (including dedicated server mode) to preserve runtime behavior.
 */
class ILegacyRuntimeBridgePort
{
    public:
        virtual ~ILegacyRuntimeBridgePort() = default;

        // worldfactory non-UI lifecycle
        virtual void wf_init( worldfactory &wf ) = 0;
        virtual WORLD *wf_make_new_world_prompt(
            worldfactory &wf, bool show_prompt, const std::string &world_to_copy ) = 0;
        virtual WORLD *wf_make_new_world_special( worldfactory &wf, int special_type ) = 0;
        virtual WORLD *wf_make_new_world_named(
            worldfactory &wf, const std::string &name,
            const std::vector<std::string> &mod_ids ) = 0;
        virtual WORLD *wf_make_new_world_mods(
            worldfactory &wf, const std::vector<std::string> &mod_ids ) = 0;
        virtual void wf_set_active_world( worldfactory &wf, WORLD *world ) = 0;
        virtual void wf_save_last_world_info( const worldfactory &wf ) = 0;
        virtual bool wf_delete_world(
            worldfactory &wf, const std::string &worldname, bool delete_folder ) = 0;

        // options_manager & cOpt non-UI state helpers
        virtual bool opt_save( const options_manager &mgr ) = 0;
        virtual void opt_apply_mod_world_options(
            options_manager &mgr, std::string_view mod, const void *overrides_ptr ) = 0;
        virtual void opt_restore_mod_world_options( options_manager &mgr ) = 0;
        virtual bool opt_copt_check_prerequisite( const void *copt_ptr ) = 0;
        virtual std::string opt_copt_get_group_name( const void *copt_ptr ) = 0;
        virtual void opt_copt_set_prerequisites(
            void *copt_ptr, const std::string &opt,
            const std::vector<std::string> &allowed_values ) = 0;

        // uistatedata persistence
        virtual void uistate_serialize( const uistatedata &state, JsonOut &json ) = 0;
        virtual void uistate_deserialize( uistatedata &state, const JsonObject &jo ) = 0;

        // Character initialization, randomization, and naming helpers
        virtual void character_initialize( Character &u, bool learn_recipes ) = 0;
        virtual void character_randomize(
            Character &u, bool random_scenario, bool play_now ) = 0;
        virtual void character_add_profession_items(
            Character &u, bool identify_books ) = 0;
        virtual std::string character_get_random_trait_id(
            Character &u, const std::function<bool( const mutation_branch & )> &pred ) = 0;
        virtual void character_pick_name( Character &u, bool use_default ) = 0;

        // Widget content registry and sidebar metadata
        virtual generic_factory<widget> *widget_registry_ptr() = 0;
        virtual bool widget_id_is_valid( const std::string &id ) = 0;
        virtual const widget *widget_id_obj_ptr( const std::string &id ) = 0;
        virtual void widget_reset() = 0;
        virtual const std::vector<widget> *widget_get_all_ptr() = 0;
        virtual std::string widget_get_id_str( const widget &w ) = 0;
        virtual std::size_t widget_stage_condition(
            std::function<bool( const const_dialogue & )> condition ) = 0;
        virtual void widget_make_reading_into(
            const std::string &name, const std::optional<std::string> &argument,
            std::function<double( const const_dialogue & )> &out_reading ) = 0;
        virtual void widget_set_platform_custom_handler(
            widget &w, const std::string &owner, const std::string &handler ) = 0;
        virtual void widget_append_sidebar_children(
            widget &w, const std::string &source,
            const std::vector<std::string> &child_ids ) = 0;

        // Bodygraph text formatting (read-only line formatting)
        virtual std::vector<std::string> get_bodygraph_lines_bridged(
            const Character &u,
            const std::function<std::string( const bodygraph_part *, std::string )> &fragment_cb,
            const std::string &bg_id, int width, int height, std::string_view label ) = 0;

        // Non-blocking debug status & report export
        virtual bool is_debug_character() = 0;
        virtual void do_debug_quick_setup() = 0;
        virtual void export_save_archive_and_game_report() = 0;

        // Platform / Android JNI bridges
        virtual void *android_get_jni_env() = 0;
        virtual void *android_get_activity() = 0;
        virtual void android_handle_extra_buttons() = 0;
};

void register_legacy_runtime_bridge_port( ILegacyRuntimeBridgePort *port ) noexcept;
ILegacyRuntimeBridgePort *legacy_runtime_bridge_port() noexcept;

void wf_init( worldfactory &wf );
WORLD *wf_make_new_world_prompt(
    worldfactory &wf, bool show_prompt = true, const std::string &world_to_copy = {} );
WORLD *wf_make_new_world_special( worldfactory &wf, int special_type );
WORLD *wf_make_new_world_named(
    worldfactory &wf, const std::string &name, const std::vector<std::string> &mod_ids );
WORLD *wf_make_new_world_mods(
    worldfactory &wf, const std::vector<std::string> &mod_ids );
void wf_set_active_world( worldfactory &wf, WORLD *world );
void wf_save_last_world_info( const worldfactory &wf );
bool wf_delete_world(
    worldfactory &wf, const std::string &worldname, bool delete_folder );

bool opt_save( const options_manager &mgr );
void opt_apply_mod_world_options(
    options_manager &mgr, std::string_view mod, const void *overrides_ptr );
void opt_restore_mod_world_options( options_manager &mgr );
bool opt_copt_check_prerequisite( const void *copt_ptr );
std::string opt_copt_get_group_name( const void *copt_ptr );
void opt_copt_set_prerequisites(
    void *copt_ptr, const std::string &opt, const std::vector<std::string> &allowed_values );

void uistate_serialize( const uistatedata &state, JsonOut &json );
void uistate_deserialize( uistatedata &state, const JsonObject &jo );

void character_initialize( Character &u, bool learn_recipes = true );
void character_randomize( Character &u, bool random_scenario, bool play_now = false );
void character_add_profession_items( Character &u, bool identify_books = true );
std::string character_get_random_trait_id(
    Character &u, const std::function<bool( const mutation_branch & )> &pred );
void character_pick_name( Character &u, bool use_default = false );

generic_factory<widget> *widget_registry_ptr();
bool widget_id_is_valid( const std::string &id );
const widget *widget_id_obj_ptr( const std::string &id );
void widget_reset();
const std::vector<widget> *widget_get_all_ptr();
std::string widget_get_id_str( const widget &w );
std::size_t widget_stage_condition(
    std::function<bool( const const_dialogue & )> condition );
void widget_make_reading_into(
    const std::string &name, const std::optional<std::string> &argument,
    std::function<double( const const_dialogue & )> &out_reading );
void widget_set_platform_custom_handler(
    widget &w, const std::string &owner, const std::string &handler );
void widget_append_sidebar_children(
    widget &w, const std::string &source, const std::vector<std::string> &child_ids );

std::vector<std::string> get_bodygraph_lines_bridged(
    const Character &u,
    const std::function<std::string( const bodygraph_part *, std::string )> &fragment_cb,
    const std::string &bg_id = {}, int width = 0, int height = 0,
    std::string_view label = {} );

bool is_debug_character();
void do_debug_quick_setup();
void export_save_archive_and_game_report();

void *android_get_jni_env();
void *android_get_activity();
void android_handle_extra_buttons();

} // namespace ccb::sim::session

#endif // CATA_SRC_SIM_SESSION_LEGACY_RUNTIME_BRIDGE_H
