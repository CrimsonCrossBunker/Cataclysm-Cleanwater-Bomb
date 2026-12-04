#pragma once
#ifndef CATA_SRC_VEH_INTERACT_H
#define CATA_SRC_VEH_INTERACT_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "calendar.h"
#include "color.h"
#include "coordinates.h"
#include "cursesdef.h"
#include "input_context.h"
#include "input_enums.h"
#include "item_location.h"
#include "item_source.h"
#include "mapdata.h"
#include "memory_fast.h"
#include "point.h"
#include "type_id.h"
#include "units.h"
#include "vpart_position.h"

class Character;
class item;
class JsonObject;
class JsonOut;
class map;
class temp_crafting_inventory;
class vpart_info;
struct requirement_data;

/** Represents possible return values from the cant_do function. */
enum class task_reason : int {
    UNKNOWN_TASK = -1, //No such task
    CAN_DO, //Task can be done
    INVALID_TARGET, //No valid target i.e. can't "change tire" if no tire present
    LACK_TOOLS, //Player doesn't have all the tools they need
    NOT_FREE, //Part is attached to something else and can't be unmounted
    LACK_SKILL, //Player doesn't have high enough mechanics skill
    MOVING_VEHICLE, // vehicle is moving, no modifications allowed
    LOW_MORALE, // Player has too low morale (for operations that require it)
    LOW_LIGHT // Player cannot see enough to work (for operations that require it)
};

class ui_adaptor;
class vehicle;
struct vehicle_part;

template <typename T> struct enum_traits;

// For marking 'leaking' tanks/reactors/batteries
const std::string leak_marker = "<color_red>*</color>";

// the action done by this vehicle activity
enum vehicle_action {
    VEHICLE_INSTALL,    // 'i'
    VEHICLE_REPAIR,     // 'r'
    VEHICLE_REFILL,     // 'f'
    VEHICLE_REMOVE,     // 'o'
    VEHICLE_REMOVE_APPLIANCE,     // 'O'
    VEHICLE_UNPLUG,     // 'u'
    VEHICLE_MEND_FAULTS,// 'm'
    VEHICLE_SIPHON,     // 's'
    VEHICLE_UNLOAD,     // 'd'
    // not intended to be activities or legacy
    VEHICLE_SHAPE,      // 'p'
    VEHICLE_ASSIGN_CREW,// 'w'
    VEHICLE_RELABEL,    // 'a'
    VEHICLE_QUIT,        // 'q' or ' '
    VEHICLE_LAST
};

struct vehicle_work_selection {
    vehicle_action action = VEHICLE_QUIT;
    tripoint_abs_ms origin;
    tripoint_abs_ms position;
    tripoint_rel_ms mount;
    int64_t vehicle_uid = 0;
    int64_t part_uid = 0;
    faction_id owner;
    vpart_id part_type;
    item_source refill;
    bool allow_theft = false;
    bool allow_refill_theft = false;
    bool allow_flight_loss = false;
    bool allow_fold_loss = false;
    std::string variant;
    std::optional<double> direction;

    void serialize( JsonOut &out ) const;
    void deserialize( const JsonObject &data );
};

time_duration vehicle_work_duration( vehicle_action action, const Character &who,
                                     const vehicle &target, const vpart_info &info,
                                     const vehicle_part *part );
bool vehicle_work_in_reach( const Character &who, map &here, const vehicle &target );
bool can_refill_vehicle_part( const vehicle_part &part, const item &source );
std::optional<time_duration> validate_vehicle_work( Character &who, map &here, vehicle &target,
        const vehicle_work_selection &selection, const vehicle_part *part, item_location fuel );
units::angle query_vehicle_part_direction( map &here, const vehicle &target, const vpart_info &info,
        const std::optional<point_rel_ms> &part_placement );
units::angle query_vehicle_part_direction( map &here, const tripoint_bub_ms &position,
        const vpart_info &info, units::angle facing );

namespace cata_mp
{
void client_start_vehicle_work( map &here, vehicle_action action, vehicle &target,
                                const tripoint_rel_ms &mount, const vpart_info &info,
                                const vehicle_part *part, const item_location &refill,
                                bool allow_flight_loss = false, bool allow_fold_loss = false,
                                const std::string &variant = std::string() );
} // namespace cata_mp

