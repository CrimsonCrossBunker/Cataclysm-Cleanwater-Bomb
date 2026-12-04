#pragma once
#ifndef CATA_SRC_COMPUTER_SESSION_H
#define CATA_SRC_COMPUTER_SESSION_H

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "computer.h"
#include "type_id.h"

class avatar;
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
        // WAVE2-CROSS-SHARD
        explicit computer_session( computer &comp );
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
        bool can_activate( computer_action action, const map &here, const avatar &you );

        // Called by use()
        void activate_function( computer_action action, map &here, avatar &you );
        // ...but we can also choose a specific failure.
        void activate_failure( computer_failure_type fail, map &here, avatar &you );
        // Generally called when we fail a hack attempt
        void activate_random_failure( map &here, avatar &you );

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

        void action_amigara_log( map &here, avatar &you );
        void action_amigara_start( map &here, avatar &you );
        void action_cascade( map &here, avatar &you );
        void action_complete_disable_external_power( map &here, avatar &you );
        void action_conveyor( map &here, avatar &you );
        void action_data_anal( map &here, avatar &you );
        void action_deactivate_shock_vent( map &here, avatar &you );
        void action_disconnect( map &here, avatar &you );
        void action_download_software( map &here, avatar &you );
        void action_elevator_on( map &here, avatar &you );
        void action_emerg_mess( map &here, avatar &you );
        void action_emerg_ref_center( map &here, avatar &you );
        void action_extract_rad_source( map &here, avatar &you );
        void action_geiger( map &here, avatar &you );
        void action_irradiator( map &here, avatar &you );
        void action_list_bionics( map &here, avatar &you );
        void action_list_mutations( map &here, avatar &you );
        void action_lock( map &here, avatar &you );
        void helper_map( bool ( *func )( const oter_id & ), const char *query,
                         enum computer_action action, avatar &you );
        void action_map_sewer( map &here, avatar &you );
        void action_map_subway( map &here, avatar &you );
        void action_maps( map &here, avatar &you );
        void action_miss_disarm( map &here, avatar &you );
        void action_miss_launch( map &here, avatar &you );
        void action_open( map &here, avatar &you );
        void action_open_gate( map &here, avatar &you );
        void action_close_gate( map &here, avatar &you );
        void action_open_disarm( map &here, avatar &you );
        void action_portal( map &here, avatar &you );
        void action_radio_archive( map &here, avatar &you );
        void helper_release( float radius, map &here, const avatar &you );
        void action_release( map &here, avatar &you );
        void action_release_bionics( map &here, avatar &you );
        void action_release_disarm( map &here, avatar &you );
        void action_repeater_mod( map &here, avatar &you );
        void action_research( map &here, avatar &you );
        void action_sample( map &here, avatar &you );
        void action_shutters( map &here, avatar &you );
        void action_sr1_mess( map &here, avatar &you );
        void action_sr2_mess( map &here, avatar &you );
        void action_sr3_mess( map &here, avatar &you );
        void action_sr4_mess( map &here, avatar &you );
        void action_srcf_1_mess( map &here, avatar &you );
        void action_srcf_2_mess( map &here, avatar &you );
        void action_srcf_3_mess( map &here, avatar &you );
        void action_srcf_elevator( map &here, avatar &you );
        void action_srcf_seal( map &here, avatar &you );
        void action_srcf_seal_order( map &here, avatar &you );
        void action_terminate( map &here, avatar &you );
        void action_toll( map &here, avatar &you );
        void action_tower_unresponsive( map &here, avatar &you );
        void action_unlock( map &here, avatar &you );
        void action_unlock_disarm( map &here, avatar &you );
        static const std::map<computer_action, void( computer_session::* )( map &, avatar & )>
        computer_action_functions;

        void failure_alarm( map &here, avatar &you );
        void failure_amigara( map &here, avatar &you );
        void failure_damage( map &here, avatar &you );
        void failure_destroy_data( map &here, avatar &you );
        void failure_manhacks( map &here, avatar &you );
        void failure_pump_explode( map &here, avatar &you );
        void failure_pump_leak( map &here, avatar &you );
        void failure_secubots( map &here, avatar &you );
        void failure_shutdown( map &here, avatar &you );
        static const std::map<computer_failure_type, void( computer_session::* )( map &, avatar & )>
        computer_failure_functions;
};

#endif // CATA_SRC_COMPUTER_SESSION_H
