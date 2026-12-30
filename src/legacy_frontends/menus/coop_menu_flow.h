#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_COOP_MENU_FLOW_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_COOP_MENU_FLOW_H

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "domains/systems/type_id.h"

namespace ccb::legacy_frontends::menus
{

struct coop_profile {
    std::string player_name = "player2";
    uint16_t host_port = 8080;
    int host_max_players = 4;
};

coop_profile load_coop_profile();
void save_coop_profile( const coop_profile &profile );
std::string get_coop_session_host_password();
void set_coop_session_host_password( const std::string &password );
std::string get_coop_session_join_password();
void set_coop_session_join_password( const std::string &password );

std::string format_mp_reject_message( const std::string &code,
                                      const std::string &reason_or_error,
                                      const std::string &host,
                                      uint16_t port );

bool parse_mp_host_port( const std::string &entered, std::string &host,
                         uint16_t &port, std::string &error_msg );

bool connect_coop_client( const std::string &host, uint16_t port,
                          const std::string &player_name,
                          const std::string &password,
                          const std::vector<mod_id> &mod_ids,
                          std::string &out_error );

std::string sanitize_player_name( const std::string &raw );
std::vector<mod_id> resolve_client_mod_ids( const std::string &world_name );

bool check_coop_world_reasons( const std::string &chosen_w );

void announce_coop_host( const std::string &host_world, const std::string &host_player,
                         bool host_has_avatar, int max_players, bool resumed );

int coop_pick_char_type();
void cancel_coop_client_join();
void run_client_character_select( bool &start, bool &load_game, int &sel2,
                                  const std::function<bool()> &new_char_cb,
                                  const std::function<bool( const std::string & )> &load_char_cb );

void handle_coop_host_flow( bool &start, bool &load_game, int &sel2,
                            const std::function<bool()> &new_char_cb,
                            const std::function<bool( const std::string & )> &load_char_cb );

void handle_coop_join_flow( bool &start, bool &load_game, int &sel2,
                            const std::function<bool()> &new_char_cb,
                            const std::function<bool( const std::string & )> &load_char_cb );

void handle_pending_cli_mp_launch( bool &start, bool &load_game, int &sel2,
                                   bool &abort_menu_loop,
                                   const std::function<bool()> &new_char_cb,
                                   const std::function<bool( const std::string & )> &load_char_cb );

} // namespace ccb::legacy_frontends::menus

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_COOP_MENU_FLOW_H