namespace io
{
template<>
std::string enum_to_string<vehicle_action>( vehicle_action stage );
} // namespace io

template<>
struct enum_traits<vehicle_action> {
    static constexpr vehicle_action last = vehicle_action::VEHICLE_LAST;
};

class veh_interact
{
        using part_selector = std::function<bool( const map &here, const vehicle_part &pt )>;

    public:
        enum class service_action : int {
            install,
            install_batch,
            repair,
            remove
        };

        struct service_selection {
            service_action action = service_action::repair;
            point_rel_ms mount = point_rel_ms::zero;
            std::vector<point_rel_ms> mounts;
            vpart_id part_id;
            int part_index = -1;
            int mount_level = 0;
        };

        static void run( map &here, vehicle &veh, const point_rel_ms &p, int deck = -1 );

        // Hidden parts must remain selectable even when no visible frame remains.
        static int part_at_mount( const vehicle &veh, const point_rel_ms &mount );
        static int part_at_mount( const vehicle &veh, const tripoint_rel_ms &mount );

        // Inventory requirements are independent of the selected vehicle tile.
        static std::map<const vpart_info *, bool> installation_requirement_availability(
            const Character &actor, const temp_crafting_inventory &inv );

        /** Prompt for a part matching the selector function */
        static std::optional<vpart_reference> select_part( map &here, const vehicle &veh,
                const part_selector &sel,
                const std::string &title = std::string() );

        /**
         * Prompt for a part by navigating the normal vehicle grid and then choosing from the
         * parts installed at the current cursor position.
         */
        static std::optional<vpart_reference> select_part_at_grid( map &here, vehicle &veh,
                const part_selector &sel );

        /** Select a mechanic's single/batch install, repair, or removal from one vehicle grid. */
        static std::optional<service_selection> select_service_action_at_grid(
            map &here, vehicle &veh, const std::set<itype_id> &available_base_items,
            const part_selector &repair_selector );

        /** Structural/content denial for a service installation; skills and resources are ignored. */
        static std::optional<std::string> service_installation_denial( const vehicle &veh,
                const point_rel_ms &mount, const vpart_info &vpart, int mount_level = 0 );

        /** Map obstruction denial, checked against the live vehicle rather than a planning copy. */
        static std::optional<std::string> service_installation_position_denial( map &here,
                const vehicle &veh, const point_rel_ms &mount, const vpart_info &vpart,
                int mount_level = 0 );

        static constexpr int service_installation_area_limit = 4096;

        /** Eligible mounts in an inclusive rectangle, using the vehicle's current structure.
         * Returns no mounts for a rectangle larger than service_installation_area_limit.
         */
        static std::vector<point_rel_ms> service_installation_mounts( map &here, const vehicle &veh,
                const point_rel_ms &first, const point_rel_ms &second, const vpart_info &vpart,
                int mount_level = 0 );

        /** Structural/content denial for a service removal; skills and resources are ignored. */
        static std::optional<std::string> service_removal_denial( const vehicle &veh,
                int part_index );

    private:
        explicit veh_interact( map &here, vehicle &veh, const point_rel_ms &p = point_rel_ms::zero );
        ~veh_interact();

        // vehicle part mount position, only set during constructor
        // functionally, this works as the cursor position for the top-down vehicle view
        // see vehicle::build_interact_menu for initial assignment
        point_rel_ms cursor_vp_mount = point_rel_ms::zero;
        int cursor_level = 0;
        void change_deck( map &here, int dz );
        bool handle_preview_click( map &here );
        /* starting offset for vehicle parts description display and max offset for scrolling */
        int start_at = 0;
        int start_limit = 0;
        /* starting offset for the overview and the max offset for scrolling */
        int overview_offset = 0;
        int overview_limit = 0;
        /* starting offset for installation scrolling */
        int w_msg_scroll_offset = 0;
        /* starting offset for fuels scrolling */
        int fuel_index = 0;

        // target vehicle tank for refill with liquids
        item_location refill_target;

        const vehicle_part *sel_vehicle_part = nullptr;
        const vpart_info *sel_vpart_info = nullptr;

        // Command currently being run by the player
        vehicle_action sel_cmd = VEHICLE_QUIT;
        bool flight_loss_confirmed = false;
        bool fold_loss_confirmed = false;

