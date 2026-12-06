#pragma once
#ifndef CATA_SRC_SAVEGAME_SPLIT_INTERNAL_H
#define CATA_SRC_SAVEGAME_SPLIT_INTERNAL_H

#include <cstddef>
#include <iosfwd>
#include "domains/npc/npc.h" // IWYU pragma: export

namespace savegame_detail
{
size_t chkversion( std::istream &fin );
} // namespace savegame_detail

#endif // CATA_SRC_SAVEGAME_SPLIT_INTERNAL_H
