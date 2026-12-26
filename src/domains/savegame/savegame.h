#pragma once
#ifndef CATA_SRC_SAVEGAME_H
#define CATA_SRC_SAVEGAME_H

#include <iosfwd>
#include <string>

#include "domains/systems/global_vars.h"

class JsonValue;
class cata_path;

extern const int savegame_version;
extern int savegame_loading_version;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::domains::game
{

void legacy_migrate_npctalk_var_prefix( global_variables::impl_t &map_of_vars );

void serialize_json( ccb::sim::WorldRuntime &wr, std::ostream &fout );
void serialize_json( ccb::sim::WorldRuntime &wr, std::string &out );
void unserialize( ccb::sim::WorldRuntime &wr, std::istream &fin, const cata_path &path );
void unserialize( ccb::sim::WorldRuntime &wr, std::string fin );
void unserialize_dimension_data( ccb::sim::WorldRuntime &wr, const cata_path &file_name,
                                 std::istream &fin );
void unserialize_dimension_data( ccb::sim::WorldRuntime &wr, const JsonValue &jv );
bool unserialize_legacy_dimension_data( ccb::sim::WorldRuntime &wr, const cata_path &path,
                                        std::istream &fin );
void unserialize_master( ccb::sim::WorldRuntime &wr, const cata_path &file_name,
                         std::istream &fin );
void unserialize_master( ccb::sim::WorldRuntime &wr, const JsonValue &jv );
void serialize_dimension_data( ccb::sim::WorldRuntime &wr, std::ostream &fout );
void serialize_dimension_data( ccb::sim::WorldRuntime &wr, std::string &out );
void serialize_master( ccb::sim::WorldRuntime &wr, std::ostream &fout );
void serialize_master( ccb::sim::WorldRuntime &wr, std::string &out );

} // namespace ccb::domains::game

#endif // CATA_SRC_SAVEGAME_H