        int cpart = -1;
        int page_size = 0;
        // height of the stats window
        const int stats_h = 8;
        // element width defaults for 80 column display
        int disp_w = 26; // width of the left column
        int pane_w = 25; // width of the center and right columns
        catacurses::window w_border;
        catacurses::window w_mode;
        catacurses::window w_msg;
        catacurses::window w_disp;
        catacurses::window w_parts;
        catacurses::window w_stats;
        catacurses::window w_stats_1;
        catacurses::window w_stats_2;
        catacurses::window w_stats_3;
        catacurses::window w_list;
        catacurses::window w_details;
        catacurses::window w_name;

        weak_ptr_fast<ui_adaptor> ui;

        std::optional<std::string> title;
        std::optional<std::string> msg;

        bool ui_hidden = false;

        bool vehicle_service_mode = false;
        const std::set<itype_id> *service_install_items = nullptr;
        part_selector service_repair_filter;
        std::optional<point_rel_ms> service_area_start;
        std::optional<point_rel_ms> service_area_end;

        int highlight_part = -1;

        struct install_info_t;

        std::unique_ptr<install_info_t> install_info;

        struct remove_info_t;

        std::unique_ptr<remove_info_t> remove_info;

        vehicle *veh;
        const temp_crafting_inventory *crafting_inv;
        input_context main_context;

        // maximum weight capacity of available lifting equipment (if any)
        units::mass max_lift;
        // maximum weight_capacity of available jacking equipment (if any)
        units::mass max_jack;

        shared_ptr_fast<ui_adaptor> create_or_get_ui_adaptor( map &here );
        void hide_ui( map &here, bool hide );

        void assign_activity( map &here );

        /** Format list of requirements returning true if all are met */
        bool format_reqs( std::string &msg, const requirement_data &reqs,
                          const std::map<skill_id, int> &skills, time_duration time,
                          bool installing = false ) const;

        int part_at( const point_rel_ms &d );
        void move_cursor( map &here, const point_rel_ms &d, int dstart_at = 0 );
        task_reason cant_do( const map &here, vehicle_action mode );
        bool can_potentially_install( const vpart_info &vpart );
        /** Move index (parameter pos) according to input action:
         * (up or down, single step or whole page).
         * @param pos index to change.
         * @param action input action (taken from input_context::handle_input)
         * @param size size of the list to scroll, used to wrap the cursor around.
         * @param header number of lines reserved for list header.
         * @return false if the action is not a move action, the index is not changed in this case.
         */
        bool move_in_list( int &pos, const std::string &action, int size,
                           int header = 0 ) const;
        void move_fuel_cursor( map &here, int delta );

        /**
         * @name Task handlers
         *
         * One function for each specific task
         * @warning presently functions may mutate local state
         * @param msg failure message to display (if any)
         */
        /*@{*/
        void do_install( map &here );
        void do_repair( map &here );
        void do_mend( map &here );
        void do_refill( map &here );
        void do_remove( map &here );
        void do_rename();
        void do_siphon( map &here );
        // Returns true if exiting the screen
        bool do_unload( map &here );
        void do_assign_crew( map &here );
        void do_relabel( map &here );
        /*@}*/

        /**
        * Calculates the lift requirements for a given vehicle_part
        * @return bool true if lift requirements are fulfilled
        * @return string msg for the ui to show the lift requirements
        */
        std::pair<bool, std::string> calc_lift_requirements( map &here, const vpart_info &sel_vpart_info );

        void display_grid();
        void display_veh( map &here );
        void display_stats( map &here ) const;
        void display_name();
        void display_mode( const map &here );
        void display_list( size_t pos, const std::vector<const vpart_info *> &list, int header = 0 );
        void display_details( const vpart_info *part );

        struct part_option {
            part_option( const std::string &key, vehicle_part *part, bool selectable, const input_event &hotkey,
                         std::function<void( const vehicle_part &pt, const catacurses::window &w, int y )> details ) :
                key( key ), part( part ), selectable( selectable ), hotkey( hotkey ),
                details( std::move( details ) ) {}

