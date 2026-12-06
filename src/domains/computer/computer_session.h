#pragma once
#ifndef CATA_SRC_COMPUTER_SESSION_H
#define CATA_SRC_COMPUTER_SESSION_H

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "domains/computer/computer.h"
#include "domains/systems/type_id.h"

class Character;
class map;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

class computer_session
{
    public:
        computer_session( computer &comp, ccb::sim::WorldRuntime *world );
        ~computer_session();

        /** Handles player use of a computer */
        void use();

    private:
        computer &comp;
        ccb::sim::WorldRuntime *world_ = nullptr;
        const int left;
        const int top;
        int width;
        int height;
        std::vector<std::pair<int, std::string>> lines;

        void use_loop();

        /** Returns true if the player successfully hacks the computer. Security = -1 defaults to
         *  the main system security. */
        bool hack_attempt( Character &you, int Security = -1 ) const;

        /**
         * Checks whether the specified action can be activated (has any effect)
         * @return True for actions that either have an effect or require no special conditions,
                   otherwise false (e.g. false for COMPACT_UNLOCK if no locked doors are in range).
        */
        bool can_activate( computer_action action, const map &here, const Character &you );

        // Called by use()
        void activate_function( computer_action action, map &here, Character &you );
        // ...but we can also choose a specific failure.
        void activate_failure( computer_failure_type fail, map &here, Character &you );
        // Generally called when we fail a hack attempt
        void activate_random_failure( map &here, Character &you );

        // Reset to a blank terminal (e.g. at start of usage loop)
        void reset_terminal();
        // Actually displaying the terminal window
        void refresh();
        // Move the cursor to the beginning of the next line
        void print_newline();
        // Do the actual printing
        template<typename ...Args>
        void print_indented_line( int indent, int text_width, const std::string &text, Args &&... args );
        // Prints code-looking gibberish
        void print_gibberish_line();
        // Prints a line to the terminal (with printf flags)
        template<typename ...Args>
        void print_line( const std::string &text, Args &&... args );
        // For now, the same as print_line but in red ( TODO: change this?)
        template<typename ...Args>
        void print_error( const std::string &text, Args &&... args );
        // Wraps and prints a block of text with a 1-space indent
        template<typename ...Args>
        void print_text( const std::string &text, Args &&... args );
        // Prints a line and waits for Y/N/Q
        enum class ynq : int {
            yes,
            no,
            quit,
        };
        template<typename ...Args>
        ynq prompt_ynq( const std::string &text, Args &&... args );
        // Same as prompt_ynq, but returns true for y or Y
        template<typename ...Args>
        bool query_bool( const std::string &text, Args &&... args );
        // Simply wait for any key, returns True
        template<typename ...Args>
        bool query_any( const std::string &text, Args &&... args );
        // Wait for any key without new output
        bool query_any();

        void action_amigara_log( map &here, Character &you );
        void action_amigara_start( map &here, Character &you );
        void action_cascade( map &here, Character &you );
        void action_complete_disable_external_power( map &here, Character &you );
        void action_conveyor( map &here, Character &you );
        void action_data_anal( map &here, Character &you );
        void action_deactivate_shock_vent( map &here, Character &you );
        void action_disconnect( map &here, Character &you );
        void action_download_software( map &here, Character &you );
        void action_elevator_on( map &here, Character &you );
        void action_emerg_mess( map &here, Character &you );
        void action_emerg_ref_center( map &here, Character &you );
        void action_extract_rad_source( map &here, Character &you );
        void action_geiger( map &here, Character &you );
        void action_irradiator( map &here, Character &you );
        void action_list_bionics( map &here, Character &you );
        void action_list_mutations( map &here, Character &you );
        void action_lock( map &here, Character &you );
        void helper_map( bool ( *func )( const oter_id & ), const char *query,
                         enum computer_action action, Character &you );
        void action_map_sewer( map &here, Character &you );
        void action_map_subway( map &here, Character &you );
        void action_maps( map &here, Character &you );
        void action_miss_disarm( map &here, Character &you );
        void action_miss_launch( map &here, Character &you );
        void action_open( map &here, Character &you );
        void action_open_gate( map &here, Character &you );
        void action_close_gate( map &here, Character &you );
        void action_open_disarm( map &here, Character &you );
        void action_portal( map &here, Character &you );
        void action_radio_archive( map &here, Character &you );
        void helper_release( float radius, map &here, const Character &you );
        void action_release( map &here, Character &you );
        void action_release_bionics( map &here, Character &you );
        void action_release_disarm( map &here, Character &you );
        void action_repeater_mod( map &here, Character &you );
        void action_research( map &here, Character &you );
        void action_sample( map &here, Character &you );
        void action_shutters( map &here, Character &you );
        void action_sr1_mess( map &here, Character &you );
        void action_sr2_mess( map &here, Character &you );
        void action_sr3_mess( map &here, Character &you );
        void action_sr4_mess( map &here, Character &you );
        void action_srcf_1_mess( map &here, Character &you );
        void action_srcf_2_mess( map &here, Character &you );
        void action_srcf_3_mess( map &here, Character &you );
        void action_srcf_elevator( map &here, Character &you );
        void action_srcf_seal( map &here, Character &you );
        void action_srcf_seal_order( map &here, Character &you );
        void action_terminate( map &here, Character &you );
        void action_toll( map &here, Character &you );
        void action_tower_unresponsive( map &here, Character &you );
        void action_unlock( map &here, Character &you );
        void action_unlock_disarm( map &here, Character &you );
        static const std::map<computer_action, void( computer_session::* )( map &, Character & )>
        computer_action_functions;

        void failure_alarm( map &here, Character &you );
        void failure_amigara( map &here, Character &you );
        void failure_damage( map &here, Character &you );
        void failure_destroy_data( map &here, Character &you );
        void failure_manhacks( map &here, Character &you );
        void failure_pump_explode( map &here, Character &you );
        void failure_pump_leak( map &here, Character &you );
        void failure_secubots( map &here, Character &you );
        void failure_shutdown( map &here, Character &you );
        static const std::map<computer_failure_type, void( computer_session::* )( map &, Character & )>
        computer_failure_functions;
};

#endif // CATA_SRC_COMPUTER_SESSION_H