            part_option( const std::string &key, vehicle_part *part, bool selectable, const input_event &hotkey,
                         std::function<void( const vehicle_part &pt, const catacurses::window &w, int y )> details,
                         std::function<void( const vehicle_part &pt )> message ) :
                key( key ), part( part ), selectable( selectable ), hotkey( hotkey ),
                details( std::move( details ) ),
                message( std::move( message ) ) {}

            std::string key;
            vehicle_part *part;

            /** Can the part be selected and used */
            bool selectable;

            /** Can @param action be run for this entry? */
            input_event hotkey;

            /** Writes any extra details for this entry */
            std::function<void( const vehicle_part &pt, const catacurses::window &w, int y )> details;

            /** Number of additional rows past the title row that details writes. */
            std::function<int( const vehicle_part &pt )> extra_rows;

            /** Writes to message window when part is selected */
            std::function<void( const vehicle_part &pt )> message;
        };
        std::vector<part_option> overview_opts;
        std::map<std::string, std::function<void( const catacurses::window &, int )>> overview_headers;
        using overview_enable_t = std::function<bool( const map &here, const vehicle_part &pt )>;
        using overview_action_t = std::function<void( map &here, vehicle_part &pt )>;
        overview_enable_t overview_enable;
        overview_action_t overview_action;
        int overview_pos = -1;

        void calc_overview( map &here );
        void display_overview( const map &here );
        /**
         * Display overview of parts, optionally with interactive selection of one part
         *
         * @param enable used to determine parts of interest. If \p action also present, these
                         parts are the ones that can be selected. Otherwise, these are the parts
                         that will be highlighted
         * @param action callback when part is selected.
         */
        void overview( map &here, const overview_enable_t &enable = {},
                       const overview_action_t &action = {} );
        void move_overview_line( int );

        void count_durability();

        nc_color total_durability_color;
        std::string total_durability_text;

        /** Returns the most damaged part's index, or -1 if they're all healthy. */
        vehicle_part *get_most_damaged_part() const;

        /** Returns the index of the part that needs repair the most.
         * This may not be mostDamagedPart since not all parts can be repaired
         * If there are no damaged parts this returns -1 */
        vehicle_part *get_most_repairable_part() const;

        //do_remove supporting operation, writes requirements to ui
        bool can_remove_part( map &here, int idx, const Character &you );
        //do install support, writes requirements to ui
        bool update_part_requirements( map &here );

        /* Vector of all vpart TYPES that can be mounted in the current square.
         * Can be converted to a vector<vpart_info>.
         * Updated whenever the cursor moves. */
        std::vector<const vpart_info *> can_mount;
        std::map<const vpart_info *, bool> install_requirements_available;
        // Names and definitions do not change while this menu is open.
        std::vector<const vpart_info *> install_candidates_by_name;
        // Invalidated together with the crafting inventory after menu actions.
        mutable std::optional<vehicle_part *> cached_most_repairable;

        /* Vector of vparts in the current square that can be repaired. Strictly a
         * subset of parts_here.
         * Can probably be removed entirely, otherwise is a vector<vehicle_part>.
         * Updated whenever parts_here is updated.
         */
        std::vector<int> need_repair;

        /* Vector of all vparts that exist on the vehicle in the current square.
         * Can be converted to a vector<vehicle_part>.
         * Updated whenever the cursor moves. */
        std::vector<int> parts_here;

        /* Terrain at current square.
         * Updated whenever the cursor moves. */
        ter_t terrain_here;

        void cache_tool_availability();
        void allocate_windows();
        void do_main_loop( map &here );
        std::optional<service_selection> do_vehicle_service_loop( map &here );
        std::optional<service_selection> do_service_batch_install( map &here );
        std::optional<int> do_part_selection_loop( map &here );
        std::optional<int> select_part_at_cursor( map &here );

        bool part_selection_mode = false;
        part_selector part_selection_filter;

        void cache_tool_availability_update_lifting( const tripoint_bub_ms &world_cursor_pos );

        /** Returns true if the vehicle has a jack powerful enough to lift itself installed */
        bool can_self_jack( map &here );
};

void act_vehicle_siphon( map &here, vehicle *veh );

void orient_part( map &here, vehicle *veh, const vpart_info &vpinfo, int partnum,
                  const std::optional<point_rel_ms> &part_placement = std::nullopt );

#endif // CATA_SRC_VEH_INTERACT_H
